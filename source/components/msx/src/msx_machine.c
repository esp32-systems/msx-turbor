// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_machine.c
//      Purpose :   The MSX : the CPU's memory and I/O, and running a line at a time.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A frame is 262 lines (313 when the VDP is set to PAL), each 228 Z80 T-states (1368
//      VDP clocks). For each line : the VDP is told the line has started (its F and FH
//      flags), the INT line is worked out, the CPU runs the line, the tape, sound and
//      other devices catch up, then the VDP draws the line if it is one of the 240 shown.
//
//      Not cycle exact : the VDP's registers are as they are at the end of a line when it
//      is drawn, and devices are updated a line at a time.
//
// *******************************************************************************************

#include "msx_local.h"
#include "msx_machines.h"
#include "msx_memory.h"
#include "sound_module.h"
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

uint64_t msxTimeCPU,msxTimeVideo,msxTimeOther,msxTimeDraw,msxTStates;
bool msxR800 = false;

static MSXMODEL model = MSX_MSX1;
static bool useR800 = false;                                                        // The menu's : not the Z80
static uint32_t frameCount = 0;
static int lineCycles = MSX_LINE_CYCLES;                                            // CPU cycles a line
static int cpuMultiplier = 1;                                                       // CPU clock / 3.58MHz (x2 : R800)
static int cyclesOver = 0;                                                          // Run past the end of the last line
static uint64_t systemClock = 0;                                                    // 3.58MHz T-states, at the line's start
static int frameLine = 0;
static bool otherIRQ = false;

// *******************************************************************************************
//
//                                  Memory, as the CPU sees it
//
// *******************************************************************************************


uint8_t MSXReadSlow(uint16_t a) {
    if (a >= 0xE000 && msxPage7Memory != NULL) {                                    // (Expanded, not RAM : see MSXRemap().)
        return (a == 0xFFFF) ? MSXReadSecondary() : msxPage7Memory[a & 0x1FFF];
    }
    if (a == 0xFFFF && msxPage3Expanded) return MSXReadSecondary();
    MSXDEVICE *d = msxPageDevice[a >> 13];
    return (d != NULL && d->read != NULL) ? d->read(d,a) : 0xFF;
}

void MSXWriteSlow(uint16_t a,uint8_t v) {
    MSXDEVICE *d = msxPageDevice[a >> 13];
    if (d != NULL && d->write != NULL) d->write(d,a,v);
}

/**
 * @brief      Change memory, if it is RAM (control.py).
 */
void MSXPoke(uint16_t a,uint8_t v) {
    if (msxWritePage[a >> 13] != NULL && !(a == 0xFFFF && msxPage3Expanded)) msxWritePage[a >> 13][a & 0x1FFF] = v;
}

int MSXGetPage(int page) {
    int primary,secondary;
    MSXGetPageSlot(page,&primary,&secondary);
    return primary * 4 + (secondary < 0 ? 0 : secondary);
}

/**
 * @return     Memory as the CPU sees it, without side effects (the debugger).
 */
uint8_t MSXPeek(uint16_t a) {
    if (a == 0xFFFF && msxPage3Expanded) return MSXReadSecondary();
    uint8_t *p = msxReadPage[a >> 13];
    if (p == NULL && a >= 0xE000) p = msxPage7Memory;                               // (Expanded, not RAM : see MSXRemap().)
    if (p != NULL) return p[a & 0x1FFF];
    MSXDEVICE *d = msxPageDevice[a >> 13];
    if (d == NULL) return 0xFF;
    if (d->peek != NULL) return d->peek(d,a);
    return 0xFF;
}

// *******************************************************************************************
//
//                                  The CPU, and the clock
//
// *******************************************************************************************

#define Z80_READ(a)         _Read(a)
#define Z80_FETCH(a)        _Read(a)
#define Z80_WRITE(a,d)      _Write(a,d)
#define Z80_IN(p)           MSXIn(p)
#define Z80_OUT(p,d)        MSXOut(p,d)
#define Z80_M1_WAIT         (1)                                                     // The MSX's wait state on M1
#define Z80_EXECUTE_NAME    MSXRunZ80
#define Z80_CYCLESRUN_NAME  Z80CyclesRun
#include "z80_execute.h"

/**
 * @brief      Run whichever processor it is. (Both keep their registers in z80, so the debugger is the
 *             same for both.)
 */
int Z80ExecuteInstructions(int cycles) {
    return msxR800 ? R800ExecuteInstructions(cycles) : MSXRunZ80(cycles);
}

#ifdef CPU_DEBUGGER
int Z80Execute(int cycles) { return DBGExecute(cycles); }
#else
int Z80Execute(int cycles) { return Z80ExecuteInstructions(cycles); }
#endif

/**
 * @return     CPU cycles into the line, at the start of the instruction being run.
 */
static inline int _LineCycles(void) {
    return cyclesOver + (msxR800 ? R800CyclesDone() : Z80CyclesRun());
}

/**
 * @brief      Switch between the Z80 (3.58MHz) and the R800 (7.16MHz) : the turbo R.
 */
void MSXSelectR800(bool r800) {
    msxR800 = r800;
    MSXSetCPUMultiplier(r800 ? 2 : 1);
}

/**
 * @return     The system clock : 3.58MHz T-states since power on.
 */
uint64_t MSXClock(void) {
    return systemClock + _LineCycles() / cpuMultiplier;
}

/**
 * @return     VDP clocks into the line, 0-1367.
 */
int MSXLineClock(void) {
    int c = _LineCycles() * 6 / cpuMultiplier;
    return (c < VDP_CLOCKS_LINE) ? c : VDP_CLOCKS_LINE - 1;
}

/**
 * @brief      Work out the INT line : the VDP's, or any other device's.
 */
void MSXUpdateIRQ(void) {
    Z80SetIRQ(VDPInterrupt() || otherIRQ);
}

// *******************************************************************************************
//
//                                      Running
//
// *******************************************************************************************

/**
 * @brief      Run one frame, a line at a time.
 *
 * @param[in]  draw  false : run it, but don't draw it
 */
void MSXRunFrame(bool draw) {
    int lines = MSXFrameLines();
    #ifdef CPU_DEBUGGER
    static bool wasShowing = false;                                                 // Not over the debugger : all
    if (wasShowing && !DBGIsShowing()) MSXRedrawAll();                              // drawn again when it goes.
    wasShowing = DBGIsShowing();
    if (wasShowing) draw = false;
    #endif
    VIDSkipDrawing(!draw);
    PPIUpdateKeyboard();
    VDPStartFrame();
    for (frameLine = 0;frameLine < lines;frameLine++) {
        uint64_t t0 = COMClockMicroseconds();
        int displayLine = frameLine - MSX_FIRST_LINE - (VDPIsPAL() ? 25 : 0);
        VDPBeamLine(displayLine);
        MSXUpdateIRQ();
        int want = lineCycles - cyclesOver;
        int done = (want <= 0) ? 0 : Z80Execute(want);
        cyclesOver = cyclesOver + done - lineCycles;
        if (cyclesOver < 0) cyclesOver = 0;                                         // (A breakpoint stopped it early.)
        systemClock += MSX_LINE_CYCLES;msxTStates += done;
        uint64_t t1 = COMClockMicroseconds();
        TAPEUpdate();
        SNDBufferLine();
        uint64_t t2 = COMClockMicroseconds();
        if (displayLine >= 0 && displayLine < VDP_DISPLAY_LINES) VIDOutputLine(displayLine);
        uint64_t t3 = COMClockMicroseconds();
        msxTimeCPU += t1 - t0;msxTimeOther += t2 - t1;msxTimeVideo += t3 - t2;
    }
    if (++frameCount % 60 == 0 && model != MSX_MSX1) RTCSave();
}

uint32_t MSXGetFrameCount(void) { return frameCount; }
int MSXFrameLines(void) { return VDPIsPAL() ? 313 : 262; }

// *******************************************************************************************
//
//                                      Set up
//
// *******************************************************************************************

#ifdef CPU_DEBUGGER
//
//      The debugger's lines : the slots in each page, and the line.
//
static void _DebugInfo(int line,char *buffer) {
    if (line == 0) {
        char *p = buffer;
        p += sprintf(p,"SL ");
        for (int i = 0;i < 4;i++) {
            int ps,ss;MSXGetPageSlot(i,&ps,&ss);
            if (ss < 0) p += sprintf(p,"%d  ",ps); else p += sprintf(p,"%d%d ",ps,ss);
        }
    }
    if (line == 1) sprintf(buffer,"LN %3d",frameLine);
}

static void _DebugReset(void) {
    MSXReset(false);
}
#endif

const char *MSXModelName(MSXMODEL m) {
    static const char *names[] = { "MSX1","MSX2","MSX2+","turbo R","turbo R (Z80)" };
    return (m >= 0 && m < MSX_MODELS) ? names[m] : "?";
}

MSXMODEL MSXGetModel(void) {
    return model;
}

/**
 * @brief      Set the CPU's speed, as a multiple of 3.58MHz (the R800 is 2).
 */
void MSXSetCPUMultiplier(int multiplier) {
    cpuMultiplier = multiplier;
    lineCycles = MSX_LINE_CYCLES * multiplier;
}

/**
 * @brief      Another device's interrupt request (ORed with the VDP's).
 */
void MSXSetOtherIRQ(bool on) {
    otherIRQ = on;
    MSXUpdateIRQ();
}

/**
 * @brief      Set up the machine, and reset it.
 *
 * @param[in]  roms  Its system ROMs (SYSTEMROM's order)
 *
 * @return     false if it can't be.
 */
bool MSXInitialise(const uint8_t *const *roms) {
    static bool once = false;
    if (!once) {
        once = true;
        VDPInitialise();
        VDPSetLineClock(MSXLineClock);
        VIDInitialise();
        SNDBufferInitialise();
        #ifdef CPU_DEBUGGER
        DBGSetMachine(MSXPeek,_DebugInfo,_DebugReset);
        #endif
    }
    MSXSetSystemROMs(roms);
    return MSXSetModel(MSX_MSX1);
}

void MSXSetR800(bool on) { useR800 = on;MSXReset(true); }
bool MSXHasR800(void) { return useR800; }

/**
 * @brief      Change the machine : its slots, devices and ROMs. Resets it.
 */
bool MSXSetModel(MSXMODEL newModel) {
    MSXIOClear();
    MSXSlotsClear();
    if (!MCHBuild(newModel)) {
        LOG("Cannot set up the %s",MSXModelName(newModel));
        return false;
    }
    model = newModel;
    MSXCartridgesInsert();
    MSXReset(true);
    LOG("Machine : %s",MSXModelName(model));
    return true;
}

/**
 * @brief      Reset the machine. A cold reset clears the RAM, as at power on.
 */
void MSXReset(bool cold) {
    if (cold) MCHClearRAM();
    MSXSelectR800(useR800);
    otherIRQ = false;
    MSXSlotsReset();
    VDPReset();
    PPIReset();
    PSGReset();
    MCHReset(model);
    Z80Reset();
    Z80SetIRQ(false);
    cyclesOver = 0;
}
