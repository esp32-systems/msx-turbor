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
bool MSXFindROM(const char *name,char *where,int size);                             // A cartridge's, with the machines' : false if it isn't there
#define MSX_SOUND_CARTRIDGE "Konami's sound cartridge"                              // A cartridge that has no file
#define MSX_PATH_SIZE       (1100)                                                  // One found by MSXFindROM()
#define MSX_NAME_SIZE       (256)                                                   // Longest file name kept

void MSXInitialise(void);                                                           // Before anything else
bool MSXSetModel(MSXMODEL model);                                                   // Change machine, and reset. false : no ROMs for it
const char *MSXMissingROM(MSXMODEL model);                                          // The first file it needs that isn't there, or NULL
const char *MSXNeededROM(MSXMODEL model,int n,uint32_t *size);                      // The nth that it needs, and its size
MSXMODEL MSXGetModel(void);
const char *MSXModelName(MSXMODEL model);
void MSXReset(bool cold);                                                           // Reset : cold clears the RAM too.
void MSXRunFrame(bool draw);                                                        // Run one frame (262 or 313 lines).
uint32_t MSXGetFrameCount(void);                                                    // Frames run since it started
int MSXFrameLines(void);                                                            // 262 or 313
void MSXSetR800(bool on);                                                           // The R800, not the Z80 : it is reset.
bool MSXHasR800(void);                                                              // It has (a turbo R does)
bool MSXWantsR800(void);                                                            // What MSXSetR800() was given
void MSXSetFirmware(bool on);                                                       // The Panasonics' own programs, that start first
bool MSXHasFirmware(void);
void MSXSetMemory(int kilobytes);                                                   // More than it has, 0 for what it has : it is reset
int MSXGetMemory(void);
bool MSXIsReady(void);                                                              // A machine has been set up
uint32_t MSXFrameMicroseconds(void);                                                // How long a frame is, in real time.

uint8_t MSXPeek(uint16_t address);                                                  // Memory as the CPU sees it, no side effects
void MSXPoke(uint16_t address,uint8_t data);                                        // (RAM only)
int MSXGetPage(int page);                                                           // The slot in a 16K page : primary x 4 + secondary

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
bool MSXTapeIsTurning(void);
int MSXTapePosition(void);                                                          // 0-100
void MDMSetOn(int on);                                                              // The RS-232 has a modem (msx_modem.c), not the connector
int MDMIsOn(void);
void MSXSetTapeFast(bool on);                                                       // As fast as it can be, or as a real one
bool MSXIsTapeFast(void);
bool MSXTapeIsLoading(void);                                                        // A program's own loader is reading it, quickly

bool MSXRecordSound(const char *name);                                              // Record the sound to a .wav (runtime)
void MSXRecordSoundEnd(void);                                                       // Finish it.

void MSXTypeText(const char *text);                                                 // Type it, \n is RETURN.
int MSXTypingLeft(void);                                                            // Characters still to type
void MSXKeyboardWait(void);                                                         // Ignore the keys down now, until they go up
void MSXHoldJoystick(int player,uint8_t buttons,int frames);                        // Up 1, down 2, left 4, right 8, A 10, B 20
void MSXClearSound(void);                                                           // Drop what hasn't been played
void MSXRedrawAll(void);                                                            // (Something has been drawn over it.)

uint8_t *MSXLoadFile(const char *name,uint32_t *size);                              // A whole file (malloc'd), or NULL
bool MSXWriteFile(const char *name,uint32_t offset,const uint8_t *data,uint32_t size);
bool MSXSaveFile(const char *name,const uint8_t *data,uint32_t size);               // Create / replace a whole file

extern uint64_t msxTimeCPU,msxTimeVideo,msxTimeOther,msxTimeDraw;                   // Microseconds spent, ever. Draw is on core 1.
extern uint64_t msxTStates;                                                         // Run, ever

//
//      Running it at the right speed (msx_run.c)
//
#define MSX_MAX_SPEED       (16)                                                    // Times real speed ; 0 is flat out
bool MSXUpdate(void);                                                               // Run a frame if it is time : true if it did
void MSXSetSpeed(int times);                                                        // 1-16 ; 0 flat out
int MSXGetSpeed(void);
void MSXPause(bool on);
bool MSXIsPaused(void);
void MSXRunFrames(uint32_t frames);                                                 // Run them, then pause
uint32_t MSXFramesLeft(void);
uint32_t MSXGetFramesDrawn(void);                                                   // Ever
void MSXDrawNextFrame(void);                                                        // Whatever the speed (a screenshot)
void MSXStartClock(void);                                                           // Time starts again from now
const char *MSXBuildCommit(void);
