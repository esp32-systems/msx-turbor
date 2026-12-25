# Using the MSX emulator

This emulates an MSX1 (a Toshiba HX-10) and an MSX2 (a Philips NMS 8250 with 128K and disk drives). The MSX2+ and turbo R are planned. It runs on the Olimex ESP32-P4-PC board, and on a PC with Linux or Windows.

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
| `-machine <m>` | `msx1` or `msx2`. Without it, the last one the menu chose, and at first an MSX1 |
| `-r800` | Use the turbo R's processor, the R800, instead of the Z80 |
| `-load <file>` | Put in a cartridge or a disk, as its extension says |
| `-cart <file>`, `-cartb <file>` | Put a cartridge in slot A, or B |
| `-disk <image>`, `-diskb <image>` | Put a disk in drive A:, or B: (the MSX2) |
| `-speed <n>` | Run at n times the speed, 1 to 16. 0 or `max` is as fast as it will go |
| `-type <text>` | Type this. `\n` is RETURN |
| `-typeat <n>` | Start typing at frame n. It is 300 unless given, and an MSX2 needs 700 |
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
| Print Screen, or F12 | The menu |
| Scroll Lock | The debugger : stop, and run again |
| Ctrl-F12 | Turbo : as fast as it will go, and back to normal |
| Ctrl-Escape | Reset, clearing the memory |

The MSX's keys are where they are on a UK MSX, so on some PC keyboards a few symbols are on other keys.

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

Print Screen opens it over the display, and the MSX stops until it is closed. Up and Down choose, Left and Right change, Return does it, and Print Screen or Escape closes it. In a list of files Page Up and Page Down move faster, and Escape goes back.

| Item | |
| --- | --- |
| Reset | The memory is kept |
| Reset, clearing the memory | As if it had been turned off and on |
| Cartridge A, Cartridge B | Choose a `.rom` file, or none. The machine is reset |
| Disk A:, Disk B: | Choose a `.dsk` file, or none. They are for the MSX2 |
| Machine | MSX1 or MSX2. It is reset |
| Processor | Z80 or R800. It is reset |
| Speed | Normal, 2, 4 or 8 times, or Turbo |

The machine, processor and speed are kept, in `msx.cfg` (on the SD card, in `/msx`). The MSX2's own settings, that BASIC's `SET` commands change, are kept beside it in `nms8250.cmos`.

## Cartridges and disks

- **Cartridges** can be plain ROMs up to 64K, or use the Konami, Konami SCC, ASCII 8K or ASCII 16K banking. Which one is worked out from the file. If it is wrong, put `[Konami]`, `[KonamiSCC]`, `[ASCII8]` or `[ASCII16]` in its name.
- **Disks** are `.dsk` images, 720K or 360K. What is written goes into the file straight away.
- There are no tapes yet.

## The debugger

Scroll Lock stops the processor and shows the debugger : the code around PC, the registers, memory, the slot in each 16K page, and the line of the display.

| Key | |
| --- | --- |
| F5, Scroll Lock | Run (until Scroll Lock or a breakpoint) |
| F7 | Step one instruction |
| F8 | Step over |
| F9 | Set a breakpoint at the code address |
| F2 | Code address back to PC |
| F1 | Reset |
| 0-9, A-F | Type a code address ; with SHIFT or CTRL, the memory address |
| TAB (held) | Show the MSX's display |

## Controlling it from the PC

`source/scripts/control.py` controls the emulator, on the board over its USB-C cable or on the PC (`-r`, with the emulator started with `-control`). Run it alone for all the commands.

| Command | |
| --- | --- |
| `ls`, `get`, `put`, `rm`, `mv`, `mkdir` | Files on the SD card |
| `roms` | Put the ROMs on the SD card |
| `cart`, `cartb`, `disk`, `diskb`, `in` | Put files in, and show what is in |
| `machine [msx1\|msx2] [r800]` | Show the machine, or change it |
| `type <text>`, `key <keys>`, `joy <player> <buttons>` | Type, press keys, or hold a joystick |
| `menu`, `shot [file]` | What the menu shows ; save the display, as a PNG file |
| `reset`, `pause`, `resume`, `run <frames>`, `speed [n]` | |
| `regs`, `peek`, `poke`, `pages` | The registers, memory, and which slots are seen |
| `bench`, `cores` | How fast it goes, and what each core is doing |

```
python3 source/scripts/control.py put game.rom games/
python3 source/scripts/control.py cart /games/game.rom
python3 source/scripts/control.py type 'print 6*7\n'
```
