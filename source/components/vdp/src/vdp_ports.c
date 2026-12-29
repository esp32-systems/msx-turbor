// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vdp_ports.c
//      Purpose :   V9958 ports, registers and status registers.
//      Date :      6th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "vdp_module.h"
#include "vdp_module_local.h"
#include "display_module.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

VDPSTATE vdp;                                                                       // All the VDP's state
uint8_t *vdpVRAM = NULL;                                                            // Video RAM : on the heap, as on the board
                                                                                    // 128K of .bss stops it starting.
static VDPLINECLOCK lineClock = NULL;                                               // How far through the line (machine)

/**
 * @brief      Set the function that says how far through the current line the machine is.
 */
void VDPSetLineClock(VDPLINECLOCK clock) {
    lineClock = clock;
}

/**
 * @return     true if the VDP is set to PAL (313 lines, 50Hz).
 */
bool VDPIsPAL(void) {
    return (vdp.reg[9] & R9_NT) != 0;
}

//
//      The MSX2 BIOS palette (R,G,B 0-7), which the VDP is reset to here.
//
static const uint8_t defaultPalette[16][3] = {
    {0,0,0},{0,0,0},{1,6,1},{3,7,3},{1,1,7},{2,3,7},{5,1,1},{2,6,7},
    {7,1,1},{7,3,3},{6,6,1},{6,6,4},{1,4,1},{6,2,5},{5,5,5},{7,7,7}
};

/**
 * @brief      Reset the VDP to its power on state : registers zero (so the display is
 *             blanked), VRAM clear, the MSX2 palette.
 */
void VDPReset(void) {
    if (vdpVRAM == NULL) {                                                          // Internal RAM : it is read for
        #ifdef RUNTIME                                                              // every line drawn.
        vdpVRAM = malloc(VDP_VRAM_SIZE);
        #else
        vdpVRAM = heap_caps_malloc(VDP_VRAM_SIZE,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        #endif
        if (vdpVRAM == NULL) { ERROR("No memory for VRAM");return; }
    }
    uint32_t version = vdp.colourVersion;
    memset(&vdp,0,sizeof(vdp));
    memset(vdpVRAM,0,VDP_VRAM_SIZE);
    for (int i = 0;i < 16;i++) {
        vdp.palette[i][0] = (defaultPalette[i][0] << 4) | defaultPalette[i][2];
        vdp.palette[i][1] = defaultPalette[i][1];
    }
    vdp.colourVersion = version + 1;
}

/**
 * @brief      Reset the VDP, the first time.
 */
void VDPInitialise(void) {
    static bool isInitialised = false;
    if (isInitialised) return;
    isInitialised = true;
    VDPReset();
}

/**
 * @return     The current screen mode, from the mode bits in R#0 and R#1.
 */
VDPSCREENMODE KEEPINRAM(VDPGetScreenMode)(void) {
    return _VDPModeOf(&vdp);
}

/**
 * @return     true in the modes where the VRAM address is 14 bits plus R#14, without carry
 *             into R#14 : those with neither M4 nor M5. They are the TMS9918's, and also its
 *             undefined ones, with two of M1 to M3. (Super Boy III writes with M1 and M3 set.)
 */
static bool _VDPIs16kMode(void) {
    return (VDPGetScreenMode() & 0x18) == 0;
}

/**
 * @brief      Advance the VRAM address after a port 0 access.
 */
static void _VDPIncrementAddress(void) {
    if (_VDPIs16kMode()) {
        vdp.address = (vdp.address & 0x1C000) | ((vdp.address + 1) & 0x3FFF);      // Wraps within 16k.
    } else {
        vdp.address = (vdp.address + 1) & 0x1FFFF;                                  // Carries into R#14.
        vdp.reg[14] = vdp.address >> 14;
    }
}

/**
 * @brief      Write to a control register, with its side effects.
 *
 * @param[in]  reg    Register number
 * @param[in]  value  Value written
 */
void VDPRegisterWritten(int reg,uint8_t value) {
    if (reg > 46) return;                                                           // No such register.
    uint8_t old = vdp.reg[reg];
    vdp.reg[reg] = value;
    switch(reg) {
        case 0:                                                                     // Mode change may change the colours
            if (((old ^ value) & 0x0E) != 0) vdp.colourVersion++;                  // (G7 uses its own).
            if ((value & R0_IE1) == 0) {                                            // FH is only kept while it can interrupt.
                uint32_t save = VDP_LOCK();
                vdp.status[1] &= ~S1_FH;
                VDP_UNLOCK(save);
            }
            break;
        case 1:
            if (((old ^ value) & 0x18) != 0) vdp.colourVersion++;
            break;
        case 7:
            vdp.colourVersion++;                                                    // Border may be a G7 colour.
            break;
        case 8:
            if (((old ^ value) & R8_TP) != 0) vdp.colourVersion++;
            break;
        case 13:                                                                    // Blink period : restart blinking.
            vdp.blinkOn = (value >> 4) != 0;
            vdp.blinkCounter = vdp.blinkOn ? (value >> 4) * 10 : (value & 0x0F) * 10;
            break;
        case 14:                                                                    // VRAM address bits 14-16.
            vdp.reg[14] = value & 7;
            vdp.address = (vdp.address & 0x3FFF) | ((uint32_t)(value & 7) << 14);
            break;
        case 15:
            vdp.reg[15] = value & 0x0F;
            break;
        case 16:                                                                    // Palette pointer resets the palette latch.
            vdp.reg[16] = value & 0x0F;
            vdp.paletteLatched = false;
            break;
        case 44:                                                                    // Colour register, data for HMMC/LMMC
            VDPCommandColourWritten(value);
            break;
        case 46:                                                                    // Command register.
            VDPCommandStart(value);
            break;
    }
}

/**
 * @brief      Write a register, as if written to port 1.
 */
void VDPWriteRegister(int reg,uint8_t value) {
    VDPWritePort(VDP_PORT_CONTROL,value);
    VDPWritePort(VDP_PORT_CONTROL,0x80 | (reg & 0x3F));
}

bool vdpIsOld = false;                                                              // Only a TMS9918's registers and ports

/**
 * @brief      Have only the registers and ports of a TMS9918 : programs written for one may use others, which come round again.
 */
void VDPSetOld(bool on) { vdpIsOld = on; }

/**
 * @brief      Write to a port.
 *
 * @param[in]  port   Port number 0-3
 * @param[in]  value  Value to write
 */
void VDPWritePort(int port,uint8_t value) {
    if (vdpIsOld) port &= 1;
    switch(port & 3) {
        case VDP_PORT_DATA:                                                         // VRAM write.
            vdp.controlLatched = false;
            vdpVRAM[vdp.address] = value;
            vdp.readAhead = value;
            _VDPIncrementAddress();
            break;

        case VDP_PORT_CONTROL:
            if (!vdp.controlLatched) {                                              // First byte : data or address low.
                vdp.controlLatch = value;
                vdp.controlLatched = true;
                if (vdpIsOld) vdp.address = (vdp.address & 0x1FF00) | value;        // (A TMS9918's address has it at once.)
            } else {
                vdp.controlLatched = false;
                if (vdpIsOld) vdp.address = ((value & 0x3F) << 8) | vdp.controlLatch;   // and this, even if it is for a register.
                if (value & 0x80) {                                                 // Register write.
                    if (vdpIsOld) VDPRegisterWritten(value & 7,(value & 7) == 0 ? vdp.controlLatch & 3 : vdp.controlLatch);
                    else VDPRegisterWritten(value & 0x3F,vdp.controlLatch);
                } else {                                                            // VRAM address.
                    vdp.address = ((uint32_t)vdp.reg[14] << 14) | ((value & 0x3F) << 8) | vdp.controlLatch;
                    if ((value & 0x40) == 0) {                                      // Read : fetch the first byte.
                        vdp.readAhead = vdpVRAM[vdp.address];
                        _VDPIncrementAddress();
                    }
                }
            }
            break;

        case VDP_PORT_PALETTE:
            if (!vdp.paletteLatched) {                                              // First byte : red and blue.
                vdp.paletteLatch = value;
                vdp.paletteLatched = true;
            } else {                                                                // Second byte : green.
                vdp.paletteLatched = false;
                int p = vdp.reg[16] & 0x0F;
                vdp.palette[p][0] = vdp.paletteLatch & 0x77;
                vdp.palette[p][1] = value & 0x07;
                vdp.reg[16] = (p + 1) & 0x0F;
                vdp.colourVersion++;
            }
            break;

        case VDP_PORT_INDIRECT: {
            int reg = vdp.reg[17] & 0x3F;
            if (reg != 17) VDPRegisterWritten(reg,value);                          // R#17 can't be written this way.
            if ((vdp.reg[17] & 0x80) == 0) {                                        // Auto increment.
                vdp.reg[17] = (reg + 1) & 0x3F;
            }
            break;
        }
    }
}

/**
 * @return     true during horizontal retrace (approximately).
 */
static bool _VDPHorizontalRetrace(void) {
    int t = (lineClock != NULL) ? lineClock() : 0;                                  // Of the 1368 clocks of a line, the
    return t < 100 || t >= 100 + 1024 + 56;                                         // 256 dots are 1024, after the left border.
}

/**
 * @return     true during vertical retrace : the top and bottom borders, and blanking.
 */
static bool _VDPVerticalRetrace(void) {
    int line = vdp.beamLine - VDPTopBorder();
    return line < 0 || line >= VDPActiveLines();
}

/**
 * @brief      FH when it can't interrupt. It isn't kept then : it is only there from the end of the line's picture to the
 *             start of the next line. (Space Manbow looks at it like this, before it is ready for one.)
 */
static bool _VDPIsAtLine(void) {
    const int t = (lineClock != NULL) ? lineClock() : 0;
    const int line = vdp.beamLine - VDPTopBorder() - ((t < 100) ? 1 : 0);
    if (t >= 100 && t < 100 + 1024 + 56) return false;
    return line >= 0 && line < VDPActiveLines() && ((line + vdp.reg[23]) & 0xFF) == vdp.reg[19];
}

/**
 * @brief      Read a status register, with its side effects.
 *
 * @param[in]  reg   Status register 0-9
 *
 * @return     Its value
 */
static uint8_t _VDPReadStatusRegister(int reg) {
    uint8_t v = 0xFF;
    uint32_t save;
    switch(reg) {
        case 0:                                                                     // F, 5S and C are cleared by reading.
            save = VDP_LOCK();
            v = vdp.status[0];
            vdp.status[0] &= 0x1F;
            VDP_UNLOCK(save);
            break;
        case 1:                                                                     // FH is cleared by reading. ID is 2 (V9958)
            save = VDP_LOCK();
            v = vdp.status[1] | (2 << 1);
            vdp.status[1] = 0;
            VDP_UNLOCK(save);
            if ((vdp.reg[0] & R0_IE1) == 0 && _VDPIsAtLine()) v |= S1_FH;
            break;
        case 2:                                                                     // TR VR HR BD 1 1 EO CE
            v = (vdp.commandRunning ? 0x80 : 0) | 0x0C |                            // TR : only when a command wants a byte, or has one
                (_VDPVerticalRetrace() ? 0x40 : 0) |
                (_VDPHorizontalRetrace() ? 0x20 : 0) |
                (vdp.borderDetected ? 0x10 : 0) |
                (vdp.oddField ? 0x02 : 0) |
                (vdp.commandRunning ? 0x01 : 0);
            break;
        case 3:
            v = vdp.status[3];
            break;
        case 4:
            v = 0xFE | vdp.status[4];
            break;
        case 5:                                                                     // Reading S#5 clears S#3 to S#6.
            save = VDP_LOCK();
            v = vdp.status[5];
            vdp.status[3] = vdp.status[4] = vdp.status[5] = vdp.status[6] = 0;
            VDP_UNLOCK(save);
            break;
        case 6:
            v = 0xFC | vdp.status[6];
            break;
        case 7:                                                                     // Colour register ; reading moves LMCM on.
            v = vdp.status[7];
            VDPCommandStatus7Read();
            break;
        case 8:
            v = vdp.status[8];
            break;
        case 9:                                                                     // Reading S#9 clears BD.
            v = 0xFE | vdp.status[9];
            vdp.borderDetected = false;
            break;
    }
    return v;
}

/**
 * @brief      Read from a port.
 *
 * @param[in]  port  Port number 0-3 ; only 0 (VRAM) and 1 (status) can be read.
 *
 * @return     Value read
 */
uint8_t VDPReadPort(int port) {
    uint8_t v = 0xFF;
    switch(port & 3) {
        case VDP_PORT_DATA:                                                         // VRAM : return the byte read ahead.
            vdp.controlLatched = false;
            v = vdp.readAhead;
            vdp.readAhead = vdpVRAM[vdp.address];
            _VDPIncrementAddress();
            break;
        case VDP_PORT_CONTROL:                                                      // Status register R#15.
            vdp.controlLatched = false;
            v = _VDPReadStatusRegister(vdp.reg[15] & 0x0F);
            break;
    }
    return v;
}

/**
 * @brief      Read a status register and set R#15 back to 0.
 */
uint8_t VDPReadStatus(int reg) {
    VDPWriteRegister(15,reg);
    uint8_t v = VDPReadPort(VDP_PORT_CONTROL);
    VDPWriteRegister(15,0);
    return v;
}

/**
 * @return     true if the INT line is asserted : vertical (F with IE0) or line (FH with IE1)
 */
bool VDPInterrupt(void) {
    return ((vdp.status[0] & S0_F) && (vdp.reg[1] & R1_IE0)) ||
           ((vdp.status[1] & S1_FH) && (vdp.reg[0] & R0_IE1));
}

/**
 * @return     A control register, for the debugger and tests.
 */
uint8_t VDPReadRegisterDebug(int reg) {
    return vdp.reg[reg & 63];
}
