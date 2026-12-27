// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_machines.h
//      Purpose :   The machines : what is in each one's slots and on its ports.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

bool MCHBuild(MSXMODEL model);                                                      // Slots, ports and ROMs
void MCHClearRAM(void);                                                             // Power on : RAM cleared
void MCHReset(MSXMODEL model,bool cold);                                             // The machine's own reset
int MCHCartridgeSlot(int cartridge);                                                // Primary slot of cartridge 0/1

void MSXSetOtherIRQ(bool on);
