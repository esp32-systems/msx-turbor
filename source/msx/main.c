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

static const char *const machineNames[MSX_MODELS] = { "msx1","msx2","msx2+","turbor","turbor-z80" };    // -machine's
static const char *machineOption = NULL,*typeOption = NULL,*screenshot = NULL,*dumpFile = NULL;
static const char *tapeOption = NULL;
static bool realTapeOption = false,modemOption = false;
static const char *cartOption[2] = { NULL,NULL },*diskOption[2] = { NULL,NULL };
static int framesOption = 0,typeAt = 300,speedOption = -1;
static int memoryOption = 0;
static bool r800Option = false,firmwareOption = false;
#ifdef RUNTIME
static const char *wavOption = NULL;                                                // -wav <file> : record the sound
#endif

/**
 * @brief      -load <file> : a cartridge, a disk or a tape, as its extension says.
 */
static void _LoadOption(const char *name) {
    const char *dot = strrchr(name,'.');
    if (dot != NULL && (strcasecmp(dot,".dsk") == 0 || strcasecmp(dot,".di1") == 0 || strcasecmp(dot,".di2") == 0)) diskOption[0] = name;
    else if (dot != NULL && (strcasecmp(dot,".cas") == 0 || strcasecmp(dot,".wav") == 0)) tapeOption = name;
    else cartOption[0] = name;
}

/**
 * @brief      Read the command line (the runtime's ; the board has none).
 */
static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (strcmp(option,"-r800") == 0) r800Option = true;
        if (strcmp(option,"-firmware") == 0) firmwareOption = true;
        if (strcmp(option,"-realtape") == 0) realTapeOption = true;
        if (strcmp(option,"-modem") == 0) modemOption = true;
        if (value == NULL) continue;
        if (strcmp(option,"-memory") == 0) memoryOption = atoi(value);
        if (strcmp(option,"-machine") == 0) machineOption = value;
        if (strcmp(option,"-load") == 0) _LoadOption(value);
        if (strcmp(option,"-cart") == 0 || strcmp(option,"-carta") == 0) cartOption[0] = value;
        if (strcmp(option,"-cartb") == 0) cartOption[1] = value;
        if (strcmp(option,"-disk") == 0 || strcmp(option,"-diska") == 0) diskOption[0] = value;
        if (strcmp(option,"-diskb") == 0) diskOption[1] = value;
        if (strcmp(option,"-tape") == 0) tapeOption = value;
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
    if (speedOption >= 0) MSXSetSpeed(speedOption);
    if (realTapeOption) MSXSetTapeFast(false);
    if (modemOption) MDMSetOn(true);
    for (int i = 0;i < 2;i++) {
        static const char *const known[][2] = { { "fmpac","fmpac.rom" },{ "rs232","rs232.rom" } };
        char where[MSX_PATH_SIZE];
        const char *name = cartOption[i];
        if (name == NULL) continue;
        for (int k = 0;k < 2;k++) if (strcasecmp(name,known[k][0]) == 0 && MSXFindROM(known[k][1],where,sizeof(where))) name = where;
        if (strcasecmp(name,"scc+") == 0) name = MSX_SOUND_CARTRIDGE;
        MSXInsertCartridge(i,name);
    }
    for (int i = 0;i < 2;i++) if (diskOption[i] != NULL) MSXInsertDisk(i,diskOption[i]);
    if (tapeOption != NULL) MSXInsertTape(tapeOption);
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
 * @brief      The machine to start : the command line's, else the settings', else the first one that has its ROMs.
 */
static MSXMODEL _FirstModel(void) {
    MSXMODEL model = SETGetModel();
    if (machineOption != NULL) {
        for (int i = 0;i < MSX_MODELS;i++) if (strcasecmp(machineOption,machineNames[i]) == 0) return (MSXMODEL)i;
        LOG("There is no machine %s : it can be msx1, msx2, msx2+, turbor or turbor-z80",machineOption);
    }
    for (int i = 0;i < MSX_MODELS && MSXMissingROM(model) != NULL;i++) if (MSXMissingROM((MSXMODEL)i) == NULL) model = (MSXMODEL)i;
    return model;
}

/**
 * @brief      Set up a machine. If it needs ROMs that aren't there, it waits until they all are.
 *
 * @return     false if they never will be, or it is being closed.
 */
static bool _StartMachine(MSXMODEL model) {
    if (MSXMissingROM(model) != NULL) {
        static ROMFILE needed[8];
        for (int i = 0;(needed[i].name = MSXNeededROM(model,i,&needed[i].size)) != NULL;i++) { }
        CTLSetWaiting(true);
        if (!ROMLoad("msx-turbor",needed,CTLUpdate)) return false;
        CTLSetWaiting(false);
        for (int i = 0;needed[i].name != NULL;i++) ROMFree(&needed[i]);             // (It reads them itself.)
    }
    return MSXSetModel(model);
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
    static const CTLMENU menu = { MEN_ROWS,MEN_COLUMNS,MENIsOpen,MENGetSelected,MENGetText };
    CTLSetMenu(&menu);INPInitialise();
    MSXInitialise();
    _Options();
    SETLoad();
    if (r800Option) MSXSetR800(true);
    if (firmwareOption) MSXSetFirmware(true);
    if (memoryOption > 0) MSXSetMemory(memoryOption);
    if (!_StartMachine(_FirstModel())) return 1;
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
