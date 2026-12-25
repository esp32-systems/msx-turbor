# msx-turbor

### MSX emulation on the ESP32-P4-PC board

This is an emulator for the MSX home computers. It has an MSX1 (a Toshiba HX-10) and an MSX2 (a Philips NMS 8250), and is meant to go on to the MSX2+ and the turbo R. It runs on the Olimex ESP32-P4-PC (HDMI, USB keyboard and gamepads, SD card) and, with the same code, on a PC. Its ROMs aren't here : `documents/roms.md` says which they are, and where they go. `documents/limits.md` says how close it is to the real machines.

| | |
| :-: | --- |
| **Cartridges** | Two slots. Plain ROMs, and the Konami, Konami SCC, ASCII 8K and ASCII 16K kinds, with the SCC's sound. |
| **Disks** | Two drives on the MSX2, with 720K and 360K images. Whatever is written goes into the file straight away. |
| **The video** | A V9958, with every mode up to the MSX2+'s. |
| **The menu (Print Screen)** | Cartridges, disks, which machine, the processor (Z80 or R800) and the speed. |
| **The debugger (Scroll Lock)** | The registers, code disassembled, the slots and memory. Step, step over, run to a breakpoint, reset. |

```
make -C source/msx run         on the PC
make -C source/msx upload      on the board
```

## Documents

| In `documents/` | |
| --- | --- |
| `install.md` | Putting a ready made version on the board, or on Windows |
| `roms.md` | The ROMs it needs, and where they go |
| `usage.md` | How to build it and use it, the options, cartridges and disks, the keys, and `control.py` |
| `limits.md` | What isn't emulated, or isn't exactly |
| `enhancements.md` | What it has that a real one doesn't |
| `validation.md` | Programs that were tried |
| `todo.md` | What is left to do |
| `components/` | A page for each part |
| `development/` | For working on it. Start with `aistatus.md` |

It is under the MIT licence (`LICENSE`), with some parts by others (`NOTICE`).
