// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_disk.c
//      Purpose :   Disk images, in the drives : shared by the floppy controllers.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A disk is an image : every sector of every track (and side), 512 bytes each, in
//      order, as .dsk files are. The geometry comes from the boot sector's (MS-DOS)
//      parameters, or the size (720K : 80 tracks, 2 sides, 9 sectors ; 360K : 1 side).
//      A sector written is written back to the image file at once.
//
// *******************************************************************************************

#include "msx_local.h"

MSXDRIVE msxDrives[MSX_DRIVES];

/**
 * @brief      Work out an image's tracks, sides and sectors.
 */
static void _Geometry(MSXDRIVE *d) {
    uint8_t *b = d->image;
    int bps = b[11] | (b[12] << 8),spt = b[24] | (b[25] << 8),heads = b[26] | (b[27] << 8);
    int total = b[19] | (b[20] << 8);
    if (bps == 512 && spt >= 8 && spt <= 18 && heads >= 1 && heads <= 2 && total > 0 && (uint32_t)total * 512 <= d->size) {
        d->sectors = spt;d->sides = heads;
        d->tracks = total / (spt * heads);
    } else {                                                                        // From the size
        d->sectors = 9;d->sides = 2;
        if (d->size == 368640 || d->size == 184320) d->sides = 1;
        if (d->size == 163840) { d->sectors = 8;d->sides = 1; }
        if (d->size == 327680) { d->sectors = 8;d->sides = 2; }
        d->tracks = d->size / (d->sectors * d->sides * SECTOR_SIZE);
    }
    if (d->tracks < 1) d->tracks = 1;
    if (d->tracks > 84) d->tracks = 84;
}

/**
 * @brief      Put a disk in a drive : an image file, or NULL to take it out.
 *
 * @return     true if it is in.
 */
bool MSXInsertDisk(int drive,const char *name) {
    if (drive < 0 || drive >= MSX_DRIVES) return false;
    MSXDRIVE *d = &msxDrives[drive];
    if (d->image != NULL) free(d->image);
    d->image = NULL;d->name[0] = '\0';
    d->changed = true;
    if (name == NULL) return true;
    uint32_t size;
    uint8_t *image = MSXLoadFile(name,&size);
    if (image == NULL || size < SECTOR_SIZE * 8) {
        LOG("Can't use the disk %s",name);
        free(image);
        return false;
    }
    d->image = image;d->size = size;
    snprintf(d->name,sizeof(d->name),"%s",name);
    _Geometry(d);
    LOG("Drive %c: %s (%d tracks, %d sides, %d sectors)",'A' + drive,name,d->tracks,d->sides,d->sectors);
    return true;
}

const char *MSXGetDisk(int drive) {
    if (drive < 0 || drive >= MSX_DRIVES || msxDrives[drive].image == NULL) return NULL;
    return msxDrives[drive].name;
}

/**
 * @return     Where a sector is in the image, or -1 if there is no such sector.
 */
int32_t DSKSectorOffset(MSXDRIVE *d,int track,int side,int sector) {
    if (d == NULL || d->image == NULL || track < 0 || track >= d->tracks || side >= d->sides) return -1;
    if (sector < 1 || sector > d->sectors) return -1;
    uint32_t offset = ((track * d->sides + side) * d->sectors + sector - 1) * SECTOR_SIZE;
    return (offset + SECTOR_SIZE <= d->size) ? (int32_t)offset : -1;
}

/**
 * @brief      Bytes of the image have been written : write them to its file.
 */
void DSKWriteBack(MSXDRIVE *d,uint32_t offset,uint32_t size) {
    if (d->image == NULL || d->name[0] == '\0') return;
    if (!MSXWriteFile(d->name,offset,d->image + offset,size)) LOG("Can't write to %s",d->name);
}
