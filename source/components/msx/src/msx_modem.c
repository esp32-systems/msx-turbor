// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_modem.c
//      Purpose :   A modem on the RS-232, that dials hosts on the network.
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It is a Hayes one, as the WiFi modems made for old computers are : ATDT bbs.example.org:23 connects to that host by
//      TCP, and from then on what is sent goes to it. +++, with a second of nothing before and after, comes back to
//      commands, and ATO goes on. Commands :
//
//          D[T|P]host[:port]   Dial. The port is 23 if none is given.
//          DL                  The last one again
//          H                   Hang up
//          O                   Back to the call
//          E Q V               Echo, no results, and results as words, each 0 or 1
//          I                   What it is
//          Sn=v Sn?            Registers. S2 is the escape character, S12 its pause in 50ths of a second. The others are only kept
//          NETn                Telnet : 0 never, 1 always, 2 for port 23 (the usual)
//          Z &F                As it was at the start
//          A/                  The last line again. It needs no Return
//
//      Others that are letters and numbers (M1, L2, X4, &D2...) say OK and do nothing. It doesn't answer calls.
//
//      Nothing here waits : the network does what is asked for in a thread of its own (network.c). The modem's time is the MSX's.
//
// *******************************************************************************************

#include <ctype.h>
#include "msx_local.h"
#include "network_module.h"

#define LINE_SIZE       (200)
#define REGISTERS       (32)
#define IN_SIZE         (8192)                                                      // What has come, for the MSX. A power of 2
#define OUT_SIZE        (2048)                                                      // What is to go
#define READ_SIZE       (1024)                                                      // The most asked for at once
#define READ_CLOCKS     (MSX_CLOCK_HZ / 50)                                         // How soon to ask again, if there was nothing
#define ESCAPE_CLOCKS   (MSX_CLOCK_HZ / 50)

#define TELNET_SE       (240)
#define TELNET_SB       (250)
#define TELNET_WILL     (251)
#define TELNET_WONT     (252)
#define TELNET_DO       (253)
#define TELNET_DONT     (254)
#define TELNET_IAC      (255)
#define OPTION_BINARY   (0)
#define OPTION_ECHO     (1)
#define OPTION_NO_GA    (3)

enum { R_OK = 0,R_CONNECT = 1,R_NO_CARRIER = 3,R_ERROR = 4,R_NO_ANSWER = 8,R_NONE = -1 };

static bool isOn = false;
static bool echo,quiet,words;
static uint8_t registers[REGISTERS];
static int telnetWanted;                                                            // ATNET's number

static char line[LINE_SIZE + 1],lastLine[LINE_SIZE + 1],lastHost[LINE_SIZE + 1];
static int lineLength;

static uint8_t *in = NULL,*out;                                                     // (On the heap, once there is a modem.)
static uint32_t inHead,inTail;
static int outCount;

static int connection = -1;                                                         // The network's, -1 if there is no call
static bool isOnline;                                                               // What is sent goes to it
static bool isTelnet;
static int telnetState;                                                             // What has come of a telnet command
static bool hasEnded;                                                               // The other end closed. Said once all is read
static NETREQUEST *opening,*reading,*writing;
static uint64_t readAt,sentAt;                                                      // When to ask again, and when the MSX last sent
static int pluses;

// *******************************************************************************************
//
//                                      To the MSX
//
// *******************************************************************************************

static int _Room(void) { return IN_SIZE - 1 - (int)((inHead - inTail) & (IN_SIZE - 1)); }

static void _Give(uint8_t b) {
    if (_Room() == 0) return;
    in[inHead] = b;inHead = (inHead + 1) & (IN_SIZE - 1);
}

static void _Say(const char *s) { while (*s != '\0') _Give(*s++); }

static void _Result(int n) {
    static const char *const names[9] = { "OK","CONNECT","RING","NO CARRIER","ERROR","","NO DIALTONE","BUSY","NO ANSWER" };
    if (quiet || n == R_NONE) return;
    char text[24];
    if (words) snprintf(text,sizeof(text),"\r\n%s\r\n",names[n]); else snprintf(text,sizeof(text),"%d\r",n);
    _Say(text);
}

// *******************************************************************************************
//
//                                        The call
//
// *******************************************************************************************

static void _Forget(NETREQUEST **r) { if (*r != NULL) NETForget(*r); *r = NULL; }

void MDMHangUp(void) {
    _Forget(&opening);                                                              // (It is closed, if it opens after this.)
    _Forget(&reading);_Forget(&writing);
    if (connection >= 0) { NETREQUEST *r = NETAsk(NET_CLOSE,connection,NULL,0);if (r != NULL) NETForget(r); }
    connection = -1;isOnline = hasEnded = false;outCount = pluses = telnetState = 0;
}

static int _Dial(const char *host) {
    char name[LINE_SIZE + 16];
    while (*host == ' ') host++;
    if (*host == '\0') return R_ERROR;
    if (host != lastHost) snprintf(lastHost,sizeof(lastHost),"%s",host);
    const char *colon = strrchr(lastHost,':');
    const int port = (colon == NULL) ? 23 : atoi(colon + 1);
    snprintf(name,sizeof(name),"tcp://%s%s",lastHost,(colon == NULL) ? ":23" : "");
    isTelnet = (telnetWanted == 1) || (telnetWanted == 2 && port == 23);
    NETInitialise();                                                                // (It does nothing if it has been.)
    opening = NETAsk(NET_OPEN,-1,name,strlen(name) + 1);
    LOG("Modem : dials %s",name);
    return (opening == NULL) ? R_ERROR : R_NONE;
}

static void _Send(uint8_t b) { if (outCount < OUT_SIZE) out[outCount++] = b; }

/**
 * @brief      A byte has come, when the other end may send telnet commands. It is asked not to use
 *             any, but for those that make it plain.
 */
static void _Telnet(uint8_t b) {
    switch (telnetState) {
        case 0:
            if (b == TELNET_IAC) telnetState = TELNET_IAC; else _Give(b);
            break;
        case TELNET_IAC:
            telnetState = (b >= TELNET_SB && b <= TELNET_DONT) ? b : 0;
            if (b == TELNET_IAC) _Give(b);
            break;
        case TELNET_SB: if (b == TELNET_IAC) telnetState = TELNET_SE;break;         // To the end of what it is telling
        case TELNET_SE: telnetState = (b == TELNET_SE) ? 0 : TELNET_SB;break;
        default: {
            const bool plain = b == OPTION_BINARY || b == OPTION_NO_GA;
            if (telnetState == TELNET_WILL) { _Send(TELNET_IAC);_Send((plain || b == OPTION_ECHO) ? TELNET_DO : TELNET_DONT);_Send(b); }
            if (telnetState == TELNET_DO) { _Send(TELNET_IAC);_Send(plain ? TELNET_WILL : TELNET_WONT);_Send(b); }
            telnetState = 0;
        }
    }
}

// *******************************************************************************************
//
//                                        Commands
//
// *******************************************************************************************

static void _Defaults(void) {
    echo = words = true;quiet = false;telnetWanted = 2;
    memset(registers,0,sizeof(registers));
    registers[2] = '+';registers[3] = 13;registers[4] = 10;registers[5] = 8;registers[7] = 50;registers[12] = 50;
}

static int _Number(const char **p,int none) {
    if (!isdigit((unsigned char)**p)) return none;
    int n = 0;
    while (isdigit((unsigned char)**p)) { n = (n * 10 + *(*p)++ - '0') % 100000; }
    return n;
}

static int _Register(const char **p) {
    const int n = _Number(p,0);
    if (n >= REGISTERS) return R_ERROR;
    if (**p == '=') { (*p)++;registers[n] = _Number(p,0); }
    else if (**p == '?') {
        char text[16];
        (*p)++;snprintf(text,sizeof(text),"\r\n%03d\r\n",registers[n]);_Say(text);
    }
    return R_OK;
}

/**
 * @brief      Do a line of commands, after the AT.
 *
 * @return     What to say
 */
static int _Commands(const char *p) {
    while (*p != '\0') {
        const char c = toupper((unsigned char)*p++);
        int n;
        switch (c) {
            case ' ': break;
            case 'D': {                                                             // The rest of the line is the host
                if (connection >= 0) return R_ERROR;
                const char d = toupper((unsigned char)*p);
                if (d == 'L' && p[1] == '\0') return _Dial(lastHost);
                if (d == 'T' || d == 'P') p++;                                      // (So a host that starts with one needs it.)
                return _Dial(p);
            }
            case 'H': _Number(&p,0);MDMHangUp();break;
            case 'O':
                _Number(&p,0);
                if (connection < 0) return R_NO_CARRIER;
                isOnline = true;
                return R_CONNECT;
            case 'E': echo = _Number(&p,0) != 0;break;
            case 'Q': quiet = _Number(&p,0) != 0;break;
            case 'V': words = _Number(&p,0) != 0;break;
            case 'I': _Number(&p,0);_Say("\r\nMSX EMULATOR NETWORK MODEM\r\n");break;
            case 'S': n = _Register(&p);if (n != R_OK) return n;break;
            case 'Z': _Number(&p,0);MDMHangUp();_Defaults();break;
            case 'N':
                if (strncasecmp(p,"ET",2) == 0) { p += 2;telnetWanted = _Number(&p,0) % 3;break; }
                _Number(&p,0);break;
            case '&':
                if (toupper((unsigned char)*p) == 'F') _Defaults();
                if (*p != '\0') p++;
                _Number(&p,0);break;
            default:
                if (!isalpha((unsigned char)c)) return R_ERROR;
                _Number(&p,0);
        }
    }
    return R_OK;
}

static void _Line(void) {
    line[lineLength] = '\0';lineLength = 0;
    const char *p = line;
    while (*p == ' ') p++;
    if (strncasecmp(p,"AT",2) != 0) return;
    if (p != lastLine) snprintf(lastLine,sizeof(lastLine),"%s",p);
    _Result(_Commands(p + 2));
}

static void _CommandByte(uint8_t b) {
    if (opening != NULL && b == registers[4]) return;                               // (Some send a line feed after the Return.)
    if (opening != NULL) { MDMHangUp();_Result(R_NO_CARRIER);return; }                // A key stops it dialling
    if (echo) _Give(b);
    b &= 0x7F;
    if (b == registers[3]) { _Line();return; }
    if (b == registers[5] || b == 127) { if (lineLength > 0) lineLength--; return; }
    if (b == '/' && lineLength == 1 && toupper((unsigned char)line[0]) == 'A') { lineLength = snprintf(line,sizeof(line),"%s",lastLine);_Line();return; }
    if (b >= ' ' && lineLength < LINE_SIZE) line[lineLength++] = b;
}

// *******************************************************************************************
//
//                                     The RS-232's side
//
// *******************************************************************************************

void MDMSetOn(int on) {
    if ((on != 0) == isOn) return;
    if (in == NULL && (in = malloc(IN_SIZE + OUT_SIZE)) == NULL) return;
    out = in + IN_SIZE;
    if (isOn) MDMHangUp();
    isOn = (on != 0);
    if (isOn) { _Defaults();NETInitialise(); }
    lineLength = 0;inHead = inTail = 0;
}
int MDMIsOn(void) { return isOn; }

/**
 * @brief      The MSX has sent a byte.
 */
void MDMWrite(uint8_t b) {
    const uint64_t now = MSXClock(),guard = (uint64_t)registers[12] * ESCAPE_CLOCKS;
    if (!isOnline) { _CommandByte(b);return; }
    const bool wasQuiet = now - sentAt >= guard;
    if (b == registers[2] && registers[2] < 128 && ((pluses == 0 && wasQuiet) || (pluses > 0 && pluses < 3 && !wasQuiet))) pluses++;
    else pluses = 0;
    sentAt = now;
    if (b == TELNET_IAC && isTelnet) _Send(b);
    _Send(b);
}

/**
 * @brief      The next byte for the MSX, or -1
 */
int MDMRead(void) {
    if (inHead == inTail) return -1;
    const uint8_t b = in[inTail];
    inTail = (inTail + 1) & (IN_SIZE - 1);
    return b;
}

bool MDMHasCarrier(void) { return connection >= 0; }

/**
 * @brief      See what the network has done, and ask it for more. Once a line.
 */
void MDMUpdate(void) {
    if (!isOn || (opening == NULL && connection < 0)) return;
    const uint64_t now = MSXClock();
    if (opening != NULL) {
        if (!NETIsDone(opening)) return;
        const int n = opening->result;
        _Forget(&opening);
        if (n < 0) { LOG("Modem : no answer (%d)",n);_Result(n == NETERR_NOTFOUND ? R_NO_ANSWER : R_NO_CARRIER);return; }
        connection = n;isOnline = true;hasEnded = false;outCount = pluses = telnetState = 0;sentAt = readAt = now;
        _Result(R_CONNECT);
        return;
    }
    if (pluses == 3 && now - sentAt >= (uint64_t)registers[12] * ESCAPE_CLOCKS) { pluses = 0;isOnline = false;lineLength = 0;_Result(R_OK); }

    if (writing != NULL && NETIsDone(writing)) { if (writing->result < 0) hasEnded = true; _Forget(&writing); }
    if (writing == NULL && outCount > 0 && !hasEnded) {
        writing = NETAsk(NET_WRITE,connection,out,outCount);
        if (writing != NULL) outCount = 0;
    }
    if (reading != NULL && NETIsDone(reading)) {
        const int n = reading->result;
        for (int i = 0;i < n;i++) if (isTelnet) _Telnet(reading->data[i]); else _Give(reading->data[i]);
        readAt = (n > 0) ? now : now + READ_CLOCKS;
        if (n < 0) hasEnded = true;
        _Forget(&reading);
    }
    if (hasEnded) {
        if (inHead == inTail) { MDMHangUp();_Result(R_NO_CARRIER); }                  // (After the last of what it sent)
        return;
    }
    if (reading == NULL && now >= readAt && _Room() > READ_SIZE + 64 && isOnline) reading = NETAsk(NET_READ,connection,NULL,READ_SIZE);
}
