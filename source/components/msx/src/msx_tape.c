// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_tape.c
//      Purpose :   The cassette : .cas and .wav files.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A tape is a line of half waves, each with a length. A .wav file is made into that as it is read. A .cas file has only
//      the bytes, with a mark (8 bytes) where each block starts, so its half waves are made up as they are wanted :
//      silence, a header of short waves, then for each byte a 0, its bits from the lowest, and two 1s. A 0 is one wave
//      of 1200Hz, and a 1 is two of 2400Hz.
//
//      It is read in two ways :
//
//      -   Quickly. The BIOS's tape routines ($00E1-$00F0) are changed to ED FE and RET. ED FE isn't an instruction, and
//          comes to TAPETrap(), which does what the routine does, taking the half waves as fast as it can.
//      -   As the real one is, through bit 7 of the PSG's register 14. A program with its own loader does that. While
//          one is reading, the MSX runs as fast as it will go (msx_run.c), unless real speed was chosen.
//
//      Both move the same tape on, so a loader can start in one way, and go on in the other.
//
//      Saving is only by the BIOS's routines. Each block is added to the end of the .cas file.
//
// *******************************************************************************************

#include "msx_local.h"
#include <ctype.h>

#define ONE_HALF        (746)                                                       // T-states of a half wave of 2400Hz (a 1),
#define ZERO_HALF       (1491)                                                      // and of 1200Hz (a 0)
#define LONG_HEADER     (16000)                                                     // Waves of 2400Hz before a file's name
#define SHORT_HEADER    (4000)                                                      // and before the rest of it
#define GAP             (MSX_CLOCK_HZ)                                              // The silence before that
#define END             (-1)                                                        // No more half waves
#define HALF_UNIT       (4)                                                         // A .wav's are kept in this many T-states
#define READS_A_FRAME   (200)                                                       // More than this is a loader

static const uint8_t mark[8] = { 0x1F,0xA6,0xDE,0xBA,0xCC,0x13,0x7D,0x74 };

static char tapeName[MSX_NAME_SIZE];
static uint8_t *cas = NULL;                                                         // A .cas file
static uint32_t casSize,casAt;                                                      // and the next byte of it
static uint16_t *waves = NULL;                                                      // A .wav file's half waves
static uint32_t waveCount,waveRoom,waveAt;
static bool fast = true;

static int stage,left;                                                              // A .cas : 0 in a block, 1 its gap, 2 its header
static uint16_t shifter;                                                            // The byte being sent, and its 0 and 1s
static int bitsLeft,halvesLeft;

static bool level;                                                                  // The signal now,
static int64_t untilChange;                                                         // and how long until it changes, in T-states
static uint64_t lastClock;                                                          // when it was worked out
static int reads;                                                                   // Times it was read in this frame
static bool loading;                                                                // A program's own loader is reading it

static int oneLength;                                                               // Reading : a 1's half wave
static int pending;                                                                 // and one that was read too far

static uint8_t saved[6][3];                                                         // The BIOS's, that were changed
static uint8_t *savedFrom = NULL;

// *******************************************************************************************
//
//                                  The half waves
//
// *******************************************************************************************

/**
 * @brief      The next half wave of a .cas file.
 */
static int _CASHalf(void) {
    if (stage == 1) { stage = 2;return GAP; }
    if (stage == 2) {
        if (left-- > 0) return ONE_HALF;
        stage = 0;bitsLeft = halvesLeft = 0;
    }
    if (halvesLeft == 0) {
        if (bitsLeft == 0) {
            while (casAt + 8 <= casSize && (casAt & 7) == 0 && memcmp(cas + casAt,mark,8) == 0) {   // A new block
                casAt += 8;
                bool isName = casAt + 10 <= casSize && (cas[casAt] == 0xD0 || cas[casAt] == 0xD3 || cas[casAt] == 0xEA);
                for (int i = 1;i < 10 && isName;i++) isName = cas[casAt + i] == cas[casAt];
                stage = 1;left = (isName ? LONG_HEADER : SHORT_HEADER) * 2;
                return _CASHalf();
            }
            if (casAt >= casSize) return END;
            shifter = (cas[casAt++] << 1) | 0x600;bitsLeft = 11;
        }
        halvesLeft = (shifter & 1) ? 4 : 2;
    }
    const int length = (shifter & 1) ? ONE_HALF : ZERO_HALF;
    if (--halvesLeft == 0) { shifter >>= 1;bitsLeft--; }
    return length;
}

static int _Half(void) {
    if (cas != NULL) return _CASHalf();
    if (waveAt >= waveCount) return END;
    int length = 0;
    do length += waves[waveAt];while (waves[waveAt++] == 0xFFFF && waveAt < waveCount);     // (A long one is in pieces.)
    return length * HALF_UNIT;
}

static void _Rewind(void) {
    casAt = waveAt = 0;stage = 0;left = bitsLeft = halvesLeft = 0;
    level = false;untilChange = 0;pending = 0;
    lastClock = MSXClock();
}

// *******************************************************************************************
//
//                                      As a real one
//
// *******************************************************************************************

static bool _IsIn(void) { return cas != NULL || waves != NULL; }

/**
 * @return     The signal, now.
 */
bool TAPEInput(void) {
    if (!_IsIn()) return false;
    const uint64_t now = MSXClock();
    const int64_t passed = (int64_t)(now - lastClock);
    lastClock = now;reads++;
    if (!PPICassetteMotor()) return level;
    untilChange -= passed;
    while (untilChange <= 0) {
        const int half = _Half();
        if (half == END) { untilChange = 1 << 30;break; }
        level = !level;untilChange += half;
    }
    return level;
}

/**
 * @brief      Once a frame : is a loader reading it ?
 */
void TAPEUpdate(void) {
    loading = fast && reads > READS_A_FRAME && _IsIn() && PPICassetteMotor() && (cas == NULL ? waveAt < waveCount : casAt < casSize);
    reads = 0;
    if (loading) STGLoading();
    if (!PPICassetteMotor()) lastClock = MSXClock();                                // (It has stopped.)
}

bool MSXTapeIsTurning(void) { return PPICassetteMotor(); }
bool MSXTapeIsLoading(void) { return loading; }

// *******************************************************************************************
//
//                                  The BIOS's routines
//
// *******************************************************************************************

static int _NextHalf(void) {
    if (pending != 0) { const int p = pending;pending = 0;return p; }
    return _Half();
}

/**
 * @brief      Find a header, and how long its waves are.
 *
 * @return     false if there are no more.
 */
static bool _ReadHeader(void) {
    int run = 0;
    int64_t total = 0;
    while (true) {
        const int half = _NextHalf();
        if (half == END) return false;
        const int average = (run == 0) ? half : (int)(total / run);
        if (half > average * 3 / 4 && half < average * 5 / 4 && half < ZERO_HALF * 2) { run++;total += half; }
        else if (run > 400 && half < average * 3 && half >= average * 5 / 4) {      // The first 0
            oneLength = average;pending = half;
            return true;
        } else if (run <= 400 || half >= average * 3) { run = 0;total = 0; }        // (An odd one in a long header does no harm.)
    }
}

/**
 * @return     A byte, or -1 if it can't be read.
 */
static int _ReadByte(void) {
    int half,byte = 0;
    do {                                                                            // Its 0, after any 1s
        half = _NextHalf();
        if (half == END || half > oneLength * 6) return -1;
    } while (half < oneLength * 3 / 2);
    if (_NextHalf() == END) return -1;
    for (int bit = 0;bit < 8;bit++) {
        half = _NextHalf();
        if (half == END) return -1;
        if (half < oneLength * 3 / 2) {                                             // A 1 is four short ones
            for (int i = 0;i < 3;i++) if (_NextHalf() == END) return -1;
            byte |= 1 << bit;
        } else if (_NextHalf() == END) return -1;
    }
    return byte;
}

/**
 * @brief      Add bytes to the end of the .cas file (in memory).
 */
static bool _Add(const uint8_t *data,uint32_t size) {
    uint8_t *more = realloc(cas,casSize + size + 8);
    if (more == NULL) return false;
    cas = more;
    memcpy(cas + casSize,data,size);casSize += size;
    return true;
}

/**
 * @brief      Start a block. Marks are at multiples of 8.
 */
static bool _StartBlock(void) {
    static const uint8_t zeros[8] = { 0 };
    if (waves != NULL) return false;                                                // (Not on to a .wav)
    if (cas == NULL) snprintf(tapeName,sizeof(tapeName),"%ssaved.cas",MSX_OWN_DIRECTORY);
    if (casSize & 7) { if (!_Add(zeros,8 - (casSize & 7))) return false; }
    return _Add(mark,8);
}

/**
 * @brief      ED FE : one of the BIOS's routines, the one that PC is in.
 */
void TAPETrap(void) {
    int byte;
    bool ok = true;
    if (savedFrom == NULL) return;
    STGLoading();
    switch (z80.pc - 2) {
        case 0xE1:                                                                  // TAPION : start reading
            z80.iff1 = z80.iff2 = false;
            ok = _IsIn() && _ReadHeader();
            break;
        case 0xE4:                                                                  // TAPIN : a byte
            byte = _IsIn() ? _ReadByte() : -1;
            ok = byte >= 0;z80.af.b.h = byte;
            break;
        case 0xEA:                                                                  // TAPOON : start writing
            z80.iff1 = z80.iff2 = false;
            ok = _StartBlock();
            break;
        case 0xED: ok = _Add(&z80.af.b.h,1);break;                                  // TAPOUT : a byte
        case 0xF0:                                                                  // TAPOOF : stop
            if (cas != NULL && !MSXSaveFile(tapeName,cas,casSize)) { LOG("Can't save %s",tapeName); }
            __attribute__((fallthrough));
        case 0xE7: z80.iff1 = z80.iff2 = true;break;                                // TAPIOF : stop
        default: return;
    }
    if (ok) z80.af.b.l &= ~1; else z80.af.b.l |= 1;
}

/**
 * @brief      Change the BIOS's routines, or put them back.
 */
static void _ChangeBIOS(void) {
    static const uint8_t change[3] = { 0xED,0xFE,0xC9 };
    const MSXMODEL model = MSXGetModel();
    if (savedFrom != NULL) for (int i = 0;i < 6;i++) memcpy(savedFrom + 0xE1 + i * 3,saved[i],3);
    savedFrom = NULL;
    if (!fast || model >= MSX_TURBOR) return;
    savedFrom = MSXSystemROMCopy(model == MSX_MSX1 ? ROM_MSX1 : model == MSX_MSX2 ? ROM_MSX2 : ROM_MSX2P);
    if (savedFrom == NULL || savedFrom[0xE1] != 0xC3) { savedFrom = NULL;return; }  // (Not a BIOS)
    for (int i = 0;i < 6;i++) {
        memcpy(saved[i],savedFrom + 0xE1 + i * 3,3);
        memcpy(savedFrom + 0xE1 + i * 3,change,3);
    }
}

/**
 * @param[in]  isGoing  The machine's ROMs are about to be : put it back
 */
void TAPESetup(bool isGoing) {
    if (isGoing) { const bool was = fast;fast = false;_ChangeBIOS();fast = was; } else _ChangeBIOS();
}

void MSXSetTapeFast(bool on) { fast = on;if (MSXIsReady()) _ChangeBIOS(); }
bool MSXIsTapeFast(void) { return fast; }

// *******************************************************************************************
//
//                                      Putting it in
//
// *******************************************************************************************

//
//      Reading a .wav, in pieces : it is made into half waves as it comes.
//
static struct {
    int channels,bytes;                                                             // A sample's
    uint32_t rate;
    uint32_t skip;                                                                  // Bytes to miss
    int header;                                                                     // Bytes of a chunk's header so far
    uint8_t chunk[24];
    bool inData,isFormat;
    uint32_t dataLeft;
    bool high;
    int peak;                                                                       // How loud it has been, falling slowly
    int centre;                                                                     // In 1/256ths
    uint64_t sample,lastEdge;                                                       // Counted
    int partial;                                                                    // Bytes of a sample so far
    uint8_t sampleBytes[8];
} wav;

static uint32_t _Long(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

static bool _AddWave(uint64_t length) {
    length /= HALF_UNIT;
    do {
        if (waveCount == waveRoom) {
            waveRoom = (waveRoom == 0) ? 65536 : waveRoom + waveRoom / 2;
            uint16_t *more = realloc(waves,waveRoom * 2);
            if (more == NULL) return false;
            waves = more;
        }
        waves[waveCount++] = (length >= 0xFFFF) ? 0xFFFF : (uint16_t)length;
        length -= (length >= 0xFFFF) ? 0xFFFF : length;
    } while (length > 0);
    return true;
}

static bool _Sample(int v) {
    wav.centre += (v * 256 - wav.centre) / 1024;                                    // (Some aren't about 0.)
    v -= wav.centre / 256;
    const int size = abs(v);
    if (size > wav.peak) wav.peak = size; else wav.peak -= wav.peak / 4096;
    const int limit = (wav.peak / 8 > 500) ? wav.peak / 8 : 500;                    // So that noise doesn't count
    wav.sample++;
    if (wav.high ? v > -limit : v < limit) return true;
    wav.high = !wav.high;
    const uint64_t now = wav.sample * MSX_CLOCK_HZ / wav.rate;
    const bool ok = _AddWave(now - wav.lastEdge);
    wav.lastEdge = now;
    return ok;
}

/**
 * @brief      Some of the file. MSXReadFile() calls it.
 */
static bool _WAVPart(const uint8_t *p,uint32_t size) {
    while (size > 0) {
        if (wav.skip > 0) {
            const uint32_t n = (wav.skip < size) ? wav.skip : size;
            wav.skip -= n;p += n;size -= n;
            continue;
        }
        if (!wav.inData) {
            wav.chunk[wav.header++] = *p++;size--;
            if (wav.header == 8 && !wav.isFormat) {
                const uint32_t length = _Long(wav.chunk + 4);
                if (memcmp(wav.chunk,"RIFF",4) == 0) { wav.header = 0;wav.skip = 4; }
                else if (memcmp(wav.chunk,"fmt ",4) == 0) wav.isFormat = true;
                else if (memcmp(wav.chunk,"data",4) == 0) {
                    if (wav.rate == 0 || wav.bytes < 1 || wav.bytes > 4 || wav.channels < 1) return false;
                    wav.inData = true;wav.dataLeft = length;
                } else { wav.header = 0;wav.skip = (length + 1) & ~1u; }
            } else if (wav.header == 24 && wav.isFormat) {
                if ((wav.chunk[8] | (wav.chunk[9] << 8)) != 1 && wav.chunk[8] != 0xFE) return false;    // (Only plain samples)
                wav.channels = wav.chunk[10];wav.rate = _Long(wav.chunk + 12);wav.bytes = wav.chunk[22] / 8;
                wav.skip = ((_Long(wav.chunk + 4) + 1) & ~1u) - 16;
                wav.header = 0;wav.isFormat = false;
            }
            continue;
        }
        if (wav.dataLeft == 0) return true;
        const int frame = wav.channels * wav.bytes;
        if (wav.partial < wav.bytes) wav.sampleBytes[wav.partial] = *p;             // (The first channel)
        p++;size--;wav.dataLeft--;
        if (++wav.partial < frame) continue;
        wav.partial = 0;
        const uint8_t *b = wav.sampleBytes;
        const int v = (wav.bytes == 1) ? (b[0] - 0x80) * 256 : (int16_t)(b[wav.bytes - 2] | (b[wav.bytes - 1] << 8));
        if (!_Sample(v)) return false;
    }
    return true;
}

static void _Remove(void) {
    free(cas);cas = NULL;casSize = 0;
    free(waves);waves = NULL;waveCount = waveRoom = 0;
    tapeName[0] = '\0';loading = false;
}

/**
 * @brief      Put a tape in, rewound.
 *
 * @param[in]  name  A .cas or .wav file, or NULL to take it out
 *
 * @return     true if it is in.
 */
bool MSXInsertTape(const char *name) {
    _Remove();_Rewind();
    if (name == NULL) return true;
    const char *dot = strrchr(name,'.');
    bool ok;
    if (dot != NULL && tolower((uint8_t)dot[1]) == 'w') {
        memset(&wav,0,sizeof(wav));
        ok = MSXReadFile(name,_WAVPart) && waveCount > 0;
        if (ok) LOG("Tape : %s (%u half waves, %u seconds)",name,(unsigned)waveCount,(unsigned)(wav.sample / wav.rate));
    } else {
        cas = MSXLoadFile(name,&casSize);
        ok = cas != NULL && casSize > 0;
        if (ok) LOG("Tape : %s (%u bytes)",name,(unsigned)casSize);
    }
    if (!ok) { LOG("Can't use the tape %s",name);_Remove();return false; }
    snprintf(tapeName,sizeof(tapeName),"%s",name);
    return true;
}

const char *MSXGetTape(void) { return _IsIn() ? tapeName : NULL; }
void MSXRewindTape(void) { _Rewind(); }

/**
 * @return     How far through it is, in 100ths.
 */
int MSXTapePosition(void) {
    if (cas != NULL) return (int)((uint64_t)casAt * 100 / casSize);
    return (waveCount == 0) ? 0 : (int)((uint64_t)waveAt * 100 / waveCount);
}
