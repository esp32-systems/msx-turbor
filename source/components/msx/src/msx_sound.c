// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_sound.c
//      Purpose :   The sound : made a line at a time as the machine runs, into a ring
//                  buffer, which the sound output takes from.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each line makes the samples that fall in it (about 2.8 a line at 44.1kHz), so a
//      change to the sound (the PSG's volume used for samples, the key click, the PCM) is
//      heard when it happened, to the line. The output (another task or thread) takes them
//      from the buffer ; if it runs dry the last sample is repeated, if it fills the
//      newest are dropped. It is kept about a frame and a half full.
//
// *******************************************************************************************

#include "msx_local.h"
#include "sound_module.h"

#define BUFFER_SIZE     (4096)                                                      // Samples (a power of 2)

static int16_t buffer[BUFFER_SIZE];
static volatile uint32_t head = 0,tail = 0;                                         // Written at head, read at tail
static uint32_t perLine,fraction;                                                   // Samples a line, 16.16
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
 * @brief      Add a sound source, called for each sample (cleared by SNDBufferInitialise).
 */
void SNDBufferAddSource(SOUNDSOURCE source) {
    if (sourceCount < MAX_SOURCES) sources[sourceCount++] = source;
}

void SNDBufferClearSources(void) {
    sourceCount = 0;
}

void MSXClearSound(void) { tail = head; }

void SNDBufferSetRate(int linesPerSecond) {
    perLine = (uint32_t)(((uint64_t)SNDGetSampleFrequency() << 16) / linesPerSecond);
}

void SNDBufferInitialise(void) {
    SNDBufferSetRate(15734);
    SNDSetSource(_Render);
}

/**
 * @brief      Make a line's samples.
 */
void SNDBufferLine(void) {
    fraction += perLine;
    int n = fraction >> 16;fraction &= 0xFFFF;
    int fill = (int)(head - tail);
    int target = SNDGetSampleFrequency() / 30;                                      // About two frames
    bool drop = fill > target * 2;                                                  // Too full : drop them
    for (int i = 0;i < n;i++) {
        int s = PSGSample();
        if (PPIKeyClick()) s += 4000;
        if (PPICassetteOutput() && PPICassetteMotor()) s += 1500;
        for (int k = 0;k < sourceCount;k++) s += sources[k]();
        if (s > 32767) s = 32767;
        if (s < -32768) s = -32768;
        if (!drop && (int)(head - tail) < BUFFER_SIZE - 1) { buffer[head & (BUFFER_SIZE - 1)] = (int16_t)s;head++; }
        if (record != NULL) { int16_t v = (int16_t)s;fwrite(&v,2,1,record);recorded++; }
    }
}

// *******************************************************************************************
//
//      Recording the sound to a .wav file (16 bit mono), for comparing with openMSX's. The
//      samples are as made, a line at a time, whether the output takes them or not.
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
