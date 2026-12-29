/* Values, garbage collector, GAME.BIN loading and the bytecode interpreter. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "gm.h"

const u32 *g_words; const char *g_names; DSprite *g_spr; const DCode *g_code; const DObj *g_obj; const DEvent *g_ev;
const DRoom *g_rooms; const DInst *g_rinst; const DLayer *g_rlayer; const DAsset *g_rasset; const DView *g_rview; const DTimeline *g_tl; const DMoment *g_mom;
const u32 *g_sndname, *g_order;
int n_code, n_spr, n_obj, n_room, n_tl, n_snd, n_selv, n_glbv, n_order, n_asset, n_path0;
Val *g_glob;
static Str **conststr;
static const u32 *strtab;
static Native *natives;
static const u32 *natname, *selvname, *glbname;
static int n_nat;

/* ------------------------------------------------------------------ heap */
static Obj *gc_all;
static u32 gc_bytes, gc_limit = 256 * 1024;

static void *gc_new(u32 size, int kind)
{
    Obj *o = malloc(size);
    if (!o) plat_fatal("out of memory (gc)");
    o->next = gc_all; o->kind = kind; o->mark = 0; o->fixed = 0;
    gc_all = o;
    gc_bytes += size;
    return o;
}
Val vstrn(const char *s, int n)
{
    Str *p = gc_new(sizeof(Str) + n + 1, T_STR);
    char *d = (char *)(p + 1);
    if (s) memcpy(d, s, n);
    d[n] = 0;
    p->len = n; p->s = d;
    Val v; v.t = T_STR; v.u.s = p;
    return v;
}
Val vstr(const char *s) { return vstrn(s, strlen(s)); }
Arr *arr_new(int n)
{
    Arr *a = gc_new(sizeof(Arr), T_ARR);
    a->n = 0; a->cap = 0; a->v = 0;
    if (n > 0) { arr_set(a, n - 1, vnum(0)); }
    return a;
}
void arr_set(Arr *a, int i, Val v)
{
    if (i < 0 || i > 200000) { plat_log("array index %d out of range\n", i); return; }
    if (i >= a->cap) {
        int c = a->cap ? a->cap * 2 : 4;
        if (c <= i) c = i + 1;
        a->v = realloc(a->v, c * sizeof(Val));
        if (!a->v) plat_fatal("out of memory (array)");
        gc_bytes += (c - a->cap) * sizeof(Val);
        a->cap = c;
    }
    while (a->n <= i) a->v[a->n++] = vnum(0);
    a->v[i] = v;
}
static void gc_mark(Val v)
{
    if (v.t == T_STR) v.u.s->o.mark = 1;
    else if (v.t == T_ARR && !v.u.a->o.mark) {
        v.u.a->o.mark = 1;
        for (int i = 0; i < v.u.a->n; i++) gc_mark(v.u.a->v[i]);
    }
}
void gc_step(void)
{
    if (gc_bytes < gc_limit) return;
    for (int i = 0; i < n_glbv; i++) gc_mark(g_glob[i]);
    gc_mark(g_async);
    for (int i = -1; i < g_ninst; i++) {
        Inst *p = i < 0 ? g_globalinst : g_inst[i];
        for (int k = 0; k < p->vars.cap; k++) if (p->vars.key[k]) gc_mark(p->vars.val[k]);
    }
    extern void room_gcsaved(void (*fn)(Val));
    room_gcsaved(gc_mark);
    u32 live = 0;
    for (Obj **pp = &gc_all; *pp;) {
        Obj *o = *pp;
        if (!o->mark && !o->fixed) {
            *pp = o->next;
            if (o->kind == T_ARR) free(((Arr *)o)->v);
            free(o);
        } else {
            live += o->kind == T_ARR ? sizeof(Arr) + ((Arr *)o)->cap * sizeof(Val) : sizeof(Str) + ((Str *)o)->len + 1;
            o->mark = 0;
            pp = &o->next;
        }
    }
    gc_bytes = live;
    gc_limit = live * 2 < 256 * 1024 ? 256 * 1024 : live * 2;
}

/* ------------------------------------------------------------------ conversions */
float to_f(Val v)
{
    if (v.t == T_NUM) return v.u.f;
    if (v.t == T_FN) return (float)v.u.i;
    if (v.t == T_STR) return strtof(v.u.s->s, 0);
    return 0;
}
const char *vs(Val v)
{
    static char buf[4][32];
    static int k;
    if (v.t == T_STR) return v.u.s->s;
    char *b = buf[k = (k + 1) & 3];
    if (v.t == T_NUM) {
        float r = floorf(v.u.f + .5f);
        if (r == 19870920.f) return "19870921";          /* the date on the boot screen does not fit a float */
        if (fabsf(v.u.f - r) < 1e-4f && fabsf(r) < 2e9f) snprintf(b, 32, "%d", (int)r);
        else snprintf(b, 32, "%.2f", (double)v.u.f);
    } else snprintf(b, 32, v.t == T_UNDEF ? "undefined" : v.t == T_ARR ? "{array}" : "function");
    return b;
}
int cmp_vals(Val a, Val b)
{
    if (a.t == T_NUM && b.t == T_NUM) {
        float x = a.u.f, y = b.u.f, d = x - y, ad = fabsf(d);
        /* GameMaker compares with an epsilon of 1e-5 on doubles; floats also need a relative part */
        if (ad <= 1e-5f || (ad < 0.01f && ad <= fabsf(x) * 4e-6f)) return 0;
        return d < 0 ? -1 : 1;
    }
    if (a.t == T_STR && b.t == T_STR) {
        int c = strcmp(a.u.s->s, b.u.s->s);
        return c < 0 ? -1 : c > 0;
    }
    if (a.t == b.t) return a.t == T_UNDEF || a.u.i == b.u.i ? 0 : 2;
    return 2;
}
static inline int cmp_test(int c, int kind)
{
    switch (kind) {
    case 1: return c == -1;
    case 2: return c == -1 || c == 0;
    case 3: return c == 0;
    case 4: return c != 0;
    case 5: return c == 1 || c == 0;
    default: return c == 1;
    }
}

/* ------------------------------------------------------------------ instance variables */
Val *var_ref(VarTab *t, int key, int create)
{
    u32 k = key + 1;
    if (t->cap) {
        u32 m = t->cap - 1, h = (k * 40503u >> 4) & m;
        while (t->key[h]) {
            if (t->key[h] == k) return &t->val[h];
            h = (h + 1) & m;
        }
        if (!create) return 0;
        if ((t->n + 1) * 4 <= t->cap * 3) {
            t->key[h] = k; t->n++;
            t->val[h] = vundef();
            return &t->val[h];
        }
    } else if (!create) return 0;
    VarTab nt;
    nt.cap = t->cap ? t->cap * 2 : 8; nt.n = 0;
    nt.val = malloc(nt.cap * (sizeof(Val) + sizeof(u16)));
    if (!nt.val) plat_fatal("out of memory (vars)");
    nt.key = (u16 *)(nt.val + nt.cap);
    memset(nt.key, 0, nt.cap * sizeof(u16));
    for (int i = 0; i < t->cap; i++) if (t->key[i]) *var_ref(&nt, t->key[i] - 1, 1) = t->val[i];
    free(t->val);
    *t = nt;
    return var_ref(t, key, 1);
}

/* ------------------------------------------------------------------ interpreter */
#define STACK 12288
static Val vstack[STACK];
static Val *vsp = vstack;
static Inst *withpool[4096];
static int withtop, depthc;
static int curcode;

static const char *codename_(int c) { return c >= 0 && c < n_code ? g_names + g_code[c].name : "?"; }
static void warn_unset(const char *what, const char *n)
{
    static int count;
    if (count++ < 200) plat_log("unset %s %s in %s\n", what, n, codename_(curcode));
}
static Str *cstr(int i)
{
    if (!conststr[i]) {
        Str *s = malloc(sizeof(Str));
        s->o.kind = T_STR; s->o.fixed = 1; s->o.mark = 0; s->o.next = 0;
        s->s = g_names + strtab[i];
        s->len = strlen(s->s);
        conststr[i] = s;
    }
    return conststr[i];
}
/* first instance for reading */
static Inst *pick(int spec, Inst *self, Inst *other)
{
    if (spec == -1 || spec == -6) return self;
    if (spec == -2) return other;
    if (spec == -5) return g_globalinst;
    return inst_first(spec);
}
/* "global" given on the stack: the converter could not tell, so the name decides */
static s16 *sel2glb;
#define GLOBAL_BY_STACK if (kind == 0 && spec == -5 && sel2glb[x] >= 0) { kind = 3; x = sel2glb[x]; }
static Val read_var(int kind, int x, int spec, Inst *self, Inst *other, Val *loc)
{
    GLOBAL_BY_STACK
    if (kind == 3) return g_glob[x];
    if (kind == 2) return loc[x];
    Inst *i = pick(spec, self, other);
    if (!i) {
        static int cnt;
        if (cnt++ < 100) plat_log("read from missing instance %d (%s) in %s\n", spec, spec >= 0 && spec < n_obj ? g_names + g_obj[spec].name : "id", codename_(curcode));
        return vnum(0);
    }
    if (kind == 1) return bi_get(i, x, 0);
    Val *p = var_ref(&i->vars, x, 0);
    if (!p) { warn_unset("variable", g_names + selvname[x]); return vundef(); }
    return *p;
}
static void write_one(Inst *i, int kind, int x, Val v)
{
    if (kind == 1) bi_set(i, x, 0, v);
    else *var_ref(&i->vars, x, 1) = v;
}
static void write_var(int kind, int x, int spec, Val v, Inst *self, Inst *other, Val *loc)
{
    GLOBAL_BY_STACK
    if (kind == 3) { g_glob[x] = v; return; }
    if (kind == 2) { loc[x] = v; return; }
    if (spec == -1 || spec == -6) { write_one(self, kind, x, v); return; }
    if (spec == -2) { if (other) write_one(other, kind, x, v); return; }
    if (spec == -5) { write_one(g_globalinst, kind, x, v); return; }
    if (spec >= 100000) { Inst *i = inst_byid(spec); if (i) write_one(i, kind, x, v); return; }
    for (int k = 0; k < g_ninst; k++) if (inst_match(g_inst[k], spec)) write_one(g_inst[k], kind, x, v);
}
/* the slot that holds an array variable */
static Val *slot(int kind, int x, int spec, Inst *self, Inst *other, Val *loc, int create)
{
    GLOBAL_BY_STACK
    if (kind == 3) return &g_glob[x];
    if (kind == 2) return &loc[x];
    Inst *i = pick(spec, self, other);
    return i ? var_ref(&i->vars, x, create) : 0;
}
static Val arr_get(Val a, int i)
{
    if (a.t != T_ARR) { if (i == 0 && a.t != T_UNDEF) return a; warn_unset("array", ""); return vundef(); }
    if (i < 0 || i >= a.u.a->n) { warn_unset("array element", ""); return vundef(); }
    return a.u.a->v[i];
}
static void need_arr(Val *p) { if (p->t != T_ARR) { Arr *a = arr_new(0); p->t = T_ARR; p->u.a = a; } }

static float gmod(float a, float b) { return b == 0 ? 0 : fmodf(a, b); }

typedef struct { Inst *self, *other; int first, cur, end; } Env;

Val vm_run(int code, Inst *self, Inst *other, int argc, const Val *argv)
{
    if (code < 0 || code >= n_code) return vundef();
    if (depthc > 60) { plat_log("call depth in %s\n", codename_(code)); return vundef(); }
    const DCode *dc = &g_code[code];
    const u32 *pc = g_words + dc->off;
    Val args[16], *loc = vsp, *sp;
    Env env[8];
    int nenv = 0, wt0 = withtop, prev = curcode, i;
    Val ret = vundef(), v, t;
    if (loc + dc->nlocals + 256 > vstack + STACK) plat_fatal("VM stack overflow");
    for (i = 0; i < 16; i++) args[i] = i < argc ? argv[i] : vundef();
    for (i = 0; i < dc->nlocals; i++) loc[i] = vundef();
    sp = loc + dc->nlocals;
    curcode = code;
    depthc++;
#define PUSH(x) (*sp++ = (x))
#define POP() (*--sp)
#define A ((w >> 8) & 255)
#define B (w >> 16)
#define SB ((s32)w >> 16)
#define REL ((s32)w >> 8)
#define SPEC(dst) do { dst = vi(POP()); if (dst == -9) dst = vi(POP()); } while (0)
#define ARI(expr) do { float b = vf(sp[-1]), a = vf(sp[-2]); sp--; sp[-1] = vnum(expr); } while (0)
    for (;;) {
        u32 w = *pc;
        int k, spec;
        switch (w & 255) {
        case OP_PUSHI: PUSH(vnum((float)SB)); break;
        case OP_PUSHF: { union { u32 u; float f; } c; c.u = *++pc; PUSH(vnum(c.f)); break; }
        case OP_PUSHS: v.t = T_STR; v.u.s = cstr(B); PUSH(v); break;
        case OP_PUSHFN: v.t = T_FN; v.u.i = B; PUSH(v); break;
        case OP_PUSHL: PUSH(loc[B]); break;
        case OP_PUSHG:
            v = g_glob[B];
            PUSH(v); break;
        case OP_PUSHV: {
            Val *p = var_ref(&self->vars, B, 0);
            if (p) PUSH(*p); else { warn_unset("variable", g_names + selvname[B]); PUSH(vundef()); }
            break; }
        case OP_PUSHB:
            if (B == BI_argument_count) PUSH(vnum(argc)); else PUSH(bi_get(self, B, 0));
            break;
        case OP_PUSHARG: PUSH(args[B & 15]); break;
        case OP_PUSHX: k = (s32)pc[1]; pc++; PUSH(read_var(A, B, k, self, other, loc)); break;
        case OP_PUSHST: SPEC(spec); PUSH(read_var(A, B, spec, self, other, loc)); break;
        case OP_PUSHA:
            i = vi(POP()); SPEC(spec);
            if (A == 1) {
                if (B == BI_argument) { PUSH(args[i & 15]); break; }
                Inst *in = pick(spec, self, other);
                PUSH(in ? bi_get(in, B, i) : vnum(0));
            } else {
                Val *p = slot(A, B, spec, self, other, loc, 0);
                PUSH(p ? arr_get(*p, i) : vundef());
            }
            break;
        case OP_PUSHAF: {
            i = vi(POP()); SPEC(spec);
            Val *p = slot(A & 15, B, spec, self, other, loc, A & 0x40);
            if (!p) { PUSH(vundef()); break; }
            if (A & 0x40) {
                need_arr(p);
                if (i >= p->u.a->n || p->u.a->v[i].t != T_ARR) { t.t = T_ARR; t.u.a = arr_new(0); arr_set(p->u.a, i, t); }
            }
            PUSH(arr_get(*p, i));
            break; }
        case OP_AFGET: i = vi(POP()); t = POP(); PUSH(arr_get(t, i)); break;
        case OP_AFSET: i = vi(POP()); t = POP(); v = POP(); if (t.t == T_ARR) arr_set(t.u.a, i, v); break;
        case OP_POPL: loc[B] = POP(); break;
        case OP_POPG: g_glob[B] = POP(); break;
        case OP_POPV: v = POP(); *var_ref(&self->vars, B, 1) = v; break;
        case OP_POPB: bi_set(self, B, 0, POP()); break;
        case OP_POPARG: args[B & 15] = POP(); break;
        case OP_POPX: k = (s32)pc[1]; pc++; write_var(A, B, k, POP(), self, other, loc); break;
        case OP_POPST:
            if (A & 0x80) { v = POP(); SPEC(spec); } else { SPEC(spec); v = POP(); }
            write_var(A & 15, B, spec, v, self, other, loc);
            break;
        case OP_POPA:
            if (A & 0x80) { v = POP(); i = vi(POP()); SPEC(spec); } else { i = vi(POP()); SPEC(spec); v = POP(); }
            k = A & 15;
            if (k == 1) {
                if (B == BI_argument) args[i & 15] = v;
                else if (spec >= 0 && spec < 100000) { for (int n = 0; n < g_ninst; n++) if (inst_match(g_inst[n], spec)) bi_set(g_inst[n], B, i, v); }
                else { Inst *in = pick(spec, self, other); if (in) bi_set(in, B, i, v); }
            } else if (k == 0 && spec >= 0 && spec < 100000) {
                for (int n = 0; n < g_ninst; n++) if (inst_match(g_inst[n], spec)) { Val *p = var_ref(&g_inst[n]->vars, B, 1); need_arr(p); arr_set(p->u.a, i, v); }
            } else {
                Val *p = slot(k, B, spec, self, other, loc, 1);
                if (p) { need_arr(p); arr_set(p->u.a, i, v); }
            }
            break;
        case OP_ADD:
            if (sp[-1].t == T_STR && sp[-2].t == T_STR) {
                Str *b = sp[-1].u.s, *a = sp[-2].u.s;
                v = vstrn(0, a->len + b->len);
                memcpy((char *)v.u.s->s, a->s, a->len);
                memcpy((char *)v.u.s->s + a->len, b->s, b->len);
                sp--; sp[-1] = v;
            } else ARI(a + b);
            break;
        case OP_SUB: ARI(a - b); break;
        case OP_MUL: ARI(a * b); break;
        case OP_DIV: ARI(b == 0 ? 0 : a / b); break;
        case OP_REM: ARI(b == 0 ? 0 : (float)(int)(a / b)); break;
        case OP_MOD: ARI(gmod(a, b)); break;
        case OP_AND: ARI((float)((int)a & (int)b)); break;
        case OP_OR: ARI((float)((int)a | (int)b)); break;
        case OP_XOR: ARI((float)((int)a ^ (int)b)); break;
        case OP_SHL: ARI((float)((int)a << (int)b)); break;
        case OP_SHR: ARI((float)((int)a >> (int)b)); break;
        case OP_ADDI:
            if (sp[-1].t == T_NUM) sp[-1].u.f += SB; else sp[-1] = vnum(vf(sp[-1]) + SB);
            break;
        case OP_NEG: sp[-1] = vnum(-vf(sp[-1])); break;
        case OP_NOT: sp[-1] = vnum(!vb(sp[-1])); break;
        case OP_BOOL: sp[-1] = vnum(vb(sp[-1])); break;
        case OP_TOINT: sp[-1] = vnum((float)vi(sp[-1])); break;
        case OP_CMP: sp--; sp[-1] = vnum(cmp_test(cmp_vals(sp[-1], sp[0]), A)); break;
        case OP_CMPI: sp[-1] = vnum(cmp_test(cmp_vals(sp[-1], vnum((float)SB)), A)); break;
        case OP_CMPIBF: k = cmp_test(cmp_vals(sp[-1], vnum((float)SB)), A); sp--; pc++; if (!k) { pc += (s32)*pc; continue; } break;
        case OP_CMPIBT: k = cmp_test(cmp_vals(sp[-1], vnum((float)SB)), A); sp--; pc++; if (k) { pc += (s32)*pc; continue; } break;
        case OP_B: pc += REL; continue;
        case OP_BT: if (vb(POP())) { pc += REL; continue; } break;
        case OP_BF: if (!vb(POP())) { pc += REL; continue; } break;
        case OP_PUSHENV: {
            SPEC(spec);
            Env *e = &env[nenv++];
            if (nenv > 8) plat_fatal("with nesting");
            e->self = self; e->other = other; e->first = e->cur = withtop;
            if (spec == -1) withpool[withtop++] = self;
            else if (spec == -2) { if (other) withpool[withtop++] = other; }
            else if (spec == -5) withpool[withtop++] = g_globalinst;
            else if (spec != -4)
                for (int n = 0; n < g_ninst && withtop < 4096; n++) if (inst_match(g_inst[n], spec)) withpool[withtop++] = g_inst[n];
            e->end = withtop;
            if (e->cur == e->end) { nenv--; withtop = e->first; pc += REL + 1; continue; }
            vsp = sp;
            other = self; self = withpool[e->cur++];
            break; }
        case OP_POPENV: {
            Env *e = &env[nenv - 1];
            while (e->cur < e->end && (withpool[e->cur]->dead || !withpool[e->cur]->active)) e->cur++;
            if (e->cur < e->end) { self = withpool[e->cur++]; pc += REL; continue; }
            self = e->self; other = e->other; withtop = e->first; nenv--;
            break; }
        case OP_POPENVX: {
            Env *e = &env[--nenv];
            self = e->self; other = e->other; withtop = e->first;
            break; }
        case OP_CALL: {
            Val a[16];
            k = A;
            for (i = 0; i < k && i < 16; i++) a[i] = *--sp;
            vsp = sp;
            v = natives[B](self, other, k, a);
            PUSH(v);
            break; }
        case OP_CALLS: {
            Val a[16];
            k = A;
            for (i = 0; i < k && i < 16; i++) a[i] = *--sp;
            vsp = sp;
            v = vm_run(B, self, other, k, a);
            PUSH(v);
            break; }
        case OP_DUP: k = A; for (i = 0; i < k; i++) sp[i] = sp[i - k]; sp += k; break;
        case OP_POPZ: sp--; break;
        case OP_RET: ret = POP(); goto done;
        case OP_EXIT: goto done;
        default: plat_log("bad opcode %u in %s\n", w & 255, codename_(code)); goto done;
        }
        pc++;
    }
done:
    withtop = wt0;
    vsp = loc;
    curcode = prev;
    depthc--;
    return ret;
}

/* ------------------------------------------------------------------ loading */
static Val nat_missing(Inst *s, Inst *o, int n, const Val *a) { (void)s; (void)o; (void)n; (void)a; return vnum(0); }

void game_load(const u8 *bin)
{
    if (memcmp(bin, "GMP1", 4)) plat_fatal("GAME.BIN is not valid");
    const u32 *h = (const u32 *)(bin + 4);
    int n = *h++;
    struct { const void *p; int n; } s[24];
    const char *want[] = {"CODE", "WORD", "SPRT", "OBJT", "EVNT", "ROOM", "INST", "LAYR", "ASST", "TMLN", "MOMT", "SNDN", "ORDR", "STRG", "NATF", "SELV", "GLBV", "NAME", "PATH", "PPNT", "GLOB", "VIEW"};
    int nw = sizeof want / sizeof *want;
    memset(s, 0, sizeof s);
    for (int i = 0; i < n; i++, h += 3)
        for (int k = 0; k < nw; k++) if (!memcmp(h, want[k], 4)) { s[k].p = bin + h[1]; s[k].n = h[2]; }
    g_code = s[0].p; n_code = s[0].n; g_words = s[1].p; g_spr = (DSprite *)s[2].p; n_spr = s[2].n; g_obj = s[3].p; n_obj = s[3].n;
    g_ev = s[4].p; g_rooms = s[5].p; n_room = s[5].n; g_rinst = s[6].p; g_rlayer = s[7].p; g_rasset = s[8].p; n_asset = s[8].n;
    g_tl = s[9].p; n_tl = s[9].n; g_mom = s[10].p; g_sndname = s[11].p; n_snd = s[11].n; g_order = s[12].p; n_order = s[12].n;
    strtab = s[13].p; conststr = calloc(s[13].n, sizeof(Str *));
    natname = s[14].p; n_nat = s[14].n; selvname = s[15].p; n_selv = s[15].n; n_glbv = s[16].n; g_names = s[17].p;
    g_glob = malloc(n_glbv * sizeof(Val));
    for (int i = 0; i < n_glbv; i++) g_glob[i] = vundef();
    natives = malloc(n_nat * sizeof(Native));
    for (int i = 0; i < n_nat; i++) {
        natives[i] = native_find(g_names + natname[i]);
        if (!natives[i]) { plat_log("native function missing: %s\n", g_names + natname[i]); natives[i] = nat_missing; }
    }
    extern void path_load(const DPath *p, int n, const PathPt *pt);
    path_load(s[18].p, s[18].n, s[19].p);
    n_path0 = s[18].n;
    extern const u32 *g_globinit; extern int n_globinit;
    g_globinit = s[20].p; n_globinit = s[20].n;
    g_rview = s[21].p; glbname = s[16].p;
    sel2glb = malloc((n_selv + 1) * sizeof *sel2glb);
    int shared = 0;
    for (int i = 0; i < n_selv; i++) {
        sel2glb[i] = -1;
        for (int k = 0; k < n_glbv; k++) if (!strcmp(g_names + selvname[i], g_names + glbname[k])) { sel2glb[i] = k; shared++; break; }
    }
    plat_log("%d variables, %d globals, %d names in both\n", n_selv, n_glbv, shared);
}
int global_exists(const char *name)
{
    for (int i = 0; i < n_glbv; i++) if (!strcmp(g_names + glbname[i], name)) return g_glob[i].t != T_UNDEF;
    return 0;
}
#ifdef BOT
int var_id(const char *name, int global)
{
    for (int i = 0; i < (global ? n_glbv : n_selv); i++) if (!strcmp(g_names + (global ? glbname : selvname)[i], name)) return i;
    return -1;
}
#endif
