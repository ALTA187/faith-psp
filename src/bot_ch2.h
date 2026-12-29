/* Chapter 2 part of the test player; included by bot.c. g_bot 21..23 = ending 1..3 */
typedef struct { int kind, w; float x, y, hw, hh, v, vx, vy, ox, oy, a, b, cx, cy; Inst *i; int bad; float gx, gy; } F2;
/* kinds: 0 stands, 1 comes for the player at v (after w frames), 2 goes straight on, 3 sine sweep, 4 waits w then rushes to the
   mirrored point, 5 keeps its distance (ox, oy) for w frames, then comes at v, 6 runs to (gx, gy) at v after w frames, 7 pentagram
   bad: 0 harmless, 1 deadly, 2 deadly but driven off by the cross, 9 driven off */
static F2 f2s[14]; static int nf2;
static float ptx[6], pty[6];
static F2 *f2add(Inst *i, int kind, float v, int bad)
{
    if (nf2 == 14) return &f2s[13];
    F2 *f = &f2s[nf2++]; memset(f, 0, sizeof *f);
    inst_bbox(i); inst_bbox(J);
    f->i = i; f->kind = kind; f->v = v; f->bad = bad; f->x = i->x; f->y = i->y; f->vx = i->hsp; f->vy = i->vsp;
    f->hw = ((i->br - i->bl) + (J->br - J->bl)) / 2 + 10; f->hh = ((i->bb - i->bt) + (J->bb - J->bt)) / 2 + 10;
    f->cx = (i->bl + i->br) / 2 - i->x - ((J->bl + J->br) / 2 - J->x); f->cy = (i->bt + i->bb) / 2 - i->y - ((J->bt + J->bb) / 2 - J->y);
    return f;
}
static void f2step(F2 *f, float jx, float jy)
{
    float tx = jx, ty = jy;
    switch (f->kind) {
    case 0: return;
    case 2: f->x += f->vx; f->y += f->vy; return;
    case 3: f->y += f->a * sinf(f->b * (f->w++ + f->ox)); f->x += f->vx; return;
    case 4: if (f->w > 0) { f->w--; return; }
        if (!f->w) { f->w = -1; float d = hypotf(jx - f->x, jy - f->y) + .1f; f->vx = (jx - f->x) / d * f->v; f->vy = (jy - f->y) / d * f->v; }
        f->x += f->vx; f->y += f->vy; return;
    case 5: if (f->w > 0) { f->w--; f->x = jx + f->ox; f->y = jy + f->oy; return; } break;
    case 6: if (f->w > 0) { f->w--; return; } tx = f->gx; ty = f->gy; break;
    case 7: if (f->w > 0) { if (!--f->w) { f->x = ptx[0]; f->y = pty[0]; } return; }
        { int n = (int)f->ox; if (n > 5) return; tx = ptx[n]; ty = pty[n]; if (hypotf(tx - f->x, ty - f->y) < 32) f->ox += 1; } break;
    case 1: if (f->w > 0) { f->w--; return; }
    }
    float d = hypotf(tx - f->x, ty - f->y), v = f->v;
    if (d > fabsf(v)) { f->x += (tx - f->x) / d * v; f->y += (ty - f->y) / d * v; }
}
/* does the cross held at (x, y) facing o reach (tx, ty)? */
static int reach(int o, float x, float y, float tx, float ty)
{
    float fw = o == 0 ? y - ty : o == 1 ? ty - y : o == 2 ? x - tx : tx - x, lat = o < 2 ? tx - x : ty - y;
    return fw > 30 && fw < 290 && fabsf(lat) < 55;
}
static int near_(float x, float y, float tx, float ty)  /* 1 + a direction in which the cross surely reaches, or 0 */
{
    for (int d = 0; d < 4; d++) {
        float fw = d == 0 ? y - ty : d == 1 ? ty - y : d == 2 ? x - tx : tx - x, lat = d < 2 ? tx - x : ty - y;
        if (fw > 50 && fw < 240 && fabsf(lat) < 25) return d + 1;
    }
    return 0;
}
static int holdcross(void) { return (g_btnprev & PB_CROSS) && gv("CH2_HOLYON") != 1 ? 0 : PB_CROSS; }   /* let go once if the game dropped it */
/* tgt: index of what the cross should hit (-1 none: go to gx, gy). want: distance to keep. Keeps the last plan and betters it */
static int fight(int tgt, float want, float gx, float gy)
{
    static const int dx[5] = {0, 0, -10, 10, 0}, dy[5] = {-10, 10, 0, 0, 0}, key[4] = {PB_UP, PB_DOWN, PB_LEFT, PB_RIGHT};
    enum { T = LOOK, N = 500 };
    static u8 keep[T]; static int keepf = -9; static u32 rs = 12345;
    u8 pl[T], bp[T]; float best = -1e9f;
    walk(0, J->x, J->y, 1);
    int jx0 = (int)floorf(J->x + .5f), jy0 = (int)floorf(J->y + .5f), f0 = facing();
    f0 = f0 == PB_UP ? 0 : f0 == PB_DOWN ? 1 : f0 == PB_LEFT ? 2 : 3;
    memset(bp, 4, T);
    for (int plan = 0; plan < N; plan++) {
        int from_ = plan == 0 ? T : plan % 3 == 0 ? RND(T) : 0;
        if (keepf != g_frame - 1) from_ = 0;
        for (int f = 0; f < from_; f++) pl[f] = f + 1 < T ? keep[f + 1] : 4;
        for (int f = from_; f < T;) { int o = RND(7), n = o > 3 ? 8 + RND(30) : 1 + RND(20); if (o > 4) o = 4; while (n-- && f < T) pl[f++] = o; }
        F2 s[14]; memcpy(s, f2s, sizeof *s * nf2);
        int jx = jx0, jy = jy0, t = 0, hit = 0, fc = f0; float sc = 0, m = 400;
        for (; t < T && !hit; t++) {
            int o = pl[t], nx = jx + dx[o], ny = jy + dy[o];
            if (o < 4) { fc = o; if (free_at(nx, ny)) { jx = nx; jy = ny; } }
            for (int k = 0; k < nf2; k++) {
                float ox = s[k].x, oy = s[k].y;
                if (s[k].bad == 9) continue;
                f2step(&s[k], jx, jy);
                if (s[k].bad && s[k].kind == 5 && s[k].w > 0) continue;
                for (int h = 0; h < 2 && s[k].bad; h++) {          /* fast ones could jump over the player */
                    float px = h ? s[k].x : (ox + s[k].x) / 2, py = h ? s[k].y : (oy + s[k].y) / 2;
                    if (fabsf(px + s[k].cx - jx) < s[k].hw && fabsf(py + s[k].cy - jy) < s[k].hh) hit = 1;
                }
            }
            for (int k = 0; k < nf2 && o == 4; k++) if (s[k].bad != 9 && (k == tgt || s[k].bad == 2) && reach(fc, jx, jy, s[k].x, s[k].y)) {
                sc += (k == tgt ? 10 : 6) * (1.2f - t / (float)T) + (t && pl[t - 1] == 4 ? 1 : 0);
                if (s[k].bad == 2) s[k].bad = 9;                   /* the cross drives it off */
            }
            if (tgt >= 0) { float d = hypotf(s[tgt].x - jx, s[tgt].y - jy); sc -= fabsf(d - want) * .004f; }
            else sc -= hypotf(gx - jx, gy - jy) * .004f;
        }
        if (hit) sc -= 5000 - 60 * t;
        for (int k = 0; k < nf2; k++) if (s[k].bad && s[k].bad != 9) m = fminf(m, hypotf(s[k].x - jx, s[k].y - jy));
        sc += m * .1f;
        if (sc > best) { best = sc; memcpy(bp, pl, T); }
    }
    memcpy(keep, bp, T); keepf = g_frame;
    return bp[0] < 4 ? key[bp[0]] : holdcross();
}
/* stand where the cross reaches (x, y), then hold it */
static int zap(float x, float y)
{
    static const int k4[4] = {PB_UP, PB_DOWN, PB_LEFT, PB_RIGHT};
    int d = near_(J->x, J->y, x, y);
    if (d) return facing() == k4[d - 1] ? holdcross() : k4[d - 1];
    int r = walk(0, x, y, -1);
    return r < 0 ? 0 : r;
}
static int alli(const char *n, Inst **o, int max)
{
    int id = oid(n), c = 0;
    if (id < 0) return 0;
    for (int k = 0; k < g_ninst && c < max; k++) if (g_inst[k]->active && !g_inst[k]->dead && inst_match(g_inst[k], id)) o[c++] = g_inst[k];
    return c;
}
#define PH(i) ((int)floorf(iv(i, "phase") * 100 + .5f))
static int witch2(Inst *w)
{
    int b = (int)iv(w, "battle"), ph = PH(w); Inst *th[8]; F2 *f;
    if (b == 0) return zap(w->x, w->y);
    if (b == 1) {
        f2add(w, 0, 0, 1);
        int n = alli("thrall", th, 8);
        for (int k = 0; k < n; k++) {
            float ag = iv(th[k], "aggro");
            if (ag == 2) continue;
            f = f2add(th[k], 1, 25, 2); f->w = ag == 0 ? (int)iv(th[k], "aggroTimer") : 0;
        }
        return fight(0, 180, 0, 0);
    }
    if (b == 2) {
        if (ph == 110) f2add(w, 1, iv(w, "aggroSpeed"), 2);
        else if (ph == 120) {
            if (iv(w, "behindYouAggro") > 0) f2add(w, 1, 8, 2);
            else { int d = (int)iv(w, "behindDir"); f = f2add(w, 5, 8, 0); f->w = 99; f->ox = d == 2 ? 200 : d == 3 ? -200 : 0; f->oy = d == 0 ? 200 : d == 1 ? -200 : 0; }
        } else if (ph == 130) f2add(w, 2, 0, 0);
        else return fight(-1, 0, 650, 600);
        return fight(0, 200, 0, 0);
    }
    float mo = iv(w, "morph") == 2 ? 200 : 125;
    if (ph == 110) { f = f2add(w, 3, 0, 1); f->a = 30; f->b = .25f; f->w = (int)iv(w, "t"); f->ox = iv(w, "tmod"); }
    else if (ph == 120) {
        int d = (int)iv(w, "surrDir"); f = f2add(w, 5, 25, 2); f->w = (int)iv(w, "phaseOnePointTwoTimer");
        f->oy = d == 0 ? -mo : d == 2 ? mo : 0; f->ox = d == 1 ? mo : d == 3 ? -mo : 0;
        if (iv(w, "phaseOnePointTwoTimer") <= 0) f->kind = 1;
    }
    else if (ph == 130) { f = f2add(w, 6, 25, 1); f->w = (int)iv(w, "phaseOnePointThreeTimer"); f->gx = iv(w, "swoiseX"); f->gy = iv(w, "swoiseY"); }
    else if (ph == 140) f2add(w, 1, iv(w, "aggroSpeed"), 1);
    else if (ph == 150) {
        Inst *p = ob("witchPentagram");
        if (!p) return fight(-1, 0, 650, 600);
        for (int k = 0; k < 6; k++) {
            static const int px[6] = {-140, 0, 135, -160, 160, -140}, py[6] = {-150, 160, -150, 30, 30, -150};
            ptx[k] = p->x + px[k]; pty[k] = p->y + py[k];
        }
        f = f2add(w, 7, 30, 1); f->w = (int)iv(w, "wait"); f->ox = iv(w, "nextPoint");
    }
    else if (ph == 250) { f = f2add(w, 1, 25, 2); f->w = (int)iv(w, "phaseTwoPointFiveTimer"); }
    else return fight(-1, 0, 650, 600);
    return fight(0, 200, 0, 0);
}
/* ending 3: walk the pentagram with the bleeding player; the blood falls 60 px below the player's origin */
static const char *const rk[6] = {"pentaRock01", "pentaRock02", "pentaRock03", "pentaRock04", "pentaRock05", "pentaRock06"};
static int rocktgt = -1;
static int inrock(int k, float x, float y, float m)
{
    Inst *e = ob(rk[k]); if (!e) return 0;
    inst_bbox(e); return x > e->bl - m && x < e->br + m && y + 60 > e->bt - m && y + 60 < e->bb + m;
}
static int rockbad(float x, float y)                   /* a stone out of turn */
{
    if (rocktgt < 0) return 0;
    for (int k = 0; k < 6; k++) if (k != rocktgt && inrock(k, x, y, 14) && !inrock(k, J->x, J->y, 14)) return 1;
    return 0;
}
static int stones(void)
{
    static const char *v[6] = {"rock01", "rock02", "rock03", "rock04", "rock05", "rock06"};
    Inst *h = ob("pentaRockHANDLER"), *e; int n = 0;
    while (n < 6 && iv(h, v[n]) > 0) n++;
    if (n == 6 || !(e = ob(rk[n]))) return 0;
    inst_bbox(e); rocktgt = n;
    int k = walk(0, (e->bl + e->br) / 2, (e->bt + e->bb) / 2 - 60, 12);
    if (k < 0) k = walk(0, (e->bl + e->br) / 2, (e->bt + e->bb) / 2 - 60, 32);
    rocktgt = -1;
    static int said = -1; if (said != n) { said = n; plat_log("[bot] frame %d stones done %d, way %d\n", g_frame, n, k); }
    return k < 0 ? 0 : k;
}
static int foes2(int *key)                             /* is there something to fight? */
{
    Inst *e; F2 *f; nf2 = 0;
    if ((e = ob("witch")) && !in("sanct_MiriamEncounter")) { *key = witch2(e); return 1; }
    if ((e = ob("stalkerDemon"))) {
        int p = PH(e);
        if (p != 100) { *key = fight(-1, 0, 650, 560); return 1; }
        f2add(e, 1, iv(e, "aggroSpeed"), iv(e, "flee") > 0 ? 1 : 2);
        *key = iv(e, "flee") > 0 ? fight(-1, 0, 650, 560) : fight(0, 200, 0, 0); return 1;
    }
    if ((e = ob("confessionDemon"))) {
        int p = PH(e);
        if (p == 200) { *key = 0; return 1; }
        f = f2add(e, 1, p == 150 ? 10 : iv(e, "aggroSpeed"), 1);
        if (p == 50 || p == 0) f->w = (int)iv(e, "phasePointFiveTimer");
        else if (p == 125) f->w = 30 + (int)iv(e, "phaseOnePointTwoFiveTimer");
        else if (p == 150) f->w = (int)fmaxf(0, iv(e, "phaseOnePointFiveTimer"));
        *key = fight(0, 230, 0, 0); return 1;
    }
    if ((e = ob("mazeDemon")) && PH(e) > 0 && PH(e) < 200) {
        f = f2add(e, 1, 6, 1); if (PH(e) == 50) f->w = (int)iv(e, "phasePointFiveTimer");
        *key = fight(0, 230, 0, 0); return 1;
    }
    if ((e = ob("mistDemon")) && PH(e) > 0 && PH(e) < 200) { f2add(e, 2, 0, 1); *key = fight(0, 200, 0, 0); return 1; }
    if ((e = ob("c1demon")) && PH(e) > 0 && PH(e) < 200) {
        if (PH(e) == 150) { f = f2add(e, 3, 0, 1); f->a = 15; f->b = .2f; f->w = (int)iv(e, "t"); f->ox = iv(e, "tmod"); }
        else f2add(e, 1, iv(e, "aggroSpeed"), iv(e, "aggroSpeed") > 0);
        *key = fight(0, 230, 0, 0); return 1;
    }
    if ((e = ob("churchDemonKamikaze"))) { f2add(e, 1, 30, 1); *key = fight(-1, 0, 650, 600); return 1; }
    if ((e = ob("churchDemon"))) {
        int p = PH(e);
        if (p == 0) { *key = zap(e->x, e->y); return 1; }
        if (p == 200) { *key = 0; return 1; }
        if (p == 100) f2add(e, 2, 0, 1);
        else if (p == 150) { f = f2add(e, 4, 25, 1); f->w = (int)iv(e, "phaseTimer"); if (iv(e, "warpCount") < 2) f->w += 40; }
        else { *key = fight(-1, 0, 650, 600); return 1; }
        *key = fight(0, 230, 0, 0); return 1;
    }
    if ((e = ob("basementDemon")) && PH(e) != 300) {
        int p = PH(e);
        if (p == 0 && iv(e, "startFight") < 1) { *key = zap(e->x, e->y); return 1; }
        if (p == 0) f2add(e, 0, 0, 1);
        else if (p == 200) f2add(e, 1, 5, 1);
        else { *key = fight(-1, 0, 650, 600); return 1; }
        *key = fight(0, 210, 0, 0); return 1;
    }
    if ((e = ob("thrall")) && in("tunn_NWlore") && PH(e) == 100) { f2add(e, 1, 16, 2); *key = fight(0, 200, 0, 0); return 1; }
    if ((e = ob("bedMike"))) {
        if (PH(e) == 100) { *key = zap(e->x, e->y); return 1; }
        if (PH(e) == 0 && iv(e, "monologueStart") < 1) { int r = walk(e, 0, 0, 0); *key = r < 0 ? 0 : r; return 1; }
        *key = 0; return 1;
    }
    return 0;
}
static const char *const no2[9] = {"scrnwarpUP", "scrnwarpDOWN", "scrnwarpLEFT", "scrnwarpRIGHT", "churchEnterExit", "hiddenStaircase", "tombWarp", "wretchOverpassTrig", "tombMirror"};
static int wk(float x, float y, float tol) { int k = walk(0, x, y, tol); return k < 0 ? 0 : k; }
/* the child runs off when the player faces it from nearby: never turn towards it */
static int scares(int o, float x, float y, Inst *c)
{
    float fw = o == 0 ? y - c->y : o == 1 ? c->y - y : o == 2 ? x - c->x : c->x - x, lat = o < 2 ? c->x - x : c->y - y;
    return fw > -10 && fw < 360 && fabsf(lat) < 125;
}
static int gently(int k)
{
    static const int kk[4] = {PB_UP, PB_DOWN, PB_LEFT, PB_RIGHT}, dx[4] = {0, 0, -10, 10}, dy[4] = {-10, 10, 0, 0};
    Inst *c = ob("followingChild"); int o = -1;
    for (int d = 0; d < 4; d++) if (k == kk[d]) o = d;
    if (!c || iv(c, "spooked") > 0 || o < 0 || !scares(o, J->x + dx[o], J->y + dy[o], c)) return k;
    int a = o < 2 ? 2 : 0;
    for (int t = 0; t < 2; t++) {
        int d = a + ((o < 2 ? c->x > J->x : c->y > J->y) ? t : 1 - t);      /* aside, away from it first */
        if (!scares(d, J->x + dx[d], J->y + dy[d], c) && free_at((int)floorf(J->x + dx[d] + .5f), (int)floorf(J->y + dy[d] + .5f))) return kk[d];
    }
    return 0;
}
static int still;
static int plan2(void)
{
    static const char *U = "scrnwarpUP", *D = "scrnwarpDOWN", *L = "scrnwarpLEFT", *R = "scrnwarpRIGHT"; Inst *e; int k;
    int mir = gv("CH2_MIRROR") > 0, score = (int)gv("CH2_CEMSCORE"), hk = gv("CH2_HASKEY") > 0, cd = gv("CH2_CHURCHDEMON") > 0;
    nfoe = 0;
    if (foes2(&k)) return k;
    static const struct { const char *r; int dir; } t[] = {{"tutStart", 3}, {"aptBasement", 0}, {"johnStart", 0}, {"trail01", 3}, {"trail02", 0}, {"cemGates", 0}, {"cemB3", 0},
        {"realCemB1", 0}, {"treeDemon", 0}, {"trees", 0}, {"scarecrow2", 1}, {"basement", 1}, {"basement02", 3}, {"basement04", 0}, {"churchExit", 1}, {"trailToBodies", 3},
        {"hell01", 1}, {"hell02", 3}, {"hell03", 0}, {"demoFinal", 0}, {"drainageDitch_b", 0}, {"candyTunnel", 0}, {"tunn_entrance", 0}, {"tunn_eastLore", 0}, {"tunn_NWlore", 3}, {"tunn_thrallPipes", 3},
        {"tunn_pipe01", 0}, {"tunn_pipe02", 0}, {"tunn_pipe03", 3}, {"tunn_section2start", 1}, {"tunn_section2lore", 3}, {"tunn_openPipe02", 0}, {"tunn_pipe04", 0}, {"tunn_pipe05", 3},
        {"tunn_pipe06", 0}, {"sanct_MiriamEncounter", 0}, {"sanct_coop", 0}, {"johnRoom", 3}, {"johnHall", 3}, {"tunn_clues", 3}, {"lost_a", 1}, {"lost_b", 1}, {"lost_c", 1}};
    const char *dn[4] = {U, D, L, R};
    if (g_bot == 23) {
        int child = ob("followingChild") != 0, sac = gv("CH2_CHILDSACRIFICE") > 0, cf = gv("CH2_CONFESSIONDEMON") > 0;
        if (hk && score >= 5 && gv("CH2_JOHNSTARTPENTAGRAM") < 1) {       /* back to the start with the bleeding hand */
            if (in("cemB2") || in("cemB3") || in("trail01")) return go(D);
            if (in("cemGates")) return J->y < 560 && (e = ob("cemeteryGateClosed")) && iv(e, "open") < 1 ? wk(650, 440, 20) : go(D);
            if (in("trail02")) return go(L);
            if (in("johnStart")) return stones();
        }
        if (cd && !cf) {
            static int was; if ((e = ob("followingChild")) && (int)iv(e, "spooked") != was) { was = (int)iv(e, "spooked"); plat_log("[bot] frame %d child spooked %d in %s at %g,%g john %g,%g\n", g_frame, was, rname(), (double)e->x, (double)e->y, (double)J->x, (double)J->y); }
            if (gv("CH2_CONFESSION") < 1) {                /* the confession has to be heard first */
                if (in("C2_loreDemonRoom") || in("B3_entrance")) return go(L);
                if (in("B2_killRoom")) return go(D);
                if (in("A3_shaltRoom")) return go(U);
            }
            Inst *c = ob("followingChild"); float cdist = c ? hypotf(c->x - J->x, c->y - J->y) : 0; static int side = -1;
            if (!in("churchEXT2")) side = -1;
            if (in("churchEXT2") && child) {               /* lead it to the side of the door, or it stands in the way inside */
                if (side < 0) { k = wk(960, 720, 15); if (!k && cdist < 170) side = 1; return gently(k); }
                return go("churchEnterExit");
            }
            if (in("churchEXT2")) return go(sac ? "churchEnterExit" : U);
            if (in("scarecrow2")) {                        /* wait for it with the back turned */
                if (cdist < 230 && child) return go(D);
                return facing() == PB_DOWN ? 0 : J->y > 1012 ? PB_UP : PB_DOWN;
            }
            if (in("C2_loreDemonRoom")) return go(L);
            if (in("B2_killRoom")) return go(D);
            if (in("B3_entrance")) return gently(go(child || sac ? L : "churchEnterExit"));
            if (in("A3_shaltRoom")) return sac ? wk(322, 880, 5) : child ? wk(175, 880, 15) : go(R);
        }
        if (in("hellishDemonArena")) return ob("lore_confession") ? go("lore_confession") : 0;
    }
    if (in("apt")) return gv("CH2_MIKEESCAPE") > 0 ? goat(U, 461, 237) : go(D);
    if (in("aptHallway")) { e = ob("cineMike"); return e && (k = walk(e, 0, 0, 0)) > 0 ? k : 0; }
    if (in("cemGates") && J->y > 560 && (e = ob("cemeteryGateClosed")) && iv(e, "open") < 1) return wk(650, 710, 20);
    if (in("cemB2")) return score >= 5 && hk ? go(U) : !mir || score == 4 || score == 5 ? go("tombWarp") : gv("CH2_MAZEDEMON") < 1 || gv("CH2_MISTDEMON") < 1 ? go(L) : go(R);
    if (in("tomb")) return !mir || score == 4 ? go("tombMirror") : score >= 5 && !hk ? go("key") : go(D);
    if (in("cemA2")) return go(gv("CH2_MAZEDEMON") < 1 ? U : gv("CH2_MISTDEMON") < 1 ? D : R);
    if (in("cemA3")) return gv("CH2_MISTDEMON") > 0 ? go(U) : wk(650, 400, 40);
    if (in("cemA1")) {
        if (gv("CH2_MAZEDEMON") > 0) return go(D);
        if (gv("CH2_MAZEMASTER") < 1) { int p = (int)gv("CH2_MAZEPATH"); return go(p == 0 ? R : p == 2 ? L : U); }
        return wk(650, 660, 30);
    }
    if (in("cemC2")) {                                 /* the thing to clean is in a pen that opens only to the south */
        if (gv("CH2_C1DEMON") > 0) return go(L);
        if (gv("CH2_C2GATETRIG") > 0) { k = walk(ob(U), 0, 0, 0); return k < 0 ? go(D) : k; }
        if (!(e = ob("C2gateTrig"))) return 0;
        return walk(0, e->x, e->y, -1) < 0 ? go(D) : zap(e->x, e->y);
    }
    if (in("cemC3")) {
        float x = gv("CH2_C2GATETRIG") > 0 ? 300 : 1190;
        if (J->y < 50 && fabsf(J->x - x) < 90) return PB_UP;
        return wk(x, 30, 60) ? wk(x, 30, 60) : PB_UP;
    }
    if (in("cemC1")) return gv("CH2_C1DEMON") > 0 ? go(D) : wk(650, 660, 30);
    if (in("cemB1")) return ob("realB1trig") ? go("realB1trig") : ob("lilGateLock") ? go("lilGateLock") : go(D);
    if (in("churchEXT2")) return go("churchEnterExit");
    if (!cd && ob("screenSwitchHANDLER") && ob("church2HANDLER")) return 0;      /* hurrying from room to room is punished */
    if (in("B3_entrance")) return go(U);
    if (in("B2_killRoom")) return cd ? go("hiddenStaircase") : go(R);
    if (in("C2_loreDemonRoom")) return go(cd ? L : U);
    if (in("C1_crossRoom") || in("B1_notRoom") || in("A2_thouRoom")) return go(D);
    if (in("A3_shaltRoom")) return go(R);
    if (in("basement03")) {
        if (gv("CH2_B3") > 0) return go(R);
        static char nm[10][16]; e = ob("B3HANDLER"); int l = e ? (int)iv(e, "lastTrig") : 0, c = e ? (int)iv(e, "clear") : -1;
        for (int i = 0; i < 10; i++) sprintf(nm[i], "B3trig0%d", i);
        return go(nm[c < 0 || l > 8 ? 0 : l + 1]);
    }
    if (in("bodies")) return go("lore_bodies");
    if (g_bot > 21 && ob("wretch") && (in("drainageDitch_a") || in("drainageDitch_b") || in("drainageDitch_secret"))) {
        int mur = gv("CH2_MURDER") > 0, up = iv(ob("wretch"), "overpass") > 0;      /* the man stands on the bridge: up the left slope, back down for the way out */
        static int said; if (said++ % 25 == 0 && said < 1500) plat_log("[bot] frame %d ditch %s john %g,%g up %d murder %d\n", g_frame, rname() + 20, (double)J->x, (double)J->y, up, mur);
        if (in("drainageDitch_secret")) { if (fabsf(J->x - (mur ? 650 : 300)) < 30) return PB_UP; k = wk(mur ? 650 : 300, 200, 24); if (!k) k = wk(mur ? 650 : 300, 60, 60); return k ? k : PB_UP; }
        if (mur && up && in("drainageDitch_b")) {      /* a truck comes along y = 728 once the player is below 700: cross in one go */
            if (J->x > 330 && J->y <= 700) { k = wk(311, 640, 13); if (k) return k; }
            return PB_DOWN;
        }
        if (mur == up) return go(D);
        if (in("drainageDitch_a")) return go(U);
        if (!mur && (e = ob("guy"))) { wret = ob("wretch"); k = walk(e, 0, 0, 0); wret = 0; return k > 0 ? k : 0; }
        if (mur && ob("truck") && iv(ob("truck"), "go") > 0) return 0;
    }
    if (in("drainageDitch_b") && ob("wretch") && ob("wretchOverpassTrig")) return go("wretchOverpassTrig");
    /* the pipe is reached by walking behind the wall from the next room */
    if (in("tunn_toFirstPipe")) return J->y < 263 ? go(U) : go(D);
    if (in("tunn_openPipe")) return J->y < 263 ? J->y > 236 ? PB_UP : PB_LEFT : wk(919, 226, 30);
    if (in("tunn_peekaboo")) return (e = ob("peekaboo")) && PH(e) >= 0 ? 0 : go(U);          /* stand still until it has gone */
    if (in("tunn_beforeDemon")) return go(gv("CH2_TUNNDEMON") > 0 ? U : D);
    if (in("tunn_demon")) return gv("CH2_TUNNDEMON") > 0 ? go(U) : ob("flashlight") ? go("flashlight") : 0;
    if (in("sanct_entrance")) return hk || gv("CH2_BAPHDOOR") > 0 ? ob("baphDoor") ? go("baphDoor") : go(U) : go(R);
    if (in("sanct_blindOnes")) {
        Inst *b[4]; int n = alli("blindOne", b, 3), im = gv("CH2_MIRIAMIMAGE") > 0; float near = 1e9f;
        for (int i = 0; i < n; i++) { f2add(b[i], 1, 5, 1); near = fminf(near, hypotf(b[i]->x - J->x, b[i]->y - J->y)); foe[i] = b[i]; }
        e = hk ? ob(L) : im ? ob(R) : ob("MiriamImage");
        if (!e) return 0;
        nfoe = n; foer = 120;
        k = !hk && !im ? (near < 150 ? -1 : near_(J->x, J->y, e->x, e->y) ? zap(e->x, e->y) : walk(0, e->x, e->y, -1)) : walk(e, 0, 0, 0);
        nfoe = 0;
        return k >= 0 ? k : fight(-1, 0, hk ? 150 : im ? 1150 : 650, 600);
    }
    if (in("sanct_key")) return hk ? go(L) : go("key");
    if (in("johnLiving")) return ob("lore_garcia") ? go("lore_garcia") : go(U);
    if (in("johnKitchen")) return go(U);
    for (unsigned i = 0; i < sizeof t / sizeof *t; i++) if (in(t[i].r)) return go(dn[t[i].dir]);
    return 0;
}
static int menukey2(int since)
{
    static const struct { short room, t; u16 b; } m[] = {{604, 20, PB_DOWN}, {604, 28, PB_DOWN}, {604, 40, PB_CROSS}, {604, 80, PB_CROSS}, {7, 40, PB_CROSS}, {7, 80, PB_CROSS}, {8, 40, PB_CROSS}, {8, 90, PB_CROSS},
        {9, 40, PB_DOWN}, {9, 52, PB_DOWN}, {9, 90, PB_CROSS}, {13, 40, PB_DOWN}, {13, 52, PB_DOWN}, {13, 70, PB_CROSS}, {15, 48, PB_DOWN}, {15, 60, PB_DOWN}, {15, 72, PB_DOWN}, {15, 95, PB_CROSS}, {15, 115, PB_CROSS}};
    for (unsigned k = 0; k < sizeof m / sizeof *m; k++) if (m[k].room == g_room && since >= m[k].t && since < m[k].t + 2) return m[k].b;
    return 0;
}
static u32 bot2(void)
{
    static int room = -1, since, deaths; static float st[32], lx, ly;
    static const char *sn[] = {"CH2_MIKEESCAPE", "CH2_MIRROR", "CH2_CEMSCORE", "CH2_MAZEPATH", "CH2_MAZEMASTER", "CH2_HASKEY", "CH2_LILGATE", "CH2_CHURCHDEMON", "CH2_CONFESSION", "CH2_B3", "CH2_MURDER",
        "CH2_STRANDED", "CH2_TUNNDEMON", "CH2_MIRIAMIMAGE", "CH2_BAPHDOOR", "CH2_MIRIAMMORPH", "CH2_GARCIAISALIVE", "CH2_STALKER", "CH2_CONFESSIONDEMON", "CH2_ENDING", "CH2_JOHNSTARTPENTAGRAM", "CH2_CHILDSACRIFICE"};
    if (room != g_room) {
        room = g_room; since = g_frame; still = 0;
        plat_log("[bot] frame %d enters %s\n", g_frame, rname());
        if (in("mortem")) plat_log("[bot] death %d\n", ++deaths);
        if (!strncmp(rname(), "rm_CH2_ending", 13)) g_botdone = 1;
        else if (g_botdone && !in("gameOver")) { g_botdone = 2; plat_log("[bot] FINISHED at frame %d, %d deaths\n", g_frame, deaths); }
    }
    for (unsigned k = 0; k < sizeof sn / sizeof *sn; k++) { float v = gv(sn[k]); if (v != st[k]) { st[k] = v; plat_log("[bot] frame %d %s = %g\n", g_frame, sn[k], (double)v); } }
    if (g_room == 604 || (g_room >= 7 && g_room < 16)) return g_botdone ? 0 : menukey2(g_frame - since);
    if (in("gameOver")) return g_frame % 40 < 2 && g_frame - since > 60 ? PB_CROSS : 0;
    J = ob("john"); still++;
    if (J && (J->x != lx || J->y != ly)) { still = 0; lx = J->x; ly = J->y; }
    if (still > 4000) { if (g_botdone < 2) plat_log("[bot] frame %d GIVES UP in %s\n", g_frame, rname()); g_botdone = 2; return 0; }
    if (in("bodies") && (!J || iv(J, "canmove") < 1) && g_frame % 20 > 2) return g_frame & 1 ? PB_DOWN : 0;   /* a long article */
    if (in("tunn_peekaboo") && (!J || iv(J, "canmove") < 1)) return 0;
    if (!J || iv(J, "canmove") < 1) { held = 0; return still > 2500 && still % 60 < 14 ? PB_CIRCLE : g_frame % 20 < 2 ? PB_CROSS : 0; }
    wstep = ob("wretch") ? 25 : ob("garcia") ? 8 : 10;
    u32 b = plan2();
    if (g_frame % 150 == 0 && nf2 && still < 300) {
        Inst *f = f2s[0].i;
        plat_log("[bot] frame %d john %d,%d foe %s %d,%d phase %g hp %g battle %g\n", g_frame, (int)J->x, (int)J->y, g_names + g_obj[f->obj].name, (int)f->x, (int)f->y, (double)iv(f, "phase"), (double)iv(f, "hp"), (double)iv(f, "battle"));
    }
    if (still > 300 && still % 900 == 0) plat_log("[bot] frame %d still in %s at %g,%g pressing %x\n", g_frame, rname(), (double)J->x, (double)J->y, (unsigned)b);
    if (still > 400 && still % 40 < 2 && !in("tunn_peekaboo")) return PB_CROSS;
    return b;
}
