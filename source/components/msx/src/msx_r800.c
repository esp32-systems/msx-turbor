// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_r800.c
//      Purpose :   The R800 : the turbo R's CPU. The Z80's instructions (the same decoder,
//                  z80_execute.h), MULUB and MULUW, and its own timing.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The R800 runs at 7.16MHz. Its time is counted from what it does on the bus, as
//      openMSX does (measured on a real FS-A1ST, by its authors) :
//
//      -   Each byte fetched (opcodes, operands) is a cycle, and one more when it is in a
//          different 256 byte page of the DRAM from the last access (a page break).
//      -   Each byte read or written is a cycle. A run of reads, or of writes, has a page
//          break first : the data is taken to be in another page from the code. After them
//          the next fetch has a page break, back to the code.
//      -   Some instructions take more (or less) than that : the instruction tables give
//          the difference (R800CYC(), z80gen.py's R800 numbers). A JR or DJNZ taken is one
//          more ; a JP, JP (HL) or RST is one more and its next fetch has a page break.
//      -   I/O : a cycle, then a wait for the next even cycle (the slower I/O bus), the
//          access, then 6 cycles.
//      -   Refresh of the DRAM : every 210 cycles, a wait for an even cycle then 25 more,
//          and a page break.
//      -   Taking an interrupt : 4 cycles (IM 1) or 10 (IM 2) besides the accesses.
//
//      Not done yet : the slower ROM (1 more cycle a byte, and a page break) and the
//      cartridge slots (2 more) ; until then all memory is taken to be the internal DRAM.
//
//      The R800 and the Z80 share the CPU state (z80) : the turbo R switches between them.
//
// *******************************************************************************************

#include "msx_local.h"
#include "msx_memory.h"

#define R800_REFRESH_EVERY  (210)                                                   // Cycles from one refresh to the next
#define R800_REFRESH_TAKES  (25)                                                    // and how long it takes (after an even cycle).
#define R800_IO_CYCLES      (6)                                                     // An I/O access, after the wait.

#define R800_READING        (0x10000)                                               // r800Page in a run of reads,
#define R800_WRITING        (0x20000)                                               // in a run of writes,
#define R800_BREAK          (0x30000)                                               // or : the next fetch has a page break.

static unsigned r800Page = R800_BREAK;                                              // The page last fetched from, or the above.
static uint32_t r800Base;                                                           // Cycles run before this part of the line.
static uint32_t r800NextRefresh = R800_REFRESH_EVERY;                               // When the next refresh is due.
static int r800DoneBefore;                                                          // Cycles of this line run before this part.

#define R800_NOW            (r800Base + (uint32_t)cycles)                           // The R800's clock.

#define Z80_FETCH(a)        ({ uint16_t _a = (a);unsigned _p = _a >> 8;cycles += 1 + (_p != r800Page);r800Page = _p;_Read(_a); })
#define Z80_READ(a)         ({ uint16_t _a = (a);cycles += 1 + (r800Page != R800_READING);r800Page = R800_READING;_Read(_a); })
#define Z80_WRITE(a,d)      ({ uint16_t _a = (a);cycles += 1 + (r800Page != R800_WRITING);r800Page = R800_WRITING;_Write(_a,d); })
#define Z80_IN(p)           ({ cycles += 1 + (R800_NOW & 1);uint8_t _v = MSXIn(p);cycles += R800_IO_CYCLES;_v; })
#define Z80_OUT(p,d)        ({ cycles += 1 + (R800_NOW & 1);MSXOut(p,d);cycles += R800_IO_CYCLES; })
#define Z80_M1_WAIT         (0)
#define Z80_R800
#define R800_INTERNAL(n)    cycles += (n)

#define Z80CYC(n)           ((void)0)                                               // (The Z80's timings : not used.)
#define Z80TAKEN(n)         ((void)0)                                               // (R800JR() instead, for JR and DJNZ.)
#define Z80REPEAT(x)        ((void)(x))                                             // (A repeat costs the same again.)
#define Z80INTCYC(n)        ((n) == 19 ? 10 : ((n) == 11 ? 1 : 4))                  // IM 2, NMI, IM 1 / IM 0
#define Z80HALTCYC          (1)

#define R800CYC(n)          cycles += (n)
#define R800JR()            { cycles += 1;if ((PC & 0xFF) == 0) r800Page = R800_BREAK; }   // (Ending a page :
#define R800JUMP()          { cycles += 1;r800Page = R800_BREAK; }                  // a page break, as openMSX.)

#define Z80_EXECUTE_NAME    R800Run
#define Z80_CYCLESRUN_NAME  R800CyclesRun

#include "z80_execute.h"

/**
 * @brief      Run the R800 for (at least) a number of cycles, with the refreshes.
 *
 * @param[in]  cyclesWanted  Cycles to run
 *
 * @return     Cycles run.
 */
int R800ExecuteInstructions(int cyclesWanted) {
    r800DoneBefore = 0;
    while (r800DoneBefore < cyclesWanted) {
        int part = cyclesWanted - r800DoneBefore;                                   // Up to the next refresh.
        int toRefresh = (int)(r800NextRefresh - r800Base);
        if (toRefresh < part) part = (toRefresh > 0) ? toRefresh : 0;
        if (part > 0) {
            int done = R800Run(part);
            r800DoneBefore += done;r800Base += done;
            #ifdef CPU_DEBUGGER
            if (z80.breakHit) break;                                                // (Stopped by a breakpoint.)
            #endif
        }
        if ((int32_t)(r800Base - r800NextRefresh) >= 0) {                           // A refresh is due.
            do r800NextRefresh += R800_REFRESH_EVERY;while ((int32_t)(r800Base - r800NextRefresh) >= 0);
            int c = (r800Base & 1) + R800_REFRESH_TAKES;
            r800DoneBefore += c;r800Base += c;
            r800Page = R800_BREAK;z80.r++;
        }
    }
    return r800DoneBefore;
}

/**
 * @return     Cycles run so far in this call of R800ExecuteInstructions().
 */
int R800CyclesDone(void) {
    return r800DoneBefore + R800CyclesRun();
}
