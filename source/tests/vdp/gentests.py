# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      gentests.py
#       Purpose :   Makes the V9958 tests : a script of port writes, VRAM fills, waits,
#                   screenshots and dumps, played both on openMSX (openmsx.tcl) and on the
#                   emulation (harness.c), then compared (compare.py).
#       Date :      9th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk)
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 gentests.py <directory>   writes <directory>/tests.txt and the fill files.
#
#       Steps (one a line) :
#           test <name>             start of a test
#           reset                   registers 0 (R#8 VR set), MSX2 palette, VRAM clear, status cleared
#           p <port> <value>        write to port 0-3 (98h-9Bh)
#           fill <address> <file>   write a file into VRAM directly
#           wait <frames>           let frames pass
#           cmdwait                 wait until the command has finished (CE = 0)
#           tr <value>              wait for TR (or the end of the command), write R#44
#           sync                    the CPU reads S#2 (openMSX's command engine catches up)
#           vsync                   the CPU waits for F (frame end), then reads S#5
#           shot <name>             screenshot of the last frame
#           dump <name>             VRAM, status, registers and palette
#
import os,random,sys

out = sys.argv[1] if len(sys.argv) > 1 else "build/tests"
os.makedirs(out,exist_ok = True)
lines = []
fills = 0

def step(s):
    lines.append(s)

def reg(r,v):
    step("p 1 %d" % (v & 0xFF))
    step("p 1 %d" % (0x80 | r))

def fill(address,data):
    global fills
    name = "fill%04d.bin" % fills
    fills += 1
    open(os.path.join(out,name),"wb").write(bytes(data))
    step("fill %d %s" % (address,name))

def vram(address,data):                                     # Through the ports, as a program does.
    reg(14,address >> 14)
    step("p 1 %d" % (address & 0xFF))
    step("p 1 %d" % (0x40 | ((address >> 8) & 0x3F)))
    for b in data:
        step("p 0 %d" % b)

def palette(entries):                                       # 16 x (0RRR0BBB, 00000GGG)
    reg(16,0)
    for a,b in entries:
        step("p 2 %d" % a)
        step("p 2 %d" % b)

def test(name):
    step("test " + name)
    step("reset")
    step("wait 1")

def shot(name):
    step("vsync")                                           # From the end of a frame, collision cleared.
    step("wait 3")
    step("shot " + name)
    step("sync")
    step("dump " + name)

rnd = random.Random(9958)

def randomPalette():
    return [(rnd.randrange(256) & 0x77,rnd.randrange(8)) for i in range(16)]

#
#       Screen modes : registers as MSX BASIC sets them (R#0,1,2,3,4,5,6,10,11)
#
MODES = {
    "T1" :  dict(r0 = 0x00,r1 = 0x50,r2 = 0x00,r3 = 0x00,r4 = 0x01,r5 = 0x00,r6 = 0x00,r10 = 0,r11 = 0),
    "T2" :  dict(r0 = 0x04,r1 = 0x50,r2 = 0x03,r3 = 0x2F,r4 = 0x02,r5 = 0x00,r6 = 0x00,r10 = 0,r11 = 0),
    "G1" :  dict(r0 = 0x00,r1 = 0x40,r2 = 0x06,r3 = 0x80,r4 = 0x00,r5 = 0x36,r6 = 0x07,r10 = 0,r11 = 0),
    "G2" :  dict(r0 = 0x02,r1 = 0x40,r2 = 0x06,r3 = 0xFF,r4 = 0x03,r5 = 0x36,r6 = 0x07,r10 = 0,r11 = 0),
    "MC" :  dict(r0 = 0x00,r1 = 0x48,r2 = 0x02,r3 = 0x00,r4 = 0x00,r5 = 0x36,r6 = 0x07,r10 = 0,r11 = 0),
    "G3" :  dict(r0 = 0x04,r1 = 0x40,r2 = 0x06,r3 = 0xFF,r4 = 0x03,r5 = 0x3F,r6 = 0x07,r10 = 0,r11 = 0),
    "G4" :  dict(r0 = 0x06,r1 = 0x40,r2 = 0x1F,r3 = 0x00,r4 = 0x00,r5 = 0xEF,r6 = 0x0F,r10 = 0,r11 = 0),
    "G5" :  dict(r0 = 0x08,r1 = 0x40,r2 = 0x1F,r3 = 0x00,r4 = 0x00,r5 = 0xEF,r6 = 0x0F,r10 = 0,r11 = 0),
    "G6" :  dict(r0 = 0x0A,r1 = 0x40,r2 = 0x1F,r3 = 0x00,r4 = 0x00,r5 = 0xF7,r6 = 0x1E,r10 = 0,r11 = 1),
    "G7" :  dict(r0 = 0x0E,r1 = 0x40,r2 = 0x1F,r3 = 0x00,r4 = 0x00,r5 = 0xF7,r6 = 0x1E,r10 = 0,r11 = 1),
}

def setMode(m,r8 = 0x08,r9 = 0x80,r25 = 0,extra = None):
    v = dict(MODES[m])
    if extra: v.update(extra)
    reg(0,v["r0"]);reg(1,v["r1"]);reg(2,v["r2"]);reg(3,v["r3"]);reg(4,v["r4"])
    reg(5,v["r5"]);reg(6,v["r6"]);reg(10,v["r10"]);reg(11,v["r11"])
    reg(8,r8);reg(9,r9);reg(25,r25)
    step("wait 1")                                          # openMSX takes a new mode (and its addressing) later.

def randomVRAM():
    fill(0,[rnd.randrange(256) for i in range(0x20000)])

#
#       1. Every screen mode, VRAM random, sprites off and on.
#
ALL = ["T1","T2","G1","G2","MC","G3","G4","G5","G6","G7"]
for m in ALL + ["YJK","YAE"]:
    for sprites in (False,True):
        if sprites and m in ("T1","T2"): continue
        test("mode_%s_%s" % (m,"sprites" if sprites else "plain"))
        palette(randomPalette())
        randomVRAM()
        r25 = 0x08 if m == "YJK" else 0x18 if m == "YAE" else 0
        setMode("G7" if m in ("YJK","YAE") else m,r8 = 0x08 | (0 if sprites else 0x02),r25 = r25)
        reg(7,rnd.randrange(256))
        shot("mode_%s_%s" % (m,"sprites" if sprites else "plain"))

#
#       2. Table base registers with odd low bits (the masks), 192 lines, TP, colour 0.
#
for m in ["T1","T2","G1","G2","MC","G3"]:
    for n in range(3):
        name = "tables_%s_%d" % (m,n)
        test(name)
        palette(randomPalette())
        randomVRAM()
        extra = dict(r2 = rnd.randrange(128),r3 = rnd.randrange(256),r4 = rnd.randrange(64),
                     r5 = rnd.randrange(256),r6 = rnd.randrange(64),r10 = rnd.randrange(8),r11 = rnd.randrange(4))
        setMode(m,r8 = 0x08 | (0x20 if n == 1 else 0),r9 = 0x00 if n == 2 else 0x80,extra = extra)
        reg(7,rnd.randrange(256))
        shot(name)

for m in ["G4","G5","G6","G7"]:
    for n in range(3):
        name = "tables_%s_%d" % (m,n)
        test(name)
        palette(randomPalette())
        randomVRAM()
        extra = dict(r2 = rnd.randrange(128),r5 = rnd.randrange(256),r6 = rnd.randrange(64),r11 = rnd.randrange(4))
        setMode(m,r8 = 0x08 | (0x20 if n == 1 else 0),r9 = 0x00 if n == 2 else 0x80,extra = extra)
        reg(7,rnd.randrange(256))
        shot(name)

#
#       3. Scrolling : R#23 vertical, R#26/27 horizontal, SP2 (two pages) and MSK.
#
for m in ["G1","G3","T1","G4","G5","G6","G7","YJK"]:
    for n in range(3):
        name = "scroll_%s_%d" % (m,n)
        test(name)
        palette(randomPalette())
        randomVRAM()
        r25 = (0x08 if m == "YJK" else 0) | rnd.randrange(4)
        setMode("G7" if m == "YJK" else m,r25 = r25,extra = dict(r2 = 0x3F) if m in ("G4","G5","G6","G7","YJK") else None)
        reg(23,rnd.randrange(256));reg(26,rnd.randrange(64));reg(27,rnd.randrange(8))
        reg(7,rnd.randrange(256))
        shot(name)

#
#       4. Sprites : built so that they are on screen, in both sprite modes, sizes, magnified,
#          more than 4/8 on a line, colliding, EC, CC, IC, colour 0 with and without TP.
#
def spriteTest(m,n):
    name = "sprites_%s_%d" % (m,n)
    test(name)
    palette(randomPalette())
    fill(0,[rnd.randrange(256) for i in range(0x20000)])    # Background and patterns random
    setMode(m,r8 = 0x08 | (0x20 if n % 3 == 1 else 0))
    mode2 = m not in ("G1","G2","MC")
    r1 = MODES[m]["r1"] | [0,1,2,3][n % 4]                 # Size and magnification
    reg(1,r1)
    attr = ((MODES[m]["r11"] << 15) | (MODES[m]["r5"] << 7)) & 0x1FF80
    if mode2: attr = (attr & 0x1FC00) | 0x200
    count = 32
    data = []
    for s in range(32):
        y = rnd.choice([rnd.randrange(0,200),50,50,50,51,100,100,rnd.randrange(256)])
        if y in (208,216): y = 207
        x = rnd.choice([rnd.randrange(256),60,60,64,rnd.randrange(240,256),rnd.randrange(8)])
        data += [y,x,rnd.randrange(256),rnd.randrange(256)]
    if n % 2 == 1:                                          # A terminator part way through.
        t = rnd.randrange(4,30)
        data[t * 4] = 216 if mode2 else 208
    fill(attr,data)
    if mode2:                                               # Colour table : some EC, CC, IC.
        ct = []
        for i in range(32 * 16):
            c = rnd.randrange(16)
            r = rnd.random()
            if r < 0.15: c |= 0x40
            elif r < 0.25: c |= 0x20
            elif r < 0.35: c |= 0x80
            ct.append(c)
        fill(attr - 0x200,ct)
    reg(7,rnd.randrange(16))
    shot(name)

for m in ["G1","G2","MC","G3","G4","G5","G6","G7"]:
    for n in range(4):
        spriteTest(m,n)

#
#       5. Commands, in G4-G7 : each command with random arguments over random VRAM.
#
def cmdRegs(sx,sy,dx,dy,nx,ny,clr,arg):
    reg(17,32)                                              # R#32 onwards through port 3
    for v in [sx & 0xFF,(sx >> 8) & 1,sy & 0xFF,(sy >> 8) & 3,dx & 0xFF,(dx >> 8) & 1,dy & 0xFF,(dy >> 8) & 3,
              nx & 0xFF,(nx >> 8) & 1,ny & 0xFF,(ny >> 8) & 3,clr,arg]:
        step("p 3 %d" % v)

CMDS = { "HMMC":0xF,"YMMM":0xE,"HMMM":0xD,"HMMV":0xC,"LMMC":0xB,"LMMM":0x9,"LMMV":0x8,"LINE":0x7,"SRCH":0x6,"PSET":0x5,"POINT":0x4 }
count = 0
for m in ["G4","G5","G6","G7"]:
    width = 512 if m in ("G5","G6") else 256
    for cmd in ["HMMV","LMMV","HMMM","YMMM","LMMM","LINE","PSET","POINT","SRCH","HMMC","LMMC"]:
        logics = [0] if cmd in ("HMMV","HMMM","YMMM","HMMC","POINT","SRCH") else list(range(16))
        reps = 2 if len(logics) > 1 else 6
        for logic in logics:
            for rep in range(reps):
                name = "cmd_%s_%s_%d_%d" % (m,cmd,logic,rep)
                test(name)
                fill(0,[rnd.randrange(256) for i in range(0x20000)])
                setMode(m,r8 = 0x0A)
                small = rnd.random() < 0.7
                sx = rnd.randrange(width);sy = rnd.randrange(1024 if m in ("G4","G5") else 512)
                dx = rnd.randrange(width);dy = rnd.randrange(1024 if m in ("G4","G5") else 512)
                if small and rnd.random() < 0.5:            # Near an edge sometimes.
                    dx = rnd.choice([0,1,width - 3,width - 1,dx]);dy = rnd.choice([0,1,1023,511,dy])
                nx = rnd.randrange(1,40) if small else rnd.randrange(512)
                ny = rnd.randrange(1,40) if small else rnd.randrange(260)
                if cmd in ("HMMC","LMMC"):                  # Transfers : every byte sent.
                    nx = rnd.randrange(1,17);ny = rnd.randrange(1,17)
                arg = rnd.randrange(16) & 0x0D               # DIY DIX (MXD/MXS 0)
                if cmd == "LINE": arg |= rnd.randrange(2)    # MAJ
                if cmd == "SRCH": arg |= rnd.randrange(2) << 1   # EQ
                clr = rnd.randrange(256)
                cmdRegs(sx,sy,dx,dy,nx,ny,clr,arg)
                step("wait 1")                              # openMSX's engine takes the mode later.
                reg(46,(CMDS[cmd] << 4) | logic)
                if cmd in ("HMMC","LMMC"):
                    for i in range(nx * ny - 1):            # The first is CLR, written before.
                        step("tr %d" % rnd.randrange(256))
                step("cmdwait")
                step("sync")
                step("dump " + name)
                count += 1

#
#       6. VRAM through the ports : addresses carrying across 16K, in a 16K mode and a 128K one.
#
for m in ["T1","G1","G2","G3","G4","G7"]:
    name = "ports_%s" % m
    test(name)
    setMode(m)
    vram(0x3FF0,list(range(1,40)))
    vram(0x13FF8,list(range(100,140)))
    reg(17,0x80 | 7)                                        # R#17 without auto increment : R#7 three times
    step("p 3 1");step("p 3 2");step("p 3 3")
    reg(17,20)                                              # with : R#20 21 22
    step("p 3 4");step("p 3 5");step("p 3 6")
    step("sync")
    step("dump " + name)

open(os.path.join(out,"tests.txt"),"w").write("\n".join(lines) + "\n")
print("%d steps, %d fills, %d command tests" % (len(lines),fills,count))
