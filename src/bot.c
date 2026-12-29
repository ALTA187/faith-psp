/* Test only (never in the release build): a player for Chapter 1. It reads the positions of things from the
   engine but acts only through the buttons, so the game sees an ordinary player.
   u32 bot_buttons(void) is called once per game frame. */
#ifdef BOT
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "gm.h"
int g_bot, g_botdone;                                  /* g_bot: 0 off, 1..5 = the ending to play for (1 girl, 2 clown, 3 fox, 4 deer, 5 Mike) */
int var_id(const char *name, int global);

static int oid(const char *n)
{
    static struct { const char *n; int o; } c[160]; static int nc;
    for (int k = 0; k < nc; k++) if (!strcmp(c[k].n, n)) return c[k].o;
    char b[80]; snprintf(b, sizeof b, "obj_CH%d_%s", g_bot > 30 ? 3 : g_bot > 20 ? 2 : 1, n);
    int o = -1;
    for (int k = 0; k < n_obj; k++) if (!strcmp(g_names + g_obj[k].name, b)) o = k;
    if (g_bot > 30) { char c[80]; snprintf(c, sizeof c, "obj_%s", n); for (int k = 0; k < n_obj; k++) if (!strcmp(g_names + g_obj[k].name, c)) o = k; }
    if (o < 0) plat_log("[bot] no object %s\n", n);
    if (nc < 160) { c[nc].n = n; c[nc++].o = o; }
    return o;
}
static float gv(const char *n)
{
    static struct { const char *n; int k; } c[64]; static int nc; int i;
    for (i = 0; i < nc && strcmp(c[i].n, n); i++) ;
    if (i == nc) { if (nc == 64) return 0; c[nc].n = n; c[nc++].k = var_id(n, 1); }
    int k = c[i].k;
    return k < 0 || g_glob[k].t != T_NUM ? 0 : g_glob[k].u.f;
}
static float iv(Inst *i, const char *n)
{
    int k = var_id(n, 0); Val *v = i && k >= 0 ? var_ref(&i->vars, k, 0) : 0;
    return v && v->t == T_NUM ? v->u.f : 0;
}
static Inst *ob(const char *n) { int o = oid(n); return o < 0 ? 0 : inst_first(o); }
static const char *rname(void) { return g_names + g_rooms[g_room].name; }
static int in(const char *n) { if (g_bot > 30) return !strcmp(rname() + 3, n); return !strncmp(rname(), g_bot > 20 ? "rm_CH2_" : "rm_CH1_", 7) && !strcmp(rname() + 7, n); }

/* ---- walking: breadth-first search on the 10 px steps the player takes */
#define GW 172
#define GH 145
static u8 solid[GW * GH]; static u16 from[GW * GH], q[GW * GH];
static Inst *J; static int wstep = 10;                 /* pixels the player moves per frame */
static const char *const no2[9]; static int near_(float x, float y, float tx, float ty);
static int rockbad(float x, float y);
static int warp3(float x, float y);
static int blocked(float x, float y)
{
    static const char *no[] = {"scrnwarpUP", "scrnwarpDOWN", "scrnwarpLEFT", "scrnwarpRIGHT", "HOUSE_stairtrig", "HOUSE_exittrig",
        "HOUSE_L_scrntrig", "HOUSE_R_scrntrig", "HOUSE_UP_scrntrig", "HOUSE_DOWN_scrntrig", "shedwarp"};
    if (hit_at(J, x, y, oid("COLL"), 0)) return 1;
    if (g_bot > 30) return warp3(x, y);
    if (g_bot > 20) {
        for (int k = 0; k < 9; k++) if (inst_count(oid(no2[k])) && hit_at(J, x, y, oid(no2[k]), 0)) return 1;
        if (in("basement03") && gv("CH2_B3") < 1) {     /* only the tiles whose turn it is */
            static char nm[12][16]; Inst *h = ob("B3HANDLER"); int l = (int)iv(h, "lastTrig"), c = (int)iv(h, "clear");
            for (int k = 0; k < 12; k++) { sprintf(nm[k], "B3trig%02d", k); if ((c < 0 ? k != 0 : k != l && k != l + 1 && k) && hit_at(J, x, y, oid(nm[k]), 0)) return 1; }
        }
        return 0;
    }
    for (int k = 0; k < 11; k++) if (inst_count(oid(no[k])) && hit_at(J, x, y, oid(no[k]), 0)) return 1;
    return 0;
}
static Inst *wret;                                      /* when set: this body must do the touching, not the player */
static Inst *foe[16]; static int nfoe; static float foer;
/* first step towards the target; want: instance to touch, or 0 = the point (tx, ty) within tol */
static int walk(Inst *want, float tx, float ty, float tol)
{
    static int croom = -1, cx = -1, cy, cn, cs; const int S = wstep;
    int ox = ((int)floorf(J->x + .5f) % S + S) % S, oy = ((int)floorf(J->y + .5f) % S + S) % S, n = inst_count(oid("COLL"));
    if (g_bot > 20) for (int k = 0, id = oid("COLL"); k < g_ninst; k++) if (inst_match(g_inst[k], id)) n += g_inst[k]->sprite * 31 + (int)g_inst[k]->x;   /* gates change their picture */
    if (g_bot > 20 && in("basement03")) { Inst *h = ob("B3HANDLER"); n += 1000 * ((int)iv(h, "lastTrig") * 3 + (int)iv(h, "clear") + 2); }
    if (croom != g_room || cx != ox || cy != oy || cn != n || cs != S) { memset(solid, 0, sizeof solid); croom = g_room; cx = ox; cy = oy; cn = n; cs = S; }
    int sx = ((int)floorf(J->x + .5f) - ox) / S + 2, sy = ((int)floorf(J->y + .5f) - oy) / S + 2, s = sy * GW + sx;
    if (sx < 0 || sy < 0 || sx >= GW || sy >= GH) return 0;
    memset(from, 0, sizeof from);
    int h = 0, t = 0; q[t++] = s; from[s] = 0xffff;
    static const int dx[4] = {0, 0, -1, 1}, dy[4] = {-1, 1, 0, 0};
    while (h < t) {
        int c = q[h++], x = c % GW, y = c / GW; float px = (x - 2) * S + ox, py = (y - 2) * S + oy;
        int ok = wret && want ? hit_at(wret, px, py, want->id, 0) != 0 : tol < 0 ? near_(px, py, tx, ty) != 0 : want ? hit_at(J, px, py, want->id, 0) != 0 : fabsf(px - tx) <= tol && fabsf(py - ty) <= tol;
        if (ok && c != s && want && hit_at(J, px, py, oid("COLL"), 0)) continue;    /* touching it from inside a wall */
        if (ok) {
            if (c == s) return 0;
            int p = c;
            while (from[p] - 1 != s) p = from[p] - 1;
            int d = p - s;
            return d == -GW ? PB_UP : d == GW ? PB_DOWN : d == -1 ? PB_LEFT : PB_RIGHT;
        }
        if (c != s) {                                  /* the goal test came first: a goal may be an exit */
            if (!solid[c]) solid[c] = blocked(px, py) ? 2 : 1;
            if (solid[c] == 2) continue;
            int bad = g_bot == 23 && rockbad(px, py);
            if (wret && hit_at(wret, px, py, oid("wretchOverpassTrig"), 0)) bad = 1;
            for (int k = 0; k < nfoe; k++) if (fabsf(px - foe[k]->x) < foer && fabsf(py - foe[k]->y) < foer) bad = 1;
            if (bad) continue;
        }
        for (int d = 0; d < 4; d++) {
            int nx = x + dx[d], ny = y + dy[d], m = ny * GW + nx;
            if (nx < 0 || ny < 0 || nx >= GW || ny >= GH || from[m]) continue;
            from[m] = c + 1; q[t++] = m;
        }
    }
    return -1;
}
static int go(const char *o)
{
    Inst *w = ob(o); static int said = -1;
    int r = w ? walk(w, 0, 0, 0) : -1;
    if (r < 0 && said != g_room) { said = g_room; plat_log("[bot] frame %d %s: no way to %s%s\n", g_frame, rname(), o, w ? "" : " (missing)"); }
    return r < 0 ? 0 : r;
}
static int goat(const char *o, float x, float y)       /* the instance nearest to x, y */
{
    Inst *b = 0; float bd = 1e9f; int id = oid(o);
    for (int k = 0; k < g_ninst; k++) if (inst_match(g_inst[k], id)) { float d = fabsf(g_inst[k]->x - x) + fabsf(g_inst[k]->y - y); if (d < bd) { bd = d; b = g_inst[k]; } }
    int r = b ? walk(b, 0, 0, 0) : 0;
    return r < 0 ? 0 : r;
}

/* ---- facing and the cross */
static int facing(void)
{
    int s = (int)iv(J, "lastdir");
    if (g_bot > 30) return s == 1374 ? PB_UP : s == 1373 ? PB_DOWN : s == 1376 ? PB_LEFT : PB_RIGHT;
    if (g_bot > 20) return s == 1983 ? PB_UP : s == 1982 ? PB_DOWN : s == 1985 ? PB_LEFT : PB_RIGHT;
    return s == 1589 ? PB_UP : s == 1588 ? PB_DOWN : s == 1591 ? PB_LEFT : PB_RIGHT;
}
static int dirto(float x, float y) { float dx = x - J->x, dy = y - J->y; return fabsf(dx) > fabsf(dy) ? dx < 0 ? PB_LEFT : PB_RIGHT : dy < 0 ? PB_UP : PB_DOWN; }
static int held;                                       /* frames the cross has been down */
static int aim(float x, float y, int maxhold)
{
    int d = dirto(x, y);
    if (facing() != d) { held = 0; return d; }
    if (held++ >= maxhold) { held = -1; return 0; }
    return held == 0 ? 0 : PB_CROSS;
}

/* ---- the plan */
static int woods(int trow, int tcol)
{
    Inst *h = ob("woodsnavHANDLER"); if (!h) h = ob("ENDDEMO_woodsnavHANDLER");
    if (!h) return 0;
    int r = (int)iv(h, "roomrow"), c = (int)iv(h, "roomcol");
    int out = trow < 6 && gv("CH1_ENDDEMO") > 0;        /* from the house: only down leads away */
    if (r < 6 && c != tcol && !out) return go(c > tcol ? "scrnwarpLEFT" : "scrnwarpRIGHT");
    if (r != trow) return go(r > trow ? "scrnwarpUP" : "scrnwarpDOWN");
    if (c != tcol) return go(c > tcol ? "scrnwarpLEFT" : "scrnwarpRIGHT");
    return 0;
}
static int girl_fight(Inst *g)
{
    float ph = iv(g, "phase");
    if (ph == 1 || ph == 2 || ph == 6) {
        float d = hypotf(g->x - J->x, g->y - J->y);
        if (ph != 1 || d < 260) return aim(g->x, g->y, 60);
    }
    held = 0;
    return 0;
}
/* Looks 40 frames ahead: four legs of 10 frames, each a direction or standing still with the cross, against the
   chasing shadows (27 frames of rest, 27 frames of 7 px steps). Takes the first leg of the best plan. */
typedef struct { float x, y, hw, hh; int move, wait, run, chase, trk; } Sim;
#define LOOK 64
static float trx[8][LOOK], try_[8][LOOK]; static u8 trl[8][LOOK];      /* foretold ways of the things that follow a path */
static float tgx[LOOK], tgy[LOOK]; static u8 tgc[LOOK];                /* the target: place, and whether the cross hurts it */
static Sim sim0[8]; static int nsim;
static int free_at(int x, int y)
{
    int ox = (x % 10 + 10) % 10, oy = (y % 10 + 10) % 10, c = ((y - oy) / 10 + 2) * GW + (x - ox) / 10 + 2;
    if (c < 0 || c >= GW * GH) return 0;
    if (!solid[c]) solid[c] = blocked(x, y) ? 2 : 1;
    return solid[c] == 1;
}
static void sim_step(Sim *s, float jx, float jy, int t)
{
    if (!s->chase) { s->x = trl[s->trk][t] ? trx[s->trk][t] : -9999; s->y = try_[s->trk][t]; return; }
    if (!s->move) { if (!s->wait) { s->run = 27; s->move = 1; } else s->wait--; return; }
    if (!s->run) { s->wait = 27; s->move = 0; return; }
    float dx = jx - s->x, dy = jy - s->y, d = hypotf(dx, dy);
    if (d > 7) { s->x += dx / d * 7; s->y += dy / d * 7; }
    s->run--;
}
static void sims(void)
{
    nsim = 0;
    memset(tgc, 0, sizeof tgc);
    inst_bbox(J);
    for (int k = 0; k < nfoe && nsim < 8; k++) {
        Inst *f = foe[k]; Sim *s = &sim0[nsim++];
        inst_bbox(f);
        s->hw = ((f->br - f->bl) + (J->br - J->bl)) / 2 + 12; s->hh = ((f->bb - f->bt) + (J->bb - J->bt)) / 2 + 12;
        s->x = (f->bl + f->br) / 2 - ((J->bl + J->br) / 2 - J->x); s->y = (f->bt + f->bb) / 2 - ((J->bt + J->bb) / 2 - J->y);
        s->chase = f->obj == oid("shadow"); s->move = iv(f, "move") > 0; s->wait = iv(f, "moveCount"); s->run = iv(f, "moving");
        s->trk = k;
        if (!s->chase) {
            Inst c = *f; float ox = s->x - f->x, oy = s->y - f->y; int girl = f->obj == oid("trueGirl"), alive = 1, w = (int)iv(f, "wait");
            int ph = (int)floorf(iv(f, "phase") * 10 + .5f), bl = (int)iv(f, "blink");
            for (int t = 0; t < LOOK; t++) {
                if (girl && ph == 0 && !--bl) { ph = 11; path_begin(&c, 6, iv(f, "pathSpeed"), 0, 1); }
                else if (girl && ph >= 11 && c.path_pos == 1) {
                    if (!w) { ph = ph == 16 ? 11 : ph + 1; path_begin(&c, ph - 5, iv(f, "pathSpeed"), 0, 1); w = ph == 16 ? 100 : 45; } else w--;
                }
                if (c.path >= 0) path_step(&c); else if (!girl) alive = 0;
                trx[k][t] = c.x + ox; try_[k][t] = c.y + oy; trl[k][t] = alive;
                if (girl) { tgx[t] = c.x; tgy[t] = c.y; tgc[t] = (tgc[t] & 2) | (ph == 16); if (ph == 0) trl[k][t] = 0; }
                else if (f->obj == oid("trueGirlShot") && alive) tgc[t] |= 2;
            }
        }
    }
}
static int dodge(Inst *b, const int *sx, const int *sy)
{
    static const int dx[5] = {0, 0, -10, 10, 0}, dy[5] = {-10, 10, 0, 0, 0}, key[4] = {PB_UP, PB_DOWN, PB_LEFT, PB_RIGHT};
    enum { T = LOOK, N = 500 };
    static u8 keep[T]; static int keepf = -9; static u32 rs = 12345;
    u8 pl[T], bp[T]; float best = -1e9f; int bk;
    walk(0, J->x, J->y, 1);                            /* keeps the table of walls up to date */
    for (int t = 0; t < T; t++) { tgx[t] = b->x; tgy[t] = b->y; }
    sims();
    int girl = b->obj == oid("trueGirl");
    if (!girl) memset(tgc, 1, sizeof tgc);
    int jx0 = (int)floorf(J->x + .5f), jy0 = (int)floorf(J->y + .5f), ok[4];
    for (int k = 0; k < 4; k++) ok[k] = free_at(jx0 + 10 * (int)((b->x + sx[k] - jx0) / 10), jy0 + 10 * (int)((b->y + sy[k] - jy0) / 10));
#define RND(n) ((rs = rs * 1103515245 + 12345) >> 16) % (n)
    for (int plan = 0; plan < N; plan++) {             /* the last plan goes on, or random legs, or it with a new tail */
        int from_ = plan == 0 ? T : plan % 3 == 0 ? RND(T) : 0;
        if (keepf != g_frame - 1) from_ = 0;
        for (int f = 0; f < from_; f++) pl[f] = f + 1 < T ? keep[f + 1] : 4;
        for (int f = from_; f < T;) { int o = RND(6), n = 2 + RND(22); if (o > 4) o = 4; while (n-- && f < T) pl[f++] = o; }
        Sim s[8]; memcpy(s, sim0, sizeof s);
        int jx = jx0, jy = jy0, t = 0, hit = 0; float sc = 0, m = 400;
        for (; t < T && !hit; t++) {
            int o = pl[t], nx = jx + dx[o], ny = jy + dy[o];
            if (o < 4 && free_at(nx, ny)) { jx = nx; jy = ny; }
            float e = 1e9f;                            /* the sooner near the target the better */
            for (int k = 0; k < 4; k++) if (ok[k] || girl) e = fminf(e, fabsf(tgx[t] + sx[k] - jx) + fabsf(tgy[t] + sy[k] - jy));
            if (e < 1e8f) sc -= e * .02f;
            if (o == 4 && tgc[t]) for (int k = 0; k < 4; k++) if (fabsf(tgx[t] + sx[k] - jx) < 26 && fabsf(tgy[t] + sy[k] - jy) < 26) { sc += t && pl[t - 1] == 4 ? 12 : 2; break; }
            for (int k = 0; k < nsim; k++) { sim_step(&s[k], jx, jy, t); if (fabsf(s[k].x - jx) < s[k].hw && fabsf(s[k].y - jy) < s[k].hh) hit = 1; }
        }
        if (hit) sc -= 5000 - 60 * t;
        for (int k = 0; k < nsim; k++) m = fminf(m, hypotf(s[k].x - jx, s[k].y - jy));
        sc += m * .8f;
        if (sc > best) { best = sc; memcpy(bp, pl, T); }
    }
    memcpy(keep, bp, T); keepf = g_frame; bk = bp[0];
    if (bk < 4) { held = 0; return key[bk]; }
    return aim(b->x, b->y, 100000);
}
static int boss(void)
{
    Inst *b; nfoe = 0;
    Inst *hd = ob("BOSSgirlHANDLER");
    static const char *bad[] = {"shadow", "shadow2", "trueGirlShot"};
    
    for (int k = 0; k < 3; k++) {
        int id = oid(bad[k]);
        for (int i = 0; i < g_ninst && nfoe < 15; i++) if (inst_match(g_inst[i], id)) {
            foe[nfoe++] = g_inst[i];
        }
    }
    foer = 110;
    if ((b = ob("bossGirl"))) {
        float ph = iv(b, "phase"); int pos = (int)iv(b, "pos"); static int side;
        nfoe = 0;
        if (ph == 2 || ph == 2.5f) { side = 0; return aim(b->x, b->y, 100000); }
        held = 0;
        if (ph == 3) {                                 /* she rushes through from the far side: step out of the line */
            if (!side) {
                walk(0, J->x, J->y, 1);
                int a = 0, c = 0, x = (int)floorf(J->x + .5f), y = (int)floorf(J->y + .5f), v = pos & 1;
                while (a < 30 && free_at(v ? x - 10 * (a + 1) : x, v ? y : y - 10 * (a + 1))) a++;
                while (c < 30 && free_at(v ? x + 10 * (c + 1) : x, v ? y : y + 10 * (c + 1))) c++;
                side = v ? a > c ? PB_LEFT : PB_RIGHT : a > c ? PB_UP : PB_DOWN;
            }
            return iv(b, "rush") > 3 ? side : 0;
        }
        if (iv(b, "phase") == 6) return aim(b->x, b->y, 100000);
        int w = walk(0, 650, 540, 30);
        return w < 0 ? 0 : w;
    }
    if ((b = ob("sheetGirl")) && hd) {
        static const int sx[4] = {0, 0, -110, 110}, sy[4] = {130, -130, 0, 0};
        return dodge(b, sx, sy);
    }
    if ((b = ob("trueGirl"))) {
        static const int sx[4] = {0, 0, -110, 110}, sy[4] = {130, -130, 0, 0};
        if (nfoe > 7) nfoe = 7;
        foe[nfoe++] = b;
        return dodge(b, sx, sy);
    }
    nfoe = 0;
    if (gv("CH1_BOSSWIN") < 1) return hd ? 0 : go("bossTrig");
    return go("HOUSE_DOWN_scrntrig");
}
static int plan(void)
{
    Inst *e;
    nfoe = 0;
    if (gv("CH1_ENDDEMO") > 0) {                       /* walking back to the car */
        if ((e = ob("endMike"))) {
            if (gv("CH1_HASGUN") > 0 && fabsf(e->y - J->y) < 40 && !ob("bullet") && iv(e, "shot") == 0) return aim(e->x, J->y, 3);
            return 0;
        }
        static const struct { const char *o; int r, c; } sh[5] = {{0, 0, 0}, {"endGirl", 2, 0}, {"endClown", 2, 4}, {"endFox", 4, 1}, {"ending4Deer", 4, 3}};
        if (g_bot < 5 && gv("CH1_ENDING") == 0) {
            if ((e = ob(sh[g_bot].o))) {                 /* line up, then shoot */
                if (ob("bullet")) return 0;
                inst_bbox(e);
                float ex = (e->bl + e->br) / 2, ey = (e->bt + e->bb) / 2;
                if (fabsf(ex - J->x) < 15 || fabsf(ey - J->y) < 15) return aim(ex, ey, 3);
                int w = walk(0, J->x, ey, 9), v = walk(0, ex, J->y, 9);
                return w > 0 ? w : v < 0 ? 0 : v;
            }
            return woods(sh[g_bot].r, sh[g_bot].c);
        }
        if (in("START")) return go("endMikeTrig");
        return woods(6, 2);
    }
    if ((e = ob("abe")) && hypotf(e->x - J->x, e->y - J->y) < 420 && iv(e, "target") == oid("john")) return aim(e->x, e->y, 40);
    if ((e = ob("girlNME"))) return girl_fight(e);
    int key = gv("CH1_HASKEY") > 0, up = gv("CH1_GIRLUP") > 0, score = (int)gv("CH1_GIRLSCORE"), win = gv("CH1_BOSSWIN") > 0;
    if (in("cabinEXT") && !key) return go("shedwarp");
    if (in("cabinINSIDE")) return key ? ob("abeHANDLER") ? 0 : go("shedwarp") : go("key");
    if (in("houseEXT") && key) return go("door");
    if (in("1F_entrance")) return win ? gv("CH1_HASGUN") > 0 ? go("HOUSE_exittrig") : go("gunPickUp") : up ? go("HOUSE_stairtrig") : go("HOUSE_UP_scrntrig");
    if (in("kitchen")) return up ? go("HOUSE_DOWN_scrntrig") : go("HOUSE_stairtrig");
    if (in("B1_entrance")) return up ? go("HOUSE_stairtrig") : go("HOUSE_UP_scrntrig");
    if (in("B1_underkitchen")) return go(up ? "HOUSE_DOWN_scrntrig" : "HOUSE_L_scrntrig");
    if (in("B1_underliving") || in("B1_mannequinScare")) return go(up ? "HOUSE_R_scrntrig" : "HOUSE_DOWN_scrntrig");
    if (in("ritualroom")) return up ? go("HOUSE_UP_scrntrig") : go("TRIG_ritualroom");
    if (in("2F_girlsroom") || in("2F_boysroom")) return go("HOUSE_UP_scrntrig");
    if (in("2F_bathroom")) return go("HOUSE_R_scrntrig");
    if (in("2F_entrance")) return win ? goat("HOUSE_stairtrig", 1027, 930) : score < 6 ? go("HOUSE_L_scrntrig") : goat("HOUSE_stairtrig", 213, 188);
    if (in("ATTIC_entrance")) return go(win ? "HOUSE_stairtrig" : "HOUSE_UP_scrntrig");
    if (in("ATTIC_boss")) return boss();
    if (in("masterbedroom") || in("living")) return go("HOUSE_R_scrntrig");
    return key ? woods(0, 2) : woods(2, 4);
}
/* menus: buttons at a number of frames after entering the room (same as work/mkkeys.py) */
static int menukey(int since)
{
    static const struct { short room, t; u16 b; } m[] = {{604, 20, PB_DOWN}, {604, 28, PB_DOWN}, {604, 40, PB_CROSS}, {604, 80, PB_CROSS}, {7, 40, PB_CROSS}, {7, 80, PB_CROSS},
        {8, 40, PB_CROSS}, {8, 90, PB_CROSS}, {9, 40, PB_DOWN}, {9, 90, PB_CROSS}, {10, 40, PB_DOWN}, {10, 52, PB_DOWN}, {10, 70, PB_CROSS},
        {12, 48, PB_DOWN}, {12, 60, PB_DOWN}, {12, 72, PB_DOWN}, {12, 84, PB_DOWN}, {12, 96, PB_DOWN}, {12, 115, PB_CROSS}, {12, 135, PB_CROSS}};
    for (unsigned k = 0; k < sizeof m / sizeof *m; k++) if (m[k].room == g_room && since >= m[k].t && since < m[k].t + 2) return m[k].b;
    return 0;
}
#include "bot_ch2.h"
static u32 bot3(void);
u32 bot_buttons(void)
{
    static int room = -1, since, still, deaths; static float st[8], lx, ly;
    static const char *sn[8] = {"CH1_HASKEY", "CH1_GIRLUP", "CH1_GIRLSCORE", "CH1_GIRLBOSS", "CH1_BOSSWIN", "CH1_HASGUN", "CH1_ENDDEMO", "CH1_ENDING"};
    if (!g_bot || g_room < 0) return 0;
    if (g_bot > 30) return bot3();
    if (g_bot > 20) return bot2();
    if (room != g_room) {
        room = g_room; since = g_frame;
        plat_log("[bot] frame %d enters %s\n", g_frame, rname());
        if (in("mortem")) plat_log("[bot] death %d\n", ++deaths);
        if (!strncmp(rname(), "rm_CH1_ending", 13)) g_botdone = 1;
        if (g_botdone && !in("gameOver") && strncmp(rname(), "rm_CH1_end", 10) && !in("demonDeer")) { g_botdone = 2; plat_log("[bot] FINISHED at frame %d, %d deaths\n", g_frame, deaths); }
    }
    for (int k = 0; k < 8; k++) { float v = gv(sn[k]); if (v != st[k]) { st[k] = v; plat_log("[bot] frame %d %s = %g\n", g_frame, sn[k], (double)v); } }
    if (in("gameOver")) return g_frame - since > 100 && g_frame - since < 130 ? (g_frame % 30 < 2 ? PB_CROSS : 0) : g_frame % 40 == 0 ? PB_CROSS : g_frame & 1 ? PB_DOWN : 0;
    if ((g_room >= 7 && g_room < 13) || g_room == 604) return g_botdone ? 0 : menukey(g_frame - since);
    J = ob("john");
    if (J && in("ATTIC_boss") && g_frame % 150 == 0) { Inst *h = ob("BOSSgirlHANDLER"); if (h) plat_log("[bot] frame %d john %d,%d b %x boss stage %g health %g\n", g_frame, (int)J->x, (int)J->y, (unsigned)g_btnprev, (double)iv(h, "stage"), (double)iv(h, "girlhealth")); }
    if (!J || iv(J, "canmove") < 1) { held = 0; return g_frame % 20 < 2 ? PB_CROSS : g_frame % 20 == 10 && !J ? PB_CIRCLE : 0; }
    u32 b = plan();
    if (J->x == lx && J->y == ly) still++; else still = 0;
    lx = J->x; ly = J->y;
    if (still > 400 && still % 40 < 2) {
        if (still > 1500) g_botdone = 2;
        if (still % 400 < 2) plat_log("[bot] frame %d stuck in %s at %g,%g pressing %x\n", g_frame, rname(), (double)J->x, (double)J->y, (unsigned)b);
        return still % 80 < 2 ? PB_CROSS : PB_CIRCLE;
    }
    return b;
}
#include "bot_ch3.h"
static int warp3(float x, float y)
{
    for (int k = 0; k < NWG; k++) if (wg[k].from == g_room && inst_count(oid(wg[k].obj)) && hit_at(J, x, y, oid(wg[k].obj), 0)) return 1;
    return 0;
}
#endif
