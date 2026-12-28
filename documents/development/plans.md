# Plans

## Following the reference design (25th December 2026)

The owner asked for each system to be brought up to `common/reference.md`.

- [x] A repository, the layout, the build, and the shared parts
- [x] The ROMs as files on the SD card
- [x] The Z80 compared with the other systems' : its own is kept, as it is the R800 too
- [x] Print Screen, Scroll Lock, Ctrl-F12 and Ctrl-Escape
- [x] The menu, settings and options
- [x] `control.py`
- [x] The documents, `NOTICE`, and GitHub's build
- [x] Eight programs compared, before and after, on the PC
- [x] Built for the board
- [x] Tried on the board, and its speed measured

### Put off till later

- **Should the R800 and Z80 be made from the Aquarius+'s Z80 ?** It is quicker, but the R800's timing would have to be fitted to it and tested again.

## The rest of the machines (27th December 2026)

- [x] The MSX2+ : YJK, scrolling, MSX-MUSIC, kanji, its own programs
- [x] The turbo R : R800, S1990, PCM, timer, MSX-DOS 2, and as a Z80
- [x] A quicker R800 on the board
- [x] Tapes
- [x] The SCC's volume
- [x] Every common kind of cartridge
- [x] The RS-232
- [x] The owner's software, against openMSX
- [x] The modem (it dials ; it doesn't answer)

---

What follows is the first plan, from 15th December 2026. All of its order of work is done but the modem (part of 6). Names of files and keys in it are those of the time.

## MSX turbo R emulator : plan

An emulator of the MSX family up to the Panasonic FS-A1ST (MSX turbo R). It runs on the
Olimex ESP32-P4-PC (HDMI, USB keyboard and gamepads, SD card) and, from the same library
code, on a PC in an SDL3 window : the "double run" system of enterprise-plus and eloise6309.

### Ground rules

- openMSX is the reference for behaviour, and for the test results the emulator is
  compared against. No code is copied from openMSX or MAME. Their machine descriptions
  (slot layouts, ROM block numbers) and the public hardware documentation are used as facts.
- Code written by Paul in /aux/claude can be reused : the Z80 and the platform layer from
  enterprise-plus, the V9958 from eloise6309.
- The system ROMs are in downloads/systemroms. Test programs (ZEXALL, MSXdiag, games ...)
  are not copied into the repository : the test scripts find them outside it.
- The VDP is always the V9958, in every mode. The MSX1 and MSX2 BIOSes work on it, as on
  real machines with a V9958 fitted. (An MSX1 program that relies on TMS9918 only quirks,
  such as the colour of sprites in screen 0, may differ.)
- No Kanji support is required yet. The Kanji font ports are present (they read $FF) so
  the ROMs that look for them carry on.

### Machines

The menu offers five modes. Each is a machine, with the ROMs named :

| Mode | Based on | ROMs | RAM |
| --- | --- | --- | --- |
| MSX1 | Toshiba HX-10 | hx-10_basic-bios1.rom | 64K, slot 2 |
| MSX2 | Philips NMS 8250/8280 | nms8250_basic-bios2.rom, nms8250_msx2sub.rom, nms8250_disk.rom | 128K mapper, slot 3-2 |
| MSX2+ | Panasonic FS-A1WX | fs-a1wx_*.rom (BIOS, sub, disk, FM-BASIC, firmware) | 64K mapper (option 256K+), slot 3-0 |
| turbo R | Panasonic FS-A1ST | fs-a1st_firmware.rom (4MB, all of it) | 256K Panasonic RAM, slot 3-0 |
| turbo R (Z80) | FS-A1ST, started in Z80 mode | as above | as above |

The slot layouts follow the real machines. Slots 1 and 2 are the cartridge slots on all of
them. On the MSX1 a disk interface (the NMS 8250's disk ROM and WD2793, as a Philips
style cartridge) can be put in slot 2, as an option, so it can use disks too.

### Structure

As enterprise-plus :

```
Makefile                        make emulators / make build (board)
source/environment              board (PlatformIO, ESP-IDF) and PC (CMake, SDL3) build files
source/runtime                  the PC's versions of the hardware parts (SDL3)
source/library                  everything else, the same on both
    common display usb keyboard hid sound storage     (from enterprise-plus)
    z80                         Z80 core, and the R800 (same decoder, R800 timing and MULUB/MULUW)
    vdp                         V9958 (from eloise6309), driven by the machine's timeline
    msx                         the machine : slots, mapper, PPI, PSG, RTC, FDCs,
                                cartridges, tape, S1990, PCM, timer, RS-232, modem, menu
    psg opll scc                sound chips
source/apps/msx                 the application (main.c), the ROMs built in on the board
source/scripts                  z80gen.py, bin2c.py, test scripts
documents                       plan.md, status.md, and one page per part
```

On the board the MSX runs on one core, and the display, USB and sound on the other. It runs
a scanline at a time : the CPU runs the line's cycles (228 at 3.58MHz, 456 for the R800 at
7.16MHz), the devices catch up, and the VDP draws the line into a row, which is copied to
the HDMI frame buffer (1280 x 720, the MSX picture 960 x 720 in the middle). 60Hz, 262
lines (or 50Hz, 313 lines, when the VDP is set to PAL).

### Parts

1. **Z80** : enterprise-plus's (passes ZEXDOC/ZEXALL). Changes : the MSX's M1 wait state
   (one extra T-state per M1 cycle), IM 2 vector from the bus ($FF), IM 0 as RST $38.
2. **R800** : the same decoder with an R800 timing table (1 cycle per byte fetched, the
   page break penalty, the DRAM / ROM speed difference), and MULUB / MULUW. Undocumented
   flags as the R800 has them (as far as they are known), IXH/IXL etc. as the Z80.
3. **Slots and memory** : primary slot register (PPI port A, $A8), secondary slot
   registers ($FFFF, read inverted) for expanded slots, the memory mapper ($FC-$FF, read
   back with unused bits set), 16K page lookup tables so a memory access is two indexes.
4. **V9958** : eloise6309's. Interfaced to the machine's timeline : VDPBeamLine() per
   emulated line gives F/FH timing, VDPRenderLine() draws the line. The command engine's
   timing (it runs at once in eloise6309) is made to take time, so CE is busy as on the chip,
   as games poll it.
5. **PPI 8255** : port A slots, port C keyboard row / caps LED / cassette motor and out /
   key click, port B keyboard columns. Keyboard matrix : the international (UK) layout on
   the MSX1 and MSX2, the Japanese layout on the MSX2+ and turbo R. PC key mapping by
   position, plus a few by symbol.
6. **PSG AY-3-8910** : three tones, noise, envelope, mixer ; port A reads the joysticks
   (or the cassette input, bit 7), port B selects the joystick port. Written for this.
7. **RTC RP5C01** : clock, alarm, the 4 blocks, the CMOS saved to a file on the storage.
8. **Disks** : WD2793 (Philips, memory mapped at $7FF8) for the NMS 8250 and the MSX1
   option ; TC8566AF (a uPD765 type, Panasonic, at $7FF8 / $7FF2) for the FS-A1WX and the
   FS-A1ST. 720K (and 360K) .dsk images, written back to the file. Based on the
   enterprise-plus WD1770 code.
9. **MSX-MUSIC (YM2413, OPLL)** : the FM-BASIC ROM and the FM chip at ports $7C/$7D, in the
   FS-A1WX and FS-A1ST. Written for this from the YM2413 documentation.
10. **Cartridges** : plain ROMs (8K-64K, placed by their header), Konami, Konami SCC,
    ASCII 8K, ASCII 16K, and others as needed, chosen by a database of hashes or by
    guessing from the code. SCC sound. Two slots.
11. **Tape** : .cas files (played as the real tape signal, 1200 baud FSK, into PSG port A
    bit 7, so the BIOS loads them unchanged) and .wav recordings. Saving (CSAVE etc.) is
    recorded to a .cas or .wav.
12. **MSX2+ extras** : the Panasonic switched I/O device ($40-$4F, ID 8 : the FS-A1WX's
    turbo), the firmware ROM mapper (Panasonic, with its SRAM), the reset status
    register ($F4), the Kanji font ports ($D8-$DB, no font), port $A7.
13. **turbo R** : the S1990 ($E4/$E5 : the CPU switch, ROM / DRAM mode), the Panasonic
    RAM / ROM mapper of the 4MB firmware, the timer ($E6/$E7, counting at 255.682kHz),
    the PCM ($A4/$A5, 8 bit, with its sample and hold and the microphone input silent),
    the pause key and LEDs ($A7), the turbo R's MSX-DOS2 ROM mapper in the disk slot.
    The R800's VDP access wait (the S1990 holds the R800 for VDP I/O). "turbo R (Z80)"
    starts with the BIOS's Z80 boot key ("1") held.
14. **RS-232C and WiFi modem** : the MSX standard RS-232C cartridge (8251 USART and 8253
    timer, ports $80-$87, extensions/rs232.rom) with a Hayes modem behind it, modelled
    on the BadCat WiFi modem : AT commands (ATDT host:port, ATA, ATH, ATZ, ATI, AT&F,
    ATE, ATV, ATQ, +++, S registers, AT$SSID etc. stored). A TCP connection on the PC
    and on the board (lwIP, over the board's network).
15. **Menu (F12)** : machine mode (MSX1 / MSX2 / MSX2+ / turbo R / turbo R (Z80)),
    cartridge A and B, disk A, tape (and rewind), the RS-232 / modem on or off, reset,
    speed. Debugger (F10) : enterprise-plus's Z80 debugger, with the slot state.
16. **Board** : the same code under ESP-IDF, the ROMs built in (as C arrays, from
    downloads/systemroms) or read from the SD card, the frame / line timing checked on the
    hardware so the turbo R holds 60Hz.

### Testing

- Z80 : ZEXDOC / ZEXALL (as enterprise-plus). R800 : ZEXDOC (the documented flags) and
  instruction timing checks against openMSX.
- Each machine boots to BASIC (and to MSX-DOS from a disk) : screenshots compared with
  openMSX's of the same machine after the same number of frames (`source/scripts/compare`).
- MSXdiag (downloaded outside the repository) run on each machine, its results compared
  with openMSX's.
- eloise6309's V9958 tests (gentests.py / openmsx.tcl / compare.py) kept working.
- Cartridges, tapes and disks : a list of programs, run on both, checked by screenshot.
- The modem : a TCP echo server and a BBS (telnet) reached by ATDT.

### Order of work

1. The skeleton : enterprise-plus's build system, platform, Z80 and debugger ; eloise's
   V9958. The MSX1 boots to BASIC on the PC. Keyboard, PSG sound.
   **Speed check** : the time a frame takes on the PC (the busy % logged), and on the board
   if it is connected, so the per line design is known to be fast enough before going on.
2. MSX2 : mapper, sub ROM, RTC, WD2793 and disks. Boots MSX-DOS.
   **Speed check** again, with the mapper, the disk and the MSX2 screen modes in use.
3. MSX2+ : FS-A1WX firmware and its devices, TC8566AF, MSX-MUSIC.
4. turbo R : R800, S1990, PCM, timer, firmware mapping, Z80 mode.
5. Cartridges (mappers, SCC), tapes.
6. RS-232C and the WiFi modem.
7. The menu and debugger finished ; MSXdiag and openMSX comparisons across all modes.
8. The board build, and its timing.
