/* Chapter 3 part of the test player; included by bot.c. g_bot 31..33 = ending 1..3 */
#include "bot_ch3_wg.h"
#define NWG (int)(sizeof wg / sizeof *wg)
static int roomid(const char *n) { for (int k = 0; k < 400; k++) if (!strcmp(g_names + g_rooms[k].name, n)) return k; return -1; }
/* breadth-first over the exits found in the game code: the exit object to take from here towards room `to` */
static const char *route(int to)
{
    static short prev[400]; static short q_[400]; int h = 0, t = 0;
    memset(prev, 0, sizeof prev); q_[t++] = g_room; prev[g_room] = -1;
    while (h < t) {
        int c = q_[h++];
        for (int k = 0; k < NWG; k++) {
            if (wg[k].from != c || prev[wg[k].to]) continue;
            if (c == g_room && !ob(wg[k].obj)) continue;
            prev[wg[k].to] = k + 1; q_[t++] = wg[k].to;
            if (wg[k].to == to) { int e = k; while (wg[e].from != g_room) e = prev[wg[e].from] - 1; return wg[e].obj; }
        }
    }
    return 0;
}
static int to_room(const char *n)
{
    char b[64]; snprintf(b, sizeof b, "rm_%s", n);
    const char *e = route(roomid(b));
    if (!e) { static int said = -1; if (said != g_room) { said = g_room; plat_log("[bot] frame %d no route %s -> %s\n", g_frame, rname(), b); } return 0; }
    return go(e);
}
static int free_at(int x, int y);
static int is_mode(const char *o, const char *m)
{
    Inst *i = ob(o); int k = var_id("mode", 0); Val *v = i && k >= 0 ? var_ref(&i->vars, k, 0) : 0;
    return v && v->t == T_STR && !strcmp(v->u.s->s, m);
}
static int gurney(float x, float y, float tol)        /* 55 px a press, and a bigger body than on foot */
{
    Inst *j = J; int s = wstep; J = ob("johnGurney"); wstep = 55;
    int k = walk(0, x, y, tol); J = j; wstep = s;
    if (k < 0) { static int said = -1; if (said != g_room) { said = g_room; plat_log("[bot] frame %d gurney: no way to %g,%g in %s\n", g_frame, (double)x, (double)y, rname()); } }
    return k > 0 && g_frame % 11 < 2 ? k : 0;
}
static int clinic(void)
{
    Inst *e;
    if (ob("clinicLeavePrompt")) return g_frame % 20 < 2 ? PB_CROSS : 0;
    if (ob("johnGurney")) {                             /* strapped down: keep still while he searches */
        const char *h = in("clinicB1b") ? "hideAndSeekJeffrey" : "hideAndSeekJeffrey2";
        if (ob(h) && !is_mode(h, "doneSearching") && !(is_mode(h, "search3") && ob(h)->y < 300)) {       /* out of his sight and still */
            if (in("clinicB1b")) return J->y < 560 || J->x > 400 ? gurney(300, 610, 40) : 0;
            return J->x > 460 || J->y < 640 ? gurney(390, 767, 30) : 0;      /* he comes down the corridor */
        }
        if (in("clinicB1b")) return gurney(636, 1000, 40);
        return J->x > 900 ? 0 : gurney(955, 767, 30);       /* far enough right the gurney stops and the cop comes */
    }
    if ((e = ob("battleJeffrey"))) {                    /* the cop's bullets do the harm: just keep away (10 px a frame to his 6) */
        static const short wp[][2] = {{250, 640}, {1050, 640}, {460, 420}, {830, 420}, {648, 880}, {460, 690}, {830, 690}, {648, 480}};
        float ex = e->x, ey = e->y; int k = 0; u8 tried[8] = {0};
        float d = hypotf(ex - J->x, ey - J->y); static int calm; static float px, py;
        if (d > 330) {                                  /* stroll if nothing happens: the cop needs a fresh line */
            if (++calm < 240) return 0;
            int w = (g_frame / 120) % 8; k = walk(0, wp[w][0], wp[w][1], 30); return k > 0 ? k : 0;
        }
        calm = 0;
        foe[0] = e; nfoe = 1;
        foer = fmaxf(fabsf(ex - J->x), fabsf(ey - J->y)) - 5; foer = foer > 130 ? 130 : foer < 40 ? 40 : foer;      /* never wall itself in */
        for (int n = 0; n < 8 && k <= 0; n++) {
            int best = -1; float bs = -1e9f;
            for (int w = 0; w < 8; w++) { float v = hypotf(wp[w][0] - ex, wp[w][1] - ey) - 0.6f * hypotf(wp[w][0] - J->x, wp[w][1] - J->y); if (!tried[w] && v > bs) { bs = v; best = w; } }
            tried[best] = 1; k = walk(0, wp[best][0], wp[best][1], 30);
        }
        nfoe = 0;
        return k > 0 ? k : aim(ex, ey, 100000);           /* cornered: hold him off with the cross */
    }
    if (gv("JEFFREYKILLED") > 0) {
        if (in("clinicEXT01")) return go("clinicCarTrig");
        return to_room("clinicEXT01");
    }
    if (gv("ENTERCLINIC") < 1 || !strncmp(rname(), "rm_clinicEXT", 12)) {      /* the back way: under the fence, from the west */
        if (in("clinicEXT01")) return J->y > 830 && J->x < 500 ? goat("scrnwarpDOWN", 262, 1031) : go("scrnwarpLEFT");
        if (in("clinicEXT02")) return J->y > 830 ? go("scrnwarpRIGHT") : wk(J->x, 940, 20);
    }
    if (gv("RESCUED") > 0) return in("clinicB1a") ? goat("scrnwarpUP", 1012, 539) : in("clinic03") ? goat("scrnwarpUP", 666, 102)
        : in("clinic01") ? wk(648, 420, 30) : to_room("clinic01");
    if (gv("HASCROWBAR") < 1) return in("clinic04") ? go("crowbar") : to_room("clinic04");
    if (ob("jeffrey")) return 0;                        /* being caught is the story */
    if (in("clinic01")) return ob("trig_boards") ? go("trig_boards") : goat("scrnwarpDOWN", 636, 990);
    if (in("clinic03")) return ob("trig_boards") ? go("trig_boards") : goat("scrnwarpUP", 1008, 540);
    return to_room("clinic01");
}
/* ---- the apartments: floors are reached by the lift */
static int floor_of(int r)
{
    if (r >= 182 && r <= 188) return 1;
    if (r >= 189 && r <= 194) return 2;
    if (r >= 195 && r <= 202) return 3;
    if (r >= 203 && r <= 205) return 4;
    if (r >= 206 && r <= 211) return 5;
    if (r >= 212 && r <= 215) return 6;
    if (r >= 228 && r <= 231) return 10;
    return 0;
}
static const short hall[11] = {0, 182, 189, 195, 203, 206, 212, 216, 220, 225, 228};
static int lift_want = 1;
static int apt(int to)                                  /* towards room `to` (its number) */
{
    int want = floor_of(to), here = floor_of(g_room); Inst *h;
    if (in("INTelevator")) {
        lift_want = want;
        if ((int)gv("DESTINATION") == hall[want]) return J->x > 720 && J->y < 420 ? PB_LEFT : go("scrnwarpUP");      /* keep off the panel */
        int k = walk(0, 794, 290, 14); if (k > 0) return k;
        return facing() != PB_UP ? PB_UP : 0;
    }
    if (here == want) { char n[64]; snprintf(n, sizeof n, "%s", g_names + g_rooms[to].name + 3); return to_room(n); }
    if (here && g_room == hall[here]) return go("scrnwarpUP");
    if (here) { char n[64]; snprintf(n, sizeof n, "%s", g_names + g_rooms[hall[here]].name + 3); return to_room(n); }
    return 0;
}
static int liftscreen(void)                             /* John is away while the panel is up */
{
    Inst *h = ob("elevatorHANDLER");
    if (!h || iv(h, "traveling") > 0 || iv(h, "doorsOpening") > 0 || iv(h, "doorsClosing") > 0) return 0;
    int row = (lift_want - 1) / 5, col = (lift_want - 1) % 5, r = (int)iv(h, "selRow"), c = (int)iv(h, "selCol");
    int k = r > row ? PB_UP : r < row ? PB_DOWN : c > col ? PB_LEFT : c < col ? PB_RIGHT : PB_CROSS;
    return g_frame % 8 < 2 ? k : 0;
}
static int door(float x)                                 /* walk up against a locked door */
{
    if (J->y <= 305 && fabsf(J->x - x) <= 25) return PB_UP;
    int k = walk(0, x, 295, 15); return k > 0 ? k : PB_UP;
}
static int at_y(float y, const char *exit_, int key)      /* reach the lane, then leave through that side */
{
    if (fabsf(J->y - y) > 60) {                        /* first away from the doorway just used */
        if (J->x < 300) return PB_RIGHT;
        if (J->x > 990) return PB_LEFT;
        int k = walk(0, J->x, y, 30); if (k > 0) return k;
        return J->y < y ? PB_DOWN : PB_UP;
    }
    return go(exit_) ? go(exit_) : key;
}
static int dark_way_down(void)                          /* lift only goes to 4: down by the stairs to the basement */
{
    if (in("stairsR")) return at_y(760, "scrnwarpLEFT", PB_LEFT);
    if (in("stairsL")) return at_y(760, "scrnwarpRIGHT", PB_RIGHT);
    if (in("4F") || in("4B")) return go("scrnwarpRIGHT");
    /* ritual barriers cut floors 3 and 2 in half: go round through the flats */
    if (in("3B") || in("INT3B")) return go("scrnwarpUP");
    if (in("INT3Bb") || in("INT3Bc")) return go("scrnwarpLEFT");
    if (in("INT3Bd") || in("INT3Be")) return go("scrnwarpDOWN");
    if (in("3A")) return go("scrnwarpLEFT");
    if (in("2A")) return go("scrnwarpUP");
    if (in("INT2A")) return go("INT2AsecretStair");
    if (in("INT2Aa")) { if (J->x < 1040 || J->y > 300) { int k = walk(0, 1089, 264, 30); if (k > 0) return k; } return PB_UP; }
    if (in("INT2B")) { if (J->y < 820) { int k = walk(0, 300, 860, 30); if (k > 0) return k; } return go("scrnwarpDOWN"); }
    if (in("2B")) return go("scrnwarpRIGHT");
    if (in("1B") || in("1F") || in("1A")) return go("scrnwarpLEFT");
    if (in("stairsToB1") || in("moreStairsToB1")) return go("scrnwarpDOWN");
    if (in("B1a")) return go("scrnwarpRIGHT");
    if (in("B1b")) return go("cruz");
    return 0;
}
static int bless(float sx, float sy, float tx, float ty)    /* stand at s and hold the cross on t */
{
    if (fabsf(J->x - sx) > 40 || fabsf(J->y - sy) > 40) { int k = walk(0, sx, sy, 30); if (k > 0) return k; }
    return aim(tx, ty, 100000);
}
static int climb_out(void)                              /* basement to the ground floor */
{
    if (in("B1c") || in("B1b")) return go("scrnwarpLEFT");
    if (in("B1a") || in("moreStairsToB1")) return go("scrnwarpUP");
    if (in("stairsToB1")) return go("scrnwarpRIGHT");
    return -1;
}
static int finale(void)
{
    Inst *e; int k;
    if (gv("ALU") > 0 || gv("LISADEAD") > 0) {          /* over: see Lisa, then out of the building */
        if (in("INT5Aa")) return gv("LISAAFTERMATH") < 1 && ob("LisaAftermath") ? go("LisaAftermath") : go("scrnwarpDOWN");
        if (in("APText")) return go("aptCarTrig");
        if (in("1F")) return go("scrnwarpDOWN");
        return apt(182);
    }
    if ((e = ob("B1b_peekaboo")) && in("B1b") && iv(e, "aggro") > 0) {      /* stay and drive it off: leaving only makes it faster */
        float ph = iv(e, "phase");
        if (ph >= 1 && ph < 2) return aim(e->x, e->y, 100000);
        held = 0; k = walk(0, 640, 660, 60); return k > 0 ? k : 0;
    }
    if (gv("SEALACTIVATED") < 1 || (gv("SEAL_a") >= 1 && gv("SEAL_b") >= 1)) {      /* at the sealed door in 5A */
        if ((k = climb_out()) >= 0) return k;
        if (!in("INT5Aa")) return apt(209);
        if (gv("SEALACTIVATED") < 1) return bless(648, 400, 648, 250);
        return go("scrnwarpUP");
    }
    if (gv("SEAL_b") < 1) {                             /* the knife in 2A */
        if ((k = climb_out()) >= 0) return k;
        return in("INT2A") ? bless(610, 400, 610, 270) : apt(192);
    }
    if (in("B1c")) return bless(820, 480, 820, 360);    /* the mask */
    if (in("B1b") || in("B1a")) return go("scrnwarpRIGHT");
    if (in("moreStairsToB1") || in("stairsToB1")) return go("scrnwarpDOWN");
    if (in("1A")) return go("scrnwarpLEFT");
    return apt(185);
}
static int beam(float x, float y)      /* the light is 170 wide and 300 long: get the target into it, never into John */
{
    float dx = x - J->x, dy = y - J->y, ax = fabsf(dx), ay = fabsf(dy);
    int wide = ax > ay;
    float along = wide ? ax : ay, off = wide ? ay : ax;
    static int kite;
    if (along < 80) kite = 1; else if (along > 200) kite = 0;
    if (kite) {                                        /* open a gap first: turning round costs a step toward it */
        static const int key[4] = { PB_UP, PB_DOWN, PB_LEFT, PB_RIGHT }, mx[4] = { 0, 0, -1, 1 }, my[4] = { -1, 1, 0, 0 };
        int best = 0; float bv = -1;
        for (int n = 0; n < 4; n++) {
            float room = 0; while (room < 200 && !blocked(J->x + mx[n] * (room + 20), J->y + my[n] * (room + 20))) room += 20;
            if (room < 20) continue;
            float v = hypotf(J->x + mx[n] * room - x, J->y + my[n] * room - y);
            if (v > bv) { bv = v; best = key[n]; }
        }
        held = 0; if (best) return best;
    }
    if (along > 280) { held = 0; int k = walk(0, x, y, 200); if (k > 0) return k; }
    if (off > 75) { held = 0; return wide ? dy < 0 ? PB_UP : PB_DOWN : dx < 0 ? PB_LEFT : PB_RIGHT; }
    return aim(x, y, 100000);
}
static int aptboss(void)
{
    Inst *l = ob("lisa"), *a = ob("alu"); float ph = a ? iv(a, "phase") : -1;
    if (!l && (gv("ALU") > 0 || gv("LISADEAD") > 0)) return go("scrnwarpDOWN") ? go("scrnwarpDOWN") : walk(0, 648, 1000, 20) > 0 ? walk(0, 648, 1000, 20) : PB_DOWN;
    if (ob("possessedJohn")) {                          /* fight it: steer away from her */
        Inst *p = ob("possessedJohn");
        if (!l) return 0;
        int left = p->x < l->x, up = p->y < l->y;          /* both axes away outruns its own pull */
        if (p->x < 260) left = 0; else if (p->x > 1040) left = 1;
        if (p->y < 340) up = 0; else if (p->y > 900) up = 1;
        return (left ? PB_LEFT : PB_RIGHT) | (up ? PB_UP : PB_DOWN);
    }
    if (a && ph >= 1.4f && ph < 2) {                    /* it hid in an urn: cleanse that one */
        char n[24]; snprintf(n, sizeof n, "bossPotaThingy0%d", (int)iv(a, "potaTarget") - 851);
        Inst *u = ob(n);
        if (u) { float sx = u->x < 600 ? u->x + 170 : u->x > 700 ? u->x - 170 : u->x, sy = u->x >= 600 && u->x <= 700 ? u->y + 170 : u->y; return bless(sx, sy, u->x, u->y); }
    }
    if (a && ph >= 4) return beam(a->x, a->y);
    if (l && iv(l, "phase") >= 1 && iv(l, "phase") < 1.4f) return beam(l->x, l->y);
    held = 0;
    int k = walk(0, 648, 720, 30); return k > 0 ? k : 0;
}
static int washington(void)
{
    if (in("DC_start")) return go("scrnwarpLEFT");
    if (in("DC_standoff") || in("DC_behind")) return go("scrnwarpUP");
    if (in("DC1")) { if (J->x < 900 || J->y < 900) { int k = walk(0, 1090, 920, 30); if (k > 0) return k; } return PB_DOWN; }   /* the right-hand door */
    if (in("DC2")) {                                    /* turn each idol to the colour that opens the stair */
        static const struct { const char *o; int want; float sx, sy, tx, ty; } idol[] = {
            {"DC_motherMoon", 1, 560, 448, 413, 448}, {"DC_daughterChalice", 3, 730, 448, 875, 441},
            {"DC_spiritBird", 6, 560, 798, 413, 798}, {"DC_fallenStar", 5, 710, 798, 854, 798}};
        static int cur = -1;
        for (int n = 0; n < 4; n++) {
            Inst *i = ob(idol[n].o);
            if (!i || (int)iv(i, "state") == idol[n].want) continue;
            if (cur != n * 8 + (int)iv(i, "state")) { cur = n * 8 + (int)iv(i, "state"); held = 0; return 0; }   /* let the light go between colours */
            return bless(idol[n].sx, idol[n].sy, idol[n].tx, idol[n].ty);
        }
        return go("DC_secretStair");
    }
    return 0;
}
static int apartment(void)
{
    if (in("boss")) return aptboss();
    if (in("APText") && gv("ALU") < 1 && gv("LISADEAD") < 1) return go("scrnwarpUP");
    if (ob("giveCrossPrompt")) return g_frame % 20 < 2 ? PB_CROSS : 0;
    if (gv("SACRIFICE") < 1) {
        if (gv("LISAAPTDOOR") < 1 && gv("HASKEY") < 1) return in("INT3B") ? go("key") : apt(198);
        if (gv("LISAAPTDOOR") < 1) return in("5A") ? door(648) : apt(207);
        if (gv("MAINTDOOR") < 1 && gv("MAINTKEY") < 1) return in("INT5Ab") ? go("maintKey") : apt(211);
        if (gv("MAINTDOOR") < 1) return in("10A") ? door(648) : apt(229);
        return in("maint") ? go("hatchButton") : apt(231);
    }
    if (gv("LIGHTSON") < 1) {
        if (gv("HASCAM") < 1) return in("4B") ? go("camera") : apt(205);
        return dark_way_down();
    }
    return finale();
}
static int plan3(void)
{
    Inst *e; nfoe = 0;
    if (!strncmp(rname(), "rm_1986_", 8) && rname()[strlen(rname()) - 1] == '2') {    /* 1986 again: up to the kitchen and back for the cross */
        int back = gv("FB2_B") > 0;
        if (in("1986_ritualroom2")) {
            if (back) return go("FB2_cross");
            if (gv("FB2_A") < 1) return ob("FB2_ritualeRomanum") ? go("FB2_ritualeRomanum") : 0;
            return go("1986_HOUSE_UP_scrntrig");
        }
        if (in("1986_B1_underliving2")) return go(back ? "1986_HOUSE_DOWN_scrntrig" : "1986_HOUSE_R_scrntrig");
        if (in("1986_B1_underkitchen2")) return go(back ? "1986_HOUSE_L_scrntrig" : "1986_HOUSE_DOWN_scrntrig");
        if (in("1986_B1_entrance2")) return go(back ? "1986_HOUSE_UP_scrntrig" : "1986_HOUSE_stairtrig");
        if (in("1986_kitchen2")) return !back ? go("FB2_kitchenTrig") : gv("FB2_C") > 0 ? go("1986_HOUSE_stairtrig") : 0;
    }
    if (!strncmp(rname(), "rm_1986_", 8)) {             /* 1986: go down to the ritual room with Allred */
        if (in("1986_ATTIC_boss") && ob("FB1_amyInAttic")) return PB_UP;
        if (in("1986_B1_entrance") && (e = ob("CH3_allred")) && iv(e, "phase") < 1) return wk(940, 190, 20);      /* he only follows once passed */
        if (in("1986_ritualroom")) {
            if (!(e = ob("CH3_allred"))) return to_room("1986_B1_entrance");
            if (J->y > 520 && hypotf(e->x - J->x, e->y - J->y) < 180) return 0;
            int k = walk(e, 0, 0, 0); if (k <= 0) k = wk(e->x, 640, 40); return k;
        }
        return to_room("1986_ritualroom");
    }
    if (!strncmp(rname(), "rm_FB3_", 7)) {              /* 1986 once more: from the ritual room up to the attic */
        if (in("FB3_ATTIC_boss")) return ob("FB3_AmyAtticTrig") ? go("FB3_AmyAtticTrig") : 0;
        if (in("FB3_2F_entrance")) return goat("1986_HOUSE_stairtrig", 213, 188);
        return to_room("FB3_ATTIC_boss");
    }
    if (!strncmp(rname(), "rm_DC", 5)) return washington();
    if (ob("carLeavePrompt")) return g_frame % 20 < 2 ? PB_CROSS : 0;         /* the cross stands on Yes */
    if ((g_room >= 177 && g_room <= 234 && g_room != 180) || in("boss")) return apartment();
    if (in("CH3_johnHouseEXT")) return go("johnCarTrig");
    if (!strncmp(rname(), "rm_CH3_john", 11)) return to_room("CH3_johnHouseEXT");
    if (!strncmp(rname(), "rm_clinic", 9)) return clinic();
    return 0;
}
static int menukey3(int since)
{
    static const struct { short room, t; u16 b; } m[] = {{604, 20, PB_DOWN}, {604, 28, PB_DOWN}, {604, 40, PB_CROSS}, {604, 80, PB_CROSS}, {7, 40, PB_CROSS}, {7, 80, PB_CROSS}, {8, 40, PB_CROSS}, {8, 90, PB_CROSS},
        {9, 40, PB_DOWN}, {9, 52, PB_DOWN}, {9, 64, PB_DOWN}, {9, 90, PB_CROSS}, {16, 40, PB_DOWN}, {16, 52, PB_DOWN}, {16, 70, PB_CROSS}, {18, 48, PB_DOWN}, {18, 60, PB_DOWN}, {18, 72, PB_DOWN}, {18, 95, PB_CROSS}, {18, 115, PB_CROSS}};
    for (unsigned k = 0; k < sizeof m / sizeof *m; k++) if (m[k].room == g_room && since >= m[k].t && since < m[k].t + 2) return m[k].b;
    return 0;
}
static u32 bot3(void)
{
    static int room = -1, since, still, deaths; static float lx, ly, st[48];
    static const char *sn[] = {"DAY", "FB1_1FENTRANCE", "FB1_1FKITCHEN", "FB1_B1RITUALROOM", "FB1_WARPTOATTIC", "HASCROSS", "CH3_ENDING", "ENTERCLINIC", "HASCROWBAR", "JEFFREY", "RESCUED", "JEFFREYBATTLE", "JEFFREYKILLED", "COPRIOT", "REMOVEBOARDS", "GURNEY", "FB2_A", "FB2_B", "FB2_C",
        "ENTERAPTS", "HASKEY", "LISAAPTDOOR", "MAINTKEY", "MAINTDOOR", "SACRIFICE", "DESTINATION", "HASCAM", "LIGHTSON", "FIRSTPOSSESSION", "SEAL_a", "SEAL_b", "SEALACTIVATED", "ALU", "LISADEAD", "LISAAFTERMATH", "DEMOENDING", "PARKOUTSIDEAPTS"};
    if (room != g_room) {
        room = g_room; since = g_frame; still = 0;
        plat_log("[bot] frame %d enters %s\n", g_frame, rname());
        if (in("mortem")) plat_log("[bot] death %d\n", ++deaths);
        if (!strncmp(rname(), "rm_CH3_ending", 13)) g_botdone = 1;
        else if (g_botdone && !in("gameOver")) { g_botdone = 2; plat_log("[bot] FINISHED at frame %d, %d deaths\n", g_frame, deaths); }
    }
    for (unsigned k = 0; k < sizeof sn / sizeof *sn; k++) { float v = gv(sn[k]); if (v != st[k]) { st[k] = v; plat_log("[bot] frame %d %s = %g\n", g_frame, sn[k], (double)v); } }
    if (g_room == 604 || (g_room >= 7 && g_room < 19)) return g_botdone ? 0 : menukey3(g_frame - since);
    if (in("gameOver")) return g_frame % 40 < 2 && g_frame - since > 60 ? PB_CROSS : 0;
    if (in("elevatorScrn")) return liftscreen();
    J = ob("john"); still++;
    if (J && (J->x != lx || J->y != ly)) { still = 0; lx = J->x; ly = J->y; }
    if (still > 4000) { if (g_botdone < 2) plat_log("[bot] frame %d GIVES UP in %s\n", g_frame, rname()); g_botdone = 2; return 0; }
    if (!J || (iv(J, "canmove") < 1 && !(in("boss") && ob("possessedJohn")))) { held = 0; return still > 2500 && still % 60 < 14 ? PB_CIRCLE : g_frame % 20 < 2 ? PB_CROSS : 0; }
    if (in("boss") && g_frame % 100 == 0) { Inst *l = ob("lisa"), *q = ob("alu");
        plat_log("[bot] boss f%d john %g,%g lisa %g hp %g alu %g hp %g\n", g_frame, (double)J->x, (double)J->y, l ? (double)iv(l, "phase") : -9., l ? (double)iv(l, "hp") : 0., q ? (double)iv(q, "phase") : -9., q ? (double)iv(q, "hp") : 0.); }
    u32 b = plan3();
    if (still > 30 && still % 40 < 6 && in("INT5Aa") && (gv("ALU") > 0 || gv("LISADEAD") > 0)) return J->x < 636 ? PB_RIGHT : PB_LEFT;   /* caught on a corner */
    if (still > 300 && still % 900 == 0) plat_log("[bot] frame %d still in %s at %g,%g pressing %x\n", g_frame, rname(), (double)J->x, (double)J->y, (unsigned)b);
    if (still > 400 && still % 40 < 2) return PB_CROSS;
    return b;
}
