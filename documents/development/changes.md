# Changes

Newest first.

## 1st January 2027 : version 1.7

- **Ctrl-F11 opens the menu**, and closes it. It was Print Screen, which Windows and Linux use for a picture of the screen. Print Screen is now an ordinary key.
- **The Windows and Linux downloads have `control.py`**, which works the emulator from a script or the command line. It needs Python 3. `control.md` has its commands.
- `install.md` explains the launcher, which keeps several emulators on the board.

## 1st January 2027 : version 1.6

- **On the SD card, everything but the ROMs is in `/software/msx-turbor`**, which was `/msx-turbor`. Move yours, or it won't find them. That is the games, the disks, and the settings. The ROMs stay in `/systems/roms/msx-turbor`.
- **The function keys are the computer's own again** : of those that controlled the emulator only Ctrl-F12 (turbo) is left, and the rest is in the menu (Print Screen).
- **On the PC, a file is started by its name by itself**, as the last thing on the line. `-start` is for one on the storage. `usage.md` has them.
- The parts that the emulators have in common are in one place, https://github.com/esp32-systems/components, as `source/shared`. Nothing is different to use. A `git clone` needs `--recurse-submodules`, or the first `make` fetches it.

## 29th December 2026 : version 1.5

- **A quick tap of Scroll Lock always stops it for the debugger**, and quick taps of the debugger's own keys work too. One that was let go before the debugger looked was missed.

## 29th December 2026 : version 1.4

- **On the SD card, the ROMs go in `/systems/roms/msx-turbor`**, which were in `/roms/msx`. **Everything else is in `/msx-turbor`**, which was `/msx`. Move yours, or it won't find them.
- **The lists of files show everything.** What can't be used here is grey, after the rest.
- **Space Manbow's pictures are right** : short dashes were missing from them, and there was rubbish over its title. The video chip's line flag (FH, in status register 1) was kept when line interrupts are off, and it should only be there at the end of that line. Other programs that look at it may be better too.
- **The menu opens on the board.** It was too tall for the display, and that stopped it.
- **The menu's lists start in `/msx-turbor`**, if it is there and nothing has been chosen yet, and not at the top of the card.
- **The MSX1's video chip is more like its TMS9929A** : writing a register moves its memory address too, and in screen 2 register 3 masks the patterns as well as the colours. The MSX2 and later aren't changed, as their chips do neither.
- **The RS-232 can have a modem**, that dials hosts by their names on the network, for bulletin boards : `ATDT host:port`. Choose it with "The RS-232 has" in the menu, or `-modem`. It is off until then. `documents/usage.md` has its commands.
- **Super Boy III works**, on every machine. It fills the video memory with a mix of mode bits that has no screen of its own, and the address then went out of the first 16K.

## 28th December 2026 : version 1.3

- **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift, on a board that has the launcher.
- **`control.py cores`** says how fast a 50Hz machine is beside a real one. It thought that all of them were 60Hz.
- **The debugger's keys are the same in every one of these emulators.** Up and Down move its memory, and Escape runs it. They are all in `documents/usage.md`.
- **The debugger's cycles are those since the frame began**, in decimal.
- **The debugger's names are green and its values cyan**, in columns.

## 27th December 2026 : version 1.2

- **`control.py` is the same in every one of these emulators.** What is only for this one is in `machine.py`, beside it. All the commands are in `documents/control.md`. Some have changed : `run` takes its frames in decimal. It can `try` a file from the PC, and `shot` takes PNG or PPM.
- **The MSX2+**, a Panasonic FS-A1WX, **and the turbo R**, a Panasonic FS-A1ST. Each has all of the real one's parts : the YJK pictures and scrolling, MSX-MUSIC, kanji, the turbo R's two processors, PCM and MSX-DOS 2, and the Panasonics' own programs. They need more ROMs (`../roms.md`). Only those of the machine that is chosen are asked for.
- **The R800 keeps up on the board.** It is about twice as quick as it was there, so a busy program with it now takes about half of the processor, when it was too much for it.
- **Tapes** : `.cas` and `.wav`, loaded quickly or as a real one is. A program's own loader is quick as well. BASIC can save.
- **Every common kind of cartridge**, with battery memory in a file. The FM-PAC, Konami's sound cartridge and MSX-DOS 2 as well.
- **The RS-232**, on the UEXT connector, or a TCP port on the PC.
- **More memory** can be chosen, up to 4096K, or 2048K on a turbo R.
- **More programs run** : disks whose games use the disk controller at $BFF8 (Elite, Arkanoid), 32K cartridges that start at $0000, small ones with banks, and MSX1 programs that write to registers that only the later video chips have.
- **The SCC is as loud as it should be**, beside the PSG. It was much too quiet.
- **Tests of its own**, `source/tests/msx/run.py`, which GitHub runs.

## 26th December 2026 : version 1.1

- **The board's green LED flashes while something loads.**
- **The menu doesn't flash** as the selection moves : only the rows that changed are drawn.
- **In a list of files, a letter goes to the first name that starts with it**, and again to the next.

## 25th December 2026 : version 1.0

- **Version 1.0 is released.**

## 25th December 2026 : the reference design

It now follows `common/reference.md`. No program's picture, memory or sound changed (`../validation.md`).

- **It is in a repository**, which it wasn't. The first commit is as it was on 18th December.
- **The ROMs are files**, in `/roms/msx` on the SD card, and no longer built in (`../roms.md`). Only the four that are used are asked for.
- **Layout** : `source/msx` is the application, `source/components` the library, and `disks/` the PC's storage. The V9958's and R800's tests are in `source/tests`.
- **The shared parts** (common, display, USB, HID, keyboard, sound, storage, ROMs, network, the build and the runtime) are the X16's, and the debugger the Aquarius+'s.
- **The Z80 is still its own**, as the R800 is made from the same code.
- **There is a menu**, on Print Screen or F12. The machine, processor and speed are kept in `msx.cfg`.
- **The debugger** is on Scroll Lock, which was F10, and works with the R800 as well.
- **The R800 is a choice.** On the board it was always used, and a sprite test was typed in, both for testing. The board now starts as the PC does.
- **Options** : `-speed`, `-load`, `-dump`, `-r800` and `-control` are new. `-flatout` is now `-speed 0`, `-typedelay` is `-typeat`, and `-roms` has gone. `-screenshot` is a PPM file, not a BMP, and doesn't need `-frames`.
- **`control.py`** is new.
- **Speed** : a frame that is late is run but not drawn.
- **Put right** : the MSX2's own settings (its CMOS) were never saved. Changing machine lost memory each time.
