# Limits

What isn't emulated, or isn't exactly.

## The machine

- **It runs a line at a time.** The processor runs a line's worth of T-states, then the other parts catch up. A change to the video part of the way along a line shows on all of it.
- **The video is always a V9958**, on the MSX1 as well, with colours like a TMS9918's, and its registers, address and masks. An MSX1 program that relies on the older chip's faults can look different.
- **When it is late**, it doesn't draw every frame. The sprites' flags are still worked out on those, so collisions aren't missed.
- **On the board a turbo R can be a little late** for a few seconds. Fray's opening was at 0.93 to 0.95 of its speed for about 3 seconds. Everything else that was measured kept to full speed.
- **The MSX1 has no disk drives.**
- **Disks** are only plain `.dsk` images, so programs with a protected disk don't run. Disks can't be formatted.
- **A turbo R has 2048K at most**, as its own system doesn't start with 4096K here.
- **A few programs don't run** : `validation.md` has those that are known.
- **A turbo R's microphone** hears nothing. What its programs play (PCM) is heard.

## The processors

- **The Z80** has all its instructions and flags, and the MSX's extra wait on each opcode.
- **The R800** takes the same time as openMSX's for every instruction. Its waits for ROM, for the cartridges and for the video chip are there too.

## Tapes

- **Files are `.cas` or `.wav`.** Not `.tsx`.
- **Saving is only by the BIOS's routines**, and only into a `.cas`. A program that makes the sound itself is heard, but not saved.
- **A `.cas` has only the bytes**, so a program with its own loader needs its tape as a `.wav`.

## Sound

- **The YM2413 (MSX-MUSIC)** is made from what is known of it, with its built in instruments. Its loudness and tone are within about 1dB of openMSX's, for those that were measured.
- **The MSX-AUDIO (Y8950) and MoonSound** aren't there.

## The serial port

- **It has no control lines** (DTR, RTS, CTS and DSR) : the connector has only the two data wires. The program is told that the other end is always ready.
- **Bytes go and come at one speed**, the one that it sends at.
- **The modem only dials.** It doesn't answer calls, dropping DTR doesn't hang up, and it connects as fast as the MSX can take it, whatever speed is asked for.
