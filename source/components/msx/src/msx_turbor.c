// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_turbor.c
//      Purpose :   The turbo R's own : the S1990, its ROM, the timer and the PCM.
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The S1990 ($E4 which register, $E5 it) joins the two processors, a Z80 and an R800, to the rest :
//
//          Register 5      bit 6 is the switch for the firmware
//          Register 6      bit 5 is the processor, 1 the Z80 ; bit 6 the memory, 1 the ROM
//          13, 14, 15      are $03, $2F and $8B
//
//      Each processor has its own registers, and the one that isn't running stays where it was.
//
//      With bit 6 clear the BIOS, the sub ROM and the first half of the kanji driver are read from the last 64K of the RAM,
//      where the BIOS has copied them, as it is quicker. That can't be written to then.
//
//      Its one ROM of 4MB has everything, in blocks of 8K :
//
//          40-43   BIOS    56-57   sub ROM     58-61   kanji   62-63   MSX-MUSIC   48-55 disk and MSX-DOS 2
//          36-37   the opening picture         all of it, the firmware
//
//      $E6, $E7    a timer, 16 bits, 255.7kHz. Writing to $E6 sets it to 0
//      $A7         the PAUSE key, and lamps
//      $A4         PCM : writing is the sound's level now (or at the next tick, with the buffer) ; reading, a 2 bit
//                  counter of 15.75kHz
//      $A5         writing : bit 0 is the buffer (0 on), 1 is the sound (0 off), 4 is recording. Reading : they, and bit 7
//                  the comparison with the microphone, which is always silent
//
// *******************************************************************************************

#include "msx_local.h"

#define BLOCK_BIOS      (40)
#define BLOCK_SUB       (56)                                                        // Then the kanji driver
#define BLOCK_MUSIC     (62)
#define BLOCK_OPENING   (36)
#define TIMER_CLOCKS    (14)                                                        // 3.58MHz clocks a tick
#define PCM_VOLUME      (58)                                                        // Beside the PSG's

static const uint8_t *turboROM;
static MSXDEVICE biosDevice,subDevice,musicDevice,openingDevice;
static uint8_t chosen,cpuRegister;                                                  // $E4, register 6
static uint64_t timerStart;
static uint8_t pcmControl,pcmNow,pcmNext;
static uint64_t pcmTick;

static bool _InDRAM(void) { return (cpuRegister & 0x40) == 0; }

// *******************************************************************************************
//
//                                          Its ROM
//
// *******************************************************************************************

/**
 * @brief      Where a block is read from : the ROM, or the RAM that it was copied to.
 */
static uint8_t *_Block(int block,bool *isRAM) {
    *isRAM = _InDRAM() && ((block >= 40 && block < 44) || (block >= 56 && block < 60));
    if (*isRAM) return MSXMapperBlock(MSXMapperBlocks() - (block < 44 ? 8 : 4) + (block & 3));
    return (uint8_t *)turboROM + block * 0x2000;
}

static void _BlocksMap(MSXDEVICE *d,int page,uint8_t **rd,uint8_t **wr) {
    const int first = d->base >> 13,n = page - first;
    bool isRAM = false;
    *wr = msxDiscard;*rd = msxEmpty;
    if (n >= 0 && n < (int)d->size) *rd = _Block((int)(intptr_t)d->context + n,&isRAM);
    d->extra[page >> 1] = isRAM ? 0 : MSX_ROM_EXTRA;
}

static MSXDEVICE *_Blocks(MSXDEVICE *d,const char *name,int block,int count,uint16_t base) {
    memset(d,0,sizeof(*d));
    d->name = name;d->map = _BlocksMap;d->context = (void *)(intptr_t)block;d->size = count;d->base = base;
    return d;
}

/**
 * @brief      Put its ROMs in their slots.
 */
void TRBInsertROMs(const uint8_t *rom) {
    turboROM = rom;
    MSXSlotInsert(0,0,_Blocks(&biosDevice,"BIOS",BLOCK_BIOS,4,0x0000));
    MSXSlotInsert(0,2,_Blocks(&musicDevice,"MSX-MUSIC",BLOCK_MUSIC,2,0x4000));
    MSXSlotInsert(0,3,_Blocks(&openingDevice,"Opening",BLOCK_OPENING,2,0x4000));
    MSXSlotInsert(3,1,_Blocks(&subDevice,"Sub ROM and kanji",BLOCK_SUB,6,0x0000));
}

// *******************************************************************************************
//
//                                  The S1990, and the timer
//
// *******************************************************************************************

static bool holdsKey = false;                                                       // The 1 is held down
static uint64_t resetAt;                                                            // When it was

static uint8_t _S1990In(uint16_t port) {
    if ((port & 1) == 0) return chosen;
    switch (chosen) {
        case 5: return MSXHasFirmware() ? 0x40 : 0x00;
        case 6: return cpuRegister;
        case 13: return 0x03;
        case 14: return 0x2F;
        case 15: return 0x8B;
    }
    return 0xFF;
}

static void _S1990Out(uint16_t port,uint8_t v) {
    if ((port & 1) == 0) { chosen = v;return; }
    if (chosen != 6) return;
    cpuRegister = v & 0x60;
    MSXMapperProtect(_InDRAM());
    const bool r800 = (v & 0x20) == 0;
    MSXSelectCPU(r800,r800 ? MSX_LINE_CYCLES * 2 : MSX_LINE_CYCLES);
    if (!r800 && MSXClock() - resetAt > MSX_CLOCK_HZ * 5 && holdsKey) {     // It has seen the 1 (see TRBReset()), so
        holdsKey = false;PPIHoldKey(0,1,false);                                     // let it go, and take it out of what was
        for (int i = 0;i < 2;i++) MSXPoke(0xF3FA + i,MSXPeek(0xF3F8 + i));          // typed : GETPNT = PUTPNT.
    }
    MSXRemap();
}

static uint8_t _TimerIn(uint16_t port) {
    const uint32_t t = (uint32_t)((MSXClock() - timerStart) / TIMER_CLOCKS);
    return (port & 1) ? t >> 8 : t;
}

static void _TimerOut(uint16_t port,uint8_t v) { if ((port & 1) == 0) timerStart = MSXClock(); }

static uint8_t _PauseIn(uint16_t port) { return 0; }

// *******************************************************************************************
//
//                                          The PCM
//
// *******************************************************************************************

static uint64_t _PCMTicks(void) { return MSXClock() * 4 / 909; }                    // 15.75kHz

/**
 * @brief      With the buffer on, the level written is heard from the next tick.
 */
static void _PCMUpdate(void) {
    const uint64_t now = _PCMTicks();
    if (now == pcmTick) return;
    pcmTick = now;
    if ((pcmControl & 1) == 0) pcmNow = pcmNext;
}

static uint8_t _PCMIn(uint16_t port) {
    SNDCatchUp();
    if ((port & 1) == 0) return _PCMTicks() & 3;
    return (pcmControl & 0x1F) | ((pcmNow < 0x80) ? 0x80 : 0);
}

static void _PCMOut(uint16_t port,uint8_t v) {
    SNDCatchUp();_PCMUpdate();
    if (port & 1) { pcmControl = v & 0x1F;return; }
    pcmNext = v;
    if (pcmControl & 1) pcmNow = v;
}

static void _PCMSound(int32_t *mix,int n) {
    _PCMUpdate();
    if ((pcmControl & 2) == 0) return;
    const int v = (pcmNow - 0x80) * PCM_VOLUME;
    for (int i = 0;i < n;i++) mix[i] += v;
}

// *******************************************************************************************
//
//                                          Set up
//
// *******************************************************************************************

void TRBInitialise(void) {
    MSXIORegister(0xE4,2,_S1990In,_S1990Out);
    MSXIORegister(0xE6,2,_TimerIn,_TimerOut);
    MSXIORegister(0xA7,1,_PauseIn,NULL);
    MSXIORegister(0xA4,2,_PCMIn,_PCMOut);
    SNDAddSource(_PCMSound);
}

/**
 * @param[in]  asZ80  Start in the Z80's mode, which holding 1 down does
 */
void TRBReset(bool asZ80) {
    chosen = 0;cpuRegister = 0x60;
    MSXMapperProtect(false);
    timerStart = resetAt = MSXClock();
    pcmControl = 0;pcmNow = pcmNext = 0x80;pcmTick = 0;
    holdsKey = asZ80;PPIHoldKey(0,1,asZ80);
}
