// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_files.c
//      Purpose :   Reading and writing files.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A file is on the storage (the SD card ; the runtime's storage directory), or, in the
//      runtime, a file on the PC if the name is one.
//
// *******************************************************************************************

#include "msx_local.h"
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
 * @brief      Read a file a piece at a time, for one that may not fit in memory.
 *
 * @param[in]  part  Given each. It returns false to stop
 *
 * @return     false if it can't be read, or was stopped.
 */
bool MSXReadFile(const char *name,bool (*part)(const uint8_t *data,uint32_t size)) {
    static uint8_t piece[8192];
    bool ok = true;
    #ifdef RUNTIME
    if (_IsHostFile(name)) {
        FILE *f = fopen(name,"rb");
        if (f == NULL) return false;
        for (size_t n;ok && (n = fread(piece,1,sizeof(piece),f)) > 0;) ok = part(piece,n);
        fclose(f);
        return ok;
    }
    #endif
    int32_t h = STGIsAvailable() ? FSOpenMode((char *)name,FSMODE_READ) : -1;
    if (h < 0) return false;
    for (int32_t n;ok && (n = FSRead(h,piece,sizeof(piece))) > 0;) ok = part(piece,n);
    FSClose(h);
    return ok;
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
    FSCreateDirectory("/software"),FSCreateDirectory("/software/msx-turbor");
    #endif
    FSDelete((char *)name);
    if (FSCreate((char *)name) < 0) return false;
    int32_t h = FSOpen((char *)name);
    if (h < 0) return false;
    bool ok = FSWrite(h,(void *)data,size) == (int32_t)size;
    FSClose(h);
    return ok;
}

/**
 * @return     How big a file is, or -1 if it isn't there.
 */
int32_t MSXFileSize(const char *name) {
    #ifdef RUNTIME
    struct stat st;
    if (stat(name,&st) == 0 && S_ISREG(st.st_mode)) return (int32_t)st.st_size;
    #endif
    if (!STGIsAvailable()) return -1;
    int32_t h = FSOpenMode((char *)name,FSMODE_READ);
    if (h < 0) return -1;
    const int32_t size = FSSize(h);
    FSClose(h);
    return size;
}

/**
 * @brief      Read a file of at least a size, if it is there, into some memory.
 *
 * @return     true if it was.
 */
bool MSXLoadInto(const char *name,uint8_t *data,uint32_t size) {
    uint32_t got;
    uint8_t *file = MSXLoadFile(name,&got);
    const bool ok = file != NULL && got >= size;
    if (ok) memcpy(data,file,size);
    free(file);
    return ok;
}
