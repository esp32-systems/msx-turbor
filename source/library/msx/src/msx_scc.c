// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_scc.c
//      Purpose :   Konami's SCC sound chip (in the Konami SCC cartridges) : five channels,
//                  each playing a 32 sample waveform.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Its registers are at $9800-$98FF (repeated to $9FFF), when the cartridge's $9000 bank
//      register is $3F :
//
//          $00-$7F     the waveforms of channels 1-4, 32 signed bytes each (channel 5 plays
//                      channel 4's) ; they read back
//          $80-$89     the periods, 12 bits, two bytes a channel (low, then high 4 bits)
//          $8A-$8E     the volumes, 4 bits
//          $8F         bits 0-4 turn the channels on
//          $90-$9F     the same as $80-$8F
//          $E0-$FF     the deformation (test) register : not emulated
//
//      A channel steps to the next sample of its waveform every period + 1 clocks (3.58MHz),
//      so its tone is 3.58MHz / 32 / (period + 1).
//
// *******************************************************************************************

#include "msx_local.h"
#include "sound_module.h"

static int8_t wave[4][32];
static uint16_t period[5];
static uint8_t volume[5];
static uint8_t enable;
static uint32_t phase[5];                                                           // 32 samples, 16.16 fixed point
static uint32_t clockStep;                                                          // Clocks a sample, 16.16
static bool added = false;

static int16_t _SCCSample(void) {
    int mix = 0;
    for (int c = 0;c < 5;c++) {
        uint32_t p = period[c] + 1;
        phase[c] = (phase[c] + clockStep / p) & ((32 << 16) - 1);
        if (!(enable & (1 << c)) || period[c] < 9) continue;                        // (Too high to hear.)
        mix += wave[c < 4 ? c : 3][phase[c] >> 16] * volume[c];
    }
    return (int16_t)(mix / 2);
}

uint8_t SCCRead(uint16_t a) {
    a &= 0xFF;
    if (a < 0x80) return (uint8_t)wave[a >> 5][a & 31];
    return 0xFF;
}

void SCCWrite(uint16_t a,uint8_t v) {
    a &= 0xFF;
    if (a < 0x80) { wave[a >> 5][a & 31] = (int8_t)v;return; }
    if (a >= 0xA0) return;
    a = 0x80 | (a & 0x0F);
    if (a < 0x8A) {
        int c = (a - 0x80) >> 1;
        if (a & 1) period[c] = (period[c] & 0xFF) | ((v & 0x0F) << 8);
        else period[c] = (period[c] & 0xF00) | v;
    } else if (a < 0x8F) {
        volume[a - 0x8A] = v & 0x0F;
    } else {
        enable = v & 0x1F;
    }
}

void SCCReset(void) {
    memset(wave,0,sizeof(wave));memset(period,0,sizeof(period));
    memset(volume,0,sizeof(volume));enable = 0;
}

/**
 * @brief      The SCC is in use : add it to the sound.
 */
void SCCEnable(void) {
    if (added) return;
    added = true;
    clockStep = (uint32_t)(((uint64_t)MSX_CLOCK_HZ << 16) / SNDGetSampleFrequency());
    SNDBufferAddSource(_SCCSample);
}
