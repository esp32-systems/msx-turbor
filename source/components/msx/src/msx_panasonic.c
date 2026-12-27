// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_panasonic.c
//      Purpose :   What is Panasonic's own, in the MSX2+ and the turbo R.
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      -   The firmware's ROM, 2MB or 4MB, in 8 banks of 8K over the whole 64K of its slot. Writing sets the banks :
//
//              $6000-$7FEF     the bank for a page, which bits 10-12 choose (5 and 6 the other way round)
//              $7FF8           bit 8 of all eight
//              $7FF9           bit 2 : $7FF0-$7FF7 read the banks ; bit 3 : $7FF9 reads this ; bit 4 : $7FF8 reads bit 8s
//
//          Banks from $80 are its 16K of battery RAM, and in the turbo R those from $180 the main RAM.
//
//      -   The switched ports, $40-$4F. Writing 8 to $40 chooses the device made by Matsushita, which has the switch
//          for the firmware, the 5.37MHz clock (MSX2+), a pattern expander, and 2K of battery RAM.
//
// *******************************************************************************************

#include "msx_local.h"

#define FIRM_SRAM       (0x4000)
#define SWITCHED_SRAM   (0x800)
#define MATSUSHITA      (8)                                                         // Its number on port $40

static const uint8_t *firmware;
static uint32_t firmBanks;
static uint8_t firmRAM[FIRM_SRAM];
static bool ramMirrored,firmDirty;
static uint16_t bank[8];
static uint8_t firmControl;
static char firmName[48];                                                           // The battery RAM's file

static uint8_t switchedDevice;
static uint8_t colours,pattern,switchedRAM[SWITCHED_SRAM];
static uint16_t switchedAddress;
static bool hasFastClock,fastClock;

// *******************************************************************************************
//
//                                      The firmware
//
// *******************************************************************************************

static void _FirmMap(MSXDEVICE *d,int page,uint8_t **rd,uint8_t **wr) {
    const int b = bank[page];
    *wr = NULL;                                                                     // (The registers, or nothing.)
    if (b >= 0x80 && b < (ramMirrored ? 0x84 : 0x82)) { *rd = firmRAM + (b & 1) * 0x2000;return; }
    uint8_t *ram = (b >= 0x180) ? MSXMapperBlock(b - 0x180) : NULL;
    if (ram != NULL && !ramMirrored) { *rd = ram; }
    else *rd = (uint8_t *)firmware + (b & (firmBanks - 1)) * 0x2000;
    if (page == 3) *rd = NULL;                                                      // The registers may be read.
}

static uint8_t _FirmRead(MSXDEVICE *d,uint16_t a) {
    if ((firmControl & 4) && a >= 0x7FF0 && a < 0x7FF8) return bank[a & 7] & 0xFF;
    if ((firmControl & 0x10) && a == 0x7FF8) {
        uint8_t v = 0;
        for (int i = 0;i < 8;i++) if (bank[i] & 0x100) v |= 1 << i;
        return v;
    }
    if ((firmControl & 8) && a == 0x7FF9) return firmControl;
    const int b = bank[a >> 13];
    if (b >= 0x80 && b < (ramMirrored ? 0x84 : 0x82)) return firmRAM[(b & 1) * 0x2000 + (a & 0x1FFF)];
    if (b >= 0x180 && !ramMirrored && MSXMapperBlock(b - 0x180) != NULL) return MSXMapperBlock(b - 0x180)[a & 0x1FFF];
    return firmware[(b & (firmBanks - 1)) * 0x2000 + (a & 0x1FFF)];
}

static void _FirmWrite(MSXDEVICE *d,uint16_t a,uint8_t v) {
    if (a >= 0x6000 && a < 0x7FF0) {
        int page = (a >> 10) & 7;
        if (page == 5 || page == 6) page ^= 3;
        const uint16_t b = (bank[page] & 0x100) | v;
        if (b != bank[page]) { bank[page] = b;MSXRemap(); }
    } else if (a == 0x7FF8) {
        for (int i = 0;i < 8;i++) bank[i] = (bank[i] & 0xFF) | (((v >> i) & 1) << 8);
        MSXRemap();
    } else if (a == 0x7FF9) {
        firmControl = v;
    } else {
        const int b = bank[a >> 13];
        if (b >= 0x80 && b < (ramMirrored ? 0x84 : 0x82)) { firmRAM[(b & 1) * 0x2000 + (a & 0x1FFF)] = v;firmDirty = true; }
        else if (b >= 0x180 && !ramMirrored) MSXMapperWriteBlock(b - 0x180,a & 0x1FFF,v);
    }
}

static void _FirmReset(MSXDEVICE *d) {
    memset(bank,0,sizeof(bank));
    firmControl = 0;
}

/**
 * @brief      The firmware's ROM and battery RAM, for its slot.
 *
 * @param[in]  rom       The ROM
 * @param[in]  size      Its size, a power of 2
 * @param[in]  mirrored  The RAM is seen twice (MSX2+)
 * @param[in]  name      The file that the RAM is kept in
 */
MSXDEVICE *PANCreateFirmware(const uint8_t *rom,uint32_t size,bool mirrored,const char *name) {
    static MSXDEVICE device;
    memset(&device,0,sizeof(device));
    device.name = "Firmware";
    device.map = _FirmMap;device.read = device.peek = _FirmRead;device.write = _FirmWrite;device.reset = _FirmReset;
    firmware = rom;firmBanks = size / 0x2000;ramMirrored = mirrored;firmDirty = false;
    snprintf(firmName,sizeof(firmName),"%s%s",MSX_OWN_DIRECTORY,name);
    memset(firmRAM,0,sizeof(firmRAM));
    MSXLoadInto(firmName,firmRAM,sizeof(firmRAM));
    _FirmReset(&device);
    return &device;
}

/**
 * @brief      Save the battery RAM, if it has changed (once a second).
 */
void PANSave(void) {
    if (!firmDirty) return;
    firmDirty = false;
    if (!MSXSaveFile(firmName,firmRAM,sizeof(firmRAM))) LOG("Can't save %s",firmName);
}

// *******************************************************************************************
//
//                              The switched ports, $40-$4F
//
// *******************************************************************************************

static uint8_t _SwitchedIn(uint16_t port) {
    if (switchedDevice != MATSUSHITA) return 0xFF;
    switch (port & 15) {
        case 0: return (uint8_t)~MATSUSHITA;
        case 1: {
            uint8_t v = 0xFF;
            if (MSXHasFirmware()) v &= ~0x80;                                       // The switch : 0 is on.
            if (hasFastClock) v &= ~0x04;
            if (fastClock) v &= ~0x01;
            return v;
        }
        case 3: {                                                                   // Two bits of the pattern, as pixels
            const uint8_t v = ((pattern & 0x80) ? (colours & 0x0F) << 4 : (colours & 0xF0)) |
                              ((pattern & 0x40) ? (colours & 0x0F) : (colours >> 4));
            pattern = (pattern << 2) | (pattern >> 6);
            return v;
        }
        case 9: {
            const uint8_t v = (switchedAddress < SWITCHED_SRAM) ? switchedRAM[switchedAddress] : 0xFF;
            switchedAddress = (switchedAddress + 1) & 0x1FFF;
            return v;
        }
    }
    return 0xFF;
}

static void _SwitchedOut(uint16_t port,uint8_t v) {
    if ((port & 15) == 0) { switchedDevice = v;return; }
    if (switchedDevice != MATSUSHITA) return;
    switch (port & 15) {
        case 1:
            if (!hasFastClock || fastClock == !(v & 1)) break;
            fastClock = !(v & 1);
            MSXSelectCPU(false,fastClock ? MSX_FAST_LINE_CYCLES : MSX_LINE_CYCLES);
            break;
        case 3: colours = v;break;
        case 4: pattern = v;break;
        case 7: switchedAddress = (switchedAddress & 0x1F00) | v;break;
        case 8: switchedAddress = (switchedAddress & 0x00FF) | ((v & 0x1F) << 8);break;
        case 9:
            if (switchedAddress < SWITCHED_SRAM) switchedRAM[switchedAddress] = v;
            switchedAddress = (switchedAddress + 1) & 0x1FFF;
            break;
    }
}

/**
 * @brief      Put them there.
 *
 * @param[in]  canBeFast  It has the 5.37MHz clock (MSX2+)
 */
void PANInitialisePorts(bool canBeFast) {
    hasFastClock = canBeFast;
    MSXIORegister(0x40,16,_SwitchedIn,_SwitchedOut);
}

void PANReset(void) {
    switchedDevice = 0;switchedAddress = 0;colours = pattern = 0;fastClock = false;
}
