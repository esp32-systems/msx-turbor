# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      z80gen.py
#       Purpose :   Generate the Z80's instruction decoders (the cases of its switches)
#       Date :      27th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 z80gen.py <directory>
#
#       Writes these files of switch cases, which z80_execute.h includes inside its switches :
#
#           z80_main.h      unprefixed instructions
#           z80_labels.h    a table of where each of those is
#           z80_index.h     DD and FD prefixed (IX or IY, as XY) : those that don't use HL,
#                           H, L or (HL) are not there, and run as unprefixed (default)
#           z80_cb.h        CB prefixed (and DD CB / FD CB, with the address worked out)
#           z80_ed.h        ED prefixed
#
#       The opcodes are decoded by their fields, x (bits 7-6), y (5-3), z (2-0), p (y >> 1)
#       and q (y & 1), as in "Decoding Z80 Opcodes" (Cristian Dinu, z80.info). Each case
#       ends with COST(T-states,opcodes fetched,bytes,the R800's extra cycles), with the extra
#       for a branch taken in TAKEN(), and for a block instruction that repeats in REPEATED().
#       z80_execute.h defines them, for the Z80 and for the R800.
#

import sys,os,re

CC = [ "!(F & FZ)","(F & FZ)","!(F & FC)","(F & FC)","!(F & FP)","(F & FP)","!(F & FS)","(F & FS)" ]
ALU = [ "ADD8","ADC8","SUB8","SBC8","AND8","XOR8","OR8","CP8" ]
ROT = [ "RLC8","RRC8","RL8","RR8","SLA8","SRA8","SLL8","SRL8" ]

class Generator(object):
    def __init__(self,indexed):
        self.indexed = indexed                                                      # DD/FD : HL is XY

    def hl(self):
        return "XY.w" if self.indexed else "HL"

    def reg(self,r,plain = False):
        """An 8 bit register : plain means H and L, even when indexed."""
        names = [ "B","C","D","E","H","L",None,"A" ]
        if r == 4 and self.indexed and not plain: return "XY.b.h"
        if r == 5 and self.indexed and not plain: return "XY.b.l"
        return names[r]

    def rp(self,p):
        return [ "BC","DE",self.hl(),"SP" ][p]

    def rp2(self,p):
        return [ "BC","DE",self.hl(),"AF" ][p]

    def address(self):
        """Code that sets ea to the (HL) or (XY+d) address."""
        if self.indexed:
            return "ea = (uint16_t)(XY.w + (int8_t)IMM());WZ = ea;"
        return "ea = HL;"

    def main(self,op):
        """The code and T-states of an unprefixed (or DD/FD) instruction, or None."""
        x,y,z = op >> 6,(op >> 3) & 7,op & 7
        p,q = y >> 1,y & 1
        ix = self.indexed
        uses = False                                                                # Uses HL, H, L or (HL)
        if x == 0:
            if z == 0:
                if ix: return None
                return [ ("",4),("EXAFAF();",4),
                         ("{ int8_t d = (int8_t)IMM();if (--B != 0) { BRANCH(d);WZ = PC;TAKEN(5); } }",8),
                         ("{ int8_t d = (int8_t)IMM();BRANCH(d);WZ = PC; }",12),
                         None,None,None,None ][y] or \
                       ("{ int8_t d = (int8_t)IMM();if (%s) { BRANCH(d);WZ = PC;TAKEN(5); } }" % CC[y-4],7)
            if z == 1:
                if q == 0:
                    if ix and p != 2: return None
                    return ("%s = IMM16();" % self.rp(p),10)
                return ("%s = ADD16(%s,%s);" % (self.hl(),self.hl(),self.rp(p)),11)
            if z == 2:
                code = [ [ ("WRITE(BC,A);WZ = ((BC + 1) & 0xFF) | (A << 8);",7),
                           ("WRITE(DE,A);WZ = ((DE + 1) & 0xFF) | (A << 8);",7),
                           ("ea = IMM16();WRITE16(ea,%s);WZ = ea + 1;" % self.hl(),16),
                           ("ea = IMM16();WRITE(ea,A);WZ = ((ea + 1) & 0xFF) | (A << 8);",13) ],
                         [ ("A = READ(BC);WZ = BC + 1;",7),
                           ("A = READ(DE);WZ = DE + 1;",7),
                           ("ea = IMM16();%s = READ16(ea);WZ = ea + 1;" % self.hl(),16),
                           ("ea = IMM16();A = READ(ea);WZ = ea + 1;",13) ] ][q][p]
                if ix and p != 2: return None
                return code
            if z == 3:
                if ix and p != 2: return None
                return ("%s%s;" % (self.rp(p),"++" if q == 0 else "--"),6)
            if z == 4 or z == 5:
                fn = "INC8" if z == 4 else "DEC8"
                if y == 6:
                    return ("%s{ uint8_t v = %s(READ(ea));WRITE(ea,v); }" % (self.address(),fn),11 + (8 if ix else 0))
                if ix and y not in [4,5]: return None
                return ("%s = %s(%s);" % (self.reg(y),fn,self.reg(y)),4)
            if z == 6:
                if y == 6:
                    return ("%sWRITE(ea,IMM());" % self.address(),10 + (5 if ix else 0))
                if ix and y not in [4,5]: return None
                return ("%s = IMM();" % self.reg(y),7)
            if z == 7:
                if ix: return None
                return ([ "RLCA();","RRCA();","RLA();","RRA();","DAA();","CPL();","SCF();","CCF();" ][y],4)
        if x == 1:
            if y == 6 and z == 6:
                return None if ix else ("HALT();",4)
            if y == 6:
                return ("%sWRITE(ea,%s);" % (self.address(),self.reg(z,True)),7 + (8 if ix else 0))
            if z == 6:
                return ("%s%s = READ(ea);" % (self.address(),self.reg(y,True)),7 + (8 if ix else 0))
            if ix and y not in [4,5] and z not in [4,5]: return None
            return ("%s = %s;" % (self.reg(y),self.reg(z)),4)
        if x == 2:
            if z == 6:
                return ("%s%s(READ(ea));" % (self.address(),ALU[y]),7 + (8 if ix else 0))
            if ix and z not in [4,5]: return None
            return ("%s(%s);" % (ALU[y],self.reg(z)),4)
        # x == 3
        if z == 0:
            return None if ix else ("if (%s) { ea = POP();JUMP(ea);WZ = ea;TAKEN(6); } else R800CYC(1);" % CC[y],5)
        if z == 1:
            if q == 0:
                if ix and p != 2: return None
                if p == 3: return None if ix else ("POPAF();",10)
                return ("%s = POP();" % self.rp2(p),10)
            if p == 0: return None if ix else ("ea = POP();JUMP(ea);WZ = ea;",10)
            if p == 1: return None if ix else ("EXX();",4)
            if p == 2: return ("FARJUMP(%s);" % self.hl(),4)
            return ("SP = %s;" % self.hl(),6)
        if z == 2:
            return None if ix else ("ea = IMM16();WZ = ea;if (%s) FARJUMP(ea);" % CC[y],10)
        if z == 3:
            if y == 4:
                return ("{ uint16_t v = READ16(SP);WRITE16(SP,%s);%s = v;WZ = v; }" % (self.hl(),self.hl()),19)
            if ix: return None
            return [ ("ea = IMM16();FARJUMP(ea);WZ = ea;",10),
                     None,
                     ("{ uint8_t n = IMM();OUTPORT((A << 8) | n,A);WZ = ((n + 1) & 0xFF) | (A << 8); }",11),
                     ("{ uint8_t n = IMM();WZ = ((A << 8) | n) + 1;A = INPORT((A << 8) | n); }",11),
                     None,
                     ("{ uint16_t t = DE;DE = HL;HL = t; }",4),
                     ("z80.iff1 = z80.iff2 = false;",4),
                     ("EI();",4) ][y]
        if z == 4:
            return None if ix else ("ea = IMM16();WZ = ea;if (%s) { PUSH(PC);JUMP(ea);TAKEN(7); }" % CC[y],10)
        if z == 5:
            if q == 0:
                if ix and p != 2: return None
                return ("PUSH(%s);" % self.rp2(p),11)
            if p == 0: return None if ix else ("ea = IMM16();PUSH(PC);JUMP(ea);WZ = ea;",17)
            return None                                                             # Prefixes, done elsewhere
        if z == 6:
            return None if ix else ("%s(IMM());" % ALU[y],7)
        return None if ix else ("PUSH(PC);FARJUMP(0x%02X);WZ = 0x%02X;" % (y * 8,y * 8),11)

    def cb(self,op):
        """CB prefixed (on r, or (HL)), the address in ea for (HL)."""
        x,y,z = op >> 6,(op >> 3) & 7,op & 7
        if z == 6:
            if x == 0: return ("WRITE(ea,%s(READ(ea)));" % ROT[y],15)
            if x == 1: return ("BITMEM(%d,READ(ea));" % y,12)
            if x == 2: return ("WRITE(ea,READ(ea) & 0x%02X);" % (0xFF ^ (1 << y)),15)
            return ("WRITE(ea,READ(ea) | 0x%02X);" % (1 << y),15)
        r = self.reg(z,True)
        if x == 0: return ("%s = %s(%s);" % (r,ROT[y],r),8)
        if x == 1: return ("BIT(%d,%s);" % (y,r),8)
        if x == 2: return ("%s &= 0x%02X;" % (r,0xFF ^ (1 << y)),8)
        return ("%s |= 0x%02X;" % (r,1 << y),8)

    def indexcb(self,op):
        """DD CB d op / FD CB d op : on (XY+d) in ea, copied to r too (unless it is (HL))."""
        x,y,z = op >> 6,(op >> 3) & 7,op & 7
        if x == 1: return ("BITMEM(%d,READ(ea));" % y,20)
        if x == 0: v = "%s(READ(ea))" % ROT[y]
        if x == 2: v = "READ(ea) & 0x%02X" % (0xFF ^ (1 << y))
        if x == 3: v = "READ(ea) | 0x%02X" % (1 << y)
        if z == 6: return ("WRITE(ea,%s);" % v,23)
        r = self.reg(z,True)
        return ("%s = %s;WRITE(ea,%s);" % (r,v,r),23)

    def ed(self,op):
        x,y,z = op >> 6,(op >> 3) & 7,op & 7
        p,q = y >> 1,y & 1
        if x == 1:
            if z == 0:
                if y == 6: return ("INC_FLAGS(INPORT(BC));WZ = BC + 1;",12)
                return ("%s = INC_FLAGS(INPORT(BC));WZ = BC + 1;" % self.reg(y),12)
            if z == 1:
                if y == 6: return ("OUTPORT(BC,0);WZ = BC + 1;",12)
                return ("OUTPORT(BC,%s);WZ = BC + 1;" % self.reg(y),12)
            if z == 2:
                return ("HL = %s(HL,%s);" % ("SBC16" if q == 0 else "ADC16",self.rp(p)),15)
            if z == 3:
                if q == 0: return ("ea = IMM16();WRITE16(ea,%s);WZ = ea + 1;" % self.rp(p),20)
                return ("ea = IMM16();%s = READ16(ea);WZ = ea + 1;" % self.rp(p),20)
            if z == 4: return ("NEG();",8)
            if z == 5: return ("RETN();",14)
            if z == 6: return ("IM(%d);" % [0,0,1,2,0,0,1,2][y],8)
            return [ ("z80.i = A;",9),("s->r = A;z80.r7 = A & 0x80;",9),
                     ("A = z80.i;LDAIR();",9),("A = (s->r & 0x7F) | z80.r7;LDAIR();",9),
                     ("RRD();",18),("RLD();",18),("",8),("",8) ][y]
        if x == 2 and z <= 3 and y >= 4:
            name = [ [ "LDI","CPI","INI","OUTI" ],[ "LDD","CPD","IND","OUTD" ],
                     [ "LDIR","CPIR","INIR","OTIR" ],[ "LDDR","CPDR","INDR","OTDR" ] ][y-4][z]
            if name in [ "CPIR","CPDR" ]:                                           # The R800 : 1 more to repeat.
                return ("{ int r = %s();REPEATED(r);if (r != 0) R800CYC(1); }" % name,16)
            return ("REPEATED(%s());" % name,16)
        return None

#
#       The R800 : cycles more (or fewer) than its accesses, page breaks and the adjustments
#       in the code (BRANCH(), FARJUMP()) give, by table ("main", "index", "cb", "indexcb",
#       "ed") and opcode. Worked out against openMSX (whose numbers are from a real FS-A1ST),
#       with the tests in tests/r800.
#
R800EXTRA = {}
for _op in [ 0x34,0x35 ]: R800EXTRA[("main",_op)] = 1                               # INC/DEC (HL) : read, modify, write
for _op in [ 0xC5,0xD5,0xE5,0xF5 ]: R800EXTRA[("main",_op)] = 1                     # PUSH
R800EXTRA[("main",0xF3)] = 1                                                        # DI
R800EXTRA[("main",0xE3)] = -1                                                       # EX (SP),HL
for _op in range(256):
    if (_op & 7) == 6 and (_op >> 6) != 1: R800EXTRA[("cb",_op)] = 1                # Rotate/shift/RES/SET (HL)
    if (_op >> 6) != 1 and not (0x30 <= _op <= 0x37): R800EXTRA[("indexcb",_op)] = 1   # The same on (XY+d) : not
                                                                                    # BIT, nor 30-37 (as openMSX).
for _op in [ 0x46,0x4E,0x56,0x5E,0x66,0x6E,0x7E,0x70,0x71,0x72,0x73,0x74,0x75,0x77 ]:
    R800EXTRA[("index",_op)] = 1                                                    # LD to/from (XY+d)
for _op in range(0x86,0xC0,8): R800EXTRA[("index",_op)] = 1                         # ALU (XY+d)
R800EXTRA[("index",0x34)] = R800EXTRA[("index",0x35)] = 2                           # INC/DEC (XY+d)
R800EXTRA[("index",0xE5)] = 1                                                       # PUSH XY
R800EXTRA[("index",0xE3)] = -1                                                      # EX (SP),XY
for _op in [ 0x67,0x6F,0xA1,0xA9 ]: R800EXTRA[("ed",_op)] = 1                       # RRD, RLD, CPI, CPD
for _op in [ 0xB1,0xB9 ]: R800EXTRA[("ed",_op)] = 1                                 # CPIR, CPDR (and 1 more to repeat)
for _op in [ 0x77,0x7F ]: R800EXTRA[("ed",_op)] = -1                                # (ED NOPs)

def bytesOf(code):
    return len(re.findall(r"IMM\(",code)) + 2 * len(re.findall(r"IMM16\(",code))

def write(fileName,title,cases,table,opcodes,length,form = "case 0x%02X: %s COST(%d,%d,%d,%d);break;\n"):
    """Write a file of cases, whose opcodes have opcodes fetched, and are length bytes without their operands."""
    with open(fileName,"w") as h:
        h.write("//\n//      %s : made by scripts/z80gen.py, do not edit.\n//\n" % title)
        for op,code in cases:
            if code is not None:
                h.write(form % (op,code[0],code[1],opcodes,length + bytesOf(code[0]),R800EXTRA.get((table,op),0)))

out = sys.argv[1] if len(sys.argv) > 1 else "."
plain,index = Generator(False),Generator(True)
write(os.path.join(out,"z80_main.h"),"Unprefixed instructions",[ (op,plain.main(op)) for op in range(256) ],"main",1,1,
      "OP(0x%02X) %s COST(%d,%d,%d,%d);NEXT;\n")
with open(os.path.join(out,"z80_labels.h"),"w") as h:
    h.write("//\n//      Where each unprefixed instruction is : made by scripts/z80gen.py, do not edit.\n//\n")
    for op in range(0,256,8):
        h.write(",".join("&&op_0x%02X" % n for n in range(op,op + 8)) + ("," if op < 248 else "") + "\n")
write(os.path.join(out,"z80_index.h"),"DD/FD prefixed instructions (the prefix's 4 T-states included)",
      [ (op,(lambda c: None if c is None else (c[0],c[1] + 4))(index.main(op))) for op in range(256) ],"index",2,2)
write(os.path.join(out,"z80_cb.h"),"CB prefixed instructions",[ (op,plain.cb(op)) for op in range(256) ],"cb",2,2)
write(os.path.join(out,"z80_indexcb.h"),"DD CB / FD CB prefixed instructions",[ (op,plain.indexcb(op)) for op in range(256) ],"indexcb",2,4)
write(os.path.join(out,"z80_ed.h"),"ED prefixed instructions",[ (op,plain.ed(op)) for op in range(256) ],"ed",2,2)
