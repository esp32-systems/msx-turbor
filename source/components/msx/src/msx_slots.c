// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_slots.c
//      Purpose :   Slots, the simple memory devices (ROM, RAM, the memory mapper), I/O ports.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Four primary slots, chosen for each 16K page by port $A8 (PPI port A, two bits a page).
//      A primary slot may be expanded into four secondary slots, chosen by its own register,
//      written at $FFFF when that slot is in page 3, and read back there inverted.
//
//      The CPU's memory access is through 8 page pointers (8K each), worked out here
//      (MSXRemap) whenever a slot register or a device's banking changes. msx_machine.c reads
//      and writes through them.
//
// *******************************************************************************************

#include "msx_local.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

uint8_t *msxEmpty = NULL;
uint8_t *msxDiscard = NULL;

static MSXDEVICE *slots[4][4];                                                      // [primary][secondary]
static bool expanded[4];
static uint8_t primarySlots;                                                        // Port $A8
static uint8_t secondarySlots[4];                                                   // Each expanded slot's $FFFF

uint8_t *msxReadPage[8],*msxWritePage[8];                                           // The CPU's view (NULL : the device)
uint8_t *msxReadBase[8],*msxWriteBase[8];                                           // Less each page's address
uint8_t msxExtra[4];                                                                // The R800's extra cycles, in each 16K
bool msxAnyExtra;
bool msxWatchZero = false;                                                          // Writes to $0000 are watched for,
uint8_t *msxPage0Memory = NULL;                                                     // so page 0's memory is here
MSXDEVICE *msxPageDevice[8];                                                        // The device in each page (NULL none)
bool msxPage3Expanded;                                                              // $FFFF is a slot register
int msxPage3Primary;

// *******************************************************************************************
//
//                                          Slots
//
// *******************************************************************************************

#define MAX_ROMS        (8)

static MSXDEVICE romDevices[MAX_ROMS];                                              // The machine's system ROMs
static int romCount = 0;
static MSXDEVICE *mapper = NULL;                                                    // The memory mapper

/**
 * @brief      Take every device out of the slots ; none expanded.
 */
void MSXSlotsClear(void) {
    if (msxEmpty == NULL) {
        msxEmpty = malloc(0x2000);msxDiscard = malloc(0x2000);
        memset(msxEmpty,0xFF,0x2000);
    }
    memset(slots,0,sizeof(slots));
    memset(expanded,0,sizeof(expanded));
    romCount = 0;
    primarySlots = 0;memset(secondarySlots,0,sizeof(secondarySlots));
    MSXRemap();
    if (mapper != NULL) { free(mapper->data);free(mapper);mapper = NULL; }          // The last machine's (MSXRemap() may use it)
}

/**
 * @brief      Put a device in a slot.
 *
 * @param[in]  primary    Primary slot 0-3
 * @param[in]  secondary  Secondary slot 0-3, or -1 if the slot isn't expanded
 * @param      device     The device (NULL : take it out)
 */
void MSXSlotInsert(int primary,int secondary,MSXDEVICE *device) {
    if (secondary < 0) secondary = 0; else expanded[primary] = true;
    slots[primary][secondary] = device;
    MSXRemap();
}

void MSXSlotExpand(int primary,bool isExpanded) {
    expanded[primary] = isExpanded;
    MSXRemap();
}

MSXDEVICE *MSXSlotDevice(int primary,int secondary) {
    return slots[primary & 3][expanded[primary & 3] ? (secondary & 3) : 0];
}

/**
 * @brief      Back to slot 0 everywhere, and reset each device.
 */
void MSXSlotsReset(void) {
    primarySlots = 0;memset(secondarySlots,0,sizeof(secondarySlots));
    for (int p = 0;p < 4;p++) {
        for (int s = 0;s < 4;s++) {
            MSXDEVICE *d = slots[p][s];
            if (d == NULL || d->reset == NULL) continue;
            bool done = false;                                                      // (A device in two slots is reset once.)
            for (int i = 0;i < p * 4 + s;i++) if (slots[i >> 2][i & 3] == d) done = true;
            if (!done) d->reset(d);
        }
    }
    MSXRemap();
}

//
//      $FFFF in an expanded slot is its secondary slot register, read inverted, never memory.
//      So that the CPU's reads needn't check for it, its value is put in the memory there,
//      when that is RAM (read and written through the same pointer) : the byte that was
//      there is kept, and put back when that RAM is no longer there. Otherwise (ROM ...) the
//      page is read through MSXReadSlow(), which checks for it. Writes to $FFFF are checked
//      for as they are made (_Write()), so they never reach the RAM.
//
uint8_t MSXReadSecondary(void);
static uint8_t *secondaryByte = NULL;                                               // RAM byte holding the register,
static uint8_t secondarySaved,secondaryPut;                                         // what it held, and what was put there.
uint8_t *msxPage7Memory;                                                            // Page 7's memory, when read by MSXReadSlow().

/**
 * @brief      Work out the 8 page pointers from the slot registers and the devices.
 */
void MSXRemap(void) {
    if (secondaryByte != NULL) {                                                    // The RAM's own byte back, unless it has
        if (*secondaryByte == secondaryPut) *secondaryByte = secondarySaved;        // been written since (cleared ...).
        secondaryByte = NULL;
    }
    msxPage7Memory = NULL;
    for (int page = 0;page < 8;page++) {
        int p16 = page >> 1;
        int ps = (primarySlots >> (p16 * 2)) & 3;
        int ss = expanded[ps] ? (secondarySlots[ps] >> (p16 * 2)) & 3 : 0;
        MSXDEVICE *d = slots[ps][ss];
        msxPageDevice[page] = d;
        if (d == NULL) {
            msxReadPage[page] = msxEmpty;msxWritePage[page] = msxDiscard;
        } else {
            uint8_t *rd = NULL,*wr = NULL;
            d->map(d,page,&rd,&wr);
            msxReadPage[page] = rd;msxWritePage[page] = wr;
        }
    }
    msxPage3Primary = (primarySlots >> 6) & 3;
    msxPage3Expanded = expanded[msxPage3Primary];
    if (msxPage3Expanded) {                                                         // $FFFF : the register.
        uint8_t *rd = msxReadPage[7];
        if (rd != NULL && rd == msxWritePage[7]) {                                  // RAM : put it there.
            secondaryByte = rd + 0x1FFF;secondarySaved = *secondaryByte;
            *secondaryByte = secondaryPut = MSXReadSecondary();
        } else {
            msxPage7Memory = rd;msxReadPage[7] = NULL;                              // Otherwise : MSXReadSlow().
        }
    }
    msxPage0Memory = NULL;
    if (msxWatchZero) { msxPage0Memory = msxWritePage[0];msxWritePage[0] = NULL; }
    msxAnyExtra = false;
    for (int page = 0;page < 8;page++) {
        msxReadBase[page] = (msxReadPage[page] == NULL) ? NULL : msxReadPage[page] - page * 0x2000;
        msxWriteBase[page] = (msxWritePage[page] == NULL) ? NULL : msxWritePage[page] - page * 0x2000;
        if (page & 1) continue;
        msxExtra[page >> 1] = (msxPageDevice[page] == NULL) ? 0 : msxPageDevice[page]->extra[page >> 1];
        if (msxExtra[page >> 1] != 0) msxAnyExtra = true;
    }
    z80.attention = true;
}

void MSXSetPrimarySlots(uint8_t value) {
    primarySlots = value;
    MSXRemap();
}

uint8_t MSXGetPrimarySlots(void) {
    return primarySlots;
}

/**
 * @brief      The secondary slot register of the primary slot in page 3 ($FFFF).
 */
uint8_t MSXReadSecondary(void) {
    return ~secondarySlots[msxPage3Primary];
}

void MSXWriteSecondary(uint8_t value) {
    secondarySlots[msxPage3Primary] = value;
    MSXRemap();
}

void MSXGetPageSlot(int page16,int *primary,int *secondary) {
    int ps = (primarySlots >> (page16 * 2)) & 3;
    *primary = ps;
    *secondary = expanded[ps] ? (secondarySlots[ps] >> (page16 * 2)) & 3 : -1;
}

// *******************************************************************************************
//
//                                          ROM
//
// *******************************************************************************************

static void _ROMMap(MSXDEVICE *d,int page,uint8_t **rd,uint8_t **wr) {
    uint32_t a = page * 0x2000;
    *wr = msxDiscard;
    *rd = (a >= d->base && a + 0x2000 <= d->base + d->size) ? d->data + (a - d->base) : msxEmpty;
}

/**
 * @brief      A ROM, from an address (a multiple of 8K) for its size (a multiple of 8K).
 */
MSXDEVICE *MSXCreateROM(const char *name,const uint8_t *data,uint32_t size,uint16_t base) {
    MSXDEVICE *d = &romDevices[romCount++];
    memset(d,0,sizeof(MSXDEVICE));
    d->name = name;d->map = _ROMMap;
    d->data = (uint8_t *)data;d->size = size;d->base = base;
    return d;
}

// *******************************************************************************************
//
//                                      Plain RAM
//
// *******************************************************************************************

static void _RAMMap(MSXDEVICE *d,int page,uint8_t **rd,uint8_t **wr) {
    uint32_t a = page * 0x2000,base = 0x10000 - d->size;
    if (a >= base) { *rd = *wr = d->data + (a - base); }
    else { *rd = msxEmpty;*wr = msxDiscard; }
}

/**
 * @brief      RAM, at the top of the address space (16K is $C000-$FFFF).
 */
MSXDEVICE *MSXCreateRAM(const char *name,uint32_t size) {
    MSXDEVICE *d = calloc(1,sizeof(MSXDEVICE));
    d->name = name;d->map = _RAMMap;
    d->data = calloc(1,size);d->size = size;
    return d;
}

void MSXSlotExtra(MSXDEVICE *d,int extra) { memset(d->extra,extra,sizeof(d->extra)); }

uint8_t *MSXDeviceRAM(MSXDEVICE *d) {
    return d->data;
}

// *******************************************************************************************
//
//                              The memory mapper ($FC-$FF)
//
// *******************************************************************************************
//
//      RAM in 16K segments, the segment in each page set by ports $FC-$FF. Reading the ports
//      gives the segment with the bits above the RAM's size set (as the Panasonic / Philips
//      mappers do).
//

static uint8_t mapperSegment[4];
static int mapperSegments = 1;
static bool mapperProtected;                                                        // The last 64K, in the turbo R's DRAM mode

static void _MapperMap(MSXDEVICE *d,int page,uint8_t **rd,uint8_t **wr) {
    uint32_t seg = mapperSegment[page >> 1] & (mapperSegments - 1);
    *rd = *wr = d->data + seg * 0x4000 + (page & 1) * 0x2000;
    if (mapperProtected && (int)seg >= mapperSegments - 4) *wr = msxDiscard;
}

static void _MapperReset(MSXDEVICE *d) {
    for (int i = 0;i < 4;i++) mapperSegment[i] = 3 - i;                             // As the BIOS sets them.
}

static uint8_t _MapperIn(uint16_t port) {
    return mapperSegment[port & 3] | (uint8_t)~(mapperSegments - 1);
}

static void _MapperOut(uint16_t port,uint8_t value) {
    mapperSegment[port & 3] = value;
    MSXRemap();
}

/**
 * @brief      The memory mapper (one in the machine), 64K to 4096K (a power of 2).
 */
MSXDEVICE *MSXCreateMapper(const char *name,int kilobytes) {
    MSXDEVICE *d = calloc(1,sizeof(MSXDEVICE));
    d->name = name;d->map = _MapperMap;d->reset = _MapperReset;
    d->size = kilobytes * 1024;
    #ifndef RUNTIME
    d->data = (kilobytes <= 128) ? heap_caps_calloc(1,d->size,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) : NULL;
    if (d->data == NULL) d->data = heap_caps_calloc(1,d->size,MALLOC_CAP_SPIRAM);
    #else
    d->data = calloc(1,d->size);
    #endif
    mapperSegments = kilobytes / 16;mapperProtected = false;
    mapper = d;
    _MapperReset(d);
    MSXIORegister(0xFC,4,_MapperIn,_MapperOut);
    return d;
}

/**
 * @brief      Clear the mapper's RAM (a cold reset).
 */
void MSXMapperClear(void) {
    if (mapper != NULL) memset(mapper->data,0,mapper->size);
}

int MSXMapperBlocks(void) { return mapperSegments * 2; }

uint8_t *MSXMapperBlock(int block) {
    return (mapper == NULL || block < 0 || block >= mapperSegments * 2) ? NULL : mapper->data + block * 0x2000;
}

void MSXMapperWriteBlock(int block,uint16_t offset,uint8_t v) {
    uint8_t *p = MSXMapperBlock(block);
    if (p != NULL && !(mapperProtected && block >= mapperSegments * 2 - 8)) p[offset] = v;
}

void MSXMapperProtect(bool on) { mapperProtected = on;MSXRemap(); }

// *******************************************************************************************
//
//                                          I/O
//
// *******************************************************************************************

static MSXINFUNCTION ioIn[256];
static MSXOUTFUNCTION ioOut[256];

void MSXIOClear(void) {
    memset(ioIn,0,sizeof(ioIn));
    memset(ioOut,0,sizeof(ioOut));
}

/**
 * @brief      Put a device on ports port .. port+count-1.
 */
void MSXIORegister(int port,int count,MSXINFUNCTION in,MSXOUTFUNCTION out) {
    for (int i = 0;i < count;i++) {
        if (in != NULL) ioIn[(port + i) & 0xFF] = in;
        if (out != NULL) ioOut[(port + i) & 0xFF] = out;
    }
}

uint8_t MSXIn(uint16_t port) {
    MSXINFUNCTION f = ioIn[port & 0xFF];
    return (f != NULL) ? f(port) : 0xFF;
}

void MSXOut(uint16_t port,uint8_t value) {
    MSXOUTFUNCTION f = ioOut[port & 0xFF];
    if (f != NULL) f(port,value);
}
