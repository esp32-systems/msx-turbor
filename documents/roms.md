# ROMs

The MSX needs four : one for the MSX1, and three for the MSX2. None is in the repository, or built in.

## Where they go

**`/roms/msx/` on the SD card**, each as a file of its own, with the name it has below. Make the two directories, and put them there.

- If any is missing, or is the wrong size, the display lists it. It starts by itself when they are all there.
- Or send them from the PC to a board that is running, even one that is waiting for them : `python3 source/scripts/control.py roms`.
- **On the PC** the "SD card" is the `-storage` directory, so it is `roms/msx/` in that. If they aren't there, `build/roms/msx/`, beside the program, is looked in. That is where `getroms.py` puts them.

## What is needed

| File | Bytes | What it is | Its name in openMSX's ROMs | SHA-256 |
| --- | --- | --- | --- | --- |
| `msx1.rom` | 32768 | The MSX1 : a Toshiba HX-10's BIOS and BASIC | `hx-10_basic-bios1.rom` | `bbc474afbf3a0a9f8f3ed7ed59a86fa526c3a21487ffa211636c4082a9e61bd5` |
| `msx2.rom` | 32768 | The MSX2 : a Philips NMS 8250's BIOS and BASIC | `nms8250_basic-bios2.rom` | `4bc4ae85ca5f28246cd3e7b7e017d298ddd375603657f84ef2c7954bc2d9b919` |
| `msx2sub.rom` | 16384 | The MSX2's extended BIOS | `nms8250_msx2sub.rom` | `6c6f421a10c428d960b7ecc990f99af1c638147f747bddca7b0bf0e2ab738300` |
| `msx2disk.rom` | 16384 | The MSX2's disk BASIC | `nms8250_disk.rom` | `26cf5bbdde918cafb4605267dc415528424ed5b5dcd028076bf72157ed5c37cb` |

## Getting them

- **From your own machines.**
- No place was found that is known to be allowed to give them away.

If you have them under other names, or in a zip file, this finds them by their SHA-256, and puts them in `build/roms/msx` with the right ones :

```
python3 source/scripts/getroms.py <directory or .zip>
```

## May they be published?

No. They are Microsoft's and ASCII's, Toshiba's and Philips'. That goes for games as well. None has been in this repository.
