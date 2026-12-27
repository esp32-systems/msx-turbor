// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_memory.h
//      Purpose :   Memory as the CPU sees it : inlined by the Z80 and the R800 engines.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

extern uint8_t *msxReadPage[8],*msxWritePage[8];                                    // Where each 8K is (NULL : the device)
extern uint8_t *msxReadBase[8],*msxWriteBase[8];                                    // The same less its address, for the CPUs
extern uint8_t msxExtra[4];                                                         // The R800's extra cycles, in each 16K
extern bool msxWatchZero;                                                           // Page 0 is written by MSXWriteSlow(), and its
extern uint8_t *msxPage0Memory;                                                     // memory is this
extern bool msxAnyExtra;                                                            // Any of them
extern MSXDEVICE *msxPageDevice[8];
extern bool msxPage3Expanded;
extern uint8_t *msxPage7Memory;
uint8_t MSXReadSecondary(void);
void MSXWriteSecondary(uint8_t value);

uint8_t MSXReadSlow(uint16_t a);                                                     // Through the device's functions
void MSXWriteSlow(uint16_t a,uint8_t v);

//
//      How the processors see it (z80_execute.h). Reading $FFFF, an expanded slot's register, needs no check : MSXRemap()
//      puts its value in the RAM there, or makes the page go through MSXReadSlow(), which checks for it.
//
#define Z80_CODE(a)             ((const uint8_t *)msxReadPage[(a) >> 13])
#define Z80_READ_BASE(a)        ((const uint8_t *)msxReadBase[(a) >> 13])
#define Z80_WRITE_BASE(a)       (msxWriteBase[(a) >> 13])
#define Z80_READ_SLOW(a)        MSXReadSlow(a)
#define Z80_WRITE_SLOW(a,d)     MSXWriteSlow(a,d)
#define Z80_WRITE_IS_SLOW(a)    ((a) == 0xFFFF)
#define Z80_IN(p)               MSXIn(p)
#define Z80_OUT(p,d)            MSXOut(p,d)
#define Z80_TRAP()              TAPETrap()
