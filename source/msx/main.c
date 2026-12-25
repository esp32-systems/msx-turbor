// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The MSX emulator
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Runs the MSX in real time, a frame (a 60th or 50th of a second) at a time. Scroll Lock stops it, in
//      the debugger (the runtime's -debug starts it stopped), and Print Screen opens the menu. In the runtime
//      the options in help.txt can be given.
//

#include "msx.h"
#include "input.h"
#include "menu.h"
#include "roms_module.h"
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

static ROMFILE romFiles[MSX_ROMS + 1] = {                                           // In /roms/msx (msx_local.h : SYSTEMROM)
    { "msx1.rom",0x8000,NULL },                                                     // The MSX1, a Toshiba HX-10
    { "msx2.rom",0x8000,NULL },                                                     // The MSX2, a Philips NMS 8250
    { "msx2sub.rom",0x4000,NULL },
    { "msx2disk.rom",0x4000,NULL },
    { NULL,0,NULL }
};

static const char *machineOption = NULL,*typeOption = NULL,*screenshot = NULL,*dumpFile = NULL;
static const char *cartOption[2] = { NULL,NULL },*diskOption[2] = { NULL,NULL };
static int framesOption = 0,typeAt = 300,speedOption = -1;
static bool r800Option = false;
#ifdef RUNTIME
static const char *wavOption = NULL;                                                // -wav <file> : record the sound
#endif

/**
 * @brief      -load <file> : a cartridge or a disk, as its extension says.
 */
static void _LoadOption(const char *name) {
    const char *dot = strrchr(name,'.');
    if (dot != NULL && (strcasecmp(dot,".dsk") == 0 || strcasecmp(dot,".di1") == 0 || strcasecmp(dot,".di2") == 0)) diskOption[0] = name;
    else cartOption[0] = name;
}

/**
 * @brief      Read the command line (the runtime's ; the board has none).
 */
static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (strcmp(option,"-r800") == 0) r800Option = true;
        if (value == NULL) continue;
        if (strcmp(option,"-machine") == 0) machineOption = value;
        if (strcmp(option,"-load") == 0) _LoadOption(value);
        if (strcmp(option,"-cart") == 0 || strcmp(option,"-carta") == 0) cartOption[0] = value;
        if (strcmp(option,"-cartb") == 0) cartOption[1] = value;
        if (strcmp(option,"-disk") == 0 || strcmp(option,"-diska") == 0) diskOption[0] = value;
        if (strcmp(option,"-diskb") == 0) diskOption[1] = value;
        if (strcmp(option,"-type") == 0) typeOption = value;
        if (strcmp(option,"-typeat") == 0) typeAt = atoi(value);
        if (strcmp(option,"-speed") == 0) speedOption = (strcasecmp(value,"max") == 0) ? 0 : atoi(value);
        if (strcmp(option,"-screenshot") == 0) screenshot = value;
        if (strcmp(option,"-dump") == 0) dumpFile = value;
        if (strcmp(option,"-frames") == 0) framesOption = atoi(value);
        #ifdef RUNTIME
        if (strcmp(option,"-wav") == 0) wavOption = value;
        #endif
    }
}

/**
 * @brief      Text from the command line, with \\n made a new line.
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
 * @brief      Put in the media, and set it up, as the command line says.
 */
static void _Setup(void) {
    if (machineOption != NULL) {
        if (strcasecmp(machineOption,"msx1") == 0) MSXSetModel(MSX_MSX1);
        else if (strcasecmp(machineOption,"msx2") == 0) MSXSetModel(MSX_MSX2);
        else LOG("There is no machine %s : it can be msx1 or msx2",machineOption);
    }
    if (r800Option) MSXSetR800(true);
    if (speedOption >= 0) MSXSetSpeed(speedOption);
    for (int i = 0;i < 2;i++) if (cartOption[i] != NULL) MSXInsertCartridge(i,cartOption[i]);
    for (int i = 0;i < 2;i++) if (diskOption[i] != NULL) MSXInsertDisk(i,diskOption[i]);
    MSXReset(true);
}

/**
 * @brief      Save the display, for -screenshot : a PPM file, red, green and blue bytes (the
 *             frame buffer is blue, green, red).
 *
 * @return     false if it can't be.
 */
static bool _SavePicture(void) {
    FILE *f = fopen(screenshot,"wb");
    if (f == NULL) { LOG("Can't write %s",screenshot);return false; }
    fprintf(f,"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    const uint8_t *p = DSPGetFrameBuffer();
    for (int i = 0;i < DSP_WIDTH * DSP_HEIGHT;i++,p += 3) { fputc(p[2],f);fputc(p[1],f);fputc(p[0],f); }
    return fclose(f) == 0;
}

/**
 * @brief      Save memory, for -dump.
 *
 * @return     false if it can't be.
 */
static bool _SaveMemory(void) {
    FILE *f = fopen(dumpFile,"wb");
    if (f == NULL) { LOG("Can't write %s",dumpFile);return false; }
    for (int a = 0;a < 0x10000;a++) fputc(MSXPeek(a),f);
    return fclose(f) == 0;
}

/**
 * @brief      Get its ROMs, from the storage : it waits until they are all there.
 *
 * @return     false if they never will be, or it is being closed.
 */
static bool _LoadROMs(void) {
    CTLSetWaiting(true);
    if (!ROMLoad("msx",romFiles,CTLUpdate)) return false;
    CTLSetWaiting(false);
    return true;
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
    if (!_LoadROMs()) return 1;
    static const CTLMENU menu = { MEN_ROWS,MEN_COLUMNS,MENIsOpen,MENGetSelected,MENGetText };
    CTLSetMenu(&menu);INPInitialise();
    static const uint8_t *roms[MSX_ROMS];
    for (int i = 0;i < MSX_ROMS;i++) roms[i] = romFiles[i].data;
    if (!MSXInitialise(roms)) { LOG("There isn't the memory");return 1; }
    SETLoad();
    _Options();
    _Setup();
    #ifdef CPU_DEBUGGER
    DBGSetIdle(CTLUpdate);                                                          // Commands work in the debugger too.
    #endif
    LOG("%s running : Print Screen the menu, Scroll Lock the debugger",MSXModelName(MSXGetModel()));
    MSXStartClock();
    #ifdef RUNTIME
    if (wavOption != NULL) MSXRecordSound(wavOption);
    #endif
    while (COMAppRunning()) {
        CTLUpdate();                                                                // Commands from control.py
        if (MENUpdate()) { COMUpdate();continue; }                                  // It is open : the MSX is stopped
        INPUpdate();
        const int next = MSXGetFrameCount() + 1;
        if (framesOption > 0 && next >= framesOption) MSXDrawNextFrame();
        const bool frame = MSXUpdate();
        if (frame && typeOption != NULL && next == typeAt) {
            static char text[512];
            _Unescape(text,typeOption,sizeof(text));
            MSXTypeText(text);
        }
        if (frame && framesOption > 0 && next >= framesOption) break;
        COMUpdate();
    }
    #ifdef RUNTIME
    MSXRecordSoundEnd();
    #endif
    if (screenshot != NULL && !_SavePicture()) return 1;
    if (dumpFile != NULL && !_SaveMemory()) return 1;
    return 0;
}
