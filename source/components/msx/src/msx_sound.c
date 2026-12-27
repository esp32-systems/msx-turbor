// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_sound.c
//      Purpose :   The sound : made as the machine runs, into a ring
//                  buffer, which the sound output takes from.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each sound source adds its samples to a block of them. The block is from where the sound was last made
//      to now, and is made (SNDCatchUp()) before anything changes a sound, and every 8 lines. So a change
//      is heard when it happened, to the sample : the PSG's volume used to play recorded sound, the key click,
//      and the PCM. The output (another task or thread) takes them from the buffer ; if it runs dry the last
//      sample is repeated, if it fills the newest are dropped. It is kept about a frame and a half full.
//
// *******************************************************************************************

#include "msx_local.h"
#include "sound_module.h"

#define BUFFER_SIZE     (4096)                                                      // Samples (a power of 2)
#define BLOCK_SIZE      (64)                                                        // Made at once
#define CLICK_LEVEL     (4000)
#define CASSETTE_LEVEL  (1500)

static int16_t buffer[BUFFER_SIZE];
static volatile uint32_t head = 0,tail = 0;                                         // Written at head, read at tail
static uint64_t madeTo;                                                             // The clock (MSXClock()) it is made as far as
static uint32_t fraction,perClock;                                                  // Samples a clock, 0.32
static int16_t last = 0;
static FILE *record = NULL;                                                         // Recording (-wav)
static uint32_t recorded;

#define MAX_SOURCES     (6)
static SOUNDSOURCE sources[MAX_SOURCES];                                            // Others : SCC, FM, PCM ...
static int sourceCount = 0;

/**
 * @brief      The output's source : take from the buffer.
 */
static void _Render(int16_t *stereo,int frames) {
    for (int i = 0;i < frames;i++) {
        if (tail != head) { last = buffer[tail & (BUFFER_SIZE - 1)];tail++; }
        stereo[i * 2] = stereo[i * 2 + 1] = last;
    }
}

/**
 * @brief      Add a sound source (again does nothing).
 */
void SNDAddSource(SOUNDSOURCE source) {
    for (int i = 0;i < sourceCount;i++) if (sources[i] == source) return;
    if (sourceCount < MAX_SOURCES) sources[sourceCount++] = source;
}

void SNDClearSources(void) { sourceCount = 0; }

void MSXClearSound(void) { tail = head; }

/**
 * @brief      The sounds that are just an output of the PPI.
 */
static void _PPISound(int32_t *mix,int n) {
    const int level = (PPIKeyClick() ? CLICK_LEVEL : 0) + (PPICassetteOutput() && PPICassetteMotor() ? CASSETTE_LEVEL : 0);
    if (level != 0) for (int i = 0;i < n;i++) mix[i] += level;
}

void SNDBufferInitialise(void) {
    perClock = (uint32_t)(((uint64_t)SNDGetSampleFrequency() << 32) / MSX_CLOCK_HZ);
    SNDSetSource(_Render);
}

/**
 * @brief      Make some samples.
 */
static void _Make(int n) {
    int32_t mix[BLOCK_SIZE];
    memset(mix,0,n * sizeof(int32_t));
    _PPISound(mix,n);
    for (int k = 0;k < sourceCount;k++) sources[k](mix,n);
    const int target = SNDGetSampleFrequency() / 30;                                // About two frames
    const bool drop = (int)(head - tail) > target * 2;                              // Too full : drop them
    for (int i = 0;i < n;i++) {
        int s = mix[i] * 3 / 4;                                                     // (So all of them at once seldom clip.)
        if (s > 32767) s = 32767;
        if (s < -32768) s = -32768;
        if (!drop && (int)(head - tail) < BUFFER_SIZE - 1) { buffer[head & (BUFFER_SIZE - 1)] = (int16_t)s;head++; }
        if (record != NULL) { int16_t v = (int16_t)s;fwrite(&v,2,1,record);recorded++; }
    }
}

/**
 * @brief      Make the sound as far as now.
 */
void SNDCatchUp(void) {
    const uint64_t now = MSXClock();
    if (now <= madeTo) return;
    uint32_t clocks = (now - madeTo > MSX_CLOCK_HZ / 10) ? MSX_CLOCK_HZ / 10 : (uint32_t)(now - madeTo);
    madeTo = now;
    const uint64_t f = fraction + (uint64_t)clocks * perClock;
    fraction = (uint32_t)f;
    for (int n = (int)(f >> 32);n > 0;n -= BLOCK_SIZE) _Make(n > BLOCK_SIZE ? BLOCK_SIZE : n);
}

//
//      Recording the sound to a .wav file (16 bit mono), for comparing with openMSX's. The samples are
//      as made, whether the output takes them or not.
//
// *******************************************************************************************

static void _WAVHeader(FILE *f,uint32_t samples) {
    uint32_t rate = SNDGetSampleFrequency(),bytes = samples * 2;
    uint8_t h[44] = { 'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,1,0,
                      0,0,0,0,0,0,0,0,2,0,16,0,'d','a','t','a' };
    #define _PUT32(o,v) { h[o] = (v) & 0xFF;h[o+1] = ((v) >> 8) & 0xFF;h[o+2] = ((v) >> 16) & 0xFF;h[o+3] = (v) >> 24; }
    _PUT32(4,36 + bytes);_PUT32(24,rate);_PUT32(28,rate * 2);_PUT32(40,bytes);
    fseek(f,0,SEEK_SET);fwrite(h,1,44,f);fseek(f,0,SEEK_END);
}

bool MSXRecordSound(const char *name) {
    MSXRecordSoundEnd();
    record = fopen(name,"wb");
    if (record == NULL) { LOG("Can't write %s",name);return false; }
    recorded = 0;_WAVHeader(record,0);
    return true;
}

void MSXRecordSoundEnd(void) {
    if (record == NULL) return;
    _WAVHeader(record,recorded);
    fclose(record);record = NULL;
}

//
//      A sound output of 8 bits, that a few cartridges have.
//
#define DAC_VOLUME      (58)

static int dacLevel = 0;

static void _DACSound(int32_t *mix,int n) { for (int i = 0;i < n;i++) mix[i] += dacLevel; }
void DACInitialise(void) { dacLevel = 0;SNDAddSource(_DACSound); }
void DACWrite(uint8_t v) { SNDCatchUp();dacLevel = (v - 0x80) * DAC_VOLUME; }
