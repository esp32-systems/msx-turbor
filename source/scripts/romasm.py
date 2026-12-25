# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      romasm.py
#       Purpose :   Build the system ROMs into the application.
#       Date :      15th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       romasm.py <systemroms directory> <output base> <name> ...
#
#       Makes <output base>.S, which includes each ROM file (.incbin, so the assembler reads
#       it : no huge C arrays to compile), and <output base>_table.c, the table of them
#       (msxBuiltInROMs[]) that msx_files.c looks a ROM up in, by its name in systemroms.
#
import os,sys

root,base,names = os.path.abspath(sys.argv[1]),sys.argv[2],sys.argv[3:]
asm = ["/* Made by scripts/romasm.py : do not edit. */",".section .rodata"]
table = ["// Made by scripts/romasm.py : do not edit.","#include <stdint.h>","#include <stddef.h>",
         "typedef struct { const char *name;const uint8_t *data;const uint8_t *end; } MSXBUILTINROM;"]
entries = []
for i,n in enumerate(names):
    path = os.path.join(root,n)
    if not os.path.isfile(path):
        sys.exit("No such ROM : " + path)
    asm += [".balign 16",".global msxrom_%d" % i,".global msxrom_%d_end" % i,
            "msxrom_%d:" % i,'.incbin "%s"' % path,"msxrom_%d_end:" % i]
    table += ["extern const uint8_t msxrom_%d[],msxrom_%d_end[];" % (i,i)]
    entries += ['    { "%s",msxrom_%d,msxrom_%d_end },' % (n,i,i)]
table += ["const MSXBUILTINROM msxBuiltInROMs[] = {"] + entries + ["    { NULL,NULL,NULL }","};"]
open(base + ".S","w").write("\n".join(asm) + "\n")
open(base + "_table.c","w").write("\n".join(table) + "\n")
print("%s : %d ROMs, %d bytes" % (base,len(names),sum(os.path.getsize(os.path.join(root,n)) for n in names)))
