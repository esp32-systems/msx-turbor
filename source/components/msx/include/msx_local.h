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
    uint8_t extra[4];                                                               // The R800's extra cycles for each byte, by 16K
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
uint8_t *MSXMapperBlock(int block);                                                 // 8K of its RAM, NULL if there isn't so much
int MSXMapperBlocks(void);
void MSXMapperWriteBlock(int block,uint16_t offset,uint8_t v);                      // (Unless it is protected)
void MSXMapperProtect(bool on);                                                     // The last 64K can't be written to
void MSXSlotExtra(MSXDEVICE *device,int extra);                                     // Set extra, for all of it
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
#define MSX_FAST_LINE_CYCLES (MSX_LINE_CYCLES * 3 / 2)                              // At 5.37MHz
#define MSX_ROM_EXTRA       (1)                                                     // The R800's extra cycles : the machine's ROMs
#define MSX_CART_EXTRA      (2)                                                     // and its cartridges
#define MSX_FIRST_LINE      (11)                                                    // Frame line shown as display line 0.

uint64_t MSXClock(void);                                                            // Z80 T-states (3.58MHz) since power on,
                                                                                    // whatever the CPU : the system's clock.
int MSXLineClock(void);                                                             // VDP clocks into the line (0-1367)
void MSXUpdateIRQ(void);                                                            // Work out the INT line again.
void MSXSelectCPU(bool r800,int lineCycles);                                        // From the next instruction
extern bool msxR800;                                                                // The R800 is running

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

//
//      The sound (msx_sound.c). A source adds n samples, at the output's rate, to mix. Whatever changes a
//      sound calls SNDCatchUp() first, which makes it all as far as now.
//
typedef void (*SOUNDSOURCE)(int32_t *mix,int n);
void SNDBufferInitialise(void);
void SNDClearSources(void);                                                         // A new machine : none
void SNDAddSource(SOUNDSOURCE source);                                              // (Once each)
void SNDCatchUp(void);

void VIDInitialise(void);                                                           // The VDP's lines on the display
void VIDOutputLine(int line);                                                       // Display line 0-239.
void VIDSkipDrawing(bool skip);                                                     // Work out the sprites' flags, but don't draw.

void RTCInitialise(const char *cmosName);                                           // RP5C01 ($B4/$B5)
void RTCReset(void);
void RTCSave(void);

bool TAPEInput(void);                                                               // The cassette input bit (PSG R14 bit 7)
void TAPEUpdate(void);                                                              // Once a frame
void TAPESetup(bool isGoing);                                                       // The BIOS's ROM has changed, or is going to
void TAPETrap(void);                                                                // ED FE, in the BIOS's tape routines

typedef enum {                                                                      // msx_roms.c has what they are
    ROM_MSX1,ROM_MSX2,ROM_MSX2SUB,ROM_MSX2DISK,
    ROM_MSX2P,ROM_MSX2PSUB,ROM_MSX2PDISK,ROM_MSX2PFM,ROM_MSX2PKANJI,ROM_MSX2PFIRM,
    ROM_KANJI,ROM_TURBOR,ROM_FMPAC,ROM_RS232,ROM_COUNT
} SYSTEMROM;
bool MSXLoadROMs(MSXMODEL model);
const uint8_t *MSXSystemROM(SYSTEMROM rom);                                         // One of them, or NULL
uint8_t *MSXSystemROMCopy(SYSTEMROM rom);                                           // The same, to be changed
uint32_t MSXSystemROMSize(SYSTEMROM rom);

int32_t MSXFileSize(const char *name);                                              // -1 if it isn't there
bool MSXReadFile(const char *name,bool (*part)(const uint8_t *data,uint32_t size));  // A long one, a piece at a time
bool MSXLoadInto(const char *name,uint8_t *data,uint32_t size);                     // A file that may not be there
#ifdef RUNTIME
#define MSX_OWN_DIRECTORY   ""
#else
#define MSX_OWN_DIRECTORY   "/msx-turbor/"                                                 // The rest of the card is for other things.
#endif


void FMInitialise(void);                                                            // MSX-MUSIC : the YM2413 on $7C, $7D (msx_fm.c)
void FMReset(void);
void FMWrite(uint16_t port,uint8_t value);                                          // Its ports

MSXDEVICE *PANCreateFirmware(const uint8_t *rom,uint32_t size,bool mirrored,const char *name);   // msx_panasonic.c
void PANInitialisePorts(bool canBeFast);
void PANReset(void);
void PANSave(void);
void KANInitialise(const uint8_t *rom);                                             // The kanji ROM ($D8-$DB)
void KANInitialiseSystem(bool isFlipped);                                           // $F3-$F5
void KANReset(bool cold);
void TRBInitialise(void);                                                           // msx_turbor.c
void TRBInsertROMs(const uint8_t *rom);
void TRBReset(bool asZ80);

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
MSXDEVICE *TC8566Create(const uint8_t *rom,uint32_t size);                          // Panasonic's

// *******************************************************************************************
//
//                                      Cartridges and sound
//
// *******************************************************************************************

void MSXCartridgesInsert(void);                                                     // Into the machine's slots
void MSXCartridgesSave(void);                                                       // Their battery RAM, if it has changed
void MSXWatchZero(void (*f)(uint8_t v));                                            // Tell it of every write to $0000 (NULL : nobody)
uint8_t SCCRead(uint16_t a);                                                        // Konami's sound chip (msx_scc.c)
void SCCWrite(uint16_t a,uint8_t v);
uint8_t SCCPlusRead(uint16_t a);
void SCCPlusWrite(uint16_t a,uint8_t v);
void SCCPlusMode(bool on);
void SCCReset(void);
void SCCEnable(void);
void DACInitialise(void);                                                           // An 8 bit sound output (msx_sound.c)
void DACWrite(uint8_t v);
void RS2Initialise(void);                                                           // The serial port, $80-$87 (msx_rs232.c)
void RS2Reset(void);
void RS2Update(void);
void RS2Remove(void);

void MDMWrite(uint8_t b);                                                           // msx_modem.c : for the RS-232 only
int MDMRead(void);
void MDMUpdate(void);
void MDMHangUp(void);
bool MDMHasCarrier(void);
