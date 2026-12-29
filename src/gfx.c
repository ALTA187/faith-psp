/* Drawing in room coordinates on top of the platform's textured quads; texture cache; text. */
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <zlib.h>
#include "gm.h"

#define SC (272.f / 1080.f)            /* the game's window is 1920x1080 */
#define X0 ((480.f - 1920.f * SC) / 2)

u32 d_color; float d_alpha = 1; int d_font = 1, d_halign, d_valign, d_shader = -1, d_appdraw = 1;
int g_filter = 0;                      /* 0 nearest, 1 linear */
static Frame *frames; static int nframes, nsprframes;
static void *pak, *maskpak;
static float vx, vy, vsx, vsy, vox, voy;
static int cl, ct, cr, cb;             /* clip in screen pixels */
static int appdrawn, isgui, post, postshift; static u32 lut[768] __attribute__((aligned(64)));
static float splitx[3]; static int nsplit;

typedef struct { u32 lineh, n, off, first; } FontHd;
typedef struct { u16 ch, x, y; u8 w, h; s16 shift, ofs; u16 page, pad; } Glyph;
static u8 *fontbin; static FontHd *fonts; static int nfonts;

/* ------------------------------------------------------------------ texture cache */
static Tex **slot_; static Tex lru = {.prev = &lru, .next = &lru};
static u32 texbytes, texframe;
static void tex_drop(Tex *t)
{
    t->prev->next = t->next; t->next->prev = t->prev;
    slot_[t->frame] = 0; texbytes -= t->bytes;
    plat_texfree(t->mem); free(t);
}
static int tex_evict(void)             /* oldest texture that the current frame does not use */
{
    Tex *t = lru.prev;
    if (t == &lru || t->used == texframe) return 0;
    tex_drop(t);
    return 1;
}
void draw_flush_cache(void) { while (tex_evict()) ; }
static const Tex *tex_get(int f)
{
    static u8 *in; static u32 incap;
    Tex *t = slot_[f];
    if (t) {
        t->prev->next = t->next; t->next->prev = t->prev;
    } else {
        const Frame *fr = &frames[f];
        while (texbytes + fr->raw > plat_texbudget() && tex_evict()) ;
        u8 *m;
        while (!(m = plat_texmem(fr->raw))) if (!tex_evict()) { plat_log("texture memory full (frame %d)\n", f); return 0; }
        if (incap < fr->csize) { free(in); incap = (fr->csize + 0x3fff) & ~0x3fff; in = malloc(incap); if (!in) plat_fatal("out of memory (texture input)"); }
        plat_read(pak, fr->off, in, fr->csize);
        z_stream z; memset(&z, 0, sizeof z);
        z.next_in = in; z.avail_in = fr->csize; z.next_out = m; z.avail_out = fr->raw;
        inflateInit2(&z, -15);
        int r = inflate(&z, Z_FINISH);
        inflateEnd(&z);
        if (r != Z_STREAM_END) plat_log("texture %d is damaged (%d)\n", f, r);
        plat_texready(m, fr->raw);
        t = calloc(1, sizeof *t);
        t->frame = f; t->bytes = fr->raw; t->mem = m; t->f = fr; t->pal = (u32 *)m; t->pix = m + (fr->fmt ? 1024 : 64);
        slot_[f] = t; texbytes += t->bytes;
    }
    t->used = texframe;
    t->next = lru.next; t->prev = &lru; lru.next->prev = t; lru.next = t;
    return t;
}

/* ------------------------------------------------------------------ masks (small LRU over MASK.PAK) */
const u8 *mask_get(int s)
{
    static struct { int spr; u32 use, size; u8 *m; } c[96];
    static u32 tick, total;
    int k, free_ = -1;
    for (k = 0; k < 96; k++) { if (c[k].m && c[k].spr == s) { c[k].use = ++tick; return c[k].m; } if (!c[k].m) free_ = k; }
    u32 size = (u32)((g_spr[s].w + 7) >> 3) * g_spr[s].h * g_spr[s].nmasks;
    while (free_ < 0 || total + size > 1024 * 1024) {
        int o = -1;
        for (k = 0; k < 96; k++) if (c[k].m && (o < 0 || c[k].use < c[o].use)) o = k;
        if (o < 0) break;
        free(c[o].m); c[o].m = 0; total -= c[o].size; free_ = o;
    }
    c[free_].m = malloc(size);
    if (!c[free_].m) return 0;
    plat_read(maskpak, g_spr[s].maskoff, c[free_].m, size);
    c[free_].spr = s; c[free_].size = size; c[free_].use = ++tick; total += size;
    return c[free_].m;
}

void gfx_init(void)
{
    u32 h[4]; int len;
    pak = plat_open("GFX.PAK"); maskpak = plat_open("MASK.PAK");
    if (!pak || !maskpak) plat_fatal("GFX.PAK or MASK.PAK is missing");
    plat_read(pak, 0, h, 16);
    if (h[0] != 0x31584647) plat_fatal("GFX.PAK is not valid");
    nframes = h[1]; nsprframes = h[2];
    frames = malloc(nframes * sizeof *frames);
    slot_ = calloc(nframes, sizeof *slot_);
    if (!frames || !slot_) plat_fatal("out of memory (frame table)");
    plat_read(pak, 16, frames, nframes * sizeof *frames);
    void *f = plat_open("FONT.BIN");
    if (!f) plat_fatal("FONT.BIN is missing");
    len = plat_size(f);
    fontbin = malloc(len);
    plat_read(f, 0, fontbin, len);
    nfonts = ((u32 *)fontbin)[1]; fonts = (FontHd *)(fontbin + 8);
}

/* ------------------------------------------------------------------ views */
void draw_view(float rx, float ry, float rw, float rh, float px, float py, float pw, float ph, int border)
{
    (void)border;
    vsx = pw / rw * SC; vsy = ph / rh * SC;
    vox = X0 + px * SC - rx * vsx; voy = py * SC - ry * vsy;
    vx = rx; vy = ry;
    cl = (int)floorf(X0 + px * SC + .5f); ct = (int)floorf(py * SC + .5f);
    cr = (int)floorf(X0 + (px + pw) * SC + .5f); cb = (int)floorf((py + ph) * SC + .5f);
    if (cl < 0) cl = 0;
    if (ct < 0) ct = 0;
    if (cr > SCR_W) cr = SCR_W;
    if (cb > SCR_H) cb = SCR_H;
    if (cr <= cl || cb <= ct) { cr = cl; cb = ct; }
    plat_scissor(cl, ct, cr, cb);
}
void draw_frame_begin(void)
{
    texframe++;
    isgui = 0; appdrawn = 0; post = POST_NONE; nsplit = 0;
    plat_begin(0xff000000);
    plat_blend(0);
}
void draw_frame_end(void)
{
    /* Draw GUI events only put the application surface on screen, with or without a shader */
    isgui = 1;
    for (int k = 0; k < g_ninst; k++) {
        Inst *i = g_inst[k];
        if (i->active && !i->dead && i->visible) inst_event(i, 8, 64, 0);
    }
    isgui = 0;
    plat_end();
    if (nsplit) { post = POST_SPLIT; postshift = (int)floorf(splitx[0] * SC + .5f); }
    if (!d_appdraw && !appdrawn) post = POST_BLACK;
    if (post) plat_post(post, lut, postshift);
    plat_present();
}
void draw_appsurface(float x, u32 col)
{
    static int made = -2;
    if (!isgui) return;
    appdrawn = 1;
    if (d_shader < 0) {
        if (col != 0xffffff && nsplit < 3) splitx[nsplit++] = x;
        return;
    }
    int s = d_shader;
    post = s <= 4 ? POST_LUM : s == 5 ? POST_INVERT : s <= 9 ? POST_CHROMA : POST_NONE;
    postshift = 1;
    if (made == s) return;
    made = s;
    for (int i = 0; i < 768; i++) {
        float a = i / 255.f / (s == 1 ? 3.f : 2.f), r = a, g = a, b = a;
        if (s == 2) g = b = 0;
        if (s == 3) { r = 0; b = a * .125f; }
        if (s == 4) { r = a * 139 / 255; g = a * 69 / 255; b = a * 19 / 255; }
        int R = r >= 1 ? 255 : (int)(r * 255 + .5f), G = g >= 1 ? 255 : (int)(g * 255 + .5f), B = b >= 1 ? 255 : (int)(b * 255 + .5f);
        lut[i] = 0xff000000 | B << 16 | G << 8 | R;
    }
}

/* ------------------------------------------------------------------ primitives */
static inline u32 colour(u32 c, float a)
{
    if (a < 0) a = 0;
    if (a > 1) a = 1;
    return (c & 0xffffff) | (u32)(a * 255 + .5f) << 24;
}
int draw_culled(float l, float t, float r, float b)
{
    return r * vsx + vox <= cl || l * vsx + vox >= cr || b * vsy + voy <= ct || t * vsy + voy >= cb;
}
/* a rectangle (l,t,w,h) in the local space of a transform; uv given in texels */
static void quad(int frame, float l, float t, float w, float h, float u0, float v0, float u1, float v1,
                 float x, float y, float xs, float ys, float rot, const u32 *c)
{
    Vtx v[4];
    float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f, cs = 1, sn = 0;
    if (rot != 0) { cs = cosf(rot / 57.29577951f); sn = sinf(rot / 57.29577951f); }
    for (int k = 0; k < 4; k++) {
        float a = (k & 1 ? l + w : l) * xs, b = (k & 2 ? t + h : t) * ys;
        v[k].x = (x + a * cs + b * sn) * vsx + vox; v[k].y = (y + b * cs - a * sn) * vsy + voy; v[k].z = 0;
        v[k].u = k & 1 ? u1 : u0; v[k].v = k & 2 ? v1 : v0; v[k].c = c[k];
        if (v[k].x < minx) minx = v[k].x;
        if (v[k].x > maxx) maxx = v[k].x;
        if (v[k].y < miny) miny = v[k].y;
        if (v[k].y > maxy) maxy = v[k].y;
    }
    if (maxx <= cl || minx >= cr || maxy <= ct || miny >= cb) return;
    const Tex *tx = 0;
    if (frame >= 0 && !(tx = tex_get(frame))) return;
    int scaled = tx && (tx->f->ux > 1.01f || tx->f->fmt == 1);
    plat_quad(tx, v, rot == 0 && c[0] == c[1] && c[0] == c[2] && c[0] == c[3], g_filter || (scaled && xs * tx->f->ux * vsx < 1.2f));
}
static int frame_of(int spr, float frame)
{
    if (spr < 0 || spr >= n_spr || !g_spr[spr].nframes) return -1;
    int n = g_spr[spr].nframes, f = (int)floorf(frame) % n;
    return g_spr[spr].frame0 + (f < 0 ? f + n : f);
}
void draw_sprite(int spr, float frame, float x, float y, float xs, float ys, float rot, u32 col, float alpha)
{
    int f = frame_of(spr, frame);
    if (f < 0 || alpha <= 0) return;
    const Frame *q = &frames[f];
    u32 c = colour(col, alpha), cc[4] = {c, c, c, c};
    quad(f, q->x - g_spr[spr].ox, q->y - g_spr[spr].oy, q->w * q->ux, q->h * q->uy, 0, 0, q->w, q->h, x, y, xs, ys, rot, cc);
}
/* part (l,t,w,h) of the sprite with its corner at x,y */
void draw_part(int spr, float frame, float l, float t, float w, float h, float x, float y, float xs, float ys, float rot, const u32 *col, float alpha)
{
    int f = frame_of(spr, frame);
    if (f < 0 || alpha <= 0) return;
    const Frame *q = &frames[f];
    float a = fmaxf(l, q->x), b = fmaxf(t, q->y), c = fminf(l + w, q->x + q->w * q->ux), d = fminf(t + h, q->y + q->h * q->uy);
    if (c <= a || d <= b) return;
    u32 cc[4];
    for (int k = 0; k < 4; k++) cc[k] = colour(col[k], alpha);
    quad(f, a - l, b - t, c - a, d - b, (a - q->x) / q->ux, (b - q->y) / q->uy, (c - q->x) / q->ux, (d - q->y) / q->uy, x, y, xs, ys, rot, cc);
}
void draw_rect(float x1, float y1, float x2, float y2, const u32 *col, float alpha, int outline)
{
    if (outline) {
        draw_line(x1, y1, x2, y1, 1, col[0], col[1], alpha); draw_line(x1, y2, x2, y2, 1, col[2], col[3], alpha);
        draw_line(x1, y1, x1, y2, 1, col[0], col[2], alpha); draw_line(x2, y1, x2, y2, 1, col[1], col[3], alpha);
        return;
    }
    u32 c[4];
    for (int k = 0; k < 4; k++) c[k] = colour(col[k], alpha);
    quad(-1, 0, 0, x2 - x1 + 1, y2 - y1 + 1, 0, 0, 0, 0, x1, y1, 1, 1, 0, c);
}
void draw_line(float x1, float y1, float x2, float y2, float w, u32 c1, u32 c2, float alpha)
{
    float dx = x2 - x1, dy = y2 - y1, len = sqrtf(dx * dx + dy * dy);
    if (w * vsy < 1) w = 1 / vsy;
    if (len < .01f) len = .01f;
    u32 c[4] = {colour(c1, alpha), colour(c2, alpha), colour(c1, alpha), colour(c2, alpha)};
    quad(-1, 0, -w / 2, len, w, 0, 0, 0, 0, x1, y1, 1, 1, atan2f(-dy, dx) * 57.29577951f, c);
}
void draw_bg(RLayer *l)
{
    u32 c = colour(l->color, l->alpha), cc[4] = {c, c, c, c};
    float x0 = (cl - vox) / vsx, y0 = (ct - voy) / vsy, x1 = (cr - vox) / vsx, y1 = (cb - voy) / vsy;
    if (l->sprite < 0) { quad(-1, 0, 0, x1 - x0, y1 - y0, 0, 0, 0, 0, x0, y0, 1, 1, 0, cc); return; }
    int f = frame_of(l->sprite, l->frame);
    if (f < 0) return;
    const DSprite *s = &g_spr[l->sprite];
    const Frame *q = &frames[f];
    float xs = l->xs, ys = l->ys, w, h, x = l->x, y = l->y;
    if (l->stretch) { xs = (float)g_rs.w / s->w; ys = (float)g_rs.h / s->h; }
    w = s->w * xs; h = s->h * ys;
    if (w < 1 || h < 1) return;
    int nx = 1, ny = 1;
    if (l->htile) { x -= ceilf((x - x0) / w) * w; nx = (int)ceilf((x1 - x) / w); }
    if (l->vtile) { y -= ceilf((y - y0) / h) * h; ny = (int)ceilf((y1 - y) / h); }
    for (int j = 0; j < ny && j < 64; j++)
        for (int i = 0; i < nx && i < 64; i++)
            quad(f, q->x, q->y, q->w * q->ux, q->h * q->uy, 0, 0, q->w, q->h, x + i * w, y + j * h, xs, ys, 0, cc);
}

/* ------------------------------------------------------------------ text */
static const char *utf8(const char *s, int *c)
{
    u8 a = *s++;
    if (a < 0x80) *c = a;
    else if (a < 0xe0) { *c = (a & 31) << 6 | (s[0] & 63); s += s[0] != 0; }
    else if (a < 0xf0) { *c = (a & 15) << 12 | (s[0] & 63) << 6 | (s[0] ? s[1] & 63 : 0); s += s[0] ? 1 + (s[1] != 0) : 0; }
    else { *c = '?'; while ((*s & 0xc0) == 0x80) s++; }
    return s;
}
static const Glyph *glyph(const FontHd *f, int ch)
{
    const Glyph *g = (Glyph *)(fontbin + f->off);
    int a = 0, b = f->n;
    while (a < b) { int m = (a + b) / 2; if (g[m].ch < ch) a = m + 1; else b = m; }
    return a < (int)f->n && g[a].ch == ch ? &g[a] : 0;
}
static float width(const FontHd *f, const char *s, const char *e)
{
    float w = 0; int c;
    while (s < e) { s = utf8(s, &c); const Glyph *g = glyph(f, c); if (g) w += g->shift; }
    return w;
}
void draw_text(float x, float y, const char *s, float sep, float wrap, u32 col, float alpha)
{
    if (nfonts == 0 || alpha <= 0) return;
    const FontHd *f = &fonts[d_font >= 0 && d_font < nfonts ? d_font : 0];
    const char *ls[96], *le[96];
    int n = 0;
    if (sep < 0) sep = f->lineh;
    while (n < 96) {
        const char *e = s, *brk = 0;
        while (*e && *e != '\n' && *e != '\r') {
            if (wrap > 0) {
                if (*e == ' ') brk = e;
                int c; const char *q = utf8(e, &c);
                if (brk && brk > s && c != ' ' && width(f, s, q) > wrap) { e = brk; break; }
                e = q;
            } else e++;
        }
        ls[n] = s; le[n++] = e;
        if (!*e) break;
        s = e + (*e == '\r' && e[1] == '\n' ? 2 : 1);
    }
    if (d_valign == 1) y -= n * sep / 2; else if (d_valign == 2) y -= n * sep;
    u32 c = colour(col, alpha);
    for (int k = 0; k < n; k++, y += sep) {
        float px = x;
        if (d_halign == 1) px -= width(f, ls[k], le[k]) / 2; else if (d_halign == 2) px -= width(f, ls[k], le[k]);
        int sy = (int)floorf(y * vsy + voy + .5f);
        if (sy >= cb || sy + (int)(f->lineh * SC) + 2 < ct) continue;
        for (const char *p = ls[k]; p < le[k];) {
            int ch;
            p = utf8(p, &ch);
            const Glyph *g = glyph(f, ch);
            if (!g) continue;
            if (ch != ' ') {
                int sx = (int)floorf((px + g->ofs) * vsx + vox + .5f);
                if (sx < cr && sx + g->w > cl) {
                    const Tex *t = tex_get(nsprframes + f->first + g->page);
                    if (!t) return;
                    Vtx v[4];
                    for (int q = 0; q < 4; q++) {
                        v[q].x = sx + (q & 1 ? g->w : 0); v[q].y = sy + (q & 2 ? g->h : 0); v[q].z = 0; v[q].c = c;
                        v[q].u = g->x + (q & 1 ? g->w : 0); v[q].v = g->y + (q & 2 ? g->h : 0);
                    }
                    plat_quad(t, v, 1, 0);
                }
            }
            px += g->shift;
        }
    }
}
