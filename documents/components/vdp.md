# VDP

`source/components/vdp`

The V9958 : every screen mode of the MSX1 to MSX2+, its sprites and its commands. It doesn't know about the display : it makes lines of pixels.

## Usage

```c
VDPInitialise();
VDPSetLineClock(function);          // How far through the line it is, for HR and the commands
VDPWritePort(port,value); VDPReadPort(port);        // Ports 0-3
VDPStartFrame(); VDPBeamLine(line);                 // As each line of the frame starts
bool irq = VDPInterrupt();
VDPSpriteStatus(line);              // The sprites' flags for a line, whether or not it is drawn
VDPSnapshot(copy);                  // Then, perhaps on another core :
VDPRenderFrom(copy); int n = VDPRenderLine(line,pixels);
```

`include/vdp_module.h` says what each returns.

## Files

| File in `src/` | |
| --- | --- |
| `vdp_ports.c` | Ports, registers, status and palette |
| `vdp_display.c` | Lines, for each mode, and sprites |
| `vdp_commands.c` | The command engine |

`source/tests/vdp` compares it with openMSX's.
