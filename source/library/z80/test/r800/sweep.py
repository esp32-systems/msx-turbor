# *******************************************************************************************
#
#       Name :      sweep.py
#       Purpose :   The R800 timing tests : (nearly) every instruction in a loop, in batches
#       Date :      18th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************

# The R800 instruction sweep : a test for (nearly) every instruction, in batches of 64.
import json,sys
import os
src=open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'../../../../scripts/z80gen.py')).read().split('R800EXTRA = {')[0]
g={}; exec(src,g)
plain,index=g['Generator'](False),g['Generator'](True)
N=1000; D=0xC800
def le(v): return [v&255,v>>8]
N1={0x06,0x0E,0x16,0x1E,0x26,0x2E,0x36,0x3E,0xC6,0xCE,0xD6,0xDE,0xE6,0xEE,0xF6,0xFE,0xDB,0x10,0x18,0x20,0x28,0x30,0x38}
N2={0x01,0x11,0x21,0x22,0x2A,0x32,0x3A}
def operands(op):
    if op==0xDB: return [0xA8]
    if op in N1: return [0]
    if op in N2: return le(D)
    return []
T=[]   # (name, table, op, bodybytes-as-function(X), share)
def add(name,table,op,body): T.append((name,table,op,body))
# unprefixed
skip={0x31,0x76,0xD3,0xD9,0xE9,0xF9,0xFB,0xE3,0x33,0x3B}|set(range(0xC7,0x100,8))|{0xCB,0xDD,0xED,0xFD}
for op in range(256):
    if op in skip or plain.main(op) is None: continue
    if (op&0xCF)==0xC1: add('POP %02X'%op,'main',op,lambda X,op=op:[op+4,op]); continue  # PUSH;POP : on POP
    if (op&0xCF)==0xC5: add('PUSH %02X'%op,'main',op,lambda X,op=op:[op,op-4]); continue # PUSH;POP : on PUSH
    if op==0xC3 or (op&0xC7)==0xC2: add('JP %02X'%op,'main',op,lambda X,op=op,:None); continue
    if op==0xCD or (op&0xC7)==0xC4: add('CALL %02X'%op,'main',op,lambda X,op=op:[op]+le(X+0x70)); continue
    if op==0xC9 or (op&0xC7)==0xC0: add('RET %02X'%op,'main',op,lambda X,op=op:[0xCD]+le(X+0x70)); continue
    add('%02X'%op,'main',op,lambda X,op=op:[op]+operands(op))
add('EX (SP),HL x2','main',0xE3,lambda X:[0xE3,0xE3])
add('INC SP:DEC SP','main',0x33,lambda X:[0x33,0x3B])
add('LD HL,next:JP (HL)','main',0xE9,lambda X:None)
# CB, DD CB
for op in range(256): add('CB %02X'%op,'cb',op,lambda X,op=op:[0xCB,op])
for op in range(256): add('DDCB %02X'%op,'indexcb',op,lambda X,op=op:[0xDD,0xCB,0x00,op])
# DD
for op in range(256):
    if op in {0xE9,0xF9,0xE3,0xE5,0xE1,0xCB} or index.main(op) is None: continue
    ops=operands(op)
    c=index.main(op)[0]
    if 'ea = (uint16_t)(XY.w' in c: ops=[0]+(ops[:1] if op==0x36 else ops)   # displacement first
    add('DD %02X'%op,'index',op,lambda X,op=op,ops=ops:[0xDD,op]+ops)
add('DD PUSH:POP','index',0xE5,lambda X:[0xDD,0xE5,0xDD,0xE1])
add('DD EX (SP) x2','index',0xE3,lambda X:[0xDD,0xE3,0xDD,0xE3])
# ED
for op in range(256):
    c=plain.ed(op)
    if c is None: continue
    x,y,z=op>>6,(op>>3)&7,op&7
    if x==1 and z in (0,1,5,6): continue            # I/O (C), RETN/RETI, IM
    if op==0x7B: continue                           # LD SP,(nn)
    if x==2 and (z>=2 or y>=6): continue            # INI.. OUTI.., and the repeats (below)
    ops=le(D) if (x==1 and z==3) else []
    add('ED %02X'%op,'ed',op,lambda X,op=op,ops=ops:[0xED,op]+ops)
for op in (0xB0,0xB8,0xB1,0xB9): add('LD BC,3:ED %02X'%op,'ed',op,lambda X,op=op:[0x01,3,0,0xED,op])
add('LD BC,3','base',0,lambda X:[0x01,3,0])
for op in (0xC1,0xC9,0xD1,0xD9,0xC3,0xF3): add('ED %02X MUL'%op,'ed',op,lambda X,op=op:[0xED,op])
add('empty','base',0,lambda X:[])
def build(tests):
    mem={}; out=[]
    for k,(name,table,op,bodyf) in enumerate(tests):
        X=0xA000+0x80*k
        head=[0xF3,0xD9,0x01]+le(N)+[0xD9]
        loop=X+len(head)
        tail0=[0x21]+le(D)+[0x11]+le(D)+[0x01]+le(D)+[0xDD,0x21]+le(D)+[0xFD,0x21]+le(D)
        at=loop+len(tail0)
        b=bodyf(X)
        if b is None:
            if name.startswith('JP'): b=[op]+le(at+3)
            else: b=[0x21]+le(at+4)+[0xE9]
        code=head+tail0+b+[0xD9,0x0B,0x78,0xB1,0xD9]
        jr=len(code)+2-(loop-X)
        code+=[0x20,(256-jr)&255]
        end=X+len(code); code+=[0xFB,0xC9]
        assert len(code)<0x70
        for j,v in enumerate(code): mem[X+j]=v
        if name.startswith('CALL'): mem[X+0x70]=0xC9
        if name.startswith('RET'): mem[X+0x70]=op; mem[X+0x71]=0xC9
        out.append(dict(name=name,table=table,op=op,start=X,end=end))
    drv=[]
    for o in out: drv+=[0xCD]+le(o['start'])
    drv+=[0xC9]
    for j,v in enumerate(drv): mem[0x9E00+j]=v
    for a in range(D,D+0x100): mem[a]=0
    return mem,out
B=64
batches=[T[i:i+B] for i in range(0,len(T),B)]
for i,bt in enumerate(batches):
    mem,out=build(bt)
    json.dump(dict(mem={str(k):v for k,v in mem.items()},tests=out,n=N),open(os.path.join(sys.argv[1],'sweep%02d.json'%i),'w'))
print(len(T),'tests in',len(batches),'batches')
