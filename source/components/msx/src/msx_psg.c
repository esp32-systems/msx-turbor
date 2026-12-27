// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_psg.c
//      Purpose :   The AY-3-8910 PSG ($A0 address, $A1 write, $A2 read) : three square wave
//                  tones, noise, the envelope ; and its two I/O ports, the joysticks.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Written from General Instrument's AY-3-8910 data manual. The PSG is clocked at
//      1.7898MHz ; its tone and noise generators count at an eighth of that... the tone
//      period is in units of 16 clocks, the envelope's 256.
//
//      R14 (port A, input) : bits 0-5 the joystick port R15 bit 6 selects (up, down, left,
//      right, trigger A, B ; 0 pressed), bit 6 the keyboard layout (1 : JIS), bit 7 the
//      cassette input. R15 (port B, output) : bit 6 the joystick port, bit 7 the Kana lamp.
//
//      _PSGSound() makes samples at the output rate, from the registers as they are. When one is
//      written, the samples up to then are made first (msx_sound.c).
//
// *******************************************************************************************

#include "msx_local.h"
#include "sound_module.h"

#define PSG_CLOCK       (MSX_CLOCK_HZ / 2)

static uint8_t reg[16];
static uint8_t address;
static bool japanese;

static uint32_t toneCount[3],toneStep;                                              // 16.16 fixed point counters
static uint8_t toneOutput[3];
static uint32_t noiseCount;
static uint32_t noiseShift = 1;
static uint8_t noiseOutput;
static uint64_t envCount;
static int envStep;                                                                 // 0-31 in the cycle
static bool envHolding;
static uint32_t clockStep;                                                          // PSG clocks a sample, 16.16

static int16_t volumeTable[16];

// *******************************************************************************************
//
//                                          Ports
//
// *******************************************************************************************

static void _PSGOut(uint16_t port,uint8_t value) {
    switch (port & 3) {
        case 0: address = value & 0x0F;break;
        case 1:
            SNDCatchUp();
            if (address == 13) { envStep = 0;envHolding = false;envCount = 0; }   // The envelope restarts
            reg[address] = value;
            break;
    }
}

static uint8_t _PSGIn(uint16_t port) {
    if ((port & 3) != 2) return 0xFF;
    switch (address) {
        case 14: {
            uint8_t v = PPIJoystick((reg[15] >> 6) & 1);
            if (japanese) v |= 0x40;
            if (TAPEInput()) v |= 0x80;
            return v;
        }
        case 15: return reg[15];
        default: return reg[address];
    }
}

// *******************************************************************************************
//
//                                          Sound
//
// *******************************************************************************************

/**
 * @brief      The level of an envelope step (0-15), for the shape in R13.
 */
static inline int _EnvelopeLevel(void) {
    uint8_t shape = reg[13];
    if ((shape & 0x08) == 0) {                                                      // Shapes 0-7 : one ramp then 0
        if (envStep >= 16) return 0;
        return (shape & 0x04) ? envStep : 15 - envStep;
    }
    bool attack = (shape & 0x04) != 0;
    int cycle = envStep >> 4,pos = envStep & 15;
    if (envHolding) {                                                               // Held at the end
        bool up = attack ^ ((shape & 0x02) != 0);                                   // (Alternate flips it.)
        return up ? 15 : 0;
    }
    if (shape & 0x02) attack ^= (cycle & 1);                                        // Alternate
    return attack ? pos : 15 - pos;
}

/**
 * @brief      Add samples of the PSG's output.
 */
static void KEEPINRAM(_PSGSound)(int32_t *output,int samples) {
    uint32_t half[3],noiseHalf,envelopeStep;
    int level[3];                                                                   // -1 : the envelope's
    bool toneOn[3],noiseOn[3];
    for (int c = 0;c < 3;c++) {
        uint32_t period = (reg[c * 2] | ((reg[c * 2 + 1] & 0x0F) << 8));
        if (period == 0) period = 1;
        half[c] = period << (16 + 3);                                               // Tones : flip every period x 8 clocks
        level[c] = (reg[8 + c] & 0x10) ? -1 : volumeTable[reg[8 + c] & 0x0F];
        toneOn[c] = (reg[7] & (1 << c)) == 0;noiseOn[c] = (reg[7] & (8 << c)) == 0;
    }
    noiseHalf = (uint32_t)((reg[6] & 0x1F) == 0 ? 1 : reg[6] & 0x1F) << (16 + 4);   // Noise : 17 bit LFSR every period x 16
    envelopeStep = reg[11] | (reg[12] << 8);if (envelopeStep == 0) envelopeStep = 1;
    const bool usesEnvelope = level[0] < 0 || level[1] < 0 || level[2] < 0;
    const uint64_t envelopeClocks = (uint64_t)envelopeStep << (16 + 4);             // Envelope : a step every period x 16
    for (int i = 0;i < samples;i++) {
        for (int c = 0;c < 3;c++) {
            toneCount[c] += clockStep;
            while (toneCount[c] >= half[c]) { toneCount[c] -= half[c];toneOutput[c] ^= 1; }
        }
        noiseCount += clockStep;
        while (noiseCount >= noiseHalf) {
            noiseCount -= noiseHalf;
            noiseShift = (noiseShift >> 1) | (((noiseShift ^ (noiseShift >> 3)) & 1) << 16);
            noiseOutput = noiseShift & 1;
        }
        envCount += clockStep;
        while (envCount >= envelopeClocks) {
            envCount -= envelopeClocks;
            if (envHolding) continue;
            envStep++;
            if ((reg[13] & 0x08) == 0) { if (envStep >= 16) { envStep = 16;envHolding = true; } }
            else if ((reg[13] & 0x01) && envStep >= 16) { envStep = 15;envHolding = true; }   // Hold
            else if (envStep >= 32) envStep = 0;
        }
        const int envelope = usesEnvelope ? volumeTable[_EnvelopeLevel()] : 0;
        int mix = 0;
        for (int c = 0;c < 3;c++) {
            if ((toneOutput[c] | !toneOn[c]) & (noiseOutput | !noiseOn[c])) mix += (level[c] < 0) ? envelope : level[c];
        }
        output[i] += mix;
    }
}

// *******************************************************************************************
//
//                                          Set up
//
// *******************************************************************************************

void PSGInitialise(bool isJapanese) {
    japanese = isJapanese;
    double v = 7500.0;                                                              // Each step is 3dB (as the data manual)
    volumeTable[0] = 0;
    for (int i = 15;i > 0;i--) { volumeTable[i] = (int16_t)v;v /= 1.4125; }
    clockStep = (uint32_t)(((uint64_t)PSG_CLOCK << 16) / SNDGetSampleFrequency());
    MSXIORegister(0xA0,4,_PSGIn,_PSGOut);
    SNDAddSource(_PSGSound);
    PSGReset();
}

void PSGReset(void) {
    memset(reg,0,sizeof(reg));
    reg[7] = 0xBF;
    address = 0;
    noiseShift = 1;envStep = 0;envHolding = false;
}
