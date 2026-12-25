# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      compare.py
#       Purpose :   Compares the V9958 test results of openMSX and the emulation.
#       Date :      9th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk)
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 compare.py <tests> <openmsx results> <our results> [-v]
#
#       Pictures : openMSX's screenshot (640 x 480, every line twice) against ours (640 x 240),
#       lined up by the best offset (the borders differ in size), colours matched to the
#       nearest level (3 bits a channel, 5 in the YJK modes). Dumps : VRAM byte by byte,
#       status registers (S#0 without F, S#2 BD and CE only, S#3-S#9), command registers,
#       palette.
#
import os,sys
import numpy as np
from PIL import Image

tests,mx,ours = sys.argv[1],sys.argv[2],sys.argv[3]
verbose = "-v" in sys.argv
GAMMA = 1.1                                                     # openMSX's default "gamma" setting.

steps = open(os.path.join(tests,"tests.txt")).read().split("\n")
shots,dumps = [],[]
for s in steps:
    w = s.split()
    if len(w) == 2 and w[0] == "shot": shots.append(w[1])
    if len(w) == 2 and w[0] == "dump" and w[1] not in shots: dumps.append(w[1])

def levels(img,bits):
    n = (1 << bits) - 1
    return np.rint(img.astype(np.float64) * n / 255).astype(np.int16)

def picture(name):
    a = np.asarray(Image.open(os.path.join(mx,name + ".png")).convert("RGB"))[0::2]   # 640 x 240
    a = np.rint(255 * (a / 255.0) ** GAMMA).astype(np.uint8)    # Undo openMSX's gamma.
    b = np.asarray(Image.open(os.path.join(ours,name + ".ppm")).convert("RGB"))
    bits = 5 if ("YJK" in name or "YAE" in name) else 3
    la,lb = levels(a,bits),levels(b,bits)
    best = None
    if np.count_nonzero(np.any(la != lb,axis = 2)) == 0: best = (0,0,0)       # Lined up already (the usual case).
    for dy in (range(-24,25) if best is None else []):                                    # Line them up : the picture area
        for dx in range(-48,49,2):
            ya,yb = max(0,dy),max(0,-dy)
            xa,xb = max(0,dx),max(0,-dx)
            h,w = 240 - abs(dy),640 - abs(dx)
            pa = la[ya:ya+h:4,xa:xa+w:4];pb = lb[yb:yb+h:4,xb:xb+w:4]
            bad = np.count_nonzero(np.any(pa != pb,axis = 2))
            if best is None or bad < best[0]: best = (bad,dx,dy)
    _,dx,dy = best
    ya,yb = max(0,dy),max(0,-dy);xa,xb = max(0,dx),max(0,-dx)
    h,w = 240 - abs(dy),640 - abs(dx)
    pa = la[ya:ya+h,xa:xa+w];pb = lb[yb:yb+h,xb:xb+w]
    diff = np.any(pa != pb,axis = 2)
    bad = int(np.count_nonzero(diff))
    rows = np.nonzero(diff.any(axis = 1))[0]
    where = ""
    if bad:
        cols = np.nonzero(diff.any(axis = 0))[0]
        where = "rows %d-%d cols %d-%d" % (rows[0] + yb,rows[-1] + yb,cols[0] + xb,cols[-1] + xb)
        img = np.zeros((h,w,3),np.uint8);img[diff] = (255,0,0)
        Image.fromarray(np.concatenate([a[ya:ya+h,xa:xa+w],b[yb:yb+h,xb:xb+w],img],axis = 0)).save(os.path.join(ours,name + ".diff.png"))
    return bad,h * w,dx,dy,where

def load(d,name,ext):
    return np.frombuffer(open(os.path.join(d,name + "." + ext),"rb").read(),np.uint8)

def dump(name):
    problems = []
    va,vb = load(mx,name,"vram"),load(ours,name,"vram")
    nd = np.nonzero(va != vb)[0]
    if len(nd): problems.append("VRAM %d bytes differ, first $%05X (openMSX $%02X ours $%02X)" % (len(nd),nd[0],va[nd[0]],vb[nd[0]]))
    sa,sb = load(mx,name,"status").astype(int),load(ours,name,"status").astype(int)
    masks = [0x7F,0x00,0x11,0xFF,0x01,0xFF,0x03,0xFF,0xFF,0x01]
    for i,m in enumerate(masks):
        if (sa[i] & m) != (sb[i] & m): problems.append("S#%d openMSX $%02X ours $%02X" % (i,sa[i] & m,sb[i] & m))
    ra,rb = load(mx,name,"regs"),load(ours,name,"regs")
    for i in list(range(0,24)) + list(range(25,28)) + list(range(32,46)):
        if i in (15,): continue
        m = {33:1,35:3,37:1,39:3,41:1,43:3}.get(i,0xFF)            # openMSX keeps these unmasked.
        if (ra[i] & m) != (rb[i] & m): problems.append("R#%d openMSX $%02X ours $%02X" % (i,ra[i] & m,rb[i] & m))
    pa,pb = load(mx,name,"palette"),load(ours,name,"palette")
    if not np.array_equal(pa & np.array([0x77,0x07] * 16,np.uint8),pb & np.array([0x77,0x07] * 16,np.uint8)): problems.append("palette differs")
    return problems

groups = {}
def group(name):
    g = name.split("_")
    return "_".join(g[:3]) if g[0] == "cmd" else g[0] + "_" + g[1]

print("# V9958 : the emulation against openMSX\n")
print("## Pictures\n")
print("| test | pixels different | of | offset (x,y) | where | state |\n|---|---|---|---|---|---|")
pictureBad = 0
for name in shots:
    if not os.path.exists(os.path.join(mx,name + ".png")):
        print("| %s | missing | | | | |" % name);continue
    bad,total,dx,dy,where = picture(name)
    p = dump(name)
    if bad: pictureBad += 1
    if bad or p or verbose:
        print("| %s | %d | %d | %d,%d | %s | %s |" % (name,bad,total,dx,dy,where,"; ".join(p)))
print("\n%d pictures, %d different\n" % (len(shots),pictureBad))

print("## Dumps (commands, ports)\n")
summary = {}
for name in dumps:
    if not os.path.exists(os.path.join(mx,name + ".vram")):
        p = ["missing"]
    else:
        p = dump(name)
    g = group(name)
    s = summary.setdefault(g,[0,0,[]])
    s[0] += 1
    if p:
        s[1] += 1
        s[2].append((name,p))
print("| group | tests | different |\n|---|---|---|")
for g,(n,bad,_) in summary.items():
    print("| %s | %d | %d |" % (g,n,bad))
print()
for g,(n,bad,lst) in summary.items():
    for name,p in lst[:3 if not verbose else 999]:
        print("- %s : %s" % (name,"; ".join(p)))
