# Limits

What isn't emulated, or isn't exactly.

## Not done yet

- **The MSX2+ and turbo R machines.** The turbo R's processor, the R800, is there, but only in the MSX1 and MSX2.
- **Tapes.** The cassette's output can be heard, but nothing can be loaded or saved.
- **MSX-MUSIC**, the RS-232 and modem, and kanji. `development/plans.md` has them all.

## The machine

- **It runs a line at a time.** The processor runs a line's worth of T-states, then the other parts catch up. A change to the video part of the way along a line shows on all of it.
- **The video is always a V9958**, on the MSX1 as well, with colours like a TMS9918's. An MSX1 program that relies on the older chip's faults can look different.
- **When it is late**, it doesn't draw every frame. The sprites' flags are still worked out on those, so collisions aren't missed.
- **The MSX1 has no disk drives.**
- **SCC sound is too quiet** beside the PSG's, by about 3.5 times (measured against openMSX).

## The processors

- **The Z80** has all its instructions and flags, and the MSX's extra wait on each opcode.
- **The R800** takes the same time as openMSX's for every instruction, but all memory is taken to be its fast internal kind.
- **The R800 is too fast for the board** : with it, a busy BASIC program ran about 15% slow there (18th December 2026).
