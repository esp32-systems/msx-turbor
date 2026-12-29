# control.py

`source/scripts/control.py` controls the emulator from a PC, while it runs. It is the same for all of these emulators. What is only for this one is in `machine.py`, beside it.

- **The board** is controlled through its USB-C port, the one that it is programmed by. It needs pyserial (`pip install pyserial`). `--port` is for a port that isn't /dev/ttyACM0. The board's log is off while it talks.
- **The PC version** has to have been started with `-control`. Then use `-r`, or `--port tcp:localhost:<port>` for another port.

```
python3 source/scripts/control.py <command> ...         the board
python3 source/scripts/control.py -r <command> ...      the PC version
```

`-h` lists the commands. `-t <seconds>` is how long `run` waits, and `-v` shows what is sent.

Numbers are in hex (`$` or `0x` may go before them, `#` for decimal), but counts of frames and seconds are in decimal.

## Files

| Command | What it does |
| --- | --- |
| `ls [dir]` | list the storage (SD card) |
| `get <file> [local]` | copy a file from the storage |
| `put <local> ... [file\|dir/]` | copy a file to the storage, or several into a directory |
| `rm <file> ...` | delete files, or empty directories |
| `mv <old> <new>` | rename a file |
| `mkdir <dir>` | make a directory |
| `roms [local dir]` | put the ROMs in /systems/roms/msx-turbor (from build/roms/msx-turbor) |

## Disks, tapes and cartridges

| Command | What it does |
| --- | --- |
| `cart [a \| b] [name \| -]` | what is in the two cartridge slots, or change it, and restart |
| `disk [drive] [name \| -]` | what is in the drives (a b), or change it |
| `eject [drive]` | take a disk out |
| `tape [name \| -]` | what tape is in and where it is, or change it |
| `rewind` | the tape |

## The machine

| Command | What it does |
| --- | --- |
| `reset [cold]` | reset the MSX ; cold clears the memory |
| `pause` | stop it |
| `resume` | and let it go on |
| `run <frames>` | run that many frames (in decimal), then pause |
| `status` | paused or not, and the frame count |
| `speed [n]` | show or set the speed : 1-16 times, 0 flat out |
| `bench [seconds]` | run flat out for a time (default 10) : its speed |
| `cores [seconds] [speed]` | what each core is doing (default : 10 seconds, real speed) |
| `machine [msx1\|msx2\|msx2+\|turbor\|turbor-z80] [r800]` | show the machine, or change it, and reset. A turbo R has both processors |
| `sound` | what was played in the last 10ms |

## Memory and registers

| Command | What it does |
| --- | --- |
| `peek <address> [count]` | show memory, as the CPU sees it |
| `poke <address> <byte> ...` | change memory |
| `pages` | the slot in each of the processor's pages |
| `regs [reg=value ...]` | show the registers, or change them (AF BC DE HL IX IY SP PC AF' BC' DE' HL' I R IM IFF) |
| `load <local> [address] [go]` | put a program from the PC in memory, and start it there |

## Keys and joysticks

| Command | What it does |
| --- | --- |
| `key <keys> ...` | press keys, one after another. Those joined with + go together (ctrl+shift+a) ; scroll is the debugger's |
| `type <text>` | type it ; \n is RETURN |
| `joy [player] <moves> ...` | move a joystick : up down left right fire b, one after another. Those joined with + go together (left+fire), and left:20 holds it for 20 frames, left:0 until the next |

## The picture

| Command | What it does |
| --- | --- |
| `shot [local]` | save the display, as a PNG file (default shot.png), or a .ppm |
| `menu` | the emulator's menu, as text |

Old words that still work : `carta` (cart a), `cartb` (cart b), `cartridge` (cart), `diska` (disk a), `diskb` (disk b), `in` (disk).

A script can use it too : `import control`, `link = control.Link("tcp:localhost:6565")`, then `control.Run(link,[ "type","hello\n" ])`.
