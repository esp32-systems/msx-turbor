// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_rtc.c
//      Purpose :   The RP5C01 real time clock ($B4 register, $B5 data), and its CMOS memory.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Written from Ricoh's RP5C01 data sheet. 16 registers of 4 bits : 0-12 are in one of
//      four blocks, chosen by the mode register (13, bits 0-1) ; 14 is the test register,
//      15 the reset register.
//
//          Block 0     the time : seconds, minutes, hours, day of the week, day, month, year
//                      (units then tens each, BCD)
//          Block 1     the alarm, the 12/24 hour switch (10) and the leap year counter (11)
//          Block 2, 3  RAM : the MSX keeps its settings there (screen, colours, beep ...)
//
//      The time is the PC's (or the board's) clock, plus whatever the MSX has set it
//      forward or back by. Blocks 1 to 3 are saved to a file on the storage when changed.
//      Reading gives the 4 bits, with the top 4 set.
//
// *******************************************************************************************

#include "msx_local.h"
#include <time.h>

static uint8_t address;
static uint8_t mode,test;
static uint8_t blocks[4][13];
static int64_t offset = 0;                                                          // Seconds the MSX's time is ahead
static char cmosName[64];
static bool dirty = false;

static void _GetTime(struct tm *t) {
    time_t now = time(NULL) + offset;
    #ifdef _WIN32
    gmtime_s(t,&now);                                                         // (The same, the other way round.)
    #else
    gmtime_r(&now,t);
    #endif
}

/**
 * @return     Seconds since 1970 of a UTC time (timegm(), which not every C library has).
 */
static int64_t _Seconds(const struct tm *t) {
    int y = t->tm_year + 1900,m = t->tm_mon + 1;
    y -= (m <= 2);                                                                  // Days from the civil date, March
    int era = (y >= 0 ? y : y - 399) / 400;                                         // based years.
    int yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + t->tm_mday - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    int64_t days = (int64_t)era * 146097 + doe - 719468;
    return days * 86400 + t->tm_hour * 3600 + t->tm_min * 60 + t->tm_sec;
}

static void _SetTime(struct tm *t) {
    offset = _Seconds(t) - (int64_t)time(NULL);
}

/**
 * @brief      Read a time register (block 0).
 */
static uint8_t _ReadTime(int r) {
    struct tm t;_GetTime(&t);
    int year = (t.tm_year + 1900 - 1980) % 100;                                     // The MSX counts from 1980
    int hour = t.tm_hour;
    if ((blocks[1][10] & 1) == 0) {                                                 // 12 hour : bit 1 of the tens is PM
        int h = hour % 12;if (h == 0) h = 12;
        if (r == 4) return h % 10;
        if (r == 5) return (h / 10) | (hour >= 12 ? 2 : 0);
    }
    switch (r) {
        case 0: return t.tm_sec % 10;           case 1: return t.tm_sec / 10;
        case 2: return t.tm_min % 10;           case 3: return t.tm_min / 10;
        case 4: return hour % 10;               case 5: return hour / 10;
        case 6: return t.tm_wday;
        case 7: return t.tm_mday % 10;          case 8: return t.tm_mday / 10;
        case 9: return (t.tm_mon + 1) % 10;     case 10: return (t.tm_mon + 1) / 10;
        case 11: return year % 10;              case 12: return year / 10;
    }
    return 0;
}

/**
 * @brief      Write a time register : the field changes, the rest stays.
 */
static void _WriteTime(int r,int v) {
    struct tm t;_GetTime(&t);
    int year = t.tm_year + 1900 - 1980;
    int mon = t.tm_mon + 1;
    switch (r) {
        case 0: t.tm_sec = (t.tm_sec / 10) * 10 + v;break;
        case 1: t.tm_sec = (t.tm_sec % 10) + v * 10;break;
        case 2: t.tm_min = (t.tm_min / 10) * 10 + v;break;
        case 3: t.tm_min = (t.tm_min % 10) + v * 10;break;
        case 4: t.tm_hour = (t.tm_hour / 10) * 10 + v;break;
        case 5: t.tm_hour = (t.tm_hour % 10) + (v & 3) * 10;break;
        case 7: t.tm_mday = (t.tm_mday / 10) * 10 + v;break;
        case 8: t.tm_mday = (t.tm_mday % 10) + v * 10;break;
        case 9: mon = (mon / 10) * 10 + v;break;
        case 10: mon = (mon % 10) + v * 10;break;
        case 11: year = (year / 10) * 10 + v;break;
        case 12: year = (year % 10) + v * 10;break;
        default: return;                                                            // (Day of the week follows.)
    }
    if (t.tm_mday < 1) t.tm_mday = 1;
    if (mon < 1) mon = 1;
    if (mon > 12) mon = 12;
    t.tm_mon = mon - 1;t.tm_year = year + 1980 - 1900;
    _SetTime(&t);
}

static uint8_t _RTCIn(uint16_t port) {
    uint8_t v = 0x0F;
    switch (address) {
        case 13: v = mode;break;
        case 14: case 15: v = 0x0F;break;
        default: {
            int block = mode & 3;
            v = (block == 0) ? _ReadTime(address) : blocks[block][address];
            break;
        }
    }
    return v | 0xF0;
}

static void _RTCOut(uint16_t port,uint8_t value) {
    if ((port & 1) == 0) { address = value & 0x0F;return; }
    value &= 0x0F;
    switch (address) {
        case 13: mode = value;break;
        case 14: test = value;break;
        case 15: break;                                                             // Reset : the alarm, the 1Hz divider
        default: {
            int block = mode & 3;
            if (block == 0) _WriteTime(address,value);
            else if (blocks[block][address] != value) { blocks[block][address] = value;dirty = true; }
            break;
        }
    }
}

/**
 * @brief      Put the RTC on its ports, with its CMOS file.
 */
void RTCInitialise(const char *name) {
    snprintf(cmosName,sizeof(cmosName),"%s",name);
    memset(blocks,0,sizeof(blocks));
    blocks[1][10] = 1;                                                              // 24 hour
    uint32_t size;
    uint8_t *data = MSXLoadFile(cmosName,&size);
    if (data != NULL) {
        if (size >= 3 * 13) memcpy(blocks[1],data,3 * 13);
        free(data);
    }
    MSXIORegister(0xB4,2,_RTCIn,_RTCOut);
}

void RTCReset(void) {
    mode = 0;test = 0;address = 0;
}

/**
 * @brief      Save the CMOS if it has changed (called once a second).
 */
void RTCSave(void) {
    if (!dirty) return;
    dirty = false;
    if (!MSXSaveFile(cmosName,blocks[1],3 * 13)) LOG("Can't save %s",cmosName);
}
