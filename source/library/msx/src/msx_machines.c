// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_machines.c
//      Purpose :   The machines : their ROMs, slots and devices.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      MSX1    Toshiba HX-10        0 BIOS/BASIC    1 cartridge A   2 RAM 64K       3 cartridge B
//      MSX2    Philips NMS 8250     0 BIOS/BASIC    1 cartridge A   2 cartridge B
//                                   3-0 sub ROM     3-2 mapper 128K 3-3 disk (WD2793)
//
//      (The slot layouts are those of the real machines.)
//
// *******************************************************************************************

#include "msx_local.h"
#include "msx_machines.h"

static MSXDEVICE *mainRAM = NULL;                                                   // Plain RAM (MSX1), or NULL
static MSXMODEL builtModel = MSX_MSX1;

// *******************************************************************************************
//
//                              The VDP's ports ($98-$9B)
//
// *******************************************************************************************

static uint8_t _VDPIn(uint16_t port) {
    uint8_t v = VDPReadPort(port & 3);
    MSXUpdateIRQ();                                                                 // (Reading S#0 / S#1 clears it.)
    return v;
}

static void _VDPOut(uint16_t port,uint8_t value) {
    VDPWritePort(port & 3,value);
    MSXUpdateIRQ();                                                                 // (IE0 / IE1 may have changed.)
}

/**
 * @brief      The devices every machine has.
 */
static void _Common(bool japanese) {
    MSXIORegister(0x98,4,_VDPIn,_VDPOut);
    PPIInitialise(japanese);
    PSGInitialise(japanese);
}

static bool haveMapper = false;

/**
 * @brief      A ROM device from a system ROM file.
 *
 * @param[in]  file  As in downloads/systemroms
 * @param[in]  base  Where it goes
 *
 * @return     The device, or NULL.
 */
static MSXDEVICE *_ROM(const char *name,const char *file,uint16_t base) {
    uint32_t size;
    uint8_t *data = ROMLoad(file,&size);
    if (data == NULL) return NULL;
    return MSXCreateROM(name,data,size,base);
}

/**
 * @brief      The Toshiba HX-10.
 */
static bool _BuildMSX1(void) {
    MSXDEVICE *bios = _ROM("BIOS","machines/toshiba/hx-10_basic-bios1.rom",0x0000);
    if (bios == NULL) return false;
    MSXSlotInsert(0,-1,bios);
    if (mainRAM == NULL) mainRAM = MSXCreateRAM("RAM",0x10000);
    MSXSlotInsert(2,-1,mainRAM);
    _Common(false);
    return true;
}

/**
 * @brief      The Philips NMS 8250.
 */
static bool _BuildMSX2(void) {
    MSXDEVICE *bios = _ROM("BIOS","machines/philips/nms8250_basic-bios2.rom",0x0000);
    MSXDEVICE *sub = _ROM("Sub ROM","machines/philips/nms8250_msx2sub.rom",0x0000);
    if (bios == NULL || sub == NULL) return false;
    MSXSlotInsert(0,-1,bios);
    MSXSlotInsert(3,0,sub);
    MSXSlotInsert(3,2,MSXCreateMapper("RAM",128));
    haveMapper = true;
    uint32_t size;
    uint8_t *disk = ROMLoad("machines/philips/nms8250_disk.rom",&size);
    if (disk != NULL) MSXSlotInsert(3,3,WD2793Create(disk,size));
    _Common(false);
    RTCInitialise("cmos/nms8250.cmos");
    return true;
}

/**
 * @brief      Set up a machine's slots and devices (the slots and ports are clear).
 */
bool MCHBuild(MSXMODEL model) {
    haveMapper = false;
    builtModel = model;
    switch (model) {
        case MSX_MSX1:  return _BuildMSX1();
        case MSX_MSX2:  return _BuildMSX2();
        default:
            LOG("%s : not yet",MSXModelName(model));
            return false;
    }
}

/**
 * @brief      Clear the RAM, as at power on.
 */
void MCHClearRAM(void) {
    if (mainRAM != NULL) memset(MSXDeviceRAM(mainRAM),0,0x10000);
    if (haveMapper) MSXMapperClear();
}

//
//      The MSX1's colours : the TMS9918's, as near as the V9958's 3 bits a colour gets
//      (R, G, B 0-7). The MSX1 BIOS doesn't set the palette, so it is set at reset.
//
static const uint8_t tmsPalette[16][3] = {
    {0,0,0},{0,0,0},{1,6,2},{3,7,3},{2,2,7},{3,3,7},{6,2,2},{2,7,7},
    {7,2,2},{7,3,3},{6,6,2},{7,6,4},{1,5,1},{6,2,5},{6,6,6},{7,7,7}
};

/**
 * @brief      The machine's own part of a reset.
 */
void MCHReset(MSXMODEL model) {
    if (model == MSX_MSX1) {
        VDPWriteRegister(9,0x02);                                                   // The HX-10's TMS9929A is 50Hz, and its
        VDPWriteRegister(16,0);                                                     // BIOS doesn't know of R#9 : set PAL.
        for (int i = 0;i < 16;i++) {
            VDPWritePort(VDP_PORT_PALETTE,(tmsPalette[i][0] << 4) | tmsPalette[i][2]);
            VDPWritePort(VDP_PORT_PALETTE,tmsPalette[i][1]);
        }
    } else {
        RTCReset();
    }
}

/**
 * @return     The primary slot that cartridge 0 (A) or 1 (B) is in.
 */
int MCHCartridgeSlot(int cartridge) {
    if (builtModel == MSX_MSX1) return (cartridge == 0) ? 1 : 3;
    return (cartridge == 0) ? 1 : 2;
}
