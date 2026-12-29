/* Instances, events, collisions, the step order and rooms. */
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "gm.h"

#define DEG 57.29577951f
Inst **g_inst; int g_ninst; static int capinst;
Inst *g_globalinst;
RLayer g_layer[64];
int g_room = -1, g_newroom = -1, g_quit, g_restart;
RoomState g_rs;
ViewPort g_vp[8]; Camera g_cam[64]; int g_ncam, g_views;
float g_speed = 30; int g_frame;
u32 g_dseq;
Val g_async;
const u32 *g_globinit; int n_globinit;
static int nextid = 200000, nextlayer = 100000;
static u16 *objcount;
static Inst *hashtab[1024];

typedef struct { Inst **inst; int n; RLayer layer[64]; RoomState rs; ViewPort vp[8]; Camera cam[64]; int ncam, views; } Saved;
static Saved **saved;
static u8 *persist;                     /* 0 = as in the room data, 1 = off, 2 = on */

/* ------------------------------------------------------------------ lists */
static void hash_add(Inst *i) { Inst **h = &hashtab[i->id & 1023]; i->hnext = *h; *h = i; }
static void hash_del(Inst *i)
{
    for (Inst **h = &hashtab[i->id & 1023]; *h; h = &(*h)->hnext) if (*h == i) { *h = i->hnext; return; }
}
Inst *inst_byid(int id)
{
    for (Inst *i = hashtab[id & 1023]; i; i = i->hnext) if (i->id == id) return i->dead || !i->active ? 0 : i;
    return 0;
}
int inst_child(int o, int parent)
{
    while (o >= 0) { if (o == parent) return 1; o = g_obj[o].parent; }
    return 0;
}
static void count(Inst *i, int d) { for (int o = i->obj; o >= 0; o = g_obj[o].parent) objcount[o] += d; }
int inst_match(const Inst *i, int spec)
{
    if (!i->active || i->dead) return 0;
    if (spec == -3) return 1;
    if (spec >= 100000) return i->id == spec;
    return spec >= 0 && inst_child(i->obj, spec);
}
int inst_count(int spec)
{
    if (spec == -3) { int n = 0; for (int i = 0; i < g_ninst; i++) n += g_inst[i]->active && !g_inst[i]->dead; return n; }
    if (spec >= 100000) return inst_byid(spec) != 0;
    return spec >= 0 && spec < n_obj ? objcount[spec] : 0;
}
Inst *inst_first(int spec)
{
    if (spec >= 100000) return inst_byid(spec);
    if (spec != -3 && (spec < 0 || spec >= n_obj || !objcount[spec])) return 0;
    for (int i = 0; i < g_ninst; i++) if (inst_match(g_inst[i], spec)) return g_inst[i];
    return 0;
}
static void list_add(Inst *i)
{
    if (g_ninst == capinst) {
        capinst = capinst ? capinst * 2 : 256;
        g_inst = realloc(g_inst, capinst * sizeof *g_inst);
        if (!g_inst) plat_fatal("out of memory (instances)");
    }
    g_inst[g_ninst++] = i;
}
static Inst *inst_new(float x, float y, int depth, int obj, int id)
{
    Inst *i = calloc(1, sizeof *i);
    if (!i) plat_fatal("out of memory (instance)");
    const DObj *o = &g_obj[obj];
    i->id = id; i->obj = obj; i->active = 1;
    i->x = i->xprev = i->xstart = x; i->y = i->yprev = i->ystart = y;
    i->visible = o->visible; i->persistent = o->persistent; i->solid = o->solid;
    i->depth = depth; i->dseq = ++g_dseq; i->sprite = o->sprite; i->mask = o->mask; i->layer = -1;
    i->ispd = i->xs = i->ys = i->alpha = 1; i->blend = 0xffffff; i->gravdir = 270;
    for (int k = 0; k < 12; k++) i->alarm[k] = -1;
    i->path = i->tl = -1; i->path_scale = 1; i->tl_spd = 1;
    list_add(i); hash_add(i); count(i, 1);
    return i;
}
static void inst_free(Inst *i) { hash_del(i); free(i->vars.val); free(i); }

int inst_event(Inst *i, int type, int sub, Inst *other)
{
    const DObj *o = &g_obj[i->obj];
    const DEvent *e = g_ev + o->ev0;
    u32 key = (u32)type << 16 | sub;
    int a = 0, b = o->nev;
    while (a < b) { int m = (a + b) / 2; if (e[m].key < key) a = m + 1; else b = m; }
    if (a >= o->nev || e[a].key != key) return 0;
    if (type != 99) vm_run(e[a].code, i, other ? other : i, 0, 0);
    return 1;
}
static int has_event(Inst *i, u32 key)
{
    const DObj *o = &g_obj[i->obj];
    const DEvent *e = g_ev + o->ev0;
    int a = 0, b = o->nev;
    while (a < b) { int m = (a + b) / 2; if (e[m].key < key) a = m + 1; else b = m; }
    return a < o->nev && e[a].key == key;
}
Inst *inst_create(float x, float y, int depth, int obj)
{
    if (obj < 0 || obj >= n_obj) { plat_log("create of bad object %d\n", obj); return 0; }
    Inst *i = inst_new(x, y, depth, obj, nextid++);
    inst_event(i, 0, 0, 0);
    return i;
}
void inst_destroy(Inst *i, int run)
{
    if (i->dead) return;
    if (run) inst_event(i, 1, 0, 0);
    if (i->dead) return;
    if (i->active) count(i, -1);
    i->dead = 1;
}
void inst_change(Inst *i, int obj, int run)
{
    if (obj < 0 || obj >= n_obj) return;
    if (run) inst_event(i, 1, 0, 0);
    count(i, -1);
    const DObj *o = &g_obj[obj];
    i->obj = obj; i->sprite = o->sprite; i->mask = o->mask; i->visible = o->visible; i->solid = o->solid;
    i->persistent = o->persistent; i->iidx = 0;
    count(i, 1);
    if (run) inst_event(i, 0, 0, 0);
}
void inst_setactive(Inst *i, int on)
{
    if (i->dead || i->active == on) return;
    if (on) { i->active = 1; count(i, 1); } else { count(i, -1); i->active = 0; }
}
static void sweep(void)
{
    int n = 0;
    for (int i = 0; i < g_ninst; i++) if (g_inst[i]->dead) inst_free(g_inst[i]); else g_inst[n++] = g_inst[i];
    g_ninst = n;
}

/* ------------------------------------------------------------------ motion helpers */
static float tidy(float v) { float r = floorf(v + .5f); return fabsf(v - r) < 1e-4f ? r : v; }
void inst_set_hv(Inst *i)
{
    i->hsp = tidy(i->spd * cosf(i->dir / DEG));
    i->vsp = tidy(-i->spd * sinf(i->dir / DEG));
}
void inst_set_ds(Inst *i)
{
    if (i->hsp != 0 || i->vsp != 0) {
        float d = atan2f(-i->vsp, i->hsp) * DEG;
        if (d < 0) d += 360;
        i->dir = tidy(d);
    }
    i->spd = tidy(sqrtf(i->hsp * i->hsp + i->vsp * i->vsp));
}

/* ------------------------------------------------------------------ collisions */
void inst_bbox(Inst *i)
{
    int s = i->mask >= 0 ? i->mask : i->sprite;
    if (s < 0 || s >= n_spr) { i->bl = i->br = i->x; i->bt = i->bb = i->y; return; }
    const DSprite *p = &g_spr[s];
    float x0 = (p->ml - p->ox) * i->xs, x1 = (p->mr + 1 - p->ox) * i->xs, y0 = (p->mt - p->oy) * i->ys, y1 = (p->mb + 1 - p->oy) * i->ys, t;
    if (x0 > x1) { t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { t = y0; y0 = y1; y1 = t; }
    if (i->ang != 0) {
        float c = cosf(i->ang / DEG), n = sinf(i->ang / DEG), l = 1e9f, r = -1e9f, u = 1e9f, d = -1e9f;
        for (int k = 0; k < 4; k++) {
            float a = k & 1 ? x1 : x0, b = k & 2 ? y1 : y0, X = a * c + b * n, Y = b * c - a * n;
            if (X < l) l = X;
            if (X > r) r = X;
            if (Y < u) u = Y;
            if (Y > d) d = Y;
        }
        x0 = l; x1 = r; y0 = u; y1 = d;
    }
    i->bl = i->x + x0; i->br = i->x + x1; i->bt = i->y + y0; i->bb = i->y + y1;
}
typedef struct { const DSprite *p; const u8 *m; int stride; float ix, iy, c, s, x, y; } Pix;
static int pix_init(Pix *q, Inst *i)
{
    int s = i->mask >= 0 ? i->mask : i->sprite;
    if (s < 0 || g_spr[s].sep != 1 || !g_spr[s].nmasks || i->xs == 0 || i->ys == 0) return 0;
    q->p = &g_spr[s];
    q->m = mask_get(s);
    if (!q->m) return 0;
    q->stride = (q->p->w + 7) >> 3;
    if (q->p->nmasks > 1) {
        int f = (int)floorf(i->iidx) % q->p->nmasks;
        if (f < 0) f += q->p->nmasks;
        q->m += (u32)f * q->stride * q->p->h;
    }
    q->ix = 1 / i->xs; q->iy = 1 / i->ys; q->x = i->x; q->y = i->y;
    q->c = 1; q->s = 0;
    if (i->ang != 0) { q->c = cosf(i->ang / DEG); q->s = sinf(i->ang / DEG); }
    return 1;
}
static inline int pix_at(const Pix *q, float x, float y)
{
    float dx = x - q->x, dy = y - q->y;
    int u = (int)floorf((dx * q->c - dy * q->s) * q->ix) + q->p->ox, v = (int)floorf((dx * q->s + dy * q->c) * q->iy) + q->p->oy;
    if (u < q->p->ml || v < q->p->mt || u > q->p->mr || v > q->p->mb) return 0;
    if ((unsigned)u >= q->p->w || (unsigned)v >= q->p->h) return 0;
    return q->m[v * q->stride + (u >> 3)] >> (7 - (u & 7)) & 1;
}
/* both boxes must be up to date */
static int hit_boxed(Inst *a, Inst *b)
{
    if (!(a->bl < b->br && b->bl < a->br && a->bt < b->bb && b->bt < a->bb)) return 0;
    Pix pa, pb;
    int ha = pix_init(&pa, a), hb = pix_init(&pb, b);
    if (!ha && !hb) return 1;
    float l = a->bl > b->bl ? a->bl : b->bl, r = a->br < b->br ? a->br : b->br;
    float t = a->bt > b->bt ? a->bt : b->bt, u = a->bb < b->bb ? a->bb : b->bb;
    /* one sample per mask pixel is enough; cap the work for very large overlaps */
    float st = 1e9f;
    if (ha) { st = fminf(fabsf(a->xs), fabsf(a->ys)); }
    if (hb) { st = fminf(st, fminf(fabsf(b->xs), fabsf(b->ys))); }
    if (st < 1) st = 1;
    while ((r - l) * (u - t) > st * st * 6000) st *= 1.5f;
    for (float y = t + fminf(st, u - t) * .5f; y < u; y += st)
        for (float x = l + fminf(st, r - l) * .5f; x < r; x += st)
            if ((!ha || pix_at(&pa, x, y)) && (!hb || pix_at(&pb, x, y))) return 1;
    return 0;
}
static int nomask(Inst *i) { return (i->mask >= 0 ? i->mask : i->sprite) < 0; }
int inst_hit(Inst *a, Inst *b)
{
    if (nomask(a) || nomask(b)) return 0;
    inst_bbox(a); inst_bbox(b);
    return hit_boxed(a, b);
}
Inst *hit_at(Inst *i, float x, float y, int spec, int solidonly)
{
    if (nomask(i) || !inst_count(spec)) return 0;
    float ox = i->x, oy = i->y;
    Inst *r = 0;
    i->x = x; i->y = y;
    inst_bbox(i);
    for (int k = 0; k < g_ninst; k++) {
        Inst *o = g_inst[k];
        if (o == i || !inst_match(o, spec) || nomask(o) || (solidonly && !o->solid)) continue;
        inst_bbox(o);
        if (hit_boxed(i, o)) { r = o; break; }
    }
    i->x = ox; i->y = oy;
    inst_bbox(i);
    return r;
}
Inst *hit_point(float x, float y, int spec, int prec, Inst *notme)
{
    if (!inst_count(spec)) return 0;
    for (int k = 0; k < g_ninst; k++) {
        Inst *o = g_inst[k];
        if (o == notme || !inst_match(o, spec) || nomask(o)) continue;
        inst_bbox(o);
        if (x < o->bl || x >= o->br || y < o->bt || y >= o->bb) continue;
        Pix p;
        if (prec && pix_init(&p, o) && !pix_at(&p, x, y)) continue;
        return o;
    }
    return 0;
}
static int line_box(float x1, float y1, float x2, float y2, const Inst *o, float *t0, float *t1)
{
    float dx = x2 - x1, dy = y2 - y1, a = 0, b = 1;
    float p[4] = {-dx, dx, -dy, dy}, q[4] = {x1 - o->bl, o->br - x1, y1 - o->bt, o->bb - y1};
    for (int k = 0; k < 4; k++) {
        if (p[k] == 0) { if (q[k] < 0) return 0; continue; }
        float r = q[k] / p[k];
        if (p[k] < 0) { if (r > a) a = r; } else if (r < b) b = r;
    }
    *t0 = a; *t1 = b;
    return a <= b;
}
Inst *hit_line(float x1, float y1, float x2, float y2, int spec, int prec, Inst *notme)
{
    if (!inst_count(spec)) return 0;
    float len = sqrtf((x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1)), a, b;
    for (int k = 0; k < g_ninst; k++) {
        Inst *o = g_inst[k];
        if (o == notme || !inst_match(o, spec) || nomask(o)) continue;
        inst_bbox(o);
        if (!line_box(x1, y1, x2, y2, o, &a, &b)) continue;
        Pix p;
        if (!prec || !pix_init(&p, o)) return o;
        float dt = len > 0 ? 1.5f / len : 1;
        for (; a <= b; a += dt) if (pix_at(&p, x1 + (x2 - x1) * a, y1 + (y2 - y1) * a)) return o;
    }
    return 0;
}
float dist_box(Inst *a, Inst *b)
{
    float dx = 0, dy = 0;
    if (a->bl > b->br) dx = a->bl - b->br; else if (b->bl > a->br) dx = b->bl - a->br;
    if (a->bt > b->bb) dy = a->bt - b->bb; else if (b->bt > a->bb) dy = b->bt - a->bb;
    return sqrtf(dx * dx + dy * dy);
}

/* ------------------------------------------------------------------ step */
static int live(Inst *i) { return i->active && !i->dead; }
static void all_event(int type, int sub)
{
    u32 key = (u32)type << 16 | sub;
    for (int k = 0; k < g_ninst; k++) {
        Inst *i = g_inst[k];
        if (live(i) && has_event(i, key)) inst_event(i, type, sub, 0);
    }
}
static void animate(void)
{
    for (int k = 0; k < g_ninst; k++) {
        Inst *i = g_inst[k];
        i->xprev = i->x; i->yprev = i->y; i->path_pprev = i->path_pos;
        if (!live(i) || i->sprite < 0 || i->sprite >= n_spr) continue;
        const DSprite *s = &g_spr[i->sprite];
        i->iidx += i->ispd * (s->spdtype ? s->spd : s->spd / g_speed);
        int n = s->nframes;
        if (n) {
            if (i->iidx >= n) i->iidx -= n * floorf(i->iidx / n);
            else if (i->iidx < 0) i->iidx += n;
        }
    }
    for (int k = 0; k < 64; k++) {
        RLayer *l = &g_layer[k];
        if (!l->used) continue;
        l->x += l->hs; l->y += l->vs;
        if (l->sprite >= 0 && l->sprite < n_spr) {
            l->frame += l->atype ? l->aspeed : l->aspeed / g_speed;
            int n = g_spr[l->sprite].nframes;
            if (n && l->frame >= n) l->frame -= n * floorf(l->frame / n);
        }
    }
}
static void timelines(void)
{
    for (int k = 0; k < g_ninst; k++) {
        Inst *i = g_inst[k];
        if (!live(i) || !i->tl_run || i->tl < 0 || i->tl >= n_tl) continue;
        int t = i->tl;
        const DTimeline *tl = &g_tl[t];
        float a = i->tl_pos, b = a + i->tl_spd;
        i->tl_pos = b;
        for (u32 m = 0; m < tl->n; m++) {
            float s = g_mom[tl->m0 + m].step;
            if ((i->tl_spd > 0 && s >= a && s < b) || (i->tl_spd < 0 && s <= a && s > b)) {
                vm_run(g_mom[tl->m0 + m].code, i, i, 0, 0);
                if (!live(i) || i->tl != t) break;
            }
        }
        if (live(i) && i->tl == t && tl->n && i->tl_loop && i->tl_pos > g_mom[tl->m0 + tl->n - 1].step) i->tl_pos = 0;
    }
}
static void alarms(void)
{
    for (int k = 0; k < g_ninst; k++) {
        Inst *i = g_inst[k];
        for (int n = 0; n < 12 && live(i); n++)
            if (i->alarm[n] > 0 && --i->alarm[n] == 0) { i->alarm[n] = -1; inst_event(i, 2, n, 0); }
    }
}
static void motion(void)
{
    for (int k = 0; k < g_ninst; k++) {
        Inst *i = g_inst[k];
        if (!live(i)) continue;
        if (i->fric != 0 && i->spd != 0) {
            float s = i->spd > 0 ? i->spd - i->fric : i->spd + i->fric;
            if ((i->spd > 0) != (s > 0)) s = 0;
            i->spd = s;
            inst_set_hv(i);
        }
        if (i->grav != 0) {
            i->hsp += i->grav * cosf(i->gravdir / DEG); i->vsp -= i->grav * sinf(i->gravdir / DEG);
            inst_set_ds(i);
        }
        if (i->path >= 0) path_step(i);
        i->x += i->hsp; i->y += i->vsp;
    }
}
static void collide(void)
{
    for (int k = 0; k < g_ninst; k++) {
        Inst *i = g_inst[k];
        if (!live(i)) continue;
        int obj = i->obj;
        const DEvent *e = g_ev + g_obj[obj].ev0;
        for (int n = g_obj[obj].nev, q = 0; q < n; q++) {
            if (e[q].key >> 16 != 4) continue;
            int target = e[q].key & 0xffff;
            if (!inst_count(target)) continue;
            for (int m = 0; m < g_ninst && live(i) && i->obj == obj; m++) {
                Inst *o = g_inst[m];
                if (o == i || !inst_match(o, target) || !inst_hit(i, o)) continue;
                int solid = i->solid || o->solid;
                if (solid) { i->x = i->xprev; i->y = i->yprev; o->x = o->xprev; o->y = o->yprev; }
                vm_run(e[q].code, i, o, 0, 0);
                if (solid && live(i) && live(o)) {
                    i->x += i->hsp; i->y += i->vsp; o->x += o->hsp; o->y += o->vsp;
                    if (inst_hit(i, o)) { i->x = i->xprev; i->y = i->yprev; o->x = o->xprev; o->y = o->yprev; }
                }
            }
        }
    }
}
void room_step(void)
{
    animate();
    all_event(3, 1);
    timelines();
    alarms();
    if (g_frame == 5) {                                  /* the console pad is always there */
        Arr *a = arr_new(4);
        a->v[0] = vstr("event_type"); a->v[1] = vstr("gamepad discovered"); a->v[2] = vstr("pad_index"); a->v[3] = vnum(0);
        g_async.t = T_ARR; g_async.u.a = a;
        all_event(7, 75);
        g_async = vundef();
    }
    all_event(3, 0);
    motion();
    if (g_newroom < 0) collide();      /* leaving: what a step moved for the next room must not meet this room's exits */
    all_event(3, 2);
    sweep();
    gc_step();
    g_frame++;
}

/* ------------------------------------------------------------------ drawing order */
typedef struct { int depth; u32 seq; Inst *i; RLayer *l; const DAsset *a; } Item;
static Item *items; static int capitem;
static int by_depth(const void *a, const void *b)
{
    const Item *x = a, *y = b;
    if (x->depth != y->depth) return x->depth > y->depth ? -1 : 1;
    return x->seq < y->seq ? -1 : x->seq > y->seq;
}
static RLayer *layer_byid(int id)
{
    for (int k = 0; k < 64; k++) if (g_layer[k].used && g_layer[k].id == id) return &g_layer[k];
    return 0;
}
static void draw_all(void)
{
    int n = 0;
    if (capitem < g_ninst + 64 + n_asset) {
        capitem = g_ninst * 2 + 128 + n_asset;
        items = realloc(items, capitem * sizeof *items);
        if (!items) plat_fatal("out of memory (draw list)");
    }
    for (int k = 0; k < 64; k++) {
        RLayer *l = &g_layer[k];
        if (!l->used || !l->visible) continue;
        if (l->type == 1 && l->bgvis) items[n++] = (Item){l->depth, l->dseq, 0, l, 0};
        if (l->type == 3)
            for (int a = 0; a < n_asset; a++) if (g_rasset[a].layer == l->data) items[n++] = (Item){l->depth, l->dseq, 0, l, &g_rasset[a]};
    }
    for (int k = 0; k < g_ninst; k++) {
        Inst *i = g_inst[k];
        if (!live(i) || !i->visible) continue;
        if (i->layer >= 0) { RLayer *l = layer_byid(i->layer); if (l && !l->visible) continue; }
        if (i->sprite < 0 && !has_event(i, 8u << 16)) continue;
        items[n++] = (Item){i->depth, i->dseq, i, 0, 0};
    }
    qsort(items, n, sizeof *items, by_depth);
    for (int k = 0; k < n; k++) {
        Item *t = &items[k];
        if (t->a) draw_sprite(t->a->sprite, t->a->frame + g_frame * (t->a->atype ? t->a->aspeed : t->a->aspeed / g_speed), t->a->x, t->a->y, t->a->sx, t->a->sy, t->a->rot, t->a->color & 0xffffff, (t->a->color >> 24) / 255.f);
        else if (t->l) draw_bg(t->l);
        else if (live(t->i)) {
            Inst *i = t->i;
            if (!inst_event(i, 8, 0, 0)) draw_sprite(i->sprite, i->iidx, i->x, i->y, i->xs, i->ys, i->ang, i->blend, i->alpha);
        }
    }
}
void room_draw(void)
{
    draw_frame_begin();
    if (g_views) {
        for (int v = 0; v < 8; v++) {
            if (!g_vp[v].visible || g_vp[v].camera < 0) continue;
            Camera *c = &g_cam[g_vp[v].camera & 63];
            draw_view(c->x, c->y, c->w, c->h, g_vp[v].px, g_vp[v].py, g_vp[v].pw, g_vp[v].ph, v == 0 && g_vp[1].visible);
            draw_all();
        }
    } else {
        draw_view(0, 0, g_rs.w, g_rs.h, (1920 - g_rs.w) / 2.f, (1080 - g_rs.h) / 2.f, g_rs.w, g_rs.h, 0);
        draw_all();
    }
    d_shader = -1;
    draw_frame_end();
    sweep();
}

/* ------------------------------------------------------------------ rooms */
RLayer *layer_find(Val v)
{
    if (v.t == T_STR) {
        for (int k = 0; k < 64; k++) if (g_layer[k].used && !strcmp(g_layer[k].name, v.u.s->s)) return &g_layer[k];
        return 0;
    }
    return layer_byid(vi(v));
}
static const char *intern(const char *s)          /* layer names repeat; each is kept once */
{
    static const char *tab[64]; static int n;
    for (int k = 0; k < n; k++) if (!strcmp(tab[k], s)) return tab[k];
    const char *d = strdup(s);
    if (n < 64) tab[n++] = d;
    return d;
}
RLayer *layer_new(int depth, const char *name)
{
    for (int k = 0; k < 64; k++) {
        RLayer *l = &g_layer[k];
        if (l->used) continue;
        memset(l, 0, sizeof *l);
        l->used = 1; l->id = nextlayer++; l->type = 2; l->depth = depth; l->dseq = ++g_dseq; l->visible = 1;
        l->name = name ? intern(name) : "";
        l->sprite = -1; l->color = 0xffffff; l->alpha = l->xs = l->ys = 1; l->eid = l->id + 1000000;
        return l;
    }
    static int told;
    if (!told++) { plat_log("too many layers\n"); for (int k = 0; k < 64; k++) plat_log(" %d %s depth %d type %d spr %d vis %d\n", g_layer[k].id, g_layer[k].name, g_layer[k].depth, g_layer[k].type, g_layer[k].sprite, g_layer[k].visible); }
    return &g_layer[63];
}
static int is_persist(int r) { return persist[r] ? persist[r] == 2 : (int)g_rooms[r].persistent; }
void room_setpersist(int r, int on)
{
    if (r < 0 || r >= n_room) return;
    persist[r] = on ? 2 : 1;
    if (r == g_room) g_rs.persistent = on;
}
void room_gcsaved(void (*fn)(Val))
{
    for (int r = 0; r < n_room; r++) if (saved && saved[r])
        for (int i = 0; i < saved[r]->n; i++) { VarTab *t = &saved[r]->inst[i]->vars; for (int k = 0; k < t->cap; k++) if (t->key[k]) fn(t->val[k]); }
}
static void drop_saved(int r)
{
    if (!saved[r]) return;
    for (int i = 0; i < saved[r]->n; i++) { free(saved[r]->inst[i]->vars.val); free(saved[r]->inst[i]); }
    free(saved[r]->inst); free(saved[r]); saved[r] = 0;
}
static void leave(int keep)
{
    Saved *s = 0;
    if (keep) {
        s = calloc(1, sizeof *s);
        s->inst = malloc((g_ninst + 1) * sizeof *s->inst);
        s->rs = g_rs;
        memcpy(s->layer, g_layer, sizeof g_layer);
        memcpy(s->vp, g_vp, sizeof g_vp); memcpy(s->cam, g_cam, sizeof g_cam); s->ncam = g_ncam; s->views = g_views;
        drop_saved(g_room);
        saved[g_room] = s;
    }
    int n = 0;
    for (int k = 0; k < g_ninst; k++) {
        Inst *i = g_inst[k];
        if (!i->dead && i->persistent && !g_restart) { g_inst[n++] = i; i->layer = -1; continue; }
        if (!i->dead && i->active) count(i, -1);
        if (s && !i->dead) { hash_del(i); s->inst[s->n++] = i; } else inst_free(i);
    }
    g_ninst = n;
}
static void enter(int r)
{
    const DRoom *d = &g_rooms[r];
    g_room = r;
    g_views = d->flags & 1;
    for (int v = 0; v < 8; v++) {
        const DView *w = &g_rview[d->view0 + v];
        if (v < (int)d->nview) {
            g_vp[v] = (ViewPort){w->enabled, v, w->px, w->py, w->pw, w->ph};
            g_cam[v] = (Camera){w->vx, w->vy, w->vw, w->vh};
        } else g_vp[v] = (ViewPort){0, -1, 0, 0, d->w, d->h};
    }
    g_ncam = 8;
    if (saved[r]) {
        Saved *s = saved[r];
        g_rs = s->rs;
        memcpy(g_layer, s->layer, sizeof g_layer);
        for (int k = 0; k < s->n; k++) { list_add(s->inst[k]); hash_add(s->inst[k]); if (s->inst[k]->active) count(s->inst[k], 1); }
        memcpy(g_vp, s->vp, sizeof g_vp); memcpy(g_cam, s->cam, sizeof g_cam); g_ncam = s->ncam; g_views = s->views;
        free(s->inst); free(s); saved[r] = 0;
        return;
    }
    g_rs.w = d->w; g_rs.h = d->h; g_rs.color = d->color; g_rs.persistent = is_persist(r);
    memset(g_layer, 0, sizeof g_layer);
    /* listed front to back; same-depth ties draw the later one first */
    for (int k = (int)d->nlayer - 1; k >= 0; k--) {
        const DLayer *q = &g_rlayer[d->layer0 + k];
        if (k >= 64) continue;
        RLayer *l = &g_layer[k];
        l->used = 1; l->id = q->id; l->type = q->type; l->depth = q->depth; l->dseq = ++g_dseq; l->name = g_names + q->name;
        l->x = q->x; l->y = q->y; l->hs = q->hs; l->vs = q->vs; l->visible = q->visible; l->htile = q->htile; l->vtile = q->vtile;
        l->stretch = q->stretch; l->sprite = q->sprite; l->color = q->color & 0xffffff; l->alpha = (q->color >> 24) / 255.f;
        l->frame = q->frame; l->aspeed = q->aspeed; l->atype = q->atype; l->xs = l->ys = 1; l->eid = l->id + 1000000;
        l->bgvis = q->type == 1 && q->bgvisible; l->data = d->layer0 + k;
    }
    Inst **made = malloc((d->ninst + 1) * sizeof *made);
    u16 *row = malloc((d->ninst + 1) * sizeof *row);
    int nm = 0;
    for (u32 k = 0; k < d->ninst; k++) {
        const DInst *q = &g_rinst[d->inst0 + k];
        if (q->obj < 0) continue;
        int dup = 0;
        for (Inst *i = hashtab[q->id & 1023]; i; i = i->hnext) if (i->id == q->id) dup = 1;
        if (dup) continue;                                /* a persistent instance came back to its first room */
        Inst *i = inst_new(q->x, q->y, q->depth, q->obj, q->id);
        i->xs = q->sx; i->ys = q->sy; i->ang = q->rot; i->blend = q->color & 0xffffff; i->alpha = (q->color >> 24) / 255.f;
        i->ispd = q->ispeed; i->iidx = q->iindex;
        for (u32 l = 0; l < d->nlayer && l < 64; l++) if (g_layer[l].type == 2 && g_layer[l].depth == q->depth) { i->layer = g_layer[l].id; break; }
        made[nm] = i;
        row[nm++] = k;
    }
    for (int k = 0; k < nm; k++) {
        Inst *i = made[k];
        const DInst *q = &g_rinst[d->inst0 + row[k]];
        if (i->dead) continue;
        if (q->precc >= 0) vm_run(q->precc, i, i, 0, 0);
        inst_event(i, 0, 0, 0);
        if (q->cc >= 0) vm_run(q->cc, i, i, 0, 0);
    }
    free(made); free(row);
    if (d->cc >= 0) vm_run(d->cc, g_globalinst, g_globalinst, 0, 0);
}
void room_change(void)
{
    int to = g_newroom;
    if (to < 0) return;
    if (to >= n_room) { plat_log("room_goto(%d) is not a room\n", to); g_newroom = -1; return; }
    if (g_room >= 0) leave(g_rs.persistent && !g_restart);
    if (g_restart) for (int r = 0; r < n_room; r++) drop_saved(r);
    g_restart = 0;
    g_newroom = -1;
    plat_log("room %d %s (frame %d, %d kept)\n", to, g_names + g_rooms[to].name, g_frame, g_ninst);
    enter(to);
    sweep();
    gc_step();
}
void room_boot(void)
{
    objcount = calloc(n_obj, sizeof *objcount);
    saved = calloc(n_room, sizeof *saved);
    persist = calloc(n_room, 1);
    g_globalinst = calloc(1, sizeof *g_globalinst);
    g_globalinst->id = -5; g_globalinst->obj = 0; g_globalinst->active = 1; g_globalinst->sprite = g_globalinst->mask = -1;
    g_async = vundef();
    for (int i = 0; i < n_globinit; i++) vm_run(g_globinit[i], g_globalinst, g_globalinst, 0, 0);
    g_newroom = g_order[0];
}
