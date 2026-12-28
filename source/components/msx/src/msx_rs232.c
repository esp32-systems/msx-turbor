// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_rs232.c
//      Purpose :   The RS-232 cartridge, on the UART (the UEXT connector, or a TCP port on the PC).
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      As ASCII's standard for the MSX has it, for the program in its ROM. Written from the 8251's and 8253's data sheets.
//
//          $80     8251 : the byte to send, or that has come
//          $81     8251 : writing, its mode after a reset, then commands ; reading, its status
//          $82     writing : bit 0 is 0 for an interrupt when a byte comes. Reading : bit 7 is 0 if it can be sent to (CTS),
//                  bit 0 is 0 if there is a carrier
//          $84-$87 8253 : counter 0 gives the speed bytes come at, 1 they are sent at, from 1.8432MHz
//
//      The two speeds are the same here, counter 1's. Bytes come no faster than that, so that a program isn't given more
//      than it would be.
//
// *******************************************************************************************

#include "msx_local.h"
#include "msx_machines.h"

#define CLOCK           (1843200)

#define STATUS_CAN_SEND (0x01)
#define STATUS_HAS_COME (0x02)
#define STATUS_SENT     (0x04)
#define STATUS_LOST     (0x10)
#define STATUS_DSR      (0x80)
#define COMMAND_RECEIVE (0x04)
#define COMMAND_CLEAR   (0x10)
#define COMMAND_RESET   (0x40)

static bool present = false;
static bool wantsMode;
static uint8_t mode,command,data,status,mask;
static uint16_t counter[3];
static uint8_t counterMode[3];
static bool highNext[3];
static uint64_t nextByte;                                                           // When another can come
static int byteClocks;                                                              // T-states that one takes

/**
 * @brief      The mode, or the speed, has been set.
 */
static void _SetUp(void) {
    static const int factors[4] = { 1,1,16,64 };
    const int divider = (counter[1] == 0) ? 0x10000 : counter[1];
    const int baud = CLOCK / divider / factors[mode & 3],bits = 5 + ((mode >> 2) & 3);
    if (baud < 50) return;
    byteClocks = (int)((int64_t)MSX_CLOCK_HZ * (bits + 2 + ((mode >> 4) & 1)) / baud);
    COMUartSetup(baud,bits,(mode & 0x10) ? ((mode & 0x20) ? 2 : 1) : 0);
    LOG("RS-232 : %d baud",baud);
}

static void _Interrupt(void) { MSXSetOtherIRQ((status & STATUS_HAS_COME) != 0 && (mask & 1) == 0); }

static uint8_t _In(uint16_t port) {
    switch (port & 7) {
        case 0:
            status &= ~STATUS_HAS_COME;_Interrupt();
            return data;
        case 1: RS2Update();return status;
        case 2: return (MDMIsOn() && !MDMHasCarrier()) ? 0x7F : 0x7E;               // Always CTS, and a carrier but for a modem without a call.
        case 4: case 5: case 6: {
            const int n = (port & 7) - 4;
            highNext[n] = !highNext[n];
            return highNext[n] ? counter[n] & 0xFF : counter[n] >> 8;
        }
    }
    return 0xFF;
}

static void _Out(uint16_t port,uint8_t v) {
    switch (port & 7) {
        case 0: if (MDMIsOn()) MDMWrite(v); else COMUartWrite(v);break;
        case 1:
            if (wantsMode) { wantsMode = false;mode = v;_SetUp();break; }
            command = v;
            if (v & COMMAND_CLEAR) status &= ~STATUS_LOST;
            if (v & COMMAND_RESET) { wantsMode = true;status &= ~(STATUS_HAS_COME | STATUS_LOST);_Interrupt(); }
            break;
        case 2: mask = v;_Interrupt();break;
        case 4: case 5: case 6: {
            const int n = (port & 7) - 4,how = (counterMode[n] >> 4) & 3;
            if (how == 1) counter[n] = v;
            else if (how == 2) counter[n] = v << 8;
            else {
                counter[n] = highNext[n] ? (counter[n] & 0xFF) | (v << 8) : (counter[n] & 0xFF00) | v;
                highNext[n] = !highNext[n];
                if (highNext[n]) break;                                             // (The other half is to come.)
            }
            if (n == 1) _SetUp();
            break;
        }
        case 7:
            if ((v >> 6) == 3 || (v & 0x30) == 0) break;
            counterMode[v >> 6] = v;highNext[v >> 6] = false;
            break;
    }
}

/**
 * @brief      See if a byte has come. Once a line, and when the status is read.
 */
void RS2Update(void) {
    if (!present) return;
    MDMUpdate();
    if ((command & COMMAND_RECEIVE) == 0 || (status & STATUS_HAS_COME)) return;
    const uint64_t now = MSXClock();
    if (now < nextByte) return;
    const int byte = MDMIsOn() ? MDMRead() : COMUartRead();
    if (byte < 0) return;
    data = byte;status |= STATUS_HAS_COME;nextByte = now + byteClocks;
    _Interrupt();
}

/**
 * @brief      There is one : on its ports. (The slots have its ROM : msx_cart.c)
 */
void RS2Initialise(void) {
    MSXIORegister(0x80,8,_In,_Out);
    present = true;
    RS2Reset();
}

void RS2Reset(void) {
    wantsMode = true;mode = 0x4E;command = 0;mask = 0xFF;nextByte = 0;byteClocks = 4096;
    status = STATUS_CAN_SEND | STATUS_SENT | STATUS_DSR;
    memset(counter,0,sizeof(counter));memset(highNext,0,sizeof(highNext));memset(counterMode,0x30,sizeof(counterMode));
}

void RS2Remove(void) { present = false;MDMHangUp(); }
