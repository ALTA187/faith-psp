/* GameMaker (bytecode 17) runtime for the PSP: shared types. */
#ifndef GM_H
#define GM_H
#include <stdint.h>
#include <stddef.h>
#include "gen_ops.h"

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int16_t s16;
typedef int32_t s32;

/* ---- values. Every GML number is a float: the PSP has no double unit. */
enum { T_NUM, T_STR, T_ARR, T_FN, T_UNDEF };
typedef struct Obj { struct Obj *next; u8 kind, mark, fixed, pad; } Obj;
typedef struct Str { Obj o; int len; const char *s; } Str;
struct Val;
typedef struct Arr { Obj o; int n, cap; struct Val *v; } Arr;
typedef struct Val { u32 t; union { float f; Str *s; Arr *a; s32 i; Obj *o; } u; } Val;

static inline Val vnum(float f) { Val v; v.t = T_NUM; v.u.f = f; return v; }
static inline Val vundef(void) { Val v; v.t = T_UNDEF; v.u.i = 0; return v; }
Val vstr(const char *s);
Val vstrn(const char *s, int n);
Arr *arr_new(int n);
void arr_set(Arr *a, int i, Val v);
float to_f(Val v);
static inline float vf(Val v) { return v.t == T_NUM ? v.u.f : to_f(v); }
static inline int f2i(float f) { return f >= 2147483520.0f ? 2147483520 : f <= -2147483520.0f ? -2147483520 : (int)f; }
static inline int vi(Val v) { return f2i(vf(v)); }
static inline int vb(Val v) { return vf(v) > 0.5f; }
const char *vs(Val v);                 /* string form; valid until a few more calls */
Str *vstrobj(Val v);
void gc_step(void);                    /* only between events: the VM stack is not a root */

/* ---- GAME.BIN tables (layout: tools/conv_game.py) */
typedef struct { u32 off; u16 nlocals, nargs; u32 name; } DCode;
typedef struct { u32 name; u16 w, h; s16 ox, oy, ml, mt, mr, mb; u16 nframes; u8 sep, spdtype; float spd; u32 frame0, maskoff; u16 nmasks, pad; } DSprite;
typedef struct { u32 name; s32 sprite, depth, parent, mask; u32 ev0; u16 nev; u8 visible, solid, persistent, physics; u16 pad; } DObj;
typedef struct { u32 key, code; } DEvent;
typedef struct { u32 name, w, h, speed, persistent, color; s32 cc; u32 flags, inst0, ninst, layer0, nlayer, view0, nview; } DRoom;
typedef struct { s32 x, y, obj, id, cc, precc; float sx, sy, ispeed; s32 iindex; float rot; u32 color; s32 depth; } DInst;
typedef struct { u32 name; s32 id, type, depth; float x, y, hs, vs; u8 visible, htile, vtile, stretch; s32 sprite; u32 color; float frame, aspeed; u32 atype, bgvisible; } DLayer;
typedef struct { s32 enabled, vx, vy, vw, vh, px, py, pw, ph; } DView;
typedef struct { s32 layer, sprite, x, y; float sx, sy; u32 color; float aspeed; u32 atype; float frame, rot; } DAsset;
typedef struct { u32 name, smooth, closed, prec, pt0, npt; } DPath;
typedef struct { float x, y, sp; } PathPt;
typedef struct { u32 name, m0, n; } DTimeline;
typedef struct { u32 step; s32 code; } DMoment;
typedef struct { u32 name; s32 code; } DScript;

extern const u32 *g_words;
extern const char *g_names;
extern DSprite *g_spr;
extern const DCode *g_code;
extern const DObj *g_obj;
extern const DEvent *g_ev;
extern const DRoom *g_rooms;
extern const DInst *g_rinst;
extern const DLayer *g_rlayer;
extern const DAsset *g_rasset;
extern const DView *g_rview;
extern const DTimeline *g_tl;
extern const DMoment *g_mom;
extern const u32 *g_sndname, *g_order;
extern int n_code, n_spr, n_obj, n_room, n_tl, n_snd, n_selv, n_glbv, n_order, n_asset, n_path0;

/* ---- instances */
typedef struct VarTab { u16 *key; Val *val; u16 cap, n; } VarTab;
typedef struct Inst {
    int id, obj;
    u8 active, dead, visible, persistent, solid, tl_run, tl_loop, stepped;
    float x, y, xprev, yprev, xstart, ystart, hsp, vsp, dir, spd, fric, grav, gravdir;
    int depth;
    u32 dseq;
    int sprite, mask, layer;
    float iidx, ispd, xs, ys, ang, alpha;
    u32 blend;
    int alarm[12];
    int path, path_end;
    float path_pos, path_pprev, path_spd, path_scale, path_ori, path_xs, path_ys;
    int tl;
    float tl_pos, tl_spd;
    float bl, bt, br, bb;              /* cached bounding box */
    VarTab vars;
    struct Inst *hnext;
} Inst;

typedef struct RLayer {
    u32 used; int id, type, depth; u32 dseq; const char *name;
    float x, y, hs, vs; u8 visible, htile, vtile, stretch, bgvis;
    int sprite; u32 color; float alpha, frame, aspeed, xs, ys; int atype, eid, data;
} RLayer;

typedef struct { int w, h, speed, color, persistent; } RoomState;
typedef struct { int visible, camera, px, py, pw, ph; } ViewPort;
typedef struct { float x, y, w, h; } Camera;

extern Inst **g_inst; extern int g_ninst;
extern Inst *g_globalinst;
extern Val *g_glob;
extern RLayer g_layer[64];
extern int g_room, g_newroom, g_quit, g_restart;
extern RoomState g_rs;
extern ViewPort g_vp[8]; extern Camera g_cam[64]; extern int g_ncam, g_views;
extern float g_speed; extern int g_frame;
extern u32 g_dseq;
extern Val g_async;

Val *var_ref(VarTab *t, int key, int create);
Inst *inst_byid(int id);
int inst_child(int obj, int parent);
int inst_match(const Inst *i, int spec);       /* spec: object index, instance id or -3 */
int inst_count(int spec);
Inst *inst_first(int spec);
Inst *inst_create(float x, float y, int depth, int obj);
void inst_destroy(Inst *i, int run);
void inst_change(Inst *i, int obj, int run);
void inst_setactive(Inst *i, int on);
int inst_event(Inst *i, int type, int sub, Inst *other);
void inst_bbox(Inst *i);
void inst_set_hv(Inst *i);
void inst_set_ds(Inst *i);
int inst_hit(Inst *a, Inst *b);
Inst *hit_at(Inst *i, float x, float y, int spec, int solidonly);
Inst *hit_point(float x, float y, int spec, int prec, Inst *notme);
Inst *hit_line(float x1, float y1, float x2, float y2, int spec, int prec, Inst *notme);
float dist_box(Inst *a, Inst *b);
void room_step(void);
void room_draw(void);
void room_boot(void);
void room_change(void);
void room_setpersist(int room, int on);
RLayer *layer_find(Val v);
RLayer *layer_new(int depth, const char *name);

/* paths */
int path_new(void);
int path_ok(int p);
void path_free(int p);
void path_clear(int p);
void path_add(int p, float x, float y, float sp);
void path_change(int p, int n, float x, float y, float sp);
void path_opts(int p, int closed, int prec);
void path_get(int p, float pos, float *x, float *y, float *sp);
float path_len(int p);
int path_npoints(int p, const PathPt **pts);
void path_begin(Inst *i, int path, float speed, int end, int absolute);
int path_step(Inst *i);

/* ---- VM */
Val vm_run(int code, Inst *self, Inst *other, int argc, const Val *argv);
int cmp_vals(Val a, Val b);                    /* -1, 0, 1; 2 = not comparable */
Val bi_get(Inst *i, int id, int idx);
void bi_set(Inst *i, int id, int idx, Val v);
typedef Val (*Native)(Inst *self, Inst *other, int argc, const Val *a);
Native native_find(const char *name);
void game_load(const u8 *bin);

/* ---- drawing (gfx.c); room coordinates unless noted */
extern u32 d_color; extern float d_alpha; extern int d_font, d_halign, d_valign, d_shader, d_appdraw;
extern int g_filter;
void gfx_init(void);
void draw_frame_begin(void);
void draw_view(float rx, float ry, float rw, float rh, float px, float py, float pw, float ph, int border);
void draw_frame_end(void);
void draw_sprite(int spr, float frame, float x, float y, float xs, float ys, float rot, u32 col, float alpha);
void draw_part(int spr, float frame, float l, float t, float w, float h, float x, float y, float xs, float ys, float rot, const u32 *col4, float alpha);
void draw_text(float x, float y, const char *s, float sep, float wrap, u32 col, float alpha);
void draw_rect(float x1, float y1, float x2, float y2, const u32 *col4, float alpha, int outline);
void draw_line(float x1, float y1, float x2, float y2, float w, u32 c1, u32 c2, float alpha);
void draw_bg(RLayer *l);
void draw_appsurface(float x, u32 col);
void draw_flush_cache(void);
int draw_culled(float l, float t, float r, float b);

/* sprite masks */
const u8 *mask_get(int spr);

/* ---- sound */
void snd_init(void);
int snd_play(int snd, int loop);
void snd_stop(int h);
void snd_stopall(void);
void snd_pause(int h, int on);                 /* h = -1: everything */
int snd_playing(int h);
int snd_paused(int h);
void snd_gain(int h, float g, float ms);
float snd_getgain(int h);
void snd_pitch(int h, float p);
float snd_getpitch(int h);
float snd_length(int h);
void snd_master(float g);
void snd_group(int g, int load);
int snd_grouploaded(int g);
void snd_groupstop(int g);
void snd_mix(s16 *out, int frames);            /* 44100 Hz stereo; called from the audio thread */
int snd_feed(void);                            /* refills stream buffers; returns the number of reads done */

/* ---- platform */
typedef struct { u32 off, csize, raw; u16 w, h, bw, bh; u32 fmt; float x, y, ux, uy; } Frame;
typedef struct { float u, v; u32 c; float x, y, z; } Vtx;
typedef struct Tex { int frame; u32 bytes; u32 used; u8 *mem; const u32 *pal; const u8 *pix; const Frame *f; struct Tex *prev, *next; } Tex;
enum { POST_NONE, POST_LUM, POST_INVERT, POST_CHROMA, POST_SPLIT, POST_BLACK };
#define SCR_W 480
#define SCR_H 272
void plat_log(const char *fmt, ...);
void plat_fatal(const char *msg);
void *plat_open(const char *name);             /* read-only pack in the game folder */
int plat_read(void *f, u32 off, void *dst, u32 n);
u32 plat_size(void *f);
char *plat_loadtext(const char *name, int *len);         /* save folder first, then data folder; malloc'ed */
int plat_savetext(const char *name, const char *s, int len);
int plat_exists(const char *name);
int plat_remove(const char *name);
void *plat_texmem(u32 n);
void plat_texfree(void *p);
void plat_texready(void *p, u32 n);
u32 plat_texbudget(void);
void plat_begin(u32 clear);
void plat_scissor(int x0, int y0, int x1, int y1);
void plat_blend(int additive);
void plat_quad(const Tex *t, const Vtx *v, int axis, int linear);   /* v: TL TR BL BR; t NULL = flat colour */
void plat_post(int kind, const u32 *lut, int shift);
void plat_end(void);                           /* finish drawing; not shown yet */
void plat_present(void);
void plat_wait(float fps);
u32 plat_buttons(float *lx, float *ly);
void plat_lock(void);
void plat_unlock(void);
void plat_time(int *ymdhms);
u32 plat_ms(void);
u32 plat_us(void);
enum { PB_CROSS = 1, PB_CIRCLE = 2, PB_SQUARE = 4, PB_TRIANGLE = 8, PB_L = 16, PB_R = 32, PB_SELECT = 64, PB_START = 128,
       PB_UP = 256, PB_DOWN = 512, PB_LEFT = 1024, PB_RIGHT = 2048 };
extern u32 g_btn, g_btnprev; extern float g_lx, g_ly;
int gm_main_init(void);
int gm_main_frame(void);
#endif
