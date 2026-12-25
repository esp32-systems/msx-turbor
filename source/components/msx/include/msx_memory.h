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

extern uint8_t *msxReadPage[8],*msxWritePage[8];
extern MSXDEVICE *msxPageDevice[8];
extern bool msxPage3Expanded;
extern uint8_t *msxPage7Memory;
uint8_t MSXReadSecondary(void);
void MSXWriteSecondary(uint8_t value);

uint8_t MSXReadSlow(uint16_t a);                                                     // Through the device's functions
void MSXWriteSlow(uint16_t a,uint8_t v);

//
//      $FFFF, an expanded slot's register, needs no check here : MSXRemap() puts its value in
//      the RAM there, or makes the page go through MSXReadSlow(), which checks for it.
//
static inline __attribute__((always_inline)) uint8_t _Read(uint16_t a) {
    uint8_t *p = msxReadPage[a >> 13];
    return (__builtin_expect(p != NULL,1)) ? p[a & 0x1FFF] : MSXReadSlow(a);
}

static inline __attribute__((always_inline)) void _Write(uint16_t a,uint8_t v) {
    if (__builtin_expect(a == 0xFFFF,0) && msxPage3Expanded) { MSXWriteSecondary(v);return; }
    uint8_t *p = msxWritePage[a >> 13];
    if (__builtin_expect(p != NULL,1)) p[a & 0x1FFF] = v; else MSXWriteSlow(a,v);
}

