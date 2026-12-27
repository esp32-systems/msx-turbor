// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ym2413.c
//      Purpose :   The YM2413 (OPLL) FM sound chip.
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Written from Yamaha's YM2413 application manual. What that doesn't have (the 15 instruments and the drums, the
//      envelope's steps, the noise and how the drums use it) is what others have measured, and read from the chip : they
//      are facts about it, and the code is our own.
//
//      It has 9 channels of two operators, or 6 and 5 drums. An operator is a sine wave, with an envelope. The first,
//      the modulator, changes the phase of the second, the carrier, which is what is heard.
//
//      An operator's level is an attenuation, so that adding them multiplies : 1/256ths of a halving. A sine wave is looked up
//      as an attenuation, the others are added, and a table turns the sum into a sample.
//
//          Registers   $00-$07 the user's instrument       $0E drums   $10-$18 the pitch, low 8 bits
//                      $20-$28 the pitch's top bit, octave, key on, sustain            $30-$38 instrument, volume
//
// *******************************************************************************************

#include "ym2413_module.h"
#include "common_module.h"
#include <math.h>
#include <string.h>

#define CHANNELS        (9)
#define SILENT          (127)                                                       // The envelope's lowest, in 3/8ths of a dB
#define KEY_NOTE        (1)                                                         // What holds a key on : the channel
#define KEY_DRUM        (2)                                                         // and the drum's bit

typedef enum { DAMP,ATTACK,DECAY,SUSTAIN,RELEASE } STAGE;

typedef struct {
    uint32_t phase;                                                                 // 10.9 bits
    uint32_t step;                                                                  // Added for each sample (without vibrato)
    int envelope;                                                                   // 0-127
    STAGE stage;
    int fixed;                                                                      // Its level, and the pitch's part of it
    uint8_t key;
    bool isCarrier;
    int output[2];                                                                  // The last two, for the feedback
    //
    //      From the instrument
    //
    uint8_t multiple;                                                               // Doubled : 1 is a half
    bool tremolo,vibrato,holds,keyScale,halfWave;
    uint8_t attack,decay,sustain,release;
    //
    //      How fast its envelope goes now, for each stage : its rate 0-63
    //
    uint8_t rates[5];
} OPERATOR;

static OPERATOR operators[CHANNELS * 2];                                            // Modulator, carrier, for each
static uint8_t registers[0x40];
static uint8_t feedback[CHANNELS];
static uint32_t counter;                                                            // Samples made
static uint32_t noise;
static uint16_t logSine[256],power[256];
static bool ready = false;

//
//      The instruments, as registers $00-$07. 0 is the user's, 16-18 the drums (bass ; hi hat and snare ; tom tom and cymbal).
//
static uint8_t instruments[19][8] = {
    { 0,0,0,0,0,0,0,0 },
    { 0x71,0x61,0x1E,0x17,0xD0,0x78,0x00,0x17 },{ 0x13,0x41,0x1A,0x0D,0xD8,0xF7,0x23,0x13 }, // Violin, guitar
    { 0x13,0x01,0x99,0x00,0xF2,0xC4,0x21,0x23 },{ 0x11,0x61,0x0E,0x07,0x8D,0x64,0x70,0x27 }, // Piano, flute
    { 0x32,0x21,0x1E,0x06,0xE1,0x76,0x01,0x28 },{ 0x31,0x22,0x16,0x05,0xE0,0x71,0x00,0x18 }, // Clarinet, oboe
    { 0x21,0x61,0x1D,0x07,0x82,0x81,0x11,0x07 },{ 0x33,0x21,0x2D,0x13,0xB0,0x70,0x00,0x07 }, // Trumpet, organ
    { 0x61,0x61,0x1B,0x06,0x64,0x65,0x10,0x17 },{ 0x41,0x61,0x0B,0x18,0x85,0xF0,0x81,0x07 }, // Horn, synthesizer
    { 0x33,0x01,0x83,0x11,0xEA,0xEF,0x10,0x04 },{ 0x17,0xC1,0x24,0x07,0xF8,0xF8,0x22,0x12 }, // Harpsichord, vibraphone
    { 0x61,0x50,0x0C,0x05,0xD2,0xF5,0x40,0x42 },{ 0x01,0x01,0x55,0x03,0xE9,0x90,0x03,0x02 }, // Synthesizer bass, acoustic bass
    { 0x41,0x41,0x89,0x03,0xF1,0xE4,0xC0,0x13 },                                    // Electric guitar
    { 0x01,0x01,0x18,0x0F,0xDF,0xF8,0x6A,0x6D },{ 0x01,0x01,0x00,0x00,0xC8,0xD8,0xA7,0x68 },
    { 0x05,0x01,0x00,0x00,0xF8,0xAA,0x59,0x55 }
};

static bool _Drums(void) { return (registers[0x0E] & 0x20) != 0; }
static int _Pitch(int c) { return registers[0x10 + c] | ((registers[0x20 + c] & 1) << 8); }
static int _Octave(int c) { return (registers[0x20 + c] >> 1) & 7; }

// *******************************************************************************************
//
//                                  Working out an operator
//
// *******************************************************************************************

/**
 * @brief      A channel's instrument, pitch or volume has changed.
 */
static void _Update(int c) {
    static const uint8_t multiples[16] = { 1,2,4,6,8,10,12,14,16,18,20,20,24,24,30,30 };
    static const uint8_t pitchLevels[16] = { 0,48,64,74,80,86,90,94,96,100,102,104,106,108,110,112 };   // 3/8ths of a dB : 6dB an octave
    const bool drum = _Drums() && c >= 6;
    const uint8_t *data = instruments[drum ? 10 + c : registers[0x30 + c] >> 4];
    const int pitch = _Pitch(c),octave = _Octave(c);
    feedback[c] = data[3] & 7;
    for (int i = 0;i < 2;i++) {
        OPERATOR *o = &operators[c * 2 + i];
        const uint8_t flags = data[i];
        o->isCarrier = i == 1;
        o->multiple = multiples[flags & 15];
        o->tremolo = (flags & 0x80) != 0;o->vibrato = (flags & 0x40) != 0;
        o->holds = (flags & 0x20) != 0;o->keyScale = (flags & 0x10) != 0;
        o->halfWave = (data[3] & (i == 0 ? 0x08 : 0x10)) != 0;
        o->attack = data[4 + i] >> 4;o->decay = data[4 + i] & 15;
        o->sustain = data[6 + i] >> 4;o->release = data[6 + i] & 15;
        o->step = (((uint32_t)pitch * 2 * o->multiple) << octave) >> 2;
        //
        //      The level : the volume, or the modulator's own, and less for higher notes.
        //
        int level = (i == 0) ? (data[2] & 0x3F) * 2 : (registers[0x30 + c] & 15) * 8;
        if (i == 0 && drum && c >= 7) level = (registers[0x30 + c] >> 4) * 8;       // The hi hat and the tom tom
        const int scale = data[2 + i] >> 6;
        int less = pitchLevels[pitch >> 5] - 16 * (7 - octave);
        if (scale != 0 && less > 0) level += less >> (3 - scale);
        o->fixed = level;
        const int faster = o->keyScale ? (octave << 1) | (pitch >> 8) : octave >> 1;
        const uint8_t speeds[5] = {                                                 // By stage
            12,o->attack,o->decay,o->holds ? 0 : o->release,
            (registers[0x20 + c] & 0x20) ? 5 : o->holds ? o->release : 7
        };
        for (int s = 0;s < 5;s++) {
            const int rate = speeds[s] * 4 + faster;
            o->rates[s] = (speeds[s] == 0) ? 0 : (rate > 63) ? 63 : rate;
        }
    }
}

/**
 * @brief      A key goes down, or up. A note already sounding dies away quickly before the next starts.
 */
static void _Key(OPERATOR *o,int bit,bool down) {
    const uint8_t was = o->key;
    if (down) o->key |= bit; else o->key &= ~bit;
    if (was == 0 && o->key != 0) o->stage = DAMP;
    if (was != 0 && o->key == 0 && (o->isCarrier || bit == KEY_DRUM)) o->stage = RELEASE;
}

static void _Keys(void) {
    const uint8_t drums = _Drums() ? registers[0x0E] & 0x1F : 0;
    static const uint8_t bits[6] = { 0x10,0x10,0x01,0x08,0x04,0x02 };               // Bass (2), hi hat, snare, tom tom, cymbal
    for (int c = 0;c < CHANNELS;c++) {
        for (int i = 0;i < 2;i++) _Key(&operators[c * 2 + i],KEY_NOTE,(registers[0x20 + c] & 0x10) != 0);
    }
    for (int i = 0;i < 6;i++) _Key(&operators[12 + i],KEY_DRUM,(drums & bits[i]) != 0);
}

void FMCWrite(uint8_t reg,uint8_t value) {
    reg &= 0x3F;
    if (reg >= 0x19 && reg < 0x20) reg -= 9;                                        // (Those above the last channel's are the first's)
    if (reg >= 0x29 && reg < 0x30) reg -= 9;
    if (reg >= 0x39) reg -= 9;
    const uint8_t was = registers[reg];
    registers[reg] = value;
    if (reg < 8) {
        instruments[0][reg] = value;
        for (int c = 0;c < CHANNELS;c++) if ((registers[0x30 + c] >> 4) == 0) _Update(c);
    } else if (reg == 0x0E) {
        if ((was ^ value) & 0x20) for (int c = 6;c < CHANNELS;c++) _Update(c);
        _Keys();
    } else if (reg >= 0x10) {
        _Update(reg & 15);
        if (reg >= 0x20 && reg < 0x30) _Keys();
    }
}

uint8_t FMCRegister(uint8_t reg) { return registers[reg & 0x3F]; }

/**
 * @brief      Power on.
 */
void FMCReset(void) {
    if (!ready) {
        ready = true;
        for (int i = 0;i < 256;i++) {
            logSine[i] = (uint16_t)lround(-log2(sin((i + 0.5) * M_PI / 512)) * 256);
            power[i] = (uint16_t)lround(exp2(-i / 256.0) * 2047);
        }
    }
    memset(registers,0,sizeof(registers));memset(operators,0,sizeof(operators));memset(instruments[0],0,8);
    for (int i = 0;i < CHANNELS * 2;i++) { operators[i].envelope = SILENT;operators[i].stage = RELEASE; }
    noise = 1;counter = 0;
    for (int c = 0;c < CHANNELS;c++) _Update(c);
}

bool FMCIsSilent(void) {
    for (int i = 1;i < CHANNELS * 2;i += 2) if (operators[i].envelope < SILENT || operators[i].key != 0) return false;
    if (_Drums()) for (int i = 14;i < 18;i++) if (operators[i].envelope < SILENT || operators[i].key != 0) return false;
    return true;
}

// *******************************************************************************************
//
//                                      Making the sound
//
// *******************************************************************************************

//
//      How much an envelope changes, in each of 8 turns, by the bottom 2 bits of its rate. Up to rate 47 a turn is
//      2 ^ (13 - rate / 4) samples ; from 52 it changes every sample, by this and more.
//
static const uint8_t changes[4][8] = {
    { 0,1,0,1,0,1,0,1 },{ 0,1,0,1,1,1,0,1 },{ 0,1,1,1,0,1,1,1 },{ 0,1,1,1,1,1,1,1 }
};

static inline __attribute__((always_inline)) int _Change(int rate,uint32_t n) {
    const int group = rate >> 2;
    if (group == 0) return 0;
    if (group < 13) {
        const int shift = 13 - group;
        return (n & ((1 << shift) - 1)) ? 0 : changes[rate & 3][(n >> shift) & 7];
    }
    if (group == 15) return 2;
    return changes[rate & 3][n & 7] + group - 13;
}

/**
 * @brief      The next step of an operator's envelope.
 */
static inline __attribute__((always_inline)) void _Envelope(OPERATOR *o,uint32_t n) {
    const int rate = o->rates[o->stage];
    if (o->stage == ATTACK) {
        if (rate >= 60) o->envelope = 0;
        else {
            const int change = _Change(rate,n);
            if (change != 0) o->envelope -= ((o->envelope * change * 5) >> 4) + 1;
        }
        if (o->envelope <= 0) { o->envelope = 0;o->stage = DECAY; }
        return;
    }
    if (o->envelope < SILENT || o->stage == DAMP) o->envelope += _Change(rate,n);
    if (o->envelope >= SILENT) {
        o->envelope = SILENT;
        if (o->stage == DAMP) { o->stage = ATTACK;o->phase = 0; }
    }
    if (o->stage == DECAY && o->envelope >= o->sustain * 8) o->stage = SUSTAIN;
}

/**
 * @brief      An operator's sample.
 *
 * @param[in]  phase  0-1023 (and beyond)
 * @param[in]  less   Its attenuation, 0-127
 */
static inline __attribute__((always_inline)) int _Wave(const OPERATOR *o,int phase,int less) {
    if (less >= SILENT) return 0;
    const bool negative = (phase & 0x200) != 0;
    if (negative && o->halfWave) return 0;
    const int n = logSine[(phase & 0x100) ? 255 - (phase & 0xFF) : phase & 0xFF] + (less << 4);
    const int v = (n >= 12 * 256) ? 0 : power[n & 255] >> (n >> 8);
    return negative ? -v : v;
}

/**
 * @brief      Make some samples.
 *
 * @param      output   Added to
 * @param[in]  samples  How many
 */
void KEEPINRAM(FMCRender)(int32_t *output,int samples) {
    static const int8_t vibratos[8][8] = {                                          // By the pitch's top 3 bits, and time
        { 0,0,0,0,0,0,0,0 },{ 0,0,1,0,0,0,-1,0 },{ 0,1,2,1,0,-1,-2,-1 },{ 0,1,3,1,0,-1,-3,-1 },
        { 0,2,4,2,0,-2,-4,-2 },{ 0,2,5,2,0,-2,-5,-2 },{ 0,3,6,3,0,-3,-6,-3 },{ 0,3,7,3,0,-3,-7,-3 }
    };
    const bool drums = _Drums();
    for (int s = 0;s < samples;s++) {
        const uint32_t n = ++counter;
        const int wave = (n >> 6) % 210;                                            // 3.7Hz, 0 to 4.9dB and back
        const int tremolo = (wave < 105 ? wave : 209 - wave) >> 3;
        const int turn = (n >> 10) & 7;                                             // 6.1Hz
        int mix = 0;
        for (int c = 0;c < CHANNELS;c++) {
            OPERATOR *m = &operators[c * 2],*o = m + 1;
            const bool isDrum = drums && c >= 7;
            if (o->envelope >= SILENT && o->key == 0 && !(isDrum && (m->envelope < SILENT || m->key != 0))) {
                if (isDrum) { m->phase += m->step;o->phase += o->step; }            // (The others use them.)
                if (m->envelope < SILENT) _Envelope(m,n);
                continue;
            }
            int vibrato = 0;
            if (m->vibrato || o->vibrato) vibrato = vibratos[_Pitch(c) >> 6][turn];
            m->phase += (m->vibrato && vibrato != 0) ? ((uint32_t)(_Pitch(c) * 2 + vibrato) * m->multiple << _Octave(c)) >> 2 : m->step;
            o->phase += (o->vibrato && vibrato != 0) ? ((uint32_t)(_Pitch(c) * 2 + vibrato) * o->multiple << _Octave(c)) >> 2 : o->step;
            _Envelope(m,n);_Envelope(o,n);
            if (isDrum) continue;                                                   // Below
            const int back = (feedback[c] == 0) ? 0 : (m->output[0] + m->output[1]) >> (8 - feedback[c]);
            m->output[1] = m->output[0];
            m->output[0] = _Wave(m,(m->phase >> 9) + back,m->envelope + m->fixed + (m->tremolo ? tremolo : 0));
            const int v = _Wave(o,(o->phase >> 9) + m->output[0] * 2,o->envelope + o->fixed + (o->tremolo ? tremolo : 0));
            mix += (drums && c == 6) ? v * 2 : v;
        }
        if (drums) {
            const OPERATOR *hat = &operators[14],*snare = &operators[15],*tom = &operators[16],*cymbal = &operators[17];
            const uint32_t h = hat->phase >> 9,y = cymbal->phase >> 9;
            const bool mixed = (((h >> 2) ^ (h >> 7)) | ((h >> 3) ^ (y >> 5)) | ((y >> 3) ^ (y >> 5))) & 1;
            const bool hiss = noise & 1;
            if (noise & 1) noise ^= 0x800200;
            noise >>= 1;
            int v = _Wave(hat,(mixed ? 0x200 : 0) | ((mixed ^ hiss) ? 0xD0 : 0x34),hat->envelope + hat->fixed);
            v += _Wave(snare,((h & 0x100) << 1) | (((h >> 8) & 1) ^ hiss ? 0x100 : 0),snare->envelope + snare->fixed);
            v += _Wave(tom,tom->phase >> 9,tom->envelope + tom->fixed);
            v += _Wave(cymbal,(mixed ? 0x200 : 0) | 0x80,cymbal->envelope + cymbal->fixed);
            mix += v * 2;
        }
        output[s] += mix;
    }
}
