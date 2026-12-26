/*
 * TEST.C - Tandy Pinball physics and rules regression.
 *
 * Builds on a host C compiler with -DHOSTMAIN, and natively with
 * Microsoft C 6 /G0 /Gw as a Windows app that writes C:\PINTEST.LOG.
 * The replay checksum must match between the two: the native build uses
 * 16-bit int, so any overflow the host can't see changes the checksum.
 */
#ifdef HOSTMAIN
#include <stdio.h>
#include <limits.h>
#else
#define WINVER 0x0300
#include <windows.h>
#endif
#include "PHYSICS.H"

#define CHECK(x) do { if (!(x)) return __LINE__; } while (0)

static void run(int n) { while (n-- > 0) tick(); }

static void plunge(int hold)
{
    setplunger(1);
    run(hold);
    setplunger(0);
}

static void place(int x, int y, int ivx, int ivy)
{
    state = ST_PLAY;
    bx = x * Q; by = y * Q; vx = ivx; vy = ivy; fx = fy = 0;
}

/* Fastest upward speed in the next n ticks (larger = harder shot). */
static int bestup(int n)
{
    int i, k, top = 0;
    for (i = 0; i < n; ++i)
        for (k = 0; k < SUBSTEPS; ++k) {
            substep();
            if (-vy > top) top = -vy;
        }
    return top;
}

static long replay(unsigned long n)
{
    unsigned seed = 7;
    long sum = 0;
    unsigned long t;
    reset();
    for (t = 0; t < n; ++t) {
        seed = (unsigned)((seed * 109U + 89U) & 32767U);
        if (state == ST_OVER) { setplunger(1); setplunger(0); }
        if (state == ST_LANE) plunge(10 + (int)(seed % 11));
        setflip(1, (seed >> 3) & 1);
        setflip(0, (seed >> 7) & 1);
        tick();
        sum = sum * 31 + score + bx + by + vx + vy;
        sum &= 0x0FFFFFFFL;
    }
    return sum;
}

/* A completed bank can be open when the ball enters its cabinet.
 * Test exact tick admission, not a replacement simulation. */
static void bankseed(void)
{
    reset(); newgame();
    place(125,103,960,600);
    targets=7; resettick=5; score=6500; bonus=6; hits=3; events=0;
}

static int bankclear(void)
{
    return state==ST_OVER || bx<=(134-BALL_R)*Q || bx>=(144+BALL_R)*Q ||
           by<=(98-BALL_R)*Q || by>=(141+BALL_R)*Q;
}

static int target_reset_tests(void)
{
    int i, clear, cx,cy,cvx,cvy,cfx,cfy;
    unsigned e, control;
    /* Fractional Q6 positions immediately inside/on/outside every
       radius-expanded edge, a live ball in the cabinet, and unrelated
       plunger or playfield positions. */
    static const struct { int x,y,dx,dy,xv,yv,hold; } cases[] = {
        {139,120,0,0,0,0,1}, {137,106,0,0,-200,-100,1},
        {141,132,0,0,-900,-500,1},
        {134-BALL_R,118,1,0,-120,0,1},
        {134-BALL_R,118,0,0,-120,0,0},
        {134-BALL_R,118,-1,0,-120,0,0},
        {144+BALL_R,120,-1,0,120,0,1},
        {144+BALL_R,120,0,0,120,0,0},
        {144+BALL_R,120,1,0,120,0,0},
        {139,98-BALL_R,0,1,0,-120,1},
        {139,98-BALL_R,0,0,0,-120,0},
        {139,98-BALL_R,0,-1,0,-120,0},
        {139,141+BALL_R,0,-1,0,120,1},
        {139,141+BALL_R,0,0,0,120,0},
        {139,141+BALL_R,0,1,0,120,0},
        {125,120,0,0,0,0,0}, {150,120,0,0,0,0,0},
        {139,80,0,0,0,0,0}, {139,150,0,0,0,0,0}
    };

    /* Naturally enter the pocket with the bank open, then reproduce the
       actual failing reset tick. An otherwise identical open-bank
       control must have exactly the same ball motion, score and events. */
    bankseed(); run(4);
    CHECK(bx==8651 && by==8274 && targets==7 && resettick==1);
    resettick=TARGET_RESET;
    control=tick(); cx=bx; cy=by; cvx=vx; cvy=vy; cfx=fx; cfy=fy;
    CHECK(targets==7 && score==6500 && balls==3 && bonus==6 && hits==3);
    bankseed(); run(4); e=tick();
    CHECK(targets==7 && resettick==1 && !(e&EV_TARGET));
    CHECK(bx==cx && by==cy && vx==cvx && vy==cvy && fx==cfx && fy==cfy);
    CHECK(e==control && score==6500 && balls==3 && bonus==6 && hits==3);
    for(i=0;i<120 && resettick;++i) {
        clear=bankclear(); e=tick();
        if(clear) CHECK(resettick==0 && targets==0 && (e&EV_TARGET));
        else CHECK(resettick==1 && targets==7 && !(e&EV_TARGET));
        CHECK(score==6500 && balls==3 && ballnum==1 && bonus==6 && hits==3);
    }
    CHECK(!resettick && ticks==59);

    for(i=0;i<(int)(sizeof(cases)/sizeof(cases[0]));++i) {
        reset(); newgame(); place(cases[i].x,cases[i].y,cases[i].xv,cases[i].yv);
        bx+=cases[i].dx; by+=cases[i].dy;
        targets=7; resettick=1; events=0;
        CHECK(bankclear()!=cases[i].hold);
        e=tick();
        if(cases[i].hold) CHECK(targets==7 && resettick==1 && !(e&EV_TARGET));
        else CHECK(resettick==0 && (e&EV_TARGET));
        CHECK(balls==3 && ballnum==1);
    }

    /* An overlap may clear within the due tick. Rearm the next tick,
       then a genuine new approach can knock down the raised target. */
    reset(); newgame(); place(132,120,-1600,0);
    targets=7; resettick=1; score=6500; bonus=6; hits=3; events=0;
    e=tick(); CHECK(targets==7 && resettick==1 && !(e&EV_TARGET) && bankclear());
    e=tick(); CHECK(targets==0 && resettick==0 && (e&EV_TARGET) && score==6500);
    place(128,108,1200,0); e=tick();
    CHECK((e&EV_TARGET) && (targets&1) && score==7000 && hits==4 && bonus==7);

    /* Normal 30-tick deadline remains exact, including in the shooter
       lane, and no stale position can hold an attract-mode bank open. */
    reset(); newgame(); targets=7; resettick=TARGET_RESET; events=0;
    for(i=1;i<TARGET_RESET;++i) {
        e=tick(); CHECK(targets==7 && resettick==TARGET_RESET-i && !(e&EV_TARGET));
    }
    e=tick(); CHECK(targets==0 && !resettick && (e&EV_TARGET));
    place(150,120,0,0); state=ST_LANE; targets=7; resettick=1; events=0;
    e=tick(); CHECK(!resettick && targets==0 && (e&EV_TARGET));
    place(139,120,0,0); state=ST_OVER; targets=7; resettick=1; events=0;
    e=tick(); CHECK(!resettick && targets==0 && (e&EV_TARGET));
    return 0;
}

static int tests(void)
{
    int i, top, base, still;
    unsigned ev;

    /* Integer fast paths retain exact floor-sqrt and signed truncation. */
    {
        int k;
        for(k=1;k<256;++k) {
            unsigned long n=(unsigned long)k*k;
            CHECK(isqrt(n-1)==(unsigned)(k-1));
            CHECK(isqrt(n)==(unsigned)k);
            CHECK(isqrt(n+1)==(unsigned)k);
        }
        CHECK(isqrt(0)==0 && isqrt(65535UL)==255);
        CHECK(isqrt(65536UL)==256 && isqrt(495616UL)==704);
        for(k=-255;k<=255;++k) {
            int d=(k<0?-k:k)+1;
            CHECK(normal8(k,d)==(int)((long)k*256/d));
        }
        CHECK(normal8(-703,704)==(int)(-703L*256/704));
        CHECK(normal8(703,704)==(int)(703L*256/704));
    }

    /* Broad-phase data must cover every segment in its original order. */
    {
        int g, j, next=0;
        for(g=0;g<NSGROUPS;++g) {
            const SGROUP *h=&sgroups[g];
            CHECK(h->first==next && h->end>h->first && h->end<=NSEGS);
            for(j=h->first;j<h->end;++j) {
                const TSEG *s=&segs[j];
                long dx=(s->bx-s->ax)*Q, dy=(s->by-s->ay)*Q;
                CHECK(s->xmin==((s->ax<s->bx?s->ax:s->bx)-BALL_R)*Q);
                CHECK(s->xmax==((s->ax>s->bx?s->ax:s->bx)+BALL_R)*Q);
                CHECK(s->ymin==((s->ay<s->by?s->ay:s->by)-BALL_R)*Q);
                CHECK(s->ymax==((s->ay>s->by?s->ay:s->by)+BALL_R)*Q);
                CHECK(h->xmin<=s->xmin && h->xmax>=s->xmax);
                CHECK(h->ymin<=s->ymin && h->ymax>=s->ymax);
                CHECK(s->len2==dx*dx+dy*dy && s->divisor==s->len2/1024+1);
            }
            next=h->end;
        }
        CHECK(next==NSEGS);
    }

    /* Power-on: attract state, Space starts a game with three balls. */
    reset();
    CHECK(state == ST_OVER);
    setplunger(1); setplunger(0);
    CHECK(state == ST_LANE && balls == 3 && ballnum == 1);

    /* A full plunge leaves the lane and reaches the top arc. */
    run(3);
    plunge(CHARGE_MAX);
    top = by;
    for (i = 0; i < 40; ++i) { tick(); if (by < top) top = by; }
    CHECK(top < 30 * Q);
    CHECK(state == ST_PLAY);

    /* A tap of the plunger falls back to it without losing a ball. */
    newgame(); run(3);
    plunge(2);
    run(60);
    CHECK(state == ST_LANE && balls == 3);

    /* Pause or focus loss with a charged plunger cancels it: no launch,
       no ball save used, and the next pull starts from zero. */
    newgame(); run(3);
    setplunger(1); run(CHARGE_MAX);
    cancelplunger();
    CHECK(vy == 0 && !(events & EV_LAUNCH));
    run(60);
    CHECK(state == ST_LANE && balls == 3 && saveavail);
    setplunger(0);                      /* stray key-up must not fire   */
    run(10);
    CHECK(state == ST_LANE && charge == 0);

    /* Held flipper cradles a ball near its pivot. */
    newgame(); leftkey = 1; run(2);
    place(30, 188, 200, 0);
    run(120);
    CHECK(state == ST_PLAY);
    CHECK(bx > 38 * Q && bx < 56 * Q && by > 196 * Q && by < 212 * Q);
    CHECK(vx > -80 && vx < 80 && vy > -80 && vy < 80);

    /* Release the cradle, let the ball roll, flip: it goes up-field.
       (Flipping with the ball on the pivot is weak, as on real ones.) */
    leftkey = 0; run(7);                /* let it roll to the sweet spot */
    setflip(1, 1);
    top = by;
    for (i = 0; i < 40; ++i) { tick(); if (by < top) top = by; }
    CHECK(top < 140 * Q);
    setflip(1, 0);

    /* Tip shots are harder than shots near the pivot. */
    newgame(); place(64, 214, 0, 0); lang = 0; leftkey = 1;
    top = bestup(3);
    newgame(); place(52, 206, 0, 0); lang = 0; leftkey = 1;
    base = bestup(3);
    CHECK(top > base + 300);
    leftkey = 0;

    /* A flipper at rest gives no kick; a ball rolls off it. */
    newgame(); place(52, 205, 0, 0); run(60);
    CHECK(by > 216 * Q || state != ST_PLAY || balls < 3);

    /* Pop bumper: scores 100 and throws the ball away hard. */
    newgame(); place(bumpx[0], bumpy[0] - 14, 0, 400);
    ev = tick();
    CHECK(ev & EV_BUMPER);
    CHECK(score >= 100 && bonus >= 1);

    /* Slingshot kicks a firm hit. */
    newgame(); place(40, 165, -1200, 300);
    for (i = 0, ev = 0; i < 6; ++i) ev |= tick();
    CHECK(ev & EV_SLING);

    /* Top lanes: light each, three lit raise the multiplier. */
    newgame();
    for (i = 0; i < 3; ++i) {
        place(lanex[i], LANE_Y - 1, 0, 300);
        tick();
    }
    CHECK(mult == 2 && lanes == 0 && score >= 6500);

    /* Flipper buttons rotate lit lanes. */
    newgame(); state = ST_PLAY; lanes = 1;
    setflip(0, 1); setflip(0, 0);
    CHECK(lanes == 2);
    setflip(1, 1); setflip(1, 0);
    CHECK(lanes == 1);

    /* Drop targets: each drops; the full bank scores and resets. */
    newgame();
    for (i = 0; i < 3; ++i) {
        place(128, 108 + 10 * i, 1200, 0);
        tick();
        state = ST_PLAY;
    }
    CHECK(targets == 7);
    run(TARGET_RESET + 1);
    CHECK(targets == 0);
    i=target_reset_tests(); if(i) return i;

    /* Ball save once per ball, then drains count. */
    newgame(); run(2); plunge(CHARGE_MAX);
    place(74, 240, 0, 900);
    for (i = 0, ev = 0; i < 4; ++i) ev |= tick();
    CHECK(ev & EV_SAVE);
    CHECK(balls == 3 && state == ST_LANE);
    plunge(CHARGE_MAX);
    place(74, 240, 0, 900);
    for (i = 0, ev = 0; i < 4; ++i) ev |= tick();
    CHECK((ev & EV_DRAIN) && balls == 2 && ballnum == 2);

    /* Three drains end the game and keep the high score. */
    newgame(); score = 1234;
    for (i = 0; i < 3; ++i) {
        place(74, 240, 0, 900);
        run(4);
    }
    CHECK(state == ST_OVER && best >= 1234);

    /* A ball that falls back into the lane can be plunged again. */
    newgame(); place(150, 210, 0, 300); run(30);
    CHECK(state == ST_LANE);

    /* Stress: random play never leaves the table or sticks. */
    reset();
    {
        unsigned seed = 3;
        unsigned long t;
#if defined(HOSTMAIN) && UINT_MAX > 65535U
        unsigned long n = 2000000UL;
#else
        unsigned long n = 20000UL;
#endif
        int sx = 0, sy = 0;
        still = 0;
        for (t = 0; t < n; ++t) {
            seed = (unsigned)((seed * 109U + 89U) & 32767U);
            if (state == ST_OVER) { setplunger(1); setplunger(0); }
            if (state == ST_LANE) plunge(8 + (int)(seed % 13));
            setflip(1, (seed & 3) == 0);
            setflip(0, (seed & 12) == 0);
            tick();
            if (state == ST_PLAY) {
                CHECK(bx >= 3 * Q && bx <= 157 * Q);
                CHECK(by >= 3 * Q && by <= DRAIN_Y * Q + 2 * Q);
                CHECK(vx >= -VMAX && vx <= VMAX && vy >= -VMAX &&
                      vy <= VMAX);
                if (bx / Q == sx && by / Q == sy && !leftkey && !rightkey) {
                    CHECK(++still < 60);
                } else {
                    still = 0; sx = bx / Q; sy = by / Q;
                }
            }
            CHECK(score >= 0 && score <= 99999990L);
        }
    }

    /* Same input schedule, same result. */
    /* Unchanged original replay before the first unsafe cabinet reset.
       Turn 2881 previously closed the bank on an occupied cabinet.
       Corrected continuation delays the bank and changes later motion. */
    CHECK(replay(2881) == 105103369L);
    CHECK(replay(3000) == 169878777L);
    CHECK(replay(3000) == replay(3000));
    return 0;
}

#ifdef HOSTMAIN
int main(void)
{
    int r = tests();
    printf("%s line=%d replay=%ld\n", r ? "FAIL" : "PASS", r, replay(3000));
    return r ? 1 : 0;
}
#else
LONG FAR PASCAL WndProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    return DefWindowProc(w, m, wp, lp);
}

int PASCAL WinMain(HANDLE h, HANDLE old, LPSTR cmd, int show)
{
    int r = tests();
    HFILE f;
    char s[96];
    wsprintf(s, "%s line=%d replay=%ld\r\nCOMPLETE=1\r\n",
             (LPSTR)(r ? "FAIL" : "PASS"), r, replay(3000));
    f = _lcreat("C:\\PINTEST.LOG", 0);
    if (f != HFILE_ERROR) { _lwrite(f, s, lstrlen(s)); _lclose(f); }
    (void)h; (void)old; (void)cmd; (void)show;
    return r;
}
#endif
