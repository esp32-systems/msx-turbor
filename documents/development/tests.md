# Tests

| Test | |
| --- | --- |
| `python3 source/tests/msx/run.py` | The processors, memory, video, sound, cartridges, tapes, keys, RS-232 and modem, with ROMs of its own, then each machine's BASIC if its ROMs are there. Half a minute. GitHub runs it too |
| `make -C source/tests/vdp` | The V9958 against openMSX, 945 tests. 20 to 30 minutes, as openMSX runs at the real speed |
| `source/tests/r800/run.sh` | The R800's timing against openMSX's turbo R, 878 tests. A few minutes |

To see that a change has altered nothing, run some programs before and after, and compare the files :

```
build/msx -headless -storage disks -machine msx2 -speed 0 -typeat 700 -type 'print 6*7\n' -frames 1500 -screenshot 1.ppm -dump 1.mem -wav 1.wav
```

It is the same every time, but for the time of files written to a disk. Take away the `.cmos` files first, as an MSX2 starts a little differently once it is there. Eight can be run at once, and take a second.

`python3 source/scripts/control.py -r` tries everything else, with the emulator started with `-control`.

## With openMSX

- openMSX : the Flathub build (`flatpak run --user org.openmsx.openMSX`, 22.0) ; `poke` the
  test code in and `type` only a short line (typing is slow on the turbo R).
  `~/.openMSX/share/systemroms/msx-turbor` links to downloads/systemroms, so
  openMSX has the same ROMs. It needs a window to take screenshots (throttle on).
  `screenshot -raw` and `record start` need full paths (else ~/.openMSX/screenshots).
  Each chip can be heard alone with `set PSG_volume 0`, `set {<name> SCC_volume} 0`.
  Its softwaredb.xml (/usr/share/openmsx) gives the mapper of known ROMs, by SHA-1 : used
  to check the guesses, not copied.
- Test software is in /aux/msx-tests (README.md there), outside the repository :
  MSXdiag (ROM, CAS, DSK), freely distributed homebrew, and commercial/ (the user's).
