// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_wd2793.c
//      Purpose :   The WD2793 floppy controller, as the Philips disk interface has it (the
//                  NMS 8250's, and the MSX1's disk option).
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Based on enterprise-plus's WD1770 (the same command set). The disk ROM is at
//      $4000-$7FFF, with the interface's registers over its top :
//
//          $7FF8   status (read) / command (write)     $7FF9   track
//          $7FFA   sector                              $7FFB   data
//          $7FFC   bit 0 : the side
//          $7FFD   bits 0-1 : the drive (0 A:, 1 B:), bit 7 the motor
//          $7FFF   read : bit 6 clear when INTRQ, bit 7 clear when DRQ
//
//      The controller is emulated as far as the software sees it : a command is done at
//      once, its data a byte at a time through the data register, with no timing.
//
// *******************************************************************************************

#include "storage_module.h"
#include "msx_local.h"

static uint8_t status,trackReg,sectorReg,dataReg,command;
static bool intrq,drq;
static bool stepIn = true;
static int selected = 0,side = 0;
static uint8_t sideReg,driveReg;
static uint64_t motorOffAt;

enum { XFER_NONE,XFER_READ,XFER_WRITE,XFER_ADDRESS,XFER_FORMAT };
static int transfer = XFER_NONE;
static uint8_t *transferData;
static int transferPos,transferSize;
static uint32_t transferOffset;
static bool multiple;
static uint8_t addressBytes[6];

static uint8_t formatId[4];
static int formatState,formatMarks,formatCount;
static uint32_t formatTarget;

static const uint8_t *diskROM;
static uint32_t diskROMSize;

void WD2793Reset(void) {
    selected = 0;side = 0;sideReg = driveReg = 0;
    status = 0;trackReg = 0;sectorReg = 1;dataReg = 0;command = 0;
    intrq = drq = false;transfer = XFER_NONE;
}

// *******************************************************************************************
//
//                                      The controller
//
// *******************************************************************************************

static MSXDRIVE *_Drive(void) {
    return (msxDrives[selected].image != NULL) ? &msxDrives[selected] : NULL;
}

static void _MotorOn(void) {
    STGLoading();
    motorOffAt = MSXClock() + MSX_CLOCK_HZ * 2;
}

static bool _MotorIsOn(void) {
    return MSXClock() < motorOffAt;
}

static void _Finish(uint8_t flags) {
    status = (status & ~0x03) | flags;
    drq = false;
    transfer = XFER_NONE;
    intrq = true;
}

static bool _StartSector(int mode) {
    MSXDRIVE *d = _Drive();
    if (d == NULL || trackReg != d->head) return false;                             // (The ID's track must match.)
    int32_t offset = DSKSectorOffset(d,d->head,side,sectorReg);
    if (offset < 0) return false;
    transfer = mode;
    transferData = d->image + offset;transferOffset = offset;
    transferPos = 0;transferSize = SECTOR_SIZE;
    drq = true;
    status |= 0x02;
    return true;
}

static void _Move(MSXDRIVE *d,int move) {
    if (d == NULL) return;
    d->head += move;
    if (d->head < 0) d->head = 0;
    if (d->head > 83) d->head = 83;
}

//
//      Type I : restore, seek, step. The head moves at once.
//
static void _TypeI(uint8_t n) {
    MSXDRIVE *d = _Drive();
    status = 0x21;                                                                  // Head loaded, busy
    if ((n & 0xF0) == 0x00) {                                                       // RESTORE
        trackReg = 0;
        if (d != NULL) d->head = 0;
    } else if ((n & 0xF0) == 0x10) {                                                // SEEK, to the data register
        int move = dataReg - trackReg;
        trackReg = dataReg;
        _Move(d,move);
    } else {                                                                        // STEP, STEP IN, STEP OUT
        if ((n & 0xE0) == 0x40) stepIn = true;
        if ((n & 0xE0) == 0x60) stepIn = false;
        int move = stepIn ? 1 : -1;
        if (n & 0x10) trackReg += move;
        _Move(d,move);
    }
    if (d != NULL && d->head == 0) { status |= 0x04;trackReg = 0; }
    if ((n & 0x04) && (d == NULL || trackReg != d->head || d->head >= d->tracks)) status |= 0x10;   // Verify
    if (d != NULL && d->writeProtected) status |= 0x40;
    _Finish(0);
}

//
//      Type II : read and write sectors. (The side compare flag, bit 1, is ignored : the
//      Philips interface selects the side itself.)
//
static void _TypeII(uint8_t n) {
    status = 0x01;
    multiple = (n & 0x10) != 0;
    MSXDRIVE *d = _Drive();
    if (d == NULL) { status = 0x80;_Finish(0);return; }                             // Not ready
    if ((n & 0x20) == 0) {                                                          // READ SECTOR
        if (!_StartSector(XFER_READ)) { status |= 0x10;_Finish(0); }
    } else {                                                                        // WRITE SECTOR
        if (d->writeProtected) { status |= 0x40;_Finish(0);return; }
        if (!_StartSector(XFER_WRITE)) { status |= 0x10;_Finish(0); }
    }
}

//
//      Type III : read address, read track (not done), write track (formatting).
//
static void _TypeIII(uint8_t n) {
    MSXDRIVE *d = _Drive();
    status = 0x01;
    if (d == NULL) { status = 0x80;_Finish(0);return; }
    if ((n & 0x20) == 0) {                                                          // READ ADDRESS
        if (d->head >= d->tracks || side >= d->sides) { status |= 0x10;_Finish(0);return; }
        addressBytes[0] = d->head;addressBytes[1] = side;addressBytes[2] = 1;
        addressBytes[3] = 2;addressBytes[4] = addressBytes[5] = 0;
        sectorReg = d->head;                                                        // (As the chip does.)
        transfer = XFER_ADDRESS;transferData = addressBytes;transferPos = 0;transferSize = 6;
        drq = true;status |= 0x02;
    } else if ((n & 0x10) == 0) {                                                   // READ TRACK
        status |= 0x10;_Finish(0);
    } else {                                                                        // WRITE TRACK
        if (d->writeProtected) { status |= 0x40;_Finish(0);return; }
        transfer = XFER_FORMAT;transferPos = 0;transferSize = 6250;                 // A track's bytes
        formatState = formatMarks = formatCount = 0;
        drq = true;status |= 0x02;
    }
}

//
//      Write track : find the sectors' IDs ($F5 $F5 $F5 $FE C H R N) and data ($F5 $F5
//      $F5 $FB, then the bytes), and put the data in the image.
//
static void _FormatByte(uint8_t b) {
    MSXDRIVE *d = _Drive();
    if (formatState == 1) {                                                         // An ID
        formatId[formatCount++] = b;
        if (formatCount == 4) formatState = 0;
        return;
    }
    if (formatState == 2) {                                                         // Data
        if (formatTarget != 0xFFFFFFFF && d != NULL && formatTarget < d->size) d->image[formatTarget] = b;
        if (formatTarget != 0xFFFFFFFF) formatTarget++;
        if (++formatCount == SECTOR_SIZE) formatState = 0;
        return;
    }
    if (b == 0xF5) { formatMarks++;return; }
    if (formatMarks >= 3 && b == 0xFE) { formatState = 1;formatCount = 0; }
    if (formatMarks >= 3 && b == 0xFB) {
        formatState = 2;formatCount = 0;formatTarget = 0xFFFFFFFF;
        if (d != NULL && formatId[0] == d->head) {
            int32_t offset = DSKSectorOffset(d,d->head,side,formatId[2]);
            if (offset >= 0) formatTarget = offset;
        }
    }
    formatMarks = 0;
}

static void _FlushTrack(void) {
    MSXDRIVE *d = _Drive();
    if (d == NULL || d->head >= d->tracks || side >= d->sides) return;
    uint32_t offset = (d->head * d->sides + side) * d->sectors * SECTOR_SIZE;
    DSKWriteBack(d,offset,d->sectors * SECTOR_SIZE);
}

static void _Command(uint8_t n) {
    if ((n & 0xF0) == 0xD0) {                                                       // FORCE INTERRUPT
        MSXDRIVE *d = _Drive();
        if (transfer == XFER_FORMAT) _FlushTrack();
        transfer = XFER_NONE;drq = false;
        status = 0x20 | (d != NULL && d->head == 0 ? 0x04 : 0) | (d == NULL ? 0x80 : 0);
        if (n & 0x0C) intrq = true; else intrq = false;
        command = n;
        return;
    }
    if (status & 0x01) return;                                                      // Busy : only force interrupt
    command = n;
    intrq = false;drq = false;
    _MotorOn();
    if ((n & 0x80) == 0) _TypeI(n);
    else if ((n & 0xC0) == 0x80) _TypeII(n);
    else _TypeIII(n);
}

static void _TransferNext(void) {
    if (++transferPos < transferSize) return;
    MSXDRIVE *d = _Drive();
    if (transfer == XFER_WRITE && d != NULL) DSKWriteBack(d,transferOffset,SECTOR_SIZE);
    if (transfer == XFER_FORMAT) { _FlushTrack();_Finish(0);return; }
    if ((transfer == XFER_READ || transfer == XFER_WRITE) && multiple) {            // The next sector
        int mode = transfer;
        sectorReg++;
        if (_StartSector(mode)) return;
        status |= 0x10;                                                             // (Past the last : not found.)
    }
    _Finish(0);
}

// *******************************************************************************************
//
//                                      The registers
//
// *******************************************************************************************

static uint8_t _ReadRegister(int r,bool sideEffects) {
    switch (r) {
        case 0: {                                                                   // Status : clears the interrupt
            if (sideEffects) intrq = false;
            MSXDRIVE *d = _Drive();
            uint8_t n = status;
            if (d == NULL) n |= 0x80;                                               // Not ready
            if (!(command & 0x80) || (command & 0xF0) == 0xD0) {                    // Type I : index pulses, track 0
                n &= ~0x06;
                if (d != NULL && _MotorIsOn() && (MSXClock() % 715909) < 14000) n |= 0x02;
                if (d != NULL && d->head == 0) n |= 0x04;
            } else {
                n = (n & ~0x02) | (drq ? 0x02 : 0);
            }
            return n;
        }
        case 1: return trackReg;
        case 2: return sectorReg;
        case 3:
            if (sideEffects && drq && (transfer == XFER_READ || transfer == XFER_ADDRESS)) {
                dataReg = transferData[transferPos];
                _TransferNext();
            }
            return dataReg;
        case 4: return sideReg | 0xFE;
        case 5: return driveReg | 0x7C;
        case 7: return (intrq ? 0 : 0x40) | (drq ? 0 : 0x80) | 0x3F;
    }
    return 0xFF;
}

static void _WriteRegister(int r,uint8_t v) {
    switch (r) {
        case 0: _Command(v);break;
        case 1: if (!(status & 1)) trackReg = v;break;
        case 2: if (!(status & 1)) sectorReg = v;break;
        case 3:
            dataReg = v;
            if (drq && transfer == XFER_WRITE) { transferData[transferPos] = v;_TransferNext(); }
            else if (drq && transfer == XFER_FORMAT) { _FormatByte(v);_TransferNext(); }
            break;
        case 4: sideReg = v & 1;side = v & 1;break;
        case 5:
            driveReg = v;
            selected = v & 1;
            if (v & 0x80) _MotorOn();
            break;
    }
}

// *******************************************************************************************
//
//                                  The slot device
//
// *******************************************************************************************

static void _Map(MSXDEVICE *d,int page,uint8_t **rd,uint8_t **wr) {
    *rd = msxEmpty;*wr = msxDiscard;
    if (page == 2) *rd = (uint8_t *)diskROM;                                        // $4000-$5FFF : the ROM
    if (page == 5) { *rd = NULL;*wr = NULL; }                                       // The registers again, at $BFF8 : games use them
    if (page == 3) { *rd = NULL;*wr = NULL; }                                       // $6000-$7FFF : with the registers
}

static uint8_t _Read(MSXDEVICE *d,uint16_t a) {
    if ((a & 0x3FF8) == 0x3FF8) return _ReadRegister(a & 7,true);
    if (a >= 0x8000) return 0xFF;
    return diskROM[(a - 0x4000) & 0x3FFF];
}

static uint8_t _Peek(MSXDEVICE *d,uint16_t a) {
    if ((a & 0x3FF8) == 0x3FF8) return _ReadRegister(a & 7,false);
    if (a >= 0x8000) return 0xFF;
    return diskROM[(a - 0x4000) & 0x3FFF];
}

static void _Write(MSXDEVICE *d,uint16_t a,uint8_t v) {
    if ((a & 0x3FF8) == 0x3FF8) _WriteRegister(a & 7,v);
}

static void _Reset(MSXDEVICE *d) {
    WD2793Reset();
}

/**
 * @brief      The disk interface, for a slot : its 16K ROM, and the controller.
 */
MSXDEVICE *WD2793Create(const uint8_t *rom,uint32_t romSize) {
    static MSXDEVICE device,*d = &device;
    memset(d,0,sizeof(MSXDEVICE));
    d->name = "Disk";
    d->map = _Map;d->read = _Read;d->write = _Write;d->peek = _Peek;d->reset = _Reset;
    diskROM = rom;diskROMSize = romSize;
    WD2793Reset();
    return d;
}
