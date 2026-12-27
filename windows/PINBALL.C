/*
 * PINBALL.C - Tandy Pinball for Windows 3.0 real mode on an 8088.
 *
 * A or Left: left flipper   L or Right: right flipper
 * Space: hold to pull the plunger, release to shoot (also starts a game)
 * P: pause   S: sound on/off
 *
 * The table scales to any display mode, keeping it the right shape on a
 * 4:3 monitor. A bitmap holds the table. Flippers and plunger are drawn with
 * XOR over plain black, so they show as clean white. The ball is painted
 * white and erased from the bitmap; without memory for the bitmap, it is
 * XORed too. Moving parts never redraw the table.
 */
#define WINVER 0x0300
#include <windows.h>
#include <conio.h>
#pragma intrinsic(outp)
#include "PHYSICS.H"
#define WL_FAR FAR
#include "SFXPLAY.H"
#include "SFXWIRE.H"

/* ---- layout: table units to pixels ------------------------------------ */
static int ox, oy;                  /* table origin in client pixels     */
static long kx, ky;                 /* pixels per Q6 unit, 16.16         */
static int cw, ch, cx, cy;          /* client size, character cell       */
static int tw, th;                  /* table size in pixels              */
static int side;                    /* 1: info panel on the right        */
static int px0, py0, panelright;    /* panel text bounds                 */
static int boardw;                  /* the part of the client that moves */
/* Real Windows, not W16. W16 has no stock icons, and keeps LoadIcon and
   file opening in separate code banks that, once used, stay in memory:
   17 KB and 34 KB on a machine that may have 40. */
static int native;
#define PANEL_COLS 17
#define PANEL_ROWS 12
/* Geometry tables trade under 600 bytes for repeated 32-bit arithmetic on
   the 8088. The blade is a tapered outline as thick as the physics says it
   is, so the ball touches what the player sees. The right one mirrors it. */
#define BLADE_PTS 6
static POINT blade[FLIP_STEPS][BLADE_PTS];
static int bladetop[FLIP_STEPS], bladebot[FLIP_STEPS]; /* bottom excluded */
static int flipw, fliph, flipleft, flipright, fliptop;
static int plungerpos[CHARGE_MAX+1];
static int plungerl, plungerc, plungerr, plungertail;
static int ballrx, ballry;          /* ball half-size in pixels          */
/* The ball as a few centred rectangles, half-sizes in pixels. PatBlt costs
   a third of a masked BitBlt on the drivers that matter. */
#define DISC_MAX 3
static int discn, discx[DISC_MAX], discy[DISC_MAX];

static void balldisc(void)
{
    int i,x,last=-1;
    long aa=(long)ballrx*ballrx,bb=(long)ballry*ballry,room;
    discn=0;
    for(i=ballry;i>=0;--i) {
        room=aa*bb+(long)ballrx*ballry-aa*i*i;
        for(x=ballrx;x>0 && bb*x*x>room;--x) ;
        if(x==last) continue;
        if(discn==DISC_MAX) --discn;    /* the widest row must stay      */
        discx[discn]=last=x;discy[discn++]=i;
    }
}

static int SX(int q) { return ox + (int)(((long)q * kx) >> 16); }
static int SY(int q) { return oy + (int)(((long)q * ky) >> 16); }
#define UX(u) SX((u) * Q)
#define UY(u) SY((u) * Q)

static void layout(HDC d)
{
    TEXTMETRIC tm;
    int i, j, xmin, xmax;
    int hres = GetDeviceCaps(d, HORZRES), vres = GetDeviceCaps(d, VERTRES);
    long num = 160L * 3 * hres, den = 244L * 4 * vres;

    GetTextMetrics(d, &tm);
    cx = tm.tmAveCharWidth; cy = tm.tmHeight;

    /* A table unit is square on a 4:3 monitor: width follows height. */
    th = ch - 2;
    tw = (int)(th * num / den);
    if (cx < 1) cx = 1;
    if (cy < 1) cy = 1;
    side = (cw - tw - 10) >= PANEL_COLS * cx &&
           ch >= PANEL_ROWS * cy + 8;
    if (side) {
        /* One tight cabinet, even when given a larger client rectangle. */
        ox = (cw - tw - PANEL_COLS*cx - 8) / 2; oy = 1;
        px0 = ox + tw + 6; py0 = 4;
        panelright = px0 + PANEL_COLS * cx;
    } else {
        int top = 2 * cy + 2;
        th = ch - top - 1;
        tw = (int)(th * num / den);
        if (tw > cw - 2) {
            tw = cw - 2;
            th = (int)(tw * den / num);
        }
        ox = (cw - tw) / 2; oy = top;
        px0 = 1; py0 = 1; panelright = cw;
    }
    boardw = side ? px0 - 2 : cw;
    kx = ((long)tw << 16) / (TABLE_W * Q);
    ky = ((long)th << 16) / (TABLE_H * Q);
    ballrx = (int)((BALL_R * Q * kx) >> 16);
    ballry = (int)((BALL_R * Q * ky) >> 16);
    if (ballrx < 1) ballrx = 1;
    if (ballry < 1) ballry = 1;
    balldisc();
    xmin=32767;xmax=-32767;fliptop=32767;fliph=-32767;
    for(i=0;i<FLIP_STEPS;++i) {
        /* Half-thickness vectors along the blade: 2.5 units at the pivot,
           1.5 at the tip. The blade is 22 units, so 160*v/1408 = v*5/44. */
        int dx=flipdx[i], dy=flipdy[i];
        int hx=(int)((long)dx*5/44), hy=(int)((long)dy*5/44);
        int tx=(int)((long)dx*3/44), ty=(int)((long)dy*3/44);
        POINT *b=blade[i];
        b[0].x=-hy;       b[0].y=hx;
        b[1].x=dx-ty;     b[1].y=dy+tx;
        b[2].x=dx+tx;     b[2].y=dy+ty;
        b[3].x=dx+ty;     b[3].y=dy-tx;
        b[4].x=hy;        b[4].y=-hx;
        b[5].x=-hx;       b[5].y=-hy;
        bladetop[i]=32767;bladebot[i]=-32767;
        for(j=0;j<BLADE_PTS;++j) {
            b[j].x=SX(LPIV_X*Q+b[j].x);b[j].y=SY(PIV_Y*Q+b[j].y);
            if(b[j].x<xmin) xmin=b[j].x;
            if(b[j].x>xmax) xmax=b[j].x;
            if(b[j].y<bladetop[i]) bladetop[i]=b[j].y;
            if(b[j].y>=bladebot[i]) bladebot[i]=b[j].y+1;
        }
        if(bladetop[i]<fliptop) fliptop=bladetop[i];
        if(bladebot[i]>fliph) fliph=bladebot[i];
    }
    fliph-=fliptop;
    flipleft=xmin;flipw=xmax-xmin+1;
    flipright=UX(LPIV_X)+UX(RPIV_X)-xmax;
    for(i=0;i<=CHARGE_MAX;++i)
        plungerpos[i]=UY(236)+(int)(((long)i*6*Q*ky/CHARGE_MAX)>>16);
    plungerl=UX(146);plungerr=UX(155);plungerc=UX(150);plungertail=UY(244);
}

/* ---- static table ------------------------------------------------------ */
static void line(HDC d, int x1, int y1, int x2, int y2)
{
    MoveTo(d, x1, y1);
    LineTo(d, x2, y2);
    SetPixel(d, x2, y2, RGB(255, 255, 255));    /* LineTo skips the end */
}

/* Wonderland ornament is rendered when the static cache is built,
   or on full repaint in the allocation-failure direct-drawing fallback.
   No assets, animation, extra bitmap, or per-tick allocation are required.
   The checker court uses dark blue, never white, to keep the XOR ball clear.
   On <=4-color displays use an outlined court instead of dithering. */
static int rich;

/* Some Win16-compatible runtimes implement brush blits on a memory DC
   but not USER FillRect. Retain the fast native path, with equivalent
   PATCOPY fallback so a successful table-cache allocation is safe. */
static int fill(HDC d, RECT *r, HBRUSH brush)
{
    HBRUSH old;
    int ok;
    if (FillRect(d,r,brush)) return 1;
    old=SelectObject(d,brush);
    if(!old) return 0;
    ok=PatBlt(d,r->left,r->top,r->right-r->left,r->bottom-r->top,PATCOPY);
    SelectObject(d,old);
    return ok;
}

/* What the three lamps show. Usually the lanes; the game also chases them
   between games and blinks them for a multiplier. */
static int lampbits;

static void lights(HDC d)
{
    int i;
    HBRUSH gold=rich?CreateSolidBrush(RGB(255,255,0)):NULL;
    for (i = 0; i < 3; ++i) {
        RECT r;
        r.left = UX(lanex[i] - 3); r.right = UX(lanex[i] + 3) + 1;
        r.top = UY(43); r.bottom = UY(47) + 1;
        PatBlt(d, r.left, r.top, r.right - r.left, r.bottom - r.top, BLACKNESS);
        if (lampbits & (1 << i))
            fill(d, &r, gold ? gold : GetStockObject(WHITE_BRUSH));
        else Rectangle(d, r.left, r.top, r.right, r.bottom);
    }
    if(gold) DeleteObject(gold);
}

static void dropbank(HDC d)
{
    int i, x = UX(134);
    HBRUSH red=rich?CreateSolidBrush(RGB(255,0,0)):NULL;
    PatBlt(d, x - 1, UY(104), 3, UY(133) - UY(104) + 1, BLACKNESS);
    for (i = 0; i < 3; ++i) {
        RECT r;
        if (targets & (1 << i)) continue;
        r.left = x - 1; r.right = x + 2;
        r.top = UY(104 + 10 * i); r.bottom = UY(113 + 10 * i);
        if (red) fill(d, &r, red);
        r.right = red ? x : x + 1;      /* bright face toward the ball */
        fill(d, &r, GetStockObject(WHITE_BRUSH));
    }
    if(red) DeleteObject(red);
    line(d, x, UY(104), UX(144), UY(98));
    line(d, x, UY(133), UX(144), UY(141));
}

/* Small opaque portrait tile for the low-memory board path. No screen
   capture, no palette guesses and no whole-board backing pixels. */
static HDC artdc;
static HBITMAP artbits,artold;
static int arttry,artactive,artbad,artdx,artdy,artw,arth;
static RECT artrect;

static void tile(HDC d, int x, int y, int w, int h, HBRUSH brush)
{
    RECT r;
    r.left = UX(x); r.top = UY(y);
    r.right = UX(x + w); r.bottom = UY(y + h);
    if (r.right <= r.left) r.right = r.left + 1;
    if (r.bottom <= r.top) r.bottom = r.top + 1;
    if(artactive) {
        r.left+=artdx; r.right+=artdx;
        r.top+=artdy; r.bottom+=artdy;
        if(r.left<0 || r.top<0 || r.right>artw || r.bottom>arth ||
           !fill(d,&r,brush)) artbad=1;
    } else fill(d,&r,brush);
}

/* Detailed 15 x 21 miniature playing-card portraits. Their fills group
   equal colours into runs and stay in the existing static table cache. */
static const char *alice[] = {
    ".....hHHHhKK...",
    "....hHHHHKKK...",
    "...hKKKKKKKK...",
    "...hHKKKKKKH...",
    "..hHHHSSSHHHh..",
    "..hHHSSSSsHHh..",
    "..hHHKSSKsHHh..",
    "..hHHSSSSSHHh..",
    "..hHHSSRSsHHh..",
    "..hHHHSSSHHHh..",
    "..hHHHSSSHHHh..",
    "..hHHHSSSHHHh..",
    "..hHdDWWWDdHh..",
    "...dDDWWWDDd...",
    "..dDDWWWWWDDd..",
    "..dSSWWWWWSSd..",
    ".dDDDWWWWWDDDd.",
    ".dDDDWWWWsDDDd.",
    ".dDDDWWWWsDDDd.",
    "dDDDDWWWWsDDDDd",
    "dDDDWWWWWWWDDDd"
};
static const char *queen[] = {
    "...H...H...H...",
    "...HHRHHHRHH...",
    "....HHHRHHH....",
    "....hhhhhhh....",
    "...KKHHHHHKK...",
    "...KKKSSSKKK...",
    "...KKSSSSSKK...",
    "...KKKSSKsKK...",
    "...KKSSSSsKK...",
    "...KKSRRRSKK...",
    "....KKSSSKK....",
    "...WWWSSSWWW...",
    "..WWWsWWWsWWW..",
    "...WWWKKKWWW...",
    "..dDDDKHKDDDd..",
    "..dDDDKHKDDDd..",
    ".dDDHDKHKDHDDd.",
    ".dDDDDKHKDDDDd.",
    "dDDHDDKHKDDHDDd",
    "dDDDDDKHKDDDDDd",
    "dHHHHHKHKHHHHHd"
};

static void portrait(HDC d, int x, int y, const char **rows,
                     HBRUSH hair, HBRUSH hairshade, HBRUSH skin,
                     HBRUSH skinshade, HBRUSH dress, HBRUSH shadow,
                     HBRUSH accent)
{
    int row, col, end;
    HBRUSH b, black=GetStockObject(BLACK_BRUSH), white=GetStockObject(WHITE_BRUSH);
    for(row=0;row<21;++row) for(col=0;col<15;col=end) {
        char key=rows[row][col];
        end=col+1;
        while(end<15 && rows[row][end]==key) ++end;
        if(key=='.') continue;
        b=key=='H'?hair:key=='h'?hairshade:key=='S'?skin:
          key=='s'?skinshade:key=='D'?dress:key=='d'?shadow:
          key=='R'?accent:key=='K'?black:white;
        tile(d,x+col*2,y+row*2,(end-col)*2,2,b);
    }
}

/* Card suits and little roses are just surface decoration. */
static const char *suits[4][5]={
    {" o o ","ooooo","ooooo"," ooo ","  o  "},
    {"  o  "," ooo ","ooooo"," ooo ","  o  "},
    {"  o  "," ooo ","ooooo","  o  "," ooo "},
    {"  o  ","ooooo","ooooo","  o  "," ooo "}
};
static void suit(HDC d,int x,int y,int which,HBRUSH color)
{
    int j,k;
    for(j=0;j<5;++j) for(k=0;k<5;++k)
        if(suits[which][j][k]=='o') tile(d,x+k*2,y+j*2,2,2,color);
}
/* Little pictures as tiles relative to a point: x, y, width, height. */
typedef signed char TILES[4];
static void tiles(HDC d,int x,int y,const TILES *t,int n,HBRUSH b)
{
    for(;n--;++t) tile(d,x+t[0][0],y+t[0][1],t[0][2],t[0][3],b);
}
static void rose(HDC d,int x,HBRUSH petals,HBRUSH rim,HBRUSH leaves)
{
    static const TILES leaf[]={{2,4,2,7},{0,7,2,2},{4,8,2,2}};
    static const TILES edge[]={{1,0,4,5},{0,1,6,3}};
    tiles(d,x,168,leaf,3,leaves);
    tiles(d,x,168,edge,2,rim);
    tile(d,x+1,169,4,3,petals);
    tile(d,x+2,169,2,1,GetStockObject(WHITE_BRUSH));
}
static void heart(HDC d, int x, int y, HBRUSH b)
{
    static const TILES part[]={{-3,-2,2,2},{1,-2,2,2},{-4,0,8,2},
                               {-3,2,6,2},{-2,4,4,2},{-1,6,2,2}};
    tiles(d,x,y,part,6,b);
}

/* Solid cabinet shapes and engraved borders, not physics obstacles. */
static void boxart(HDC d, int x, int y, int w, int h,
                   HBRUSH edge, HBRUSH inside)
{
    tile(d, x, y, w, h, edge);
    tile(d, x+2, y+2, w-4, h-4, inside);
}

static void freeart(void)
{
    if(artdc) {
        SelectObject(artdc,artold);
        DeleteDC(artdc);
        DeleteObject(artbits);
        artdc=NULL;artbits=NULL;
    }
}

static void card(HDC d,int which,HBRUSH gold,HBRUSH brass,HBRUSH wine,
                 HBRUSH blue,HBRUSH white,HBRUSH shade,HBRUSH red,HBRUSH dress)
{
    if(!which) {
        boxart(d,19,104,36,49,gold,wine);
        boxart(d,21,106,32,45,brass,wine);
        portrait(d,22,107,queen,gold,brass,white,shade,red,wine,red);
    } else {
        boxart(d,94,104,34,49,gold,blue);
        boxart(d,96,106,30,45,brass,blue);
        portrait(d,96,107,alice,gold,brass,white,shade,dress,blue,red);
    }
}

static void cards(HDC d,int lowmem,HBRUSH gold,HBRUSH brass,HBRUSH wine,
                  HBRUSH blue,HBRUSH white,HBRUSH shade,HBRUSH red,HBRUSH dress)
{
    int w,h,bpp;
    /* One opaque portrait tile, never a full-board allocation. If it
       cannot be obtained, keep the existing direct drawing. */
    if(lowmem && rich && !arttry) {
        arttry=1;
        artrect.left=UX(19);artrect.right=UX(55);
        artrect.top=UY(104);artrect.bottom=UY(153);
        artw=artrect.right-artrect.left;
        arth=artrect.bottom-artrect.top;
        bpp=GetDeviceCaps(d,BITSPIXEL);
        if(artw>0 && arth>0 && artrect.right<UX(94) &&
           (long)((artw+1)/2+1)*arth<=3072L && bpp>0 && bpp<=4 &&
           gold!=white && brass!=white && shade!=white && red!=white &&
           wine!=GetStockObject(BLACK_BRUSH)) {
            artdc=CreateCompatibleDC(d);
            if(artdc) {
                artbits=CreateCompatibleBitmap(d,artw,arth);
                if(artbits) artold=SelectObject(artdc,artbits);
                if(!artbits || !artold) {
                    DeleteDC(artdc);
                    if(artbits) DeleteObject(artbits);
                    artdc=NULL;artbits=NULL;
                } else {
                    artbad=0;artactive=1;
                    artdx=-artrect.left;artdy=-artrect.top;
                    card(artdc,0,gold,brass,wine,blue,white,shade,red,dress);
                    artactive=0;
                    if(artbad) freeart();
                }
            }
        }
    }
    w=artw;h=arth;
    if(lowmem && artdc && BitBlt(d,artrect.left,artrect.top,w,h,artdc,0,0,SRCCOPY)) {
        card(d,1,gold,brass,wine,blue,white,shade,red,dress);
        freeart();                      /* 3 KB is too much to sit on    */
        arttry=0;
        return;
    }
    if(lowmem) freeart();
    /* Preserve the original sequence even when subpixel scaling causes
       the two portraits to overlap. An opaque frame repairs a partial blit. */
    boxart(d,19,104,36,49,gold,wine);
    boxart(d,94,104,34,49,gold,blue);
    boxart(d,21,106,32,45,brass,wine);
    boxart(d,96,106,30,45,brass,blue);
    portrait(d,22,107,queen,gold,brass,white,shade,red,wine,red);
    portrait(d,96,107,alice,gold,brass,white,shade,dress,blue,red);
}

/* A small static Cheshire Cat vignette uses spare space only.
   Horizontal runs keep draw calls low; on short or monochrome modes
   omit it entirely rather than sacrificing the game or controls. */
static const char *cheshire[] = {
    "....p........p..........",
    "...pmp......pmp.........",
    "...pmmppmmmmpmp.........",
    "...pmmmmmmmmmmm.........",
    "..pmpmmmmmmmpmmp....ppp.",
    "..pmmyymmmmyymmp...pmmmp",
    "..pmykymmmmykymp...pm..p",
    "wwpmmpmmwwmpmmpww..pm...",
    "..ppwwwwwwwwwwpp....pm..",
    "wwpmmwkwkwkwmmpww....pm.",
    "...ppwwwwwwwwppppp...pm.",
    "......pmmmmmmppmmmp.mmp.",
    ".....pmmmppmmmmppmmmmmp.",
    ".....pmmppmmmmppmmmmpp..",
    ".....ppmmmmppmmmmpp.....",
    ".....pmmmm..pmmmmm......",
    ".......dddddddddd.......",
    ".....ddrrwrrrrrrrdd.....",
    "...drrwwwrrrrwwrrrd.....",
    "..drrrwwrrrwrrwwrrrrd...",
    ".drrwrrrrrwwwrrrrwrrrd..",
    "dddddddddddddddddddddddd",
    ".......yyywwwwwww.......",
    "........yywwwwww........",
    "........yywwwwww........",
    ".......yyyywwwwyy......."
};
static void catart(HDC d, HBRUSH red, HBRUSH wine, HBRUSH gold, HBRUSH white)
{
    int hres=GetDeviceCaps(d,HORZRES), vres=GetDeviceCaps(d,VERTRES);
    int avail=ch-(py0+PANEL_ROWS*cy+8);
    int sx,sy,x,y,row,col,end;
    HBRUSH pink,purple,b;
    RECT r;
    if(!rich || !side || avail<46 || hres<1 || vres<1) return;
    sy=avail/26;
    for(;sy>=2;--sy) {
        sx=(int)((long)sy*3*hres/(4L*vres));
        if(sx<1) sx=1;
        if(24*sx<=panelright-px0-4) break;
    }
    if(sy<2) return;
    if(sy>5) {
        sy=5;
        sx=(int)((long)sy*3*hres/(4L*vres));
        if(sx<1) sx=1;
    }
    pink=CreateSolidBrush(RGB(255,0,255));
    purple=CreateSolidBrush(RGB(128,0,128));
    if(!pink || !purple) {
        if(pink) DeleteObject(pink);
        if(purple) DeleteObject(purple);
        return;
    }
    x=px0+(panelright-px0-24*sx)/2;
    y=py0+PANEL_ROWS*cy+8+(avail-26*sy)/2;
    for(row=0;row<26;++row) for(col=0;col<24;col=end) {
        char c=cheshire[row][col];
        end=col+1;
        while(end<24 && cheshire[row][end]==c) ++end;
        if(c=='.') continue;
        b=c=='m'?pink:c=='p'?purple:c=='r'?red:c=='d'?wine:c=='y'?gold:c=='k'?GetStockObject(BLACK_BRUSH):white;
        r.left=x+col*sx; r.right=x+end*sx;
        r.top=y+row*sy; r.bottom=r.top+sy;
        fill(d,&r,b);
    }
    DeleteObject(purple); DeleteObject(pink);
}

/* Compact, dark scorecard, with a fine gold frame, and the cat. Nothing here
   moves, so it goes straight to the screen and needs no bitmap. */
static void scorecard(HDC d)
{
    HBRUSH white=GetStockObject(WHITE_BRUSH),ink=GetStockObject(BLACK_BRUSH);
    HBRUSH red,wine,gold;
    RECT r;
    if(!side) return;
    gold=rich?CreateSolidBrush(RGB(255,255,0)):NULL;
    r.left=px0-2; r.top=py0-2;
    r.right=panelright+2; r.bottom=py0+PANEL_ROWS*cy+2;
    fill(d,&r,gold?gold:white);
    r.left=px0; r.right=panelright;
    r.top=py0; r.bottom=py0+PANEL_ROWS*cy;
    fill(d,&r,ink);
    if(gold) {
        red=CreateSolidBrush(RGB(255,0,0));
        wine=CreateSolidBrush(RGB(128,0,0));
        catart(d,red?red:white,wine?wine:ink,gold,white);
        if(red) DeleteObject(red);
        if(wine) DeleteObject(wine);
        DeleteObject(gold);
    }
}

/* Ellipse and line in table units. */
static void oval(HDC d,int l,int t,int r,int b)
{
    Ellipse(d,UX(l),UY(t),UX(r),UY(b));
}
static void stroke(HDC d,int x0,int y0,int x1,int y1)
{
    MoveTo(d,UX(x0),UY(y0));LineTo(d,UX(x1),UY(y1));
}

static void wonderland(HDC d,int lowmem)
{
    static const int depth[] = {27, 36, 49, 68, 94, 129, 173, 224};
    static const int width[] = {26, 36, 48, 59, 65, 65, 65, 65};
    /* On fewer than 16 colours, or when GDI has no room, each colour falls
       back to plain white or black. */
    enum { RED, GOLD, DRESS, BRASS, SHADE, BLUE, WINE, COURT, LEAVES, INKS };
    static const DWORD rgb[INKS]={
        RGB(255,0,0),RGB(255,255,0),RGB(0,255,255),RGB(128,128,0),
        RGB(192,192,192),RGB(0,0,128),RGB(128,0,0),RGB(128,0,128),
        RGB(0,128,0)};
    HBRUSH made[INKS], use[INKS], ink, white, oldbrush;
    HPEN artpen, oldpen;
    POINT p[16];
    int row, col, y0, y1, w0, w1, x, y, i;
    white = GetStockObject(WHITE_BRUSH);
    ink = GetStockObject(BLACK_BRUSH);
    for(i=0;i<INKS;++i) {
        made[i]=rich?CreateSolidBrush(rgb[i]):NULL;
        use[i]=made[i]?made[i]:(i<BLUE?white:ink);
    }
    oldpen = SelectObject(d, GetStockObject(NULL_PEN));
    oldbrush = SelectObject(d, use[WINE]);
    /* The arch and lower apron make the cabinet a solid object. */
    for (i=0;i<12;++i) {p[i].x=UX(segs[i].ax);p[i].y=UY(segs[i].ay);}
    p[12].x=UX(156);p[12].y=UY(80);
    p[13].x=UX(156);p[13].y=UY(244);
    p[14].x=UX(4);p[14].y=UY(244);
    Polygon(d,p,15);
    SelectObject(d,use[BLUE]);
    for(i=0;i<13;++i) {
        p[i].x += p[i].x < UX(80) ? 2 : -2;
        p[i].y += 2;
    }
    p[13].x=UX(140);p[13].y=UY(226);
    p[14].x=UX(8);p[14].y=UY(226);
    Polygon(d,p,15);
    /* Full-height checker court: a shallow horizon opens toward the player. */
    artpen = CreatePen(PS_SOLID,1,rich ? RGB(128,0,128) : RGB(255,255,255));
    SelectObject(d,artpen ? artpen : GetStockObject(WHITE_PEN));
    SelectObject(d,rich ? use[COURT] : GetStockObject(NULL_BRUSH));
    for(row=0;row<7;++row) {
        y0=depth[row];y1=depth[row+1];w0=width[row];w1=width[row+1];
        for(col=0;col<6;++col) {
            if((row+col)&1) continue;
            p[0].x=UX(74-w0+col*w0/3);p[0].y=UY(y0);
            p[1].x=UX(74-w0+(col+1)*w0/3);p[1].y=UY(y0);
            p[2].x=UX(74-w1+(col+1)*w1/3);p[2].y=UY(y1);
            p[3].x=UX(74-w1+col*w1/3);p[3].y=UY(y1);
            Polygon(d,p,4);
        }
    }
    SelectObject(d,GetStockObject(NULL_PEN));
    if(artpen) DeleteObject(artpen);
    /* The way out is down the rabbit hole. The flippers swing entirely over
       its black mouth, which is what makes their XOR come out white. */
    SelectObject(d,use[GOLD]);
    oval(d,31,191,118,238);
    SelectObject(d,use[WINE]);
    oval(d,32,192,117,237);
    SelectObject(d,ink);
    oval(d,35,195,114,235);
    tile(d,8,226,132,18,use[WINE]);
    /* Black well for the plunger, for the same reason. */
    tile(d,145,226,11,18,ink);
    /* Slingshot rubbers over solid bodies. */
    SelectObject(d,use[RED]);
    for(i=0;i<2;++i) {
        p[0].x=UX(i?126:22);p[0].y=UY(150);
        p[1].x=UX(i?112:36);p[1].y=UY(186);
        p[2].x=UX(i?126:22);p[2].y=UY(174);
        Polygon(d,p,3);
    }
    /* Recessed lamp sockets and target cabinet preserve the black erase
       strips used by the incremental lamps/targets drawing functions. */
    boxart(d,130,97,15,46,use[GOLD],ink);
    for(x=0;x<3;++x) boxart(d,lanex[x]-5,41,10,8,use[GOLD],ink);
    /* Royal playing-card portraits, with corner pips and double frames. */
    cards(d,lowmem,use[GOLD],use[BRASS],use[WINE],use[BLUE],white,use[SHADE],use[RED],use[DRESS]);
    /* Porcelain bumper caps on red pedestals. */
    for(x=0;x<3;++x) {
        SelectObject(d,use[WINE]);
        oval(d,bumpx[x]-10,bumpy[x]-8,bumpx[x]+11,bumpy[x]+12);
        SelectObject(d,use[GOLD]);
        oval(d,bumpx[x]-9,bumpy[x]-9,bumpx[x]+10,bumpy[x]+10);
        SelectObject(d,white);
        oval(d,bumpx[x]-7,bumpy[x]-7,bumpx[x]+8,bumpy[x]+8);
        heart(d,bumpx[x],bumpy[x]-2,rich ? use[RED] : ink);
    }
    /* Jewel arch, brass shooter guide, and royal apron. */
    for(x=42;x<=118;x+=19) {
        if(x==80) continue;
        tile(d,x,17,2,2,use[GOLD]);tile(d,x-1,19,4,2,use[GOLD]);tile(d,x,21,2,2,use[GOLD]);
    }
    /* White Rabbit's pocket watch, a painted crest above the lanes. */
    SelectObject(d,GetStockObject(NULL_PEN));
    SelectObject(d,use[BRASS]);
    oval(d,72,12,88,27);
    SelectObject(d,use[GOLD]);
    oval(d,73,12,87,26);
    tile(d,78,9,4,4,use[GOLD]);
    SelectObject(d,white);
    oval(d,75,14,85,24);
    SelectObject(d,GetStockObject(BLACK_PEN));
    stroke(d,80,15,80,19);
    LineTo(d,UX(83),UY(21));
    SelectObject(d,GetStockObject(NULL_PEN));
    tile(d,147,104,2,121,use[GOLD]);
    for(y=111;y<225;y+=12) tile(d,150,y,4,2,rich ? use[RED] : white);
    /* Cabinet apron with alternating card suits and brass rivets. */
    tile(d,11,230,127,1,use[BRASS]);tile(d,11,232,127,1,use[GOLD]);
    for(x=0;x<4;++x) suit(d,22+x*29,234,x,rich?(x&1?use[GOLD]:use[RED]):white);
    /* Painted roses sit clear of the guide rails. */
    rose(d,10,use[RED],use[WINE],use[LEAVES]);
    rose(d,130,use[RED],use[WINE],use[LEAVES]);
    tile(d,5,90,1,132,use[BRASS]);
    tile(d,7,96,1,124,use[GOLD]);
    /* A small gilded key on a dark shield between the cards. */
    boxart(d,64,151,20,32,use[GOLD],use[BLUE]);
    SelectObject(d,GetStockObject(WHITE_PEN));
    SelectObject(d,GetStockObject(NULL_BRUSH));
    Ellipse(d,UX(69),UY(156),UX(79)+1,UY(166)+1);
    stroke(d,74,166,74,178);
    stroke(d,74,173,80,173);
    stroke(d,74,177,78,177);
    SelectObject(d,oldbrush);SelectObject(d,oldpen);
    for(i=0;i<INKS;++i) if(made[i]) DeleteObject(made[i]);
}

static void table(HDC d,int lowmem)
{
    int i, thick = UX(4)-UX(0);
    HPEN rail, oldrail, gild;
    wonderland(d,lowmem);
    if(thick<3) thick=3;
    rail=CreatePen(PS_SOLID,thick,RGB(0,0,0));
    oldrail=SelectObject(d,rail ? rail : GetStockObject(BLACK_PEN));
    for(i=0;i<NSEGS;++i) {
        const TSEG *s=&segs[i];
        if(s->kind==K_TARGET || s->ax==134 || s->bx==134 ||
           (s->ay==236 && s->by==236)) continue;
        MoveTo(d,UX(s->ax),UY(s->ay));LineTo(d,UX(s->bx),UY(s->by));
    }
    SelectObject(d,oldrail);if(rail) DeleteObject(rail);
    gild=rich?CreatePen(PS_SOLID,1,RGB(255,255,0)):NULL;
    SelectObject(d,gild?gild:GetStockObject(WHITE_PEN));
    SelectObject(d, GetStockObject(NULL_BRUSH));
    for (i = 0; i < NSEGS; ++i) {
        const TSEG *s = &segs[i];
        if (s->kind == K_TARGET) continue;
        if (s->ay == 236 && s->by == 236) continue;   /* plunger: dynamic */
        line(d, UX(s->ax), UY(s->ay), UX(s->bx), UY(s->by));
    }
    SelectObject(d,GetStockObject(WHITE_PEN));
    if(gild) DeleteObject(gild);
    for (i = 0; i < 3; ++i) {
        Ellipse(d, UX(bumpx[i] - BUMP_R), UY(bumpy[i] - BUMP_R),
                UX(bumpx[i] + BUMP_R) + 1, UY(bumpy[i] + BUMP_R) + 1);

    }
    lights(d);
    dropbank(d);
}

/* ---- XOR-drawn moving parts -------------------------------------------- */
typedef struct {
    int on;
    int bx, by;                     /* ball centre, pixels               */
    int py;                         /* plunger tip, pixels               */
    int la, ra;                     /* flipper angle steps               */
} DYN;
static DYN shown;                   /* what is on screen now             */
static DYN inboard;                 /* flippers and plunger as drawn in the
                                       board; synced only when needed    */
static int balldirty;               /* something was drawn over the ball */

/* Bitmap cache of the static table, without the scorecard. If it can't be allocated, the table
   is drawn directly, which is slower but correct. */
static HDC board;
static HBITMAP boardbits, oldbits;
static int boardtry;
/* Optional one-bit XOR masks replace expensive screen line rasterizing.
   The bitmaps are small enough for normal 640 KB. Allocation failures
   retain successively simpler cached or native-line fallbacks. */
static HDC flipdc;
static HBITMAP flipbits, flipold;
static HDC flipwork;
static HBITMAP workbits, workold;
static int workwidth;
static HDC deltadc;
static HBITMAP deltabits, deltaold;
#define FLIP_MIDDLE (FLIP_STEPS-1-SUBSTEPS)
#if FLIP_MIDDLE <= 0 || FLIP_MIDDLE >= FLIP_STEPS
#error Review common displayed flipper states for this physics step count
#endif

static void freeflips(void)
{
    if(deltadc) {
        SelectObject(deltadc,deltaold);DeleteDC(deltadc);DeleteObject(deltabits);
        deltadc=NULL;deltabits=NULL;
    }
    if(flipwork) {
        SelectObject(flipwork,workold);DeleteDC(flipwork);DeleteObject(workbits);
        flipwork=NULL;workbits=NULL;
    }
    if(!flipdc) return;
    SelectObject(flipdc,flipold);DeleteDC(flipdc);DeleteObject(flipbits);
    flipdc=NULL;flipbits=NULL;
}

static HDC stripdc;                    /* one row of the scorecard       */
static HBITMAP stripbits, stripold;
static int stripfailed;

static void freestrip(void)
{
    if(!stripdc) return;
    SelectObject(stripdc,stripold);DeleteDC(stripdc);DeleteObject(stripbits);
    stripdc=NULL;
}

/* Some drivers push the whole row to the screen for every line of every
   glyph. Half a kilobyte of bitmap turns that into one short copy. */
static void cachestrip(HDC d)
{
    if(stripdc || stripfailed || !board) return;
    stripdc=CreateCompatibleDC(d);
    if(!stripdc) return;
    stripbits=CreateCompatibleBitmap(d,cw-(side?px0:0),cy);
    stripold=stripbits?SelectObject(stripdc,stripbits):NULL;
    if(!stripold) {
        DeleteDC(stripdc);stripdc=NULL;
        if(stripbits) DeleteObject(stripbits);
        return;
    }
    SelectObject(stripdc,GetStockObject(SYSTEM_FIXED_FONT));
}

static int glowing = -1;            /* bumper lit by a hit, or -1        */

static void freeboard(void)
{
    freeflips();
    freestrip();
    glowing = -1;                       /* the art is about to be redrawn */
    shown.on = inboard.on = 0;
    freeart(); arttry=boardtry=0;
    if (!board) return;
    SelectObject(board, oldbits);
    DeleteDC(board);
    DeleteObject(boardbits);
    board = NULL;
    boardbits = NULL;
}

static void cache(HDC d)
{
    if (board || boardtry) return;
    boardtry=1;
    rich = GetDeviceCaps(d, NUMCOLORS) >= 16;
    if (!native) return;                /* W16: smaller and faster without  */
    board = CreateCompatibleDC(d);
    if (!board) return;
    boardbits = CreateCompatibleBitmap(d, boardw, ch);
    if (!boardbits) { DeleteDC(board); board = NULL; return; }
    oldbits = SelectObject(board, boardbits);
    if (!oldbits) {                     /* low memory: draw direct      */
        DeleteDC(board); DeleteObject(boardbits);
        board = NULL; boardbits = NULL;
        return;
    }
    PatBlt(board, 0, 0, boardw, ch, BLACKNESS);
    table(board,0);
}

static void current(DYN *p)
{
    p->on = 1;
    p->la=lang;p->ra=rang;
    p->bx = SX(bx); p->by = SY(by);
    if (state == ST_OVER) p->bx = -1000;    /* no ball between games    */
    p->py=plungerpos[charge>0 ? charge : 0];
}

/* Without a board the ball stays one square blit: rounding it takes three,
   a fifth of the whole frame on W16. */
static void xball(HDC d, DYN *p)
{
    if (p->bx < 0) return;
    PatBlt(d, p->bx - ballrx, p->by - ballry,
           2 * ballrx + 1, 2 * ballry + 1, DSTINVERT);
}

/* The plain-line blade for when there is no mask bitmap. Parallel lines this
   flat never cross, so XOR still cancels, and W16's display server draws them
   far faster than it fills a polygon. */
static void lineblade(HDC d, int a, int left)
{
    POINT *b = blade[a];
    int mirror = flipleft + flipright + flipw - 1;
    int x0 = (b[0].x + b[4].x) / 2, y0 = (b[0].y + b[4].y) / 2;
    int x1 = (b[1].x + b[3].x) / 2, y1 = (b[1].y + b[3].y) / 2;
    int i;
    if (!left) { x0 = mirror - x0; x1 = mirror - x1; }
    for (i = -1; i < 2; ++i) {
        MoveTo(d, x0, y0 + i); LineTo(d, x1, y1 + i);
    }
}

/* One blade with the DC's own pen and brush, offset by (dx,dy). */
static void drawblade(HDC d, int a, int left, int dx, int dy)
{
    POINT p[BLADE_PTS];
    int i, mirror = flipleft + flipright + flipw - 1;
    for (i = 0; i < BLADE_PTS; ++i) {
        p[i].x = (left ? blade[a][i].x : mirror - blade[a][i].x) + dx;
        p[i].y = blade[a][i].y + dy;
    }
    Polygon(d, p, BLADE_PTS);
}

static void maskcolors(HDC d)
{
    /* A monochrome source bit 0 expands to black (no XOR), bit 1 to
       white (invert every destination plane), regardless of text color. */
    SetTextColor(d,RGB(0,0,0));SetBkColor(d,RGB(255,255,255));
}

static int flippair(int a,int b)
{
    int t;
    if(a==b) return 0;
    if(a>b) {t=a;a=b;b=t;}
    if(a==0 && b==FLIP_MIDDLE) return 1;
    if(a==0 && b==FLIP_STEPS-1) return 2;
    if(a==FLIP_MIDDLE && b==FLIP_STEPS-1) return 3;
    return -1;
}

static void cachedeltas(HDC d)
{
    static const int from[4]={0,0,0,FLIP_MIDDLE};
    static const int to[4]={0,FLIP_MIDDLE,FLIP_STEPS-1,FLIP_STEPS-1};
    int cell,j,k,x,index;
    /* A whole timer tick moves an upstroke to 15, and release 15->7->0.
       Cache all combinations of those three XOR differences for both
       blades. All other angle pairs still use the general work strip. */
    deltadc=CreateCompatibleDC(d);
    if(!deltadc) return;
    deltabits=CreateBitmap(workwidth*16,fliph,1,1,NULL);
    if(!deltabits) {DeleteDC(deltadc);deltadc=NULL;return;}
    deltaold=SelectObject(deltadc,deltabits);
    if(!deltaold) {DeleteDC(deltadc);DeleteObject(deltabits);
        deltadc=NULL;deltabits=NULL;return;}
    PatBlt(deltadc,0,0,workwidth*16,fliph,BLACKNESS);
    for(cell=1;cell<16;++cell) for(j=0;j<2;++j) {
        k=j ? cell/4 : cell%4;
        if(!k) continue;
        x=cell*workwidth+(j ? flipright-flipleft : 0);
        index=j*FLIP_STEPS;
        BitBlt(deltadc,x,0,flipw,fliph,flipdc,(index+from[k])*flipw,0,SRCINVERT);
        BitBlt(deltadc,x,0,flipw,fliph,flipdc,(index+to[k])*flipw,0,SRCINVERT);
    }
}

static void cacheflips(HDC d)
{
    int i,j;
    if(flipdc || th<16) return;
    flipdc=CreateCompatibleDC(d);
    if(!flipdc) return;
    flipbits=CreateBitmap(flipw*2*FLIP_STEPS,fliph,1,1,NULL);
    if(!flipbits) {DeleteDC(flipdc);flipdc=NULL;return;}
    flipold=SelectObject(flipdc,flipbits);
    if(!flipold) {DeleteDC(flipdc);DeleteObject(flipbits);
        flipdc=NULL;flipbits=NULL;return;}
    PatBlt(flipdc,0,0,flipw*2*FLIP_STEPS,fliph,BLACKNESS);
    SelectObject(flipdc,GetStockObject(WHITE_PEN));
    SelectObject(flipdc,GetStockObject(WHITE_BRUSH));
    for(j=0;j<2;++j) for(i=0;i<FLIP_STEPS;++i)
        drawblade(flipdc,i,!j,(j*FLIP_STEPS+i)*flipw-
                  (j ? flipright : flipleft),-fliptop);
    /* Compose old XOR new in memory, then flush the shared flipper rows
       only once. The display driver flushes rows on each screen BitBlt. */
    workwidth=flipright+flipw-flipleft;
    cachedeltas(d);
    flipwork=CreateCompatibleDC(d);
    if(!flipwork) return;
    workbits=CreateBitmap(workwidth,fliph,1,1,NULL);
    if(!workbits) {DeleteDC(flipwork);flipwork=NULL;return;}
    workold=SelectObject(flipwork,workbits);
    if(!workold) {DeleteDC(flipwork);DeleteObject(workbits);
        flipwork=NULL;workbits=NULL;}
}

static void xoneflip(HDC d,DYN *p,int left)
{
    int a=left ? p->la : p->ra;
    if(flipdc) {
        int top=bladetop[a];
        maskcolors(d);
        BitBlt(d,left ? flipleft : flipright,top,flipw,bladebot[a]-top,
               flipdc,(left ? a : FLIP_STEPS+a)*flipw,top-fliptop,SRCINVERT);
    } else lineblade(d,a,left);
}

static void changeflips(HDC d,DYN *old,DYN *n,int left,int right)
{
    int top=32767,bottom=-32767,y,h;
    /* One blade alone needs only its own half of the strip. */
    int x=left ? 0 : flipright-flipleft, w=left && right ? workwidth : flipw;
    int lp=left ? flippair(old->la,n->la) : 0;
    int rp=right ? flippair(old->ra,n->ra) : 0;
    if(left) {
        top=min(bladetop[old->la],bladetop[n->la]);
        bottom=max(bladebot[old->la],bladebot[n->la]);
    }
    if(right) {
        top=min(top,min(bladetop[old->ra],bladetop[n->ra]));
        bottom=max(bottom,max(bladebot[old->ra],bladebot[n->ra]));
    }
    y=top-fliptop;h=bottom-top;
    if(deltadc && lp>=0 && rp>=0) {
        maskcolors(d);
        BitBlt(d,flipleft+x,top,w,h,deltadc,(lp+4*rp)*workwidth+x,y,SRCINVERT);
        return;
    }
    if(!flipwork) {
        if(left) {xoneflip(d,old,1);xoneflip(d,n,1);}
        if(right) {xoneflip(d,old,0);xoneflip(d,n,0);}
        return;
    }
    PatBlt(flipwork,x,y,w,h,BLACKNESS);
    if(left) {
        BitBlt(flipwork,0,y,flipw,h,flipdc,old->la*flipw,y,SRCINVERT);
        BitBlt(flipwork,0,y,flipw,h,flipdc,n->la*flipw,y,SRCINVERT);
    }
    if(right) {
        int rx=flipright-flipleft;
        BitBlt(flipwork,rx,y,flipw,h,flipdc,(FLIP_STEPS+old->ra)*flipw,y,SRCINVERT);
        BitBlt(flipwork,rx,y,flipw,h,flipdc,(FLIP_STEPS+n->ra)*flipw,y,SRCINVERT);
    }
    maskcolors(d);
    BitBlt(d,flipleft+x,top,w,h,flipwork,x,y,SRCINVERT);
}

static void xflippers(HDC d, DYN *p)
{
    xoneflip(d,p,1);xoneflip(d,p,0);
}

static void plungerbar(HDC d,int y)
{
    int w=plungerr-plungerl;
    if(w>0) PatBlt(d,plungerl,y,w,1,DSTINVERT);
    else if(w<0) PatBlt(d,plungerr+1,y,-w,1,DSTINVERT);
}

static void xplunger(HDC d, DYN *p)
{
    int h=plungertail-p->py-1;
    /* Axis-aligned one-pixel lines, with exactly LineTo's endpoint rule.
       PatBlt uses the driver's bounded-row path instead of full flushing. */
    plungerbar(d,p->py);
    if(h>0) PatBlt(d,plungerc,p->py+1,1,h,DSTINVERT);
    else if(h<0) PatBlt(d,plungerc,plungertail+1,1,-h,DSTINVERT);
}

static void changeplunger(HDC d,DYN *old,DYN *n)
{
    int h=n->py-old->py;
    if(old->py+1>plungertail || n->py+1>plungertail) {
        xplunger(d,old);xplunger(d,n);return;
    }
    plungerbar(d,old->py);plungerbar(d,n->py);
    /* The identical lower portion of the two shafts cancels in XOR. */
    if(h>0) PatBlt(d,plungerc,old->py+1,1,h,DSTINVERT);
    else if(h<0) PatBlt(d,plungerc,n->py+1,1,-h,DSTINVERT);
}

static void xall(HDC d, DYN *p)
{
    xball(d, p); xflippers(d, p); xplunger(d, p);
}

static void xbegin(HDC d)
{
    SetROP2(d, R2_NOT);
    SelectObject(d, GetStockObject(WHITE_PEN));
}

/* Light a struck bumper: white and red become yellow and magenta, in the
   board as well as on screen. Doing it twice puts everything back. */
static HBRUSH glowbrush;
static void glowblit(HDC d,int i)
{
    static const signed char bar[3][4]={{-6,-4,13,9},{-4,-6,9,2},{-4,5,9,2}};
    HBRUSH old=glowbrush?SelectObject(d,glowbrush):NULL;
    int k,x,y;
    for(k=0;k<3;++k) {
        x=UX(bumpx[i]+bar[k][0]);y=UY(bumpy[i]+bar[k][1]);
        PatBlt(d,x,y,UX(bumpx[i]+bar[k][0]+bar[k][2])-x,
               UY(bumpy[i]+bar[k][1]+bar[k][3])-y,
               old?PATINVERT:DSTINVERT);
    }
    if(old) SelectObject(d,old);
}
static void glow(HDC d,int i)
{
    if(i==glowing) return;
    if(rich && !glowbrush) glowbrush=CreateSolidBrush(RGB(0,0,128));
    if(glowing>=0) {glowblit(d,glowing);if(board) glowblit(board,glowing);}
    if(i>=0) {glowblit(d,i);if(board) glowblit(board,i);}
    glowing=i;
    balldirty=1;
}

/* Flippers and plunger from *old to *n, on the screen or in the board. */
static void moveparts(HDC d,DYN *old,DYN *n)
{
    int left=n->la!=old->la,right=n->ra!=old->ra;
    if(left || right) {
        if(!flipdc) xbegin(d);
        if(flipwork || deltadc) changeflips(d,old,n,left,right);
        else {
            if(left) {xoneflip(d,old,1);xoneflip(d,n,1);}
            if(right) {xoneflip(d,old,0);xoneflip(d,n,0);}
        }
    }
    if(n->py!=old->py) changeplunger(d,old,n);
}

/* Catch the board up with the parts in *n. Most flips happen while the ball
   is elsewhere and never have to be drawn here at all. */
static void syncboard(DYN *n)
{
    if(!inboard.on) {xbegin(board);xflippers(board,n);xplunger(board,n);}
    else if(n->la!=inboard.la || n->ra!=inboard.ra || n->py!=inboard.py)
        moveparts(board,&inboard,n);
    else return;
    inboard=*n;
    /* lights() and dropbank() expect this state. */
    SetROP2(board,R2_COPYPEN);
    SelectObject(board,GetStockObject(WHITE_PEN));
    SelectObject(board,GetStockObject(NULL_BRUSH));
}

/* Board only: erase the ball at *old, then paint it at *n. */
static void moveball(HDC d,DYN *old,DYN *n)
{
    int i,x=old->bx-ballrx,y=old->by-ballry;
    balldirty=0;
    if(old->bx>=0) {
        if(old->by+ballry>=fliptop) syncboard(n);
        BitBlt(d,x,y,2*ballrx+1,min(2*ballry+1,ch-y),board,x,y,SRCCOPY);
    }
    if(n->bx>=0) for(i=0;i<discn;++i)
        PatBlt(d,n->bx-discx[i],n->by-discy[i],
               2*discx[i]+1,2*discy[i]+1,WHITENESS);
}

/* Move the parts on screen from 'shown' to the current state. */
static void update(HDC d)
{
    DYN n;
    int moved;
    current(&n);
    if (!shown.on) { xbegin(d); xall(d, &n); shown = n; return; }
    moved=n.bx!=shown.bx || n.by!=shown.by;
    if(!board && moved) {xball(d,&shown);xball(d,&n);}
    if(n.la!=shown.la || n.ra!=shown.ra || n.py!=shown.py) {
        moveparts(d,&shown,&n);
        /* A still ball needs repair where a part moved underneath it. */
        if(n.by+ballry>=fliptop) balldirty=1;
    }
    if(board && (moved || balldirty)) moveball(d,&shown,&n);
    shown = n;
}

/* Redraw changed static parts (lights, targets) under the moving ones. */
static void refresh(HDC d, unsigned ev)
{
    /* Dirty areas end at table y=141; flippers start below y=199 and
       the plunger at y=236. Only the ball can overlap at usable sizes.
       Preserve the general XOR path for degenerate tiny layouts.
       With a board, the ball is simply painted again afterwards. */
    if(shown.on && !board) {
        if(th<16) {xbegin(d);xall(d,&shown);}
        else xball(d,&shown);
    }
    balldirty=1;
    SetROP2(d, R2_COPYPEN);
    SelectObject(d,GetStockObject(WHITE_PEN));
    if (board) {
        if (ev & EV_LANE) {
            int i;
            lights(board);
            for (i = 0; i < 3; ++i)
                BitBlt(d, UX(lanex[i]-3), UY(43),
                       UX(lanex[i]+3)-UX(lanex[i]-3)+1,
                       UY(47)-UY(43)+1, board,
                       UX(lanex[i]-3), UY(43), SRCCOPY);
        }
        if (ev & EV_TARGET) {
            dropbank(board);
            BitBlt(d, UX(134)-1, UY(98), UX(144)-UX(134)+2,
                   UY(141)-UY(98)+1, board, UX(134)-1, UY(98), SRCCOPY);
        }
    } else {
        SelectObject(d, GetStockObject(NULL_BRUSH));
        if (ev & EV_LANE) lights(d);
        if (ev & EV_TARGET) dropbank(d);
    }
    if(shown.on && !board) {
        if(th<16) {xbegin(d);xall(d,&shown);SetROP2(d,R2_COPYPEN);}
        else xball(d,&shown);
    }
}

/* ---- info panel -------------------------------------------------------- */
static int needlayout;                  /* WM_SIZE could not get a DC   */
static int paused, msgt, msgver, sound = 1, soundok;
static char msg[24];
/* Avoid reprinting every label whenever a score or message changes. */
static char paneltext[PANEL_ROWS][40];
static unsigned panelvalid;
static int panelstyle;
enum { P_WHITE, P_GOLD, P_HEADER };

static void say(char *s, int t) { lstrcpy(msg, s); msgt = t; ++msgver; }

/* All panel strings are local ASCII and bounded by the existing
 * 40-byte row. Compare/copy in game memory, not through 16-bit WinAPI
 * string thunks. An unchanged row needs neither colour nor drawing. */
static void text(HDC d, int row, char *s, int style)
{
    RECT r;
    char *old=paneltext[row];
    unsigned n=0,was=(panelvalid & (1U<<row))?lstrlen(old):sizeof(paneltext[0]);
    HDC t=stripdc?stripdc:d;
    int x = px0 + (side ? 2 : 0), y = py0 + row * cy;
    unsigned mask=1U<<row;
    if(panelvalid & mask) {
        while(n<sizeof(paneltext[0])-1 && s[n]==old[n]) {
            if(!s[n]) return;
            n++;
        }
        if(!s[n]&&!old[n])return;
    }
    while(n<sizeof(paneltext[0])-1 && s[n]) {old[n]=s[n];n++;}
    old[n]=0;
    if(panelstyle!=style) {
        SetTextColor(t,style==P_WHITE?RGB(255,255,255):RGB(255,255,0));
        SetBkColor(t,style==P_HEADER?RGB(128,0,0):RGB(0,0,0));
        panelstyle=style;
    }
    if (side) { r.left = px0; r.right = panelright; }
    else { r.left = 0; r.right = cw; }
    r.top = y; r.bottom = y + cy;
    panelvalid |= mask;
    if(stripdc) {
        int left=r.left,w=r.right-left,used=(int)(max(n,was)+1)*cx;
        r.left=0;r.right=w;r.top=0;r.bottom=cy;
        if(used<w) w=used;              /* the rest is already blank      */
        if(ExtTextOut(t,x-left,0,ETO_OPAQUE,&r,s,n,NULL)) {
            BitBlt(d,left,y,w,cy,t,0,0,SRCCOPY);
            return;
        }
        /* No text in bitmaps here: go direct from now on. */
        freestrip();stripfailed=1;
        panelvalid &= ~mask;panelstyle=-1;
        text(d,row,s,style);
        return;
    }
    if(!ExtTextOut(d, x, y, ETO_OPAQUE, &r, s, n, NULL)) panelvalid &= ~mask;
}

static void paneldraw(HDC d)
{
    char s[40];
    char *m = msg;
    int accent=rich?P_GOLD:P_WHITE, header=rich?P_HEADER:P_WHITE;

    panelstyle=-1;  /* memory and screen DC selections are independent */
    if (paused) m = "PAUSED - P";
    else if (!msgt) {
        if (state == ST_OVER) m = "SPACE: START";
        else if (state == ST_LANE) m = "HOLD SPACE";
        else m = "";
    }
    if (!side) {
        if (state == ST_OVER && score == 0) wsprintf(s, "HIGH %ld", best);
        else wsprintf(s, "%ld  BALL %d", score, ballnum);
        text(d, 0, s,P_WHITE);
        text(d, 1, m,P_WHITE);
        return;
    }
    text(d, 0, "  WONDERLAND",header);
    text(d, 1, " ROYAL PINBALL",header);
    text(d, 2, "SCORE",accent);
    wsprintf(s, "%ld", score); text(d, 3, s,accent);
    wsprintf(s, "HIGH %ld", best); text(d, 4, s,P_WHITE);
    if (state == ST_OVER) lstrcpy(s, "GAME OVER");
    else wsprintf(s, "BALL %d OF %d", ballnum, BALLS_PER_GAME);
    text(d, 5, s,P_WHITE);
    wsprintf(s, "BONUS %d X%d", bonus, mult); text(d, 6, s,P_WHITE);
    text(d, 7, m,accent);
    text(d, 8, "A/L  FLIPPERS",P_WHITE);
    text(d, 9, "SPACE PLUNGER",P_WHITE);
    text(d, 10, "P    PAUSE",P_WHITE);
    text(d, 11, soundok ? (sound ? "S    SOUND ON" : "S    SOUND OFF") : "",P_WHITE);
}

static void panel(HDC d)
{
    SelectObject(d,GetStockObject(SYSTEM_FIXED_FONT));
    SetROP2(d,R2_COPYPEN);
    paneldraw(d);
}

/* ---- sound: Tandy PSG, guarded ----------------------------------------- */
/* Direct PSG writes only in real mode, only with the Tandy ROM signature,
   and only while this app holds the Windows sound device, so it never
   talks over another sound user. Every exit path mutes all channels. */
static FXPlayer sfxplayer;
static DWORD fxclock;
/* Optional W16 broker. No private static imports: real Windows keeps its
 * existing Tandy ROM + actual OpenSound path. The broker owns all new I/O. */
typedef WORD (FAR PASCAL *FXAcquire)(void);
typedef WORD (FAR PASCAL *FXFrame)(const FXSoundFrame FAR *);
typedef void (FAR PASCAL *FXRelease)(void);
static FXFrame fxframe;
static FXRelease fxrelease;
static FXSoundFrame fxwire;
static void fxnowrite(unsigned char v){(void)v;}
static int broker_open(void)
{
    HMODULE h=GetModuleHandle("W16SFX");
    FXAcquire acquire;
    WORD backend;
    if(!h)return -1; /* not W16, use original sound-device path */
    acquire=(FXAcquire)GetProcAddress(h,"Acquire");
    fxframe=(FXFrame)GetProcAddress(h,"Frame");
    fxrelease=(FXRelease)GetProcAddress(h,"Release");
    if(!acquire||!fxframe||!fxrelease){fxframe=0;fxrelease=0;return 0;}
    backend=acquire();
    if(!backend||backend>FXS_SPEAKER){fxframe=0;fxrelease=0;return 0;}
    sfxplayer.tandy=(backend==FXS_TANDY);
    return 1;
}
static void broker_frame(int restart)
{
    unsigned i;
    if(!fxframe)return;
    fxwire.cue=sfxplayer.cue;fxwire.retrigger=restart!=0;fxwire.ticks=5;
    for(i=0;i<8;i++)fxwire.reg[i]=sfxplayer.reg[i];
    if(!fxs_valid(&fxwire)||!fxframe((const FXSoundFrame FAR *)&fxwire)){
        fxrelease();fxframe=0;fxrelease=0;soundok=0;
    }
}
/* The explicit mute path still calls broker_frame directly. Only
 * redundant idle states are allowed to reduce Tandy IPC load. */
static void broker_idle(void)
{
    if(fxframe&&fx_idle_due(&sfxplayer))broker_frame(0);
}
#define PSG 0xC0
static void psgwrite(unsigned char byte)
{
    volatile unsigned char delay;
    outp(PSG,byte);
    /* Pace consecutive OUTs on the original TI PSG. */
    for(delay=0;delay<4;delay++);
}
static void psgmute(void)
{
    fx_mute(&sfxplayer,fxframe?fxnowrite:psgwrite);
    if(fxframe)broker_frame(0);
    fxclock=GetTickCount();
}
static void soundclose(void)
{
    if(fxrelease){fxrelease();fxframe=0;fxrelease=0;}
    else if(soundok){psgmute();CloseSound();}
    soundok=0;
}
static void sounds(unsigned ev)
{
    DWORD now;
    int restart;
    unsigned oldcue;
    FXWrite write;
    if(!soundok)return;
    if(!sound){broker_idle();return;}
    write=fxframe?fxnowrite:psgwrite;
    oldcue=sfxplayer.cue;
    now=GetTickCount();
    fx_elapsed(&sfxplayer,now-fxclock,write);
    fxclock=now;
    restart=fx_events(&sfxplayer,ev,state,vx>80||vx<-80||vy>80||vy<-80,write);
    if(fxframe){
        if(!restart&&!oldcue&&!sfxplayer.cue)broker_idle();
        else broker_frame(restart||oldcue!=sfxplayer.cue);
    }
}

static int tandypsg(void)
{
    unsigned char far *sig = (unsigned char far *)0xF000C000L;
    if (GetWinFlags() & WF_PMODE) return 0;
    return *sig == 0x21 && *((unsigned char far *)0xF000FFFEL) == 0xff;
}

/* ---- high score --------------------------------------------------------- */
/* WONDER.INI, two lines: in the Windows directory, or under W16 in the
   directory it was started from. Opening any file there loads W16's document
   bank, so ask DOS whether the file exists first: that is always resident. */
#define INI_MAX 96
static char ini[INI_MAX];
static int unsaved;                     /* 1: to be written, 2: due now   */

static void inipath(void)
{
    unsigned n=0;
    if(native) {
        n=GetWindowsDirectory(ini,INI_MAX-14);
        if(n>=INI_MAX-14) n=0;
        if(n && ini[n-1]!='\\') ini[n++]='\\';
    }
    lstrcpy(ini+n,"WONDER.INI");
}

static int inifound(void)
{
    char *p=ini;
    int found=0;
    _asm {
        mov  dx,p
        mov  ax,4300h
        int  21h
        jc   absent
        mov  found,1
    absent:
    }
    return found;
}

/* The stored score, 0 if there is none. Returns 0 only when there is a file
   that could not be read, which must never be mistaken for no score. */
static int readhigh(long *v)
{
    static char key[]="high";
    char s[INI_MAX],*p;
    int f,n,i;
    *v=0;
    if(!inifound()) return 1;
    f=_lopen(ini,OF_READ);
    if(f==-1) return 0;
    n=_lread(f,s,INI_MAX-1);
    _lclose(f);
    if(n<0 || n>=INI_MAX) return 0;
    s[n]=0;
    for(p=s;*p;) {
        while(*p==' ') ++p;
        for(i=0;i<4 && (*p|32)==key[i];++i) ++p;
        while(*p==' ') ++p;
        if(i==4 && *p=='=') {
            do ++p; while(*p==' ');
            for(i=0;i<8 && *p>='0' && *p<='9';++i) *v=*v*10+(*p++-'0');
            if(*v>99999990L) *v=99999990L;
            return 1;
        }
        while(*p && *p++!='\n') ;
    }
    return 1;
}

/* Written over the old text without truncating it first. The score only ever
   grows, so a write that fails outright leaves the old one readable. */
static int writehigh(void)
{
    char s[40];
    long old;
    int f,n,ok;
    if(!readhigh(&old)) return 0;
    if(old>=best) {best=old;return 1;}  /* missed at startup: keep it     */
    n=wsprintf(s,"[Royal Pinball]\r\nHigh=%ld\r\n",best);
    f=inifound()?_lopen(ini,OF_READWRITE):_lcreat(ini,0);
    if(f==-1) return 0;
    ok=_lwrite(f,s,n)==n;
    return _lclose(f)==0 && ok;
}

static void loadhigh(void)
{
    inipath();
    if(!readhigh(&best)) say("HIGH NOT READ",90);
}

/* Try, then try again with the drawing bitmaps given back. A failure keeps
   the score pending for the end of the next game, and for exit. */
static void savehigh(HWND w)
{
    if(!unsaved) return;
    unsaved=!writehigh();
    if(unsaved && board) {
        freeboard();
        InvalidateRect(w,NULL,FALSE);
        unsaved=!writehigh();
    }
    if(unsaved) {say("NOT SAVED",90);return;}
    ++msgver;                           /* best may have changed          */
}

/* Rough distance from the ball to a bumper, to tell which was struck. */
static int bdist(int i)
{
    int dx = bx / Q - bumpx[i], dy = by / Q - bumpy[i];
    return (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
}

/* Lamp patterns that belong to the show, not to the rules. */
static int chase, blink;
static int lampshow(void)
{
    if(state==ST_OVER) {
        if(++chase>=18) chase=0;
        return 1<<(chase/6);
    }
    if(blink) return --blink & 2 ? 7 : 0;
    return lanes;
}

/* ---- window ------------------------------------------------------------ */
static void repaint(HWND w)
{
    HDC d;
    if (IsIconic(w)) return;            /* nothing to see, nothing to build */
    d = GetDC(w);
    if (!d) return;
    if (needlayout) {
        SelectObject(d, GetStockObject(SYSTEM_FIXED_FONT));
        layout(d);
        needlayout = 0;
    }
    cache(d);
    if (native) cacheflips(d);
    cachestrip(d);
    if (!board) glowing = -1;
    panelvalid=0;
    if (board) {
        if (!shown.on) current(&shown);
        syncboard(&shown);
        BitBlt(d, 0, 0, boardw, ch, board, 0, 0, SRCCOPY);
        PatBlt(d, boardw, 0, cw - boardw, ch, BLACKNESS);
        balldirty = 1;
    } else {
        PatBlt(d, 0, 0, cw, ch, BLACKNESS);
        table(d,1);
        shown.on = 0;
    }
    scorecard(d);
    panel(d);
    update(d);
    ReleaseDC(w, d);
}

static void pause(HWND w, int on)
{
    HDC d;
    paused = on;
    leftkey = rightkey = 0;
    cancelplunger();                    /* never fire on pause          */
    if (soundok) psgmute();
    if (IsIconic(w)) return;            /* repainted when it comes back  */
    d = GetDC(w);
    if (!d) { InvalidateRect(w, NULL, FALSE); return; }
    panel(d);
    ReleaseDC(w, d);
}

#ifdef __WATCOMC__
#define WINPROC_EXPORT __export
#else
#define WINPROC_EXPORT /* MSC build exports WndProc via PINBALL.DEF */
#endif
LONG FAR PASCAL WINPROC_EXPORT WndProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    PAINTSTRUCT ps;
    HDC d;
    unsigned ev;
    static long pscore = -1;
    static int pball, pstate, pbonus, pmult, pmsg, pver;
    static long pbest;
    static int glowt;

    switch (m) {
    case WM_CREATE:
        reset();
        /* Sound first, while the most memory is free; then the score; the
           drawing bitmaps get what is left, when the window is painted. */
        soundok=broker_open();
        if(soundok<0)soundok=tandypsg() && OpenSound() > 0;
        if (soundok) psgmute();
        loadhigh();
        if (!SetTimer(w, 1, 55, NULL)) {
            soundclose();
            return -1L;
        }
        return 0;

    case WM_SIZE:
        freeboard();                    /* an icon needs none of it      */
        if (wp == SIZEICONIC) return 0;
        cw = LOWORD(lp); ch = HIWORD(lp);
        d = GetDC(w);
        if (d) {
            SelectObject(d, GetStockObject(SYSTEM_FIXED_FONT));
            layout(d);
            ReleaseDC(w, d);
            needlayout = 0;
        } else needlayout = 1;
        InvalidateRect(w, NULL, FALSE);
        return 0;

    case WM_ERASEBKGND:
        return 1L;

    case WM_PAINT:
        /* Always repaint everything so the XOR parts stay consistent. */
        BeginPaint(w, &ps);
        EndPaint(w, &ps);
        repaint(w);
        return 0;

    case WM_KEYDOWN:
        if (paused && wp != 'P') return 0;
        if (wp == 'A' || wp == VK_LEFT) setflip(1, 1);
        else if (wp == 'L' || wp == VK_RIGHT) setflip(0, 1);
        else if (wp == VK_SPACE) setplunger(1);
        else if (wp == 'P' && !(lp & 0x40000000L)) pause(w, !paused);
        else if (wp == 'S' && !(lp & 0x40000000L) && soundok) {
            sound = !sound;
            psgmute();
            pscore = -1;                /* redraw the panel             */
        }
        return 0;

    case WM_KEYUP:
        if (wp == 'A' || wp == VK_LEFT) setflip(1, 0);
        else if (wp == 'L' || wp == VK_RIGHT) setflip(0, 0);
        else if (wp == VK_SPACE) setplunger(0);
        return 0;

    case WM_KILLFOCUS:
        if (!paused) pause(w, 1);
        return 0;

    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) { SetCursor(NULL); return 1L; }
        break;

    case WM_TIMER:
        if (paused || IsIconic(w) || !cw) {
            if(soundok&&sfxplayer.cue)psgmute();
            else if(soundok&&fxframe)broker_idle();
            return 0;
        }
        if (needlayout || !shown.on) { InvalidateRect(w, NULL, FALSE); return 0; }
        pbest = best;
        ev = tick();
        if (ev & EV_SAVE) say("BALL SAVED", 36);
        if (ev & EV_MULT) {
            static char mm[] = "MULTIPLIER X0";
            mm[12] = (char)('0' + mult);
            say(mm, 36);
            blink = 16;
        }
        if ((ev & EV_DRAIN) && lastbonus > 0) {
            static char bm[24];
            wsprintf(bm, "BONUS %ld", lastbonus);
            say(bm, 45);
        }
        if ((ev & EV_OVER) && best > pbest) {
            say("NEW HIGH SCORE", 72);
            unsaved = 2;
        } else if ((ev & EV_OVER) && unsaved) unsaved = 2;
        if (msgt) --msgt;
        sounds(ev);
        if (unsaved == 2 && state == ST_OVER && !msgt && !sfxplayer.cue)
            savehigh(w);
        {
            int show = lampshow();
            ev &= ~EV_LANE;
            if (show != lampbits) { lampbits = show; ev |= EV_LANE; }
        }
        d = GetDC(w);
        if (!d) { InvalidateRect(w, NULL, FALSE); return 0; }
        if (ev & EV_BUMPER) {
            int i, hit = 0;
            for (i = 1; i < 3; ++i)
                if (bdist(i) < bdist(hit)) hit = i;
            glow(d, hit);
            glowt = 3;
        } else if (glowt && !--glowt) glow(d, -1);
        if (ev & (EV_LANE | EV_TARGET)) refresh(d, ev);
        update(d);
        if (score != pscore || ballnum != pball || state != pstate ||
            bonus != pbonus || mult != pmult || (msgt != 0) != pmsg ||
            msgver != pver) {
            panel(d);
            pscore = score; pball = ballnum; pstate = state;
            pbonus = bonus; pmult = mult; pmsg = msgt != 0; pver = msgver;
        }
        ReleaseDC(w, d);
        return 0;

    case WM_ENDSESSION:
        if (wp) savehigh(w);
        return 0;

    case WM_DESTROY:
        KillTimer(w, 1);
        soundclose();
        freeboard();
        savehigh(w);
        if (glowbrush) DeleteObject(glowbrush);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(w, m, wp, lp);
}

int PASCAL WinMain(HANDLE inst, HANDLE prev, LPSTR cmd, int show)
{
    WNDCLASS wc;
    HWND w;
    MSG msgq;
    HDC screen;
    TEXTMETRIC tm;
    int sw, sh, ww, wh, fw=8, fh=8, clienth, panelw;
    long num, den;

    native = LoadIcon(NULL, IDI_APPLICATION) != NULL;
    if (!prev) {
        wc.style = 0;
        wc.lpfnWndProc = WndProc;
        wc.cbClsExtra = wc.cbWndExtra = 0;
        wc.hInstance = inst;
        wc.hIcon = native ? LoadIcon(inst, MAKEINTRESOURCE(1)) : NULL;
        wc.hCursor = NULL;              /* no pointer over the table     */
        wc.hbrBackground = GetStockObject(BLACK_BRUSH);
        wc.lpszMenuName = NULL;
        wc.lpszClassName = "TandyPinball";
        if (!RegisterClass(&wc)) return 1;
    }
    sw=GetSystemMetrics(SM_CXSCREEN);
    sh=GetSystemMetrics(SM_CYSCREEN);
    screen=GetDC(NULL);
    if(screen) {
        SelectObject(screen,GetStockObject(SYSTEM_FIXED_FONT));
        if(GetTextMetrics(screen,&tm)) {
            if(tm.tmAveCharWidth>0) fw=tm.tmAveCharWidth;
            if(tm.tmHeight>0) fh=tm.tmHeight;
        }
        ReleaseDC(NULL,screen);
    }
    /* Keep the playfield generously sized on short retro displays. On
       larger ones, open a compact centered window rather than a desktop. */
    wh = sh >= 400 ? (sh*4)/5 : (sh >= 300 ? sh-24 : sh);
    clienth=wh-GetSystemMetrics(SM_CYCAPTION)-4;
    if(clienth<1) clienth=1;
    num=160L*3*sw; den=244L*4*sh;
    panelw=PANEL_COLS*fw+16;
    ww=(int)(clienth*num/den)+panelw;
    if(ww>sw || clienth<PANEL_ROWS*fh+8) ww=sw;
    w = CreateWindow("TandyPinball",
                     GetSystemMetrics(SM_CXSCREEN) < 240 ?
                         "Wonderland" : "Wonderland Pinball",
                     WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                     (sw-ww)/2, (sh-wh)/2, ww, wh,
                     NULL, NULL, inst, NULL);
    if (!w) return 2;
    /* Let the ordinary message loop combine pending map/exposure paints.
       Synchronous UpdateWindow here presented the whole table twice. */
    ShowWindow(w, show);
    while (GetMessage(&msgq, NULL, 0, 0)) {
        TranslateMessage(&msgq);
        DispatchMessage(&msgq);
    }
    (void)cmd;
    return (int)msgq.wParam;
}

