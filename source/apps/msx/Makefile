include ../../environment/system.make
APPNAME = msx
CPU_DEBUGGER = 1
#
#       The system ROMs the machines use, from downloads/systemroms, built into the
#       application (roms.S and roms_table.c, made by scripts/romasm.py).
#
SYSTEMROMS = $(ROOTDIR)../downloads/systemroms
ROMLIST = machines/toshiba/hx-10_basic-bios1.rom \
          machines/philips/nms8250_basic-bios2.rom machines/philips/nms8250_msx2sub.rom \
          machines/philips/nms8250_disk.rom \
          machines/panasonic/fs-a1wx_basic-bios2p.rom machines/panasonic/fs-a1wx_msx2psub.rom \
          machines/panasonic/fs-a1wx_kanjibasic.rom machines/panasonic/fs-a1wx_disk.rom \
          machines/panasonic/fs-a1wx_fmbasic.rom machines/panasonic/fs-a1wx_firmware.rom \
          machines/panasonic/fs-a1st_firmware.rom \
          extensions/rs232.rom
ROMSOURCES = $(CURDIR)/roms.S $(CURDIR)/roms_table.c

include $(BUILDENVDIR)board.make

$(ROMSOURCES): $(CURDIR)/Makefile $(ROOTDIR)scripts/romasm.py $(addprefix $(SYSTEMROMS)/,$(ROMLIST))
	$(PYTHON) $(ROOTDIR)scripts/romasm.py $(SYSTEMROMS) $(CURDIR)/roms $(ROMLIST)

prepare: $(ROMSOURCES)
emulator: $(ROMSOURCES)
