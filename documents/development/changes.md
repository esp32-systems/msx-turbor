# Changes

Newest first.

## 26th December 2026 : since version 1.0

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
