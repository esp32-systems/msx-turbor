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
//      MSX2+   Panasonic FS-A1WX    0-0 BIOS/BASIC  0-2 MSX-MUSIC   1 cartridge A   2 cartridge B
//                                   3-0 mapper 64K  3-1 sub ROM, kanji driver
//                                   3-2 disk (TC8566AF)             3-3 firmware
//      turbo R Panasonic FS-A1ST    the same, and   0-3 the opening picture : 256K, and it is all in one ROM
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

static int extraMemory = 0;                                                         // The menu's : at least this, in K

/**
 * @return     The size of a mapper which has some memory in the real machine.
 */
static int _Memory(int kilobytes) {
    const int most = (builtModel >= MSX_TURBOR) ? 2048 : 4096;                      // A turbo R doesn't start with 4096K
    const int k = (extraMemory > kilobytes) ? extraMemory : kilobytes;
    return (k > most) ? most : k;
}

/**
 * @brief      Have more memory than the real machine. It is built again.
 *
 * @param[in]  kilobytes  How much, made up to a power of 2, up to 4096, or 0 for what it has
 */
void MSXSetMemory(int kilobytes) {
    int power = 0;
    if (kilobytes > 0) for (power = 64;power < kilobytes && power < 4096;) power *= 2;
    kilobytes = power;
    if (kilobytes == extraMemory) return;
    extraMemory = kilobytes;
    if (MSXIsReady() && builtModel != MSX_MSX1) MSXSetModel(builtModel);
}
int MSXGetMemory(void) { return extraMemory; }

/**
 * @brief      The devices every machine has.
 */
static void _Common(bool japanese) {
    MSXIORegister(0x98,4,_VDPIn,_VDPOut);
    VDPSetOld(false);                                                               // (MCHReset() does it for the MSX1.)
    PSGInitialise(japanese);
    PPIInitialise(japanese);
}

/**
 * @brief      A device for a system ROM, or part of one. If it isn't there the slot is empty.
 */
static void _ROM(int primary,int secondary,const char *name,SYSTEMROM rom,uint16_t base) {
    if (MSXSystemROM(rom) == NULL) return;
    MSXDEVICE *d = MSXCreateROM(name,MSXSystemROM(rom),MSXSystemROMSize(rom),base);
    MSXSlotInsert(primary,secondary,d);
}

/**
 * @brief      The Toshiba HX-10.
 */
static void _BuildMSX1(void) {
    _ROM(0,-1,"BIOS",ROM_MSX1,0x0000);
    if (mainRAM == NULL) mainRAM = MSXCreateRAM("RAM",0x10000);
    MSXSlotInsert(2,-1,mainRAM);
    _Common(false);
}

/**
 * @brief      The Philips NMS 8250.
 */
static void _BuildMSX2(void) {
    _ROM(0,-1,"BIOS",ROM_MSX2,0x0000);
    _ROM(3,0,"Sub ROM",ROM_MSX2SUB,0x0000);
    MSXSlotInsert(3,2,MSXCreateMapper("RAM",_Memory(128)));
    MSXSlotInsert(3,3,WD2793Create(MSXSystemROM(ROM_MSX2DISK),MSXSystemROMSize(ROM_MSX2DISK)));
    _Common(false);
    RTCInitialise(MSX_OWN_DIRECTORY "nms8250.cmos");
}

/**
 * @brief      Slot 3-1 of the MSX2+ has two ROMs : the sub ROM in page 0, and the kanji driver after it.
 */
static void _SubKanjiMap(MSXDEVICE *d,int page,uint8_t **rd,uint8_t **wr) {
    const uint8_t *kanji = MSXSystemROM(ROM_MSX2PKANJI);
    *wr = msxDiscard;*rd = msxEmpty;
    if (page < 2) *rd = (uint8_t *)MSXSystemROM(ROM_MSX2PSUB) + page * 0x2000;
    if (page >= 2 && page < 6 && kanji != NULL) *rd = (uint8_t *)kanji + (page - 2) * 0x2000;
}

/**
 * @brief      The Panasonic FS-A1WX.
 */
static void _BuildMSX2Plus(void) {
    static MSXDEVICE subKanji = { .name = "Sub ROM and kanji",.map = _SubKanjiMap };
    _ROM(0,0,"BIOS",ROM_MSX2P,0x0000);
    _ROM(0,2,"MSX-MUSIC",ROM_MSX2PFM,0x4000);
    MSXSlotInsert(3,0,MSXCreateMapper("RAM",_Memory(64)));
    MSXSlotInsert(3,1,&subKanji);
    MSXSlotInsert(3,2,TC8566Create(MSXSystemROM(ROM_MSX2PDISK),MSXSystemROMSize(ROM_MSX2PDISK)));
    if (MSXHasFirmware() && MSXSystemROM(ROM_MSX2PFIRM) != NULL) {
        MSXSlotInsert(3,3,PANCreateFirmware(MSXSystemROM(ROM_MSX2PFIRM),MSXSystemROMSize(ROM_MSX2PFIRM),true,"fs-a1wx.sram"));
    }
    _Common(true);
    FMInitialise();
    PANInitialisePorts(true);
    KANInitialise(MSXSystemROM(ROM_KANJI));KANInitialiseSystem(true);
    RTCInitialise(MSX_OWN_DIRECTORY "fs-a1wx.cmos");
}

/**
 * @brief      The Panasonic FS-A1ST.
 */
static void _BuildTurboR(void) {
    const uint8_t *rom = MSXSystemROM(ROM_TURBOR);
    MSXSlotInsert(3,0,MSXCreateMapper("RAM",_Memory(256)));
    TRBInsertROMs(rom);
    MSXDEVICE *disk = TC8566Create(rom + 48 * 0x2000,0x10000);
    MSXSlotExtra(disk,MSX_ROM_EXTRA);
    MSXSlotInsert(3,2,disk);
    MSXDEVICE *firmware = PANCreateFirmware(rom,MSXSystemROMSize(ROM_TURBOR),false,"fs-a1st.sram");
    MSXSlotExtra(firmware,MSX_ROM_EXTRA);
    MSXSlotInsert(3,3,firmware);
    _Common(true);
    FMInitialise();
    PANInitialisePorts(false);
    KANInitialise(MSXSystemROM(ROM_KANJI));KANInitialiseSystem(false);
    TRBInitialise();
    RTCInitialise(MSX_OWN_DIRECTORY "fs-a1st.cmos");
}

/**
 * @brief      Set up a machine's slots and devices (the slots and ports are clear, and its ROMs are loaded).
 */
bool MCHBuild(MSXMODEL model) {
    builtModel = model;
    switch (model) {
        case MSX_MSX1:      _BuildMSX1();break;
        case MSX_MSX2:      _BuildMSX2();break;
        case MSX_MSX2PLUS:  _BuildMSX2Plus();break;
        case MSX_TURBOR:
        case MSX_TURBOR_Z80:_BuildTurboR();break;
        default:            return false;
    }
    return true;
}

/**
 * @brief      Clear the RAM, as at power on.
 */
void MCHClearRAM(void) {
    if (mainRAM != NULL) memset(MSXDeviceRAM(mainRAM),0,0x10000);
    MSXMapperClear();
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
void MCHReset(MSXMODEL model,bool cold) {
    if (model == MSX_MSX1) {
        VDPSetOld(false);                                                           // (While these are set)
        VDPWriteRegister(9,0x02);                                                   // The HX-10's TMS9929A is 50Hz, and its
        VDPWriteRegister(16,0);                                                     // BIOS doesn't know of R#9 : set PAL.
        for (int i = 0;i < 16;i++) {
            VDPWritePort(VDP_PORT_PALETTE,(tmsPalette[i][0] << 4) | tmsPalette[i][2]);
            VDPWritePort(VDP_PORT_PALETTE,tmsPalette[i][1]);
        }
        VDPSetOld(true);
        return;
    }
    RTCReset();
    PANReset();
    KANReset(cold);
    if (model >= MSX_TURBOR) TRBReset(model == MSX_TURBOR_Z80);
}

/**
 * @return     The primary slot that cartridge 0 (A) or 1 (B) is in.
 */
int MCHCartridgeSlot(int cartridge) {
    if (builtModel == MSX_MSX1) return (cartridge == 0) ? 1 : 3;
    return (cartridge == 0) ? 1 : 2;
}
