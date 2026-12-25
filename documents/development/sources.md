# Sources

No code was copied from another emulator.

| Source | Used for |
| --- | --- |
| openMSX | The reference for behaviour, and what the tests compare with. Its machine descriptions (slots, ROMs) as facts |
| Zilog's Z80 CPU User Manual, and "The Undocumented Z80 Documented", by Sean Young | The Z80 |
| Yamaha's V9938 and V9958 manuals | The video |
| The MSX Technical Data Book, and the MSX2 Technical Handbook | The BIOS, slots and ports |

## The framework

| Source | Used for |
| --- | --- |
| commander-x16, `2750120` (the owner's) | common, display, usb, hid, keyboard, sound, storage, roms, network, the build and the runtime |
| aquarius-plus, `9bd64d0` (the owner's) | The debugger ; the menu, settings and much of `control` and `control.py`, by way of the Enterprise |
| enterprise-plus (the owner's) | The Z80, before the R800 was added, and the disk controller |
| eloise6309 (the owner's) | The V9958 |

## The licence, and what may be published

- **MIT** (`LICENSE`), with the parts by others in `NOTICE`.
- **No ROM or game is in the repository, or its history.** `downloads/`, which has openMSX's system ROMs, is ignored.
