/* GameMaker paths: straight and smooth, constant-speed lookup, path following. */
#include <stdlib.h>
#include <math.h>
#include "gm.h"

typedef struct { float x, y, sp, l; } IPt;
typedef struct { u8 used, smooth, closed, dirty; int prec, n, cap, ni, capi; PathPt *p; IPt *i; float len; } Path;
static Path *paths; static int npaths;

static Path *P(int p) { return p >= 0 && p < npaths && paths[p].used ? &paths[p] : 0; }
int path_ok(int p) { return P(p) != 0; }
int path_new(void)
{
    int k;
    for (k = 0; k < npaths; k++) if (!paths[k].used) break;
    if (k == npaths) { npaths++; paths = realloc(paths, npaths * sizeof *paths); }
    paths[k] = (Path){.used = 1, .closed = 1, .dirty = 1, .prec = 4};
    return k;
}
void path_free(int p) { Path *q = P(p); if (q) { free(q->p); free(q->i); *q = (Path){0}; } }
void path_clear(int p) { Path *q = P(p); if (q) { q->n = 0; q->dirty = 1; } }
void path_add(int p, float x, float y, float sp)
{
    Path *q = P(p);
    if (!q) return;
    if (q->n == q->cap) { q->cap = q->cap ? q->cap * 2 : 8; q->p = realloc(q->p, q->cap * sizeof *q->p); }
    q->p[q->n++] = (PathPt){x, y, sp};
    q->dirty = 1;
}
void path_change(int p, int n, float x, float y, float sp) { Path *q = P(p); if (q && n >= 0 && n < q->n) { q->p[n] = (PathPt){x, y, sp}; q->dirty = 1; } }
void path_opts(int p, int closed, int prec) { Path *q = P(p); if (q) { if (closed >= 0) q->closed = closed; if (prec >= 0) q->prec = prec; q->dirty = 1; } }
int path_npoints(int p, const PathPt **pts) { Path *q = P(p); if (!q) return 0; *pts = q->p; return q->n; }
void path_load(const DPath *d, int n, const PathPt *pt)
{
    for (int k = 0; k < n; k++) {
        int p = path_new();
        for (u32 m = 0; m < d[k].npt; m++) path_add(p, pt[d[k].pt0 + m].x, pt[d[k].pt0 + m].y, pt[d[k].pt0 + m].sp);
        paths[p].smooth = d[k].smooth; paths[p].closed = d[k].closed; paths[p].prec = d[k].prec;
    }
}
static void ip(Path *q, float x, float y, float s)
{
    if (q->ni == q->capi) { q->capi = q->capi ? q->capi * 2 : 16; q->i = realloc(q->i, q->capi * sizeof *q->i); }
    q->i[q->ni++] = (IPt){x, y, s, 0};
}
static void piece(Path *q, int d, float x1, float y1, float s1, float x2, float y2, float s2, float x3, float y3, float s3)
{
    if (d <= 0) return;
    float mx = (x1 + x2 + x2 + x3) / 4, my = (y1 + y2 + y2 + y3) / 4, ms = (s1 + s2 + s2 + s3) / 4;
    if ((x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1) > 16) piece(q, d - 1, x1, y1, s1, (x2 + x1) / 2, (y2 + y1) / 2, (s2 + s1) / 2, mx, my, ms);
    ip(q, mx, my, ms);
    if ((x2 - x3) * (x2 - x3) + (y2 - y3) * (y2 - y3) > 16) piece(q, d - 1, mx, my, ms, (x3 + x2) / 2, (y3 + y2) / 2, (s3 + s2) / 2, x3, y3, s3);
}
static void build(Path *q)
{
    if (!q->dirty) return;
    q->dirty = 0; q->ni = 0; q->len = 0;
    if (!q->n) return;
    if (q->smooth && q->n > 2) {
        PathPt *p = q->p; int c = q->n, last = q->closed ? c - 1 : c - 3;
        if (!q->closed) ip(q, p[0].x, p[0].y, p[0].sp);
        for (int i = 0; i <= last; i++) {
            PathPt a = p[i % c], b = p[(i + 1) % c], d = p[(i + 2) % c];
            piece(q, q->prec, (a.x + b.x) / 2, (a.y + b.y) / 2, (a.sp + b.sp) / 2, b.x, b.y, b.sp, (b.x + d.x) / 2, (b.y + d.y) / 2, (b.sp + d.sp) / 2);
        }
        if (!q->closed) ip(q, p[c - 1].x, p[c - 1].y, p[c - 1].sp);
        else if (q->ni) ip(q, q->i[0].x, q->i[0].y, q->i[0].sp);
    } else {
        for (int i = 0; i < q->n; i++) ip(q, q->p[i].x, q->p[i].y, q->p[i].sp);
        if (q->closed) ip(q, q->p[0].x, q->p[0].y, q->p[0].sp);
    }
    for (int i = 1; i < q->ni; i++) {
        float dx = q->i[i].x - q->i[i - 1].x, dy = q->i[i].y - q->i[i - 1].y;
        q->len += sqrtf(dx * dx + dy * dy);
        q->i[i].l = q->len;
    }
}
float path_len(int p) { Path *q = P(p); if (!q) return 0; build(q); return q->len; }
void path_get(int p, float pos, float *x, float *y, float *sp)
{
    Path *q = P(p);
    *x = *y = 0; *sp = 100;
    if (!q) return;
    build(q);
    if (!q->ni) return;
    if (pos < 0) pos = 0;
    if (pos > 1) pos = 1;
    float l = q->len * pos;
    int k = 0;
    while (k < q->ni - 2 && l >= q->i[k + 1].l) k++;
    IPt a = q->i[k], b = k + 1 < q->ni ? q->i[k + 1] : a;
    float w = b.l - a.l, t = w > 0 ? (l - a.l) / w : 0;
    *x = a.x + t * (b.x - a.x); *y = a.y + t * (b.y - a.y); *sp = a.sp + t * (b.sp - a.sp);
}
void path_begin(Inst *i, int path, float speed, int end, int absolute)
{
    i->path = -1;
    if (!P(path) || path_len(path) <= 0) return;
    float x, y, s;
    i->path = path; i->path_spd = speed; i->path_end = end; i->path_ori = 0; i->path_scale = 1;
    i->path_pos = speed >= 0 ? 0 : 1; i->path_pprev = i->path_pos;
    path_get(path, i->path_pos, &x, &y, &s);
    if (absolute) { i->x = x; i->y = y; path_get(path, 0, &x, &y, &s); i->path_xs = x; i->path_ys = y; }
    else { i->path_xs = i->x; i->path_ys = i->y; }
}
int path_step(Inst *i)
{
    float len = path_len(i->path), x, y, s, x0, y0, x1, y1;
    if (len <= 0) return 0;
    float c = cosf(i->path_ori / 57.29577951f), n = sinf(i->path_ori / 57.29577951f), k = i->path_scale;
    int p = i->path, end = 0;
    path_get(p, i->path_pos, &x, &y, &s);
    i->path_pos += i->path_spd * (s / (100 * k)) / len;
    path_get(p, 0, &x0, &y0, &s);
    if (i->path_pos >= 1 || i->path_pos <= 0) {
        end = i->path_spd != 0;
        switch (i->path_end) {
        case 0: if (i->path_spd != 0) { i->path_pos = i->path_spd > 0 ? 1 : 0; i->path = -1; } break;
        case 1: if (i->path_pos < 0) i->path_pos += 1; else if (i->path_pos >= 1) i->path_pos -= 1; break;
        case 2: {
            path_get(p, 1, &x1, &y1, &s);
            float dx = x1 - x0, dy = y1 - y0, sg = i->path_spd < 0 ? -1 : 1;
            i->path_xs += sg * k * (dx * c + dy * n); i->path_ys += sg * k * (dy * c - dx * n);
            if (i->path_pos < 0) i->path_pos += 1; else if (i->path_pos >= 1) i->path_pos -= 1;
            break; }
        default:
            if (i->path_pos <= 0) { i->path_pos = -i->path_pos; i->path_spd = fabsf(i->path_spd); }
            else { i->path_pos = 2 - i->path_pos; i->path_spd = -fabsf(i->path_spd); }
        }
    }
    path_get(p, i->path_pos, &x, &y, &s);
    x -= x0; y -= y0;
    float nx = i->path_xs + k * (x * c + y * n), ny = i->path_ys + k * (y * c - x * n);
    if (nx != i->x || ny != i->y) { i->hsp = nx - i->x; i->vsp = ny - i->y; inst_set_ds(i); }
    i->spd = i->hsp = i->vsp = 0;
    i->x = nx; i->y = ny;
    return end;
}
