/* PC test runner: software rendering to PNG-able PPM files, scripted input, virtual time.
   faith_host <datadir> [-frames N] [-keys file] [-shot every|f1,f2,..] [-out dir] [-wav file] [-room name] [-save dir] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>
#include "gm.h"

static char data[512] = ".", out[512] = ".", save[512] = "save";
static u32 fb[SCR_W * SCR_H], vms;
static int sx0, sy0, sx1 = SCR_W, sy1 = SCR_H, every, wantshot, quads, texquads;
static FILE *wav; static long wavn;
static int shots[256], nshots;
typedef struct { int a, b; u32 k; int room; } Key;       /* room >= 0: frames count from entering that room */
static int inroom = -1, since;
static Key keys[8192]; static int nkeys;
extern int g_bot, g_botdone; u32 bot_buttons(void); static u32 seed;

void plat_log(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); fflush(stdout); }
void plat_fatal(const char *m) { printf("FATAL %s (frame %d)\n", m, g_frame); exit(2); }
void *plat_open(const char *n) { char p[1100]; snprintf(p, sizeof p, "%s/%s", data, n); return fopen(p, "rb"); }
int plat_read(void *f, u32 off, void *d, u32 n) { fseek(f, off, SEEK_SET); return fread(d, 1, n, f); }
u32 plat_size(void *f) { fseek(f, 0, SEEK_END); return ftell(f); }
char *plat_loadtext(const char *n, int *len)
{
    char p[1100];
    for (int k = 0; k < 2; k++) {
        snprintf(p, sizeof p, k ? "%s/TEXT/%s" : "%s/%s", k ? data : save, n);
        FILE *f = fopen(p, "rb");
        if (!f) continue;
        *len = plat_size(f);
        char *b = malloc(*len + 1);
        plat_read(f, 0, b, *len); b[*len] = 0; fclose(f);
        return b;
    }
    return 0;
}
int plat_savetext(const char *n, const char *s, int len) { char p[1100]; mkdir(save, 0755); snprintf(p, sizeof p, "%s/%s", save, n); FILE *f = fopen(p, "wb"); if (!f) return 0; fwrite(s, 1, len, f); fclose(f); return 1; }
int plat_exists(const char *n) { char p[1100]; struct stat s; snprintf(p, sizeof p, "%s/%s", save, n); if (!stat(p, &s)) return 1; snprintf(p, sizeof p, "%s/TEXT/%s", data, n); return !stat(p, &s); }
int plat_remove(const char *n) { char p[1100]; snprintf(p, sizeof p, "%s/%s", save, n); return !remove(p); }
void *plat_texmem(u32 n) { return malloc(n); }
void plat_texfree(void *p) { free(p); }
void plat_texready(void *p, u32 n) { (void)p; (void)n; }
u32 plat_texbudget(void) { return 14 << 20; }
void plat_lock(void) {}
void plat_unlock(void) {}
void plat_time(int *t) { int v[6] = {2026, 10, 31, 23, 6, 6}; memcpy(t, v, sizeof v); }
u32 plat_ms(void) { return vms; }
u32 plat_us(void) { return vms * 1000 + 12345 + seed; }

static int shooting(void)
{
    if (wantshot || (every && g_frame % every == 0)) return 1;
    for (int k = 0; k < nshots; k++) if (shots[k] == g_frame) return 1;
    return 0;
}
void plat_begin(u32 c) { for (int i = 0; i < SCR_W * SCR_H; i++) fb[i] = c; quads = texquads = 0; }
void plat_scissor(int a, int b, int c, int d) { sx0 = a; sy0 = b; sx1 = c; sy1 = d; }
void plat_blend(int a) { (void)a; }
static u32 texel(const Tex *t, int u, int v)
{
    const Frame *f = t->f;
    if (u < 0) u = 0;
    if (v < 0) v = 0;
    if (u >= f->bw) u = f->bw - 1;
    if (v >= f->bh) v = f->bh - 1;
    int stride = f->fmt ? f->bw : f->bw / 2, bx = f->fmt ? u : u / 2;
    int o = (v / 8) * stride * 8 + (bx / 16) * 128 + (v % 8) * 16 + bx % 16;
    int i = t->pix[o];
    if (!f->fmt) i = u & 1 ? i >> 4 : i & 15;
    return t->pal[i];
}
static u32 lerp4(u32 a, u32 b, float t)
{
    u32 r = 0;
    for (int s = 0; s < 32; s += 8) r |= (u32)(((a >> s) & 255) + (((int)((b >> s) & 255)) - (int)((a >> s) & 255)) * t + .5f) << s;
    return r;
}
void plat_quad(const Tex *t, const Vtx *v, int axis, int linear)
{
    (void)axis;
    quads++; texquads += t != 0;
    if (!shooting()) return;
    float ax = v[1].x - v[0].x, ay = v[1].y - v[0].y, bx = v[2].x - v[0].x, by = v[2].y - v[0].y, det = ax * by - ay * bx;
    if (fabsf(det) < 1e-6f) return;
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (int k = 0; k < 4; k++) { x0 = fminf(x0, v[k].x); x1 = fmaxf(x1, v[k].x); y0 = fminf(y0, v[k].y); y1 = fmaxf(y1, v[k].y); }
    int X0 = fmaxf(floorf(x0), sx0), X1 = fminf(ceilf(x1), sx1), Y0 = fmaxf(floorf(y0), sy0), Y1 = fminf(ceilf(y1), sy1);
    for (int y = Y0; y < Y1; y++) for (int x = X0; x < X1; x++) {
        float px = x + .5f - v[0].x, py = y + .5f - v[0].y;
        float s = (px * by - py * bx) / det, r = (ax * py - ay * px) / det;
        if (s < 0 || s >= 1 || r < 0 || r >= 1) continue;
        u32 c = lerp4(lerp4(v[0].c, v[1].c, s), lerp4(v[2].c, v[3].c, s), r);
        if (t) {
            float u = v[0].u + (v[1].u - v[0].u) * s, w = v[0].v + (v[2].v - v[0].v) * r;
            u32 q;
            if (linear) {
                u -= .5f; w -= .5f;
                int iu = floorf(u), iw = floorf(w);
                q = lerp4(lerp4(texel(t, iu, iw), texel(t, iu + 1, iw), u - iu), lerp4(texel(t, iu, iw + 1), texel(t, iu + 1, iw + 1), u - iu), w - iw);
            } else q = texel(t, (int)u, (int)w);
            u32 m = 0;
            for (int k = 0; k < 32; k += 8) m |= (((c >> k) & 255) * ((q >> k) & 255) / 255) << k;
            c = m;
        }
        u32 a = c >> 24, d = fb[y * SCR_W + x], o = 0xff000000;
        for (int k = 0; k < 24; k += 8) o |= (((c >> k) & 255) * a + ((d >> k) & 255) * (255 - a)) / 255 << k;
        fb[y * SCR_W + x] = o;
    }
}
void plat_post(int kind, const u32 *lut, int sh)
{
    extern void post_run(u32 *, int, int, const u32 *, int);
    post_run(fb, SCR_W, kind, lut, sh);
}
void plat_end(void) {}
void plat_present(void)
{
    if (!shooting()) return;
    char p[1100];
    snprintf(p, sizeof p, "%s/f%05d.ppm", out, g_frame);
    FILE *f = fopen(p, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", SCR_W, SCR_H);
    for (int i = 0; i < SCR_W * SCR_H; i++) fwrite(&fb[i], 1, 3, f);
    fclose(f);
}
void plat_wait(float fps) { vms += (u32)(1000 / fps); }
u32 plat_buttons(float *lx, float *ly)
{
    u32 b = 0;
    *lx = *ly = 0;
    if (inroom != g_room) { inroom = g_room; since = g_frame; }
    for (int k = 0; k < nkeys; k++) {
        int t = keys[k].room < 0 ? g_frame : keys[k].room == g_room ? g_frame - since : -1;
        if (t >= keys[k].a && t < keys[k].b) b |= keys[k].k;
    }
    return b | bot_buttons();
}
static void load_keys(const char *n)
{
    static const char *nm[] = {"cross", "circle", "square", "triangle", "l", "r", "select", "start", "up", "down", "left", "right"};
    FILE *f = fopen(n, "r"); char w[32]; int a, b;
    if (!f) { printf("no key file %s\n", n); exit(1); }
    char l[128];                                        /* "from count key [room]" */
    while (fgets(l, sizeof l, f) && nkeys < 8192) {
        int r = -1;
        if (sscanf(l, "%d %d %31s %d", &a, &b, w, &r) < 3) continue;
        for (int k = 0; k < 12; k++) if (!strcmp(w, nm[k])) keys[nkeys++] = (Key){a, a + b, 1u << k, r};
    }
    fclose(f);
}
int main(int argc, char **argv)
{
    int frames = 300; const char *room = 0; int atroom = 60;
    if (argc > 1) snprintf(data, sizeof data, "%s", argv[1]);
    for (int i = 2; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "-frames")) frames = atoi(argv[i + 1]);
        if (!strcmp(argv[i], "-keys")) load_keys(argv[i + 1]);
        if (!strcmp(argv[i], "-out")) snprintf(out, sizeof out, "%s", argv[i + 1]);
        if (!strcmp(argv[i], "-save")) snprintf(save, sizeof save, "%s", argv[i + 1]);
        if (!strcmp(argv[i], "-room")) room = argv[i + 1];
        if (!strcmp(argv[i], "-atroom")) atroom = atoi(argv[i + 1]);
        if (!strcmp(argv[i], "-filter")) g_filter = atoi(argv[i + 1]);
        if (!strcmp(argv[i], "-bot")) g_bot = atoi(argv[i + 1]);
        if (!strcmp(argv[i], "-seed")) seed = atoi(argv[i + 1]) * 7919;
        if (!strcmp(argv[i], "-wav")) { wav = fopen(argv[i + 1], "wb"); if (wav) fseek(wav, 44, SEEK_SET); }
        if (!strcmp(argv[i], "-shot")) {
            if (!strchr(argv[i + 1], ',')) every = atoi(argv[i + 1]);
            else for (char *p = strtok(argv[i + 1], ","); p && nshots < 256; p = strtok(0, ",")) shots[nshots++] = atoi(p);
        }
    }
    mkdir(out, 0755);
    gm_main_init();
    clock_t t0 = clock();
    int n = 0; float acc = 0;
    static s16 buf[2 * 2048];
    for (; n < frames; n++) {
        if (room && g_frame == atroom) {
            for (int k = 0; k < n_room; k++) if (!strcmp(room, g_names + g_rooms[k].name)) g_newroom = k;
            if (g_newroom < 0) { printf("no room %s\n", room); return 1; }
        }
        if (g_botdone == 2) { static int left = 60; if (!left--) break; }
        float sp = g_speed;
        if (!gm_main_frame()) { printf("game ended\n"); break; }
        for (acc += 44100 / sp; acc >= 1;) {
            int k = acc > 1024 ? 1024 : (int)acc;
            snd_mix(buf, k); while (snd_feed()) ;
            if (wav) { fwrite(buf, 4, k, wav); wavn += k; }
            acc -= k;
        }
        plat_wait(sp);
    }
    if (wav) {
        u32 h[11] = {0x46464952, 36 + wavn * 4, 0x45564157, 0x20746d66, 16, 2 << 16 | 1, 44100, 176400, 16 << 16 | 4, 0x61746164, wavn * 4};
        fseek(wav, 0, SEEK_SET); fwrite(h, 1, 44, wav); fclose(wav);
    }
    printf("%d frames, %.2f ms CPU per frame, room %s, %d instances\n", n, (clock() - t0) * 1000.0 / CLOCKS_PER_SEC / (n ? n : 1), g_names + g_rooms[g_room].name, g_ninst);
    return 0;
}
