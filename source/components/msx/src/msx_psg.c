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
//      PSGSample() makes one sample at the output rate, from the registers as they are : it
//      is called a line at a time, as the machine runs (msx_sound.c).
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
static uint32_t envCount;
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
 * @return     The next sample of the PSG's output, at the output's rate.
 */
int16_t PSGSample(void) {
    uint32_t clocks = clockStep;                                                    // PSG clocks this sample (16.16)
    int mix = 0;
    for (int c = 0;c < 3;c++) {                                                     // Tones : flip every period x 8 clocks
        uint32_t period = (reg[c * 2] | ((reg[c * 2 + 1] & 0x0F) << 8));
        if (period == 0) period = 1;
        uint32_t half = period << (16 + 3);
        toneCount[c] += clocks;
        while (toneCount[c] >= half) { toneCount[c] -= half;toneOutput[c] ^= 1; }
    }
    uint32_t np = reg[6] & 0x1F;if (np == 0) np = 1;                                // Noise : 17 bit LFSR every period x 16
    noiseCount += clocks;
    uint32_t nhalf = np << (16 + 4);
    while (noiseCount >= nhalf) {
        noiseCount -= nhalf;
        noiseShift = (noiseShift >> 1) | ((((noiseShift >> 0) ^ (noiseShift >> 3)) & 1) << 16);
        noiseOutput = noiseShift & 1;
    }
    uint32_t ep = reg[11] | (reg[12] << 8);if (ep == 0) ep = 1;                     // Envelope : a step every period x 16
    envCount += clocks;
    uint32_t estep = ep << (16 + 4);
    while (envCount >= estep) {
        envCount -= estep;
        if (!envHolding) {
            envStep++;
            if ((reg[13] & 0x08) == 0) { if (envStep >= 16) { envStep = 16;envHolding = true; } }
            else if ((reg[13] & 0x01) && envStep >= 16) { envStep = 15;envHolding = true; }   // Hold
            else if (envStep >= 32) envStep = 0;
        }
    }
    int env = _EnvelopeLevel();
    for (int c = 0;c < 3;c++) {
        bool toneOn = (reg[7] & (1 << c)) == 0,noiseOn = (reg[7] & (8 << c)) == 0;
        bool out = (toneOutput[c] | !toneOn) & (noiseOutput | !noiseOn);
        if (!out) continue;
        int level = (reg[8 + c] & 0x10) ? env : (reg[8 + c] & 0x0F);
        mix += volumeTable[level];
    }
    return (int16_t)mix;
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
    PSGReset();
}

void PSGReset(void) {
    memset(reg,0,sizeof(reg));
    reg[7] = 0xBF;
    address = 0;
    noiseShift = 1;envStep = 0;envHolding = false;
}
