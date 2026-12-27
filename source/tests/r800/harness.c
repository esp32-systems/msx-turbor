// R800 timing : runs a batch of tests (sweep.py, mk.py) through our R800 (msx_r800.c's timing) on flat memory.
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
static uint8_t mem[65536];
uint8_t msxExtra[4];                                                                // (All DRAM)
bool msxAnyExtra;
uint8_t MSXIn(uint16_t p) { (void)p;return 0xFF; }
void MSXOut(uint16_t p,uint8_t d) { (void)p;(void)d; }
#define Z80_CODE(a)             (mem + ((a) & 0xE000))
#define Z80_READ_BASE(a)        (mem)
#define Z80_WRITE_BASE(a)       (mem)
#define Z80_READ_SLOW(a)        (0)
#define Z80_WRITE_SLOW(a,d)     ((void)0)
#define Z80_WRITE_IS_SLOW(a)    (false)
#define Z80_IN(p)               MSXIn(p)
#define Z80_OUT(p,d)            MSXOut(p,d)
#define Z80_TRAP()              ((void)0)
#define MSX_LOCAL_H
#include "r800_body.c"
int main(int argc,char **argv) {
    FILE *f = fopen(argv[1],"rb");fread(mem,1,65536,f);fclose(f);
    int n = argc - 2;
    for (int i = 0;i < n;i++) {
        unsigned start,end;sscanf(argv[2 + i],"%x:%x",&start,&end);
        z80.pc = start;z80.sp.w = 0xF000;
        long total = 0;
        while (z80.pc != end) total += R800ExecuteInstructions(1);
        printf("%ld\n",total);
    }
    return 0;
}
