# ROMs

Each machine needs its own : one for the MSX1, three each for the MSX2 and MSX2+, and one for the turbo R. You only need those of the machines that you want. None is in the repository, or built in.

## Where they go

**`/systems/roms/msx-turbor/` on the SD card**, each as a file of its own, with the name it has below. Make the directories, and put them there.

- If the machine that is chosen has any missing, or the wrong size, the display lists them. It starts by itself when they are there. If another machine has all of its ROMs, that one starts instead.
- Or send them from the PC to a board that is running, even one that is waiting for them : `python3 source/scripts/control.py roms`.
- **On the PC** the "SD card" is the `-storage` directory, so it is `systems/roms/msx-turbor/` in that. If they aren't there, `build/roms/msx-turbor/`, beside the program, is looked in. That is where `getroms.py` puts them.

## What is needed

| File | Bytes | What it is | Its name in openMSX's ROMs | SHA-256 |
| --- | --- | --- | --- | --- |
| `msx1.rom` | 32768 | The MSX1 : a Toshiba HX-10's BIOS and BASIC | `hx-10_basic-bios1.rom` | `bbc474afbf3a0a9f8f3ed7ed59a86fa526c3a21487ffa211636c4082a9e61bd5` |
| `msx2.rom` | 32768 | The MSX2 : a Philips NMS 8250's BIOS and BASIC | `nms8250_basic-bios2.rom` | `4bc4ae85ca5f28246cd3e7b7e017d298ddd375603657f84ef2c7954bc2d9b919` |
| `msx2sub.rom` | 16384 | The MSX2's extended BIOS | `nms8250_msx2sub.rom` | `6c6f421a10c428d960b7ecc990f99af1c638147f747bddca7b0bf0e2ab738300` |
| `msx2disk.rom` | 16384 | The MSX2's disk BASIC | `nms8250_disk.rom` | `26cf5bbdde918cafb4605267dc415528424ed5b5dcd028076bf72157ed5c37cb` |

| `msx2p.rom` | 32768 | The MSX2+ : a Panasonic FS-A1WX's BIOS and BASIC | `fs-a1wx_basic-bios2p.rom` | `ca45b50d49a8199a2b8f74300556367a776df1bb28bf8af24d33e65f0fe37a99` |
| `msx2psub.rom` | 16384 | The MSX2+'s extended BIOS | `fs-a1wx_msx2psub.rom` | `36000685128f95ff515a128973f8d439116c1a1a8e38c1777293a428894434a2` |
| `msx2pdisk.rom` | 16384 | The MSX2+'s disk BASIC | `fs-a1wx_disk.rom` | `445e39b2d8644885d9b8ce79566ad3678b60c35e00fb1d6a1c65495aa15a8f73` |
| `turbor.rom` | 4194304 | The turbo R : all of a Panasonic FS-A1ST's | `fs-a1st_firmware.rom` | `9356be1f78e33383a7f9f8e788293f3fbe788d2ee228d00eaad8825b9e005691` |

## What is worth having

It starts without these, but something is missing.

| File | Bytes | What it is | Its name in openMSX's ROMs | SHA-256 |
| --- | --- | --- | --- | --- |
| `msx2pfm.rom` | 16384 | The MSX2+'s MSX-MUSIC, for BASIC's music commands | `fs-a1wx_fmbasic.rom` | `29325437196ec7fc7b39b25a87f6981805bd8cb302acf4708f504fb1fb89108b` |
| `msx2pkanji.rom` | 32768 | The MSX2+'s Kanji BASIC | `fs-a1wx_kanjibasic.rom` | `01f43988d825d48a46915199b6cd42ae1505bdf83d642511204c50ecdf95c741` |
| `kanji.rom` | 262144 | The shapes of the kanji, for the MSX2+ and turbo R | `fs-a1wx_kanjifont.rom` | `d87ce758a7171870a2a3e7893e09cbba2bd68ee70b4d0f0e49dd2ecd60aafdd1` |
| `msx2pfirm.rom` | 2097152 | The MSX2+'s own programs | `fs-a1wx_firmware.rom` | `a3974339d5d00f9f9d9c776a66ef886229c1513886d436c64f18d1311a14bbcd` |
| `fmpac.rom` | 65536 | The FM-PAC cartridge | `fmpac.rom` | `3cfe44646b69a622656b96305f1b975f48ca018839f7946895f7a1352d9720aa` |
| `rs232.rom` | 16384 | The RS-232 cartridge | `rs232.rom` | `4fe14a965b549683b83f365d43cace667d25bc863076f4ed5893385a76e399b7` |

## Getting them

- **From your own machines.**
- No place was found that is known to be allowed to give them away.

If you have them under other names, or in a zip file, this finds them by their SHA-256, and puts them in `build/roms/msx-turbor` with the right ones :

```
python3 source/scripts/getroms.py <directory or .zip>
```

## May they be published?

No. They are Microsoft's and ASCII's, Toshiba's, Philips' and Panasonic's. That goes for games as well. None has been in this repository.
