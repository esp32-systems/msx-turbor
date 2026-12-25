// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_media.c
//      Purpose :   Cartridges, disks, typing, the menu : (not yet).
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "msx_local.h"

void MSXTypeText(const char *text) { PPITypeText(text); }
bool MSXMenuUpdate(void) { return false; }
