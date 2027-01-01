// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      settings.c
//      Purpose :   Keeps the menu's settings in a file on the storage.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The file is msx.cfg : a line for each, its name and a number. A line that isn't known,
//      or a number that can't be, is ignored. It is written when the menu closes, if something was
//      changed. The command line's options are used after it is read, and aren't kept.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu.h"
#include "msx_module.h"
#include "storage_module.h"

#ifdef RUNTIME
#define FILE_NAME       "/msx.cfg"
#else
#define FILE_NAME       "/software/msx-turbor/msx.cfg"                              // The rest of the card is for other things.
#endif
#define FILE_SIZE       (512)                                                       // The most that is read

static MSXMODEL firstModel = MSX_MSX1;                                              // The one in the file

MSXMODEL SETGetModel(void) { return firstModel; }

static int _GetMachine(void) { return MSXGetModel(); }
static void _SetMachine(int model) { firstModel = (MSXMODEL)model; }                // (main.c starts it, if it has its ROMs)
static int _GetFirmware(void) { return MSXHasFirmware(); }
static void _SetFirmware(int on) { MSXSetFirmware(on != 0); }
static int _GetR800(void) { return MSXWantsR800(); }
static void _SetR800(int on) { MSXSetR800(on != 0); }

static int _GetTape(void) { return MSXIsTapeFast(); }
static void _SetTape(int on) { MSXSetTapeFast(on != 0); }

static const struct {
    const char *name;
    int low,high;                                                                   // What it can be
    int (*get)(void);
    void (*set)(int value);
} settings[] = {
    { "machine",0,MSX_MODELS - 1,_GetMachine,_SetMachine },                         // In MSXMODEL's order
    { "r800",0,1,_GetR800,_SetR800 },                                               // Not the Z80, but in a turbo R
    { "memory",0,4096,MSXGetMemory,MSXSetMemory },                                  // At least this, in K
    { "firmware",0,1,_GetFirmware,_SetFirmware },                                   // Panasonic's own programs
    { "fasttape",0,1,_GetTape,_SetTape },                                           // Tapes load quickly
    { "modem",0,1,MDMIsOn,MDMSetOn },                                               // On the RS-232, not the connector
    { "speed",0,MSX_MAX_SPEED,MSXGetSpeed,MSXSetSpeed }                             // Times real speed, 0 for flat out
};

#define SETTINGS        ((int)(sizeof(settings) / sizeof(settings[0])))

/**
 * @brief      Read the settings, if there are any. The storage must have been started.
 */
void SETLoad(void) {
    char data[FILE_SIZE+1],name[16];
    int value;
    int32_t h = STGIsAvailable() ? FSOpenMode(FILE_NAME,FSMODE_READ) : -1;
    if (h < 0) return;
    int32_t size = FSRead(h,data,FILE_SIZE);
    FSClose(h);
    data[size < 0 ? 0 : size] = '\0';
    for (char *line = strtok(data,"\r\n");line != NULL;line = strtok(NULL,"\r\n")) {
        if (sscanf(line,"%15s %d",name,&value) != 2) continue;
        for (int i = 0;i < SETTINGS;i++) {
            if (strcmp(name,settings[i].name) == 0 && value >= settings[i].low && value <= settings[i].high) settings[i].set(value);
        }
    }
}

/**
 * @brief      Write the settings.
 *
 * @return     false if they can't be.
 */
bool SETSave(void) {
    char data[FILE_SIZE];
    int size = 0;
    for (int i = 0;i < SETTINGS;i++) size += snprintf(data + size,sizeof(data) - size,"%s %d\n",settings[i].name,settings[i].get());
    #ifndef RUNTIME
    if (STGIsAvailable()) FSCreateDirectory("/software"),FSCreateDirectory("/software/msx-turbor");
    #endif
    int32_t h = STGIsAvailable() ? FSOpenMode(FILE_NAME,FSMODE_WRITE | FSMODE_CREATE) : -1;
    if (h < 0) return false;
    bool ok = FSWrite(h,data,size) == size;
    return FSClose(h) >= 0 && ok;
}
