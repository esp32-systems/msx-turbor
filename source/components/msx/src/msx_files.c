// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_files.c
//      Purpose :   Reading and writing files : media, and the system ROMs.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A file is on the storage (the SD card ; the runtime's storage directory), or, in the
//      runtime, a file on the PC if the name is one.
//
//      The system ROMs are the application's (/roms/msx). On the board the machine's own are copied to
//      internal RAM, if there is room, as it is quicker.
//
// *******************************************************************************************

#include "msx_local.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#ifdef RUNTIME
#include <sys/stat.h>

static bool _IsHostFile(const char *name) {
    struct stat st;
    return stat(name,&st) == 0 && S_ISREG(st.st_mode);
}
#endif

/**
 * @brief      Read a whole file.
 *
 * @param[in]  name  The file
 * @param      size  Its size
 *
 * @return     Its bytes (malloc'd), or NULL.
 */
uint8_t *MSXLoadFile(const char *name,uint32_t *size) {
    uint8_t *data = NULL;
    uint32_t n = 0,room = 0;
    #ifdef RUNTIME
    if (_IsHostFile(name)) {
        FILE *f = fopen(name,"rb");
        if (f == NULL) return NULL;
        fseek(f,0,SEEK_END);n = ftell(f);fseek(f,0,SEEK_SET);
        data = malloc(n + 1);
        if (data != NULL && fread(data,1,n,f) != n) { free(data);data = NULL; }
        fclose(f);
        *size = n;
        return data;
    }
    #endif
    if (!STGIsAvailable()) return NULL;
    int32_t h = FSOpen((char *)name);
    if (h < 0) return NULL;
    while (true) {
        if (n == room) {
            room = (room == 0) ? 65536 : room * 2;
            uint8_t *more = realloc(data,room);
            if (more == NULL) { free(data);FSClose(h);return NULL; }
            data = more;
        }
        int32_t got = FSRead(h,data + n,room - n);
        if (got <= 0) break;
        n += got;
    }
    FSClose(h);
    *size = n;
    return data;
}

/**
 * @brief      Write part of a file which is there already.
 */
bool MSXWriteFile(const char *name,uint32_t offset,const uint8_t *data,uint32_t size) {
    #ifdef RUNTIME
    if (_IsHostFile(name)) {
        FILE *f = fopen(name,"rb+");
        if (f == NULL) return false;
        bool ok = fseek(f,offset,SEEK_SET) == 0 && fwrite(data,1,size,f) == size;
        fclose(f);
        return ok;
    }
    #endif
    if (!STGIsAvailable()) return false;
    int32_t h = FSOpen((char *)name);
    if (h < 0) return false;
    bool ok = FSSeek(h,offset) >= 0 && FSWrite(h,(void *)data,size) == (int32_t)size;
    FSClose(h);
    return ok;
}

/**
 * @brief      Write a whole file, replacing it if it is there.
 */
bool MSXSaveFile(const char *name,const uint8_t *data,uint32_t size) {
    #ifdef RUNTIME
    if (_IsHostFile(name)) {
        FILE *f = fopen(name,"wb");
        if (f == NULL) return false;
        bool ok = fwrite(data,1,size,f) == size;
        fclose(f);
        return ok;
    }
    #endif
    if (!STGIsAvailable()) return false;
    #ifndef RUNTIME
    FSCreateDirectory("/msx");
    #endif
    FSDelete((char *)name);
    if (FSCreate((char *)name) < 0) return false;
    int32_t h = FSOpen((char *)name);
    if (h < 0) return false;
    bool ok = FSWrite(h,(void *)data,size) == (int32_t)size;
    FSClose(h);
    return ok;
}

static const uint8_t *const *systemROMs;                                            // The application's
static uint8_t *quickROMs[MSX_ROMS];                                                // Copies in internal RAM (the board)

void MSXSetSystemROMs(const uint8_t *const *roms) { systemROMs = roms; }

const uint8_t *MSXSystemROM(SYSTEMROM rom) {
    #ifndef RUNTIME
    const uint32_t size = (rom <= ROM_MSX2) ? ROM_BIOS_SIZE : ROM_OTHER_SIZE;
    if (quickROMs[rom] == NULL) {
        quickROMs[rom] = heap_caps_malloc(size,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (quickROMs[rom] != NULL) memcpy(quickROMs[rom],systemROMs[rom],size);
    }
    #endif
    return (quickROMs[rom] != NULL) ? quickROMs[rom] : systemROMs[rom];
}

void MSXSystemROMsRelease(void) {
    for (int i = 0;i < MSX_ROMS;i++) { free(quickROMs[i]);quickROMs[i] = NULL; }
}
