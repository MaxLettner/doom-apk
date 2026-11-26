// android port layer for doomgeneric: NativeActivity window, touch controls, timing
#include <android_native_app_glue.h>
#include <android/asset_manager.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "doomgeneric.h"
#include "doomkeys.h"

#define WAD_NAME "doom1.wad"
#define WEAPON_KEY 'q'      // unused by doom, bound to key_nextweapon after start
#define STICK_DEAD_ZONE 12  // in doom buffer pixels
#define MAX_TOUCHES 10
#define QUEUE_SIZE 64

#define BUTTON_W 110
#define BUTTON_H 66
#define BUTTON_GAP 12
#define BUTTON_MARGIN 8
#define FONT_SCALE 4

extern int key_nextweapon;

typedef struct { const char *label; unsigned char key; } Button;

// right edge, top to bottom; fire sits lowest, closest to the thumb
static const Button buttons[] = {
    {"ESC", KEY_ESCAPE}, {"ENTER", KEY_ENTER}, {"WPN", WEAPON_KEY}, {"USE", KEY_USE}, {"FIRE", KEY_FIRE},
};
#define BUTTON_COUNT (int)(sizeof(buttons) / sizeof(buttons[0]))

// 3x5 glyphs for the button labels, rows top to bottom
static const struct { char c; const char *rows; } glyphs[] = {
    {'C', "111100100100111"}, {'E', "111100111100111"}, {'F', "111100110100100"}, {'I', "111010010010111"},
    {'N', "110101101101101"}, {'P', "110101110100100"}, {'R', "110101110101101"}, {'S', "111100111001111"},
    {'T', "111010010010010"}, {'U', "101101101101111"}, {'W', "101101111111101"},
};

typedef struct { int id; int stick; float x0, y0, x, y; } Touch;  // stick touches remember where they started

static struct android_app *app;
static int started;
static int screenW, screenH;  // real window size, for touch coordinates
static int bufWidth;          // buffer width in doom pixels, height is DOOMGENERIC_RESY
static Touch touches[MAX_TOUCHES];
static int touchCount;
static unsigned char held[256];  // keys the touch controls currently hold down
static unsigned short queue[QUEUE_SIZE];
static int queueHead, queueTail;

static void pushKey(int pressed, unsigned char key) {
    queue[queueTail] = (unsigned short)(pressed << 8 | key);
    queueTail = (queueTail + 1) % QUEUE_SIZE;
}

static int buttonY(int i) {
    return BUTTON_GAP + i * (BUTTON_H + BUTTON_GAP);
}

static int buttonAt(float x, float y) {
    if (x < bufWidth - BUTTON_W - BUTTON_MARGIN) return -1;
    for (int i = 0; i < BUTTON_COUNT; i++)
        if (y >= buttonY(i) - BUTTON_GAP / 2 && y < buttonY(i) + BUTTON_H + BUTTON_GAP / 2) return i;
    return -1;
}

// turns the current touches into key presses and releases
static void updateKeys(void) {
    unsigned char want[256] = {0};
    for (int i = 0; i < touchCount; i++) {
        Touch *t = &touches[i];
        if (t->stick) {
            float dx = t->x - t->x0, dy = t->y - t->y0;
            if (dy < -STICK_DEAD_ZONE) want[KEY_UPARROW] = 1;
            if (dy > STICK_DEAD_ZONE) want[KEY_DOWNARROW] = 1;
            if (dx < -STICK_DEAD_ZONE) want[KEY_LEFTARROW] = 1;
            if (dx > STICK_DEAD_ZONE) want[KEY_RIGHTARROW] = 1;
            continue;
        }
        int b = buttonAt(t->x, t->y);
        if (b >= 0) want[buttons[b].key] = 1;
    }
    for (int k = 0; k < 256; k++) {
        if (want[k] == held[k]) continue;
        held[k] = want[k];
        pushKey(want[k], (unsigned char)k);
    }
}

// rebuilds the touch list from the pointers still down in this event
static void onMotion(const AInputEvent *e) {
    int action = AMotionEvent_getAction(e);
    int masked = action & AMOTION_EVENT_ACTION_MASK;
    size_t lifted = (size_t)((action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
    Touch next[MAX_TOUCHES];
    int n = 0;
    if (masked != AMOTION_EVENT_ACTION_UP && masked != AMOTION_EVENT_ACTION_CANCEL) {
        size_t count = AMotionEvent_getPointerCount(e);
        for (size_t i = 0; i < count && n < MAX_TOUCHES; i++) {
            if (masked == AMOTION_EVENT_ACTION_POINTER_UP && i == lifted) continue;
            int id = AMotionEvent_getPointerId(e, i);
            float x = AMotionEvent_getX(e, i) * bufWidth / screenW;
            float y = AMotionEvent_getY(e, i) * DOOMGENERIC_RESY / screenH;
            Touch t = {id, x < bufWidth / 2, x, y, x, y};
            for (int j = 0; j < touchCount; j++) {
                if (touches[j].id != id) continue;
                t = touches[j];
                t.x = x;
                t.y = y;
            }
            next[n++] = t;
        }
    }
    memcpy(touches, next, sizeof(next));
    touchCount = n;
    updateKeys();
}

static int32_t onInput(struct android_app *a, AInputEvent *e) {
    if (AInputEvent_getType(e) == AINPUT_EVENT_TYPE_KEY) {
        if (AKeyEvent_getKeyCode(e) != AKEYCODE_BACK) return 0;
        pushKey(AKeyEvent_getAction(e) == AKEY_EVENT_ACTION_DOWN, KEY_ESCAPE);
        return 1;
    }
    if (AInputEvent_getType(e) != AINPUT_EVENT_TYPE_MOTION || !a->window || !screenW) return 0;
    onMotion(e);
    return 1;
}

// widens the buffer to the screen's aspect so doom stays 16:10 with black bars
static void setupWindow(void) {
    ANativeWindow_setBuffersGeometry(app->window, 0, 0, WINDOW_FORMAT_RGBX_8888);  // reset, so we read the real size
    screenW = ANativeWindow_getWidth(app->window);
    screenH = ANativeWindow_getHeight(app->window);
    bufWidth = screenH > 0 ? DOOMGENERIC_RESY * screenW / screenH : DOOMGENERIC_RESX;
    if (bufWidth < DOOMGENERIC_RESX) bufWidth = DOOMGENERIC_RESX;
    ANativeWindow_setBuffersGeometry(app->window, bufWidth, DOOMGENERIC_RESY, WINDOW_FORMAT_RGBX_8888);
}

static void onCommand(struct android_app *a, int32_t cmd) {
    if ((cmd == APP_CMD_INIT_WINDOW || cmd == APP_CMD_WINDOW_RESIZED || cmd == APP_CMD_CONFIG_CHANGED) && a->window) setupWindow();
}

// doom wants a real file, assets are only readable through the asset manager
static void copyAsset(const char *name) {
    AAsset *asset = AAssetManager_open(app->activity->assetManager, name, AASSET_MODE_STREAMING);
    if (!asset) return;
    struct stat st;
    if (stat(name, &st) == 0 && st.st_size == AAsset_getLength(asset)) {
        AAsset_close(asset);
        return;
    }
    FILE *out = fopen(name, "wb");
    char chunk[65536];
    int n;
    while (out && (n = AAsset_read(asset, chunk, sizeof(chunk))) > 0) fwrite(chunk, 1, (size_t)n, out);
    if (out) fclose(out);
    AAsset_close(asset);
}

static void startDoom(void) {
    // config and savegames go to the working directory
    chdir(app->activity->internalDataPath);
    copyAsset(WAD_NAME);
    static char *argv[] = {"doom", "-iwad", WAD_NAME, NULL};
    doomgeneric_Create(3, argv);
    key_nextweapon = WEAPON_KEY;
}

static void fillRect(ANativeWindow_Buffer *b, int x, int y, int w, int h, uint32_t color) {
    uint32_t *bits = b->bits;
    for (int yy = y; yy < y + h; yy++) {
        if (yy < 0 || yy >= b->height) continue;
        for (int xx = x; xx < x + w; xx++)
            if (xx >= 0 && xx < b->width) bits[yy * b->stride + xx] = color;
    }
}

static void drawLabel(ANativeWindow_Buffer *b, const char *text, int cx, int cy, uint32_t color) {
    int len = (int)strlen(text), step = 4 * FONT_SCALE;
    int x = cx - (len * step - FONT_SCALE) / 2, y = cy - 5 * FONT_SCALE / 2;
    for (int i = 0; i < len; i++, x += step) {
        for (size_t g = 0; g < sizeof(glyphs) / sizeof(glyphs[0]); g++) {
            if (glyphs[g].c != text[i]) continue;
            for (int p = 0; p < 15; p++)
                if (glyphs[g].rows[p] == '1') fillRect(b, x + p % 3 * FONT_SCALE, y + p / 3 * FONT_SCALE, FONT_SCALE, FONT_SCALE, color);
        }
    }
}

static void drawButtons(ANativeWindow_Buffer *b) {
    const uint32_t color = 0xff909090;
    int x = b->width - BUTTON_W - BUTTON_MARGIN;
    for (int i = 0; i < BUTTON_COUNT; i++) {
        int y = buttonY(i);
        fillRect(b, x, y, BUTTON_W, 2, color);
        fillRect(b, x, y + BUTTON_H - 2, BUTTON_W, 2, color);
        fillRect(b, x, y, 2, BUTTON_H, color);
        fillRect(b, x + BUTTON_W - 2, y, 2, BUTTON_H, color);
        drawLabel(b, buttons[i].label, x + BUTTON_W / 2, y + BUTTON_H / 2, color);
    }
}

void DG_Init(void) {}

void DG_DrawFrame(void) {
    ANativeWindow_Buffer b;
    if (!app->window || ANativeWindow_lock(app->window, &b, NULL) != 0) return;
    uint32_t *bits = b.bits;
    int left = (b.width - DOOMGENERIC_RESX) / 2;
    if (left < 0) left = 0;
    int width = b.width < DOOMGENERIC_RESX ? b.width : DOOMGENERIC_RESX;
    for (int y = 0; y < b.height && y < DOOMGENERIC_RESY; y++) {
        uint32_t *row = bits + y * b.stride;
        const uint32_t *src = DG_ScreenBuffer + y * DOOMGENERIC_RESX;
        memset(row, 0, (size_t)b.width * 4);
        for (int x = 0; x < width; x++) {
            uint32_t p = src[x];  // doom gives 0x00RRGGBB, the window wants R,G,B,X bytes
            row[left + x] = 0xff000000 | (p & 0x00ff00) | (p >> 16 & 0xff) | (p & 0xff) << 16;
        }
    }
    drawButtons(&b);
    ANativeWindow_unlockAndPost(app->window);
}

void DG_SleepMs(uint32_t ms) {
    usleep(ms * 1000);
}

uint32_t DG_GetTicksMs(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

int DG_GetKey(int *pressed, unsigned char *key) {
    if (queueHead == queueTail) return 0;
    unsigned short k = queue[queueHead];
    queueHead = (queueHead + 1) % QUEUE_SIZE;
    *pressed = k >> 8;
    *key = (unsigned char)(k & 0xff);
    return 1;
}

void DG_SetWindowTitle(const char *title) {}

void android_main(struct android_app *a) {
    app = a;
    a->onAppCmd = onCommand;
    a->onInputEvent = onInput;
    for (;;) {
        struct android_poll_source *source;
        // block while there is no window, otherwise just drain pending events
        while (ALooper_pollOnce(a->window ? 0 : -1, NULL, NULL, (void **)&source) >= 0) {
            if (source) source->process(a, source);
            if (a->destroyRequested) exit(0);  // doom's globals can't restart, so end the process
        }
        if (!a->window) continue;
        if (!started) {
            started = 1;
            startDoom();
        }
        doomgeneric_Tick();
    }
}
