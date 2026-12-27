// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_local.h
//      Purpose :   The MSX's parts : shared between its source files.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "msx_module.h"
#include "storage_module.h"
#include "vdp_module.h"
#include "z80_module.h"

#define FS_NAME_SIZE        MSX_NAME_SIZE

// *******************************************************************************************
//
//                                      Slots and devices
//
// *******************************************************************************************
//
//      Memory is 8 pages of 8K. A device in a slot gives, for each page, a pointer to read
//      from and one to write to ; NULL means its read() or write() is called for each access
//      instead (registers in its address space, bank switching ...). Whenever what it shows
//      changes it calls MSXRemap().
//
typedef struct _MSXDevice MSXDEVICE;
struct _MSXDevice {
    const char *name;
    void (*map)(MSXDEVICE *d,int page,uint8_t **rd,uint8_t **wr);                   // The page's pointers.
    uint8_t (*read)(MSXDEVICE *d,uint16_t a);                                       // Access through functions
    void (*write)(MSXDEVICE *d,uint16_t a,uint8_t v);
    void (*reset)(MSXDEVICE *d);                                                    // On reset (may be NULL)
    uint8_t (*peek)(MSXDEVICE *d,uint16_t a);                                       // Read without side effects (NULL : read)
    void *context;                                                                  // The device's own.
    uint8_t *data;                                                                  // ROM / RAM, for the simple devices
    uint32_t size;
    uint16_t base;                                                                  // Where it starts (ROM)
    uint8_t extra;                                                                  // The R800's extra cycles for each byte
};

extern uint8_t *msxEmpty;                                                           // 8K of $FF : nothing there
extern uint8_t *msxDiscard;                                                         // 8K that writes go to, unseen

void MSXSlotsReset(void);                                                           // All slots to 0, devices reset.
void MSXSlotsClear(void);                                                           // Take every device out.
void MSXSlotInsert(int primary,int secondary,MSXDEVICE *device);                    // secondary -1 : not expanded.
void MSXSlotExpand(int primary,bool expanded);
MSXDEVICE *MSXSlotDevice(int primary,int secondary);
void MSXRemap(void);                                                                // Work out the page pointers again.
void MSXSetPrimarySlots(uint8_t value);                                             // Port $A8
uint8_t MSXGetPrimarySlots(void);
void MSXGetPageSlot(int page16,int *primary,int *secondary);                        // The slot shown in a 16K page.

MSXDEVICE *MSXCreateROM(const char *name,const uint8_t *data,uint32_t size,uint16_t base);// ROM from base (mirrors none)
MSXDEVICE *MSXCreateRAM(const char *name,uint32_t size);                            // Plain RAM, from the top down
MSXDEVICE *MSXCreateMapper(const char *name,int kilobytes);                         // Memory mapper RAM ($FC-$FF)
void MSXMapperClear(void);
uint8_t *MSXDeviceRAM(MSXDEVICE *d);

// *******************************************************************************************
//
//                                          I/O ports
//
// *******************************************************************************************

typedef uint8_t (*MSXINFUNCTION)(uint16_t port);
typedef void (*MSXOUTFUNCTION)(uint16_t port,uint8_t value);

void MSXIOClear(void);                                                              // No devices on the ports.
void MSXIORegister(int port,int count,MSXINFUNCTION in,MSXOUTFUNCTION out);         // (either may be NULL)
uint8_t MSXIn(uint16_t port);
void MSXOut(uint16_t port,uint8_t value);

// *******************************************************************************************
//
//                                          Timing
//
// *******************************************************************************************

#define MSX_CLOCK_HZ        (3579545)                                               // The Z80's clock
#define MSX_LINE_CYCLES     (228)                                                   // Z80 T-states a line (1368 VDP clocks / 6)
#define MSX_FIRST_LINE      (11)                                                    // Frame line shown as display line 0.

uint64_t MSXClock(void);                                                            // Z80 T-states (3.58MHz) since power on,
                                                                                    // whatever the CPU : the system's clock.
int MSXLineClock(void);                                                             // VDP clocks into the line (0-1367)
void MSXUpdateIRQ(void);                                                            // Work out the INT line again.
extern bool msxR800;                                                                // The R800 is running (turbo R)

// *******************************************************************************************
//
//                                          The parts
//
// *******************************************************************************************

void PPIInitialise(bool japanese);                                                  // 8255 and the keyboard ($A8-$AB)
void PPIReset(void);
void PPIUpdateKeyboard(void);                                                       // Once a frame : read the PC keyboard.
bool PPICassetteMotor(void);
bool PPICassetteOutput(void);
bool PPIKeyClick(void);
void PPIHoldKey(int row,int bit,bool down);                                         // Keep a key down (turbo R Z80 boot)
uint8_t PPIJoystick(int port);                                                      // Joystick port 0/1 : 0 bits pressed
                                                                                    // (up,down,left,right,A,B)
void PSGInitialise(bool japanese);                                                  // AY-3-8910 ($A0-$A2)
void PSGReset(void);
int16_t PSGSample(void);                                                            // The next sample (at the output rate)

void SNDBufferInitialise(void);                                                     // The sound, a line at a time.
void SNDBufferLine(void);                                                           // A line's worth of samples.
void SNDBufferSetRate(int linesPerSecond);

void VIDInitialise(void);                                                           // The VDP's lines on the display
void VIDOutputLine(int line);                                                       // Display line 0-239.
void VIDSkipDrawing(bool skip);                                                     // Work out the sprites' flags, but don't draw.

void RTCInitialise(const char *cmosName);                                           // RP5C01 ($B4/$B5)
void RTCReset(void);
void RTCSave(void);

bool TAPEInput(void);                                                               // The cassette input bit (PSG R14 bit 7)
void TAPEUpdate(void);                                                              // Once a line.
void TAPETrap(void);                                                                // ED FE, in the BIOS's tape routines

typedef enum { ROM_MSX1,ROM_MSX2,ROM_MSX2SUB,ROM_MSX2DISK } SYSTEMROM;
#define ROM_BIOS_SIZE       (0x8000)                                                // The first two
#define ROM_OTHER_SIZE      (0x4000)                                                // and the others
const uint8_t *MSXSystemROM(SYSTEMROM rom);                                         // One of them, in quick RAM if there is room
void MSXSetSystemROMs(const uint8_t *const *roms);
void MSXSystemROMsRelease(void);                                                    // (The machine has gone.)
int R800ExecuteInstructions(int cycles);                                            // msx_r800.c
int R800CyclesDone(void);
void R800Reset(void);

// *******************************************************************************************
//
//                                          Disks
//
// *******************************************************************************************

#define SECTOR_SIZE         (512)

typedef struct _MSXDrive {
    uint8_t     *image;                                                             // NULL : no disk
    uint32_t    size;
    char        name[MSX_NAME_SIZE];
    int         tracks,sides,sectors;
    int         head;                                                               // The track the head is on
    bool        changed;                                                            // Disk change flag
    bool        writeProtected;
} MSXDRIVE;

extern MSXDRIVE msxDrives[MSX_DRIVES];
int32_t DSKSectorOffset(MSXDRIVE *d,int track,int side,int sector);                 // In the image, -1 if not there
void DSKWriteBack(MSXDRIVE *d,uint32_t offset,uint32_t size);                       // Written : to the file.

MSXDEVICE *WD2793Create(const uint8_t *rom,uint32_t romSize);                       // Philips style disk interface
void WD2793Reset(void);

// *******************************************************************************************
//
//                                      Cartridges and sound
//
// *******************************************************************************************

void MSXCartridgesInsert(void);                                                     // Into the machine's slots
typedef int16_t (*SOUNDSOURCE)(void);
void SNDBufferAddSource(SOUNDSOURCE source);                                        // Another sound (at the output rate)
