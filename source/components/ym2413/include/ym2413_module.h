// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ym2413_module.h
//      Purpose :   The YM2413 (OPLL) FM sound chip.
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define FM_RATE             (49716)                                                 // Samples a second (3.579545MHz / 72)

void FMCReset(void);
void FMCWrite(uint8_t reg,uint8_t value);                                           // Register $00-$38
uint8_t FMCRegister(uint8_t reg);                                                   // What was written
void FMCRender(int32_t *output,int samples);                                        // At that rate : a channel is up to +-2047,
                                                                                    // a drum twice that
bool FMCIsSilent(void);                                                             // Nothing is sounding
