// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_module.h
//      Purpose :   The MSX : MSX1, MSX2, MSX2+ and turbo R machines, run a frame at a time.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "common_module.h"

//
//      The machines the menu offers. Each is a real machine's ROMs and slot layout, with
//      the V9958 as its VDP.
//
typedef enum _MSXModel {
    MSX_MSX1 = 0,                                                                   // Toshiba HX-10
    MSX_MSX2 = 1,                                                                   // Philips NMS 8250
    MSX_MSX2PLUS = 2,                                                               // Panasonic FS-A1WX
    MSX_TURBOR = 3,                                                                 // Panasonic FS-A1ST (R800)
    MSX_TURBOR_Z80 = 4,                                                             // FS-A1ST, started in Z80 mode
    MSX_MODELS = 5
} MSXMODEL;

#define MSX_DRIVES          (2)                                                     // Disk drives A: and B:
#define MSX_NAME_SIZE       (160)                                                   // Longest file name kept

bool MSXInitialise(MSXMODEL model);                                                 // Set up a machine, and reset it.
bool MSXSetModel(MSXMODEL model);                                                   // Change machine (ROMs loaded), reset.
MSXMODEL MSXGetModel(void);
const char *MSXModelName(MSXMODEL model);
void MSXReset(bool cold);                                                           // Reset : cold clears the RAM too.
void MSXRunFrame(void);                                                             // Run one frame (262 or 313 lines).
uint32_t MSXFrameMicroseconds(void);                                                // How long a frame is, in real time.
bool MSXIsFlatOut(void);                                                            // Running as fast as it can (no wait)
void MSXSetFlatOut(bool on);

uint8_t MSXPeek(uint16_t address);                                                  // Memory as the CPU sees it, no side effects

//
//      Media. File names are on the storage (SD card, or the runtime's storage directory),
//      or, in the runtime, a file on the PC.
//
bool MSXInsertCartridge(int slot,const char *name);                                 // Slot 0 or 1 (A, B) ; NULL : none. Resets.
const char *MSXGetCartridge(int slot);
bool MSXInsertDisk(int drive,const char *name);                                     // NULL : eject.
const char *MSXGetDisk(int drive);
bool MSXInsertTape(const char *name);                                               // .cas or .wav ; NULL : eject.
const char *MSXGetTape(void);
void MSXRewindTape(void);

bool MSXRecordSound(const char *name);                                              // Record the sound to a .wav (runtime)
void MSXRecordSoundEnd(void);                                                       // Finish it.

void MSXTypeText(const char *text);                                                 // Type it, \n is RETURN.
bool MSXMenuUpdate(void);                                                           // F12 menu : true while it is open.

uint8_t *MSXLoadFile(const char *name,uint32_t *size);                              // A whole file (malloc'd), or NULL
bool MSXWriteFile(const char *name,uint32_t offset,const uint8_t *data,uint32_t size);
bool MSXSaveFile(const char *name,const uint8_t *data,uint32_t size);               // Create / replace a whole file

extern uint64_t msxTimeCPU,msxTimeVideo,msxTimeOther,msxTimeDraw;                               // Time spent (microseconds), for the log.
