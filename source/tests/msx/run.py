# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      run.py
#       Purpose :   Check the processors, memory, video, sound, keys, cartridges, tapes and serial port.
#       Date :      27th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 run.py      It needs build/msx. The first part needs no ROMs : it makes some of its own, which are programs that
#                           look at the machine. The second part starts each machine's BASIC, and leaves out those whose ROMs
#                           aren't in build/roms/msx-turbor.
#
# *******************************************************************************************
# *******************************************************************************************

import os,shutil,socket,struct,subprocess,sys,tempfile,time,wave

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0,os.path.join(HERE,"../../scripts"))
import control
BUILD = os.path.join(HERE,"../../../build")
PROGRAM = os.path.join(BUILD,"msx" + (".exe" if os.name == "nt" else ""))
CLOCK = 3579545
wrong = 0

def Check(name,ok,why = ""):
    global wrong
    wrong += not ok
    print("{0:<60} {1} {2}".format(name,"ok" if ok else "WRONG","" if ok else why))

def Command(storage,frames,*options):
    return [ PROGRAM,"-storage",storage,"-headless","-speed","0","-frames",str(frames),"-dump",os.path.join(storage,"dump"),
             "-screenshot",os.path.join(storage,"shot"),"-wav",os.path.join(storage,"sound.wav"),*options ]

def Run(storage,frames,*options):                                               # The 64K that the processor sees, at the end
    out = subprocess.run(Command(storage,frames,*options),stdout = subprocess.PIPE,stderr = subprocess.STDOUT)
    if out.returncode != 0: sys.exit(out.stdout.decode("latin1") + "It didn't run")
    return open(os.path.join(storage,"dump"),"rb").read()

def Hertz(storage,skip = 0.5):
    with wave.open(os.path.join(storage,"sound.wav")) as w:
        rate = w.getframerate();sound = struct.unpack("<{0}h".format(w.getnframes()),w.readframes(w.getnframes()))[int(skip * rate):]
    middle = (max(sound) + min(sound)) / 2
    ups = [ i for i in range(1,len(sound)) if sound[i - 1] < middle <= sound[i] ]
    return rate * (len(ups) - 1) / (ups[-1] - ups[0]) if len(ups) > 1 else 0

# *******************************************************************************************
#
#       A few instructions, to write programs with. They start at 0, with RAM at $C000.
#
# *******************************************************************************************

def W(n): return bytes((n & 0xFF,n >> 8))
def LDA(n): return bytes((0x3E,n))
def LDHL(n): return b"\x21" + W(n)
def LDDE(n): return b"\x11" + W(n)
def LDBC(n): return b"\x01" + W(n)
def Out(port,n): return LDA(n) + bytes((0xD3,port))
def In(port): return bytes((0xDB,port))
def Store(a): return b"\x32" + W(a)
def Load(a): return b"\x3A" + W(a)
def Poke(a,n): return LDA(n) + Store(a)
def Copy(a,to): return Load(a) + Store(to)
def Call(a): return b"\xCD" + W(a)
def VDP(r,n): return Out(0x99,n) + Out(0x99,0x80 | r)
def VRAM(a,data): return Out(0x99,a & 0xFF) + Out(0x99,0x40 | (a >> 8)) + b"".join(Out(0x98,n) for n in data)
def PSG(r,n): return Out(0xA0,r) + Out(0xA1,n)
STOP = b"\x18\xFE"

def Slots(p0,p1,p2,p3): return Out(0xA8,p0 | (p1 << 2) | (p2 << 4) | (p3 << 6))

SIZES = { "msx1":{ "msx1.rom":0x8000 },
          "msx2":{ "msx2.rom":0x8000,"msx2sub.rom":0x4000,"msx2disk.rom":0x4000 },
          "msx2+":{ "msx2p.rom":0x8000,"msx2psub.rom":0x4000,"msx2pdisk.rom":0x4000 } }

def Machine(work,machine,code):                                                 # Our own ROM, in the BIOS's place
    start = b"\xF3\x31\x00\xF0"                                                 # DI, LD SP,$F000
    if machine == "msx1": start += Slots(0,0,0,2)
    else: start += Slots(0,0,0,3) + Poke(0xFFFF,0x80 if machine == "msx2" else 0x00)    # Its memory is in 3-2, or 3-0
    data = (start + code + STOP)
    if len(data) > 0xC0: data = start + b"\xC3" + W(0x200) + bytes(0x200 - len(start) - 3) + code + STOP
    data = bytearray(data.ljust(0x8000,b"\0"))
    for a in range(0xE1,0xF3,3): data[a:a + 3] = b"\xC3\0\0"                    # The tape routines' places
    folder = os.path.join(work,"systems/roms/msx-turbor")
    os.makedirs(folder,exist_ok = True)
    for name,size in SIZES[machine].items():
        with open(os.path.join(folder,name),"wb") as f: f.write(bytes(data) if size == 0x8000 else bytes(size))

# *******************************************************************************************
#
#                                   Part 1 : programs of our own
#
# *******************************************************************************************

def Processor(work):
    frame = { "msx1":(3 + 1,313),"msx2":(3 + 1,262),"msx2+":(3 + 1,262) }
    #       Count loops of 32 T-states (with the MSX's waits) for ten frames. Status 0's bit 7 comes once in each.
    wait = In(0x99) + b"\xB7\xF2"                                               # OR A, JP P,wait
    for machine,r800 in (("msx1",False),("msx2",False),("msx2",True)):
        code = VDP(1,0x40) + (VDP(9,0) if machine == "msx2" else b"")
        base = 0x200
        code += In(0x99) + LDBC(0)
        a = base + len(code);code += wait + W(a)
        code += b"\x26\x0A"                                                     # LD H,10
        a = base + len(code);code += b"\x03\xDB\x99\xB7\xF2" + W(a) + b"\x25\xC2" + W(a)   # INC BC, IN, OR A, JP P, DEC H, JP NZ
        code += b"\xED\x43" + W(0xC000) + bytes(0xC0)
        Machine(work,machine,code)
        got = struct.unpack("<H",Run(work,40,"-machine",machine,*([ "-r800" ] if r800 else []))[0xC000:0xC002])[0]
        lines = 313 if machine == "msx1" else 262
        want = 10 * lines * 228 / (7 + 12 + 5 + 11)
        if r800: Check("{0}, with an R800, is quicker : {1:.1f} times".format(machine.upper(),got / want),1.2 < got / want < 6,str(got))
        else: Check("{0} : the Z80's speed, against the interrupts".format(machine.upper()),abs(got / want - 1) < 0.01,"{0}, not {1:.0f}".format(got,want))
    code = LDA(200) + b"\x06\x64" + b"\xED\xC1" + b"\x22" + W(0xC000)           # MULUB A,B
    code += LDHL(1234) + LDBC(4321) + b"\xED\xC3" + b"\x22" + W(0xC002) + b"\xED\x53" + W(0xC004)  # MULUW HL,BC
    Machine(work,"msx2",code)
    got = struct.unpack("<HHH",Run(work,10,"-machine","msx2","-r800")[0xC000:0xC006])
    Check("The R800 multiplies",got == (20000,(1234 * 4321) & 0xFFFF,(1234 * 4321) >> 16),str(got))

def Memory(work):
    code = b"".join(Out(0xFE,n) + Poke(0x8000 + n,n + 1) for n in range(8)) # The mapper, at $8000
    code = Slots(0,0,3,3) + Poke(0xFFFF,0xA0) + Poke(0xC000,0x55) + code
    code += b"".join(Out(0xFE,n) + Copy(0x8000 + n,0xC010 + n) for n in range(8)) + Copy(0xFFFF,0xC001)
    Machine(work,"msx2",code)
    got = Run(work,10,"-machine","msx2")[0xC000:0xC018]
    #       ($C000 is block 0 as well, so its 55 has gone.)
    Check("The MSX2's memory mapper, and its slots",got[0] == 1 and got[1] == 0x5F and got[0x10:] == bytes(range(1,9)),got.hex())
    got = Run(work,10,"-machine","msx2","-memory","512")[0xC000:0xC018]
    Check("and with 512K",got[0x10:] == bytes(range(1,9)),got.hex())

def Video(work):                                                                # Screen 5, a line drawn by the command engine, and read
    code = VDP(0,6) + VDP(1,0x40) + VDP(2,0x1F) + VDP(8,0x0A) + VDP(9,0) + VDP(7,0)
    code += b"".join(VDP(r,n) for r,n in ((36,0),(37,0),(38,0),(39,0),(40,0),(41,1),(42,16),(43,0),(44,0x77),(45,0),(46,0xC0))) # HMMV 256x16
    code += VDP(14,0) + LDBC(0) + b"\x0B\x78\xB1\x20\xFB"                       # Wait for it
    code += Out(0x99,0) + Out(0x99,0) + In(0x98) + Store(0xC000) + VDP(14,0) + Out(0x99,0xFF) + Out(0x99,0x07) + In(0x98) + Store(0xC001)
    code += In(0x98) + Store(0xC002)
    Machine(work,"msx2",code)
    got = Run(work,100,"-machine","msx2")[0xC000:0xC003]
    data = open(os.path.join(work,"shot"),"rb").read()
    head = data.split(b"\n",3);width,height = map(int,head[1].split());pixels = head[3]
    def Lines(): return sum(pixels[(y * width + width // 2) * 3:][:3] != pixels[(height * 3 // 4 * width + width // 2) * 3:][:3] for y in range(height))
    Check("The V9958 fills a rectangle",got == b"\x77\x77\x00",got.hex())
    Check("and shows it : 16 lines",44 <= Lines() <= 52,str(Lines()))
    #       The MSX1's older chip has one place for an address and a register's value, and its R3 masks screen 2's patterns.
    #       The later ones do neither. Here characters 8 and 9 are 0 and 1, if the patterns are masked.
    code = VDP(0,2) + VDP(1,0x80) + VDP(2,6) + VDP(3,0x80) + VDP(4,0) + VDP(5,0x36) + VDP(6,7) + VDP(7,1)
    code += VRAM(0x1800,[ 8,9 ]) + VRAM(0x1B00,[ 0xD0 ]) + VRAM(0,[ 0xFF ] * 8 + [ 0 ] * 8) + VRAM(0x40,[ 0 ] * 8 + [ 0xFF ] * 8) + VRAM(0x2000,[ 0x64 ] * 16)
    code += VRAM(0x0701,[ 0 ]) + VRAM(0x1234,[ 0 ]) + VRAM(0x1234,[]) + VDP(7,1) + Out(0x98,0x99)
    code += b"".join(Out(0x99,a & 0xFF) + Out(0x99,a >> 8) + In(0x98) + Store(to) for a,to in ((0x0701,0xC000),(0x1234,0xC001))) + VDP(1,0xC0)
    for machine,address,first in (("msx1",b"\x99\0","6"),("msx2",b"\0\x99","4")):
        Machine(work,machine,code)
        got = Run(work,60,"-machine",machine)[0xC000:0xC002]
        data = open(os.path.join(work,"shot"),"rb").read()
        row = data.split(b"\n",3)[3][(24 * 3 + 10) * 1280 * 3:][:1280 * 3]
        seen = [ row[x * 3:x * 3 + 3] for x in range(0,1280,2) ]
        reds = [ n for n,c in enumerate(seen) if c[0] > c[2] + 50 ];blues = [ n for n,c in enumerate(seen) if c[2] > c[0] + 50 ]
        Check(machine.upper() + " : writing a video register " + ("moves" if machine == "msx1" else "doesn't move") + " the address",got == address,got.hex())
        Check("and R3 " + ("masks" if machine == "msx1" else "doesn't mask") + " the patterns",reds != [] and blues != [] and (reds[0] < blues[0]) == (first == "6"),
              str((reds[:1],blues[:1])))

def Sound(work):
    code = PSG(0,254) + PSG(1,0) + PSG(7,0xBE) + PSG(8,15)
    Machine(work,"msx1",code)
    Run(work,150,"-machine","msx1")
    want = CLOCK / 32 / 254
    Check("The PSG's note",abs(Hertz(work) / want - 1) < 0.005,"{0:.1f}Hz, not {1:.1f}".format(Hertz(work),want))
    def FM(r,n): return Out(0x7C,r) + b"\xE3\xE3" + Out(0x7D,n) + b"\xE3" * 8
    code = FM(0x30,0x30) + FM(0x10,290 & 0xFF) + FM(0x20,0x10 | (4 << 1) | (290 >> 8))
    Machine(work,"msx2+",code)
    Run(work,150,"-machine","msx2+")
    want = 290 * (CLOCK / 72) * (1 << 4) / (1 << 19)
    Check("The YM2413's note",abs(Hertz(work) / want - 1) < 0.01 or abs(Hertz(work) / want / 2 - 1) < 0.01,"{0:.1f}Hz, not {1:.1f}".format(Hertz(work),want))

#
#       Cartridges whose 8K banks start with their number, and what is seen after switching some.
#
TAGS = [ ("Plain",4,[],(0,1,2,3)),
         ("Konami",32,[(0x6000,5),(0x8000,6),(0xA000,7)],(0,5,6,7)),
         ("KonamiSCC",32,[(0x5000,4),(0x7000,5),(0x9000,6),(0xB000,7)],(4,5,6,7)),
         ("ASCII8",32,[(0x6000,4),(0x6800,5),(0x7000,6),(0x7800,7)],(4,5,6,7)),
         ("ASCII16",32,[(0x6000,3),(0x7000,5)],(6,7,10,11)),
         ("ASCII8SRAM8",32,[(0x6000,4),(0x6800,5),(0x7000,6)],(4,5,6,0)),
         ("Koei",32,[(0x6000,4),(0x6800,5),(0x7000,6)],(4,5,6,0)),
         ("Wizardry",32,[(0x6000,4),(0x6800,5),(0x7000,6)],(4,5,6,0)),
         ("ASCII16SRAM2",16,[(0x6000,3)],(6,7,0,1)),
         ("RType",48,[(0x7000,2)],(0x2E,0x2F,4,5)),
         ("GameMaster2",16,[(0x6000,3),(0x8000,4)],(0,3,4,3)),
         ("CrossBlaim",8,[(0x4045,3)],(0,1,6,7)),
         ("HarryFox",8,[(0x6000,1),(0x7000,1)],(4,5,6,7)),
         ("DOS2",8,[(0x6000,2)],(4,5,None,None)) ]

def Cartridges(work):
    for tag,banks,writes,want in TAGS:
        code = Slots(0,1,1,2) + b"".join(Poke(a,n) for a,n in writes) + b"".join(Copy(a,0xC000 + i) for i,a in enumerate((0x4002,0x6002,0x8002,0xA002)))
        Machine(work,"msx1",code)
        cart = os.path.join(work,"test [{0}].rom".format(tag))
        with open(cart,"wb") as f:
            for n in range(banks): f.write((b"AB" + bytes((n,0x40)) + bytes(6)).ljust(0x2000,bytes((n,))) if n == 0 else bytes((n,)) * 0x2000)
        got = Run(work,10,"-machine","msx1","-cart",cart)[0xC000:0xC004]
        Check("A cartridge : " + tag,all(w is None or w == g for w,g in zip(want,got)),got.hex())
    #       Battery memory : written, kept in its file, and there the next time.
    cart = os.path.join(work,"test [ASCII8SRAM8].rom")
    Machine(work,"msx1",Slots(0,1,1,2) + Poke(0x7000,0x80) + Poke(0x7000,0x20) + Poke(0x8000,0x5A) + Poke(0x9FFF,0xA5))
    Run(work,100,"-machine","msx1","-cart",cart)
    Machine(work,"msx1",Slots(0,1,1,2) + Poke(0x7800,0x20) + Copy(0xA000,0xC000) + Copy(0xBFFF,0xC001))
    got = Run(work,10,"-machine","msx1","-cart",cart)[0xC000:0xC002]
    Check("Its battery memory is kept",got == b"\x5A\xA5",got.hex())
    #       The SCC : a square wave.
    code = Slots(0,1,1,2) + Poke(0x9000,0x3F) + b"".join(Poke(0x9800 + i,0x7F if i < 16 else 0x81) for i in range(32))
    code += Poke(0x9880,254) + Poke(0x9881,0) + Poke(0x988A,15) + Poke(0x988F,1)
    Machine(work,"msx1",code)
    Run(work,150,"-machine","msx1","-cart",os.path.join(work,"test [KonamiSCC].rom"))
    want = CLOCK / 32 / 255
    Check("The SCC's note",abs(Hertz(work) / want - 1) < 0.005,"{0:.1f}Hz, not {1:.1f}".format(Hertz(work),want))

MARK = bytes((0x1F,0xA6,0xDE,0xBA,0xCC,0x13,0x7D,0x74))

def Wave(name,data,rate = 22050):                                               # As a recording : a second of silence, a header, the bytes
    out = bytearray(b"\x80" * rate);at = [ float(rate) ];up = [ True ]
    def Half(hertz):
        at[0] += rate / hertz / 2
        while len(out) < at[0]: out.append(200 if up[0] else 56)
        up[0] = not up[0]
    for i in range(8000): Half(2400)
    for byte in data:
        for bit in range(11):
            one = ((byte << 1) | 0x600) >> bit & 1
            for i in range(4 if one else 2): Half(2400 if one else 1200)
    out += b"\x80" * rate
    with wave.open(name,"wb") as w: w.setnchannels(1);w.setsampwidth(1);w.setframerate(rate);w.writeframes(bytes(out))

def Tapes(work):
    data = bytes((n * 73 + 5) & 0xFF for n in range(32))
    cas,wav = os.path.join(work,"tape.cas"),os.path.join(work,"tape.wav")
    with open(cas,"wb") as f: f.write(MARK + data)
    Wave(wav,data)
    code = Call(0xE1) + LDHL(0xC000) + b"\x06\x20" + b"\xE5\xC5" + Call(0xE4) + b"\xC1\xE1\x77\x23\x10\xF5" + b"\x9F" + Store(0xC040) + Call(0xE7)
    for machine in ("msx1","msx2+"):
        Machine(work,machine,code)
        for name in (cas,wav):
            got = Run(work,10,"-machine",machine,"-tape",name)[0xC000:0xC041]
            Check("{0} : a {1}, by the BIOS's routines".format(machine.upper(),name[-4:]),got[:32] == data and got[32:] == bytes(33),got.hex())
    #       As a program's own loader sees it : the motor on, and how many times the signal changes in 32768 looks.
    code = Out(0xAB,0x08) + Out(0xA0,14) + LDBC(0x8000) + LDHL(0) + LDDE(0)
    code += b"\xDB\xA2\xE6\x80\xBB\x28\x02\x5F\x23\x0B\x78\xB1\x20\xF2" + b"\x22" + W(0xC000)
    with open(cas,"wb") as f: f.write(MARK + b"\xEA" * 10 + data)
    code = Out(0xAB,0x08) + Out(0xA0,14) + LDBC(0) + b"\x0B\x78\xB1\x20\xFB" + (LDBC(0) + b"\x0B\x78\xB1\x20\xFB") * 3 + code
    Machine(work,"msx1",code)
    for more in ([],[ "-realtape" ]):
        got = struct.unpack("<H",Run(work,150,"-machine","msx1","-tape",cas,*more)[0xC000:0xC002])[0]
        seconds = 32768 * (12 + 8 + 5 + 13 + 7 + 5 + 5 + 13) / CLOCK
        Check("The signal, read by a program{0}".format(", at real speed" if more else ""),abs(got / seconds / 4800 - 1) < 0.02,"{0:.0f} changes a second".format(got / seconds))
    code = Call(0xEA) + b"".join(LDA(n) + Call(0xED) for n in data[:8]) + Call(0xF0)
    Machine(work,"msx1",code)
    saved = os.path.join(work,"saved.cas")
    Run(work,10,"-machine","msx1")
    got = open(saved,"rb").read() if os.path.exists(saved) else b""
    Check("Saving to a tape",got == MARK + data[:8],got.hex())

def Keys(work):                                                                 # What is pressed on each row, at any time
    code = b"";base = 0x200
    loop = b"".join(Out(0xAA,row) + In(0xA9) + b"\x2F\x47" + Load(0xC000 + row) + b"\xB0" + Store(0xC000 + row) for row in range(11))
    code = b"".join(Poke(0xC000 + row,0) for row in range(11));at = base + len(code)
    code += loop + b"\xC3" + W(at)
    Machine(work,"msx1",code)
    got = Run(work,100,"-machine","msx1","-typeat","10","-type","aZ1")[0xC000:0xC00B]
    want = { 0:0x02,2:0x40,5:0x80,6:0x01 }                                      # 1, A, Z and SHIFT
    Check("Keys",all(got[r] == want.get(r,0) for r in range(9)),got.hex())

def Serial(work):
    with socket.socket() as s:
        if s.connect_ex(("127.0.0.1",6511)) == 0: print("The RS-232 : left out, as something else is using port 6511");return
    base = 0x200
    code = Out(0x87,0x36) + Out(0x84,12) + Out(0x84,0) + Out(0x87,0x76) + Out(0x85,12) + Out(0x85,0)    # 9600 baud
    code += Out(0x81,0) * 3 + Out(0x81,0x40) + Out(0x81,0x4E) + Out(0x81,0x37)
    a = base + len(code);code += In(0x81) + b"\xE6\x02\xCA" + W(a) + In(0x80) + b"\x3C\xD3\x80\xC3" + W(a)  # Send back each, plus one
    Machine(work,"msx1",code)
    cart = os.path.join(work,"serial [RS232].rom")
    with open(cart,"wb") as f: f.write(b"AB".ljust(0x4000,b"\0"))
    command = Command(work,600,"-machine","msx1","-cart",cart,"-uart");command[command.index("-speed") + 1] = "4"
    p = subprocess.Popen(command,stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
    got = b""
    try:
        for i in range(50):
            time.sleep(0.05)
            try: s = socket.create_connection(("127.0.0.1",6511),1);break
            except OSError: pass
        s.settimeout(3);time.sleep(0.3);s.sendall(b"GDKKN");
        while len(got) < 5: got += s.recv(10) or sys.exit("The link closed")
        s.close()
    except OSError as e: got += str(e).encode()
    p.kill();p.wait()
    Check("The RS-232",got == b"HELLO",repr(got))

class Dialler:                                                                  # An MSX that sends what is poked in its memory to
    LEFT,CAME,NEXT,SEND,RECEIVE = 0xC000,0xC002,0xC004,0xC100,0xD000            # the RS-232, and keeps what comes
    def __init__(self,work):
        base = 0x200
        code = Out(0x87,0x76) + Out(0x85,6) + Out(0x85,0) + Out(0x81,0) * 3 + Out(0x81,0x40) + Out(0x81,0x4E) + Out(0x81,0x37)     # 19200 baud
        code += Poke(self.LEFT,0) + LDHL(self.RECEIVE) + b"\x22" + W(self.CAME) + LDHL(self.SEND) + b"\x22" + W(self.NEXT)
        loop = base + len(code)
        take = In(0x80) + b"\x2A" + W(self.CAME) + b"\x77\x23\x22" + W(self.CAME)
        code += In(0x82) + Store(0xC006) + In(0x81) + b"\xE6\x02\x28" + bytes((len(take),)) + take
        code += Load(self.LEFT) + b"\xB7\xCA" + W(loop) + b"\x2A" + W(self.NEXT) + b"\x7E\xD3\x80\x23\x22" + W(self.NEXT) + LDHL(self.LEFT) + b"\x35\xC3" + W(loop)
        Machine(work,"msx1",code + bytes(0xC0))                                     # (It is only put at $200 if it is long)
        cart = os.path.join(work,"serial [RS232].rom")
        with open(cart,"wb") as f: f.write(b"AB".ljust(0x4000,b"\0"))
        with socket.socket() as s: s.bind(("127.0.0.1",0));port = str(s.getsockname()[1])
        self.process = subprocess.Popen([ PROGRAM,"-storage",work,"-headless","-speed","4","-machine","msx1","-cart",cart,"-modem","-control",port ],
                                        stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
        for i in range(50):
            time.sleep(0.1)
            try: self.link = control.Link("tcp:127.0.0.1:" + port);break
            except (OSError,control.ControlError): pass
        time.sleep(0.3);self.seen = self.RECEIVE
    def Close(self): self.process.kill();self.process.wait()
    def Send(self,data):
        control.WriteMemory(self.link,self.SEND,data);control.WriteMemory(self.link,self.NEXT,W(self.SEND))
        control.WriteMemory(self.link,self.LEFT,bytes((len(data),)))
    def Get(self,end,seconds = 8):                                              # What has come since the last time, once it ends so
        start = time.time()
        while True:
            now = struct.unpack("<H",control.ReadMemory(self.link,self.CAME,2))[0]
            got = control.ReadMemory(self.link,self.seen,now - self.seen) if now > self.seen else b""
            if got.endswith(end) or time.time() - start > seconds: self.seen = now;return got
            time.sleep(0.02)
    def Ask(self,line,end = b"\r\nOK\r\n"): self.Send(line + b"\r");return self.Get(end)
    def Carrier(self): return control.ReadMemory(self.link,0xC006,1)[0] & 1 == 0

def Modem(work):
    host = socket.create_server(("127.0.0.1",0));port = host.getsockname()[1];host.settimeout(8)
    with socket.socket() as s: s.bind(("127.0.0.1",0));closed = s.getsockname()[1]
    m = Dialler(work)
    def Same(name,got,want): Check("The modem : " + name,got == want,repr(got))
    try:
        Same("it answers",m.Ask(b"at"),b"at\r\r\nOK\r\n")
        Same("no echo",(m.Ask(b"ATE0"),m.Ask(b"AT"))[1],b"\r\nOK\r\n")
        Same("a register",(m.Ask(b"ATS7=33"),m.Ask(b"ATS7?"))[1],b"\r\n033\r\n\r\nOK\r\n")
        Same("a mistake",m.Ask(b"AT*",b"ERROR\r\n"),b"\r\nERROR\r\n")
        Same("a backspace",m.Ask(b"AT*\x08"),b"\r\nOK\r\n")
        Same("numbers",(m.Ask(b"ATV0",b"0\r"),m.Ask(b"ATV1"))[0],b"0\r")
        Same("nobody there",m.Ask(b"ATDT127.0.0.1:%d" % closed,b"NO CARRIER\r\n"),b"\r\nNO CARRIER\r\n")
        Same("no carrier yet",m.Carrier(),False)
        Same("it dials",m.Ask(b"ATDT 127.0.0.1:%d" % port,b"CONNECT\r\n"),b"\r\nCONNECT\r\n")
        call = host.accept()[0];call.settimeout(8);time.sleep(0.1)
        Same("a carrier",m.Carrier(),True)
        every = bytes(range(256)) * 8
        call.sendall(every + b"END");Same("2K comes, every byte",m.Get(b"END"),every + b"END")
        m.Send(bytes(range(1,256)));got = b""
        while len(got) < 255: got += call.recv(999) or b"closed"
        Same("and goes",got,bytes(range(1,256)))
        time.sleep(0.6);m.Send(b"+++");Same("+++",m.Get(b"OK\r\n"),b"\r\nOK\r\n")
        Same("which the other end sees",call.recv(99),b"+++")
        Same("back again",m.Ask(b"ATO",b"CONNECT\r\n"),b"\r\nCONNECT\r\n")
        m.Send(b"a+++b");time.sleep(0.6);Same("not without a pause",(call.recv(99),m.Get(b"",0)),(b"a+++b",b""))
        call.sendall(b"bye");call.close()
        Same("the other end hangs up",m.Get(b"NO CARRIER\r\n"),b"bye\r\nNO CARRIER\r\n")
        m.Ask(b"ATNET1");m.Ask(b"ATDL",b"CONNECT\r\n");call = host.accept()[0];call.settimeout(8)
        call.sendall(b"A\xFF\xFB\x01B\xFF\xFD\x18C\xFF\xFA\x18\x01\xFF\xF0D\xFF\xFFE")
        Same("telnet's commands aren't seen",m.Get(b"E"),b"ABCD\xFFE");time.sleep(0.2)
        Same("and are answered",call.recv(99),b"\xFF\xFD\x01\xFF\xFC\x18")
        m.Send(b"x\xFFy");time.sleep(0.2);Same("its 255 is sent twice",call.recv(99),b"x\xFF\xFFy")
        time.sleep(0.6);m.Send(b"+++");m.Get(b"OK\r\n");call.recv(99);m.Ask(b"ATH")
        Same("it hangs up",(call.recv(99),m.Carrier()),(b"",False))
        Same("A/",(m.Ask(b"ATI",b"OK\r\n"),m.Send(b"A/"),m.Get(b"OK\r\n"))[2],b"\r\nMSX EMULATOR NETWORK MODEM\r\n\r\nOK\r\n")
    finally: m.Close();host.close()

# *******************************************************************************************
#
#                                   Part 2 : with the MSX's ROMs
#
# *******************************************************************************************

def BASIC(work):
    roms = os.path.join(BUILD,"roms/msx-turbor")
    for machine,needs in (("msx1",("msx1.rom",)),("msx2",SIZES["msx2"]),("msx2+",SIZES["msx2+"]),("turbor",("turbor.rom",)),("turbor-z80",("turbor.rom",))):
        if not all(os.path.exists(os.path.join(roms,n)) for n in needs):
            print("{0}'s BASIC : left out, as its ROMs aren't in build/roms/msx-turbor".format(machine));continue
        folder = os.path.join(work,machine);os.makedirs(folder)
        got = Run(folder,1300,"-machine",machine,"-typeat","700","-type","poke &hd000,6*7\\n")
        Check(machine.upper() + " : its BASIC starts, and works",got[0xD000] == 42,str(got[0xD000]))
        if machine.startswith("turbor"):
            got = Run(folder,1300,"-machine",machine,"-typeat","900","-type","out &he4,6:poke &hd000,inp(&he5) and 32\\n")
            Check("and it is using its " + ("Z80" if got[0xD000] else "R800"),got[0xD000] == (32 if machine == "turbor-z80" else 0));continue
        got = Run(folder,2600,"-machine",machine,"-typeat","700","-type",'10 poke &hd000,43\\ncsave"a"\\nnew\\ncload\\nrun\\n')
        Check(machine.upper() + " : saves to a tape, and loads it",got[0xD000] == 43,str(got[0xD000]))

if not os.path.exists(PROGRAM): sys.exit("There is no build/msx : make -C source/msx emulator")
work = tempfile.mkdtemp(prefix = "msx-",dir = BUILD)
try:
    for test in (Processor,Memory,Video,Sound,Cartridges,Tapes,Keys,Serial,Modem,BASIC): test(work)
finally: shutil.rmtree(work)
print("All right" if wrong == 0 else "{0} wrong".format(wrong))
sys.exit(wrong != 0)
