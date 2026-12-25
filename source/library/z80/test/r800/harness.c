// R800 timing : runs a batch of tests (sweep.py, mk.py) through our R800 (msx_r800.c's timing) on flat memory.
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
static uint8_t mem[65536];
static inline uint8_t _Read(uint16_t a) { return mem[a]; }
static inline void _Write(uint16_t a,uint8_t d) { mem[a] = d; }
uint8_t MSXIn(uint16_t p) { (void)p;return 0xFF; }
void MSXOut(uint16_t p,uint8_t d) { (void)p;(void)d; }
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
