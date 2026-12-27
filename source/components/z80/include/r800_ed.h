// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      r800_ed.h
//      Purpose :   The R800's own instructions : the multiplies (ED prefixed).
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      MULUB A,r   HL = A x r (B, C, D or E) : Z if the result is 0, C if it is over 255.
//      MULUW HL,rr HL x rr (BC or SP) in DE:HL : Z if the result is 0, C if it is over $FFFF.
//      S, H, P/V and N are cleared. (From the R800's documentation, as in the turbo R
//      technical handbook.) They take 14 and 36 cycles ; the extra over the 2 of the instruction is
//      R800_INTERNAL().
//
#define _MULUB(r) { HL = (uint16_t)A * (r);F = (F & (FX | FY)) | (HL == 0 ? FZ : 0) | (HL > 0xFF ? FC : 0);R800_INTERNAL(12); }
#define _MULUW(r) { uint32_t m = (uint32_t)HL * (r);HL = m & 0xFFFF;DE = m >> 16; \
                    F = (F & (FX | FY)) | (m == 0 ? FZ : 0) | (DE != 0 ? FC : 0);R800_INTERNAL(34); }
case 0xC1: _MULUB(B);COST(8,2,2,0);break;
case 0xC9: _MULUB(C);COST(8,2,2,0);break;
case 0xD1: _MULUB(D);COST(8,2,2,0);break;
case 0xD9: _MULUB(E);COST(8,2,2,0);break;
case 0xC3: _MULUW(BC);COST(8,2,2,0);break;
case 0xF3: _MULUW(SP);COST(8,2,2,0);break;
#undef _MULUB
#undef _MULUW
