// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      z80_execute.h
//      Purpose :   The Z80's run loop, and the R800's, included by the machine.
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Before including this the machine defines :
//
//          Z80_NAME                The function's name
//          Z80_CODE(a)             Where the 8K page with address a is read from, or NULL
//          Z80_READ_BASE(a)        The same, less the page's address, so that adding a gives the
//          Z80_WRITE_BASE(a)       byte. NULL : by these functions, as a device is there :
//          Z80_READ_SLOW(a), Z80_WRITE_SLOW(a,d)
//          Z80_WRITE_IS_SLOW(a)    True for an address that is a register, whatever its page
//          Z80_IN(p), Z80_OUT(p,d) Ports (p is the 16 bit port, BC or A:n)
//          Z80_TRAP()              ED FE : something of the emulator's (the tape). The registers are in z80
//
//      and for the R800 (Z80_R800), which has the same instructions but counts its time differently :
//
//          R800_EXTRA(a)           The cycles more that each byte takes, where a is (0 the DRAM)
//          R800_ANY_EXTRA()        False if that is 0 everywhere, now
//          R800_PORT_WAIT(p,t)     The cycles to wait at time t before port p can be used
//          R800_IO_CYCLES
//
//      During any of those functions z80.elapsed is the cycles run by this call before this instruction.
//      What changes the memory map, or the interrupt, sets z80.attention : it is seen after the instruction. With
//      z80.stop too it returns then, however many cycles it was to run.
//
//      The code is read through a pointer, so nothing about where it is need be looked at for each
//      instruction, but for the last few bytes of a block : _Z80Careful(). The registers used most (PC, A,
//      F and R) are in a structure that is never anywhere but in the run function, and everything is inlined into that, so they
//      are in processor registers. So each function here has that structure as its first argument, s, which macros add.
//      (The way of doing it is the Aquarius+'s.)
//
//      The Z80's time is each instruction's T-states, and the MSX's extra one for each opcode fetched.
//      The R800's is what it does on the bus (msx_r800.c has the rules) :
//
//      -   A byte of code is 1, or 2 and the memory's extra when it isn't in the DRAM.
//      -   The first access after code has a break first, and so does the code after it : both are counted with
//          that access. So has a read after a write, or a write after a read. s->state is the
//          kind of the last access, and is known when this is compiled, so costs nothing.
//      -   Going on into the next 256 bytes has a break too. That is found by _Z80Careful(), so a block is 256 bytes, not 8K.
//
//      Written from the Z80's documentation (Zilog's Z80 CPU User Manual, and "The
//      Undocumented Z80 Documented" by Sean Young for the flags' bits 3 and 5 and MEMPTR).
//      The instructions themselves are in z80_main.h etc, made by scripts/z80gen.py.
//

#include "z80_module.h"

#define FC  0x01
#define FN  0x02
#define FP  0x04
#define FX  0x08
#define FH  0x10
#define FY  0x20
#define FZ  0x40
#define FS  0x80

extern const uint8_t z80SZ[256];                                                    // S, Z, X and Y for a result
extern const uint8_t z80SZP[256];                                                   // and parity
extern const uint8_t z80Inc[256],z80Dec[256];                                       // All but C, for INC and DEC

#define A   (s->a)
#define F   (s->f)
#define B   z80.bc.b.h
#define C   z80.bc.b.l
#define D   z80.de.b.h
#define E   z80.de.b.l
#define H   z80.hl.b.h
#define L   z80.hl.b.l
#define BC  z80.bc.w
#define DE  z80.de.w
#define HL  z80.hl.w
#define SP  z80.sp.w
#define PC  ((uint16_t)(s->p - s->base))                                            // (To read : JUMP() changes it)
#define AF  ((A << 8) | F)                                                          // (To read)
#define WZ  z80.wz.w

typedef struct {
    const uint8_t *p;                                                               // The next byte of code
    const uint8_t *base;                                                            // Where address 0 would be
    const uint8_t *start;                                                           // Its block
    const uint8_t *end;                                                             // From here take care : it may cross the
    uint8_t a,f;                                                                    // block's end. (NULL : always)
    unsigned r;
    int count;                                                                      // Cycles run
    int limit;                                                                      // Stop when there are this many
    #ifdef Z80_R800
    int state;                                                                      // The kind of the last access in this
    int before;                                                                     // instruction, and in the one before
    int slow;                                                                       // More that each byte of code takes
    int back;                                                                       // The break when it goes back to the code
    bool any;                                                                       // Some memory isn't in the DRAM
    #endif
} Z80LOCAL;

#define cycles          (s->count)

#define INLINE static inline __attribute__((always_inline))
#define UNLIKELY(x)     __builtin_expect(!!(x),0)

#define READ(...)        Z_READ(s,##__VA_ARGS__)
#define WRITE(...)       Z_WRITE(s,##__VA_ARGS__)
#define READ16(...)      Z_READ16(s,##__VA_ARGS__)
#define WRITE16(...)     Z_WRITE16(s,##__VA_ARGS__)
#define INPORT(...)      Z_INPORT(s,##__VA_ARGS__)
#define OUTPORT(...)     Z_OUTPORT(s,##__VA_ARGS__)
#define PUSH(...)        Z_PUSH(s,##__VA_ARGS__)
#define POP(...)         Z_POP(s,##__VA_ARGS__)
#define ADD8(...)        Z_ADD8(s,##__VA_ARGS__)
#define ADC8(...)        Z_ADC8(s,##__VA_ARGS__)
#define SUB8(...)        Z_SUB8(s,##__VA_ARGS__)
#define SBC8(...)        Z_SBC8(s,##__VA_ARGS__)
#define CP8(...)         Z_CP8(s,##__VA_ARGS__)
#define AND8(...)        Z_AND8(s,##__VA_ARGS__)
#define XOR8(...)        Z_XOR8(s,##__VA_ARGS__)
#define OR8(...)         Z_OR8(s,##__VA_ARGS__)
#define INC8(...)        Z_INC8(s,##__VA_ARGS__)
#define DEC8(...)        Z_DEC8(s,##__VA_ARGS__)
#define ADD16(...)       Z_ADD16(s,##__VA_ARGS__)
#define ADC16(...)       Z_ADC16(s,##__VA_ARGS__)
#define SBC16(...)       Z_SBC16(s,##__VA_ARGS__)
#define NEG(...)         Z_NEG(s,##__VA_ARGS__)
#define DAA(...)         Z_DAA(s,##__VA_ARGS__)
#define CPL(...)         Z_CPL(s,##__VA_ARGS__)
#define SCF(...)         Z_SCF(s,##__VA_ARGS__)
#define CCF(...)         Z_CCF(s,##__VA_ARGS__)
#define RLCA(...)        Z_RLCA(s,##__VA_ARGS__)
#define RRCA(...)        Z_RRCA(s,##__VA_ARGS__)
#define RLA(...)         Z_RLA(s,##__VA_ARGS__)
#define RRA(...)         Z_RRA(s,##__VA_ARGS__)
#define RLC8(...)        Z_RLC8(s,##__VA_ARGS__)
#define RRC8(...)        Z_RRC8(s,##__VA_ARGS__)
#define RL8(...)         Z_RL8(s,##__VA_ARGS__)
#define RR8(...)         Z_RR8(s,##__VA_ARGS__)
#define SLA8(...)        Z_SLA8(s,##__VA_ARGS__)
#define SRA8(...)        Z_SRA8(s,##__VA_ARGS__)
#define SLL8(...)        Z_SLL8(s,##__VA_ARGS__)
#define SRL8(...)        Z_SRL8(s,##__VA_ARGS__)
#define _BITFlags(...)   Z__BITFlags(s,##__VA_ARGS__)
#define LDAIR(...)       Z_LDAIR(s,##__VA_ARGS__)
#define INC_FLAGS(...)   Z_INC_FLAGS(s,##__VA_ARGS__)
#define RRD(...)         Z_RRD(s,##__VA_ARGS__)
#define RLD(...)         Z_RLD(s,##__VA_ARGS__)
#define EXAFAF(...)      Z_EXAFAF(s,##__VA_ARGS__)
#define POPAF(...)       Z_POPAF(s,##__VA_ARGS__)
#define EXX(...)         Z_EXX(s,##__VA_ARGS__)
#define _LDBlock(...)    Z__LDBlock(s,##__VA_ARGS__)
#define _CPBlock(...)    Z__CPBlock(s,##__VA_ARGS__)
#define _IOFlags(...)    Z__IOFlags(s,##__VA_ARGS__)
#define _INBlock(...)    Z__INBlock(s,##__VA_ARGS__)
#define _OUTBlock(...)   Z__OUTBlock(s,##__VA_ARGS__)
#define LDI(...)         Z_LDI(s,##__VA_ARGS__)
#define LDD(...)         Z_LDD(s,##__VA_ARGS__)
#define LDIR(...)        Z_LDIR(s,##__VA_ARGS__)
#define LDDR(...)        Z_LDDR(s,##__VA_ARGS__)
#define CPI(...)         Z_CPI(s,##__VA_ARGS__)
#define CPD(...)         Z_CPD(s,##__VA_ARGS__)
#define CPIR(...)        Z_CPIR(s,##__VA_ARGS__)
#define CPDR(...)        Z_CPDR(s,##__VA_ARGS__)
#define INI(...)         Z_INI(s,##__VA_ARGS__)
#define IND(...)         Z_IND(s,##__VA_ARGS__)
#define INIR(...)        Z_INIR(s,##__VA_ARGS__)
#define INDR(...)        Z_INDR(s,##__VA_ARGS__)
#define OUTI(...)        Z_OUTI(s,##__VA_ARGS__)
#define OUTD(...)        Z_OUTD(s,##__VA_ARGS__)
#define OTIR(...)        Z_OTIR(s,##__VA_ARGS__)
#define OTDR(...)        Z_OTDR(s,##__VA_ARGS__)

// *******************************************************************************************
//
//                                          Time
//
// *******************************************************************************************
//
//      COST() has an instruction's T-states, opcodes fetched, bytes, and what the R800 takes more
//      than its accesses. TAKEN() is a Z80's branch.
//
#ifdef Z80_R800

#define CODING          (0)                                                         // state : code
#define READING         (1)
#define WRITING         (2)
#define BROKEN          (3)                                                         // The break has been counted already.
#define INTERRUPT_NMI   (1)
#define INTERRUPT_IM2   (10)
#define INTERRUPT_IM1   (4)
#define HALT_CYCLES     (1)
#define BLOCK_SHIFT     (8)
#define TAKEN(t)        ((void)0)
#define REPEATED(t)     ((void)(t))
#define R800CYC(n)      cycles += (n)
#define COST(t,m1,bytes,extra)  cycles += (bytes) + (extra) + (bytes) * s->slow
#define END_OF_INSTRUCTION()    { s->before = s->state;s->state = CODING; }

INLINE void Z_ACCESS(Z80LOCAL *s,uint16_t a,int kind) {
    const bool first = s->state != kind;
    cycles += (s->state == CODING) ? 2 + s->back : first ? 2 : 1;
    s->state = kind;
    if (UNLIKELY(s->any)) {
        const int extra = R800_EXTRA(a);
        if (extra != 0) cycles += extra + (first ? 0 : 1);                          // (Each has its break.)
    }
}
//
//      A JP, JP (HL) or RST takes 1 more, then the code is somewhere else.
//
#define FARJUMP(a)      { cycles += 1 + (s->state == CODING ? s->back : 0);s->state = BROKEN;JUMP(a); }

#else

#define INTERRUPT_NMI   (12)
#define INTERRUPT_IM2   (20)
#define INTERRUPT_IM1   (14)
#define HALT_CYCLES     (5)
#define BLOCK_SHIFT     (13)
#define TAKEN(t)        cycles += (t)
#define REPEATED(t)     cycles += (t)
#define R800CYC(n)      ((void)0)
#define COST(t,m1,bytes,extra)  cycles += (t) + (m1)
#define END_OF_INSTRUCTION()    { }
#define Z_ACCESS(s,a,kind)      { }
#define FARJUMP(a)      JUMP(a)

#endif

// *******************************************************************************************
//
//                                      The memory
//
// *******************************************************************************************

#define BLOCK_SIZE      (1 << BLOCK_SHIFT)
#define LONGEST         (4)                                                         // Bytes in an instruction

INLINE void Z__Attention(Z80LOCAL *s) { if (z80.attention) s->limit = 0; }

INLINE uint8_t Z_READ(Z80LOCAL *s,uint16_t a) {
    Z_ACCESS(s,a,READING);
    const uint8_t *p = Z80_READ_BASE(a);
    if (UNLIKELY(p == NULL)) { z80.elapsed = cycles;uint8_t v = Z80_READ_SLOW(a);Z__Attention(s);return v; }
    return p[a];
}
INLINE void Z_WRITE(Z80LOCAL *s,uint16_t a,uint8_t d) {
    Z_ACCESS(s,a,WRITING);
    uint8_t *p = Z80_WRITE_BASE(a);
    if (UNLIKELY(p == NULL || Z80_WRITE_IS_SLOW(a))) { z80.elapsed = cycles;Z80_WRITE_SLOW(a,d);Z__Attention(s);return; }
    p[a] = d;
}

/**
 * @brief      Go to an address : where the code there is read from.
 */
INLINE void Z_JUMP(Z80LOCAL *s,uint16_t pc) {
    const uint8_t *page = Z80_CODE(pc);
    s->base = page - (pc & 0xE000);
    s->p = s->base + pc;s->start = s->p - (pc & (BLOCK_SIZE - 1));
    s->end = UNLIKELY(page == NULL) ? NULL : s->start + BLOCK_SIZE - LONGEST + 1;
    #ifdef Z80_R800
    s->slow = 0;s->back = 1;
    if (UNLIKELY(s->any)) {
        const int extra = R800_EXTRA(pc);
        if (extra != 0) { s->slow = 1 + extra;s->back = 0; }
    }
    #endif
}

//
//      Near the end of a block, or where a device is read : the instruction is copied, with 4 bytes, and run there.
//      Then the next looks here again.
//
typedef struct { const uint8_t *p,*base,*start;uint8_t opcode,copy[LONGEST * 2]; } Z80CAREFUL;
static Z80CAREFUL z80Careful;

#ifdef Z80_R800
/**
 * @brief      How long an instruction is.
 */
static int _Z80Length(const uint8_t *c) {
    int op = c[0],prefix = 0;
    if (op == 0xCB) return 2;
    if (op == 0xED) return ((c[1] & 0xC7) == 0x43) ? 4 : 2;
    if (op == 0xDD || op == 0xFD) {
        op = c[1];prefix = 1;
        if (op == 0xCB) return 4;
        if ((op & 0xFE) == 0x34 || op == 0x36 || (op >= 0x40 && op < 0xC0 && ((op & 7) == 6 || (op & 0xF8) == 0x70) && op != 0x76)) prefix = 2;
    }
    if (op < 0x40) {
        const int z = op & 7;
        if (z == 6 || (z == 0 && op >= 0x10)) return prefix + 2;
        if ((op & 0x0F) == 1 || (z == 2 && op >= 0x20)) return prefix + 3;
        return prefix + 1;
    }
    if (op < 0xC0) return prefix + 1;
    if ((op & 7) == 6 || op == 0xD3 || op == 0xDB) return prefix + 2;
    if ((op & 7) == 2 || (op & 7) == 4 || op == 0xC3 || op == 0xCD) return prefix + 3;
    return prefix + 1;
}
#endif

/**
 * @return     The cycles that it takes more, for going into the next block.
 */
static __attribute__((noinline)) int _Z80Careful(uint16_t pc,int before) {
    Z80CAREFUL *c = &z80Careful;
    int more = 0;
    for (int i = 0;i < LONGEST;i++) {
        const uint16_t a = pc + i;
        const uint8_t *p = Z80_READ_BASE(a);
        c->copy[i] = (p != NULL) ? p[a] : Z80_READ_SLOW(a);
    }
    c->opcode = c->copy[0];
    c->base = (const uint8_t *)((uintptr_t)c->copy - pc);
    c->start = (const uint8_t *)((uintptr_t)c->copy + BLOCK_SIZE);                  // (Every jump is out of it.)
    #ifdef Z80_R800
    if (before == CODING && (pc & (BLOCK_SIZE - 1)) == 0) more = 1;                 // It has gone on into it.
    if ((pc & (BLOCK_SIZE - 1)) + _Z80Length(c->copy) > BLOCK_SIZE) more++;         // It is in both.
    #else
    (void)before;
    #endif
    c->p = c->base + pc + 1;
    return more;
}
#ifdef Z80_R800
#define CAREFUL(pc,op)  { const uint16_t _pc = (pc);if (Z80_CODE(_pc) != NULL && (_pc & (BLOCK_SIZE - 1)) <= BLOCK_SIZE - LONGEST) { \
                              if (s->before == CODING && (_pc & (BLOCK_SIZE - 1)) == 0) cycles += s->back; \
                              JUMP(_pc);op = *s->p++; \
                          } else { cycles += _Z80Careful(_pc,s->before) * s->back;s->p = z80Careful.p;s->base = z80Careful.base; \
                              s->start = z80Careful.start;s->end = NULL;op = z80Careful.opcode; } }
#else
#define CAREFUL(pc,op)  { const uint16_t _pc = (pc);if (Z80_CODE(_pc) != NULL && (_pc & (BLOCK_SIZE - 1)) <= BLOCK_SIZE - LONGEST) { \
                              JUMP(_pc);op = *s->p++; \
                          } else { _Z80Careful(_pc,0);s->p = z80Careful.p;s->base = z80Careful.base; \
                              s->start = z80Careful.start;s->end = NULL;op = z80Careful.opcode; } }
#endif

INLINE void Z_JUMPBY(Z80LOCAL *s,int d) {
    s->p += d;
    if (UNLIKELY((uintptr_t)(s->p - s->start) >= BLOCK_SIZE)) Z_JUMP(s,PC);
}
//
//      A JR or DJNZ. The R800 takes 1 more, and there is a break if it is to another block, or ends one.
//
INLINE void Z_BRANCH(Z80LOCAL *s,int d) {
    s->p += d;
    #ifdef Z80_R800
    cycles += 1;
    if (UNLIKELY((uintptr_t)(s->p - s->start) >= BLOCK_SIZE)) {
        const uint16_t pc = PC,from = pc - d;
        if ((from & 0xFF) == 0 || ((from ^ pc) & 0xFF00) != 0) cycles += s->back;
        s->state = BROKEN;
        Z_JUMP(s,pc);
    }
    #else
    if (UNLIKELY((uintptr_t)(s->p - s->start) >= BLOCK_SIZE)) Z_JUMP(s,PC);
    #endif
}
INLINE uint8_t Z_IMM(Z80LOCAL *s) { return *s->p++; }
INLINE uint16_t Z_IMM16(Z80LOCAL *s) { s->p += 2;return s->p[-2] | (s->p[-1] << 8); }

#define JUMP(a)         Z_JUMP(s,a)
#define JUMPBY(d)       Z_JUMPBY(s,d)
#define BRANCH(d)       Z_BRANCH(s,d)
#define IMM()           Z_IMM(s)
#define IMM16()         Z_IMM16(s)

INLINE uint16_t Z_READ16(Z80LOCAL *s,uint16_t a) { uint8_t l = READ(a);return l | (READ((uint16_t)(a + 1)) << 8); }
INLINE void Z_WRITE16(Z80LOCAL *s,uint16_t a,uint16_t d) { WRITE(a,d & 0xFF);WRITE((uint16_t)(a + 1),d >> 8); }

//
//      Every instruction that uses a port is 2 bytes. The R800 waits for an even cycle first.
//
#ifdef Z80_R800
#define BEFORE_PORT(p)  { const uint32_t _t = R800_NOW(cycles) + 2 + 2 * s->slow - (s->state != CODING ? s->back : 0); \
                              cycles += 1 + (_t & 1);cycles += R800_PORT_WAIT(p,_t + 1 + (_t & 1));z80.elapsed = cycles; }
#define AFTER_PORT()    { cycles += R800_IO_CYCLES;Z__Attention(s); }
#else
#define BEFORE_PORT(p)  { z80.elapsed = cycles; }
#define AFTER_PORT()    { Z__Attention(s); }
#endif
INLINE uint8_t Z_INPORT(Z80LOCAL *s,uint16_t p) {
    BEFORE_PORT(p);
    uint8_t d = Z80_IN(p);
    AFTER_PORT();
    return d;
}
INLINE void Z_OUTPORT(Z80LOCAL *s,uint16_t p,uint8_t d) { BEFORE_PORT(p);Z80_OUT(p,d);AFTER_PORT(); }
INLINE void Z_PUSH(Z80LOCAL *s,uint16_t v) { SP -= 2;WRITE16(SP,v); }
INLINE uint16_t Z_POP(Z80LOCAL *s) { uint16_t v = READ16(SP);SP += 2;return v; }

// *******************************************************************************************
//
//                                      Arithmetic
//
// *******************************************************************************************

//
//      a ^ b ^ result is the carry into each bit : into bit 4 is H, and there is an overflow if those
//      into bits 7 and 8 differ, which adding $80 leaves in bit 8.
//
#define OVERFLOW(c)     ((((c) + 0x80) >> 6) & FP)

INLINE void Z_ADD8(Z80LOCAL *s,uint8_t v) {
    unsigned r = A + v;
    unsigned c = A ^ v ^ r;
    F = z80SZ[r & 0xFF] | (r >> 8) | (c & FH) | OVERFLOW(c);
    A = r;
}

INLINE void Z_ADC8(Z80LOCAL *s,uint8_t v) {
    unsigned r = A + v + (F & FC);
    unsigned c = A ^ v ^ r;
    F = z80SZ[r & 0xFF] | (r >> 8) | (c & FH) | OVERFLOW(c);
    A = r;
}

INLINE void Z_SUB8(Z80LOCAL *s,uint8_t v) {
    unsigned r = A - v;
    unsigned c = A ^ v ^ r;
    F = z80SZ[r & 0xFF] | ((r >> 8) & FC) | FN | (c & FH) | OVERFLOW(c);
    A = r;
}

INLINE void Z_SBC8(Z80LOCAL *s,uint8_t v) {
    unsigned r = A - v - (F & FC);
    unsigned c = A ^ v ^ r;
    F = z80SZ[r & 0xFF] | ((r >> 8) & FC) | FN | (c & FH) | OVERFLOW(c);
    A = r;
}

INLINE void Z_CP8(Z80LOCAL *s,uint8_t v) {                                          // X and Y from the operand
    unsigned r = A - v;
    unsigned c = A ^ v ^ r;
    F = (z80SZ[r & 0xFF] & (FS | FZ)) | (v & (FX | FY)) | ((r >> 8) & FC) | FN | (c & FH) | OVERFLOW(c);
}

INLINE void Z_AND8(Z80LOCAL *s,uint8_t v) { A &= v;F = z80SZP[A] | FH; }
INLINE void Z_XOR8(Z80LOCAL *s,uint8_t v) { A ^= v;F = z80SZP[A]; }
INLINE void Z_OR8(Z80LOCAL *s,uint8_t v) { A |= v;F = z80SZP[A]; }

INLINE uint8_t Z_INC8(Z80LOCAL *s,uint8_t v) {
    uint8_t r = v + 1;
    F = (F & FC) | z80Inc[r];
    return r;
}

INLINE uint8_t Z_DEC8(Z80LOCAL *s,uint8_t v) {
    uint8_t r = v - 1;
    F = (F & FC) | z80Dec[r];
    return r;
}

INLINE uint16_t Z_ADD16(Z80LOCAL *s,uint16_t a,uint16_t b) {
    uint32_t r = a + b;
    F = (F & (FS | FZ | FP)) | ((r >> 16) & FC) | (((a ^ b ^ r) >> 8) & FH) | ((r >> 8) & (FX | FY));
    WZ = a + 1;
    return r;
}

INLINE uint16_t Z_ADC16(Z80LOCAL *s,uint16_t a,uint16_t b) {
    uint32_t r = a + b + (F & FC);
    F = ((r >> 8) & (FS | FX | FY)) | ((r & 0xFFFF) ? 0 : FZ) | ((r >> 16) & FC) |
            (((a ^ b ^ r) >> 8) & FH) | (((a ^ ~b) & (a ^ r) & 0x8000) >> 13);
    WZ = a + 1;
    return r;
}

INLINE uint16_t Z_SBC16(Z80LOCAL *s,uint16_t a,uint16_t b) {
    uint32_t r = a - b - (F & FC);
    F = ((r >> 8) & (FS | FX | FY)) | ((r & 0xFFFF) ? 0 : FZ) | ((r >> 16) & FC) | FN |
            (((a ^ b ^ r) >> 8) & FH) | (((a ^ b) & (a ^ r) & 0x8000) >> 13);
    WZ = a + 1;
    return r;
}

INLINE void Z_NEG(Z80LOCAL *s) { uint8_t v = A;A = 0;SUB8(v); }

INLINE void Z_DAA(Z80LOCAL *s) {
    uint8_t a = A,correct = 0,carry = F & FC,half;
    if ((F & FH) || (a & 0x0F) > 9) correct = 0x06;
    if (carry || a > 0x99) { correct |= 0x60;carry = FC; }
    if (F & FN) {
        half = ((F & FH) && (a & 0x0F) < 6) ? FH : 0;
        A = a - correct;
    } else {
        half = ((a & 0x0F) > 9) ? FH : 0;
        A = a + correct;
    }
    F = z80SZP[A] | half | carry | (F & FN);
}

INLINE void Z_CPL(Z80LOCAL *s) { A ^= 0xFF;F = (F & (FS | FZ | FP | FC)) | FH | FN | (A & (FX | FY)); }
INLINE void Z_SCF(Z80LOCAL *s) { F = (F & (FS | FZ | FP)) | (A & (FX | FY)) | FC; }
INLINE void Z_CCF(Z80LOCAL *s) { F = ((F & (FS | FZ | FP | FC)) | ((F & FC) << 4) | (A & (FX | FY))) ^ FC; }

// *******************************************************************************************
//
//                                  Rotates, shifts and bits
//
// *******************************************************************************************

INLINE void Z_RLCA(Z80LOCAL *s) { A = (A << 1) | (A >> 7);F = (F & (FS | FZ | FP)) | (A & (FX | FY | FC)); }
INLINE void Z_RRCA(Z80LOCAL *s) { uint8_t c = A & 1;A = (A >> 1) | (c << 7);F = (F & (FS | FZ | FP)) | (A & (FX | FY)) | c; }
INLINE void Z_RLA(Z80LOCAL *s) { uint8_t c = A >> 7;A = (A << 1) | (F & FC);F = (F & (FS | FZ | FP)) | (A & (FX | FY)) | c; }
INLINE void Z_RRA(Z80LOCAL *s) { uint8_t c = A & 1;A = (A >> 1) | ((F & FC) << 7);F = (F & (FS | FZ | FP)) | (A & (FX | FY)) | c; }

INLINE uint8_t Z_RLC8(Z80LOCAL *s,uint8_t v) { uint8_t r = (v << 1) | (v >> 7);F = z80SZP[r] | (v >> 7);return r; }
INLINE uint8_t Z_RRC8(Z80LOCAL *s,uint8_t v) { uint8_t r = (v >> 1) | (v << 7);F = z80SZP[r] | (v & 1);return r; }
INLINE uint8_t Z_RL8(Z80LOCAL *s,uint8_t v) { uint8_t r = (v << 1) | (F & FC);F = z80SZP[r] | (v >> 7);return r; }
INLINE uint8_t Z_RR8(Z80LOCAL *s,uint8_t v) { uint8_t r = (v >> 1) | ((F & FC) << 7);F = z80SZP[r] | (v & 1);return r; }
INLINE uint8_t Z_SLA8(Z80LOCAL *s,uint8_t v) { uint8_t r = v << 1;F = z80SZP[r] | (v >> 7);return r; }
INLINE uint8_t Z_SRA8(Z80LOCAL *s,uint8_t v) { uint8_t r = (v >> 1) | (v & 0x80);F = z80SZP[r] | (v & 1);return r; }
INLINE uint8_t Z_SLL8(Z80LOCAL *s,uint8_t v) { uint8_t r = (v << 1) | 1;F = z80SZP[r] | (v >> 7);return r; }
INLINE uint8_t Z_SRL8(Z80LOCAL *s,uint8_t v) { uint8_t r = v >> 1;F = z80SZP[r] | (v & 1);return r; }

INLINE void Z__BITFlags(Z80LOCAL *s,int n,uint8_t v,uint8_t xy) {
    uint8_t f = (F & FC) | FH | (xy & (FX | FY));
    if (v & (1 << n)) { if (n == 7) f |= FS; } else f |= FZ | FP;
    F = f;
}
#define BIT(n,v)        _BITFlags(n,v,v)
#define BITMEM(n,v)     _BITFlags(n,v,z80.wz.b.h)                                   // X, Y from MEMPTR

INLINE void Z_LDAIR(Z80LOCAL *s) { F = (F & FC) | z80SZ[A] | (z80.iff2 ? FP : 0); }
INLINE uint8_t Z_INC_FLAGS(Z80LOCAL *s,uint8_t v) { F = (F & FC) | z80SZP[v];return v; }

INLINE void Z_RRD(Z80LOCAL *s) {
    uint8_t v = READ(HL);
    WRITE(HL,(A << 4) | (v >> 4));
    A = (A & 0xF0) | (v & 0x0F);
    F = (F & FC) | z80SZP[A];WZ = HL + 1;
}

INLINE void Z_RLD(Z80LOCAL *s) {
    uint8_t v = READ(HL);
    WRITE(HL,(v << 4) | (A & 0x0F));
    A = (A & 0xF0) | (v >> 4);
    F = (F & FC) | z80SZP[A];WZ = HL + 1;
}

INLINE void Z_EXAFAF(Z80LOCAL *s) {
    uint8_t a = A,f = F;
    A = z80.af_.b.h;F = z80.af_.b.l;
    z80.af_.b.h = a;z80.af_.b.l = f;
}
INLINE void Z_POPAF(Z80LOCAL *s) { uint16_t v = POP();A = v >> 8;F = v; }
INLINE void Z_EXX(Z80LOCAL *s) {
    uint16_t t;
    t = BC;BC = z80.bc_.w;z80.bc_.w = t;
    t = DE;DE = z80.de_.w;z80.de_.w = t;
    t = HL;HL = z80.hl_.w;z80.hl_.w = t;
}
#define HALT()          { z80.halted = true;s->limit = 0; }
#define IM(mode)        { z80.im = (mode);s->limit = 0; }
#define EI()            { z80.iff1 = z80.iff2 = z80.eiDelay = true;s->limit = 0; }
#define RETN()          { ea = POP();JUMP(ea);WZ = ea;z80.iff1 = z80.iff2;s->limit = 0; }

// *******************************************************************************************
//
//                  Block instructions : they return the extra T-states of a repeat
//
// *******************************************************************************************

INLINE void Z__LDBlock(Z80LOCAL *s,int dir) {
    uint8_t v = READ(HL);
    WRITE(DE,v);
    HL += dir;DE += dir;BC--;
    uint8_t n = v + A;
    F = (F & (FS | FZ | FC)) | (BC ? FP : 0) | (n & FX) | ((n << 4) & FY);
}

INLINE void Z__CPBlock(Z80LOCAL *s,int dir) {
    uint8_t v = READ(HL);
    uint8_t r = A - v;
    HL += dir;BC--;WZ += dir;
    F = (F & FC) | FN | (z80SZ[r] & (FS | FZ)) | ((A ^ v ^ r) & FH) | (BC ? FP : 0);
    uint8_t n = r - ((F & FH) ? 1 : 0);
    F |= (n & FX) | ((n << 4) & FY);
}

INLINE void Z__IOFlags(Z80LOCAL *s,uint8_t v,unsigned k) {
    F = z80SZ[B] | ((v >> 6) & FN) | (k > 0xFF ? (FH | FC) : 0) | (z80SZP[(k & 7) ^ B] & FP);
}

INLINE void Z__INBlock(Z80LOCAL *s,int dir) {
    uint8_t v = INPORT(BC);
    WZ = BC + dir;
    WRITE(HL,v);
    HL += dir;B--;
    _IOFlags(v,v + (uint8_t)(C + dir));
}

INLINE void Z__OUTBlock(Z80LOCAL *s,int dir) {
    uint8_t v = READ(HL);
    B--;
    OUTPORT(BC,v);
    HL += dir;
    WZ = BC + dir;
    _IOFlags(v,v + L);
}

#define REPEAT(cond)    if (cond) { JUMPBY(-2);WZ = PC + 1;return 5; } return 0;

INLINE int Z_LDI(Z80LOCAL *s) { _LDBlock(1);return 0; }
INLINE int Z_LDD(Z80LOCAL *s) { _LDBlock(-1);return 0; }
INLINE int Z_LDIR(Z80LOCAL *s) { _LDBlock(1);REPEAT(BC != 0); }
INLINE int Z_LDDR(Z80LOCAL *s) { _LDBlock(-1);REPEAT(BC != 0); }
INLINE int Z_CPI(Z80LOCAL *s) { _CPBlock(1);return 0; }
INLINE int Z_CPD(Z80LOCAL *s) { _CPBlock(-1);return 0; }
INLINE int Z_CPIR(Z80LOCAL *s) { _CPBlock(1);REPEAT(BC != 0 && !(F & FZ)); }
INLINE int Z_CPDR(Z80LOCAL *s) { _CPBlock(-1);REPEAT(BC != 0 && !(F & FZ)); }
INLINE int Z_INI(Z80LOCAL *s) { _INBlock(1);return 0; }
INLINE int Z_IND(Z80LOCAL *s) { _INBlock(-1);return 0; }
INLINE int Z_INIR(Z80LOCAL *s) { _INBlock(1);REPEAT(B != 0); }
INLINE int Z_INDR(Z80LOCAL *s) { _INBlock(-1);REPEAT(B != 0); }
INLINE int Z_OUTI(Z80LOCAL *s) { _OUTBlock(1);return 0; }
INLINE int Z_OUTD(Z80LOCAL *s) { _OUTBlock(-1);return 0; }
INLINE int Z_OTIR(Z80LOCAL *s) { _OUTBlock(1);REPEAT(B != 0); }
INLINE int Z_OTDR(Z80LOCAL *s) { _OUTBlock(-1);REPEAT(B != 0); }

//
//      Each unprefixed instruction ends by going straight to the next one's code : the processor
//      guesses where a jump goes by where it is, so it is right more often than with one for all.
//
#define OP(n)   op_##n: case n:
#define NEXT    { END_OF_INSTRUCTION();if (cycles >= s->limit) goto stopped; s->r++;if (s->p >= s->end) goto careful; opcode = *s->p++;goto *where[opcode]; }

// *******************************************************************************************
//
//                                      The run loop
//
// *******************************************************************************************

/**
 * @brief      Take an interrupt, if there is one and it can be.
 *
 * @return     Cycles it took besides its accesses, 0 if none.
 */
INLINE int _Z80Interrupt(Z80LOCAL *s) {
    z80.elapsed = cycles;
    if (!z80.nmi && (!z80.iff1 || z80.eiDelay)) return 0;
    const bool nmi = z80.nmi;
    #ifdef Z80_R800
    s->state = s->before;                                                           // (After data, there is no other break.)
    #endif
    z80.nmi = z80.halted = z80.iff1 = false;
    s->r++;
    PUSH(PC);
    int took = INTERRUPT_IM1;
    uint16_t pc = 0x38;                                                             // IM 1, and IM 0 : the bus is $FF, RST 38
    if (nmi) { pc = 0x66;took = INTERRUPT_NMI; }
    else {
        z80.iff2 = false;
        if (z80.im == 2) { pc = READ16((z80.i << 8) | 0xFF);took = INTERRUPT_IM2; }
    }
    JUMP(pc);WZ = pc;
    END_OF_INSTRUCTION();
    return took;
}

/**
 * @brief      Run instructions for (at least) a number of cycles.
 *
 * @param[in]  cyclesWanted  Cycles to run
 *
 * @return     Cycles run.
 */
int Z80_NAME(int cyclesWanted) {
    Z80LOCAL local = { .a = z80.af.b.h,.f = z80.af.b.l,.r = z80.r };
    Z80LOCAL *s = &local;
    uint16_t ea;
    #ifdef Z80_R800
    s->before = r800Before;
    #endif
    JUMP(z80.pc);
    static const void *const labels[256] = {
        #include "../src/z80_labels.h"
    };
    const void *const *where = labels;
    __asm__("" : "+r"(where));                                                      // (Kept in a register, not made each time.)
    while (cycles < cyclesWanted && !z80.stop) {
        z80.attention = false;
        #ifdef Z80_R800
        s->any = R800_ANY_EXTRA();
        #endif
        JUMP(PC);                                                                   // (The memory may have changed.)
        #ifdef Z80_R800
        if ((PC & (BLOCK_SIZE - 1)) == 0) s->end = NULL;                            // (It may have gone on into this block.)
        #endif
        if (z80.irq | z80.nmi) cycles += _Z80Interrupt(s);
        s->limit = cyclesWanted;
        if (z80.eiDelay) { z80.eiDelay = false;s->limit = 0; }                      // After EI : just one instruction
        if (z80.halted) {                                                           // HALT : NOPs, to the end
            int n = (cyclesWanted - cycles + HALT_CYCLES - 1) / HALT_CYCLES;        // (an interrupt can only come
            s->r += n;cycles += n * HALT_CYCLES;                                    // between calls).
            break;
        }
        #ifdef CPU_DEBUGGER
        if (z80.breakEnabled) {
            if (PC == z80.breakAddress[0] || PC == z80.breakAddress[1]) { z80.breakHit = true;break; }
            s->limit = 0;                                                           // Look before each instruction
        }
        #endif
        //
        //      Whatever needs one of those looked at again sets the limit to 0, so there is nothing
        //      to check in here.
        //
        do {
            uint8_t opcode;
            s->r++;
            if (s->p < s->end) opcode = *s->p++;
            else { careful: CAREFUL(PC,opcode); }
            switch (opcode) {
                #include "../src/z80_main.h"
                OP(0xCB)                                                            // CB : bit instructions
                    opcode = IMM();s->r++;
                    ea = HL;
                    switch (opcode) {
                        #include "../src/z80_cb.h"
                    }
                    break;
                OP(0xED)                                                            // ED : the others
                    opcode = IMM();s->r++;
                    switch (opcode) {
                        #include "../src/z80_ed.h"
                        #ifdef Z80_R800
                        #include "r800_ed.h"                                        // MULUB, MULUW
                        #endif
                        case 0xFE:                                                  // (The emulator's own)
                            z80.pc = PC;z80.af.b.h = A;z80.af.b.l = F;z80.elapsed = cycles;
                            Z80_TRAP();
                            A = z80.af.b.h;F = z80.af.b.l;JUMP(z80.pc);s->limit = 0;
                            COST(8,2,2,0);break;
                        default:
                            COST(8,2,2,0);break;                                    // (NOP)
                    }
                    break;
                OP(0xDD)                                                            // DD and FD : IX and IY
                OP(0xFD) {
                    Z80PAIR *xy = (opcode == 0xDD) ? &z80.ix : &z80.iy;
                    #define XY  (*xy)
                    opcode = IMM();s->r++;
                    if (opcode == 0xCB) {                                           // DD CB d op
                        ea = (uint16_t)(XY.w + (int8_t)IMM());WZ = ea;
                        opcode = IMM();
                        switch (opcode) {
                            #include "../src/z80_indexcb.h"
                        }
                        break;
                    }
                    switch (opcode) {
                        #include "../src/z80_index.h"
                        default:                                                    // Not indexed : the prefix is
                            COST(4,1,2,0);                                          // a NOP, the instruction runs
                            JUMPBY(-1);s->r--;                                      // as it is next time round,
                            z80.eiDelay = true;s->limit = 0;                        // before any interrupt.
                            break;
                    }
                    #undef XY
                    break;
                }
            }
            END_OF_INSTRUCTION();
        } while (cycles < s->limit);
        stopped: ;
    }
    #ifdef Z80_R800
    r800Before = s->before;
    #endif
    z80.pc = PC;z80.af.b.h = A;z80.af.b.l = F;z80.r = s->r;
    z80.totalCycles += cycles;
    return cycles;
}

#undef FC
#undef FN
#undef FP
#undef FX
#undef FH
#undef FY
#undef FZ
#undef FS
#undef A
#undef F
#undef B
#undef C
#undef D
#undef E
#undef H
#undef L
#undef BC
#undef DE
#undef HL
#undef SP
#undef PC
#undef AF
#undef WZ
#undef cycles
#undef INLINE
#undef UNLIKELY
#undef READ
#undef WRITE
#undef READ16
#undef WRITE16
#undef INPORT
#undef OUTPORT
#undef PUSH
#undef POP
#undef ADD8
#undef ADC8
#undef SUB8
#undef SBC8
#undef CP8
#undef AND8
#undef XOR8
#undef OR8
#undef INC8
#undef DEC8
#undef ADD16
#undef ADC16
#undef SBC16
#undef NEG
#undef DAA
#undef CPL
#undef SCF
#undef CCF
#undef RLCA
#undef RRCA
#undef RLA
#undef RRA
#undef RLC8
#undef RRC8
#undef RL8
#undef RR8
#undef SLA8
#undef SRA8
#undef SLL8
#undef SRL8
#undef _BITFlags
#undef LDAIR
#undef INC_FLAGS
#undef RRD
#undef RLD
#undef EXAFAF
#undef POPAF
#undef EXX
#undef _LDBlock
#undef _CPBlock
#undef _IOFlags
#undef _INBlock
#undef _OUTBlock
#undef LDI
#undef LDD
#undef LDIR
#undef LDDR
#undef CPI
#undef CPD
#undef CPIR
#undef CPDR
#undef INI
#undef IND
#undef INIR
#undef INDR
#undef OUTI
#undef OUTD
#undef OTIR
#undef OTDR
#undef CODING
#undef READING
#undef WRITING
#undef BROKEN
#undef INTERRUPT_NMI
#undef INTERRUPT_IM2
#undef INTERRUPT_IM1
#undef HALT_CYCLES
#undef BLOCK_SHIFT
#undef TAKEN
#undef REPEATED
#undef R800CYC
#undef COST
#undef END_OF_INSTRUCTION
#undef FARJUMP
#undef Z_ACCESS
#undef BLOCK_SIZE
#undef LONGEST
#undef CAREFUL
#undef JUMP
#undef JUMPBY
#undef BRANCH
#undef IMM
#undef IMM16
#undef BEFORE_PORT
#undef AFTER_PORT
#undef OVERFLOW
#undef BIT
#undef BITMEM
#undef HALT
#undef IM
#undef EI
#undef RETN
#undef REPEAT
#undef OP
#undef NEXT
#undef XY
