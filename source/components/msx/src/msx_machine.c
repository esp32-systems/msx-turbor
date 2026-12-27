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
static bool ready = false;                                                          // There is a machine
static bool useR800 = false;                                                        // The menu's : not the Z80
static uint32_t frameCount = 0;
static int lineCycles = MSX_LINE_CYCLES;                                            // CPU cycles a line : its speed
static int lineDone = 0;                                                            // Run so far in this one
static bool nextR800;                                                               // Changing processor, or speed, after this
static int nextLineCycles;                                                          // instruction : see MSXSelectCPU()
static Z80STATE otherCPU;                                                           // The turbo R's, that isn't running
static bool firmware = false;                                                       // The menu's : Panasonic's own programs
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

static void (*zeroWatcher)(uint8_t v) = NULL;

void MSXWatchZero(void (*f)(uint8_t v)) { zeroWatcher = f;msxWatchZero = f != NULL; }

void MSXWriteSlow(uint16_t a,uint8_t v) {
    if (a == 0xFFFF && msxPage3Expanded) { MSXWriteSecondary(v);return; }
    if (msxWritePage[a >> 13] != NULL) { msxWritePage[a >> 13][a & 0x1FFF] = v;return; }   // ($FFFF comes here always)
    if (a < 0x2000 && msxPage0Memory != NULL) msxPage0Memory[a] = v;                // (Watched : see MSXWatchZero().)
    if (a == 0 && zeroWatcher != NULL) zeroWatcher(v);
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

#define Z80_NAME    MSXRunZ80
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
    return lineDone + (msxR800 ? R800CyclesDone() : z80.elapsed);
}

/**
 * @brief      Change the processor, or its speed. It is done after the instruction being run.
 *
 * @param[in]  r800    The R800, not the Z80. Each has its own registers
 * @param[in]  cycles  How many of its cycles there are in a line
 */
void MSXSelectCPU(bool r800,int cycles) {
    nextR800 = r800;nextLineCycles = cycles;
    z80.stop = z80.attention = (r800 != msxR800 || cycles != lineCycles);
}

/**
 * @brief      Do that.
 */
static void _ChangeCPU(void) {
    z80.stop = false;
    lineDone = lineDone * nextLineCycles / lineCycles;
    lineCycles = nextLineCycles;
    if (nextR800 == msxR800) return;
    msxR800 = nextR800;
    Z80STATE was = z80;
    z80 = otherCPU;otherCPU = was;
    z80.irq = was.irq;z80.nmi = was.nmi;z80.totalCycles = was.totalCycles;z80.elapsed = 0;
    memcpy(z80.breakAddress,was.breakAddress,sizeof(z80.breakAddress));
    z80.breakEnabled = was.breakEnabled;z80.breakHit = was.breakHit;
}

/**
 * @brief      Run the rest of the line.
 */
static void _RunLine(void) {
    while (lineDone < lineCycles) {
        const int done = Z80Execute(lineCycles - lineDone);
        lineDone += done;msxTStates += done;z80.elapsed = 0;
        if (!z80.stop) break;                                                       // (Or a breakpoint stopped it early.)
        _ChangeCPU();
    }
    lineDone = (lineDone > lineCycles) ? lineDone - lineCycles : 0;
}

/**
 * @return     The system clock : 3.58MHz T-states since power on.
 */
uint64_t MSXClock(void) {
    return systemClock + _LineCycles() * MSX_LINE_CYCLES / lineCycles;
}

/**
 * @return     VDP clocks into the line, 0-1367.
 */
int MSXLineClock(void) {
    int c = _LineCycles() * VDP_CLOCKS_LINE / lineCycles;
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
    #ifdef CPU_DEBUGGER
    DBGNewFrame();
    #endif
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
        _RunLine();
        systemClock += MSX_LINE_CYCLES;
        uint64_t t1 = COMClockMicroseconds();
        RS2Update();
        if ((frameLine & 7) == 7) SNDCatchUp();
        uint64_t t2 = COMClockMicroseconds();
        if (displayLine >= 0 && displayLine < VDP_DISPLAY_LINES) VIDOutputLine(displayLine);
        uint64_t t3 = COMClockMicroseconds();
        msxTimeCPU += t1 - t0;msxTimeOther += t2 - t1;msxTimeVideo += t3 - t2;
    }
    TAPEUpdate();
    if (++frameCount % 60 == 0 && model != MSX_MSX1) { RTCSave();PANSave(); }
    if (frameCount % 60 == 30) MSXCartridgesSave();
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
        p += sprintf(p,"SL\t");
        for (int i = 0;i < 4;i++) {
            int ps,ss;MSXGetPageSlot(i,&ps,&ss);
            if (ss < 0) p += sprintf(p,"%d  ",ps); else p += sprintf(p,"%d%d ",ps,ss);
        }
    }
    if (line == 1) sprintf(buffer,"LN\t%d",frameLine);
}

static void _DebugReset(void) {
    MSXReset(false);
}
#endif

const char *MSXModelName(MSXMODEL m) {
    static const char *names[] = { "MSX1","MSX2","MSX2+","turbo R","turbo R (Z80)" };
    return (m >= 0 && m < MSX_MODELS) ? names[m] : "?";
}

bool MSXIsReady(void) { return ready; }

MSXMODEL MSXGetModel(void) {
    return model;
}

/**
 * @brief      Another device's interrupt request (ORed with the VDP's).
 */
void MSXSetOtherIRQ(bool on) {
    otherIRQ = on;
    MSXUpdateIRQ();
}

/**
 * @brief      Set up what every machine has. MSXSetModel() is next.
 */
void MSXInitialise(void) {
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
}

//
//      An MSX1, 2 or 2+ can have the R800, which no real one did. The turbo R has both.
//
void MSXSetR800(bool on) { useR800 = on;MSXReset(true); }
bool MSXHasR800(void) { return (model >= MSX_TURBOR) ? model == MSX_TURBOR : useR800; }

bool MSXWantsR800(void) { return useR800; }

/**
 * @brief      Panasonic's own programs in the MSX2+ and turbo R's ROM, that start before BASIC.
 */
void MSXSetFirmware(bool on) {
    firmware = on;
    if (ready && model >= MSX_MSX2PLUS) MSXSetModel(model);
}
bool MSXHasFirmware(void) { return firmware; }

/**
 * @brief      Change the machine : its slots, devices and ROMs. Resets it.
 *
 * @return     false if a ROM it needs isn't there. The one there was goes on.
 */
bool MSXSetModel(MSXMODEL newModel) {
    if (MSXMissingROM(newModel) != NULL) {
        LOG("The %s needs %s",MSXModelName(newModel),MSXMissingROM(newModel));
        return false;
    }
    TAPESetup(true);RS2Remove();
    MSXIOClear();
    MSXSlotsClear();
    SNDClearSources();
    if (!MSXLoadROMs(newModel)) return false;
    if (!MCHBuild(newModel)) {
        LOG("Cannot set up the %s",MSXModelName(newModel));
        return false;
    }
    model = newModel;ready = true;
    MSXCartridgesInsert();
    TAPESetup(false);
    MSXReset(true);
    LOG("Machine : %s",MSXModelName(model));
    return true;
}

/**
 * @brief      Reset the machine. A cold reset clears the RAM, as at power on.
 */
void MSXReset(bool cold) {
    if (!ready) return;
    if (cold) MCHClearRAM();
    msxR800 = useR800 && model < MSX_TURBOR;
    lineCycles = msxR800 ? MSX_LINE_CYCLES * 2 : MSX_LINE_CYCLES;
    z80.stop = false;
    otherIRQ = false;
    MSXSlotsReset();
    VDPReset();
    PPIReset();
    PSGReset();
    FMReset();
    RS2Reset();
    MCHReset(model,cold);
    Z80Reset();R800Reset();
    Z80SetIRQ(false);
    otherCPU = z80;
    lineDone = 0;z80.elapsed = 0;
}
