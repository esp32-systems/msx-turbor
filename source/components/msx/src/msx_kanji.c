// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_kanji.c
//      Purpose :   The kanji ROM's ports ($D8-$DB), and the MSX2+'s other small ones.
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The kanji ROM has 16 x 16 dot characters, 32 bytes each. There are two halves (JIS level 1 and level 2), of 128K. Each
//      has a port for the low 6 bits of the character and one for the high 6. Reading the second gives the next of its bytes.
//
//          $F3     the VDP's mode, as the BIOS writes it : only remembered
//          $F4     bit 7 is set by the BIOS when it has started, so that a reset doesn't show the logo. The FS-A1WX's
//                  reads the other way up
//          $F5     which of the machine's own devices are turned on : it does nothing here
//
// *******************************************************************************************

#include "msx_local.h"

static const uint8_t *font;                                                         // 256K, or NULL
static uint32_t fontAddress[2];
static uint8_t vdpMode,started,startedFlip;

static void _KanjiOut(uint16_t port,uint8_t v) {
    uint32_t *a = &fontAddress[(port >> 1) & 1];
    if (port & 1) *a = (*a & 0x207E0) | ((v & 0x3F) << 11); else *a = (*a & 0x3F800) | ((v & 0x3F) << 5);
}

static uint8_t _KanjiIn(uint16_t port) {
    uint32_t *a = &fontAddress[(port >> 1) & 1];
    if ((port & 1) == 0 || font == NULL) return 0xFF;
    const uint8_t v = font[*a];
    *a = (*a & ~0x1F) | ((*a + 1) & 0x1F);
    return v;
}

void KANInitialise(const uint8_t *rom) {
    font = rom;
    MSXIORegister(0xD8,4,_KanjiIn,_KanjiOut);
}

static uint8_t _SystemIn(uint16_t port) { return ((port & 1) == 0) ? started ^ startedFlip : vdpMode; }

static void _SystemOut(uint16_t port,uint8_t v) {
    if ((port & 0xFF) == 0xF3) vdpMode = v;
    if ((port & 0xFF) == 0xF4) started = ((v ^ startedFlip) & 0xA0) | (started & 0x20);
}

/**
 * @param[in]  isFlipped  $F4 reads the other way up (MSX2+)
 */
void KANInitialiseSystem(bool isFlipped) {
    startedFlip = isFlipped ? 0xFF : 0;
    MSXIORegister(0xF3,3,_SystemIn,_SystemOut);
}

void KANReset(bool cold) {
    fontAddress[0] = 0;fontAddress[1] = 0x20000;
    if (cold) started = 0;
}
