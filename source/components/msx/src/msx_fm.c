// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_fm.c
//      Purpose :   MSX-MUSIC : the YM2413 on ports $7C (address) and $7D (data).
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The MSX2+ and the turbo R have one, and the FM-PAC cartridge (msx_cart.c). The chip makes 49716 samples a second,
//      which are made into the output's rate by taking the ones on each side.
//
// *******************************************************************************************

#include "msx_local.h"
#include "sound_module.h"
#include "ym2413_module.h"

#define FM_VOLUME       (12)                                                        // Beside the PSG's, in 8ths
#define FM_BLOCK        (96)

static uint8_t address;
static uint32_t step,position;                                                      // Of the chip's samples to the output's, 16.16
static int32_t before,after;                                                        // The chip's, on each side

static void _FMSound(int32_t *mix,int n) {
    int32_t made[FM_BLOCK];
    if (before == 0 && after == 0 && FMCIsSilent()) return;
    const int needed = (position + step * n) >> 16;
    memset(made,0,needed * sizeof(int32_t));
    FMCRender(made,needed);
    int next = 0;
    for (int i = 0;i < n;i++) {
        position += step;
        while (position >= 0x10000) { position -= 0x10000;before = after;after = made[next++]; }
        mix[i] += (before + (((after - before) * (int32_t)(position >> 4)) >> 12)) * FM_VOLUME / 8;
    }
}

void FMWrite(uint16_t port,uint8_t value) {
    if ((port & 1) == 0) { address = value & 0x3F;return; }
    SNDCatchUp();
    FMCWrite(address,value);
}

/**
 * @brief      There is one, on its ports.
 */
void FMInitialise(void) {
    step = (uint32_t)(((uint64_t)FM_RATE << 16) / SNDGetSampleFrequency());
    MSXIORegister(0x7C,2,NULL,FMWrite);
    FMReset();
    SNDAddSource(_FMSound);
}

void FMReset(void) { FMCReset();address = 0;before = after = 0;position = 0; }
