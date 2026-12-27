# Validation

Programs from outside that were tried, and what was seen.

| Program | What was seen |
| --- | --- |
| The HX-10's BASIC | It starts, the same as openMSX's screen, frame for frame |
| The NMS 8250's BASIC and disk BASIC | It starts, and saves and lists files |
| MSXdiag's disk | It starts, to its title |
| Pong, XSpelunker, Transball, Westen, Triton, Go Penguin, Road Fighter, Knightmare, Hyper Sports 2, Gradius, Gradius 2, Metal Gear, Space Manbow, Manbow 2, Fray, Ys II | Each starts, and looks right (cartridges, 18th December 2026) |
| TurboGuild | It says that it needs a turbo R, as it should |
| The Lost Mines, and one copy of Aleste | They hang, as they do in openMSX |
| 945 tests of the V9958 | The same as openMSX's in all but 4 pictures of 108 : one that openMSX didn't draw in time, and three of text with scrolling. All of the numbers are the same |
| 878 tests of the R800's timing | The same as openMSX's turbo R |

On 25th December 2026, when the shared parts were replaced, eight BASIC programs (text, sprites that collide, sound, SCREEN 5 graphics, and files on a disk) were run before and after, and one with the R800. The pictures, the 64K of memory, every sample of sound and the disk were the same, but for the time of the files. The games weren't tried again.

## The MSX2+ and turbo R, and the owner's software (27th December 2026)

On the PC, against openMSX 21.0 with the same machine. A picture was taken of both after the same time, a program compared their shapes, and those that weren't alike were looked at.

| What | How many | What was seen |
| --- | --- | --- |
| MSX1 cartridges | 1,280 | 1,221 alike after 26 seconds. The others are nearly all at another moment, or bad copies that fail in openMSX too |
| MSX2 cartridges | 319 | 272 alike, and the others the same way. Some Konami copies of 40K and 56K run here and not in openMSX |
| MSX1 disks, on an MSX2 | 71 | 58 alike after 40 seconds. The others are at another moment, but for Yie Ar Kung-Fu's, below |
| MSX2 disks, on an MSX2+ | 40 | 26 alike. The others are the same opening at another moment |
| MSX2+ disks | 7 | All alike : Ah! Parmyadock, and Aura Battler Dunbine's YJK pictures |
| Turbo R disks | 54 | The same as openMSX's after 75 seconds. F-Nano 2 says that there isn't enough memory, with 2048K as well |
| Tapes (`.cas`) | 58 | 54 load and start. The other 4 are second sides |
| Tapes as sound (`.wav`) | A few | Quickly, at real speed, and with a program's own loader |
| The FM-PAC | | Its menu, and MSX-MUSIC from BASIC |
| Konami's sound cartridge | | Snatcher's opening plays its music with it |
| MSX-DOS 2's cartridge | 2 versions | Disk BASIC 2.01 starts on an MSX2 |
| The RS-232 | | BASIC's `COM:` sends and receives at 9600, over TCP. **It wasn't tried with wires on the board** |

On the board, each at full speed with every frame drawn, but for Fray (`limits.md`), and with the right picture : Gradius 2 on the MSX1, Aleste on the MSX2, Aleste 2 and Aura Battler Dunbine on the MSX2+, Gun Shot, Multi-Plex and Fray on the turbo R, and the tape of Abu Simbel Profanation, whose speed wasn't measured.

These don't work. The last doesn't in openMSX either :

| Program | What happens |
| --- | --- |
| Super Boy III (Zemina, 1991) | A plain blue screen. It runs in openMSX |
| Courageous Perseus, two altered copies | They stop. They seem to rely on what is in the memory at power on |
| Aliens, the copy with a WonderKid cartridge's banks | That kind of cartridge isn't there |
| Blade Lords (cartridge) | Not the same as openMSX, and not looked into |
| Yie Ar Kung-Fu, a copy on a disk | It resets the machine again and again, as it does in openMSX |

The pictures show how a program starts. Few were played.

