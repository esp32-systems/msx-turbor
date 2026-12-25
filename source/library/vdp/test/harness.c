// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      harness.c
//      Purpose :   Plays the V9958 tests (gentests.py) on the emulation (../src), writing
//                  frames and dumps for compare.py.
//      Date :      9th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
//
// *******************************************************************************************
// *******************************************************************************************
//
//      harness <tests directory> <output directory>
//
//      Frames are 640 x 240 RGB (a .ppm) : 256 dot modes are doubled across. Palette colours
//      are 3 bits a channel, the YJK modes' 5 bits, scaled to 0-255.
//
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "common_module.h"
#include "vdp_module.h"
#include "vdp_module_local.h"

uint32_t COMClock(void) { return 0; }                                               // What the VDP uses from elsewhere.
void DSPInitialise(void) {}
void COMError(char *msg,int line,char *fileName) { fprintf(stderr,"%s (%s:%d)\n",msg,fileName,line);exit(1); }
uint8_t *DSPGetSystemFont(void) { static uint8_t f[2048];return f; }

static uint8_t frame[240][640][3];

static void Frame(void) {
    static uint8_t line[VDP_LINE_MAX];
    VDPStartFrame();
    for (int y = 0;y < VDP_DISPLAY_LINES;y++) {
        VDPBeamLine(y);
        VDPSpriteStatus(y);                                                         // As the machine : status, then the line.
        int n = VDPRenderLine(y,line);
        for (int x = 0;x < 640;x++) {
            int r,g,b;
            if (n == VDP_LINE_RGB) {
                uint16_t c = ((uint16_t *)(void *)line)[x / 2];
                r = ((c >> 10) & 31) * 255 / 31;g = ((c >> 5) & 31) * 255 / 31;b = (c & 31) * 255 / 31;
            } else {
                uint16_t c = VDPGetColour(line[(n == 640) ? x : x / 2]);
                r = ((c >> 6) & 7) * 255 / 7;g = ((c >> 3) & 7) * 255 / 7;b = (c & 7) * 255 / 7;
            }
            frame[y][x][0] = r;frame[y][x][1] = g;frame[y][x][2] = b;
        }
    }
}

static void Save(const char *dir,const char *name,const char *ext,const void *data,size_t size) {
    char path[512];
    snprintf(path,sizeof(path),"%s/%s.%s",dir,name,ext);
    FILE *f = fopen(path,"wb");
    if (f == NULL) { perror(path);exit(1); }
    fwrite(data,1,size,f);
    fclose(f);
}

//
//      In G6 and G7 the chip interleaves its two 64K banks : logical address A is physical
//      (A >> 1) | ((A & 1) << 16). openMSX's VRAM debuggable (fills, dumps) is the logical
//      view in the current mode, as is the emulation's VRAM.
//
static bool Interleaved(void) {
    int mode = vdp.reg[0] & 0x0E;
    return (vdp.reg[1] & 0x18) == 0 && (mode == 0x0A || mode == 0x0E);
}

//
//      The emulation keeps VRAM in logical order. When the mode moves into or out of G6/G7
//      the chip's memory stays as it is, so the logical order changes : do the same.
//
static void ModeChanged(bool wasInterleaved) {
    static uint8_t copy[0x20000];
    if (wasInterleaved == Interleaved()) return;
    for (int i = 0;i < 0x20000;i++) {
        int il = ((i & 0xFFFF) << 1) | (i >> 16);                                   // Logical address in G6/G7 of physical i
        if (wasInterleaved) copy[i] = vdpVRAM[il]; else copy[il] = vdpVRAM[i];
    }
    memcpy(vdpVRAM,copy,0x20000);
}

int main(int argc,char *argv[]) {
    if (argc != 3) { fprintf(stderr,"harness <tests> <out>\n");return 1; }
    char path[512];
    snprintf(path,sizeof(path),"%s/tests.txt",argv[1]);
    FILE *f = fopen(path,"r");
    if (f == NULL) { perror(path);return 1; }
    char s[256];
    bool haveFrame = false;
    VDPReset();
    vdp.status[0] = 0x1F;                                                           // As openMSX after C-BIOS has started.
    while (fgets(s,sizeof(s),f) != NULL) {
        char cmd[32],name[200];
        int a = 0,b = 0;
        name[0] = '\0';
        if (sscanf(s,"%31s",cmd) != 1) continue;
        if (strcmp(cmd,"test") == 0) {
            haveFrame = false;
        } else if (strcmp(cmd,"reset") == 0) {
            uint8_t s8 = vdp.status[8],s9 = vdp.status[9];                          // openmsx.tcl only writes registers :
            uint8_t s0 = vdp.status[0] & 0x1F;                                      // S#0's sprite number, S#8, S#9, BD stay.
            bool bd = vdp.borderDetected;
            VDPReset();
            for (int r = 0;r <= 46;r++) VDPWriteRegister(r,0);
            VDPWriteRegister(8,0x08);                                               // As openmsx.tcl (VR, 64K DRAMs).
            vdp.status[8] = s8;vdp.status[9] = s9;vdp.borderDetected = bd;vdp.status[0] = s0;
        } else if (strcmp(cmd,"p") == 0) {
            sscanf(s,"%*s %d %d",&a,&b);
            bool was = Interleaved();
            VDPWritePort(a,b);
            ModeChanged(was);
        } else if (strcmp(cmd,"fill") == 0) {
            sscanf(s,"%*s %d %199s",&a,name);
            char fp[512];
            snprintf(fp,sizeof(fp),"%s/%s",argv[1],name);
            FILE *d = fopen(fp,"rb");
            if (d == NULL) { perror(fp);return 1; }
            int c;
            while ((c = fgetc(d)) != EOF) vdpVRAM[(a++) & 0x1FFFF] = c;
            fclose(d);
        } else if (strcmp(cmd,"wait") == 0) {
            sscanf(s,"%*s %d",&a);
            for (int i = 0;i < a;i++) Frame();
            haveFrame = a > 0;
        } else if (strcmp(cmd,"vsync") == 0) {                                      // Frames here start at the top :
            VDPReadStatus(0);VDPReadStatus(5);                                      // just clear F and the collision.
        } else if (strcmp(cmd,"cmdwait") == 0 || strcmp(cmd,"sync") == 0) {        // Commands finish at once here.
        } else if (strcmp(cmd,"tr") == 0) {
            sscanf(s,"%*s %d",&a);
            VDPWriteRegister(44,a);                                                 // As the Z80, which writes even once CE = 0.
        } else if (strcmp(cmd,"shot") == 0) {
            sscanf(s,"%*s %199s",name);
            if (!haveFrame) Frame();
            char hdr[32];
            int n = snprintf(hdr,sizeof(hdr),"P6\n640 240\n255\n");
            snprintf(path,sizeof(path),"%s/%s.ppm",argv[2],name);
            FILE *o = fopen(path,"wb");
            fwrite(hdr,1,n,o);fwrite(frame,1,sizeof(frame),o);fclose(o);
        } else if (strcmp(cmd,"dump") == 0) {
            sscanf(s,"%*s %199s",name);
            uint8_t st[10];
            memcpy(st,vdp.status,10);
            st[2] = 0x8C | (vdp.borderDetected ? 0x10 : 0) | (vdp.commandRunning ? 0x01 : 0);
            st[1] |= 2 << 1;
            Save(argv[2],name,"vram",vdpVRAM,0x20000);
            Save(argv[2],name,"status",st,10);
            Save(argv[2],name,"regs",vdp.reg,47);
            uint8_t pal[32];
            for (int i = 0;i < 16;i++) { pal[i*2] = vdp.palette[i][0];pal[i*2+1] = vdp.palette[i][1]; }
            Save(argv[2],name,"palette",pal,32);
        }
    }
    fclose(f);
    return 0;
}
