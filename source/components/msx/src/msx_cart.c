// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_cart.c
//      Purpose :   Cartridges : ROMs, and the common mappers of the bigger ones.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Up to 64K, a ROM is put where its header says : the "AB" at the start of a 16K block
//      and its start address. Small ones are mirrored to fill their page(s).
//
//      Bigger ones have a mapper, switching banks of the ROM in :
//
//          Konami      8K banks at $6000, $8000, $A000 (set by writing there), $4000 bank 0
//          Konami SCC  8K banks at $4000-$A000 set by writes to $5000, $7000, $9000, $B000 ;
//                      bank $3F at $8000 shows the SCC sound chip at $9800-$9FFF
//          ASCII 8K    8K banks at $4000-$A000 set by writes to $6000, $6800, $7000, $7800
//          ASCII 16K   16K banks at $4000, $8000 set by writes to $6000, $7000 (and $77FF)
//
//      The mapper is from the file's name if it says so ([ASCII8], [ASCII16], [Konami],
//      [KonamiSCC] or [SCC]), then from a short table of ROMs (by CRC-32) the guess gets
//      wrong, else it is guessed from the code : which of those addresses it writes to with
//      LD (nnnn),A. ASCII 16K wins a tie with ASCII 8K.
//
// *******************************************************************************************

#include "msx_local.h"
#include "msx_machines.h"
#include <ctype.h>

typedef enum { CART_PLAIN,CART_KONAMI,CART_KONAMISCC,CART_ASCII8,CART_ASCII16 } CARTTYPE;
static const char *typeNames[] = { "plain","Konami","Konami SCC","ASCII 8K","ASCII 16K" };

typedef struct _Cartridge {
    MSXDEVICE device;
    CARTTYPE type;
    uint8_t *rom;
    uint32_t size;                                                                  // Bytes (a multiple of 8K)
    uint32_t banks;                                                                 // 8K banks, a power of 2
    uint16_t bank[8];                                                               // 8K bank in each 8K page
    uint8_t *page[8];                                                               // Plain : what each page shows
    bool scc;                                                                       // SCC is showing
    char name[MSX_NAME_SIZE];
} CARTRIDGE;

static CARTRIDGE *carts[2] = { NULL,NULL };

uint8_t SCCRead(uint16_t a);
void SCCWrite(uint16_t a,uint8_t v);
void SCCReset(void);
void SCCEnable(void);

// *******************************************************************************************
//
//                                      Plain ROMs
//
// *******************************************************************************************

static void _PlainMap(MSXDEVICE *d,int page,uint8_t **rd,uint8_t **wr) {
    CARTRIDGE *c = (CARTRIDGE *)d;
    *rd = c->page[page];*wr = msxDiscard;
}

/**
 * @brief      Where a ROM of 64K or less goes, from its header ("AB" and the start address).
 *
 *             16K or less     at $4000, or $8000 if it starts there ; mirrored everywhere,
 *                             as most such cartridges don't decode A14 and A15.
 *             32K             $4000-$BFFF, or $0000-$7FFF if the header is at its second 16K
 *             48K             $4000-$FFFF if it has a header at its start, else $0000-$BFFF
 *             64K             $0000-$FFFF
 */
static void _PlainLayout(CARTRIDGE *c) {
    for (int i = 0;i < 8;i++) c->page[i] = msxEmpty;
    uint32_t size = c->size;
    bool header0 = c->rom[0] == 'A' && c->rom[1] == 'B';
    bool header1 = size > 0x4000 && c->rom[0x4000] == 'A' && c->rom[0x4001] == 'B';
    if (size <= 0x4000) {
        for (int p = 0;p < 8;p++) c->page[p] = c->rom + ((p * 0x2000) % size);
        return;
    }
    int start = 0x4000;
    if (size == 0x8000 && !header0 && header1) start = 0;
    if (size == 0xC000 && !header0) start = 0;
    if (size >= 0x10000) start = 0;
    for (uint32_t a = 0;a < size && start + a < 0x10000;a += 0x2000) c->page[(start + a) >> 13] = c->rom + a;
}

// *******************************************************************************************
//
//                                      Mappers
//
// *******************************************************************************************

static void _MapperMap(MSXDEVICE *d,int page,uint8_t **rd,uint8_t **wr) {
    CARTRIDGE *c = (CARTRIDGE *)d;
    *rd = msxEmpty;*wr = NULL;                                                      // Writes switch banks
    if (page < 2 || page > 5) { *wr = msxDiscard;return; }
    if (c->type == CART_KONAMISCC && page == 4 && c->scc) { *rd = NULL;return; }   // SCC registers : by function
    *rd = c->rom + (c->bank[page] & (c->banks - 1)) * 0x2000;
}

static uint8_t _MapperRead(MSXDEVICE *d,uint16_t a) {
    CARTRIDGE *c = (CARTRIDGE *)d;
    if (c->scc && a >= 0x9800 && a < 0xA000) return SCCRead(a);
    return c->rom[(c->bank[a >> 13] & (c->banks - 1)) * 0x2000 + (a & 0x1FFF)];
}

static void _MapperWrite(MSXDEVICE *d,uint16_t a,uint8_t v) {
    CARTRIDGE *c = (CARTRIDGE *)d;
    int page = -1;
    switch (c->type) {
        case CART_KONAMI:
            if (a >= 0x6000 && a < 0xC000) page = a >> 13;
            break;
        case CART_KONAMISCC:
            if (c->scc && a >= 0x9800 && a < 0xA000) { SCCWrite(a,v);return; }
            if ((a & 0x1800) == 0x1000 && a >= 0x4000 && a < 0xC000) page = a >> 13;
            break;
        case CART_ASCII8:
            if (a >= 0x6000 && a < 0x8000) page = 2 + ((a >> 11) & 3);
            break;
        case CART_ASCII16:
            if (a >= 0x6000 && a < 0x6800) { c->bank[2] = v * 2u;c->bank[3] = v * 2u + 1;MSXRemap(); }
            if (a >= 0x7000 && a < 0x7800) { c->bank[4] = v * 2u;c->bank[5] = v * 2u + 1;MSXRemap(); }
            return;
        default:
            return;
    }
    if (page < 0) return;
    c->bank[page] = v;
    if (c->type == CART_KONAMISCC) {
        bool scc = (c->bank[4] & 0x3F) == 0x3F;
        if (scc && !c->scc) SCCEnable();
        c->scc = scc;
    }
    MSXRemap();
}

static uint8_t _MapperPeek(MSXDEVICE *d,uint16_t a) {
    CARTRIDGE *c = (CARTRIDGE *)d;
    if (c->scc && a >= 0x9800 && a < 0xA000) return 0xFF;
    return c->rom[(c->bank[a >> 13] & (c->banks - 1)) * 0x2000 + (a & 0x1FFF)];
}

static void _Reset(MSXDEVICE *d) {
    CARTRIDGE *c = (CARTRIDGE *)d;
    for (int i = 0;i < 8;i++) c->bank[i] = 0;
    for (int i = 2;i < 6;i++) c->bank[i] = (c->type == CART_ASCII8 || c->type == CART_ASCII16) ? 0 : i - 2;
    if (c->type == CART_ASCII16) { c->bank[2] = 0;c->bank[3] = 1;c->bank[4] = 0;c->bank[5] = 1; }
    c->scc = false;
    if (c->type == CART_KONAMISCC) SCCReset();
}

// *******************************************************************************************
//
//                                  Working out the mapper
//
// *******************************************************************************************

static bool _NameHas(const char *name,const char *what) {
    char a[MSX_NAME_SIZE];
    int n = 0;
    for (const char *p = name;*p != '\0' && n < MSX_NAME_SIZE - 1;p++) a[n++] = tolower((unsigned char)*p);
    a[n] = '\0';
    return strstr(a,what) != NULL;
}

/**
 * @brief      The CRC-32 (as zip's) of the ROM as loaded.
 */
static uint32_t _CRC32(const uint8_t *data,uint32_t size) {
    static uint32_t table[256];
    if (table[1] == 0) {
        for (uint32_t i = 0;i < 256;i++) {
            uint32_t r = i;
            for (int b = 0;b < 8;b++) r = (r & 1) ? (r >> 1) ^ 0xEDB88320 : r >> 1;
            table[i] = r;
        }
    }
    uint32_t crc = 0xFFFFFFFF;
    for (uint32_t i = 0;i < size;i++) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFF;
}

//
//      ROMs whose mapper the guess gets wrong (their bank switching isn't LD (nnnn),A).
//
static const struct { uint32_t crc;CARTTYPE type; } known[] = {
    { 0xBE1B1570,CART_ASCII8 },                                                     // Ys II (ROM conversion, 2MB)
};

/**
 * @brief      A megarom's mapper : from its name, the table of known ROMs, or guessed from
 *             the bank switching writes in its code.
 */
static CARTTYPE _Guess(CARTRIDGE *c,uint32_t crc) {
    if (_NameHas(c->name,"[ascii8]") || _NameHas(c->name,"[ascii 8]")) return CART_ASCII8;
    if (_NameHas(c->name,"[ascii16]") || _NameHas(c->name,"[ascii 16]")) return CART_ASCII16;
    if (_NameHas(c->name,"[konamiscc]") || _NameHas(c->name,"[scc]")) return CART_KONAMISCC;
    if (_NameHas(c->name,"[konami]")) return CART_KONAMI;
    for (size_t i = 0;i < sizeof(known) / sizeof(known[0]);i++) if (known[i].crc == crc) return known[i].type;
    int score[5] = { 0,0,0,0,0 };
    for (uint32_t i = 0;i + 2 < c->size;i++) {
        if (c->rom[i] != 0x32 || c->rom[i + 1] != 0x00) continue;                    // LD (nn00),A
        switch (c->rom[i + 2]) {
            case 0x60: score[CART_ASCII8]++;score[CART_ASCII16]++;score[CART_KONAMI]++;break;
            case 0x68: case 0x78: score[CART_ASCII8]++;break;
            case 0x70: score[CART_ASCII8]++;score[CART_ASCII16]++;break;
            case 0x77: score[CART_ASCII16]++;break;
            case 0x80: case 0xA0: score[CART_KONAMI]++;break;
            case 0x50: case 0x90: case 0xB0: score[CART_KONAMISCC]++;break;
        }
    }
    for (uint32_t i = 0;i + 2 < c->size;i++)                                        // LD (77FF),A : ASCII16
        if (c->rom[i] == 0x32 && c->rom[i + 1] == 0xFF && c->rom[i + 2] == 0x77) score[CART_ASCII16] += 2;
    CARTTYPE best = CART_ASCII16;                                                   // ASCII 16K wins ties : most of
    for (int t = CART_KONAMI;t <= CART_ASCII8;t++) if (score[t] > score[best]) best = t;   // them write only $6000/$7000,
    return best;                                                                    // which ASCII 8K's would too.
}

// *******************************************************************************************
//
//                                      Inserting
//
// *******************************************************************************************

/**
 * @brief      Put a cartridge in (or take it out : name NULL). The machine is reset.
 *
 * @param[in]  slot  0 (A) or 1 (B)
 *
 * @return     true if it is in.
 */
bool MSXInsertCartridge(int slot,const char *name) {
    if (slot < 0 || slot > 1) return false;
    if (carts[slot] != NULL) {
        MSXSlotInsert(MCHCartridgeSlot(slot),-1,NULL);
        free(carts[slot]->rom);free(carts[slot]);carts[slot] = NULL;
    }
    bool ok = true;
    if (name != NULL) {
        uint32_t size;
        uint8_t *data = MSXLoadFile(name,&size);
        if (data == NULL || size == 0) { LOG("Can't load the cartridge %s",name);free(data);ok = false; }
        else {
            CARTRIDGE *c = calloc(1,sizeof(CARTRIDGE));
            snprintf(c->name,sizeof(c->name),"%s",name);
            uint32_t rounded = 0x2000;                                              // Make it a power of 2 of 8K banks
            while (rounded < size) rounded *= 2;
            if (size <= 0x10000) rounded = (size + 0x1FFF) & ~0x1FFF;
            c->rom = malloc(rounded);
            memset(c->rom,0xFF,rounded);memcpy(c->rom,data,size);
            uint32_t crc = _CRC32(data,size);free(data);
            c->size = rounded;c->banks = rounded / 0x2000;
            c->device.name = "Cartridge";
            c->device.reset = _Reset;
            if (size <= 0x10000) {
                c->type = CART_PLAIN;
                c->device.map = _PlainMap;
                _PlainLayout(c);
            } else {
                c->type = _Guess(c,crc);
                c->device.map = _MapperMap;c->device.read = _MapperRead;
                c->device.write = _MapperWrite;c->device.peek = _MapperPeek;
            }
            _Reset(&c->device);
            carts[slot] = c;
            LOG("Cartridge %c : %s (%uK, %s)",'A' + slot,name,(unsigned)(size / 1024),typeNames[c->type]);
        }
    }
    MSXCartridgesInsert();
    MSXReset(true);
    return ok;
}

/**
 * @brief      Put the cartridges in their slots (after the machine has been set up).
 */
void MSXCartridgesInsert(void) {
    for (int i = 0;i < 2;i++) {
        if (carts[i] == NULL) continue;
        MSXSlotExtra(&carts[i]->device,(MSXGetModel() >= MSX_TURBOR) ? MSX_CART_EXTRA : 0);
        MSXSlotInsert(MCHCartridgeSlot(i),-1,&carts[i]->device);
    }
}

const char *MSXGetCartridge(int slot) {
    if (slot < 0 || slot > 1 || carts[slot] == NULL) return NULL;
    return carts[slot]->name;
}
