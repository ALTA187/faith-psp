/* Built-in variables and the GML functions this game uses. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "gm.h"

#define DEG 57.29577951f
#define F(n) static Val n(Inst *self, Inst *other, int argc, const Val *a)
#define UN (void)self; (void)other; (void)argc; (void)a
#define N(i) (i < argc ? vf(a[i]) : 0.f)
#define I(i) (i < argc ? vi(a[i]) : 0)
#define S(i) (i < argc ? vs(a[i]) : "")
#define ZERO return vnum(0)
#define APPSURF 1
#define FNBASE 0

u32 g_btn, g_btnprev; float g_lx, g_ly;
static float deadzone = .15f;

/* ------------------------------------------------------------------ built-in variables */
Val bi_get(Inst *i, int id, int x)
{
    int t[6];
    const DSprite *s = i->sprite >= 0 && i->sprite < n_spr ? &g_spr[i->sprite] : 0;
    switch (id) {
    case BI_x: return vnum(i->x);
    case BI_y: return vnum(i->y);
    case BI_xprevious: return vnum(i->xprev);
    case BI_yprevious: return vnum(i->yprev);
    case BI_xstart: return vnum(i->xstart);
    case BI_ystart: return vnum(i->ystart);
    case BI_hspeed: return vnum(i->hsp);
    case BI_vspeed: return vnum(i->vsp);
    case BI_direction: return vnum(i->dir);
    case BI_speed: return vnum(i->spd);
    case BI_friction: return vnum(i->fric);
    case BI_gravity: return vnum(i->grav);
    case BI_gravity_direction: return vnum(i->gravdir);
    case BI_depth: return vnum(i->depth);
    case BI_sprite_index: return vnum(i->sprite);
    case BI_image_index: return vnum(i->iidx);
    case BI_image_speed: return vnum(i->ispd);
    case BI_image_xscale: return vnum(i->xs);
    case BI_image_yscale: return vnum(i->ys);
    case BI_image_angle: return vnum(i->ang);
    case BI_image_alpha: return vnum(i->alpha);
    case BI_image_blend: return vnum(i->blend);
    case BI_image_number: return vnum(s ? s->nframes : 0);
    case BI_sprite_width: return vnum(s ? s->w * i->xs : 0);
    case BI_sprite_height: return vnum(s ? s->h * i->ys : 0);
    case BI_mask_index: return vnum(i->mask);
    case BI_visible: return vnum(i->visible);
    case BI_solid: return vnum(i->solid);
    case BI_persistent: return vnum(i->persistent);
    case BI_id: return vnum(i->id);
    case BI_object_index: return vnum(i->obj);
    case BI_alarm: return vnum(x >= 0 && x < 12 ? i->alarm[x] : -1);
    case BI_bbox_left: inst_bbox(i); return vnum(i->bl);
    case BI_bbox_right: inst_bbox(i); return vnum(i->br);
    case BI_bbox_top: inst_bbox(i); return vnum(i->bt);
    case BI_bbox_bottom: inst_bbox(i); return vnum(i->bb);
    case BI_path_index: return vnum(i->path);
    case BI_path_position: return vnum(i->path_pos);
    case BI_path_positionprevious: return vnum(i->path_pprev);
    case BI_path_speed: return vnum(i->path_spd);
    case BI_path_scale: return vnum(i->path_scale);
    case BI_path_orientation: return vnum(i->path_ori);
    case BI_path_endaction: return vnum(i->path_end);
    case BI_timeline_index: return vnum(i->tl);
    case BI_timeline_position: return vnum(i->tl_pos);
    case BI_timeline_speed: return vnum(i->tl_spd);
    case BI_timeline_running: return vnum(i->tl_run);
    case BI_timeline_loop: return vnum(i->tl_loop);
    case BI_room: return vnum(g_room);
    case BI_room_speed: return vnum(g_speed);
    case BI_room_width: return vnum(g_rs.w);
    case BI_room_height: return vnum(g_rs.h);
    case BI_room_persistent: return vnum(g_rs.persistent);
    case BI_instance_count: return vnum(inst_count(-3));
    case BI_os_type: return vnum(0);                       /* os_windows */
    case BI_application_surface: return vnum(APPSURF);
    case BI_async_load: return g_async;
    case BI_view_enabled: return vnum(g_views);
    case BI_view_visible: return vnum(g_vp[x & 7].visible);
    case BI_view_camera: return vnum(g_vp[x & 7].camera);
    case BI_view_xport: return vnum(g_vp[x & 7].px);
    case BI_view_yport: return vnum(g_vp[x & 7].py);
    case BI_view_wport: return vnum(g_vp[x & 7].pw);
    case BI_view_hport: return vnum(g_vp[x & 7].ph);
    case BI_current_year: case BI_current_month: case BI_current_day:
    case BI_current_hour: case BI_current_minute: case BI_current_second:
        plat_time(t); return vnum(t[id - BI_current_year]);
    case BI_current_time: return vnum(plat_ms());
    case BI_fps: return vnum(g_speed);
    }
    return vundef();
}
void bi_set(Inst *i, int id, int x, Val v)
{
    float f = vf(v);
    switch (id) {
    case BI_x: i->x = f; break;
    case BI_y: i->y = f; break;
    case BI_xprevious: i->xprev = f; break;
    case BI_yprevious: i->yprev = f; break;
    case BI_xstart: i->xstart = f; break;
    case BI_ystart: i->ystart = f; break;
    case BI_hspeed: i->hsp = f; inst_set_ds(i); break;
    case BI_vspeed: i->vsp = f; inst_set_ds(i); break;
    case BI_direction: f = fmodf(f, 360); i->dir = f < 0 ? f + 360 : f; inst_set_hv(i); break;
    case BI_speed: i->spd = f; inst_set_hv(i); break;
    case BI_friction: i->fric = f; break;
    case BI_gravity: i->grav = f; break;
    case BI_gravity_direction: i->gravdir = f; break;
    case BI_depth: { int d = f2i(f); if (d != i->depth) { i->depth = d; i->dseq = ++g_dseq; i->layer = -1; } break; }
    case BI_sprite_index: i->sprite = f2i(f); break;
    case BI_image_index: i->iidx = f; break;
    case BI_image_speed: i->ispd = f; break;
    case BI_image_xscale: i->xs = f; break;
    case BI_image_yscale: i->ys = f; break;
    case BI_image_angle: i->ang = f; break;
    case BI_image_alpha: i->alpha = f; break;
    case BI_image_blend: i->blend = (u32)f2i(f) & 0xffffff; break;
    case BI_mask_index: i->mask = f2i(f); break;
    case BI_visible: i->visible = f > .5f; break;
    case BI_solid: i->solid = f > .5f; break;
    case BI_persistent: i->persistent = f > .5f; break;
    case BI_alarm: if (x >= 0 && x < 12) i->alarm[x] = f2i(f); break;
    case BI_path_position: i->path_pos = f; break;
    case BI_path_speed: i->path_spd = f; break;
    case BI_path_scale: i->path_scale = f; break;
    case BI_path_orientation: i->path_ori = f; break;
    case BI_path_endaction: i->path_end = f2i(f); break;
    case BI_timeline_index: i->tl = f2i(f); break;
    case BI_timeline_position: i->tl_pos = f; break;
    case BI_timeline_speed: i->tl_spd = f; break;
    case BI_timeline_running: i->tl_run = f > .5f; break;
    case BI_timeline_loop: i->tl_loop = f > .5f; break;
    case BI_room: g_newroom = f2i(f); break;
    case BI_room_speed: g_speed = f < 1 ? 1 : f; break;
    case BI_room_width: g_rs.w = f2i(f); break;
    case BI_room_height: g_rs.h = f2i(f); break;
    case BI_room_persistent: g_rs.persistent = f > .5f; break;
    case BI_view_enabled: g_views = f > .5f; break;
    case BI_view_visible: g_vp[x & 7].visible = f > .5f; break;
    case BI_view_camera: g_vp[x & 7].camera = f2i(f); break;
    case BI_view_xport: g_vp[x & 7].px = f2i(f); break;
    case BI_view_yport: g_vp[x & 7].py = f2i(f); break;
    case BI_view_wport: g_vp[x & 7].pw = f2i(f); break;
    case BI_view_hport: g_vp[x & 7].ph = f2i(f); break;
    default: { static int n; if (n++ < 20) plat_log("write to built-in %d ignored\n", id); }
    }
}

/* ------------------------------------------------------------------ helpers */
static int spec_of(Val v, Inst *self, Inst *other)
{
    int s = vi(v);
    if (s == -1) return self->id;
    if (s == -2) return other ? other->id : -4;
    return s;
}
static u32 rng = 2463534242u;
static u32 rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static float rndf(void) { return (rnd() >> 8) / 16777216.f; }
static int rndi(int n) { return n < 0 ? -(int)(rnd() % ((u32)-n + 1)) : (int)(rnd() % ((u32)n + 1)); }
static float round_even(float v) { return rintf(v); }
static Val VB(int b) { return vnum(b ? 1 : 0); }
static Val VI(Inst *i) { return vnum(i ? i->id : -4); }

/* ------------------------------------------------------------------ maths */
F(f_abs) { UN; return vnum(fabsf(N(0))); }
F(f_floor) { UN; return vnum(floorf(N(0))); }
F(f_round) { UN; return vnum(round_even(N(0))); }
F(f_sqrt) { UN; return vnum(N(0) > 0 ? sqrtf(N(0)) : 0); }
F(f_sign) { UN; return vnum(N(0) > 0 ? 1 : N(0) < 0 ? -1 : 0); }
F(f_sin) { UN; return vnum(sinf(N(0))); }
F(f_cos) { UN; return vnum(cosf(N(0))); }
F(f_power) { UN; return vnum(powf(N(0), N(1))); }
F(f_clamp) { UN; float v = N(0); return vnum(v < N(1) ? N(1) : v > N(2) ? N(2) : v); }
F(f_lerp) { UN; return vnum(N(0) + (N(1) - N(0)) * N(2)); }
F(f_max) { UN; float m = N(0); for (int k = 1; k < argc; k++) if (N(k) > m) m = N(k); return vnum(m); }
F(f_min) { UN; float m = N(0); for (int k = 1; k < argc; k++) if (N(k) < m) m = N(k); return vnum(m); }
F(f_ldx) { UN; return vnum(N(0) * cosf(N(1) / DEG)); }
F(f_ldy) { UN; return vnum(-N(0) * sinf(N(1) / DEG)); }
static float pdir(float x1, float y1, float x2, float y2) { float d = atan2f(y1 - y2, x2 - x1) * DEG; return d < 0 ? d + 360 : d; }
F(f_pdir) { UN; return vnum(pdir(N(0), N(1), N(2), N(3))); }
F(f_pdist) { UN; float x = N(2) - N(0), y = N(3) - N(1); return vnum(sqrtf(x * x + y * y)); }
F(f_choose) { UN; return argc ? a[rnd() % argc] : vundef(); }
F(f_irandom) { UN; return vnum(rndi(I(0))); }
F(f_irange) { UN; int x = I(0), y = I(1), t; if (x > y) { t = x; x = y; y = t; } return vnum((float)(x + rndi(y - x))); }
F(f_rrange) { UN; return vnum(N(0) + (N(1) - N(0)) * rndf()); }
F(f_randomize) { UN; rng ^= plat_us() * 2654435761u; if (!rng) rng = 1; ZERO; }
F(f_real) { UN; return vnum(N(0)); }
F(f_rgb) { UN; return vnum((float)((I(0) & 255) | (I(1) & 255) << 8 | (I(2) & 255) << 16)); }
F(f_hsv)
{
    UN;
    float h = N(0) / 255 * 6, s = N(1) / 255, v = N(2), r, g, b;
    int k = (int)h; float q = h - k, p = v * (1 - s), t = v * (1 - s * (1 - q)); q = v * (1 - s * q);
    switch (k % 6) { case 0: r = v; g = t; b = p; break; case 1: r = q; g = v; b = p; break; case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break; case 4: r = t; g = p; b = v; break; default: r = v; g = p; b = q; }
    return vnum((float)((int)(r + .5f) | (int)(g + .5f) << 8 | (int)(b + .5f) << 16));
}

/* ------------------------------------------------------------------ strings, arrays, maps */
F(f_string) { UN; return argc && a[0].t == T_STR ? a[0] : vstr(S(0)); }
F(f_length) { UN; const char *s = S(0); int n = 0; for (; *s; s++) n += (*s & 0xc0) != 0x80; return vnum(n); }
static const char *at(const char *s, int n) { while (n > 0 && *s) { s++; while ((*s & 0xc0) == 0x80) s++; n--; } return s; }
F(f_charat) { UN; int k = I(1); const char *s = at(S(0), k < 1 ? 0 : k - 1), *e = at(s, 1); return vstrn(s, e - s); }
F(f_copy) { UN; int k = I(1); const char *s = at(S(0), k < 1 ? 0 : k - 1), *e = at(s, I(2)); return vstrn(s, e - s); }
F(f_pos) { UN; const char *s = S(1), *p = strstr(s, S(0)); int n = 1; if (!p || !*S(0)) ZERO; for (; s < p; s++) n += (*s & 0xc0) != 0x80; return vnum(n); }
F(f_concat)
{
    UN;
    char *b = 0; int n = 0;
    for (int k = 0; k < argc; k++) { const char *s = S(k); int l = strlen(s); b = realloc(b, n + l + 1); memcpy(b + n, s, l + 1); n += l; }
    Val v = vstrn(b ? b : "", n);
    free(b);
    return v;
}
F(f_format) { UN; char b[64]; snprintf(b, sizeof b, "%*.*f", I(1) > 40 ? 40 : I(1), I(2) > 8 ? 8 : I(2), (double)N(0)); return vstr(b); }
F(f_hash)
{
    UN;
    const char *s = S(0);
    if (!strchr(s, '#')) return argc && a[0].t == T_STR ? a[0] : vstr(s);
    Val v = vstr(s);
    char *d = (char *)v.u.s->s, *o = d;
    for (const char *p = d; *p; p++) {
        if (*p == '\\' && p[1] == '#') { *o++ = '#'; p++; }
        else *o++ = *p == '#' ? '\n' : *p;
    }
    *o = 0; v.u.s->len = o - d;
    return v;
}
F(f_newarr) { UN; Arr *r = arr_new(argc); for (int k = 0; k < argc; k++) r->v[k] = a[k]; Val v; v.t = T_ARR; v.u.a = r; return v; }
F(f_arrlen) { UN; return vnum(argc && a[0].t == T_ARR ? a[0].u.a->n : 0); }
F(f_mapfind)
{
    UN;
    if (argc && a[0].t == T_ARR) for (int k = 0; k + 1 < a[0].u.a->n; k += 2) if (cmp_vals(a[0].u.a->v[k], a[1]) == 0) return a[0].u.a->v[k + 1];
    return vundef();
}
F(f_method) { UN; return argc > 1 ? a[1] : vundef(); }
F(f_this) { UN; return vnum(self->id); }
F(f_other) { UN; return vnum(other ? other->id : -4); }
F(f_script) { UN; return argc && a[0].t == T_FN ? vm_run(a[0].u.i, self, other, argc - 1, a + 1) : vundef(); }
F(f_gexists) { UN; extern int global_exists(const char *); return VB(global_exists(S(0))); }
F(f_debug) { UN; plat_log("GML: %s\n", S(0)); ZERO; }
F(f_zero) { UN; ZERO; }
F(f_one) { UN; return vnum(1); }

/* ------------------------------------------------------------------ files */
#define NFILE 16
/* The game opens its text tables again for every string it shows: keep recent files, and answers to file_exists, in memory. */
typedef struct { char name[48]; char *b; int n, refs; u32 use; } Held;
static Held held[10]; static u32 heldtick;
static struct { char name[48]; u8 known, there; } seen[48];
static Held *hold(const char *name)
{
    int o = -1, n;
    for (int k = 0; k < 10; k++) {
        if (held[k].b && !strcmp(held[k].name, name)) { held[k].refs++; held[k].use = ++heldtick; return &held[k]; }
        if (!held[k].refs && (o < 0 || held[k].use < held[o].use)) o = k;
    }
    if (o < 0 || strlen(name) > 47) return 0;
    char *b = plat_loadtext(name, &n);
    if (!b) return 0;
    free(held[o].b);
    strcpy(held[o].name, name); held[o].b = b; held[o].n = n; held[o].refs = 1; held[o].use = ++heldtick;
    return &held[o];
}
static void forget(const char *name)
{
    for (int k = 0; k < 10; k++) if (held[k].b && !strcmp(held[k].name, name)) { held[k].name[0] = 0; held[k].use = 0; }
    for (int k = 0; k < 48; k++) if (!strcmp(seen[k].name, name)) seen[k].known = 0;
}
static int exists_(const char *name)
{
    static int next;
    int k;
    for (k = 0; k < 48; k++) if (seen[k].known && !strcmp(seen[k].name, name)) return seen[k].there;
    int e = plat_exists(name);
    if (strlen(name) > 47) return e;
    k = next++ % 48;
    strcpy(seen[k].name, name); seen[k].known = 1; seen[k].there = e;
    return e;
}
static struct { int used, write, len, pos, cap; char *b; char name[48]; Held *h; } fl[NFILE];
static int fopen_(const char *name, int write)
{
    int k, n = 0;
    char *b = 0;
    Held *h = 0;
    for (k = 1; k < NFILE; k++) if (!fl[k].used) break;
    if (k == NFILE) { plat_log("too many open files\n"); return -1; }
    if (!write && !(h = hold(name))) { plat_log("cannot open %s\n", name); return -1; }
    if (h) { b = h->b; n = h->n; }
    fl[k].h = h;
    fl[k].used = 1; fl[k].write = write; fl[k].b = b; fl[k].len = n; fl[k].pos = 0; fl[k].cap = n;
    if (!write && n >= 3 && !memcmp(b, "\xef\xbb\xbf", 3)) fl[k].pos = 3;
    snprintf(fl[k].name, sizeof fl[k].name, "%s", name);
    return k;
}
static int fok(int k, int write) { return k > 0 && k < NFILE && fl[k].used && fl[k].write == write; }
F(f_ropen) { UN; return vnum(fopen_(S(0), 0)); }
F(f_wopen) { UN; return vnum(fopen_(S(0), 1)); }
static void fput(int k, const char *s, int n)
{
    if (!fok(k, 1)) return;
    if (fl[k].len + n + 1 > fl[k].cap) { fl[k].cap = (fl[k].len + n) * 2 + 256; fl[k].b = realloc(fl[k].b, fl[k].cap); if (!fl[k].b) plat_fatal("out of memory (file)"); }
    memcpy(fl[k].b + fl[k].len, s, n); fl[k].len += n;
}
F(f_fclose)
{
    UN;
    int k = I(0);
    if (k <= 0 || k >= NFILE || !fl[k].used) ZERO;
    if (fl[k].write) {
        if (!plat_savetext(fl[k].name, fl[k].b ? fl[k].b : "", fl[k].len)) plat_log("cannot save %s\n", fl[k].name);
        forget(fl[k].name);
        free(fl[k].b);
    } else fl[k].h->refs--; fl[k].b = 0; fl[k].used = 0;
    ZERO;
}
F(f_wreal) { UN; char b[48]; float v = N(1); if (v == floorf(v) && fabsf(v) < 1e9f) snprintf(b, 48, "%d", (int)v); else snprintf(b, 48, "%.6f", (double)v); fput(I(0), b, strlen(b)); ZERO; }
F(f_wstr) { UN; const char *s = S(1); fput(I(0), s, strlen(s)); ZERO; }
F(f_wln) { UN; fput(I(0), "\r\n", 2); ZERO; }
F(f_rln)
{
    UN;
    int k = I(0);
    if (!fok(k, 0)) return vstr("");
    int p = fl[k].pos;
    while (fl[k].pos < fl[k].len && fl[k].b[fl[k].pos] != '\n') fl[k].pos++;
    if (fl[k].pos < fl[k].len) fl[k].pos++;
    return vstrn(fl[k].b + p, fl[k].pos - p);
}
F(f_rstr)
{
    UN;
    int k = I(0);
    if (!fok(k, 0)) return vstr("");
    int p = fl[k].pos;
    while (fl[k].pos < fl[k].len && fl[k].b[fl[k].pos] != '\n' && fl[k].b[fl[k].pos] != '\r') fl[k].pos++;
    return vstrn(fl[k].b + p, fl[k].pos - p);
}
F(f_rreal)
{
    UN;
    int k = I(0);
    if (!fok(k, 0)) ZERO;
    char b[40]; int n = 0;
    while (fl[k].pos < fl[k].len && strchr(" \t\r\n", fl[k].b[fl[k].pos])) fl[k].pos++;
    while (fl[k].pos < fl[k].len && n < 39 && strchr("+-.0123456789eE", fl[k].b[fl[k].pos])) b[n++] = fl[k].b[fl[k].pos++];
    b[n] = 0;
    return vnum(strtof(b, 0));
}
F(f_fexists) { UN; return VB(exists_(S(0))); }
F(f_fdelete) { UN; int r = plat_remove(S(0)); forget(S(0)); return VB(r); }

/* Steam statistics decide some unlocks: keep them in a local file instead */
typedef struct { char k[40]; int v; } Stat;
static Stat *st; static int nst = -1;
static Stat *stat_(const char *n, int make)
{
    if (nst < 0) {
        int len; char *b = plat_loadtext("stats.txt", &len);
        nst = 0; st = calloc(200, sizeof *st);
        for (char *l = b ? strtok(b, "\r\n") : 0; l && nst < 200; l = strtok(0, "\r\n")) if (sscanf(l, "%39s %d", st[nst].k, &st[nst].v) == 2) nst++;
        free(b);
    }
    for (int k = 0; k < nst; k++) if (!strncmp(st[k].k, n, 39)) return &st[k];
    if (!make || nst >= 200) return 0;
    snprintf(st[nst].k, 40, "%s", n);
    st[nst].v = 0;
    return &st[nst++];
}
static void stat_set(const char *n, int v)
{
    Stat *s = stat_(n, 1);
    if (!s || s->v == v) return;
    s->v = v;
    char *b = malloc(nst * 56 + 1); int p = 0;
    for (int k = 0; k < nst; k++) p += sprintf(b + p, "%s %d\r\n", st[k].k, st[k].v);
    plat_savetext("stats.txt", b, p);
    free(b);
}
F(f_getstat) { UN; Stat *s = stat_(S(0), 0); return vnum(s ? s->v : 0); }
F(f_setstat) { UN; stat_set(S(0), I(1)); ZERO; }
F(f_setach) { UN; stat_set(S(0), 1); ZERO; }

/* ------------------------------------------------------------------ instances */
F(f_iexists) { UN; int s = spec_of(a[0], self, other); return VB(inst_count(s) > 0); }
F(f_inumber) { UN; return vnum(inst_count(spec_of(a[0], self, other))); }
F(f_ifind) { UN; int s = I(0), n = I(1); for (int k = 0; k < g_ninst; k++) if (inst_match(g_inst[k], s) && n-- == 0) return VI(g_inst[k]); return vnum(-4); }
F(f_icreate) { UN; return VI(inst_create(N(0), N(1), f2i(N(2)), I(3))); }
F(f_idestroy)
{
    UN;
    if (!argc) { inst_destroy(self, 1); ZERO; }
    int s = spec_of(a[0], self, other), run = argc > 1 ? vb(a[1]) : 1, n = g_ninst;
    if (!inst_count(s)) ZERO;
    for (int k = 0; k < n; k++) if (inst_match(g_inst[k], s)) inst_destroy(g_inst[k], run);
    ZERO;
}
F(f_ichange) { UN; inst_change(self, I(0), vb(a[1])); ZERO; }
F(f_actall) { UN; for (int k = 0; k < g_ninst; k++) inst_setactive(g_inst[k], 1); ZERO; }
F(f_deactall) { UN; for (int k = 0; k < g_ninst; k++) if (!(vb(a[0]) && g_inst[k] == self)) inst_setactive(g_inst[k], 0); ZERO; }
static void setact(int s, int on)
{
    for (int k = 0; k < g_ninst; k++) {
        Inst *i = g_inst[k];
        if (!i->dead && (s == -3 || (s >= 100000 ? i->id == s : s >= 0 && inst_child(i->obj, s)))) inst_setactive(i, on);
    }
}
F(f_actobj) { UN; setact(spec_of(a[0], self, other), 1); ZERO; }
F(f_deactobj) { UN; setact(spec_of(a[0], self, other), 0); ZERO; }
F(f_inearest)
{
    UN;
    Inst *b = 0; float bd = 1e30f; int s = I(2);
    for (int k = 0; k < g_ninst; k++) if (inst_match(g_inst[k], s)) {
        float x = g_inst[k]->x - N(0), y = g_inst[k]->y - N(1), d = x * x + y * y;
        if (d < bd) { bd = d; b = g_inst[k]; }
    }
    return VI(b);
}
F(f_iposition) { UN; return VI(hit_point(N(0), N(1), spec_of(a[2], self, other), 1, 0)); }
F(f_pmeeting) { UN; return VB(hit_at(self, N(0), N(1), spec_of(a[2], self, other), 0) != 0); }
F(f_pempty) { UN; return VB(!hit_at(self, N(0), N(1), argc > 2 ? spec_of(a[2], self, other) : -3, 0)); }
F(f_cpoint) { UN; return VI(hit_point(N(0), N(1), spec_of(a[2], self, other), vb(a[3]), vb(a[4]) ? self : 0)); }
F(f_cline) { UN; return VI(hit_line(N(0), N(1), N(2), N(3), spec_of(a[4], self, other), vb(a[5]), vb(a[6]) ? self : 0)); }
F(f_dobj)
{
    UN;
    float b = 1e7f; int s = spec_of(a[0], self, other);
    if (!inst_count(s)) return vnum(1e7f);
    inst_bbox(self);
    for (int k = 0; k < g_ninst; k++) if (inst_match(g_inst[k], s) && g_inst[k] != self) {
        inst_bbox(g_inst[k]);
        float d = dist_box(self, g_inst[k]);
        if (d < b) b = d;
    }
    return vnum(b);
}
F(f_dpoint)
{
    UN;
    float x = N(0), y = N(1), dx, dy;
    inst_bbox(self);
    dx = x < self->bl ? self->bl - x : x > self->br ? x - self->br : 0;
    dy = y < self->bt ? self->bt - y : y > self->bb ? y - self->bb : 0;
    return vnum(sqrtf(dx * dx + dy * dy));
}
F(f_mtp) { UN; self->dir = pdir(self->x, self->y, N(0), N(1)); self->spd = N(2); inst_set_hv(self); ZERO; }
F(f_mset) { UN; float d = fmodf(N(0), 360); self->dir = d < 0 ? d + 360 : d; self->spd = N(1); inst_set_hv(self); ZERO; }
F(f_alarmset) { UN; if (I(0) >= 0 && I(0) < 12) self->alarm[I(0)] = I(1); ZERO; }

/* potential-field steps */
static float mp_max = 30, mp_rot = 10, mp_ahead = 3; static int mp_spot = 1;
F(f_mpset) { UN; mp_max = N(0); mp_rot = N(1) > 1 ? N(1) : 1; mp_ahead = N(2) > 1 ? N(2) : 1; mp_spot = vb(a[3]); ZERO; }
static float angdiff(float p, float q) { float d = fabsf(fmodf(p - q, 360)); return d > 180 ? 360 - d : d; }
static int try_dir(Inst *i, float dir, float cur, float sp, int s)
{
    float d = angdiff(dir, cur), c, n, x, y;
    if (d > mp_max && !mp_spot) return 0;
    c = cosf(dir / DEG); n = -sinf(dir / DEG);
    x = i->x + c * sp * mp_ahead; y = i->y + n * sp * mp_ahead;
    if (hit_at(i, x, y, s, 0)) return 0;
    if (d > mp_max) { /* turn on the spot */
        float t = fmodf(dir - cur + 540, 360) - 180;
        dir = cur + (t > 0 ? mp_max : -mp_max);
        i->dir = fmodf(dir + 360, 360); inst_set_hv(i);
        return 1;
    }
    x = i->x + c * sp; y = i->y + n * sp;
    if (hit_at(i, x, y, s, 0)) return 0;
    i->dir = fmodf(dir + 360, 360); inst_set_hv(i);
    i->x = x; i->y = y;
    return 1;
}
static int mp_step(Inst *i, float x, float y, float sp, int s)
{
    float dx = x - i->x, dy = y - i->y, d = sqrtf(dx * dx + dy * dy), cur = i->dir, goal;
    if (d == 0) return 1;
    goal = pdir(i->x, i->y, x, y);
    if (d <= sp) {
        if (hit_at(i, x, y, s, 0)) return 0;
        i->dir = goal; inst_set_hv(i); i->x = x; i->y = y;
        return 1;
    }
    for (float r = 0; r < 180; r += mp_rot) {
        if (try_dir(i, goal - r, cur, sp, s)) return 0;
        if (r > 0 && try_dir(i, goal + r, cur, sp, s)) return 0;
    }
    if (mp_spot) { i->dir = fmodf(cur + mp_max, 360); inst_set_hv(i); }
    return 0;
}
F(f_mpstep) { UN; return VB(mp_step(self, N(0), N(1), N(2), spec_of(a[3], self, other))); }
F(f_mppath)
{
    UN;
    int p = I(0), s = spec_of(a[5], self, other), ok = 0; float gx = N(1), gy = N(2), st_ = N(3), fac = N(4) < 1 ? 1 : N(4);
    if (!path_ok(p) || st_ <= 0) ZERO;
    Inst sv = *self;
    float dx = gx - sv.x, dy = gy - sv.y, maxl = sqrtf(dx * dx + dy * dy) * fac, len = 0;
    path_clear(p); path_opts(p, 0, -1); path_add(p, self->x, self->y, 100);
    for (int k = 0; k < 400 && len <= maxl; k++) {
        ok = mp_step(self, gx, gy, st_, s); len += st_;
        path_add(p, self->x, self->y, 100);
        if (ok) break;
    }
    self->x = sv.x; self->y = sv.y; self->dir = sv.dir; self->spd = sv.spd; self->hsp = sv.hsp; self->vsp = sv.vsp;
    return VB(ok);
}

/* ------------------------------------------------------------------ paths */
F(f_padd) { UN; return vnum(path_new()); }
F(f_paddp) { UN; path_add(I(0), N(1), N(2), N(3)); ZERO; }
F(f_pchg) { UN; path_change(I(0), I(1), N(2), N(3), N(4)); ZERO; }
F(f_pclear) { UN; path_clear(I(0)); ZERO; }
F(f_pdel) { UN; if (I(0) >= n_path0) path_free(I(0)); ZERO; }
F(f_pexists) { UN; return VB(path_ok(I(0))); }
F(f_pclosed) { UN; path_opts(I(0), vb(a[1]), -1); ZERO; }
F(f_pprec) { UN; path_opts(I(0), -1, I(1)); ZERO; }
F(f_pstart) { UN; path_begin(self, I(0), N(1), I(2), vb(a[3])); ZERO; }
F(f_pend) { UN; self->path = -1; ZERO; }
F(f_ppx) { UN; const PathPt *p; int n = path_npoints(I(0), &p); return vnum(I(1) >= 0 && I(1) < n ? p[I(1)].x : 0); }
F(f_ppy) { UN; const PathPt *p; int n = path_npoints(I(0), &p); return vnum(I(1) >= 0 && I(1) < n ? p[I(1)].y : 0); }

/* ------------------------------------------------------------------ rooms and game */
F(f_goto) { UN; g_newroom = I(0); ZERO; }
static int neighbour(int r, int d) { for (int k = 0; k < n_order; k++) if ((int)g_order[k] == r) return k + d >= 0 && k + d < n_order ? (int)g_order[k + d] : -1; return -1; }
F(f_gotonext) { UN; g_newroom = neighbour(g_room, 1); ZERO; }
F(f_rnext) { UN; return vnum(neighbour(I(0), 1)); }
F(f_rprev) { UN; return vnum(neighbour(I(0), -1)); }
F(f_rname) { UN; int r = I(0); return vstr(r >= 0 && r < n_room ? g_names + g_rooms[r].name : "<undefined>"); }
F(f_rpers) { UN; room_setpersist(I(0), vb(a[1])); ZERO; }
F(f_restart) { UN; g_restart = 1; g_newroom = g_order[0]; ZERO; }
F(f_end) { UN; g_quit = 1; ZERO; }
F(f_asset)
{
    UN;
    const char *n = S(0);
    for (int k = 0; k < n_room; k++) if (!strcmp(n, g_names + g_rooms[k].name)) return vnum(k);
    for (int k = 0; k < n_obj; k++) if (!strcmp(n, g_names + g_obj[k].name)) return vnum(k);
    for (int k = 0; k < n_spr; k++) if (!strcmp(n, g_names + g_spr[k].name)) return vnum(k);
    for (int k = 0; k < n_snd; k++) if (!strcmp(n, g_names + g_sndname[k])) return vnum(k);
    plat_log("asset_get_index: %s not found\n", n);
    return vnum(-1);
}

/* ------------------------------------------------------------------ window, cameras */
F(f_1920) { UN; return vnum(1920); }
F(f_1080) { UN; return vnum(1080); }
F(f_apppos) { UN; Arr *r = arr_new(4); r->v[2] = vnum(1920); r->v[3] = vnum(1080); Val v; v.t = T_ARR; v.u.a = r; return v; }
F(f_cam)
{
    UN;
    if (g_ncam >= 64) g_ncam = 8;
    g_cam[g_ncam] = (Camera){N(0), N(1), N(2), N(3)};
    return vnum(g_ncam++);
}

/* ------------------------------------------------------------------ input: controller 0 is the PSP pad */
static u32 padbit(int b)
{
    static const u16 m[] = {PB_CROSS, PB_CIRCLE, PB_SQUARE, PB_TRIANGLE, PB_L, PB_R, 0, 0, PB_SELECT, PB_START, 0, 0, PB_UP, PB_DOWN, PB_LEFT, PB_RIGHT};
    b -= 32769;
    return b >= 0 && b < 16 ? m[b] : 0;
}
static int pad0(int argc, const Val *a) { return argc && a[0].t != T_UNDEF && vi(a[0]) == 0; }
F(f_gpcheck) { UN; return VB(pad0(argc, a) && (g_btn & padbit(I(1)))); }
F(f_gppress) { UN; return VB(pad0(argc, a) && (g_btn & ~g_btnprev & padbit(I(1)))); }
F(f_gprel) { UN; return VB(pad0(argc, a) && (~g_btn & g_btnprev & padbit(I(1)))); }
F(f_gpaxis)
{
    UN;
    if (!pad0(argc, a)) ZERO;
    float v = I(1) == 32785 ? g_lx : I(1) == 32786 ? g_ly : 0;
    return vnum(fabsf(v) < deadzone ? 0 : v);
}
F(f_gpconn) { UN; return VB(pad0(argc, a)); }
F(f_gpsetdz) { UN; deadzone = N(1); ZERO; }
F(f_gpdz) { UN; return vnum(deadzone); }
F(f_gpmap) { UN; return vstr("PSP"); }

/* ------------------------------------------------------------------ layers */
#define L(i) RLayer *l = layer_find(a[i]); if (!l) return vnum(-1)
static RLayer *el(Val v) { int e = vi(v); for (int k = 0; k < 64; k++) if (g_layer[k].used && g_layer[k].eid == e) return &g_layer[k]; return 0; }
#define E(i) RLayer *l = el(a[i]); if (!l) return vnum(-1)
F(l_all) { UN; Arr *r = arr_new(0); for (int k = 0; k < 64; k++) if (g_layer[k].used) arr_set(r, r->n, vnum(g_layer[k].id)); Val v; v.t = T_ARR; v.u.a = r; return v; }
F(l_els) { UN; Arr *r = arr_new(0); RLayer *l = layer_find(a[0]); if (l && l->type == 1) arr_set(r, 0, vnum(l->eid)); Val v; v.t = T_ARR; v.u.a = r; return v; }
F(l_eltype) { UN; return vnum(el(a[0]) ? 1 : 0); }
F(l_name) { UN; RLayer *l = layer_find(a[0]); return vstr(l ? l->name : ""); }
F(l_create) { UN; return vnum(layer_new(I(0), argc > 1 ? S(1) : 0)->id); }
F(l_destroy) { UN; L(0); l->used = 0; ZERO; }
F(l_setvis) { UN; L(0); l->visible = vb(a[1]); ZERO; }
F(l_getvis) { UN; L(0); return vnum(l->visible); }
F(l_getdepth) { UN; L(0); return vnum(l->depth); }
F(l_setdepth) { UN; L(0); l->depth = I(1); l->dseq = ++g_dseq; ZERO; }
F(l_getx) { UN; L(0); return vnum(l->x); }
F(l_gety) { UN; L(0); return vnum(l->y); }
F(l_geths) { UN; L(0); return vnum(l->hs); }
F(l_getvs) { UN; L(0); return vnum(l->vs); }
F(l_x) { UN; L(0); l->x = N(1); ZERO; }
F(l_y) { UN; L(0); l->y = N(1); ZERO; }
F(l_hs) { UN; L(0); l->hs = N(1); ZERO; }
F(l_vs) { UN; L(0); l->vs = N(1); ZERO; }
F(b_create) { UN; L(0); l->type = 1; l->bgvis = 1; l->sprite = I(1); return vnum(l->eid); }
F(b_exists) { UN; return VB(el(a[1]) != 0); }
F(b_getid) { UN; L(0); return vnum(l->type == 1 ? l->eid : -1); }
F(b_vis) { UN; E(0); l->bgvis = vb(a[1]); ZERO; }
F(b_spr) { UN; E(0); l->sprite = I(1); ZERO; }
F(b_ht) { UN; E(0); l->htile = vb(a[1]); ZERO; }
F(b_vt) { UN; E(0); l->vtile = vb(a[1]); ZERO; }
F(b_str) { UN; E(0); l->stretch = vb(a[1]); ZERO; }
F(b_xs) { UN; E(0); l->xs = N(1); ZERO; }
F(b_ys) { UN; E(0); l->ys = N(1); ZERO; }
F(b_blend) { UN; E(0); l->color = I(1) & 0xffffff; ZERO; }
F(b_alpha) { UN; E(0); l->alpha = N(1); ZERO; }
F(b_gspr) { UN; E(0); return vnum(l->sprite); }
F(b_gidx) { UN; E(0); return vnum(l->frame); }
F(b_ght) { UN; E(0); return vnum(l->htile); }
F(b_gvt) { UN; E(0); return vnum(l->vtile); }
F(b_gstr) { UN; E(0); return vnum(l->stretch); }
F(b_gxs) { UN; E(0); return vnum(l->xs); }
F(b_gys) { UN; E(0); return vnum(l->ys); }
F(b_gblend) { UN; E(0); return vnum(l->color); }
F(b_galpha) { UN; E(0); return vnum(l->alpha); }

/* ------------------------------------------------------------------ drawing */
F(d_self_) { UN; draw_sprite(self->sprite, self->iidx, self->x, self->y, self->xs, self->ys, self->ang, self->blend, self->alpha); ZERO; }
static float frm(Inst *i, Val v) { float f = vf(v); return f < 0 ? i->iidx : f; }
F(d_spr) { UN; draw_sprite(I(0), frm(self, a[1]), N(2), N(3), 1, 1, 0, 0xffffff, d_alpha); ZERO; }
F(d_sprext) { UN; draw_sprite(I(0), frm(self, a[1]), N(2), N(3), N(4), N(5), N(6), I(7) & 0xffffff, N(8)); ZERO; }
F(d_part) { UN; u32 c = I(10) & 0xffffff, cc[4] = {c, c, c, c}; draw_part(I(0), frm(self, a[1]), N(2), N(3), N(4), N(5), N(6), N(7), N(8), N(9), 0, cc, N(11)); ZERO; }
F(d_gen) { UN; u32 cc[4] = {I(11), I(12), I(14), I(13)}; draw_part(I(0), frm(self, a[1]), N(2), N(3), N(4), N(5), N(6), N(7), N(8), N(9), N(10), cc, N(15)); ZERO; }
F(d_col) { UN; d_color = I(0) & 0xffffff; ZERO; }
F(d_fnt) { UN; d_font = I(0); ZERO; }
F(d_hal) { UN; d_halign = I(0); ZERO; }
F(d_txt) { UN; draw_text(N(0), N(1), S(2), -1, -1, d_color, d_alpha); ZERO; }
F(d_txtext) { UN; draw_text(N(0), N(1), S(2), N(3), N(4), d_color, d_alpha); ZERO; }
F(d_txtcol) { UN; draw_text(N(0), N(1), S(2), -1, -1, I(3) & 0xffffff, N(7)); ZERO; }
F(d_rct) { UN; u32 c[4] = {d_color, d_color, d_color, d_color}; draw_rect(N(0), N(1), N(2), N(3), c, d_alpha, vb(a[4])); ZERO; }
F(d_rctcol) { UN; u32 c[4] = {I(4), I(5), I(7), I(6)}; draw_rect(N(0), N(1), N(2), N(3), c, d_alpha, vb(a[8])); ZERO; }
F(d_lin) { UN; draw_line(N(0), N(1), N(2), N(3), N(4), I(5) & 0xffffff, I(6) & 0xffffff, d_alpha); ZERO; }
F(d_flush) { UN; draw_flush_cache(); ZERO; }
F(d_appen) { UN; d_appdraw = vb(a[0]); ZERO; }
F(d_surf) { UN; draw_appsurface(N(1), 0xffffff); ZERO; }
F(d_surfstr) { UN; draw_appsurface(N(1), I(5) & 0xffffff); ZERO; }
F(d_shset) { UN; d_shader = I(0); ZERO; }
F(d_shreset) { UN; d_shader = -1; ZERO; }
F(s_exists) { UN; return VB(I(0) >= 0 && I(0) < n_spr); }
F(s_w) { UN; return vnum(I(0) >= 0 && I(0) < n_spr ? g_spr[I(0)].w : 0); }
F(s_h) { UN; return vnum(I(0) >= 0 && I(0) < n_spr ? g_spr[I(0)].h : 0); }
F(s_mask)
{
    UN;
    int s = I(0);
    if (s < 0 || s >= n_spr) ZERO;
    if (I(2) == 2) { g_spr[s].ml = I(3); g_spr[s].mt = I(4); g_spr[s].mr = I(5); g_spr[s].mb = I(6); }
    if (I(2) == 1) { g_spr[s].ml = g_spr[s].mt = 0; g_spr[s].mr = g_spr[s].w - 1; g_spr[s].mb = g_spr[s].h - 1; }
    g_spr[s].sep = I(7) == 0 ? 1 : 0;                   /* bboxkind_precise = 0 */
    ZERO;
}

/* ------------------------------------------------------------------ audio */
F(a_play) { UN; return vnum(snd_play(I(0), vb(a[2]))); }
F(a_stop) { UN; if (argc && a[0].t == T_NUM) snd_stop(I(0)); ZERO; }
F(a_stopall) { UN; snd_stopall(); ZERO; }
F(a_pause) { UN; snd_pause(I(0), 1); ZERO; }
F(a_resume) { UN; snd_pause(I(0), 0); ZERO; }
F(a_pauseall) { UN; snd_pause(-1, 1); ZERO; }
F(a_resumeall) { UN; snd_pause(-1, 0); ZERO; }
F(a_playing) { UN; return VB(argc && a[0].t == T_NUM && snd_playing(I(0))); }
F(a_paused) { UN; return VB(snd_paused(I(0))); }
F(a_gain) { UN; snd_gain(I(0), N(1), N(2)); ZERO; }
F(a_ggain) { UN; return vnum(snd_getgain(I(0))); }
F(a_pitch) { UN; snd_pitch(I(0), N(1)); ZERO; }
F(a_gpitch) { UN; return vnum(snd_getpitch(I(0))); }
F(a_len) { UN; return vnum(snd_length(I(0))); }
F(a_master) { UN; snd_master(N(argc > 1 ? 1 : 0)); ZERO; }
F(a_gload) { UN; snd_group(I(0), 1); return vnum(1); }
F(a_gunload) { UN; snd_group(I(0), 0); return vnum(1); }
F(a_gloaded) { UN; return VB(snd_grouploaded(I(0))); }
F(a_gprog) { UN; return vnum(snd_grouploaded(I(0)) ? 100 : 0); }
F(a_gstop) { UN; snd_groupstop(I(0)); ZERO; }
F(a_gname) { UN; char b[24]; snprintf(b, 24, "audiogroup%d", I(0)); return vstr(b); }

static const struct { const char *n; Native f; } tab[] = {
    {"@@NewGMLArray@@", f_newarr}, {"@@Other@@", f_other}, {"@@This@@", f_this}, {"abs", f_abs}, {"alarm_set", f_alarmset},
    {"application_get_position", f_apppos}, {"application_surface_draw_enable", d_appen}, {"array_length_1d", f_arrlen}, {"asset_get_index", f_asset},
    {"audio_group_is_loaded", a_gloaded}, {"audio_group_load", a_gload}, {"audio_group_load_progress", a_gprog}, {"audio_group_name", a_gname},
    {"audio_group_stop_all", a_gstop}, {"audio_group_unload", a_gunload}, {"audio_is_paused", a_paused}, {"audio_is_playing", a_playing},
    {"audio_pause_all", a_pauseall}, {"audio_pause_sound", a_pause}, {"audio_play_sound", a_play}, {"audio_resume_all", a_resumeall},
    {"audio_resume_sound", a_resume}, {"audio_set_master_gain", a_master}, {"audio_sound_gain", a_gain}, {"audio_sound_get_gain", a_ggain},
    {"audio_sound_get_pitch", a_gpitch}, {"audio_sound_length", a_len}, {"audio_sound_pitch", a_pitch}, {"audio_stop_all", a_stopall},
    {"audio_stop_sound", a_stop}, {"camera_create_view", f_cam}, {"choose", f_choose}, {"clamp", f_clamp}, {"collision_line", f_cline},
    {"collision_point", f_cpoint}, {"cos", f_cos}, {"display_get_height", f_1080}, {"display_get_width", f_1920}, {"display_set_gui_maximise", f_zero},
    {"distance_to_object", f_dobj}, {"distance_to_point", f_dpoint}, {"draw_line_width_colour", d_lin}, {"draw_rectangle", d_rct},
    {"draw_rectangle_color", d_rctcol}, {"draw_self", d_self_}, {"draw_set_color", d_col}, {"draw_set_colour", d_col}, {"draw_set_font", d_fnt},
    {"draw_set_halign", d_hal}, {"draw_sprite", d_spr}, {"draw_sprite_ext", d_sprext}, {"draw_sprite_general", d_gen}, {"draw_sprite_part_ext", d_part},
    {"draw_surface", d_surf}, {"draw_surface_stretched_ext", d_surfstr}, {"draw_text", d_txt}, {"draw_text_color", d_txtcol}, {"draw_text_ext", d_txtext},
    {"draw_texture_flush", d_flush}, {"ds_map_find_value", f_mapfind}, {"file_delete", f_fdelete}, {"file_exists", f_fexists}, {"file_text_close", f_fclose},
    {"file_text_open_read", f_ropen}, {"file_text_open_write", f_wopen}, {"file_text_read_real", f_rreal}, {"file_text_read_string", f_rstr},
    {"file_text_readln", f_rln}, {"file_text_write_real", f_wreal}, {"file_text_write_string", f_wstr}, {"file_text_writeln", f_wln}, {"floor", f_floor},
    {"game_end", f_end}, {"game_restart", f_restart}, {"game_save", f_zero}, {"gamepad_axis_value", f_gpaxis}, {"gamepad_button_check", f_gpcheck},
    {"gamepad_button_check_pressed", f_gppress}, {"gamepad_button_check_released", f_gprel}, {"gamepad_get_axis_deadzone", f_gpdz},
    {"gamepad_get_device_count", f_one}, {"gamepad_get_mapping", f_gpmap}, {"gamepad_hat_value", f_zero}, {"gamepad_is_connected", f_gpconn},
    {"gamepad_set_axis_deadzone", f_gpsetdz}, {"gamepad_set_vibration", f_zero}, {"gpu_set_blendmode", f_zero}, {"gpu_set_blendmode_ext", f_zero},
    {"instance_activate_all", f_actall}, {"instance_activate_object", f_actobj}, {"instance_change", f_ichange}, {"instance_create_depth", f_icreate},
    {"instance_deactivate_all", f_deactall}, {"instance_deactivate_object", f_deactobj}, {"instance_destroy", f_idestroy}, {"instance_exists", f_iexists},
    {"instance_find", f_ifind}, {"instance_nearest", f_inearest}, {"instance_number", f_inumber}, {"instance_position", f_iposition}, {"io_clear", f_zero},
    {"irandom", f_irandom}, {"irandom_range", f_irange}, {"keyboard_check", f_zero}, {"keyboard_check_direct", f_zero}, {"keyboard_check_pressed", f_zero},
    {"keyboard_check_released", f_zero}, {"layer_background_alpha", b_alpha}, {"layer_background_blend", b_blend}, {"layer_background_change", b_spr},
    {"layer_background_create", b_create}, {"layer_background_exists", b_exists}, {"layer_background_get_alpha", b_galpha}, {"layer_background_get_blend", b_gblend},
    {"layer_background_get_htiled", b_ght}, {"layer_background_get_id", b_getid}, {"layer_background_get_index", b_gidx}, {"layer_background_get_sprite", b_gspr},
    {"layer_background_get_stretch", b_gstr}, {"layer_background_get_vtiled", b_gvt}, {"layer_background_get_xscale", b_gxs}, {"layer_background_get_yscale", b_gys},
    {"layer_background_htiled", b_ht}, {"layer_background_stretch", b_str}, {"layer_background_visible", b_vis}, {"layer_background_vtiled", b_vt},
    {"layer_background_xscale", b_xs}, {"layer_background_yscale", b_ys}, {"layer_create", l_create}, {"layer_depth", l_setdepth}, {"layer_destroy", l_destroy},
    {"layer_force_draw_depth", f_zero}, {"layer_get_all", l_all}, {"layer_get_all_elements", l_els}, {"layer_get_depth", l_getdepth}, {"layer_get_element_type", l_eltype},
    {"layer_get_hspeed", l_geths}, {"layer_get_name", l_name}, {"layer_get_visible", l_getvis}, {"layer_get_vspeed", l_getvs}, {"layer_get_x", l_getx}, {"layer_get_y", l_gety},
    {"layer_hspeed", l_hs}, {"layer_set_visible", l_setvis}, {"layer_vspeed", l_vs}, {"layer_x", l_x}, {"layer_y", l_y}, {"lengthdir_x", f_ldx}, {"lengthdir_y", f_ldy},
    {"lerp", f_lerp}, {"make_color_hsv", f_hsv}, {"make_color_rgb", f_rgb}, {"make_colour_hsv", f_hsv}, {"make_colour_rgb", f_rgb}, {"max", f_max}, {"method", f_method},
    {"min", f_min}, {"motion_set", f_mset}, {"move_towards_point", f_mtp}, {"mp_potential_path_object", f_mppath}, {"mp_potential_settings", f_mpset},
    {"mp_potential_step_object", f_mpstep}, {"path_add", f_padd}, {"path_add_point", f_paddp}, {"path_change_point", f_pchg}, {"path_clear_points", f_pclear},
    {"path_delete", f_pdel}, {"path_end", f_pend}, {"path_exists", f_pexists}, {"path_get_point_x", f_ppx}, {"path_get_point_y", f_ppy}, {"path_set_closed", f_pclosed},
    {"path_set_precision", f_pprec}, {"path_start", f_pstart}, {"place_empty", f_pempty}, {"place_meeting", f_pmeeting}, {"point_direction", f_pdir},
    {"point_distance", f_pdist}, {"power", f_power}, {"random_range", f_rrange}, {"randomize", f_randomize}, {"real", f_real}, {"room_get_name", f_rname},
    {"room_goto", f_goto}, {"room_goto_next", f_gotonext}, {"room_next", f_rnext}, {"room_previous", f_rprev}, {"room_set_persistent", f_rpers}, {"round", f_round},
    {"screen_save", f_zero}, {"script_execute", f_script}, {"shader_get_uniform", f_zero}, {"shader_reset", d_shreset}, {"shader_set", d_shset},
    {"shader_set_uniform_f", f_zero}, {"show_debug_message", f_debug}, {"sign", f_sign}, {"sin", f_sin}, {"sprite_collision_mask", s_mask}, {"sprite_exists", s_exists},
    {"sprite_get_height", s_h}, {"sprite_get_width", s_w}, {"sqrt", f_sqrt}, {"steam_get_achievement", f_getstat}, {"steam_get_stat_int", f_getstat},
    {"steam_initialised", f_one}, {"steam_is_screenshot_requested", f_zero}, {"steam_send_screenshot", f_zero}, {"steam_set_achievement", f_setach},
    {"steam_set_stat_int", f_setstat}, {"steam_shutdown", f_zero}, {"steam_stats_ready", f_one}, {"steam_update", f_zero}, {"string", f_string}, {"string_char_at", f_charat},
    {"string_concat", f_concat}, {"string_copy", f_copy}, {"string_format", f_format}, {"string_hash_to_newline", f_hash}, {"string_length", f_length}, {"string_pos", f_pos},
    {"surface_get_texture", f_zero}, {"texture_get_texel_width", f_zero}, {"url_open_ext", f_zero}, {"variable_global_exists", f_gexists}, {"window_get_fullscreen", f_one},
    {"window_get_height", f_1080}, {"window_get_width", f_1920}, {"window_get_x", f_zero}, {"window_get_y", f_zero}, {"window_set_caption", f_zero},
    {"window_set_color", f_zero}, {"window_set_fullscreen", f_zero}, {"window_set_rectangle", f_zero}, {"window_set_size", f_zero},
};
Native native_find(const char *name)
{
    for (unsigned k = 0; k < sizeof tab / sizeof *tab; k++) if (!strcmp(tab[k].n, name)) return tab[k].f;
    return 0;
}

/* ------------------------------------------------------------------ frame */
static u8 *gamebin;
int gm_main_init(void)
{
    void *f = plat_open("GAME.BIN");
    if (!f) plat_fatal("GAME.BIN is missing");
    u32 n = plat_size(f);
    gamebin = malloc(n);
    if (!gamebin) plat_fatal("out of memory (GAME.BIN)");
    plat_read(f, 0, gamebin, n);
    game_load(gamebin);
    gfx_init();
    snd_init();
    rng ^= plat_us() * 2654435761u;
    if (!rng) rng = 1;
    room_boot();
    room_change();
    return 0;
}
int gm_main_frame(void)
{
    g_btnprev = g_btn;
    g_btn = plat_buttons(&g_lx, &g_ly);
    room_step();
    if (g_quit) return 0;
    if (g_newroom < 0) room_draw();
    while (g_newroom >= 0 && !g_quit) room_change();
    return !g_quit;
}
