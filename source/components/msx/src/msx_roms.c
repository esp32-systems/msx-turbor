// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_roms.c
//      Purpose :   The system ROMs : which each machine needs, and reading them.
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each is a file in /systems/roms/msx-turbor on the storage. Only the chosen machine's are in memory, as the turbo R's
//      is 4MB. Some can be missing : the machine works without what they are for.
//
//      On the PC, one that isn't on the storage is looked for in roms/msx-turbor beside the program as well.
//
//      On the board the BIOS is copied to internal RAM, if there is room, as it is quicker.
//
// *******************************************************************************************

#include "msx_local.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#include "storage_module.h"
#endif

#define M(n)            (1 << (n))                                                  // The machines it is for
#define TURBO_R         (M(MSX_TURBOR) | M(MSX_TURBOR_Z80))

static const struct {
    const char *name;
    uint32_t size;
    uint8_t needed,used;                                                            // The machines that must have it, and that use it
    bool quick;                                                                     // Copied to internal RAM (the board)
} romList[ROM_COUNT] = {                                                            // In SYSTEMROM's order
    { "msx1.rom",       0x8000,     M(MSX_MSX1),        M(MSX_MSX1),                true },
    { "msx2.rom",       0x8000,     M(MSX_MSX2),        M(MSX_MSX2),                true },
    { "msx2sub.rom",    0x4000,     M(MSX_MSX2),        M(MSX_MSX2),                true },
    { "msx2disk.rom",   0x4000,     M(MSX_MSX2),        M(MSX_MSX2),                false },
    { "msx2p.rom",      0x8000,     M(MSX_MSX2PLUS),    M(MSX_MSX2PLUS),            true },
    { "msx2psub.rom",   0x4000,     M(MSX_MSX2PLUS),    M(MSX_MSX2PLUS),            true },
    { "msx2pdisk.rom",  0x4000,     M(MSX_MSX2PLUS),    M(MSX_MSX2PLUS),            false },
    { "msx2pfm.rom",    0x4000,     0,                  M(MSX_MSX2PLUS),            false },
    { "msx2pkanji.rom", 0x8000,     0,                  M(MSX_MSX2PLUS),            false },
    { "msx2pfirm.rom",  0x200000,   0,                  M(MSX_MSX2PLUS),            false },
    { "kanji.rom",      0x40000,    0,                  M(MSX_MSX2PLUS) | TURBO_R,  false },
    { "turbor.rom",     0x400000,   TURBO_R,            TURBO_R,                    false },
    { "fmpac.rom",      0x10000,    0,                  0,                          false },    // (Cartridges)
    { "rs232.rom",      0x4000,     0,                  0,                          false }
};

static uint8_t *loaded[ROM_COUNT];
static uint8_t *quickROMs[ROM_COUNT];                                               // Copies in internal RAM (the board)

/**
 * @brief      Open one, wherever it is.
 *
 * @param      where  Its name there
 *
 * @return     false if it isn't there, or is the wrong size.
 */
static bool _Find(int rom,char *where,int size) {
    snprintf(where,size,STG_ROMS "msx-turbor/%s",romList[rom].name);
    if (MSXFileSize(where) == (int32_t)romList[rom].size) return true;
    #ifdef RUNTIME
    snprintf(where,size,"%sroms/msx-turbor/%s",SYSProgramDirectory(),romList[rom].name);
    if (MSXFileSize(where) == (int32_t)romList[rom].size) return true;
    #endif
    return false;
}

/**
 * @brief      Where a cartridge's ROM is, that is kept with the machines'.
 *
 * @param[in]  name   It ("rs232.rom")
 * @param      where  Its name on the storage
 *
 * @return     false if it isn't there.
 */
bool MSXFindROM(const char *name,char *where,int size) {
    for (int i = 0;i < ROM_COUNT;i++) if (strcmp(romList[i].name,name) == 0) return _Find(i,where,size);
    return false;
}

/**
 * @brief      The files that a machine must have.
 *
 * @param[in]  model  The machine
 * @param[in]  n      Which, from 0
 * @param      size   What size it has to be
 *
 * @return     Its name, or NULL after the last.
 */
const char *MSXNeededROM(MSXMODEL model,int n,uint32_t *size) {
    for (int i = 0;i < ROM_COUNT;i++) {
        if ((romList[i].needed & M(model)) == 0 || n-- != 0) continue;
        *size = romList[i].size;
        return romList[i].name;
    }
    return NULL;
}

/**
 * @return     The first file that a machine must have which isn't there, or NULL if it can be used.
 */
const char *MSXMissingROM(MSXMODEL model) {
    char where[MSX_PATH_SIZE];
    for (int i = 0;i < ROM_COUNT;i++) {
        if ((romList[i].needed & M(model)) != 0 && loaded[i] == NULL && !_Find(i,where,sizeof(where))) return romList[i].name;
    }
    return NULL;
}

static void _Release(int i) {
    free(quickROMs[i]);quickROMs[i] = NULL;
    free(loaded[i]);loaded[i] = NULL;
}

/**
 * @brief      Read a machine's, and let the others go.
 *
 * @return     false if one it needs isn't there, or there isn't the memory. The machine there was can still be used if it
 *             was only that one is missing.
 */
bool MSXLoadROMs(MSXMODEL model) {
    char where[MSX_PATH_SIZE];
    if (MSXMissingROM(model) != NULL) return false;
    for (int i = 0;i < ROM_COUNT;i++) if ((romList[i].used & M(model)) == 0) _Release(i);
    for (int i = 0;i < ROM_COUNT;i++) {
        uint32_t size;
        if ((romList[i].used & M(model)) == 0 || loaded[i] != NULL) continue;
        if (i == ROM_MSX2PFIRM && !MSXHasFirmware()) continue;                      // (2MB, and it wouldn't be seen.)
        if (_Find(i,where,sizeof(where))) loaded[i] = MSXLoadFile(where,&size);
        if (loaded[i] == NULL && (romList[i].needed & M(model)) != 0) { LOG("Can't read %s",romList[i].name);return false; }
        #ifndef RUNTIME
        if (romList[i].quick) quickROMs[i] = heap_caps_malloc(size,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (quickROMs[i] != NULL) memcpy(quickROMs[i],loaded[i],size);
        #endif
    }
    return true;
}

/**
 * @return     One of them, or NULL if it isn't there.
 */
const uint8_t *MSXSystemROM(SYSTEMROM rom) { return (quickROMs[rom] != NULL) ? quickROMs[rom] : loaded[rom]; }

uint32_t MSXSystemROMSize(SYSTEMROM rom) { return romList[rom].size; }

/**
 * @brief      The same, to change (the BIOS's tape routines : msx_tape.c).
 */
uint8_t *MSXSystemROMCopy(SYSTEMROM rom) { return (quickROMs[rom] != NULL) ? quickROMs[rom] : loaded[rom]; }
