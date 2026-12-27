# MSX

`source/components/msx`

The machine : memory, slots, ports, the chips but for the video, the media, and running at the right speed.

## Usage

```c
MSXInitialise();                    // Before anything else
MSXSetModel(MSX_MSX2);              // Change the machine, and reset
MSXSetR800(on);                     // The R800 or the Z80, and reset
MSXInsertCartridge(slot,name);      // Slot 0 or 1. NULL for none. It resets
MSXInsertDisk(drive,name);          // Drive 0 or 1. NULL for none
bool ran = MSXUpdate();             // Call it all the time : it runs a frame when one is due
MSXTypeText("run\n");
```

## Details

- **Slots** : memory is 8 pages of 8K. Each device gives pointers to read and write a page, or functions if it has registers there. `MSXRemap()` works out the pointers when anything changes.
- **A frame** is 262 lines, or 313 for PAL, of 228 T-states (456 for the R800).
- **The Z80 and R800** : `Z80ExecuteInstructions()` runs whichever is chosen, so the debugger works with both. A turbo R's have their own registers each.
- **On the board** core 0 runs the machine, and core 1 draws the lines from copies of the video's state. The chosen machine's ROMs are copied to internal RAM, if there is room.

## Files

| File in `src/` | |
| --- | --- |
| `msx_machine.c` | Memory, the processor, a frame, setting up |
| `msx_machines.c` | What is in each machine's slots |
| `msx_run.c` | Frames at the right speed, pausing |
| `msx_slots.c` | Slots, plain ROM and RAM, the memory mapper, ports |
| `msx_r800.c` | The R800's timing |
| `msx_video.c` | Lines to the display |
| `msx_ppi.c` | The 8255, keyboard, typing and joysticks |
| `msx_psg.c`, `msx_scc.c`, `msx_sound.c` | The sound chips, and mixing them |
| `msx_rtc.c` | The clock and its settings |
| `msx_fm.c` | MSX-MUSIC |
| `msx_panasonic.c`, `msx_turbor.c`, `msx_kanji.c` | The Panasonics' own parts, the turbo R's, and the kanji ROM |
| `msx_cart.c`, `msx_tape.c`, `msx_files.c`, `msx_roms.c` | Cartridges, tapes, files and the system ROMs |
| `msx_disk.c`, `msx_wd2793.c`, `msx_tc8566.c` | Disks, and the Philips and Panasonic controllers |
| `msx_rs232.c` | The serial port |
