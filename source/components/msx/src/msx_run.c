// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_run.c
//      Purpose :   Running the MSX in real time, or faster.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A frame is 262 lines (313 for PAL) of 228 of the Z80's T-states : 59.92 or 50.16 a second. Frame n is due at the start
//      time + n frames, worked out from the total, so it doesn't drift.
//
//      One that is late is still run, but isn't drawn, though 10 a second always are. If it is very late
//      it starts again from now. Faster than real, only as many are drawn as can be seen. While it is
//      paused (control.py) nothing runs, but for the frames RUN asked for.
//

#include "msx_local.h"
#include "commit.h"                                                                 // BUILD_COMMIT (made by the build)
#include "sound_module.h"

#define FRAME_CLOCKS    (MSXFrameLines() * MSX_LINE_CYCLES)                         // T-states in a frame
#define SEEN_US         (16000)                                                     // Faster than real, one is only drawn this often.
#define ALWAYS_US       (100000)                                                    // However late, one is drawn this often.
#define VERY_LATE       (10)                                                        // Frames

static int speed = 1;                                                               // Times real speed, 0 for flat out
static bool paused = false;
static uint32_t framesLeft = 0;                                                     // Paused, but run these first
static bool drawNext = false;                                                       // Whatever else, draw the next
static uint64_t startTime = 0,framesSince = 0;                                      // Frame n is due at the start + n frames
static uint32_t framesDrawn = 0;
static bool wasLoading = false;                                                     // A tape is : flat out, whatever the speed

//
//      Flat out it is silent, as the sound would be too fast.
//
static void _StartAgain(void) {
    SNDMute(paused || speed == 0 || wasLoading);
    startTime = COMClockMicroseconds();framesSince = 0;
}

void MSXStartClock(void) { _StartAgain(); }

void MSXSetSpeed(int times) {
    speed = (times < 0) ? 0 : (times > MSX_MAX_SPEED) ? MSX_MAX_SPEED : times;
    _StartAgain();
}

int MSXGetSpeed(void) { return speed; }

uint32_t MSXFrameMicroseconds(void) {
    const uint32_t us = (uint32_t)(FRAME_CLOCKS * 1000000.0 / MSX_CLOCK_HZ + 0.5);  // 16,688 or 19,937
    return speed == 0 ? us : us / speed;
}

void MSXPause(bool on) {
    paused = on;framesLeft = 0;
    _StartAgain();
}

bool MSXIsPaused(void) { return paused; }

/**
 * @brief      Run some frames, then pause.
 */
void MSXRunFrames(uint32_t frames) { MSXPause(true);framesLeft = frames; }

uint32_t MSXFramesLeft(void) { return framesLeft; }
uint32_t MSXGetFramesDrawn(void) { return framesDrawn; }
void MSXDrawNextFrame(void) { drawNext = true; }
const char *MSXBuildCommit(void) { return BUILD_COMMIT; }

/**
 * @brief      Run a frame if it is time for one. Call it all the time.
 *
 * @return     true if it did.
 */
bool MSXUpdate(void) {
    static uint64_t lastDrawn = 0;
    static int lines = 0;
    if (MSXFrameLines() != lines) { lines = MSXFrameLines();_StartAgain(); }        // (It has changed to PAL, or from it.)
    if (paused && framesLeft == 0) return false;
    const uint64_t now = COMClockMicroseconds();
    bool draw = true;
    if (MSXTapeIsLoading() != wasLoading) { wasLoading = !wasLoading;_StartAgain(); }
    if (speed != 0 && !wasLoading) {
        const uint64_t due = startTime + framesSince * FRAME_CLOCKS * 1000000 / ((uint64_t)MSX_CLOCK_HZ * speed);
        if (now < due) return false;
        if (now - due > MSXFrameMicroseconds() * VERY_LATE) _StartAgain();
        else draw = now - due < MSXFrameMicroseconds() || now - lastDrawn >= ALWAYS_US;
    }
    if (speed != 1 || wasLoading) draw = now - lastDrawn >= SEEN_US;
    if (drawNext) { drawNext = false;draw = true; }
    if (draw) { lastDrawn = now;framesDrawn++; }
    MSXRunFrame(draw);
    framesSince++;
    if (framesLeft != 0) framesLeft--;
    return true;
}
