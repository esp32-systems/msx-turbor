# AI status

**Version 1.1 is released**, and its own files were tried on Linux, Windows (Wine) and the board, where it keeps to full speed (26th December 2026).

Read this first. It is for whoever picks the project up.

## What it is

An emulator of the MSX family, for the Olimex ESP32-P4-PC and for the PC with SDL3. The MSX1, MSX2, MSX2+ and turbo R all work, with cartridges, disks, tapes and the RS-232. What came after version 1.1 isn't released yet : `changes.md` has it, and `../validation.md` what was tried.

It follows the reference design, `/aux/systems/common/reference.md`.

## Where things are

| | |
| --- | --- |
| `source/msx` | The application : options, ROMs, keys, menu, settings |
| `source/components/msx` | The machine : `_machine` (memory, a frame, which processor), `_machines` (what is in each one's slots), `_slots`, `_run` (frames at the right speed), `_video` (lines to the display), `_ppi` (keyboard), and a file for each other chip |
| `source/components/vdp` | The V9958 |
| `source/components/z80` | The Z80, which is also the R800 (`msx_r800.c`). The debugger is the Aquarius+'s |
| The other components | The X16's |
| `downloads/systemroms` | openMSX's set of system ROMs, not committed |

## Working rules

- **The board is shared.** Use it only when the owner says so for that time. `make compile` is always all right.
- Build for the PC and the board, and run `tests.md`, before each commit.
- **Commit at the end of each stage, and push it.** It is https://github.com/esp32-systems/msx-turbor. GitHub builds each push, and makes the releases : `github.md`, which says what to check first.
- Change a document in the same commit as what it describes. Take things out of `todo.md` when they are done.
- No code is copied from openMSX or MAME.

## Known traps

- On the board core 1 draws the lines, from copies of the VDP's state. Anything else that draws must wait for it, which `DSPGetFrameBuffer()` does.
- A line that isn't drawn must still have `VDPSpriteStatus()` called for it.
- **After changing `sdkconfig`'s memory options, do a clean build for the board.** An old linker script is kept otherwise, and the board restarts for ever with `process_segments`.
- The code runs from PSRAM (`CONFIG_SPIRAM_XIP_FROM_PSRAM`), which is much of why the R800 is quicker.
- A turbo R chooses its Z80 by the 1 key, which it reads twice, about 1 and 8 seconds after a reset. `msx_turbor.c` holds it down, then takes it out of what was typed.
- The Philips disk controller's registers are at $7FF8 and at $BFF8 : games use the second.
- openMSX draws nothing when it runs flat out. Put its speed back a little before taking a picture.
- The BIOS reads the keyboard every third interrupt, so each typed key is down for 3 frames, and up for 3.

## Speed on the board, 27th December 2026

A BASIC loop that prints, by `control.py cores` and `bench`. Before is version 1.1.

| Machine | Before : core 0 busy | Now | Before : flat out | Now |
| --- | --- | --- | --- | --- |
| MSX1 | 28.4% | 28.0% | 3.05 times | 3.53 |
| MSX1, R800 | 98.4%, 36 of 50 frames drawn | 52.7% | 0.82 | 1.74 |
| MSX2 | 28.9% | 28.6% | 2.99 | 3.40 |
| MSX2, R800 | 96.1% | 49.9% | 0.86 | 1.81 |
| MSX2+ | | 35.4% | | 3.67 |
| Turbo R | | 57.0% | | 1.94 |
| Turbo R, as a Z80 | | 35.6% | | 3.67 |

With that loop all draw every frame now. The heaviest program that was tried on the MSX2+ is Aura Battler Dunbine's YJK pictures, at 73% with every frame drawn.
On the turbo R, Gun Shot takes 35 to 53%. Fray takes 40 to 56%, but for about 3 seconds early in its opening it is more than the board can do : 56 to 57 frames a second, 42 or 43 of them drawn.

## Speed, up to 18th December 2026

| Where | Machine | Real time used |
| --- | --- | --- |
| PC | MSX1 | 0.7% (about 120 times real time flat out) |
| Board (360MHz) | MSX1 | 38.5% : CPU 16.9%, video 13.9%, other 6.0% |
| PC | MSX2, booting MSXdiag from disk | 0.7% (3000 frames in 0.42s) |
| Board | MSX2, BASIC | 39.2% steady (CPU 17.8%, video 14.0%) ; 52% at most, during the logo |

(Those were taken with the lines drawn on core 0.)

**The R800** (18th December, still on the MSX1 and MSX2 machines, switched in by the
temporary MSXR800 setting on the PC, and always on in the board build for now) : on the PC
it takes 3.5 times the Z80's CPU time (more instructions a line), on the board 4.4 times :
CPU 74.6% of real time on the MSX1, 96.5% busy in all with the lines drawn on core 0.

**The lines are now drawn on core 1** (msx_video.c) : core 0 sets each line's sprite status
bits (VDPSpriteStatus()) and queues a copy of the VDP's registers and palette (VDPSnapshot()) ;
the video task on core 1 draws the queued lines from the copies (VRAM as it is, a few lines
later at most). The pictures and status of all 945 VDP tests are the same as before. MSX1,
R800, at BASIC on the board : 84.2% busy (CPU 73.7%, video 2.6%, other 6.3%), core 1 drawing
14.2%. Checked by eye on the board with a sprite test (two sprites crossing, ON SPRITE).
**Running that BASIC program** (R800, MSX1, board) : 117% busy (CPU 103.6%, video 5.2%,
other 6.6%), core 1 drawing 22.6% : the R800 alone is more than core 0, so the board runs
about 15% slow. The R800 core must be made faster on the board (4.4 times the Z80 there,
3.5 on the PC), and its timing fixed (15% fast, below), which also runs fewer instructions.

**Typing** (-type, and the board's temporary test) : each key is now down 3 frames and up 3
(was 2) : the MSX1 BIOS reads the keys every 3rd interrupt, so keys were lost, Z80 or R800.

**R800 timing : the same as openMSX's** (18th December). Every instruction (878 tests :
library/z80/test/r800/run.sh) takes the same cycles as in openMSX's FS-A1ST, to 0.1 cycle a
pass, and a loop counting over 60 interrupts gives 436.6K a second in both (it was 502K, 15%
fast). msx_r800.c : the page breaks as openMSX (a run of data reads or writes has one, and
the next fetch another), I/O (an even cycle, then 6), DRAM refresh (every 210 cycles, 25 more),
interrupts ; z80gen.py's R800EXTRA : the instructions' own differences (read-modify-write,
(IX+d), PUSH, EX (SP),HL, CPIR ...) and R800JR() / R800JUMP(). Not done yet : the ROM's and
the cartridge slots' extra cycles (all memory is taken to be the internal DRAM), for the
turbo R machine itself.


## What was done by 18th December 2026

- **Skeleton** : enterprise-plus's build system, platform layer (display, USB, keyboard,
  sound, storage), Z80 and debugger ; eloise6309's V9958. Builds for the PC (`make
  emulator` in source/apps/msx, giving build/msx) and for the board (`make compile`,
  `make upload`). Both build clean.
- **Z80** : the MSX's M1 wait state (+1 T-state each M1 cycle) ; the cycle count within a
  call is visible to I/O (for the VDP's HR flag).
- **V9958** : driven by the emulated timeline (a line at a time, 262 or 313 lines) instead of
  the real display's beam. HR from the position in the line.
- **Slots** : primary ($A8) and secondary ($FFFF) slots, 8K page pointers, ROM, RAM and the
  memory mapper ($FC-$FF).
- **PPI** : keyboard (UK layout, JIS layout for the Japanese machines), typing text,
  joysticks from the cursor keys and USB pads.
- **PSG** : tones, noise, envelope, joystick ports. Sound made a line at a time into a
  ring buffer (key click and cassette output mixed in).
- **RTC** : RP5C01, the PC's / board's clock, CMOS saved to cmos/<machine>.cmos.
- **MSX1 (HX-10)** boots to BASIC : the same as openMSX's screen, frame for frame. 50Hz
  (PAL), with a TMS9918 like palette (an MSX1 BIOS sets none).
- **MSX2 (NMS 8250)** boots to MSX BASIC 2.1, and from disk : the WD2793 with the Philips
  interface ($7FF8-$7FFF), 720K .dsk images (written back to the file). MSXdiag's disk boots
  to its title screen.
- **System ROMs built in** : the Makefile's ROMLIST (from downloads/systemroms, 6.5MB, all
  the machines') is included by scripts/romasm.py (.incbin), on the PC and the board. The
  board's application partition is 15MB (partitions.csv) ; an upload takes about 2.5
  minutes. MSX1 and MSX2 run on the board.
- **Cartridges** : plain ROMs up to 64K, placed by their header ; Konami, Konami SCC,
  ASCII 8K and ASCII 16K mappers (bank numbers to 4MB). The mapper comes from the file
  name ([ASCII8] etc.), then a short CRC-32 table of ROMs the guess gets wrong (Ys II so
  far), then a guess from the code's bank switching writes (ASCII 16K wins a tie with
  ASCII 8K). Run and checked by screenshot : Pong, XSpelunker, Transball, Westen, Triton,
  Go Penguin, Road Fighter, Knightmare, Hyper Sports 2, Gradius, Gradius 2, Metal Gear
  (translation, 160K), Space Manbow, Manbow 2, Fray (4MB), Ys II (2MB). TurboGuild says it
  needs a turbo R, as it should. The Lost Mines (BASIC cartridge) and this Aleste dump
  ("Fix Turbo R") hang on the HX-10 / NMS 8250 in openMSX too.
- **SCC** : Space Manbow's title music starts at the same time as openMSX's, with the same
  notes (strongest frequencies within 1Hz). **But it is too quiet** : the SCC alone is
  about 3.5 times quieter than openMSX's (rms 755 against 2640 over the first 5 seconds).
  Still to do : openMSX's PSG alone, to set the SCC to PSG balance.
- **-wav <file>** records the sound as made (16 bit mono). The samples are now made every
  line even when the output buffer is full (they were skipped when running flat out).
