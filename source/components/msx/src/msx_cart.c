// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_cart.c
//      Purpose :   Cartridges : ROMs, and what is in the bigger ones to choose what is seen of them.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Up to 64K, a ROM is put where its header says : the "AB" at the start of a 16K block
//      and its start address. Small ones are mirrored to fill their page(s).
//
//      A bigger one has a mapper, which switches banks of the ROM in when it is written to. The common ones :
//
//          Konami      8K banks at $6000, $8000, $A000 (set by writing there), $4000 bank 0
//          Konami SCC  8K banks at $4000-$A000 set by writes to $5000, $7000, $9000, $B000 ;
//                      bank $3F at $8000 shows the SCC sound chip at $9800-$9FFF
//          ASCII 8K    8K banks at $4000-$A000 set by writes to $6000, $6800, $7000, $7800
//          ASCII 16K   16K banks at $4000, $8000 set by writes to $6000, $7000 (and $77FF)
//
//      Some of those have battery RAM as well, as a bank, which is kept in a file (<the cartridge>.sram). The rest of cartTypes[]
//      are each one game's, or a cartridge with something else in it : the FM-PAC, MSX-DOS 2, Konami's sound
//      cartridge (128K of RAM and a better SCC, for the disks of Snatcher and SD Snatcher), and an RS-232.
//
//      Which one a file is comes from its name if it says so ([ASCII8] ... : cartTypes[]), then from what is known in it, then a
//      table of ROMs (by CRC-32) that the guess gets wrong, else it is guessed from the code : which addresses it writes to with
//      LD (nnnn),A. ASCII 16K wins a tie with ASCII 8K.
//
// *******************************************************************************************

#include "msx_local.h"
#include "msx_machines.h"
#include <ctype.h>

typedef struct _Cartridge CARTRIDGE;

#define SRAM            (0x8000)                                                    // Added to a bank : it is of the battery RAM
#define NOTHING         (0x7FFF)                                                    // and an empty one

typedef struct {
    const char *name;
    const char *tag;                                                                // In a file's name, in lower case
    void (*write)(CARTRIDGE *c,uint16_t a,uint8_t v);                               // To $4000-$BFFF
    uint16_t banks[4];                                                              // At reset, of 8K, at $4000, $6000, $8000 and $A000
    uint32_t sram;                                                                  // Battery RAM
    uint8_t special;                                                                // $4000-$BFFF is read by a function : a bit for each 8K, from $0000
} CARTTYPE;

struct _Cartridge {
    MSXDEVICE device;                                                               // (First : they are the same address)
    const CARTTYPE *type;
    int slot;
    uint8_t *rom;
    uint32_t size;                                                                  // Bytes (a multiple of 8K)
    uint32_t banks;                                                                 // 8K banks, a power of 2
    uint16_t bank[8];                                                               // 8K bank in each 8K page
    uint8_t *page[8];                                                               // Plain : what each page shows
    uint8_t *sram;                                                                  // Mirrored to fill 8K, if it is less
    bool sramDirty;
    uint8_t mode,mode2;                                                             // Whatever it needs
    char name[MSX_NAME_SIZE];
};

static CARTRIDGE *carts[2] = { NULL,NULL };

// *******************************************************************************************
//
//                                       Plain ROMs
//
// *******************************************************************************************

static void _PlainMap(MSXDEVICE *d,int page,uint8_t **rd,uint8_t **wr) {
    CARTRIDGE *c = (CARTRIDGE *)d;
    *rd = c->page[page];*wr = msxDiscard;
}

/**
 * @brief      Where a ROM of 64K or less goes, from its header ("AB" and the start address).
 *
 *             16K or less     at $8000 if it starts there, or is in BASIC ; else mirrored everywhere,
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
    const uint16_t code = c->rom[2] | (c->rom[3] << 8),basic = c->rom[8] | (c->rom[9] << 8);
    if (size <= 0x4000 && header0 && ((code == 0 && basic >= 0x8000 && basic < 0xC000) || (code >= 0x8000 && code < 0xC000))) {
        for (int p = 4;p < 6;p++) c->page[p] = c->rom + ((p * 0x2000) % size);      // Only at $8000
        return;
    }
    if (size <= 0x4000) {
        for (int p = 0;p < 8;p++) c->page[p] = c->rom + ((p * 0x2000) % size);
        return;
    }
    int start = 0x4000;
    if (size == 0x8000) {                                                           // Where the header with something in it points
        const uint8_t *h = c->rom + (header0 ? 0 : 0x4000);
        uint16_t to = h[2] | (h[3] << 8);                                           // (A program, or else BASIC)
        if (to == 0) to = h[8] | (h[9] << 8);
        if (header0 && to != 0 && to < 0x4000) start = 0;
        if (!header0 && header1 && to < 0x8000) start = 0;                          // (The header is at $4000, not $8000.)
        for (int p = 0;p < 8;p++) c->page[p] = c->rom + ((p * 0x2000 - start) & 0x7FFF);   // Mirrored
    }
    if (size == 0xC000 && !header0) start = 0;
    if (size >= 0x10000) start = 0;
    for (uint32_t a = 0;a < size && start + a < 0x10000;a += 0x2000) c->page[(start + a) >> 13] = c->rom + a;
}

// *******************************************************************************************
//
//                                   Writing to a mapper
//
// *******************************************************************************************

static void _SetBank(CARTRIDGE *c,int page,uint16_t bank) {
    if (c->bank[page] == bank) return;
    c->bank[page] = bank;
    MSXRemap();
}

static void _SetBank16(CARTRIDGE *c,int page,uint16_t bank) {                       // 16K, the bank of 8K it starts with
    _SetBank(c,page,bank);
    _SetBank(c,page + 1,((bank & 0x7FFF) == NOTHING) ? bank : bank + 1);
}

/**
 * @brief      Write to the battery RAM, if that is what is there.
 */
static bool _WriteSRAM(CARTRIDGE *c,uint16_t a,uint8_t v) {
    const uint16_t bank = c->bank[a >> 13];
    if ((bank & SRAM) == 0 || c->sram == NULL) return false;
    const uint32_t size = c->type->sram,offset = ((bank & 0xFF) * 0x2000 + (a & 0x1FFF)) & (size - 1);
    if (size >= 0x2000) c->sram[offset] = v;
    else for (uint32_t i = offset;i < 0x2000;i += size) c->sram[i] = v;
    c->sramDirty = true;
    return true;
}

static void _WritePlain(CARTRIDGE *c,uint16_t a,uint8_t v) { }

static void _WriteKonami(CARTRIDGE *c,uint16_t a,uint8_t v) {
    if (a >= 0x6000) _SetBank(c,a >> 13,v);
}

static void _WriteKonamiSCC(CARTRIDGE *c,uint16_t a,uint8_t v) {
    if (a >= 0x9800 && a < 0xA000 && c->mode) { SCCWrite(a,v);return; }
    if ((a & 0x1800) != 0x1000) return;
    if ((a >> 13) == 4) {
        const bool scc = (v & 0x3F) == 0x3F;
        if (scc && !c->mode) SCCEnable();
        c->mode = scc;
    }
    _SetBank(c,a >> 13,v);
}

static void _WriteASCII8(CARTRIDGE *c,uint16_t a,uint8_t v) {
    if (a >= 0x6000 && a < 0x8000) _SetBank(c,2 + ((a >> 11) & 3),v);
}

//
//      With battery RAM, the bit above the ROM's banks chooses it. It can be written at $8000-$BFFF (and $4000 in Koei's).
//
static void _WriteASCII8SRAM(CARTRIDGE *c,uint16_t a,uint8_t v) {
    if (a >= 0x6000 && a < 0x8000) _SetBank(c,2 + ((a >> 11) & 3),(v & c->banks) ? SRAM | v : v);
    else _WriteSRAM(c,a,v);
}

static void _WriteWizardry(CARTRIDGE *c,uint16_t a,uint8_t v) {
    if (a >= 0x6000 && a < 0x8000) _SetBank(c,2 + ((a >> 11) & 3),(v & 0x80) ? SRAM : v);
    else _WriteSRAM(c,a,v);
}

static void _WriteASCII16(CARTRIDGE *c,uint16_t a,uint8_t v) {
    if (a >= 0x6000 && a < 0x6800) _SetBank16(c,2,v * 2);
    if (a >= 0x7000 && a < 0x7800) _SetBank16(c,4,v * 2);
}

static void _WriteASCII16SRAM(CARTRIDGE *c,uint16_t a,uint8_t v) {
    const uint16_t bank = (v == 0x10) ? SRAM : v * 2;
    if (a >= 0x6000 && a < 0x6800) _SetBank16(c,2,bank);
    else if (a >= 0x7000 && a < 0x7800) _SetBank16(c,4,bank);
    else if (a >= 0x8000) _WriteSRAM(c,a,v);
}

//
//      Copied games often have these : writing anywhere in a page sets it.
//
static void _WriteAny16(CARTRIDGE *c,uint16_t a,uint8_t v) { if (a >= 0x4000) _SetBank16(c,(a >> 14) * 2,v * 2); }
static void _WriteAny8(CARTRIDGE *c,uint16_t a,uint8_t v) { if (a >= 0x4000) _SetBank(c,a >> 13,v); }

static void _WriteRType(CARTRIDGE *c,uint16_t a,uint8_t v) {
    if (a >= 0x7000 && a < 0x8000) _SetBank16(c,4,(v & ((v & 0x10) ? 0x17 : 0x1F)) * 2);
}

static void _WriteMajutsushi(CARTRIDGE *c,uint16_t a,uint8_t v) {
    if (a >= 0x5000 && a < 0x6000) DACWrite(v); else _WriteKonami(c,a,v);
}

static void _WriteSynthesizer(CARTRIDGE *c,uint16_t a,uint8_t v) { if ((a & 0xC010) == 0x4000) DACWrite(v); }

static void _WriteGameMaster2(CARTRIDGE *c,uint16_t a,uint8_t v) {
    if (a >= 0x6000 && (a & 0x1000) == 0) _SetBank(c,a >> 13,(v & 0x10) ? SRAM | ((v >> 5) & 1) : v & 0x0F);
    else if (a >= 0xB000 && (c->bank[5] & SRAM)) {
        c->sram[(c->bank[5] & 1) * 0x2000 + (a & 0x0FFF)] = c->sram[(c->bank[5] & 1) * 0x2000 + (a & 0x1FFF)] = v;  // (4K, twice)
        c->sramDirty = true;
    }
}

static void _WriteCrossBlaim(CARTRIDGE *c,uint16_t a,uint8_t v) {
    if (a == 0x4045) _SetBank16(c,4,(v & 3) == 0 ? 2 : (v & 3) * 2);
}

static void _WriteHarryFox(CARTRIDGE *c,uint16_t a,uint8_t v) {
    if (a >= 0x6000 && a < 0x7000) _SetBank16(c,2,(v & 1) * 4);
    if (a >= 0x7000 && a < 0x8000) _SetBank16(c,4,(v & 1) * 4 + 2);
}

static void _WriteDOS2(CARTRIDGE *c,uint16_t a,uint8_t v) {
    if (a == 0x6000 || a == 0x7FF0 || a == 0x7FFE) _SetBank16(c,2,(v & 3) * 2);
}

//
//      The FM-PAC has four 16K banks, and 8K of battery RAM at $4000 when $5FFE and $5FFF have $4D and $69. The YM2413 is at
//      $7FF4 and $7FF5, as well as on its ports if bit 0 of $7FF6 is set.
//
static void _WriteFMPAC(CARTRIDGE *c,uint16_t a,uint8_t v) {
    if (c->bank[2] & SRAM) {
        if (a < 0x5FFE) { _WriteSRAM(c,a,v);return; }
    }
    if (a == 0x5FFE || a == 0x5FFF) {
        c->sram[a & 0x1FFF] = v;
        const bool shown = c->sram[0x1FFE] == 0x4D && c->sram[0x1FFF] == 0x69;
        if (shown) { _SetBank(c,2,SRAM);_SetBank(c,3,NOTHING); } else _SetBank16(c,2,c->mode2 * 2);
    }
    if (a == 0x7FF4 || a == 0x7FF5) FMWrite(a,v);
    if (a == 0x7FF6) c->mode = v & 0x11;
    if (a == 0x7FF7) { c->mode2 = v & 3;if ((c->bank[2] & SRAM) == 0) _SetBank16(c,2,c->mode2 * 2); }
}

static uint8_t _ReadFMPAC(CARTRIDGE *c,uint16_t a) {
    if (a == 0x7FF6) return c->mode;
    if (a == 0x7FF7) return c->mode2;
    if (c->bank[a >> 13] == NOTHING) return 0xFF;
    return c->rom[(c->bank[a >> 13] & (c->banks - 1)) * 0x2000 + (a & 0x1FFF)];
}

//
//      HAL Note has a megabyte, 16K of battery RAM (at $0000), and 2K banks at $7000-$7FFF.
//
static void _WriteHALNote(CARTRIDGE *c,uint16_t a,uint8_t v) {
    if ((a & 0x1FFF) == 0x0FFF) {
        const int page = a >> 13;
        if (page == 2) { _SetBank(c,0,(v & 0x80) ? SRAM : NOTHING);_SetBank(c,1,(v & 0x80) ? SRAM | 1 : NOTHING); }
        if (page == 3) c->mode = v & 0x80;
        _SetBank(c,page,v & 0x7F);
        MSXRemap();
    }
    if (a == 0x77FF) c->mode2 = (c->mode2 & 0xF0) | (v & 0x0F);
    if (a == 0x7FFF) c->mode2 = (c->mode2 & 0x0F) | (v << 4);
    if (a < 0x4000) _WriteSRAM(c,a,v);
}

static uint8_t _ReadHALNote(CARTRIDGE *c,uint16_t a) {
    if (c->mode && a >= 0x7000) {
        const int sub = (a < 0x7800) ? c->mode2 & 0x0F : c->mode2 >> 4;
        return c->rom[(0x80000 + c->bank[3] * 0x2000 + sub * 0x800 + (a & 0x7FF)) & (c->size - 1)];
    }
    return c->rom[(c->bank[a >> 13] & (c->banks - 1)) * 0x2000 + (a & 0x1FFF)];
}

//
//      Konami's sound cartridge : 128K of RAM in place of the ROM. The mode is at $BFFE : bit 5 has the better SCC, at $B800, and
//      bits 0-2 and 4 make banks 1-3, or all, RAM that can be written to (so they can't be switched).
//
static bool _SoundWritable(CARTRIDGE *c,int page) {
    return (c->mode2 & 0x10) != 0 || (page < 5 && (c->mode2 & (1 << (page - 2))) != 0);
}

static void _WriteSound(CARTRIDGE *c,uint16_t a,uint8_t v) {
    const int page = a >> 13;
    const bool plus = (c->mode2 & 0x20) != 0;
    if ((a | 1) == 0xBFFF) { c->mode2 = v;SCCPlusMode((v & 0x20) != 0);MSXRemap();return; }
    if (_SoundWritable(c,page)) { c->rom[(c->bank[page] & (c->banks - 1)) * 0x2000 + (a & 0x1FFF)] = v;return; }
    if (!plus && a >= 0x9800 && a < 0xA000 && (c->bank[4] & 0x3F) == 0x3F) { SCCWrite(a,v);return; }
    if (plus && a >= 0xB800 && (c->bank[5] & 0x80)) { SCCPlusWrite(a,v);return; }
    if ((a & 0x1800) == 0x1000) _SetBank(c,page,v);
}

static uint8_t _ReadSound(CARTRIDGE *c,uint16_t a) {
    const bool plus = (c->mode2 & 0x20) != 0;
    if (!plus && a >= 0x9800 && a < 0xA000 && (c->bank[4] & 0x3F) == 0x3F) return SCCRead(a);
    if (plus && a >= 0xB800 && a < 0xBFFE && (c->bank[5] & 0x80)) return SCCPlusRead(a);
    return c->rom[(c->bank[a >> 13] & (c->banks - 1)) * 0x2000 + (a & 0x1FFF)];
}

// *******************************************************************************************
//
//                                        The types
//
// *******************************************************************************************

enum { TYPE_PLAIN,TYPE_KONAMI,TYPE_KONAMISCC,TYPE_ASCII8,TYPE_ASCII16,TYPE_ASCII8SRAM2,TYPE_ASCII8SRAM8,TYPE_KOEI,TYPE_WIZARDRY,
       TYPE_ASCII16SRAM2,TYPE_ASCII16SRAM8,TYPE_RTYPE,TYPE_MAJUTSUSHI,TYPE_SYNTHESIZER,TYPE_GAMEMASTER2,TYPE_CROSSBLAIM,
       TYPE_HARRYFOX,TYPE_SUPERLODE,TYPE_HALNOTE,TYPE_DOS2,TYPE_FMPAC,TYPE_SOUND,TYPE_RS232,TYPE_ANY16,TYPE_ANY8,TYPE_COUNT };

static const CARTTYPE cartTypes[TYPE_COUNT] = {
    { "plain",                  "[plain]",      _WritePlain,        { 0,1,2,3 } },
    { "Konami",                 "[konami]",     _WriteKonami,       { 0,1,2,3 } },
    { "Konami SCC",             "[konamiscc]",  _WriteKonamiSCC,    { 0,1,2,3 },0,0x10 },
    { "ASCII 8K",               "[ascii8]",     _WriteASCII8,       { 0,0,0,0 } },
    { "ASCII 16K",              "[ascii16]",    _WriteASCII16,      { 0,1,0,1 } },
    { "ASCII 8K, 2K SRAM",      "[ascii8sram2]",_WriteASCII8SRAM,   { 0,0,0,0 },0x800 },
    { "ASCII 8K, 8K SRAM",      "[ascii8sram8]",_WriteASCII8SRAM,   { 0,0,0,0 },0x2000 },
    { "Koei, 32K SRAM",         "[koei]",       _WriteASCII8SRAM,   { 0,0,0,0 },0x8000 },
    { "Wizardry",               "[wizardry]",   _WriteWizardry,     { 0,0,0,0 },0x2000 },
    { "ASCII 16K, 2K SRAM",     "[ascii16sram2]",_WriteASCII16SRAM, { 0,1,0,1 },0x800 },
    { "ASCII 16K, 8K SRAM",     "[ascii16sram8]",_WriteASCII16SRAM, { 0,1,0,1 },0x2000 },
    { "R-Type",                 "[rtype]",      _WriteRType,        { 0x2E,0x2F,0,1 } },
    { "Majutsushi",             "[majutsushi]", _WriteMajutsushi,   { 0,1,2,3 } },
    { "Synthesizer",            "[synthesizer]",_WriteSynthesizer,  { 0,1,2,3 } },
    { "Game Master 2",          "[gamemaster2]",_WriteGameMaster2,  { 0,1,2,3 },0x4000 },
    { "Cross Blaim",            "[crossblaim]", _WriteCrossBlaim,   { 0,1,2,3 } },
    { "Harry Fox",              "[harryfox]",   _WriteHarryFox,     { 0,1,2,3 } },
    { "Super Lode Runner",      "[superloderunner]",_WritePlain,    { NOTHING,NOTHING,0,1 } },
    { "HAL Note",               "[halnote]",    _WriteHALNote,      { 0,1,2,3 },0x4000,0x08 },
    { "MSX-DOS 2",              "[dos2]",       _WriteDOS2,         { 0,1,NOTHING,NOTHING } },
    { "FM-PAC",                 "[fmpac]",      _WriteFMPAC,        { 0,1,NOTHING,NOTHING },0x2000,0x08 },
    { "Konami's sound cartridge","[scc+]",      _WriteSound,        { 0,1,2,3 },0,0x30 },
    { "RS-232",                 "[rs232]",      _WritePlain,        { 0,1,NOTHING,NOTHING } },
    { "any 16K",                "[any16]",      _WriteAny16,        { 0,1,0,1 } },
    { "any 8K",                 "[any8]",       _WriteAny8,         { 0,1,2,3 } },
};

#define IS(c,t)     ((c)->type == &cartTypes[t])

// *******************************************************************************************
//
//                                        Its slot
//
// *******************************************************************************************

static void _MapperMap(MSXDEVICE *d,int page,uint8_t **rd,uint8_t **wr) {
    CARTRIDGE *c = (CARTRIDGE *)d;
    const uint16_t bank = c->bank[page];
    *rd = msxEmpty;*wr = msxDiscard;
    if (page < 6) *wr = NULL;                                                       // Writes switch banks
    if (c->type->special & (1 << page) && !(IS(c,TYPE_KONAMISCC) && !c->mode) && (bank & SRAM) == 0) *rd = NULL;   // By _MapperRead()
    else if (bank & SRAM) *rd = c->sram + (((bank & 0xFF) * 0x2000) & (c->type->sram > 0x2000 ? c->type->sram - 1 : 0));
    else if (bank != NOTHING) *rd = c->rom + (bank & (c->banks - 1)) * 0x2000;
}

static uint8_t _MapperRead(MSXDEVICE *d,uint16_t a) {
    CARTRIDGE *c = (CARTRIDGE *)d;
    if (IS(c,TYPE_FMPAC)) return _ReadFMPAC(c,a);
    if (IS(c,TYPE_HALNOTE)) return _ReadHALNote(c,a);
    if (IS(c,TYPE_SOUND)) return _ReadSound(c,a);
    if (c->mode && a >= 0x9800 && a < 0xA000) return SCCRead(a);
    return c->rom[(c->bank[a >> 13] & (c->banks - 1)) * 0x2000 + (a & 0x1FFF)];
}

static void _MapperWrite(MSXDEVICE *d,uint16_t a,uint8_t v) {
    CARTRIDGE *c = (CARTRIDGE *)d;
    c->type->write(c,a,v);
}

static uint8_t _MapperPeek(MSXDEVICE *d,uint16_t a) {
    CARTRIDGE *c = (CARTRIDGE *)d;
    return c->rom[(c->bank[a >> 13] & (c->banks - 1)) * 0x2000 + (a & 0x1FFF)];
}

//
//      Super Lode Runner's bank is set by writing to $0000, whatever slot is there.
//
static CARTRIDGE *atZero = NULL;
static void _WriteZero(uint8_t v) { _SetBank16(atZero,4,v * 2); }

static void _Reset(MSXDEVICE *d) {
    CARTRIDGE *c = (CARTRIDGE *)d;
    for (int i = 0;i < 8;i++) c->bank[i] = (i >= 2 && i < 6) ? c->type->banks[i - 2] : NOTHING;
    c->mode = c->mode2 = 0;
    if (IS(c,TYPE_KONAMISCC) || IS(c,TYPE_SOUND)) SCCReset();
    if (IS(c,TYPE_SOUND)) SCCPlusMode(false);
    if (IS(c,TYPE_FMPAC)) c->sram[0x1FFE] = c->sram[0x1FFF] = 0;
}

// *******************************************************************************************
//
//                                 Working out the mapper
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
//      ROMs whose mapper the guess gets wrong, or that it can't know.
//
static const struct { uint32_t crc;uint8_t type; } known[] = {
    { 0xBE1B1570,TYPE_ASCII8 },                                                     // Ys II (ROM conversion, 2MB)
    { 0xCE82DC37,TYPE_KONAMISCC },                                                  // A.E. 1983
    { 0xA1243BC9,TYPE_ANY16 },                                                      // AcroJet 1988
    { 0xF19847BE,TYPE_ASCII8 },                                                     // Activision Gamecase 2002
    { 0xBCF03D8B,TYPE_ASCII8 },                                                     // American Soccer 1987
    { 0xE8C06841,TYPE_ASCII8 },                                                     // American Soccer 1987
    { 0x9D52E677,TYPE_ASCII8 },                                                     // American Soccer 1987
    { 0xC96106F2,TYPE_ANY16 },                                                      // Andorogynus 1988
    { 0x037D1ED8,TYPE_KONAMISCC },                                                  // Antarctic Adventure - European Version 1984
    { 0xF3E0F940,TYPE_KONAMISCC },                                                  // Antarctic Adventure - European Version 1984
    { 0x846D9863,TYPE_KONAMISCC },                                                  // Arkanoid II - Revenge of Doh 1987
    { 0x637F0494,TYPE_ASCII8 },                                                     // Batman 1986
    { 0xCC6D4D69,TYPE_ASCII8 },                                                     // Batman 1986
    { 0x67BF8337,TYPE_ASCII16 },                                                    // Black Onyx II The - Search for the Fire Crystal 1986
    { 0x8CF0E6C0,TYPE_ASCII8 },                                                     // Bomber King 1988
    { 0x20A66061,TYPE_KONAMI },                                                     // Bubble Bobble 1987
    { 0xF451B016,TYPE_KONAMI },                                                     // Bubble Bobble 1987
    { 0x4A0F3969,TYPE_KONAMISCC },                                                  // Cannon Ball 1983
    { 0x63084E71,TYPE_KONAMI },                                                     // Confused 1986
    { 0x33097410,TYPE_KONAMISCC },                                                  // Contra. Gryzor 1989
    { 0xC0465344,TYPE_ASCII16 },                                                    // Cross Blaim 1986
    { 0x47273220,TYPE_CROSSBLAIM },                                                 // Cross Blaim 1986
    { 0xB507E7A2,TYPE_KONAMISCC },                                                  // Crusader 1985
    { 0xEC7A8012,TYPE_KOEI },                                                       // Daikoukai Jidai. Uncharted Waters 1990
    { 0xA987A0D8,TYPE_ASCII16SRAM2 },                                               // Daisenryaku. Risk 1987
    { 0x27FD8F9A,TYPE_ASCII8SRAM2 },                                                // Deep Dungeon 1988
    { 0x101DB19C,TYPE_ASCII8SRAM2 },                                                // Deep Dungeon II 1988
    { 0xBCC4DD7A,TYPE_KONAMI },                                                     // Demonia 1986
    { 0x5ACBD591,TYPE_ASCII8SRAM2 },                                                // Dires - Giger Loop 1987
    { 0x5640E6E2,TYPE_KONAMI },                                                     // Donkey Kong 1986
    { 0x4FFC1CD0,TYPE_KONAMISCC },                                                  // Dragon Quest II 1988
    { 0xD640DEAF,TYPE_ASCII8SRAM8 },                                                // Dragon Slayer 2 - Xanadu 1987
    { 0x30B80F17,TYPE_ASCII16 },                                                    // Dragon Slayer 3 - Romancia. Dragon Slayer Jr 1987
    { 0xC060D5D7,TYPE_KONAMI },                                                     // Dragon Slayer 4 - Drasle Family 1987
    { 0xC138944F,TYPE_KONAMI },                                                     // Dragon Slayer 4 - Drasle Family 1987
    { 0x20A68728,TYPE_ANY8 },                                                       // Druid 1987
    { 0x4D310554,TYPE_ASCII16 },                                                    // Dustin 1987
    { 0x5FD839D2,TYPE_ASCII8 },                                                     // Eggerland Mystery 2. Meikyushinwa. Labyrinth Myth 1986
    { 0xA8E9AC9B,TYPE_ASCII8SRAM2 },                                                // Elslid. Erenubu. Eagle War 1988
    { 0xC7521809,TYPE_KOEI },                                                       // Empereur L 1990
    { 0x413D4700,TYPE_KOEI },                                                       // Europa Sensen. Europe War. Battle Front Europe 1992
    { 0x281BFEA2,TYPE_KONAMISCC },                                                  // Famicle Parodic 1988
    { 0x7C867D98,TYPE_ASCII8 },                                                     // Family Billiards 1987
    { 0x1BDFAEEB,TYPE_ASCII16 },                                                    // Fantasy Zone II - The Tears of Opa-Opa 1987
    { 0x9F152E9B,TYPE_ASCII8 },                                                     // Fleet Commander II 1990
    { 0x0741309E,TYPE_KONAMI },                                                     // Ganbare Goemon. Samurai 1987
    { 0x33C37313,TYPE_ASCII16 },                                                    // Garakuta 1988
    { 0x075AB646,TYPE_KOEI },                                                       // Genchouhishi 1992
    { 0x4EAD5098,TYPE_KOEI },                                                       // Genghis Khan 1986
    { 0x3B5B3FD8,TYPE_KOEI },                                                       // Genghis Khan 1988
    { 0xCF34C1A6,TYPE_KONAMISCC },                                                  // Go Othello. Connect Stones 1989
    { 0x334596B3,TYPE_KONAMISCC },                                                  // Go Othello. Connect Stones 1989
    { 0xFD86F5A0,TYPE_KONAMISCC },                                                  // Go Othello. Connect Stones 1989
    { 0x61B94C59,TYPE_KONAMISCC },                                                  // Gofer no Yabou Episode II. Nemesis 3 - The Eve of Destructio
    { 0x0DB7132F,TYPE_KONAMISCC },                                                  // Gofer no Yabou Episode II. Nemesis 3 - The Eve of Destructio
    { 0x0296992A,TYPE_KONAMISCC },                                                  // Gofer no Yabou Episode II. Nemesis 3 - The Eve of Destructio
    { 0x36AC9F9D,TYPE_KONAMISCC },                                                  // H.E.R.O. 1984
    { 0xE0E72736,TYPE_MAJUTSUSHI },                                                 // Hai no Majutsushi - Mahjong 2 1989
    { 0xD5C1E12E,TYPE_MAJUTSUSHI },                                                 // Hai no Majutsushi - Mahjong 2 1989
    { 0xB625F382,TYPE_MAJUTSUSHI },                                                 // Hai no Majutsushi - Mahjong 2 1989
    { 0x40313FEC,TYPE_HALNOTE },                                                    // Halnote v0.4 1986
    { 0x96B7FACA,TYPE_ASCII16SRAM2 },                                               // Harry Fox MSX Special 1986
    { 0xC7FE3EE1,TYPE_HARRYFOX },                                                   // Harry Fox Yki no Maoh 1985
    { 0x73B6F599,TYPE_ASCII16 },                                                    // Head over Heels 1987
    { 0x591E9CA6,TYPE_KONAMISCC },                                                  // Heist The 1985
    { 0x6AC18445,TYPE_ASCII8SRAM8 },                                                // Heroes of the Lance 1991
    { 0xD8055F5F,TYPE_ASCII16SRAM2 },                                               // Hydlide II - Shine of Darkness 1986
    { 0xB886D7F5,TYPE_ASCII16SRAM2 },                                               // Hydlide II - Shine of Darkness 1986
    { 0x8758454B,TYPE_ASCII16SRAM2 },                                               // Hydlide II - Shine of Darkness 1986
    { 0x14CCB2FD,TYPE_KONAMISCC },                                                  // Hyper Rally 1985
    { 0x2CA8E6BF,TYPE_KONAMISCC },                                                  // Hyper Rally 1985
    { 0x04459BE0,TYPE_KONAMISCC },                                                  // Hyper Somen. Rice Eating 1989
    { 0x1826474B,TYPE_KONAMISCC },                                                  // Hyper Somen. Rice Eating 1989
    { 0x36F7AFE6,TYPE_KONAMISCC },                                                  // Hyper Somen. Rice Eating 1989
    { 0x04A889BF,TYPE_KONAMISCC },                                                  // Hyper Sports 2 1984
    { 0x04391BC8,TYPE_KONAMISCC },                                                  // Hyper Sports 2 1984
    { 0x62F1531C,TYPE_KONAMISCC },                                                  // Hyper Sports 2 1984
    { 0xA9A66075,TYPE_ASCII16 },                                                    // Ikari Warriors 1987
    { 0x881B3849,TYPE_KOEI },                                                       // Inindo Datou Nobunaga. Way of the Ninja 1991
    { 0x8BC34DCA,TYPE_KOEI },                                                       // Ishin no Arashi. Storm of the Meiji Restoration 1989
    { 0xF26A017A,TYPE_KONAMI },                                                     // King Kong 2 1986
    { 0x92ED23A9,TYPE_ANY16 },                                                      // King s Knight 1986
    { 0x845A8F41,TYPE_KONAMISCC },                                                  // King s Valley II - The Seal of El Giza 1988
    { 0x9BDE6C41,TYPE_KONAMISCC },                                                  // King s Valley II - The Seal of El Giza 1988
    { 0x167A53DA,TYPE_ASCII8SRAM2 },                                                // Kisei 1987
    { 0xDBC8B11B,TYPE_KONAMISCC },                                                  // Knightmare. Majyo Densetsu 1986
    { 0x9AB41FF5,TYPE_KONAMISCC },                                                  // Knightmare. Majyo Densetsu 1986
    { 0xF640670C,TYPE_ASCII8SRAM8 },                                                // Koji Tanigawa s Shougi Shinan II 1988
    { 0x408070C4,TYPE_KONAMISCC },                                                  // Konami s Boxing 1985
    { 0xE4A8EE40,TYPE_KONAMISCC },                                                  // Konami s Boxing 1985
    { 0x0E8EFD8B,TYPE_KONAMISCC },                                                  // Konami s Boxing 1985
    { 0x084C5803,TYPE_GAMEMASTER2 },                                                // Konami s Game Master II 1988
    { 0x2D93F9CC,TYPE_GAMEMASTER2 },                                                // Konami s Game Master II 1988
    { 0xB9B0999A,TYPE_SYNTHESIZER },                                                // Konami s Synthesizer 1986
    { 0x8C2A49B2,TYPE_SYNTHESIZER },                                                // Konami s Synthesizer 1986
    { 0xA330B549,TYPE_ASCII16 },                                                    // Light Corridor The 1990
    { 0x2753E37F,TYPE_ASCII8 },                                                     // Lunar Ball 1985
    { 0x1B10CF79,TYPE_ASCII8 },                                                     // MSX Eiwajiten. MSX English-Japanese Dictionary 1988
    { 0xF87BD172,TYPE_ASCII8 },                                                     // Mad Rider 1987
    { 0x2CC1377E,TYPE_ANY16 },                                                      // Magunam. Kiki Ippatsu. Magnum Prohibition 1931
    { 0x7A76D87F,TYPE_KONAMISCC },                                                  // Maison Ikkoku 1987
    { 0x71090ADF,TYPE_ANY16 },                                                      // Makaijima - Higemaru 1987
    { 0x13E8A740,TYPE_KONAMISCC },                                                  // Mejon 19xx - b
    { 0xC92B5E3F,TYPE_KONAMISCC },                                                  // Metal Gear 2 - Solid Snake 1990
    { 0xDE64E81C,TYPE_ASCII8 },                                                     // Metal Gear 2 - Solid Snake 1990
    { 0xF1A6D057,TYPE_ASCII8 },                                                     // Metal Gear 2 - Solid Snake 1990
    { 0xD4C5D0B2,TYPE_KONAMISCC },                                                  // Ninja Jaja Maru Kun 1986
    { 0x3AA33A30,TYPE_KOEI },                                                       // Nobunaga no Yabou - Zenkoku Han 1987
    { 0x653F1C73,TYPE_KOEI },                                                       // Nobunaga no Yabou - Zenkoku Han 1987
    { 0x69C11D81,TYPE_KOEI },                                                       // Nobunaga no Yabou 2 - Sengoku Gunyuu Den 1989
    { 0x0FF8E2C7,TYPE_KOEI },                                                       // Nobunaga no Yabou 3 - Bushou Fuuun Roku 1991
    { 0x0A96B524,TYPE_ANY16 },                                                      // Ogre 1987
    { 0x5FAA4B5F,TYPE_KONAMISCC },                                                  // Out Run 1988
    { 0xA16DE5B6,TYPE_ASCII16 },                                                    // Penguin Kun Wars 2 1988
    { 0xB1B24DA1,TYPE_ASCII16 },                                                    // Penguin Kun Wars 2 1988
    { 0x64CC7015,TYPE_ASCII16 },                                                    // Penguin Kun Wars 2 1988
    { 0x68FE9580,TYPE_ASCII16 },                                                    // Pinball Blaster 1988
    { 0x1EC24C26,TYPE_KONAMISCC },                                                  // Pippols 1985
    { 0x9EA714C2,TYPE_KONAMISCC },                                                  // Pippols 1985
    { 0x121C8CCC,TYPE_KONAMISCC },                                                  // Play Ball 1986
    { 0x2ABB1EC4,TYPE_ASCII16SRAM2 },                                               // Professional Mahjong Gokuh 1988
    { 0xA884911C,TYPE_RTYPE },                                                      // R-Type 1988
    { 0x827919E4,TYPE_RTYPE },                                                      // R-Type v2 1988
    { 0x71E94FCE,TYPE_RTYPE },                                                      // R-Type v2 1988
    { 0xA8B1AB2B,TYPE_KONAMISCC },                                                  // Rambo 1985
    { 0xC869718D,TYPE_ANY8 },                                                       // Rastan 1988
    { 0x08ECF327,TYPE_KONAMISCC },                                                  // Rastan 1988
    { 0x08B91115,TYPE_KONAMISCC },                                                  // Relics 1986
    { 0x6616395A,TYPE_KONAMISCC },                                                  // Road Fighter 1985
    { 0x39B45611,TYPE_KONAMISCC },                                                  // Road Fighter 1985
    { 0xD58B6537,TYPE_ANY16 },                                                      // Robowres 2001
    { 0x534E3978,TYPE_KONAMI },                                                     // Roller Ball 1984
    { 0xFB9E42E1,TYPE_KOEI },                                                       // Royal Blood. Gemfire 1991
    { 0xB83AA6F5,TYPE_KOEI },                                                       // Sangokushi. Romance of Three Kingdoms 1987
    { 0xC89B93B5,TYPE_KOEI },                                                       // Sangokushi 2. Romance of Three Kingdoms 2 1990
    { 0x01AF2F64,TYPE_KONAMISCC },                                                  // Scramble Formation 1987
    { 0x55A1133D,TYPE_KONAMISCC },                                                  // Scramble Formation 1987
    { 0x1E0E573A,TYPE_KONAMI },                                                     // Seigimatsu II Special Attack Devil 1987
    { 0x39E1C37A,TYPE_ASCII8SRAM8 },                                                // Shiryou Sensen. War of the Dead 1987
    { 0x1B47F46E,TYPE_KONAMISCC },                                                  // Sky Jaguar 1984
    { 0x14811951,TYPE_ASCII8 },                                                     // Sofia 1988
    { 0x798FD6EA,TYPE_ASCII8 },                                                     // Space Busters 1985
    { 0x8F65C0F9,TYPE_KONAMI },                                                     // Spy vs Spy II - The Island Caper 1987
    { 0xFEDBE46E,TYPE_ANY16 },                                                      // Strategic Mars 1988
    { 0x187D3A21,TYPE_KOEI },                                                       // Suikoden - Tenmei no Chikai. Bandit Kings of Ancient China 1
    { 0x8A4B51BC,TYPE_KONAMISCC },                                                  // Super Cobra 1983
    { 0x37183EFD,TYPE_KONAMISCC },                                                  // Super Cobra 1983
    { 0x8DF9945A,TYPE_ASCII16SRAM2 },                                               // Super Daisenryaku. Super Risk 1988
    { 0x943CB0A9,TYPE_KONAMI },                                                     // Super Laydock - Mission Striker 1988
    { 0x80ECAC11,TYPE_SUPERLODE },                                                  // Super Lode Runner 1987
    { 0x04D98634,TYPE_ANY16 },                                                      // Super Rambo Special 1985
    { 0x7122E8E3,TYPE_ASCII8 },                                                     // Synthe Saurus v1.1 1988
    { 0x0E691C47,TYPE_ASCII8SRAM8 },                                                // Syougun. Shigun 1987
    { 0xAE82A874,TYPE_ASCII8SRAM8 },                                                // Taiyou no Shinden - Asteka II. Temple of the Sun 1988
    { 0xC956E1DF,TYPE_ASCII16SRAM8 },                                               // Take the A Train 1989
    { 0x71253C75,TYPE_ASCII8 },                                                     // Tape Gamecase 2002
    { 0xC31F459C,TYPE_KOEI },                                                       // Teitoku no Ketsudan. Pacific Theater of Operations 1991
    { 0xB43E7881,TYPE_ASCII16 },                                                    // Time and Magik III - The Price of Magik 1986
    { 0xB3F21224,TYPE_KONAMISCC },                                                  // Title Memory 1989
    { 0x4F834531,TYPE_KONAMISCC },                                                  // Title Memory 1989
    { 0x81402622,TYPE_KONAMISCC },                                                  // Title Memory 1989
    { 0x704EC575,TYPE_ASCII16 },                                                    // Toobin 1989
    { 0x36F36DCC,TYPE_KONAMISCC },                                                  // Tsururin Kun. Rice Eating 2. Egg Stealing 1989
    { 0xCA823AD9,TYPE_KONAMISCC },                                                  // Tsururin Kun. Rice Eating 2. Egg Stealing 1989
    { 0x044159CA,TYPE_KONAMISCC },                                                  // Tsururin Kun. Rice Eating 2. Egg Stealing 1989
    { 0x37B9E10F,TYPE_ASCII8SRAM8 },                                                // Ultima III - Exodus 1987
    { 0xA31E6945,TYPE_ASCII16 },                                                    // Victorius Nine II 1988
    { 0x7A5FEC5A,TYPE_KONAMISCC },                                                  // Video Hustler. Konami s Billiards 1984
    { 0xB29F137C,TYPE_KONAMISCC },                                                  // Video Hustler. Konami s Billiards 1984
    { 0xF338052F,TYPE_KONAMISCC },                                                  // Video Hustler. Konami s Billiards 1984
    { 0x5C9D8F62,TYPE_ASCII8 },                                                     // Wing Man 2 1987
    { 0x08A5CA60,TYPE_WIZARDRY },                                                   // Wizardry - Proving Grounds of Mad Overload 1987
    { 0x21489E1D,TYPE_ASCII16 },                                                    // Xevious - Fardraut Saga 1988
    { 0xB851E428,TYPE_ANY16 },                                                      // Xevious - Fardraut Saga 1988
    { 0x8E5E9736,TYPE_KONAMISCC },                                                  // Yaksa 1987
    { 0x278114CD,TYPE_KONAMISCC },                                                  // Yie Ar Kung-Fu 1985
    { 0xE36710CE,TYPE_KONAMISCC },                                                  // Yie Ar Kung-Fu 1985
    { 0xC080159C,TYPE_KONAMISCC },                                                  // Yie Ar Kung-Fu II - The Emperor Yie-Gah 1985
    { 0x4CF4D4CF,TYPE_KONAMISCC },                                                  // Yie Ar Kung-Fu II - The Emperor Yie-Gah 1985
    { 0x2605031E,TYPE_ASCII16 },                                                    // Zoids 1988
    { 0xF09466A0,TYPE_ANY16 },                                                      // Zoids 1988
    { 0x2E63127E,TYPE_ANY8 },                                                       // Craze
    { 0x623C6D85,TYPE_ANY8 },                                                       // Daiva Story 4 - Asura s Bloodfeud
    { 0x898FA88B,TYPE_ANY8 },                                                       // Dragon Quest II
    { 0x119B7BA8,TYPE_ANY8 },                                                       // Dragon Slayer 2 - Xanadu
    { 0x41C82156,TYPE_ANY8 },                                                       // Hydlide III - The Space Memories
    { 0xD982DF38,TYPE_ANY8 },                                                       // AshGuine 2
    { 0xEF43664A,TYPE_ANY8 },                                                       // Kiki Kaikai. Mystery
    { 0xC6ABC1BB,TYPE_ANY8 },                                                       // Relics
    { 0xD91B4F39,TYPE_ANY8 },                                                       // Shiryou Sensen. War of the Dead
    { 0x65F736E7,TYPE_ANY8 },                                                       // Shiryou Sensen. War of the Dead
    { 0x2B11D2A9,TYPE_ANY16 },                                                      // Victorius Nine II
    { 0x8CED0683,TYPE_ANY16 },                                                      // Antarctic Adventure - Japanese Version
    { 0x72188B8B,TYPE_ANY16 },                                                      // Bomber Man
    { 0x63084E71,TYPE_ANY8 },                                                       // Confused
    { 0xBCC4DD7A,TYPE_ANY8 },                                                       // Demonia
    { 0x5640E6E2,TYPE_ANY8 },                                                       // Donkey Kong
    { 0x534E3978,TYPE_ANY8 },                                                       // Roller Ball
};

static bool _RomHas(const CARTRIDGE *c,uint32_t from,uint32_t to,const char *text) {
    const size_t n = strlen(text);
    for (uint32_t i = from;i + n <= to && i + n <= c->size;i++) if (memcmp(c->rom + i,text,n) == 0) return true;
    return false;
}

/**
 * @brief      What a file is : from its name, what is in it, the table, or guessed from its code.
 *
 * @param[in]  size  Its size, which c's may be more than
 */
static int _Guess(CARTRIDGE *c,uint32_t size,uint32_t crc) {
    static const char *const others[][2] = { { "[ascii 8]","[ascii8]" },{ "[ascii 16]","[ascii16]" },{ "[scc]","[konamiscc]" } };
    for (int i = 0;i < TYPE_COUNT;i++) if (_NameHas(c->name,cartTypes[i].tag)) return i;
    for (size_t i = 0;i < sizeof(known) / sizeof(known[0]);i++) if (known[i].crc == crc) return known[i].type;
    if (size == 0x10000 && _RomHas(c,0x4018,0x4020,"PAC2")) return TYPE_FMPAC;
    if (size == 0x10000 && _RomHas(c,0x18,0x20,"PAC2")) return TYPE_FMPAC;
    if (size == 0x10000 && _RomHas(c,0,0x4000,"MSX-DOS kernel")) return TYPE_DOS2;
    if (size == 0x4000 && _RomHas(c,0,0x4000,"COMINI")) return TYPE_RS232;
    if (size <= 0x10000) return TYPE_PLAIN;
    for (size_t i = 0;i < sizeof(others) / sizeof(others[0]);i++) {
        if (_NameHas(c->name,others[i][0])) for (int t = 0;t < TYPE_COUNT;t++) if (strcmp(cartTypes[t].tag,others[i][1]) == 0) return t;
    }
    int score[TYPE_ASCII16 + 1] = { 0,0,0,0,0 };
    for (uint32_t i = 0;i + 2 < c->size;i++) {
        if (c->rom[i] != 0x32) continue;                                            // LD (nn00),A
        if (c->rom[i + 1] == 0xFF && c->rom[i + 2] == 0x77) score[TYPE_ASCII16] += 2;   // LD (77FF),A
        if (c->rom[i + 1] != 0x00) continue;
        switch (c->rom[i + 2]) {
            case 0x60: score[TYPE_ASCII8]++;score[TYPE_ASCII16]++;score[TYPE_KONAMI]++;break;
            case 0x68: case 0x78: score[TYPE_ASCII8]++;break;
            case 0x70: score[TYPE_ASCII8]++;score[TYPE_ASCII16]++;break;
            case 0x77: score[TYPE_ASCII16]++;break;
            case 0x80: case 0xA0: score[TYPE_KONAMI]++;break;
            case 0x50: case 0x90: case 0xB0: score[TYPE_KONAMISCC]++;break;
        }
    }
    int best = TYPE_ASCII16;                                                        // ASCII 16K wins ties : most of
    for (int t = TYPE_KONAMI;t <= TYPE_ASCII8;t++) if (score[t] > score[best]) best = t;   // them write only $6000/$7000,
    if (score[best] == 0) best = TYPE_ASCII8;                                       // which ASCII 8K's would too. (No clue at all
    return best;                                                                    // is mostly ASCII 8K, though.)
}

// *******************************************************************************************
//
//                                        Inserting
//
// *******************************************************************************************

/**
 * @brief      The battery RAM's file : beside the settings, with the cartridge's name.
 */
static void _SRAMName(const CARTRIDGE *c,char *name,int size) {
    const char *leaf = strrchr(c->name,'/');
    snprintf(name,size,"%s%.100s.sram",MSX_OWN_DIRECTORY,(leaf == NULL) ? c->name : leaf + 1);
}

static void _SaveSRAM(CARTRIDGE *c) {
    char name[MSX_NAME_SIZE];
    if (c == NULL || !c->sramDirty) return;
    c->sramDirty = false;
    _SRAMName(c,name,sizeof(name));
    if (!MSXSaveFile(name,c->sram,c->type->sram)) LOG("Can't save %s",name);
}

/**
 * @brief      Save any battery RAM that has changed (once a second).
 */
void MSXCartridgesSave(void) { _SaveSRAM(carts[0]);_SaveSRAM(carts[1]); }

/**
 * @brief      Make a cartridge from a file, or Konami's sound cartridge, which has none.
 *
 * @return     It, or NULL.
 */
static CARTRIDGE *_Create(const char *name) {
    const bool sound = strcmp(name,MSX_SOUND_CARTRIDGE) == 0;
    uint32_t size = 0x20000;
    uint8_t *data = sound ? calloc(1,size) : MSXLoadFile(name,&size);
    if (data == NULL || size == 0) { LOG("Can't load the cartridge %s",name);free(data);return NULL; }
    CARTRIDGE *c = calloc(1,sizeof(CARTRIDGE));
    uint32_t rounded = 0x2000;                                                      // Make it a power of 2 of 8K banks
    while (rounded < size) rounded *= 2;
    if (c != NULL) c->rom = malloc(rounded);
    if (c == NULL || c->rom == NULL) { LOG("There isn't the memory for %s",name);free(c);free(data);return NULL; }
    snprintf(c->name,sizeof(c->name),"%s",name);
    memset(c->rom,0xFF,rounded);memcpy(c->rom,data,size);
    const uint32_t crc = _CRC32(data,size);
    free(data);
    c->size = rounded;c->banks = rounded / 0x2000;
    const int type = sound ? TYPE_SOUND : _Guess(c,size,crc);
    c->type = &cartTypes[type];
    if (type == TYPE_PLAIN && size <= 0x10000) c->size = (size + 0x1FFF) & ~0x1FFF;  // (24K and 48K ones)
    if (c->type->sram != 0) {
        char file[MSX_NAME_SIZE];
        c->sram = calloc(1,c->type->sram < 0x2000 ? 0x2000 : c->type->sram);
        _SRAMName(c,file,sizeof(file));
        if (MSXLoadInto(file,c->sram,c->type->sram)) for (uint32_t i = c->type->sram;i < 0x2000;i++) c->sram[i] = c->sram[i - c->type->sram];
    }
    c->device.name = "Cartridge";c->device.reset = _Reset;
    c->device.map = _MapperMap;c->device.read = _MapperRead;
    c->device.write = _MapperWrite;c->device.peek = _MapperPeek;
    if (type == TYPE_PLAIN || type == TYPE_SYNTHESIZER) {
        c->device.map = (type == TYPE_PLAIN) ? _PlainMap : _MapperMap;
        _PlainLayout(c);
    }
    LOG("Cartridge : %s (%uK, %s)",name,(unsigned)(size / 1024),c->type->name);
    return c;
}

static void _Remove(int slot) {
    CARTRIDGE *c = carts[slot];
    if (c == NULL) return;
    _SaveSRAM(c);
    MSXSlotInsert(MCHCartridgeSlot(slot),-1,NULL);
    carts[slot] = NULL;
    free(c->sram);free(c->rom);free(c);
}

/**
 * @brief      Put a cartridge in (or take it out : name NULL). The machine is reset.
 *
 * @param[in]  slot  0 (A) or 1 (B)
 *
 * @return     true if it is in.
 */
bool MSXInsertCartridge(int slot,const char *name) {
    if (slot < 0 || slot > 1) return false;
    _Remove(slot);
    if (name != NULL) carts[slot] = _Create(name);
    if (MSXIsReady()) MSXSetModel(MSXGetModel());                                   // (It may have ports, or a sound chip.)
    return name == NULL || carts[slot] != NULL;
}

/**
 * @brief      Put the cartridges in their slots (after the machine has been set up).
 */
void MSXCartridgesInsert(void) {
    atZero = NULL;MSXWatchZero(NULL);
    for (int i = 0;i < 2;i++) {
        CARTRIDGE *c = carts[i];
        if (c == NULL) continue;
        MSXSlotExtra(&c->device,(MSXGetModel() >= MSX_TURBOR) ? MSX_CART_EXTRA : 0);
        MSXSlotInsert(MCHCartridgeSlot(i),-1,&c->device);
        if (IS(c,TYPE_FMPAC)) FMInitialise();
        if (IS(c,TYPE_SOUND)) SCCEnable();
        if (IS(c,TYPE_MAJUTSUSHI) || IS(c,TYPE_SYNTHESIZER)) DACInitialise();
        if (IS(c,TYPE_SUPERLODE)) { atZero = c;MSXWatchZero(_WriteZero); }
        if (IS(c,TYPE_RS232)) RS2Initialise();
    }
}

const char *MSXGetCartridge(int slot) {
    if (slot < 0 || slot > 1 || carts[slot] == NULL) return NULL;
    return carts[slot]->name;
}
