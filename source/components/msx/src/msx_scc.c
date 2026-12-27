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

#define SCC_VOLUME      (404)                                                       // Beside the PSG's, in 256ths

static int8_t wave[5][32];                                                          // (The ordinary one's fifth is the fourth)
static uint16_t period[5];
static uint8_t volume[5];
static uint8_t enable;
static uint32_t phase[5];                                                           // 32 samples, 16.16 fixed point
static uint32_t clockStep;                                                          // Clocks a sample, 16.16

static void KEEPINRAM(_SCCSound)(int32_t *output,int samples) {
    for (int c = 0;c < 5;c++) {
        const uint32_t step = clockStep / (period[c] + 1);
        uint32_t at = phase[c];
        if (!(enable & (1 << c)) || period[c] < 9 || volume[c] == 0) {              // (Too high to hear.)
            phase[c] = (at + step * samples) & ((32 << 16) - 1);
            continue;
        }
        const int8_t *w = wave[c];
        const int level = volume[c] * SCC_VOLUME;
        for (int i = 0;i < samples;i++) {
            at = (at + step) & ((32 << 16) - 1);
            output[i] += (w[at >> 16] * level) >> 8;
        }
        phase[c] = at;
    }
}

uint8_t SCCRead(uint16_t a) {
    a &= 0xFF;
    if (a < 0x80) return (uint8_t)wave[a >> 5][a & 31];
    return 0xFF;
}

/**
 * @brief      The periods (0-9), volumes (10-14) and which are on (15).
 */
static void _Control(int r,uint8_t v) {
    if (r < 10) {
        uint16_t *p = &period[r >> 1];
        *p = (r & 1) ? (*p & 0xFF) | ((v & 0x0F) << 8) : (*p & 0xF00) | v;
    } else if (r < 15) volume[r - 10] = v & 0x0F;
    else enable = v & 0x1F;
}

void SCCWrite(uint16_t a,uint8_t v) {
    SNDCatchUp();
    a &= 0xFF;
    if (a < 0x80) {
        wave[a >> 5][a & 31] = (int8_t)v;
        if (a >= 0x60) wave[4][a & 31] = (int8_t)v;
        return;
    }
    if (a >= 0xA0) return;
    _Control(a & 0x0F,v);
}

//
//      The better one, in Konami's sound cartridge, at $B800 : a waveform for each channel, $00-$9F, then the rest from $A0.
//
uint8_t SCCPlusRead(uint16_t a) { a &= 0xFF;return (a < 0xA0) ? (uint8_t)wave[a >> 5][a & 31] : 0xFF; }

void SCCPlusWrite(uint16_t a,uint8_t v) {
    SNDCatchUp();
    a &= 0xFF;
    if (a < 0xA0) wave[a >> 5][a & 31] = (int8_t)v;
    else if (a < 0xC0) _Control(a & 0x0F,v);
}

/**
 * @brief      Change between the two.
 */
void SCCPlusMode(bool on) { if (!on) memcpy(wave[4],wave[3],32); }

void SCCReset(void) {
    memset(wave,0,sizeof(wave));memset(period,0,sizeof(period));
    memset(volume,0,sizeof(volume));enable = 0;
}

/**
 * @brief      The SCC is in use : add it to the sound.
 */
void SCCEnable(void) {
    clockStep = (uint32_t)(((uint64_t)MSX_CLOCK_HZ << 16) / SNDGetSampleFrequency());
    SNDAddSource(_SCCSound);
}
