# Sources

No code was copied from another emulator.

| Source | Used for |
| --- | --- |
| openMSX | The reference for behaviour, and what the tests compare with. Its machine descriptions (slots, ROMs) as facts |
| Zilog's Z80 CPU User Manual, and "The Undocumented Z80 Documented", by Sean Young | The Z80 |
| Yamaha's V9938 and V9958 manuals | The video |
| Yamaha's YM2413 application manual, and what has been published of its built in instruments | MSX-MUSIC, written for this |
| ASCII's R800 manual, and the turbo R's part of the MSX Datapack | The R800, S1990, timer and PCM |
| NEC's uPD765 data sheet | The Panasonics' disk controller, a TC8566AF |
| Intel's 8251 and 8253 data sheets | The RS-232 |
| openMSX's list of software | Which kind of cartridge about 180 ROMs are, that the guess gets wrong or can't know, as facts : checked by running them |
| The MSX Technical Data Book, and the MSX2 Technical Handbook | The BIOS, slots and ports |

## The framework

| Source | Used for |
| --- | --- |
| commander-x16, `2750120` (the owner's) | common, display, usb, hid, keyboard, sound, storage, roms, network, the build and the runtime |
| aquarius-plus, `9bd64d0` (the owner's) | How the Z80 keeps its registers and reads its code, which made it and the R800 quicker ; the debugger ; the menu, settings and much of `control` and `control.py`, by way of the Enterprise |
| enterprise-plus (the owner's) | The Z80, before the R800 was added, and the disk controller |
| eloise6309 (the owner's) | The V9958 |

## The licence, and what may be published

- **MIT** (`LICENSE`), with the parts by others in `NOTICE`.
- **No ROM or game is in the repository, or its history.** `downloads/`, which has openMSX's system ROMs, is ignored.
