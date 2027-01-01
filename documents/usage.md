# Using the MSX emulator

This emulates an MSX1 (a Toshiba HX-10), an MSX2 (a Philips NMS 8250), an MSX2+ (a Panasonic FS-A1WX) and a turbo R (a Panasonic FS-A1ST). It runs on the Olimex ESP32-P4-PC board, and on a PC with Linux or Windows.

`install.md` has how to install a ready made version. `roms.md` has the ROMs it needs.

## Building it

For the PC it needs CMake, a C compiler, SDL3 and libcurl. For the board it needs PlatformIO.

```
make -C source/msx run          build it for the PC, and run it with disks/ as its storage
make -C source/msx emulator     only build it : build/msx
make -C source/msx upload       build it for the board, and send it over USB-C
make -C source/msx compile      only build that
```

Options go after `ARGS=`, in quotes : `make -C source/msx run ARGS="-machine msx2"`.

## Options

| Option | Does |
| --- | --- |
| `<file>` | Start this file, from anywhere on the PC. It can be before or after the options |
| `-start <file>` | Start one that is on the storage |
| `-machine <m>` | `msx1`, `msx2`, `msx2+`, `turbor`, or `turbor-z80`, a turbo R that starts with its Z80. Without it, the last one the menu chose, and at first an MSX1 |
| `-r800` | Use the turbo R's processor, the R800, instead of the Z80. A turbo R has both |
| `-memory <K>` | More memory than the machine had : 128 to 4096 (a turbo R stops at 2048). Not the MSX1 |
| `-firmware` | Start the Panasonic's own programs (a word processor, and so on), not BASIC. Only the MSX2+ and turbo R |
| `-load <file>` | Put in a cartridge, a disk or a tape, as its extension says |
| `-cart <file>`, `-cartb <file>` | Put a cartridge in slot A, or B. `fmpac`, `scc+` and `rs232` are ones it has : see below |
| `-disk <image>`, `-diskb <image>` | Put a disk in drive A:, or B: (not the MSX1) |
| `-tape <file>` | Put in a tape, `.cas` or `.wav` |
| `-realtape` | Tapes load as slowly as real ones |
| `-uart` | The RS-232 is TCP port 6511 on this PC |
| `-modem` | The RS-232 has a modem, that dials hosts on the network |
| `-speed <n>` | Run at n times the speed, 1 to 16. 0 or `max` is as fast as it will go |
| `-type <text>` | Type this. `\n` is RETURN |
| `-typeat <n>` | Start typing at frame n. It is 300 unless given, and the others need 700 |
| `-frames <n>` | Close after n frames (a 60th or 50th of a second each) |
| `-screenshot <file>` | Save the display, as a PPM file, when it closes |
| `-dump <file>` | Save the 64K that the processor sees, when it closes |
| `-wav <file>` | Record the sound |
| `-control [port]` | Listen for `control.py` on TCP port 6565, or another |
| `-debug` | Start in the debugger, stopped |
| `-headless` | No window or sound |
| `-storage <dir>` | The storage directory, instead of the current one |

`build/msx --help` lists them all.

```
build/msx -storage disks -machine msx2 -disk games/disk1.dsk
build/msx -headless -type 'print 6*7\n' -frames 500 -screenshot out.ppm
```

## Keys

| Key | Does |
| --- | --- |
| Ctrl-F11 | The menu |
| Scroll Lock | The debugger : stop, and run again |
| Ctrl-F12 | Turbo : as fast as it will go, and back to normal |
| Ctrl-Escape | Reset, clearing the memory |

The MSX1's and MSX2's keys are where they are on a UK MSX, and the MSX2+'s and turbo R's as on a Japanese one, so on some PC keyboards a few symbols are on other keys.

| PC key | MSX key |
| --- | --- |
| F1 to F5 | F1 to F5 |
| F6 | SELECT |
| F7, Pause or End | STOP (with Ctrl, it stops a BASIC program) |
| Left Alt, Right Alt | GRAPH, CODE |
| Home, Insert, Delete, Caps Lock | The same |
| Cursor keys, and Right Ctrl | The same, and also joystick 1 and its button |
| Right Windows key | Joystick 1's other button |

USB gamepads 1 and 2 are joysticks 1 and 2.

## The menu

Ctrl-F11 opens it over the display, and the MSX stops until it is closed. Up and Down choose, Left and Right change, Return does it, and Ctrl-F11 or Escape closes it. In a list of files Page Up and Page Down move faster, and Escape goes back. What can't be used here is grey, after the rest.

| Item | |
| --- | --- |
| Reset | The memory is kept |
| Reset, clearing the memory | As if it had been turned off and on |
| Cartridge A, Cartridge B | Choose a `.rom` file, one of those that aren't files (below), or none. The machine is reset |
| Disk A:, Disk B: | Choose a `.dsk` file, or none. The MSX1 has no drives |
| Tape | Choose a `.cas` or `.wav` file, or none |
| Rewind the tape | It shows how far through it is |
| Tapes load | Quickly, or at real speed |
| Machine | MSX1, MSX2, MSX2+, turbo R, or turbo R as a Z80. It is reset. Those whose ROMs aren't there are missed |
| Processor | Z80 or R800. It is reset. A turbo R has both |
| Memory | As the machine had, or 512K, 1024K or 4096K. It is reset |
| Firmware | On starts the Panasonic's own programs, on the MSX2+ and turbo R. It is reset |
| Speed | Normal, 2, 4 or 8 times, or Turbo |

The machine, processor, memory, firmware, how tapes load and the speed are kept, in `msx.cfg` (on the SD card, in `/software/msx-turbor`). Each machine's own settings, that BASIC's `SET` commands change, are kept beside it in a `.cmos` file, and the Panasonics' battery memory in a `.sram` file.

## Cartridges

They can be plain ROMs up to 64K, or bigger ones that switch banks. Which kind one is comes from the file. If a game doesn't start, that may have been worked out wrongly : put one of these in its name.

| In the name | |
| --- | --- |
| `[Plain]` | No banks |
| `[Konami]`, `[KonamiSCC]` | Konami's, without and with their sound chip |
| `[ASCII8]`, `[ASCII16]` | The commonest, with 8K or 16K banks |
| `[ASCII8SRAM2]`, `[ASCII8SRAM8]`, `[ASCII16SRAM2]`, `[ASCII16SRAM8]`, `[Koei]`, `[Wizardry]`, `[GameMaster2]`, `[HALNote]` | With battery memory, to save games in |
| `[RType]`, `[CrossBlaim]`, `[HarryFox]`, `[SuperLodeRunner]`, `[Majutsushi]`, `[Synthesizer]` | One game's own |
| `[Any16]`, `[Any8]` | Copies of games that were changed, with 16K or 8K banks |
| `[DOS2]`, `[FMPAC]`, `[RS232]` | MSX-DOS 2, the FM-PAC, and a serial port |

**Battery memory** is kept in a file with the cartridge's name and `.sram`, in `/software/msx-turbor` on the SD card.

At the top of the list of cartridges are some that aren't files there :

- **FM-PAC** : MSX-MUSIC for an MSX1 or MSX2, and battery memory. It needs `fmpac.rom` (`roms.md`).
- **Konami's sound cartridge** : more channels, and 128K of memory. Konami's Snatcher and SD Snatcher want it, with their disk in the drive.
- **RS-232** : a serial port. It needs `rs232.rom`.

## Disks

- **Disks** are `.dsk` images, 720K or 360K. What is written goes into the file straight away.
- A turbo R has MSX-DOS 2 in it. The others can have it as a cartridge.

## Tapes

Put one in, with the menu or `-tape`, then type what its label says. It is one of these :

```
RUN"CAS:"
BLOAD"CAS:",R
CLOAD           then RUN
```

- **They load quickly.** Most take a second or so. A program that has its own way of loading runs the MSX flat out until it has finished. "Tapes load" in the menu makes them take as long as real ones, with their sound.
- **`.wav` recordings** can be 8 or 16 bit, at any rate. They are made into about a tenth of their size as they are read, so a long one takes some seconds on the board.
- **Saving** (`CSAVE`, `SAVE"CAS:"`, `BSAVE"CAS:"`) puts it at the end of the `.cas` file that is in. With no tape in, it makes `saved.cas`. Rewind it to load it.
- **To load the next part** of a tape, carry on. To go back, rewind it.
- **A turbo R has no tapes**, as the real one hadn't.

## The RS-232

Choose the RS-232 cartridge. It is the UEXT connector on the board : pin 3 sends, pin 4 receives and pin 2 is ground, at 3.3V. **A real RS-232 port needs a converter (a MAX3232 or similar), or it can damage the board.** On the PC it is TCP port 6511, if it was started with `-uart`.

```
_COMINI("0:8N1XHNNN",9600,9600)         9600 baud
_COMTERM                                a terminal
OPEN "COM:" FOR OUTPUT AS #1            or in a program
```

### The modem

"The RS-232 has" in the menu changes the connector for a modem, as those made for old computers that use WiFi. The board needs its network cable. In `_COMTERM`, or a terminal program :

| Type | |
| --- | --- |
| `ATDT host:port` | Dial : `ATDT bbs.example.org:6400`. The port is 23 if there isn't one |
| `ATDL` | Dial the last one again |
| `+++` | Back to commands, with a second of nothing before and after it |
| `ATO` | Go on with the call |
| `ATH` | Hang up |
| `ATE0`, `ATV0`, `ATQ1` | No echo, results as numbers, or none |
| `ATS2=n`, `ATS12=n` | The character of `+++`, and the pause (in 50ths of a second) |
| `ATNET0`, `ATNET1`, `ATNET2` | Telnet's own commands are never taken out of what comes, always are, or are for port 23 (the usual) |
| `ATZ` | As it was at the start |

For a program that sends files with port 23, `ATNET0` may be needed. Nothing is kept when the emulator closes. The connection isn't encrypted.


## The debugger

Scroll Lock stops the processor and shows the debugger : the code around PC, the registers, memory, the slot in each 16K page, and the line of the display.

| Key | |
| --- | --- |
| F5, Escape, Scroll Lock | Run (until Scroll Lock or a breakpoint) |
| F7 | Step one instruction |
| F8 | Step over |
| F9 | Set a breakpoint at the code address |
| F2 | Code address back to PC |
| F1 | Reset |
| 0-9, A-F | Type a code address ; with SHIFT or CTRL, the memory address |
| Up, Down | The memory, a screenful back or on |
| TAB (held) | Show the MSX's display |

## Controlling it from the PC

`source/scripts/control.py` controls the emulator from a PC while it runs : the board, over its USB-C cable, or with `-r` the PC version, if that was started with `-control`. In the Windows and Linux downloads it is beside the emulator, as `control.py`, and needs Python 3. It copies files, starts programs, presses keys, takes pictures, reads and changes memory, and measures the speed. [control.md](control.md) has all its commands, as `-h` does.

```
control.py try game.rom         copy a cartridge to the SD card, and start it
control.py type 'print 6*7\n'   type
control.py shot                 save the display, as shot.png
```

## The launcher

On a board with the launcher, which keeps several systems in its flash, **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift. The machine is stopped at once, as when the board is reset. Without the launcher it does nothing.
