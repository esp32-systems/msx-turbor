// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_ppi.c
//      Purpose :   The 8255 PPI ($A8-$AB) : the primary slots, the keyboard, the cassette
//                  motor and output, the key click ; and the joysticks, from the USB pads.
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Port A ($A8)    the primary slot of each page.
//      Port B ($A9)    the keys of the row port C selects, a 0 bit for a key that is down.
//      Port C ($AA)    bits 0-3 the keyboard row, 4 the cassette motor (0 on), 5 the cassette
//                      output, 6 the CAPS lamp (0 on), 7 the key click.
//      $AB             the mode, or setting / clearing one bit of port C.
//
//      The keyboard is 11 rows of 8 (12 on the Panasonic machines, with YES / NO). PC keys
//      are mapped by position, the UK layout for the MSX1 and MSX2, the Japanese (JIS) one
//      on the MSX2+ and turbo R. The others :
//
//          F1-F5 F1-F5     F6 SELECT       F7 STOP (and Pause, End)        Home HOME
//          Insert INS      Delete DEL      Left Alt GRAPH  Right Alt CODE  Caps Lock CAPS
//          Page Up : the Japanese machines' YES (実行), Page Down NO (取消)
//
//      The cursor keys, with Right Ctrl as fire, are also joystick 1. USB gamepad 1 is
//      joystick 1, gamepad 2 joystick 2.
//
// *******************************************************************************************

#include "msx_local.h"
#include "keyboard_module.h"
#include "hid_module.h"
#include "usb_keycodes.h"

#define ROWS            (12)
#define K(row,bit)      ((uint8_t)(((row) << 3) | (bit)))                           // A key : row and bit
#define NOKEY           (0xFF)

#define MK_SHIFT        K(6,0)
#define MK_CTRL         K(6,1)
#define MK_RETURN       K(7,7)

static uint8_t matrix[ROWS];                                                        // The keys, 0 down
static uint8_t held[ROWS];                                                          // Held down by the machine (1 bits)
static uint8_t portC;
static bool japanese = false;
static uint8_t usbToKey[256];
static uint8_t joystick[2];                                                         // 1 bits pressed : up 1 down 2 left 4
                                                                                    // right 8 A $10 B $20
//
//      USB key -> MSX key, the same on both layouts.
//
static const struct { uint8_t usb,key; } commonKeys[] = {
    { KEY_0,K(0,0) },{ KEY_1,K(0,1) },{ KEY_2,K(0,2) },{ KEY_3,K(0,3) },
    { KEY_4,K(0,4) },{ KEY_5,K(0,5) },{ KEY_6,K(0,6) },{ KEY_7,K(0,7) },
    { KEY_8,K(1,0) },{ KEY_9,K(1,1) },{ KEY_MINUS,K(1,2) },
    { KEY_COMMA,K(2,2) },{ KEY_DOT,K(2,3) },{ KEY_SLASH,K(2,4) },
    { KEY_A,K(2,6) },{ KEY_B,K(2,7) },
    { KEY_C,K(3,0) },{ KEY_D,K(3,1) },{ KEY_E,K(3,2) },{ KEY_F,K(3,3) },
    { KEY_G,K(3,4) },{ KEY_H,K(3,5) },{ KEY_I,K(3,6) },{ KEY_J,K(3,7) },
    { KEY_K,K(4,0) },{ KEY_L,K(4,1) },{ KEY_M,K(4,2) },{ KEY_N,K(4,3) },
    { KEY_O,K(4,4) },{ KEY_P,K(4,5) },{ KEY_Q,K(4,6) },{ KEY_R,K(4,7) },
    { KEY_S,K(5,0) },{ KEY_T,K(5,1) },{ KEY_U,K(5,2) },{ KEY_V,K(5,3) },
    { KEY_W,K(5,4) },{ KEY_X,K(5,5) },{ KEY_Y,K(5,6) },{ KEY_Z,K(5,7) },
    { KEY_LEFTSHIFT,K(6,0) },{ KEY_RIGHTSHIFT,K(6,0) },{ KEY_LEFTCTRL,K(6,1) },
    { KEY_LEFTALT,K(6,2) },{ KEY_CAPSLOCK,K(6,3) },{ KEY_RIGHTALT,K(6,4) },
    { KEY_F1,K(6,5) },{ KEY_F2,K(6,6) },{ KEY_F3,K(6,7) },
    { KEY_F4,K(7,0) },{ KEY_F5,K(7,1) },{ KEY_ESC,K(7,2) },{ KEY_TAB,K(7,3) },
    { KEY_F7,K(7,4) },{ KEY_PAUSE,K(7,4) },{ KEY_END,K(7,4) },
    { KEY_BACKSPACE,K(7,5) },{ KEY_F6,K(7,6) },{ KEY_ENTER,K(7,7) },
    { KEY_SPACE,K(8,0) },{ KEY_HOME,K(8,1) },{ KEY_INSERT,K(8,2) },{ KEY_DELETE,K(8,3) },
    { KEY_LEFT,K(8,4) },{ KEY_UP,K(8,5) },{ KEY_DOWN,K(8,6) },{ KEY_RIGHT,K(8,7) },
    { KEY_KPASTERISK,K(9,0) },{ KEY_KPPLUS,K(9,1) },{ KEY_KPSLASH,K(9,2) },{ KEY_KP0,K(9,3) },
    { KEY_KP1,K(9,4) },{ KEY_KP2,K(9,5) },{ KEY_KP3,K(9,6) },{ KEY_KP4,K(9,7) },
    { KEY_KP5,K(10,0) },{ KEY_KP6,K(10,1) },{ KEY_KP7,K(10,2) },{ KEY_KP8,K(10,3) },
    { KEY_KP9,K(10,4) },{ KEY_KPMINUS,K(10,5) },{ KEY_KPDOT,K(10,7) },{ KEY_KPENTER,K(7,7) },
    { KEY_PAGEUP,K(11,1) },{ KEY_PAGEDOWN,K(11,3) },
};

//
//      By position : the UK (international) MSX, and the Japanese.
//
static const struct { uint8_t usb,key; } ukKeys[] = {
    { KEY_EQUAL,K(1,3) },{ KEY_BACKSLASH,K(1,4) },{ KEY_HASHTILDE,K(1,4) },
    { KEY_LEFTBRACE,K(1,5) },{ KEY_RIGHTBRACE,K(1,6) },{ KEY_SEMICOLON,K(1,7) },
    { KEY_APOSTROPHE,K(2,0) },{ KEY_GRAVE,K(2,1) },{ KEY_102ND,K(2,5) },
};

static const struct { uint8_t usb,key; } jisKeys[] = {
    { KEY_EQUAL,K(1,3) },{ KEY_GRAVE,K(1,4) },{ KEY_LEFTBRACE,K(1,5) },
    { KEY_RIGHTBRACE,K(1,6) },{ KEY_SEMICOLON,K(1,7) },{ KEY_APOSTROPHE,K(2,0) },
    { KEY_BACKSLASH,K(2,1) },{ KEY_HASHTILDE,K(2,1) },{ KEY_102ND,K(2,5) },
};

//
//      Typing : ASCII 32-126 -> key, with $80 set if it is shifted, for each layout.
//      Built from the layout's rows 0-2 (unshifted and shifted characters).
//
static const char *ukRows[3][2] = {
    { "01234567",")!@#$%^&" },{ "89-=\\[];","*(_+|{}:" },{ "'`,./\001ab","\"~<>?\001AB" }
};
static const char *jisRows[3][2] = {
    { "01234567","\001!\"#$%&'" },{ "89-^\\@[;","()=~|`{+" },{ ":],./\001ab","*}<>?_AB" }
};
static uint8_t asciiKey[128];

#define TYPE_FRAMES     (3)                                                         // Frames down, and up, a key : the
                                                                                    // BIOS reads the keys every 3rd interrupt.
static bool waitForUp = false;
static uint8_t heldButtons[2];                                                      // control.py's joysticks
static int heldFrames[2];                                                           // For how long, 0 until changed
static char typing[512];
static int typeHead = 0,typeTail = 0;
static int typeKey = -1,typeFrames = 0;

// *******************************************************************************************
//
//                                      Ports
//
// *******************************************************************************************

static uint8_t _PPIIn(uint16_t port) {
    switch (port & 3) {
        case 0: return MSXGetPrimarySlots();
        case 1: {
            int row = portC & 0x0F;
            return (row < ROWS) ? (matrix[row] & ~held[row]) : 0xFF;
        }
        case 2: return portC;
    }
    return 0xFF;
}

static void _PPIOut(uint16_t port,uint8_t value) {
    switch (port & 3) {
        case 0: MSXSetPrimarySlots(value);break;
        case 2: SNDCatchUp();portC = value;break;
        case 3:
            SNDCatchUp();
            if (value & 0x80) {                                                     // Mode : the outputs go to 0
                portC = 0;
            } else {                                                                // One bit of port C
                int bit = (value >> 1) & 7;
                portC = (value & 1) ? (portC | (1 << bit)) : (portC & ~(1 << bit));
            }
            break;
    }
}

bool PPICassetteMotor(void) { return (portC & 0x10) == 0; }
bool PPICassetteOutput(void) { return (portC & 0x20) != 0; }
bool PPIKeyClick(void) { return (portC & 0x80) != 0; }

// *******************************************************************************************
//
//                                      Set up
//
// *******************************************************************************************

/**
 * @brief      Put the PPI on its ports, with the keyboard layout.
 *
 * @param[in]  isJapanese  The JIS layout (MSX2+, turbo R)
 */
void PPIInitialise(bool isJapanese) {
    japanese = isJapanese;
    memset(usbToKey,NOKEY,sizeof(usbToKey));
    for (unsigned i = 0;i < sizeof(commonKeys) / sizeof(commonKeys[0]);i++) usbToKey[commonKeys[i].usb] = commonKeys[i].key;
    if (japanese) {
        for (unsigned i = 0;i < sizeof(jisKeys) / sizeof(jisKeys[0]);i++) usbToKey[jisKeys[i].usb] = jisKeys[i].key;
    } else {
        for (unsigned i = 0;i < sizeof(ukKeys) / sizeof(ukKeys[0]);i++) usbToKey[ukKeys[i].usb] = ukKeys[i].key;
    }
    memset(asciiKey,NOKEY,sizeof(asciiKey));
    for (int c = 'c';c <= 'z';c++) {                                                // Letters from c, row 3 bit 0
        int n = c - 'c' + 8 * 3;
        asciiKey[c] = (uint8_t)n;asciiKey[c - 32] = (uint8_t)(n | 0x80);
    }
    const char *(*rows)[2] = japanese ? jisRows : ukRows;
    for (int r = 0;r < 3;r++) {
        for (int s = 0;s < 2;s++) {
            for (int b = 0;b < 8;b++) {
                uint8_t c = (uint8_t)rows[r][s][b];
                if (c >= 32 && c < 128 && asciiKey[c] == NOKEY) asciiKey[c] = K(r,b) | (s ? 0x80 : 0);
            }
        }
    }
    asciiKey[' '] = K(8,0);
    MSXIORegister(0xA8,4,_PPIIn,_PPIOut);
    PPIReset();
}

void PPIReset(void) {
    memset(matrix,0xFF,sizeof(matrix));
    portC = 0;
    typeHead = typeTail = 0;typeKey = -1;
}

/**
 * @brief      Keep a key held down (or let it go), whatever the keyboard does.
 */
void PPIHoldKey(int row,int bit,bool down) {
    if (down) held[row] |= (1 << bit); else held[row] &= ~(1 << bit);
}

// *******************************************************************************************
//
//                              The keyboard, read once a frame
//
// *******************************************************************************************

static inline void _Press(uint8_t key) {
    if (key != NOKEY) matrix[key >> 3] &= ~(1 << (key & 7));
}

void MSXKeyboardWait(void) { waitForUp = true; }

void MSXHoldJoystick(int player,uint8_t buttons,int frames) {
    heldButtons[player & 1] = buttons;heldFrames[player & 1] = frames;
}

/**
 * @return     Characters still to type.
 */
int MSXTypingLeft(void) {
    return (typeTail - typeHead + (int)sizeof(typing)) % (int)sizeof(typing) + (typeKey >= 0 ? 1 : 0);
}

/**
 * @brief      Type some text : \n is RETURN.
 */
void MSXTypeText(const char *text) {
    while (*text != '\0') {
        int next = (typeTail + 1) % (int)sizeof(typing);
        if (next == typeHead) break;
        typing[typeTail] = *text++;
        typeTail = next;
    }
}

/**
 * @brief      The next key of the text being typed, down for a few frames then up.
 */
static void _TypeUpdate(void) {
    if (typeKey < 0) {
        if (typeHead == typeTail) return;
        uint8_t c = (uint8_t)typing[typeHead];
        typeHead = (typeHead + 1) % (int)sizeof(typing);
        typeKey = (c == '\n') ? MK_RETURN : (c < 128 ? asciiKey[c] : NOKEY);
        typeFrames = TYPE_FRAMES * 2;
        if (typeKey == NOKEY) { typeKey = -1;return; }
    }
    if (typeFrames > TYPE_FRAMES) {
        _Press(typeKey & 0x7F);
        if (typeKey & 0x80) _Press(MK_SHIFT);
    }
    if (--typeFrames <= 0) typeKey = -1;
}

/**
 * @brief      Read the PC keyboard and the gamepads into the matrix and the joysticks.
 */
void PPIUpdateKeyboard(void) {
    memset(matrix,0xFF,sizeof(matrix));
    for (int p = 0;p < 2;p++) {
        joystick[p] = heldButtons[p];
        if (heldFrames[p] > 0 && --heldFrames[p] == 0) heldButtons[p] = 0;
    }
    if (waitForUp) {                                                                // The menu's keys are still down.
        waitForUp = false;
        for (int u = 0;u < 256;u++) waitForUp |= KBDIsUSBKeyDown(u);
        if (waitForUp) { _TypeUpdate();return; }
    }
    for (int u = 0;u < 256;u++) {
        if (usbToKey[u] != NOKEY && KBDIsUSBKeyDown(u)) _Press(usbToKey[u]);
    }
    if (KBDIsUSBKeyDown(KEY_UP)) joystick[0] |= 0x01;
    if (KBDIsUSBKeyDown(KEY_DOWN)) joystick[0] |= 0x02;
    if (KBDIsUSBKeyDown(KEY_LEFT)) joystick[0] |= 0x04;
    if (KBDIsUSBKeyDown(KEY_RIGHT)) joystick[0] |= 0x08;
    if (KBDIsUSBKeyDown(KEY_RIGHTCTRL)) joystick[0] |= 0x10;
    if (KBDIsUSBKeyDown(KEY_RIGHTMETA)) joystick[0] |= 0x20;
    for (int p = 0;p < 2;p++) {
        HIDGAMEPAD *pad = HIDReadGamepad(p);
        if (pad == NULL || !pad->connected) continue;
        if (pad->dy < 0) joystick[p] |= 0x01;
        if (pad->dy > 0) joystick[p] |= 0x02;
        if (pad->dx < 0) joystick[p] |= 0x04;
        if (pad->dx > 0) joystick[p] |= 0x08;
        if (pad->a || pad->x) joystick[p] |= 0x10;
        if (pad->b || pad->y) joystick[p] |= 0x20;
    }
    _TypeUpdate();
}

/**
 * @return     Joystick port 0 or 1 as the PSG reads it : bits 0-5 up, down, left, right,
 *             A, B, 0 when pressed.
 */
uint8_t PPIJoystick(int port) {
    return (~joystick[port & 1]) & 0x3F;
}
