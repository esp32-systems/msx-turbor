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
//      The system ROMs are named as in downloads/systemroms (e.g. machines/toshiba/
//      hx-10_basic-bios1.rom). They are built into the application (the Makefile's ROMLIST) ;
//      one that isn't is looked for in roms/ on the storage, then (in the runtime) in the
//      repository's downloads/systemroms, or the directory -roms gives.
//
// *******************************************************************************************

#include "msx_local.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

//
//      The ROMs built into the application (scripts/romasm.py makes the table).
//
typedef struct { const char *name;const uint8_t *data;const uint8_t *end; } MSXBUILTINROM;
extern const MSXBUILTINROM msxBuiltInROMs[];

/**
 * @brief      A built in ROM, copied to RAM (internal RAM on the board for those up to
 *             64K, PSRAM for the rest : both are quicker than reading the flash).
 *
 * @return     Its bytes (malloc'd), or NULL if it isn't built in.
 */
static uint8_t *_BuiltInROM(const char *name,uint32_t *size) {
    for (const MSXBUILTINROM *r = msxBuiltInROMs;r->name != NULL;r++) {
        if (strcmp(r->name,name) != 0) continue;
        uint32_t length = r->end - r->data;
        #ifndef RUNTIME
        uint8_t *data = (length <= 0x10000) ? heap_caps_malloc(length,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) : NULL;
        if (data == NULL) data = heap_caps_malloc(length,MALLOC_CAP_SPIRAM);
        #else
        uint8_t *data = malloc(length);
        #endif
        if (data == NULL) return NULL;
        memcpy(data,r->data,length);
        *size = length;
        return data;
    }
    return NULL;
}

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
    if (_IsHostFile(name) || strchr(name,'/') == name) {
        FILE *f = fopen(name,"wb");
        if (f == NULL) return false;
        bool ok = fwrite(data,1,size,f) == size;
        fclose(f);
        return ok;
    }
    #endif
    if (!STGIsAvailable()) return false;
    FSDelete((char *)name);
    if (FSCreate((char *)name) < 0) return false;
    int32_t h = FSOpen((char *)name);
    if (h < 0) return false;
    bool ok = FSWrite(h,(void *)data,size) == (int32_t)size;
    FSClose(h);
    return ok;
}

/**
 * @brief      Load a system ROM.
 *
 * @param[in]  name  As in downloads/systemroms
 * @param      size  Its size
 *
 * @return     Its bytes (malloc'd), or NULL.
 */
uint8_t *ROMLoad(const char *name,uint32_t *size) {
    uint8_t *data = _BuiltInROM(name,size);
    if (data != NULL) return data;
    char path[MSX_NAME_SIZE + 64];
    snprintf(path,sizeof(path),"roms/%s",name);
    data = MSXLoadFile(path,size);
    #ifdef RUNTIME
    if (data == NULL) {
        const char *dir = MSX_ROMDIR;
        for (int i = 0;i < COMArgumentCount() - 1;i++)
            if (strcmp(COMArgument(i),"-roms") == 0) dir = COMArgument(i + 1);
        snprintf(path,sizeof(path),"%s/%s",dir,name);
        data = MSXLoadFile(path,size);
    }
    #endif
    if (data == NULL) LOG("Can't find the ROM %s",name);
    return data;
}
