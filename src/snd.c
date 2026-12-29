/* Voices over SND.PAK: IMA ADPCM, short sounds cached whole, long ones streamed in two halves. */
#include <stdlib.h>
#include <string.h>
#include "gm.h"

typedef struct { u32 off, size, n, rate; u16 ch, group; float vol, pitch; } SndHd;
#define BSAMP 504
#define NV 24
#define HALF (24 * 1024)               /* multiple of 512 */
#define SMALL (48 * 1024)
#define HANDLE 1000000

typedef struct Cache { int snd; u32 use, size; u8 *d; int refs; } Cache;
typedef struct {
    int used, handle, snd, loop, paused, allpaused, dying;
    float gain, target, step, pitch;
    u32 block, nblocks, bsize;         /* playing block */
    u32 frac;                          /* 16.16 position inside the decoded block */
    int dec;                           /* block held in pcm, -1 = none */
    s16 pcm[2][BSAMP + 1];
    Cache *c;
    u8 *buf;                           /* stream: two halves; halfblk = first block in each */
    int halfblk[2], want[2];           /* want: block that should be loaded, -1 = none */
} Voice;

static SndHd *hd; static int nsnd;
static void *pak;
static Voice v[NV];
static Cache cache[64]; static u32 cachebytes, tick;
static float *again, master = 1; static float *apitch;
static u8 grp[32];
static int nexth = HANDLE;

static const s16 st[89] = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,
253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,
5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
static const signed char it[8] = {-1,-1,-1,-1,2,4,6,8};

void snd_init(void)
{
    u32 h[4];
    pak = plat_open("SND.PAK");
    if (!pak) { plat_log("SND.PAK is missing: no sound\n"); return; }
    plat_read(pak, 0, h, 16);
    if (h[0] != 0x31444e53) { plat_log("SND.PAK is not valid\n"); pak = 0; return; }
    nsnd = h[1];
    hd = malloc(nsnd * sizeof *hd);
    plat_read(pak, 16, hd, nsnd * sizeof *hd);
    for (int i = 0; i < nsnd; i++) if (hd[i].pitch <= 0) hd[i].pitch = 1;       /* 0 in the data means unset, not standing still */
    again = malloc(nsnd * 4); apitch = malloc(nsnd * 4);
    for (int i = 0; i < nsnd; i++) again[i] = apitch[i] = 1;
    grp[0] = 1;
}
static void release(Voice *p)
{
    if (p->c) p->c->refs--;
    free(p->buf);
    p->buf = 0; p->c = 0; p->used = 0;
}
static Cache *get_cached(int s)
{
    int k, f = -1;
    for (k = 0; k < 64; k++) { if (cache[k].d && cache[k].snd == s) { cache[k].use = ++tick; return &cache[k]; } if (!cache[k].d) f = k; }
    while (f < 0 || cachebytes + hd[s].size > 1200 * 1024) {
        int o = -1;
        for (k = 0; k < 64; k++) if (cache[k].d && !cache[k].refs && (o < 0 || cache[k].use < cache[o].use)) o = k;
        if (o < 0) { if (f < 0) return 0; break; }
        free(cache[o].d); cache[o].d = 0; cachebytes -= cache[o].size; f = o;
    }
    u8 *d = malloc(hd[s].size);
    if (!d) return 0;
    plat_read(pak, hd[s].off, d, hd[s].size);
    cache[f] = (Cache){s, ++tick, hd[s].size, d, 0};
    cachebytes += hd[s].size;
    return &cache[f];
}
static int match(const Voice *p, int h) { return p->used && !p->dying && (h == -1 || (h >= HANDLE ? p->handle == h : p->snd == h)); }

int snd_play(int s, int loop)
{
    if (!pak || s < 0 || s >= nsnd || !hd[s].n || !grp[hd[s].group & 31]) return -1;
    int k, b = -1;
    plat_lock();
    for (k = 0; k < NV; k++) { if (v[k].dying) release(&v[k]); if (!v[k].used) b = k; }
    plat_unlock();
    if (b < 0) return -1;
    Voice *p = &v[b];
    memset(p, 0, offsetof(Voice, pcm));
    p->handle = nexth++; p->snd = s; p->loop = loop; p->gain = p->target = 1; p->pitch = 1;
    p->bsize = 256 * hd[s].ch; p->nblocks = (hd[s].n + BSAMP - 1) / BSAMP; p->dec = -1;
    p->c = 0; p->buf = 0;
    if (hd[s].size <= SMALL && (p->c = get_cached(s))) p->c->refs++;
    else {
        p->buf = malloc(HALF * 2);
        if (!p->buf) return -1;
        u32 n = hd[s].size < HALF * 2 ? hd[s].size : HALF * 2;
        plat_read(pak, hd[s].off, p->buf, n);
        p->halfblk[0] = 0; p->halfblk[1] = hd[s].size > HALF ? (int)(HALF / p->bsize) : -1;
        p->want[0] = p->want[1] = -1;
    }
    plat_lock();
    p->used = 1;
    plat_unlock();
    return p->handle;
}
#define EACH(h) for (Voice *p = v; p < v + NV; p++) if (match(p, h))
void snd_stop(int h) { if (h < 0) return; plat_lock(); EACH(h) p->dying = 1; plat_unlock(); }
void snd_stopall(void) { plat_lock(); EACH(-1) p->dying = 1; plat_unlock(); }
void snd_groupstop(int g) { plat_lock(); EACH(-1) if (hd[p->snd].group == g) p->dying = 1; plat_unlock(); }
void snd_pause(int h, int on) { plat_lock(); EACH(h) p->paused = on; plat_unlock(); }
int snd_playing(int h) { if (h < 0) return 0; EACH(h) return 1; return 0; }
int snd_paused(int h) { if (h < 0) return 0; EACH(h) if (p->paused) return 1; return 0; }
void snd_gain(int h, float g, float ms)
{
    if (g < 0) g = 0;
    if (h >= 0 && h < nsnd && !snd_playing(h)) { again[h] = g; return; }
    plat_lock();
    EACH(h) {
        float a = p->handle == h ? 1 : again[p->snd];
        /* a gain on the asset is kept in the voice while it plays, so fades work, and stays for the next play */
        if (p->handle != h) { p->gain *= a; again[p->snd] = 1; }
        p->target = g;
        if (ms < 1) { p->gain = g; p->step = 0; } else p->step = (g - p->gain) / (ms * 44.1f);
    }
    plat_unlock();
}
float snd_getgain(int h) { if (h < 0) return 0; EACH(h) return p->gain * (p->handle == h ? 1 : again[p->snd]); return h < nsnd ? again[h] : 0; }
void snd_pitch(int h, float f)
{
    if (f < .01f) f = .01f;
    if (h >= 0 && h < nsnd) { apitch[h] = f; return; }
    plat_lock(); EACH(h) p->pitch = f; plat_unlock();
}
float snd_getpitch(int h) { if (h >= 0 && h < nsnd) return apitch[h]; if (h < 0) return 1; EACH(h) return p->pitch; return 1; }
float snd_length(int h)
{
    if (h >= HANDLE) { int s = -1; EACH(h) s = p->snd; h = s; }
    return h >= 0 && h < nsnd ? (float)hd[h].n / hd[h].rate : 0;
}
void snd_master(float g) { master = g; }
void snd_group(int g, int load) { if (g > 0 && g < 32) { grp[g] = load; if (!load) snd_groupstop(g); } }
int snd_grouploaded(int g) { return g >= 0 && g < 32 && grp[g]; }

/* ------------------------------------------------------------------ mixing (audio thread, inside the lock) */
static const u8 *block_ptr(Voice *p, u32 b)
{
    if (p->c) return p->c->d + b * p->bsize;
    int per = HALF / p->bsize;
    for (int k = 0; k < 2; k++)
        if (p->halfblk[k] >= 0 && b >= (u32)p->halfblk[k] && b < (u32)p->halfblk[k] + per) {
            int nx = p->halfblk[k] + per;          /* ask for what follows into the other half */
            if ((u32)nx >= p->nblocks) nx = p->loop ? 0 : -1;
            if (nx >= 0 && p->halfblk[!k] != nx && p->want[!k] < 0) { p->halfblk[!k] = -1; p->want[!k] = nx; }
            return p->buf + k * HALF + (b - p->halfblk[k]) * p->bsize;
        }
    if (p->want[0] < 0 && p->want[1] < 0) { p->halfblk[0] = -1; p->want[0] = b / per * per; }
    return 0;
}
static int decode(Voice *p, u32 b)
{
    const u8 *d = block_ptr(p, b);
    if (!d) return 0;
    for (int c = 0; c < hd[p->snd].ch; c++, d += 256) {
        s16 *o = p->pcm[c];
        o[0] = p->dec >= 0 ? o[BSAMP] : (s16)(d[0] | d[1] << 8);
        int pr = (s16)(d[0] | d[1] << 8), ix = d[2] > 88 ? 88 : d[2];
        for (int k = 0; k < BSAMP; k++) {
            int q = k & 1 ? d[4 + (k >> 1)] >> 4 : d[4 + (k >> 1)] & 15, s = st[ix], e = s >> 3;
            if (q & 4) e += s;
            if (q & 2) e += s >> 1;
            if (q & 1) e += s >> 2;
            pr += q & 8 ? -e : e;
            if (pr > 32767) pr = 32767; else if (pr < -32768) pr = -32768;
            ix += it[q & 7];
            if (ix < 0) ix = 0; else if (ix > 88) ix = 88;
            o[k + 1] = pr;
        }
    }
    p->dec = b;
    return 1;
}
void snd_mix(s16 *out, int frames)
{
    static s32 mix[2 * 2048];
    if (frames > 2048) frames = 2048;
    memset(mix, 0, frames * 8);
    plat_lock();
    for (Voice *p = v; p < v + NV; p++) {
        if (!p->used || p->dying || p->paused) continue;
        const SndHd *h = &hd[p->snd];
        float rate = h->rate * p->pitch * apitch[p->snd] * h->pitch;
        u32 step = (u32)(rate * (65536.f / 44100.f));
        const s16 *L = p->pcm[0], *R = p->pcm[h->ch == 2];
        for (int i = 0; i < frames;) {
            if (p->dec != (int)p->block && !decode(p, p->block)) break;     /* data is late: keep the position */
            u32 last = p->block + 1 == p->nblocks ? h->n - p->block * BSAMP : BSAMP, end = last << 16;
            int n = frames - i;
            if (n > 256) n = 256;                                          /* gain changes in small steps */
            if (step && (end - p->frac + step - 1) / step < (u32)n) n = (end - p->frac + step - 1) / step;
            s32 g = (s32)(p->gain * again[p->snd] * h->vol * master * 4096);
            if (p->step != 0) {
                p->gain += p->step * n;
                if ((p->step > 0) == (p->gain >= p->target)) { p->gain = p->target; p->step = 0; }
            }
            u32 f = p->frac;
            s32 *m = mix + i * 2;
            if (g > 0) for (int k = 0; k < n; k++, f += step, m += 2) {
                u32 x = f >> 16; s32 w = (f >> 1) & 0x7fff;
                m[0] += (L[x] + ((L[x + 1] - L[x]) * w >> 15)) * g >> 12;
                m[1] += (R[x] + ((R[x + 1] - R[x]) * w >> 15)) * g >> 12;
            } else f += step * n;
            i += n;
            p->frac = f;
            if (f >= end) {
                p->frac = f - end;
                if (++p->block >= p->nblocks) {
                    p->block = 0;
                    if (!p->loop) { p->dying = 1; break; }
                }
            }
        }
    }
    plat_unlock();
    for (int i = 0; i < frames * 2; i++) { s32 s = mix[i]; out[i] = s > 32767 ? 32767 : s < -32768 ? -32768 : s; }
}
/* loads what the mixer asked for; the read itself happens outside the lock */
int snd_feed(void)
{
    static u8 tmp[HALF] __attribute__((aligned(64)));
    int done = 0;
    for (int i = 0; i < NV; i++)
        for (int k = 0; k < 2; k++) {
            Voice *p = &v[i];
            plat_lock();
            int b = p->used && !p->dying && p->buf ? p->want[k] : -1, h = p->handle, s = p->snd;
            plat_unlock();
            if (b < 0) continue;
            u32 bs = 256 * hd[s].ch, o = b * bs, n = hd[s].size - o;
            if (n > HALF) n = HALF;
            plat_read(pak, hd[s].off + o, tmp, n);
            plat_lock();
            if (p->used && p->buf && p->handle == h && p->want[k] == b) { memcpy(p->buf + k * HALF, tmp, n); p->halfblk[k] = b; p->want[k] = -1; }
            plat_unlock();
            done++;
        }
    return done;
}
