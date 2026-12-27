// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_tape.c
//      Purpose :   The cassette : not yet (the input is quiet).
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "msx_local.h"

bool TAPEInput(void) { return false; }
void TAPEUpdate(void) { }
void TAPETrap(void) { }
bool MSXInsertTape(const char *name) { return false; }
const char *MSXGetTape(void) { return NULL; }
void MSXRewindTape(void) { }
