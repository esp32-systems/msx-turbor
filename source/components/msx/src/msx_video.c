// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      msx_video.c
//      Purpose :   The VDP's lines on the display : 240 lines, each three times the size, in
//                  the middle of the 1280 x 720 display (960 x 720).
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The VDP draws a line (320 pixel values, or 640, or 320 RGB colours in the YJK modes),
//      which is made into a display row, three bytes a pixel, then copied to three lines of
//      the frame buffer (by DMA on the board). A line is only made and copied if its pixels (or
//      the colours) have changed.
//
//      On the board the lines are drawn on core 1, while the CPU runs on core 0. As each line
//      is scanned, core 0 sets its sprite status bits and puts a copy of the VDP's state
//      (registers, palette) in a queue ; the video task on core 1 draws the lines in the queue
//      from those copies. VRAM is not copied : a line is drawn from VRAM as it is a few lines
//      later at most (QUEUE_SIZE). If the queue is full, core 0 waits. On the PC each line is
//      drawn at once, in the same way.
//
// *******************************************************************************************

#include "msx_local.h"
#include "display_module.h"
#include <stdatomic.h>
#ifndef RUNTIME
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

#define SCALE           (3)
#define OUT_WIDTH       (320 * SCALE)
#define OUT_X           ((DSP_WIDTH - OUT_WIDTH) / 2)

static uint32_t colours[256];                                                       // Pixel value -> $RRGGBB
static uint32_t coloursVersion = 0xFFFFFFFF;
static uint32_t lineHash[VDP_DISPLAY_LINES];
static bool lineValid[VDP_DISPLAY_LINES];
static uint8_t *pixels = NULL;
static bool skipDrawing = false;

#define QUEUE_SIZE      (16)                                                        // Lines waiting to be drawn, at most.
#define WAKE_LINES      (8)                                                         // Lines queued before core 1 is woken.
#define VIDEO_TASK_CORE (1)
#define VIDEO_TASK_PRIORITY (6)                                                     // Below sound (10), above USB (5).

typedef struct _VideoLine {
    uint8_t state[VDP_SNAPSHOT_SIZE] __attribute__((aligned(4)));                   // The VDP's state (VDPSnapshot())
    int line;                                                                       // Display line 0-239
} VIDEOLINE;

static VIDEOLINE queue[QUEUE_SIZE];
static atomic_uint queueIn,queueOut;                                                // Lines put in (core 0), drawn (core 1).
#ifndef RUNTIME
static atomic_bool videoAsleep;                                                     // The video task is waiting for a line.
static TaskHandle_t videoTask = NULL;
static void _VideoTask(void *parameter);
#endif

static void _DrawLine(int y,const void *state);
static void _VIDWait(void);

void VIDInitialise(void) {
    if (pixels == NULL) pixels = malloc(VDP_LINE_MAX * 2);
    memset(lineValid,0,sizeof(lineValid));
    #ifndef RUNTIME
    DSPSetWait(_VIDWait);                                                           // Others drawing wait for the lines.
    if (videoTask == NULL) {
        xTaskCreatePinnedToCore(_VideoTask,"video",4096,NULL,VIDEO_TASK_PRIORITY,&videoTask,VIDEO_TASK_CORE);
    }
    #endif
}

/**
 * @brief      Wait until every line queued has been drawn.
 */
static void _VIDWait(void) {
    #ifndef RUNTIME
    if (atomic_load(&videoAsleep)) {                                                // (Fewer than WAKE_LINES waiting.)
        atomic_store(&videoAsleep,false);
        xTaskNotifyGive(videoTask);
    }
    #endif
    while (atomic_load(&queueOut) != atomic_load(&queueIn)) {}
}

/**
 * @brief      Draw every line again, next time (the debugger or menu has been over it).
 */
void MSXRedrawAll(void) {
    _VIDWait();                                                                     // Nothing is being drawn after this.
    memset(lineValid,0,sizeof(lineValid));
}

void VIDSkipDrawing(bool skip) { skipDrawing = skip; }

static void _UpdateColours(void) {
    uint32_t version = VDPColourVersion();
    if (version == coloursVersion) return;
    coloursVersion = version;
    for (int i = 0;i < 256;i++) {
        uint16_t c = VDPGetColour(i);
        uint32_t r = ((c >> 6) & 7) * 255 / 7,g = ((c >> 3) & 7) * 255 / 7,b = (c & 7) * 255 / 7;
        colours[i] = (r << 16) | (g << 8) | b;
    }
}

static inline uint32_t _Level5(uint32_t v) {
    return (v << 3) | (v >> 2);
}

static inline uint8_t *_Put3(uint8_t *p,uint32_t c) {
    uint8_t b = c,g = c >> 8,r = c >> 16;
    p[0] = b;p[1] = g;p[2] = r;p[3] = b;p[4] = g;p[5] = r;p[6] = b;p[7] = g;p[8] = r;
    return p + 9;
}

/**
 * @brief      Display line y (0-239) has been scanned : set its sprite status bits, and
 *             have it drawn (on the board, by core 1).
 */
void VIDOutputLine(int y) {
    VDPSpriteStatus(y);                                                             // (A program can be waiting for them.)
    if (skipDrawing) return;
    unsigned in = atomic_load(&queueIn);
    if (in - atomic_load(&queueOut) >= QUEUE_SIZE) _VIDWait();                      // Full : wait for core 1.
    VIDEOLINE *v = &queue[in % QUEUE_SIZE];
    v->line = y;
    VDPSnapshot(v->state);
    atomic_store(&queueIn,in + 1);
    #ifdef RUNTIME
    _DrawLine(v->line,v->state);                                                    // The PC : at once.
    atomic_store(&queueOut,in + 1);
    #else
    if ((in + 1 - atomic_load(&queueOut) >= WAKE_LINES || y == VDP_DISPLAY_LINES - 1) &&   // Enough lines, or the
        atomic_load(&videoAsleep)) {                                                // last : wake the video task.
        atomic_store(&videoAsleep,false);
        xTaskNotifyGive(videoTask);
    }
    #endif
}

#ifndef RUNTIME
/**
 * @brief      The video task (core 1) : draw the lines queued, sleeping when there are none.
 */
static void _VideoTask(void *parameter) {
    (void)parameter;
    while (true) {
        unsigned out = atomic_load(&queueOut);
        if (out == atomic_load(&queueIn)) {                                         // Nothing to draw : sleep, unless a
            atomic_store(&videoAsleep,true);                                        // line came in meanwhile.
            if (out == atomic_load(&queueIn)) ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
            atomic_store(&videoAsleep,false);
            continue;
        }
        VIDEOLINE *v = &queue[out % QUEUE_SIZE];
        uint64_t t0 = COMClockMicroseconds();
        _DrawLine(v->line,v->state);
        msxTimeDraw += COMClockMicroseconds() - t0;
        atomic_store(&queueOut,out + 1);
    }
}
#endif

/**
 * @brief      Draw display line y (0-239), from a copy of the VDP's state.
 */
static void _DrawLine(int y,const void *state) {
    VDPRenderFrom(state);
    _UpdateColours();
    int count = VDPRenderLine(y,pixels);
    int bytes = (count == VDP_LINE_RGB) ? 640 : count;                              // Unchanged (the same pixels and
    uint32_t hash = 2166136261u ^ coloursVersion ^ (uint32_t)count;                // colours) : nothing to do.
    const uint32_t *w = (const uint32_t *)(const void *)pixels;
    for (int i = 0;i < bytes / 4;i++) hash = (hash ^ w[i]) * 16777619u;
    if (lineValid[y] && lineHash[y] == hash) return;
    lineValid[y] = true;lineHash[y] = hash;
    uint8_t *row = DSPRowBuffer();
    uint8_t *out = row + OUT_X * DSP_BYTES_PER_PIXEL;
    if (count == VDP_LINE_RGB) {
        const uint16_t *rgb = (const uint16_t *)(const void *)pixels;
        for (int i = 0;i < 320;i++) {
            uint32_t c = rgb[i];
            out = _Put3(out,(_Level5((c >> 10) & 31) << 16) | (_Level5((c >> 5) & 31) << 8) | _Level5(c & 31));
        }
    } else if (count == 320) {
        for (int i = 0;i < 320;i++) out = _Put3(out,colours[pixels[i]]);
    } else {
        for (int i = 0;i < 640;i += 2) {                                            // 2 pixels to 3
            uint32_t a = colours[pixels[i]],b = colours[pixels[i + 1]];
            out[0] = a;out[1] = a >> 8;out[2] = a >> 16;
            out[3] = a;out[4] = a >> 8;out[5] = a >> 16;
            out[6] = b;out[7] = b >> 8;out[8] = b >> 16;
            out += 9;
        }
    }
    DSPRowOutput(row,OUT_X * DSP_BYTES_PER_PIXEL,OUT_WIDTH * DSP_BYTES_PER_PIXEL,y * SCALE,SCALE);
}
