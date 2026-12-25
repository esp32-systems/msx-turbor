// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The MSX emulator.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Runs the MSX in real time, a frame (a 60th or 50th of a second) at a time. F12 is
//      the menu, F10 the debugger. In the runtime the options in help.txt can be given (as
//      make run ARGS="...").
//
// *******************************************************************************************

#include "msx.h"
#include "z80_module.h"
#include <string.h>
#include <strings.h>
#include <stdlib.h>

static const char *machineOption = NULL,*tapeOption = NULL,*typeOption = NULL,*screenshot = NULL,*wavOption = NULL;
static const char *cartOption[2] = { NULL,NULL },*diskOption[2] = { NULL,NULL };
static int framesOption = 0,typeDelay = 300;
static bool flatOutOption = false;

/**
 * @brief      Read the command line (the runtime's ; the board has none).
 */
static void _Options(void) {
    #ifndef RUNTIME                                                                 // (TEMPORARY : a sprite test typed in,
    typeOption = "10 SCREEN 2:COLOR 15,1,4\\n"                                      // to check the lines drawn on core 1.)
                 "20 SPRITE$(0)=STRING$(8,255)\\n"
                 "30 ON SPRITE GOSUB 100:SPRITE ON\\n"
                 "40 FOR X=0 TO 255\\n"
                 "50 PUT SPRITE 0,(X,90),15,0\\n"
                 "60 PUT SPRITE 1,(255-X,90),8,0\\n"
                 "70 IF X MOD 32=0 THEN LINE(X,0)-(X,191),X/32+2\\n"
                 "80 NEXT:GOTO 40\\n"
                 "100 BEEP:RETURN\\n"
                 "RUN\\n";
    typeDelay = 400;
    #endif
    for (int i = 0;i < COMArgumentCount();i++) {
        char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (strcmp(option,"-flatout") == 0) flatOutOption = true;
        if (value == NULL) continue;
        if (strcmp(option,"-machine") == 0) machineOption = value;
        if (strcmp(option,"-cart") == 0 || strcmp(option,"-carta") == 0) cartOption[0] = value;
        if (strcmp(option,"-cartb") == 0) cartOption[1] = value;
        if (strcmp(option,"-disk") == 0 || strcmp(option,"-diska") == 0) diskOption[0] = value;
        if (strcmp(option,"-diskb") == 0) diskOption[1] = value;
        if (strcmp(option,"-tape") == 0) tapeOption = value;
        if (strcmp(option,"-type") == 0) typeOption = value;
        if (strcmp(option,"-typedelay") == 0) typeDelay = atoi(value);
        if (strcmp(option,"-screenshot") == 0) screenshot = value;
        if (strcmp(option,"-wav") == 0) wavOption = value;
        if (strcmp(option,"-frames") == 0) framesOption = atoi(value);
    }
}

/**
 * @return     The machine named on the command line.
 */
static MSXMODEL _Model(void) {
    if (machineOption == NULL) return MSX_MSX1;
    static const char *names[] = { "msx1","msx2","msx2+","turbor","turborz80" };
    for (int i = 0;i < MSX_MODELS;i++) if (strcasecmp(machineOption,names[i]) == 0) return (MSXMODEL)i;
    if (strcasecmp(machineOption,"msx2plus") == 0) return MSX_MSX2PLUS;
    LOG("Unknown machine %s",machineOption);
    return MSX_MSX1;
}

/**
 * @brief      Text from the command line, with \n made a new line.
 */
static void _Unescape(char *out,const char *in,int size) {
    int n = 0;
    while (*in != '\0' && n < size - 1) {
        if (in[0] == '\\' && in[1] == 'n') { out[n++] = '\n';in += 2; }
        else out[n++] = *in++;
    }
    out[n] = '\0';
}

/**
 * @brief      Save the display as a 24 bit BMP (-screenshot).
 */
static void _Screenshot(const char *name) {
    uint8_t *fb = DSPGetFrameBuffer();
    FILE *f = fopen(name,"wb");
    if (f == NULL || fb == NULL) { LOG("Can't write %s",name);if (f) fclose(f);return; }
    uint32_t size = 54 + DSP_STRIDE * DSP_HEIGHT;
    uint8_t header[54] = { 'B','M' };
    #define PUT32(o,v) { header[o] = (v) & 0xFF;header[o+1] = ((v) >> 8) & 0xFF;header[o+2] = ((v) >> 16) & 0xFF;header[o+3] = (v) >> 24; }
    PUT32(2,size);PUT32(10,54);PUT32(14,40);PUT32(18,DSP_WIDTH);PUT32(22,DSP_HEIGHT);
    header[26] = 1;header[28] = 24;
    PUT32(34,DSP_STRIDE * DSP_HEIGHT);
    fwrite(header,1,54,f);
    for (int y = DSP_HEIGHT - 1;y >= 0;y--) fwrite(fb + y * DSP_STRIDE,1,DSP_STRIDE,f);
    fclose(f);
    LOG("Saved %s",name);
}

/**
 * @brief      Put in the media the command line names.
 */
static void _Setup(void) {
    for (int i = 0;i < 2;i++) if (cartOption[i] != NULL) MSXInsertCartridge(i,cartOption[i]);
    for (int i = 0;i < 2;i++) if (diskOption[i] != NULL) MSXInsertDisk(i,diskOption[i]);
    if (tapeOption != NULL) MSXInsertTape(tapeOption);
    if (flatOutOption) MSXSetFlatOut(true);
    MSXReset(true);
    if (wavOption != NULL) MSXRecordSound(wavOption);
}

/**
 * @brief      Run the MSX.
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    STGInitialise();
    _Options();
    if (!MSXInitialise(_Model())) {
        LOG("Cannot start the MSX");
        while (COMAppRunning()) COMUpdate();
        return 1;
    }
    _Setup();
    LOG("%s running : F12 the menu, F10 the debugger",MSXModelName(MSXGetModel()));
    uint64_t next = COMClockMicroseconds(),busy = 0,emulated = 0;
    uint32_t frames = 0,totalFrames = 0;
    while (COMAppRunning()) {
        bool menu = MSXMenuUpdate();
        uint64_t now = COMClockMicroseconds();
        if (MSXIsFlatOut()) next = now;
        if (now >= next && !menu) {
            if (now - next > 200000) next = now;                                    // Too far behind : catch up.
            MSXRunFrame();
            next += MSXFrameMicroseconds();
            emulated += MSXFrameMicroseconds();
            busy += COMClockMicroseconds() - now;
            totalFrames++;
            if (typeOption != NULL && (int)totalFrames == typeDelay) {
                static char text[512];
                _Unescape(text,typeOption,sizeof(text));
                MSXTypeText(text);
            }
            if (framesOption > 0 && (int)totalFrames >= framesOption) {
                if (screenshot != NULL) _Screenshot(screenshot);
                MSXRecordSoundEnd();
                #ifdef RUNTIME
                SYSExit(0);
                #endif
                framesOption = 0;
            }
            if (getenv("MSXTRACE")) { extern Z80STATE z80;LOG("PC %04X R0 %02X R1 %02X R2 %02X R7 %02X R9 %02X",z80.pc,VDPReadRegisterDebug(0),VDPReadRegisterDebug(1),VDPReadRegisterDebug(2),VDPReadRegisterDebug(7),VDPReadRegisterDebug(9)); }
            if (++frames == 250) {                                                  // Every 250 frames, how busy.
                #define TENTHS(t) (unsigned)((t) * 1000 / emulated / 10),(unsigned)((t) * 1000 / emulated % 10)
                LOG("%u.%u%% busy (CPU %u.%u%%, video %u.%u%%, other %u.%u%%), drawing %u.%u%%, %uK free",
                    TENTHS(busy),TENTHS(msxTimeCPU),TENTHS(msxTimeVideo),TENTHS(msxTimeOther),TENTHS(msxTimeDraw),
                    (unsigned)(COMGetFreeSystemMemory() / 1024));
                frames = 0;busy = emulated = 0;msxTimeCPU = msxTimeVideo = msxTimeOther = msxTimeDraw = 0;
            }
        }
        COMUpdate();
    }
    MSXRecordSoundEnd();
    return 0;
}
