#!/bin/sh
#
#   The R800's timing against openMSX's (from a real FS-A1ST) : every instruction, in a
#   loop, timed in both. Needs openMSX (the Flathub build, or set OPENMSX) with the FS-A1ST's
#   ROMs, gcc and python3. Takes a few minutes. Prints the instructions that differ.
#
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
LIB=$HERE/../../components
B=$HERE/build
OPENMSX=${OPENMSX:-"flatpak run --user --filesystem=$B org.openmsx.openMSX"}
rm -rf $B && mkdir -p $B
python3 $HERE/sweep.py $B
for f in $B/sweep*.json; do python3 $HERE/mk.py $f; done
sed -e '/#include "msx_local.h"/d' -e '/#include "msx_memory.h"/d' $LIB/msx/src/msx_r800.c > $B/r800_body.c
gcc -O2 -DRUNTIME -I$B -I$LIB/../shared/parts/z80-msx/include -I$LIB/../shared/parts/z80-msx/src -I$LIB/../shared/systems/common/include -I$LIB/msx/include \
    $HERE/harness.c $LIB/../shared/parts/z80-msx/src/z80.c -o $B/harness
for f in $B/sweep*.json; do b=${f%.json}; $B/harness $b.bin $(cat $b.args) > $b.ours; done
ls $B/sweep*.tcl | xargs -P 4 -I{} sh -c "timeout 200 $OPENMSX -machine Panasonic_FS-A1ST -script {} 2>&1 | grep '^T ' > \$(dirname {})/\$(basename {} .tcl).omsx"
python3 $HERE/compare.py $B
