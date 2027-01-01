# *******************************************************************************************
#
#       The V9958 emulation against openMSX's, run on the host. Needs gcc, python3 with numpy
#       and Pillow, and on Debian/Ubuntu apt-get (openMSX and C-BIOS are downloaded as
#       packages and unpacked into build/, nothing is installed). Elsewhere, set OPENMSX to
#       an openMSX binary and OPENMSX_DATA to its share/openmsx with C-BIOS.
#
#       make        : runs the tests on both (20-30 minutes for openMSX, which runs at the
#                     real speed : it draws no frames otherwise) and compares them.
#       make compare: compares the last results again.
#
#       See documents/development/tests.md.
#
# *******************************************************************************************

LIB = ../../components
BUILD = build
DEB = $(BUILD)/openmsx-deb
OPENMSX ?= $(DEB)/usr/bin/openmsx
OPENMSX_DATA ?= $(DEB)/usr/share/openmsx

all: $(BUILD)/harness $(OPENMSX)
	rm -rf $(BUILD)/tests $(BUILD)/ours $(BUILD)/openmsx
	mkdir -p $(BUILD)/tests $(BUILD)/ours $(BUILD)/openmsx $(BUILD)/home
	python3 gentests.py $(BUILD)/tests
	$(BUILD)/harness $(BUILD)/tests $(BUILD)/ours
	SDL_VIDEODRIVER=offscreen OPENMSX_HOME=$(abspath $(BUILD)/home) OPENMSX_SYSTEM_DATA=$(abspath $(OPENMSX_DATA)) \
		VDPTEST_DIR=$(abspath $(BUILD)/tests) VDPTEST_OUT=$(abspath $(BUILD)/openmsx) \
		$(OPENMSX) -machine C-BIOS_MSX2+ -script openmsx.tcl > $(BUILD)/openmsx.log 2>&1
	python3 compare.py $(BUILD)/tests $(BUILD)/openmsx $(BUILD)/ours

compare:
	python3 compare.py $(BUILD)/tests $(BUILD)/openmsx $(BUILD)/ours

$(BUILD)/harness: harness.c $(LIB)/vdp/src/*.c $(LIB)/vdp/include/*.h
	mkdir -p $(BUILD)
	gcc -O2 -Wall -Werror -DRUNTIME -I$(LIB)/../shared/systems/common/include -I$(LIB)/../shared/systems/display/include -I$(LIB)/vdp/include -I$(LIB)/display/include \
		harness.c $(LIB)/vdp/src/*.c -o $@

$(DEB)/usr/bin/openmsx:
	mkdir -p $(DEB)
	cd $(DEB) && apt-get download openmsx openmsx-data cbios
	for f in $(DEB)/*.deb; do dpkg-deb -x $$f $(DEB); done

clean:
	rm -rf $(BUILD)

.PHONY: all compare clean
