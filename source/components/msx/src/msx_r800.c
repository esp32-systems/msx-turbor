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
//      -   Memory that isn't the DRAM is slower : each byte has a page break, and takes 1 cycle more
//          in the machine's ROMs, or 2 in the cartridge slots (msxExtra[]).
//      -   The VDP can only be used every 8us, 57 cycles. The S1990 stops the R800 until then.
//
//      The R800 and the Z80 share the CPU state (z80) : the turbo R switches between them.
//
// *******************************************************************************************

#include "msx_local.h"
#include "msx_memory.h"

#define R800_REFRESH_EVERY  (210)                                                   // Cycles from one refresh to the next
#define R800_REFRESH_TAKES  (25)                                                    // and how long it takes (after an even cycle).
#define R800_IO_CYCLES      (6)                                                     // An I/O access, after the wait.
#define R800_VDP_EVERY      (57)                                                    // Between two uses of the VDP (8us)

static int r800Before = 3;                                                          // The kind of the last access (z80_execute.h)
static uint32_t r800Base;                                                           // Cycles run before this part of the line.
static uint32_t r800NextRefresh = R800_REFRESH_EVERY;                               // When the next refresh is due.
static int r800DoneBefore;                                                          // Cycles of this line run before this part.
static uint32_t r800VDPReady;                                                       // When the VDP can be used again.

#define R800_NOW(c)         (r800Base + (uint32_t)(c))                              // The R800's clock.

/**
 * @brief      The S1990 keeps the R800 waiting, so that it doesn't use the VDP too often.
 *
 * @return     How long, in cycles.
 */
static inline int _PortWait(uint16_t port,uint32_t now) {
    if ((port & 0xFC) != 0x98) return 0;
    int32_t wait = (int32_t)(r800VDPReady - now);
    if (wait < 0 || wait > R800_VDP_EVERY) wait = 0;
    r800VDPReady = now + wait + R800_VDP_EVERY;
    return wait;
}

#define R800_EXTRA(a)       (msxExtra[(a) >> 14])
#define R800_ANY_EXTRA()    (msxAnyExtra)
#define R800_PORT_WAIT(p,t) _PortWait(p,t)
#define R800_INTERNAL(n)    cycles += (n)
#define Z80_R800
#define Z80_NAME            R800Run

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
    while (r800DoneBefore < cyclesWanted && !z80.stop) {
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
            if (r800Before == 0 && msxExtra[z80.pc >> 14] == 0) c++;                // The code has a page break after it,
            r800Before = 3;                                                         // unless it was to have one anyway.
            r800DoneBefore += c;r800Base += c;
            z80.r++;
        }
    }
    const int all = r800DoneBefore;
    r800DoneBefore = 0;z80.elapsed = 0;
    return all;
}

/**
 * @return     Cycles run so far in this call of R800ExecuteInstructions().
 */
int R800CyclesDone(void) {
    return r800DoneBefore + z80.elapsed;
}

/**
 * @brief      It has been reset, or it is about to run after the Z80 has.
 */
void R800Reset(void) { r800Before = 3; }
