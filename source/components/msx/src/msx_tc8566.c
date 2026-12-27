// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_tc8566.c
//      Purpose :   The TC8566AF floppy controller, of Panasonic's MSX2+ and turbo R.
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A uPD765 (as a PC has), written from its data sheet. A command is written a byte at a time, then its data goes
//      through the data register, then it gives the result.
//
//                      MSX2+       turbo R
//          $7FF0       -           the 16K bank of the ROM seen at $4000 (the disk BASIC, and MSX-DOS 2)
//          $7FF1       -           reading, bits 4 and 5 are 0 if the disk in A: or B: has been changed
//          the drive   $7FF8       $7FF2 : bits 0-1 which, bit 2 is 0 to reset it, bits 4-7 the motors
//          control     $7FF9       $7FF3 : bit 0 ends a transfer
//          status      $7FFA       $7FF4
//          data        $7FFB       $7FF5
//
//      As with the WD2793 everything is done at once, with no timing.
//
// *******************************************************************************************

#include "msx_local.h"

#define ST_BUSY         (0x10)                                                      // Main status : in a command
#define ST_EXECUTING    (0x20)
#define ST_TO_CPU       (0x40)                                                      // It has a byte, not wants one
#define ST_READY        (0x80)

#define SR0_FAILED      (0x40)
#define SR0_INVALID     (0x80)
#define SR0_SEEK_END    (0x20)
#define SR0_NOT_READY   (0x08)
#define SR1_NO_ID       (0x01)
#define SR1_PROTECTED   (0x02)
#define SR1_NO_DATA     (0x04)

typedef enum { IDLE,COMMAND,READING,WRITING,FORMATTING,RESULT } PHASE;

static PHASE phase;
static uint8_t command[9],result[7];
static int commandSize,resultSize,position;
static uint8_t *data;                                                               // The sector being read or written
static int32_t dataOffset;                                                          // Where it is in the image
static uint8_t formatID[4];
static int formatLeft;
static uint8_t seekResult[4],headTrack[4];                                          // By drive. The result is 0 when it has been read
static uint8_t driveReg,controlReg,romBank;

static const uint8_t *diskROM;
static int diskBanks;
static uint16_t registers;                                                          // Where the drive's is

/**
 * @return     The drive that a command is for, or NULL if it has no disk.
 */
static MSXDRIVE *_Drive(void) {
    const int n = command[1] & 3;
    return (n < MSX_DRIVES && msxDrives[n].image != NULL) ? &msxDrives[n] : NULL;
}

static int _Side(void) { return (command[1] >> 2) & 1; }

/**
 * @brief      End a command that gives the usual 7 bytes.
 */
static void _Result(uint8_t st0,uint8_t st1) {
    result[0] = st0 | (command[1] & 7);result[1] = st1;result[2] = 0;
    for (int i = 0;i < 4;i++) result[3 + i] = command[2 + i];                       // C H R N
    phase = RESULT;resultSize = 7;position = 0;
}

static void _ResultByte(uint8_t v) { phase = RESULT;resultSize = 1;position = 0;result[0] = v; }

/**
 * @brief      Start on the sector that the command has in C H R N.
 */
static void _Sector(PHASE to) {
    MSXDRIVE *d = _Drive();
    dataOffset = (command[2] == d->head) ? DSKSectorOffset(d,d->head,_Side(),command[4]) : -1;
    if (dataOffset < 0) { _Result(SR0_FAILED,SR1_NO_DATA);return; }
    data = d->image + dataOffset;
    phase = to;position = 0;
}

/**
 * @brief      The last byte of a sector : go on to the next, unless it was the last.
 */
static void _SectorDone(void) {
    const PHASE was = phase;
    if (was == WRITING) DSKWriteBack(_Drive(),dataOffset,SECTOR_SIZE);
    if (command[4]++ != command[6]) { _Sector(was);return; }
    command[4] = 1;command[2]++;
    _Result(0,0);                                                                   // (The chip would wait here a little for it to be
                                                                                    // ended, as the ROM does next, or give an error.)
}

/**
 * @brief      The end, from the control register.
 */
static void _Terminate(void) {
    if (phase == READING || phase == WRITING) {
        if (phase == WRITING && position > 0) DSKWriteBack(_Drive(),dataOffset,SECTOR_SIZE);
        if (position > 0) command[4]++;
        _Result(0,0);
    } else if (phase == FORMATTING) _Result(0,0);
}

static void _Seek(int drive,int track) {
    headTrack[drive] = track;
    seekResult[drive] = SR0_SEEK_END | drive;
    if (drive < MSX_DRIVES) msxDrives[drive].head = (track > 83) ? 83 : track;
}

static int _CommandSize(uint8_t c) {
    switch (c & 0x1F) {
        case 0x02: case 0x05: case 0x06: case 0x09: case 0x0C: case 0x11: case 0x19: case 0x1D: return 9;
        case 0x0D: return 6;
        case 0x03: case 0x0F: return 3;
        case 0x04: case 0x07: case 0x0A: return 2;
    }
    return 1;
}

/**
 * @brief      All of a command has been written.
 */
static void _Execute(void) {
    const int code = command[0] & 0x1F,n = command[1] & 3;
    MSXDRIVE *d = _Drive();
    phase = IDLE;
    switch (code) {
        case 0x06: case 0x0C: case 0x02:                                            // READ DATA
        case 0x05: case 0x09:                                                       // WRITE DATA
            STGLoading();
            if (d == NULL) { _Result(SR0_FAILED | SR0_NOT_READY,0);break; }
            if (code & 1 && d->writeProtected) { _Result(SR0_FAILED,SR1_PROTECTED);break; }
            _Sector((code & 1) ? WRITING : READING);
            break;
        case 0x0A:                                                                  // READ ID
            if (d == NULL) { _Result(SR0_FAILED | SR0_NOT_READY,0);break; }
            command[2] = d->head;command[3] = _Side();command[4] = 1;command[5] = 2;
            if (DSKSectorOffset(d,d->head,_Side(),1) < 0) _Result(SR0_FAILED,SR1_NO_ID); else _Result(0,0);
            break;
        case 0x0D:                                                                  // FORMAT TRACK : N, sectors, gap, filler
            STGLoading();
            if (d == NULL) { _Result(SR0_FAILED | SR0_NOT_READY,0);break; }
            if (d->writeProtected) { _Result(SR0_FAILED,SR1_PROTECTED);break; }
            phase = FORMATTING;position = 0;formatLeft = command[3];
            break;
        case 0x07: _Seek(n,0);break;                                                // RECALIBRATE
        case 0x0F: _Seek(n,command[2]);break;                                       // SEEK
        case 0x03: break;                                                           // SPECIFY : its times
        case 0x04:                                                                  // SENSE DEVICE STATUS
            _ResultByte((command[1] & 7) | (headTrack[n] == 0 ? 0x10 : 0) | (d != NULL ? 0x28 : 0x08) |
                        (d != NULL && d->writeProtected ? 0x40 : 0));
            break;
        case 0x08:                                                                  // SENSE INTERRUPT STATUS
            _ResultByte(SR0_INVALID);
            for (int i = 0;i < 4;i++) if (seekResult[i] != 0) {
                result[0] = seekResult[i];result[1] = headTrack[i];resultSize = 2;
                seekResult[i] = 0;
                break;
            }
            break;
        case 0x10: _ResultByte(0x90);break;                                         // VERSION
        default: _ResultByte(SR0_INVALID);break;
    }
}

static void _FormatByte(uint8_t v) {
    MSXDRIVE *d = _Drive();
    formatID[position++] = v;
    if (position < 4) return;
    position = 0;
    const int32_t offset = DSKSectorOffset(d,d->head,_Side(),formatID[2]);
    if (offset >= 0) { memset(d->image + offset,command[5],SECTOR_SIZE);DSKWriteBack(d,offset,SECTOR_SIZE); }
    if (--formatLeft <= 0) _Result(0,0);
}

static void _DataOut(uint8_t v) {
    switch (phase) {
        case IDLE:
            command[0] = v;position = 1;commandSize = _CommandSize(v);
            phase = COMMAND;
            if (commandSize == 1) { command[1] = 0;_Execute(); }
            break;
        case COMMAND:
            command[position++] = v;
            if (position == commandSize) _Execute();
            break;
        case WRITING:
            data[position++] = v;
            if (position == SECTOR_SIZE) _SectorDone();
            break;
        case FORMATTING: _FormatByte(v);break;
        default: break;
    }
}

static uint8_t _DataIn(void) {
    uint8_t v = 0xFF;
    if (phase == READING) {
        v = data[position++];
        if (position == SECTOR_SIZE) _SectorDone();
    } else if (phase == RESULT) {
        v = result[position++];
        if (position == resultSize) phase = IDLE;
    }
    return v;
}

static uint8_t _Status(void) {
    static const uint8_t status[] = { ST_READY,ST_READY | ST_BUSY,ST_READY | ST_BUSY | ST_EXECUTING | ST_TO_CPU,
        ST_READY | ST_BUSY | ST_EXECUTING,ST_READY | ST_BUSY | ST_EXECUTING,ST_READY | ST_BUSY | ST_TO_CPU };
    return status[phase];
}

// *******************************************************************************************
//
//                                      The slot device
//
// *******************************************************************************************

static void _Map(MSXDEVICE *d,int page,uint8_t **rd,uint8_t **wr) {
    *rd = msxEmpty;*wr = msxDiscard;
    if (page == 2) *rd = (uint8_t *)diskROM + romBank * 0x4000;
    if (page == 3 || page == 5) { *rd = NULL;*wr = NULL; }                          // With the registers, which are at $BFF0 too
}

static uint8_t _Peek(MSXDEVICE *d,uint16_t a) { return (a >= 0x8000) ? 0xFF : diskROM[romBank * 0x4000 + (a & 0x3FFF)]; }

static uint8_t _Read(MSXDEVICE *d,uint16_t address) {
    const uint16_t a = (address & 0x3FFF) | 0x4000;
    if (a >= 0x7FF0 && diskBanks > 1) {
        if (a == 0x7FF0) return romBank;
        if (a == 0x7FF1) {
            const uint8_t v = 0x33 & ~(msxDrives[0].changed ? 0x10 : 0) & ~(msxDrives[1].changed ? 0x20 : 0);
            msxDrives[driveReg & 1].changed = false;
            return v;
        }
    }
    if (a == registers + 2) return _Status();
    if (a == registers + 3) return _DataIn();
    return _Peek(d,address);
}

static void _Write(MSXDEVICE *d,uint16_t address,uint8_t v) {
    const uint16_t a = (address & 0x3FFF) | 0x4000;
    if (a == 0x7FF0 && diskBanks > 1) { romBank = v & (diskBanks - 1);MSXRemap(); }
    if (a == registers) {
        driveReg = v;
        if (v & 0xF0) STGLoading();
        if ((v & 4) == 0) phase = IDLE;
    }
    if (a == registers + 1) { controlReg = v;if (v & 1) _Terminate(); }
    if (a == registers + 3) _DataOut(v);
}

static void _Reset(MSXDEVICE *d) {
    phase = IDLE;romBank = 0;driveReg = controlReg = 0;
    memset(seekResult,0,sizeof(seekResult));memset(headTrack,0,sizeof(headTrack));
}

/**
 * @brief      The disk interface, for a slot : its ROM, and the controller.
 *
 * @param[in]  rom    The ROM
 * @param[in]  size   16K, or 64K for the turbo R's
 */
MSXDEVICE *TC8566Create(const uint8_t *rom,uint32_t size) {
    static MSXDEVICE device;
    memset(&device,0,sizeof(device));
    device.name = "Disk";
    device.map = _Map;device.read = _Read;device.write = _Write;device.peek = _Peek;device.reset = _Reset;
    diskROM = rom;diskBanks = size / 0x4000;
    registers = (diskBanks > 1) ? 0x7FF2 : 0x7FF8;
    _Reset(&device);
    return &device;
}
