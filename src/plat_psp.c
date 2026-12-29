/* PSP platform layer: GE drawing, files, input, audio and feeder threads, pacing.
   With -DTESTHOOK the program also reads TEST.TXT (scripted input, room jump, frame dumps, timings). */
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <pspge.h>
#include <pspaudio.h>
#include <psppower.h>
#include <psprtc.h>
#include <pspsdk.h>
#include <pspdebug.h>
#include <pspsysmem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <malloc.h>
#include <math.h>
#include "gm.h"

PSP_MODULE_INFO("FAITH", PSP_MODULE_USER, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU);
PSP_MAIN_THREAD_STACK_SIZE_KB(512);
PSP_HEAP_SIZE_KB(-1024);

#define STRIDE 512
#define VRAM 0x04000000u
#define FBSIZE (STRIDE * SCR_H * 4)
#define LISTSZ (384 * 1024)

static char base[256];                 /* game folder, ends with a slash */
static volatile int running = 1;
static SceUID iosem, sndsem;
static int bigmem;

/* ------------------------------------------------------------------ messages */
#ifdef TESTHOOK
static SceUID logfd = -1;
#endif
void plat_log(const char *f, ...)
{
#ifdef TESTHOOK
    char b[512]; va_list a;
    va_start(a, f); int n = vsnprintf(b, sizeof b, f, a); va_end(a);
    if (n > (int)sizeof b - 1) n = sizeof b - 1;
    if (logfd >= 0) sceIoWrite(logfd, b, n);
#else
    (void)f;
#endif
}
void plat_fatal(const char *m)
{
    char p[300], t[256];
    int n = snprintf(t, sizeof t, "%s\r\nframe %d, room %d, free memory %d\r\n", m, g_frame, g_room, (int)sceKernelTotalFreeMemSize());
    snprintf(p, sizeof p, "%sERROR.TXT", base);
    SceUID f = sceIoOpen(p, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (f >= 0) { sceIoWrite(f, t, n); sceIoClose(f); }
    plat_log("FATAL %s", t);
    pspDebugScreenInit();
    pspDebugScreenPrintf("FAITH stopped:\n\n%s\nPress HOME to leave.\n", t);
    for (;;) sceKernelDelayThread(100000);
}

/* ------------------------------------------------------------------ files */
typedef struct { SceUID fd; char path[288]; } File;
void *plat_open(const char *name)
{
    File *f = malloc(sizeof *f);
    if (!f) return 0;
    snprintf(f->path, sizeof f->path, "%s%s", base, name);
    f->fd = sceIoOpen(f->path, PSP_O_RDONLY, 0);
    if (f->fd < 0) { free(f); return 0; }
    return f;
}
/* used by the game thread and the sound feeder; handles die when the PSP sleeps, so a failed read reopens the file */
int plat_read(void *h, u32 off, void *dst, u32 n)
{
    File *f = h; u32 got = 0;
    sceKernelWaitSema(iosem, 1, 0);
    for (int tries = 0; got < n && tries < 100 && running;) {
        int r = -1;
        if (f->fd >= 0 && sceIoLseek32(f->fd, off + got, PSP_SEEK_SET) >= 0) r = sceIoRead(f->fd, (u8 *)dst + got, n - got);
        if (r > 0) { got += r; tries = 0; continue; }
        if (r == 0) break;
        if (f->fd >= 0) sceIoClose(f->fd);
        if (tries++) sceKernelDelayThread(50000);
        f->fd = sceIoOpen(f->path, PSP_O_RDONLY, 0);
    }
    sceKernelSignalSema(iosem, 1);
    if (got < n) memset((u8 *)dst + got, 0, n - got);
    return got;
}
u32 plat_size(void *h) { File *f = h; return sceIoLseek32(f->fd, 0, PSP_SEEK_END); }

static char *loadfile(const char *p, int *len)
{
    SceUID f = sceIoOpen(p, PSP_O_RDONLY, 0);
    if (f < 0) return 0;
    int n = sceIoLseek32(f, 0, PSP_SEEK_END);
    sceIoLseek32(f, 0, PSP_SEEK_SET);
    char *b = malloc(n + 1);
    if (b) { int r = sceIoRead(f, b, n); if (r < 0) r = 0; b[r] = 0; *len = r; }
    sceIoClose(f);
    return b;
}
char *plat_loadtext(const char *n, int *len)
{
    char p[512];
    snprintf(p, sizeof p, "%sSAVE/%s", base, n);
    char *b = loadfile(p, len);
    if (!b) { snprintf(p, sizeof p, "%sSAVE/%s.new", base, n); b = loadfile(p, len); }   /* power went off during a save */
    if (!b) { snprintf(p, sizeof p, "%sTEXT/%s", base, n); b = loadfile(p, len); }
    return b;
}
int plat_savetext(const char *n, const char *s, int len)
{
    char p[512], t[512];
    snprintf(p, sizeof p, "%sSAVE", base); sceIoMkdir(p, 0777);
    snprintf(p, sizeof p, "%sSAVE/%s", base, n); snprintf(t, sizeof t, "%s.new", p);
    SceUID f = sceIoOpen(t, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (f < 0) return 0;
    int w = sceIoWrite(f, s, len);
    sceIoClose(f);
    if (w != len) { sceIoRemove(t); return 0; }     /* full card: the old save stays */
    sceIoRemove(p);
    return sceIoRename(t, p) >= 0;
}
static int there(const char *p) { SceIoStat s; memset(&s, 0, sizeof s); return sceIoGetstat(p, &s) >= 0; }
int plat_exists(const char *n)
{
    char p[512];
    snprintf(p, sizeof p, "%sSAVE/%s", base, n); if (there(p)) return 1;
    snprintf(p, sizeof p, "%sSAVE/%s.new", base, n); if (there(p)) return 1;
    snprintf(p, sizeof p, "%sTEXT/%s", base, n); return there(p);
}
int plat_remove(const char *n)
{
    char p[512];
    snprintf(p, sizeof p, "%sSAVE/%s.new", base, n); sceIoRemove(p);
    snprintf(p, sizeof p, "%sSAVE/%s", base, n); return sceIoRemove(p) >= 0;
}

/* ------------------------------------------------------------------ drawing */
#ifdef TESTHOOK
u32 t_p[6];                                            /* step, draw events, GE wait, post */
#define TICK(k, code) do { u32 t0_ = sceKernelGetSystemTimeLow(); code; t_p[k] += sceKernelGetSystemTimeLow() - t0_; } while (0)
#else
#define TICK(k, code) do { code; } while (0)
#endif
static u32 __attribute__((aligned(64))) list[LISTSZ / 4];
static int drawbuf = 1, shown, nquads, sx0, sy0, sx1, sy1;     /* three buffers: shown, drawn, spare */
static u64 nextt, tstart;
static const Tex *curtex; static int curlin, texon;

void *plat_texmem(u32 n) { return memalign(64, (n + 63) & ~63u); }
void plat_texfree(void *p) { free(p); }
void plat_texready(void *p, u32 n) { sceKernelDcacheWritebackInvalidateRange(p, (n + 63) & ~63u); }
u32 plat_texbudget(void) { return bigmem ? 14 << 20 : 7 << 20; }

static void list_open(void)
{
    sceGuStart(GU_DIRECT, list);
    sceGuDrawBufferList(GU_PSM_8888, (void *)(drawbuf * FBSIZE), STRIDE);
    nquads = 0; curtex = 0; curlin = -1; texon = -1;
}
static void gu_setup(void)
{
    sceGuInit();
    sceGuStart(GU_DIRECT, list);
    sceGuDrawBuffer(GU_PSM_8888, (void *)FBSIZE, STRIDE);
    sceGuDispBuffer(SCR_W, SCR_H, (void *)0, STRIDE);
    sceGuOffset(2048 - SCR_W / 2, 2048 - SCR_H / 2);
    sceGuViewport(2048, 2048, SCR_W, SCR_H);
    sceGuScissor(0, 0, SCR_W, SCR_H);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDisable(GU_DEPTH_TEST); sceGuDisable(GU_CULL_FACE); sceGuDisable(GU_ALPHA_TEST); sceGuDisable(GU_DITHER);
    sceGuShadeModel(GU_SMOOTH);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    sceGuClearColor(0xff000000); sceGuClear(GU_COLOR_BUFFER_BIT);
    sceGuFinish(); sceGuSync(0, 0);
    memset((void *)(0x40000000 | VRAM), 0, FBSIZE * 3);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
}
void plat_begin(u32 c)
{
#ifdef TESTHOOK
    t_p[0] += (u32)(sceKernelGetSystemTimeWide() - tstart);
#endif
    list_open();
    sx0 = sy0 = 0; sx1 = SCR_W; sy1 = SCR_H;
    sceGuScissor(0, 0, SCR_W, SCR_H);
    sceGuClearColor(c);
    sceGuClear(GU_COLOR_BUFFER_BIT);
}
void plat_scissor(int a, int b, int c, int d) { sx0 = a; sy0 = b; sx1 = c; sy1 = d; if (c > a && d > b) sceGuScissor(a, b, c - a, d - b); }
void plat_blend(int a) { (void)a; }
static int lg2(int v) { int k = 0; while (1 << k < v) k++; return 1 << k; }

void plat_quad(const Tex *t, const Vtx *v, int axis, int linear)
{
    enum { FMT = GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D };
    if (sx1 <= sx0 || sy1 <= sy0) return;
    if (nquads++ > 2200) {                             /* the list is nearly full: let the GE catch up */
        sceGuFinish(); sceGuSync(0, 0);
        list_open();
        sceGuScissor(sx0, sy0, sx1 - sx0, sy1 - sy0);
    }
    if (texon != (t != 0)) { texon = t != 0; if (t) sceGuEnable(GU_TEXTURE_2D); else sceGuDisable(GU_TEXTURE_2D); }
    if (t && t != curtex) {
        const Frame *f = t->f;
        curtex = t;
        sceGuClutMode(GU_PSM_8888, 0, 255, 0);
        sceGuClutLoad(f->fmt ? 32 : 2, t->pal);
        sceGuTexMode(f->fmt ? GU_PSM_T8 : GU_PSM_T4, 0, 0, GU_TRUE);
        sceGuTexImage(0, lg2(f->bw), lg2(f->bh), f->bw, t->pix);
    }
    if (t && linear != curlin) { curlin = linear; sceGuTexFilter(linear ? GU_LINEAR : GU_NEAREST, linear ? GU_LINEAR : GU_NEAREST); }
    if (axis) {                                        /* clipped here: the GE wraps coordinates far off screen */
        Vtx a = v[0], b = v[3];
        if (a.x > b.x) { float k = a.x; a.x = b.x; b.x = k; k = a.u; a.u = b.u; b.u = k; }
        if (a.y > b.y) { float k = a.y; a.y = b.y; b.y = k; k = a.v; a.v = b.v; b.v = k; }
        float w = b.x - a.x, h = b.y - a.y;
        if (w <= 0 || h <= 0) return;
        float du = (b.u - a.u) / w, dv = (b.v - a.v) / h;
        if (a.x < sx0) { a.u += (sx0 - a.x) * du; a.x = sx0; }
        if (a.y < sy0) { a.v += (sy0 - a.y) * dv; a.y = sy0; }
        if (b.x > sx1) { b.u -= (b.x - sx1) * du; b.x = sx1; }
        if (b.y > sy1) { b.v -= (b.y - sy1) * dv; b.y = sy1; }
        if (b.x <= a.x || b.y <= a.y) return;
        Vtx *o = sceGuGetMemory(2 * sizeof *o);
        o[0] = a; o[1] = b;
        sceGuDrawArray(GU_SPRITES, FMT, 2, 0, o);
    } else {
        Vtx *o = sceGuGetMemory(4 * sizeof *o);
        memcpy(o, v, 4 * sizeof *o);
        sceGuDrawArray(GU_TRIANGLE_STRIP, FMT, 4, 0, o);
    }
}
void plat_end(void) { TICK(1, sceGuFinish(); sceGuSync(0, 0)); }
/* one pass of the finished picture (buffer drawbuf) over the output buffer, moved dx pixels, in columns that suit the texture cache */
static void pass(int dx, u32 col)
{
    typedef struct { float u, v; u32 c; float x, y, z; } P;
    int x0 = dx > 0 ? dx : 0, x1 = dx < 0 ? SCR_W + dx : SCR_W;
    for (int x = x0; x < x1; x += 32) {
        int e = x + 32 < x1 ? x + 32 : x1;
        P *o = sceGuGetMemory(2 * sizeof *o);
        o[0] = (P){x - dx, 0, col, x, 0, 0}; o[1] = (P){e - dx, SCR_H, col, e, SCR_H, 0};
        sceGuDrawArray(GU_SPRITES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 2, 0, o);
    }
}
/* the same effects as post.c, as GE passes from the drawn buffer to the third one; the CPU never touches video memory */
void plat_post(int kind, const u32 *lut, int sh)
{
    int out = 3 - drawbuf - shown;
    u32 bg = kind == POST_INVERT ? 0xffbfbfbf : 0xff000000;
    sceKernelDcacheWritebackRange(lut, 1024);
    sceGuStart(GU_DIRECT, list);
    sceGuDrawBufferList(GU_PSM_8888, (void *)(out * FBSIZE), STRIDE);
    sceGuScissor(0, 0, SCR_W, SCR_H);
    sceGuClearColor(bg); sceGuClear(GU_COLOR_BUFFER_BIT);
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    sceGuTexMode(kind == POST_LUM ? GU_PSM_T32 : GU_PSM_8888, 0, 0, GU_FALSE);
    sceGuTexImage(0, 512, 512, STRIDE, (void *)(VRAM + drawbuf * FBSIZE));
    sceGuTexFlush();
    sceGuBlendFunc(GU_ADD, GU_FIX, GU_FIX, 0xffffff, 0xffffff);
    switch (kind) {
    case POST_LUM:                                     /* lut is linear, so red, green and blue can be looked up and added one by one */
        for (int k = 0; k < 24; k += 8) {
            sceGuClutMode(GU_PSM_8888, k, 255, 0);
            sceGuClutLoad(32, lut);
            pass(0, 0xffffffff);
        }
        break;
    case POST_INVERT:
        sceGuBlendFunc(GU_REVERSE_SUBTRACT, GU_FIX, GU_FIX, 0xffffff, 0xffffff);
        pass(0, 0xffffffff);
        break;
    case POST_CHROMA: pass(0, 0xffffff9f); pass(0, 0xff404000); pass(sh, 0xff00009f); break;
    case POST_SPLIT: pass(0, 0xffffff00); pass(sh, 0xff0000ff); break;
    }
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    TICK(2, sceGuFinish(); sceGuSync(0, 0));
    drawbuf = out;
}
/* frames really shown per second, top right, drawn over the finished picture; L + R + SELECT turns it on and off */
static int fpson = 1;
static void draw_fps(void)
{
    static const u16 font[14] = {075557, 022222, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717, 000002, 074644, 075744, 074717};
    static u32 from, n, fps10;
    u32 now = sceKernelGetSystemTimeLow();
    n++;
    if (now - from >= 1000000) { fps10 = (u32)(n * 10000000ull / (now - from)); from = now; n = 0; if (fps10 > 999) fps10 = 999; }
    if (!fpson) return;
    int g[8] = {fps10 / 100 ? (int)fps10 / 100 : -1, fps10 / 10 % 10, 10, fps10 % 10, -1, 11, 12, 13};
    sceGuStart(GU_DIRECT, list);
    sceGuDrawBufferList(GU_PSM_8888, (void *)(drawbuf * FBSIZE), STRIDE);
    sceGuScissor(0, 0, SCR_W, SCR_H);
    sceGuDisable(GU_TEXTURE_2D);
    typedef struct { u32 c; s16 x, y, z, pad; } P;
    int cnt = 1;
    for (int k = 0; k < 8; k++) if (g[k] >= 0) cnt += __builtin_popcount(font[g[k]]);
    P *o = sceGuGetMemory(cnt * 2 * sizeof *o);
    int x = SCR_W - 8 * 8 - 4, y = 4, c = 0;
    o[c++] = (P){0xb0000000, x - 3, y - 3, 0, 0}; o[c++] = (P){0xb0000000, SCR_W - 1, y + 13, 0, 0};
    for (int k = 0; k < 8; k++, x += 8) if (g[k] >= 0) for (int b = 0; b < 15; b++) if (font[g[k]] >> (14 - b) & 1) {
        int px = x + b % 3 * 2, py = y + b / 3 * 2;
        o[c++] = (P){0xff00ffff, px, py, 0, 0}; o[c++] = (P){0xff00ffff, px + 2, py + 2, 0, 0};
    }
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, c, 0, o);
    sceGuFinish(); sceGuSync(0, 0);
}
void plat_present(void)
{
    draw_fps();
    /* the picture is shown on a steady beat: wait for this frame's time, then for the vertical blank */
    s64 left = (s64)(nextt - sceKernelGetSystemTimeWide());
#ifdef TESTHOOK
    extern void test_present(const u32 *fb, u32 busy);
    test_present((u32 *)(0x40000000 | VRAM | drawbuf * FBSIZE), (u32)(sceKernelGetSystemTimeWide() - tstart));
#endif
    if (left > 9000 && left < 1000000) sceKernelDelayThread(left - 8000);
    sceDisplayWaitVblankStart();
    sceDisplaySetFrameBuf((void *)(VRAM + drawbuf * FBSIZE), STRIDE, PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_IMMEDIATE);
    shown = drawbuf; drawbuf = (drawbuf + 1) % 3;
}
void plat_wait(float fps)
{
    u64 now = sceKernelGetSystemTimeWide();
    u32 per = (u32)(1000000.f / (fps < 1 ? 1 : fps));
    if (nextt > now + 1000 && nextt < now + 1000000) { sceKernelDelayThread((u32)(nextt - now)); now = nextt; }
    nextt = (nextt + per > now ? nextt : now) + per;   /* a slow frame is not made up for */
    tstart = sceKernelGetSystemTimeWide();
}

/* ------------------------------------------------------------------ input, time */
#ifdef TESTHOOK
static u32 test_buttons(void);
#endif
u32 plat_buttons(float *lx, float *ly)
{
    static const u32 map[12] = {PSP_CTRL_CROSS, PSP_CTRL_CIRCLE, PSP_CTRL_SQUARE, PSP_CTRL_TRIANGLE, PSP_CTRL_LTRIGGER, PSP_CTRL_RTRIGGER,
                                PSP_CTRL_SELECT, PSP_CTRL_START, PSP_CTRL_UP, PSP_CTRL_DOWN, PSP_CTRL_LEFT, PSP_CTRL_RIGHT};
    static u32 held;                                   /* pressed and released between two game frames still counts */
    SceCtrlData d[8]; u32 b = 0, now = 0;
    memset(d, 0, sizeof d); d[0].Lx = d[0].Ly = 128;
    int n = sceCtrlPeekBufferPositive(d, 5);
    if (n < 1) n = 1;
    for (int k = 0; k < n; k++) for (int j = 0; j < 12; j++) if (d[k].Buttons & map[j]) { b |= 1u << j; if (k == n - 1) now |= 1u << j; }
    b = now | (b & ~held);
    held = b;
    static int combo;
    int all = (now & (PB_L | PB_R | PB_SELECT)) == (PB_L | PB_R | PB_SELECT);
    if (all && !combo) fpson = !fpson;
    combo = all;
    if (all) b &= ~(u32)PB_SELECT;
    *lx = (d[n - 1].Lx - 128) / 127.f; *ly = (d[n - 1].Ly - 128) / 127.f;
    if (fabsf(*lx) < .2f) *lx = 0;
    if (fabsf(*ly) < .2f) *ly = 0;
#ifdef TESTHOOK
    b |= test_buttons();
#endif
    return b;
}
void plat_time(int *t)
{
    ScePspDateTime d;
    sceRtcGetCurrentClockLocalTime(&d);
    t[0] = d.year; t[1] = d.month; t[2] = d.day; t[3] = d.hour; t[4] = d.minute; t[5] = d.second;
}
u32 plat_ms(void) { return (u32)(sceKernelGetSystemTimeWide() / 1000); }
u32 plat_us(void) { return (u32)sceKernelGetSystemTimeWide(); }

/* ------------------------------------------------------------------ sound threads */
void plat_lock(void) { sceKernelWaitSema(sndsem, 1, 0); }
void plat_unlock(void) { sceKernelSignalSema(sndsem, 1); }
#ifdef TESTHOOK
static volatile int apeak, abusy, abufs;
#endif
static int audio_thread(SceSize n, void *p)
{
    static s16 __attribute__((aligned(64))) buf[2][1024 * 2];
    (void)n; (void)p;
    pspSdkDisableFPUExceptions();
    int ch = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, 1024, PSP_AUDIO_FORMAT_STEREO);
    for (int k = 0; running && ch >= 0; k ^= 1) {
#ifdef TESTHOOK
        u32 t0 = sceKernelGetSystemTimeLow();
        snd_mix(buf[k], 1024);
        abusy += sceKernelGetSystemTimeLow() - t0; abufs++;
        for (int i = 0; i < 2048; i++) { int a = abs(buf[k][i]); if (a > apeak) apeak = a; }
#else
        snd_mix(buf[k], 1024);
#endif
        sceAudioOutputPannedBlocking(ch, PSP_AUDIO_VOLUME_MAX, PSP_AUDIO_VOLUME_MAX, buf[k]);
    }
    if (ch >= 0) sceAudioChRelease(ch);
    return 0;
}
static int feed_thread(SceSize n, void *p)
{
    (void)n; (void)p;
    while (running) if (!snd_feed()) sceKernelDelayThread(15000);
    return 0;
}

/* ------------------------------------------------------------------ HOME menu */
static int on_home(int a, int b, void *c) { (void)a; (void)b; (void)c; running = 0; sceKernelExitGame(); return 0; }
static int cb_thread(SceSize n, void *p)
{
    (void)n; (void)p;
    sceKernelRegisterExitCallback(sceKernelCreateCallback("exit", on_home, 0));
    sceKernelSleepThreadCB();
    return 0;
}
static void thread(const char *name, int (*fn)(SceSize, void *), int prio, int stack)
{
    SceUID t = sceKernelCreateThread(name, fn, prio, stack, PSP_THREAD_ATTR_USER, 0);
    if (t >= 0) sceKernelStartThread(t, 0, 0);
}

#ifdef TESTHOOK
/* TEST.TXT lines: "key from count name", "shot n", "room name frame", "quit frame", "bot ending" */
static struct { int a, b; u32 k; } tk[1024]; static int ntk, tshot, troomat, tquit, tn;
extern int g_bot, g_botdone; u32 bot_buttons(void);
static int ttour; static char troom[64]; static u32 tsum, tmax, tframes;
static void test_load(void)
{
    static const char *nm[] = {"cross", "circle", "square", "triangle", "l", "r", "select", "start", "up", "down", "left", "right"};
    char p[300], w[64]; int len, a, b;
    snprintf(p, sizeof p, "%sLOG.TXT", base);
    logfd = sceIoOpen(p, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    snprintf(p, sizeof p, "%sTEST.TXT", base);
    char *t = loadfile(p, &len);
    for (char *l = t ? strtok(t, "\r\n") : 0; l; l = strtok(0, "\r\n")) {
        if (sscanf(l, "key %d %d %63s", &a, &b, w) == 3 && ntk < 1024) { for (int k = 0; k < 12; k++) if (!strcmp(w, nm[k])) { tk[ntk].a = a; tk[ntk].b = a + b; tk[ntk++].k = 1u << k; } }
        sscanf(l, "shot %d", &tshot); sscanf(l, "quit %d", &tquit); sscanf(l, "tour %d", &ttour); sscanf(l, "bot %d", &g_bot); sscanf(l, "room %63s %d", troom, &troomat);
    }
    free(t);
}
static u32 test_buttons(void) { u32 b = 0; for (int k = 0; k < ntk; k++) if (g_frame >= tk[k].a && g_frame < tk[k].b) b |= tk[k].k; return g_bot ? b | bot_buttons() : b; }
void test_present(const u32 *fb, u32 busy)
{
    tsum += busy; tframes++; if (busy > tmax) tmax = busy;
    if (tframes == 60) { plat_log("[t] frame %d room %d inst %d avg %u us max %u us step %u ge %u post %u quads %d free %d\n", g_frame, g_room, g_ninst, (unsigned)(tsum / 60), (unsigned)tmax, (unsigned)t_p[0] / 60, (unsigned)t_p[1] / 60, (unsigned)t_p[2] / 60, nquads, (int)mallinfo().fordblks); memset(t_p, 0, sizeof t_p); plat_log("[a] peak %d, %d us per buffer, %d buffers\n", apeak, abufs ? abusy / abufs : 0, abufs); apeak = abusy = abufs = 0; tsum = tmax = tframes = 0; }
    if (tshot && g_frame % tshot == 0) {
        static u8 row[SCR_W * 3]; static u32 *ram;
        if (!ram) ram = memalign(64, FBSIZE);
        sceKernelDcacheWritebackInvalidateRange(ram, FBSIZE);
        sceGuStart(GU_DIRECT, list);
        sceGuCopyImage(GU_PSM_8888, 0, 0, SCR_W, SCR_H, STRIDE, (void *)((u32)fb & 0x0fffffff), 0, 0, STRIDE, ram);
        sceGuFinish(); sceGuSync(0, 0);
        fb = ram;
        char p[300]; snprintf(p, sizeof p, "%sf%05d.ppm", base, g_frame); tn++;
        SceUID f = sceIoOpen(p, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
        sceIoWrite(f, "P6\n480 272\n255\n", 15);
        for (int y = 0; y < SCR_H; y++) { for (int x = 0; x < SCR_W; x++) { u32 c = fb[y * STRIDE + x]; row[x * 3] = c; row[x * 3 + 1] = c >> 8; row[x * 3 + 2] = c >> 16; } sceIoWrite(f, row, sizeof row); }
        sceIoClose(f);
    }
}
#endif

/* credits before the game: Cross or Start skips after one second */
static void credits(void)
{
    static const struct { int row; u32 color; const char *text; } c[] = {
        {4, 0xff2020d0, "FAITH: THE UNHOLY TRINITY"},
        {7, 0xffffffff, "A game by Airdorf Games (Mason Smith)"},
        {9, 0xffffffff, "Published by New Blood Interactive"},
        {13, 0xff00d0ff, "Unofficial PSP port by ALTA187"},
        {15, 0xffc0c0c0, "Made with Claude Code"},
        {19, 0xffffffff, "Thanks to SandstoneDev"},
        {21, 0xffc0c0c0, "whose PS2RC project inspired this port"},
        {26, 0xff808080, "Not affiliated with or endorsed by any of the above."},
        {28, 0xff808080, "Please buy the game."},
        {32, 0xff606060, "Press X to continue"},
    };
    pspDebugScreenInit();
    for (unsigned i = 0; i < sizeof c / sizeof *c; i++) {
        pspDebugScreenSetXY((68 - (int)strlen(c[i].text)) / 2, c[i].row);
        pspDebugScreenSetTextColor(c[i].color);
        pspDebugScreenPrintf("%s", c[i].text);
    }
#ifdef TESTHOOK
    void *fb; int stride, fmt;                          /* keep a picture of it, do not wait */
    sceDisplayWaitVblankStart();
    sceDisplayGetFrameBuf(&fb, &stride, &fmt, PSP_DISPLAY_SETBUF_NEXTFRAME);
    char path[300]; snprintf(path, sizeof path, "%scredits.ppm", base);
    SceUID f = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (f >= 0 && fb && fmt == PSP_DISPLAY_PIXEL_FORMAT_8888) {
        static u8 row[480 * 3];
        sceIoWrite(f, "P6 480 272 255\n", 15);
        const u32 *v = (const u32 *)(0x40000000 | (u32)fb);
        for (int y = 0; y < 272; y++) {
            for (int x = 0; x < 480; x++) { u32 p = v[y * stride + x]; row[x * 3] = p; row[x * 3 + 1] = p >> 8; row[x * 3 + 2] = p >> 16; }
            sceIoWrite(f, row, sizeof row);
        }
    }
    if (f >= 0) sceIoClose(f);
#else
    for (int n = 0; n < 6 * 60; n++) {
        SceCtrlData pad; sceCtrlReadBufferPositive(&pad, 1);
        if (n > 60 && (pad.Buttons & (PSP_CTRL_CROSS | PSP_CTRL_START))) break;
        sceDisplayWaitVblankStart();
    }
#endif
}

int main(int argc, char **argv)
{
    pspSdkDisableFPUExceptions();
    snprintf(base, sizeof base, "%s", argc > 0 && argv[0] ? argv[0] : "ms0:/PSP/GAME/FAITH/EBOOT.PBP");
    char *e = strrchr(base, '/');
    if (e) e[1] = 0; else base[0] = 0;
    iosem = sceKernelCreateSema("io", 0, 1, 1, 0);
    sndsem = sceKernelCreateSema("snd", 0, 1, 1, 0);
    thread("cb", cb_thread, 0x11, 4096);
    scePowerSetClockFrequency(333, 333, 166);
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    void *probe = malloc(26 << 20);                    /* 64 MB models give a homebrew far more than this */
    bigmem = probe != 0;
    free(probe);
#ifdef TESTHOOK
    test_load();
#endif
    credits();
    gu_setup();
    gm_main_init();
    thread("audio", audio_thread, 0x12, 16 * 1024);
    thread("feed", feed_thread, 0x18, 16 * 1024);
    while (running) {
        float sp = g_speed;
#ifdef TESTHOOK
        if (troom[0] && g_frame == troomat) for (int k = 0; k < n_room; k++) if (!strcmp(troom, g_names + g_rooms[k].name)) g_newroom = k;
        if (ttour && g_frame >= 30 && g_frame % ttour == 0) { static int r; if (r >= n_room) tquit = 1; else g_newroom = r++; nextt = 0; }
        if (g_botdone == 2) { static int left = 60; if (!left--) tquit = 1; }
        if (tquit && g_frame >= tquit) { plat_log("test done\n"); sceIoClose(logfd); break; }
#endif
        if (!gm_main_frame()) break;
#ifdef TESTHOOK
        if (ttour) { nextt = tstart = sceKernelGetSystemTimeWide(); if (!(g_frame & 63)) scePowerTick(0); continue; }
#endif
        plat_wait(sp);
        if (!(g_frame & 63)) scePowerTick(PSP_POWER_TICK_DISPLAY);
    }
    running = 0;
    sceKernelDelayThread(60000);
    sceGuTerm();
    sceKernelExitGame();
    return 0;
}
