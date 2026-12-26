/*
 * PINBALL.C - Tandy Pinball for Windows 3.0 real mode on an 8088.
 *
 * A: left flipper   L: right flipper   Space: hold to pull the plunger,
 * release to shoot (also starts a game)   P: pause   S: sound on/off
 *
 * The table scales to any display mode, keeping it the right shape on a
 * 4:3 monitor. The static table lives in a bitmap; the ball, flippers and
 * plunger are drawn with XOR so moving them never redraws the table.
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
#define PANEL_COLS 17
#define PANEL_ROWS 12
/* Geometry tables trade about 160 bytes for repeated 32-bit arithmetic on the 8088. */
static int tipleft[FLIP_STEPS], tipright[FLIP_STEPS], tipy[FLIP_STEPS];
static int plungerpos[CHARGE_MAX+1];
static int pivleft, pivright, pivy, plungerl, plungerc, plungerr, plungertail;
static int ballrx, ballry;          /* ball half-size in pixels          */

static int SX(int q) { return ox + (int)(((long)q * kx) >> 16); }
static int SY(int q) { return oy + (int)(((long)q * ky) >> 16); }
#define UX(u) SX((u) * Q)
#define UY(u) SY((u) * Q)

static void layout(HDC d)
{
    TEXTMETRIC tm;
    int i;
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
    kx = ((long)tw << 16) / (TABLE_W * Q);
    ky = ((long)th << 16) / (TABLE_H * Q);
    ballrx = (int)((BALL_R * Q * kx) >> 16);
    ballry = (int)((BALL_R * Q * ky) >> 16);
    if (ballrx < 1) ballrx = 1;
    if (ballry < 1) ballry = 1;
    for(i=0;i<FLIP_STEPS;++i) {
        tipleft[i]=SX(LPIV_X*Q+flipdx[i]);
        tipright[i]=SX(RPIV_X*Q-flipdx[i]);
        tipy[i]=SY(PIV_Y*Q+flipdy[i]);
    }
    for(i=0;i<=CHARGE_MAX;++i)
        plungerpos[i]=UY(236)+(int)(((long)i*6*Q*ky/CHARGE_MAX)>>16);
    pivleft=UX(LPIV_X);pivright=UX(RPIV_X);pivy=UY(PIV_Y);
    plungerl=UX(146);plungerr=UX(155);plungerc=UX(150);plungertail=UY(244);
}

/* ---- static table ------------------------------------------------------ */
static void line(HDC d, int x1, int y1, int x2, int y2)
{
    MoveTo(d, x1, y1);
    LineTo(d, x2, y2);
    SetPixel(d, x2, y2, RGB(255, 255, 255));    /* LineTo skips the end */
}

static void lights(HDC d)
{
    int i;
    for (i = 0; i < 3; ++i) {
        int l = UX(lanex[i] - 3), r = UX(lanex[i] + 3) + 1;
        int t = UY(43), b = UY(47) + 1;
        PatBlt(d, l, t, r - l, b - t, BLACKNESS);
        if (lanes & (1 << i)) PatBlt(d, l, t, r - l, b - t, WHITENESS);
        else Rectangle(d, l, t, r, b);
    }
}

static void dropbank(HDC d)
{
    int i, x = UX(134);
    PatBlt(d, x - 1, UY(104), 3, UY(133) - UY(104) + 1, BLACKNESS);
    for (i = 0; i < 3; ++i) {
        if (targets & (1 << i)) continue;
        line(d, x, UY(104 + 10 * i), x, UY(113 + 10 * i));
        line(d, x - 1, UY(104 + 10 * i), x - 1, UY(113 + 10 * i));
    }
    line(d, x, UY(104), UX(144), UY(98));
    line(d, x, UY(133), UX(144), UY(141));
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
static void rose(HDC d,int x,int y,HBRUSH petals,HBRUSH rim,HBRUSH leaves)
{
    tile(d,x+2,y+4,2,7,leaves);
    tile(d,x,y+7,2,2,leaves);
    tile(d,x+4,y+8,2,2,leaves);
    tile(d,x+1,y,4,5,rim);
    tile(d,x,y+1,6,3,rim);
    tile(d,x+1,y+1,4,3,petals);
    tile(d,x+2,y+1,2,1,GetStockObject(WHITE_BRUSH));
}
static void heart(HDC d, int x, int y, HBRUSH b)
{
    tile(d, x-3, y-2, 2, 2, b); tile(d, x+1, y-2, 2, 2, b);
    tile(d, x-4, y, 8, 2, b); tile(d, x-3, y+2, 6, 2, b);
    tile(d, x-2, y+4, 4, 2, b); tile(d, x-1, y+6, 2, 2, b);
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

static void wonderland(HDC d,int lowmem)
{
    static const int depth[] = {27, 36, 49, 68, 94, 129, 173, 224};
    static const int width[] = {26, 36, 48, 59, 65, 65, 65, 65};
    HBRUSH blue, red, gold, dress, wine, court, ink, white, oldbrush;
    HBRUSH brass, shade, leaves;
    HPEN artpen, oldpen;
    POINT p[16];
    RECT r;
    int row, col, y0, y1, w0, w1, x, y, i;
    white = GetStockObject(WHITE_BRUSH);
    ink = GetStockObject(BLACK_BRUSH);
    blue = rich ? CreateSolidBrush(RGB(0,0,128)) : ink;
    red = rich ? CreateSolidBrush(RGB(255,0,0)) : white;
    gold = rich ? CreateSolidBrush(RGB(255,255,0)) : white;
    dress = rich ? CreateSolidBrush(RGB(0,255,255)) : white;
    wine = rich ? CreateSolidBrush(RGB(128,0,0)) : ink;
    court = rich ? CreateSolidBrush(RGB(128,0,128)) : ink;
    brass = rich ? CreateSolidBrush(RGB(128,128,0)) : white;
    shade = rich ? CreateSolidBrush(RGB(192,192,192)) : white;
    leaves = rich ? CreateSolidBrush(RGB(0,128,0)) : ink;
    if (!blue) blue = ink;
    if (!red) red = white;
    if (!gold) gold = white;
    if (!dress) dress = white;
    if (!wine) wine = ink;
    if (!court) court = ink;
    if (!brass) brass=white;
    if (!shade) shade=white;
    if (!leaves) leaves=ink;
    oldpen = SelectObject(d, GetStockObject(NULL_PEN));
    oldbrush = SelectObject(d, wine);
    /* The arch and lower apron make the cabinet a solid object. */
    for (i=0;i<12;++i) {p[i].x=UX(segs[i].ax);p[i].y=UY(segs[i].ay);}
    p[12].x=UX(156);p[12].y=UY(80);
    p[13].x=UX(156);p[13].y=UY(244);
    p[14].x=UX(4);p[14].y=UY(244);
    Polygon(d,p,15);
    SelectObject(d,blue);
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
    SelectObject(d,rich ? court : GetStockObject(NULL_BRUSH));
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
    /* Recessed lamp sockets and target cabinet preserve the black erase
       strips used by the incremental lamps/targets drawing functions. */
    boxart(d,130,97,15,46,gold,ink);
    for(x=0;x<3;++x) boxart(d,lanex[x]-5,41,10,8,gold,ink);
    /* Royal playing-card portraits, with corner pips and double frames. */
    cards(d,lowmem,gold,brass,wine,blue,white,shade,red,dress);
    /* Porcelain bumper caps on red pedestals. */
    for(x=0;x<3;++x) {
        SelectObject(d,wine);
        Ellipse(d,UX(bumpx[x]-10),UY(bumpy[x]-8),UX(bumpx[x]+11),UY(bumpy[x]+12));
        SelectObject(d,gold);
        Ellipse(d,UX(bumpx[x]-9),UY(bumpy[x]-9),UX(bumpx[x]+10),UY(bumpy[x]+10));
        SelectObject(d,white);
        Ellipse(d,UX(bumpx[x]-7),UY(bumpy[x]-7),UX(bumpx[x]+8),UY(bumpy[x]+8));
        heart(d,bumpx[x],bumpy[x]-2,rich ? red : ink);
    }
    /* Jewel arch, brass shooter guide, and royal apron. */
    for(x=42;x<=118;x+=19) {
        if(x==80) continue;
        tile(d,x,17,2,2,gold);tile(d,x-1,19,4,2,gold);tile(d,x,21,2,2,gold);
    }
    /* White Rabbit's pocket watch, a painted crest above the lanes. */
    SelectObject(d,GetStockObject(NULL_PEN));
    SelectObject(d,brass);
    Ellipse(d,UX(72),UY(12),UX(88),UY(27));
    SelectObject(d,gold);
    Ellipse(d,UX(73),UY(12),UX(87),UY(26));
    tile(d,78,9,4,4,gold);
    SelectObject(d,white);
    Ellipse(d,UX(75),UY(14),UX(85),UY(24));
    SelectObject(d,GetStockObject(BLACK_PEN));
    MoveTo(d,UX(80),UY(15));LineTo(d,UX(80),UY(19));
    LineTo(d,UX(83),UY(21));
    SelectObject(d,GetStockObject(NULL_PEN));
    tile(d,147,104,2,121,gold);
    for(y=111;y<225;y+=12) tile(d,150,y,4,2,rich ? red : white);
    /* Cabinet apron with alternating card suits and brass rivets. */
    tile(d,11,230,127,1,brass);tile(d,11,232,127,1,gold);
    for(x=0;x<4;++x) suit(d,22+x*29,234,x,rich?(x&1?gold:red):white);
    /* Painted roses sit clear of the guide rails. */
    rose(d,10,168,red,wine,leaves);
    rose(d,130,168,red,wine,leaves);
    tile(d,5,90,1,132,brass);
    tile(d,7,96,1,124,gold);
    /* A small gilded key on a dark shield between the cards. */
    boxart(d,64,151,20,32,gold,blue);
    SelectObject(d,GetStockObject(WHITE_PEN));
    SelectObject(d,GetStockObject(NULL_BRUSH));
    Ellipse(d,UX(69),UY(156),UX(79)+1,UY(166)+1);
    MoveTo(d,UX(74),UY(166));LineTo(d,UX(74),UY(178));
    MoveTo(d,UX(74),UY(173));LineTo(d,UX(80),UY(173));
    MoveTo(d,UX(74),UY(177));LineTo(d,UX(78),UY(177));
    /* Compact, dark scorecard, with a fine gold frame. No unused backglass. */
    if(side) {
        r.left=px0-2; r.top=py0-2;
        r.right=panelright+2; r.bottom=py0+PANEL_ROWS*cy+2;
        fill(d,&r,gold);
        r.left=px0; r.right=panelright;
        r.top=py0; r.bottom=py0+PANEL_ROWS*cy;
        fill(d,&r,ink);
        catart(d,red,wine,gold,white);
    }
    SelectObject(d,oldbrush);SelectObject(d,oldpen);
    if(blue!=ink) DeleteObject(blue);
    if(red!=white) DeleteObject(red);
    if(gold!=white) DeleteObject(gold);
    if(dress!=white) DeleteObject(dress);
    if(wine!=ink) DeleteObject(wine);
    if(court!=ink) DeleteObject(court);
    if(brass!=white) DeleteObject(brass);
    if(shade!=white) DeleteObject(shade);
    if(leaves!=ink) DeleteObject(leaves);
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

/* Bitmap cache of the static table. If it can't be allocated, the table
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
static int flipw, fliph, flipleft, flipright, fliptop;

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

static void freeboard(void)
{
    freeflips();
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
    board = CreateCompatibleDC(d);
    if (!board) return;
    boardbits = CreateCompatibleBitmap(d, cw, ch);
    if (!boardbits) { DeleteDC(board); board = NULL; return; }
    oldbits = SelectObject(board, boardbits);
    if (!oldbits) {                     /* low memory: draw direct      */
        DeleteDC(board); DeleteObject(boardbits);
        board = NULL; boardbits = NULL;
        return;
    }
    PatBlt(board, 0, 0, cw, ch, BLACKNESS);
    table(board,0);
}

/* ---- XOR-drawn moving parts -------------------------------------------- */
typedef struct {
    int on;
    int bx, by;                     /* ball centre, pixels               */
    int lx, ly, rx, ry;             /* flipper tips, pixels              */
    int py;                         /* plunger tip, pixels               */
    int la, ra;                     /* cached-mask angle indices         */
} DYN;
static DYN shown;                   /* what is on screen now             */

static void current(DYN *p)
{
    p->on = 1;
    p->la=lang;p->ra=rang;
    p->bx = SX(bx); p->by = SY(by);
    if (state == ST_OVER) p->bx = -1000;    /* no ball between games    */
    p->lx=tipleft[lang];p->ly=tipy[lang];
    p->rx=tipright[rang];p->ry=tipy[rang];
    p->py=plungerpos[charge>0 ? charge : 0];
}

static void xball(HDC d, DYN *p)
{
    if (p->bx < 0) return;
    PatBlt(d, p->bx - ballrx, p->by - ballry,
           2 * ballrx + 1, 2 * ballry + 1, DSTINVERT);
}

static void xflip(HDC d, int x0, int y0, int x1, int y1)
{
    MoveTo(d, x0, y0); LineTo(d, x1, y1);
    MoveTo(d, x0, y0 + 1); LineTo(d, x1, y1 + 1);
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
    int i,j,lmax=pivleft,rmin=pivright,ymax=pivy,x0,x1,y0,y1,cell;
    if(flipdc || th<16) return;
    fliptop=pivy;
    for(i=0;i<FLIP_STEPS;++i) {
        if(tipleft[i]>lmax) lmax=tipleft[i];
        if(tipright[i]<rmin) rmin=tipright[i];
        if(tipy[i]<fliptop) fliptop=tipy[i];
        if(tipy[i]>ymax) ymax=tipy[i];
    }
    flipleft=pivleft-1;flipright=rmin-1;--fliptop;
    flipw=lmax-flipleft+2;
    if(pivright-flipright+2>flipw) flipw=pivright-flipright+2;
    fliph=ymax-fliptop+3;
    flipdc=CreateCompatibleDC(d);
    if(!flipdc) return;
    flipbits=CreateBitmap(flipw*2*FLIP_STEPS,fliph,1,1,NULL);
    if(!flipbits) {DeleteDC(flipdc);flipdc=NULL;return;}
    flipold=SelectObject(flipdc,flipbits);
    if(!flipold) {DeleteDC(flipdc);DeleteObject(flipbits);
        flipdc=NULL;flipbits=NULL;return;}
    PatBlt(flipdc,0,0,flipw*2*FLIP_STEPS,fliph,BLACKNESS);
    SelectObject(flipdc,GetStockObject(WHITE_PEN));
    SetROP2(flipdc,R2_NOT);
    for(j=0;j<2;++j) for(i=0;i<FLIP_STEPS;++i) {
        cell=(j*FLIP_STEPS+i)*flipw;
        x0=cell+(j ? pivright-flipright : pivleft-flipleft);
        x1=cell+(j ? tipright[i]-flipright : tipleft[i]-flipleft);
        y0=pivy-fliptop;y1=tipy[i]-fliptop;
        xflip(flipdc,x0,y0,x1,y1);
    }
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
    if(flipdc) {
        int index=left ? p->la : FLIP_STEPS+p->ra;
        int tip=left ? p->ly : p->ry;
        int top=tip<pivy ? tip : pivy;
        int bottom=tip>pivy ? tip+2 : pivy+2;
        maskcolors(d);
        BitBlt(d,left ? flipleft : flipright,top,flipw,bottom-top,
               flipdc,index*flipw,top-fliptop,SRCINVERT);
    } else if(left) xflip(d,pivleft,pivy,p->lx,p->ly);
    else xflip(d,pivright,pivy,p->rx,p->ry);
}

static void changeflips(HDC d,DYN *old,DYN *n,int left,int right)
{
    int top=pivy,bottom=pivy+2,y,h;
    int lp=left ? flippair(old->la,n->la) : 0;
    int rp=right ? flippair(old->ra,n->ra) : 0;
    if(left) {
        if(old->ly<top) top=old->ly;
        if(n->ly<top) top=n->ly;
        if(old->ly+2>bottom) bottom=old->ly+2;
        if(n->ly+2>bottom) bottom=n->ly+2;
    }
    if(right) {
        if(old->ry<top) top=old->ry;
        if(n->ry<top) top=n->ry;
        if(old->ry+2>bottom) bottom=old->ry+2;
        if(n->ry+2>bottom) bottom=n->ry+2;
    }
    y=top-fliptop;h=bottom-top;
    if(deltadc && lp>=0 && rp>=0) {
        maskcolors(d);
        BitBlt(d,flipleft,top,workwidth,h,deltadc,(lp+4*rp)*workwidth,y,SRCINVERT);
        return;
    }
    if(!flipwork) {
        if(left) {xoneflip(d,old,1);xoneflip(d,n,1);}
        if(right) {xoneflip(d,old,0);xoneflip(d,n,0);}
        return;
    }
    PatBlt(flipwork,0,y,workwidth,h,BLACKNESS);
    if(left) {
        BitBlt(flipwork,0,y,flipw,h,flipdc,old->la*flipw,y,SRCINVERT);
        BitBlt(flipwork,0,y,flipw,h,flipdc,n->la*flipw,y,SRCINVERT);
    }
    if(right) {
        int x=flipright-flipleft;
        BitBlt(flipwork,x,y,flipw,h,flipdc,(FLIP_STEPS+old->ra)*flipw,y,SRCINVERT);
        BitBlt(flipwork,x,y,flipw,h,flipdc,(FLIP_STEPS+n->ra)*flipw,y,SRCINVERT);
    }
    maskcolors(d);
    BitBlt(d,flipleft,top,workwidth,h,flipwork,0,y,SRCINVERT);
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

/* Move the parts on screen from 'shown' to the current state. */
static void update(HDC d)
{
    DYN n;
    int penready=0,leftchanged,rightchanged;
    current(&n);
    if (!shown.on) { xbegin(d); xall(d, &n); shown = n; return; }
    if (n.bx != shown.bx || n.by != shown.by) {
        xball(d, &shown); xball(d, &n);
    }
    leftchanged=n.lx!=shown.lx || n.ly!=shown.ly;
    rightchanged=n.rx!=shown.rx || n.ry!=shown.ry;
    if((flipwork || deltadc) && (leftchanged || rightchanged))
        changeflips(d,&shown,&n,leftchanged,rightchanged);
    else {
        if(leftchanged) {
            if(!flipdc) {xbegin(d);penready=1;}
            xoneflip(d,&shown,1);xoneflip(d,&n,1);
        }
        if(rightchanged) {
            if(!flipdc && !penready) {xbegin(d);penready=1;}
            xoneflip(d,&shown,0);xoneflip(d,&n,0);
        }
    }
    if (n.py != shown.py) changeplunger(d,&shown,&n);
    shown = n;
}

/* Redraw changed static parts (lights, targets) under the moving ones. */
static void refresh(HDC d, unsigned ev)
{
    /* Dirty areas end at table y=141; flippers start below y=199 and
       the plunger at y=236. Only the ball can overlap at usable sizes.
       Preserve the general XOR path for degenerate tiny layouts. */
    if(shown.on) {
        if(th<16) {xbegin(d);xall(d,&shown);}
        else xball(d,&shown);
    }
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
    if(shown.on) {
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
static unsigned panelvalid, paneldirty;
static int panelfailed;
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
    unsigned n=0;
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
        SetTextColor(d,style==P_WHITE?RGB(255,255,255):RGB(255,255,0));
        SetBkColor(d,style==P_HEADER?RGB(128,0,0):RGB(0,0,0));
        panelstyle=style;
    }
    if (side) { r.left = px0; r.right = panelright; }
    else { r.left = 0; r.right = cw; }
    r.top = y; r.bottom = y + cy;
    if(ExtTextOut(d, x, y, ETO_OPAQUE, &r, s, n, NULL)) {
        panelvalid |= mask;
        paneldirty |= mask;
    } else {
        panelvalid &= ~mask;
        panelfailed=1;
    }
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

/* Rasterize text into the already allocated board, then transfer only
   changed row runs. This avoids a display-driver flush for each glyph row;
   the direct path remains correct when the board cannot be allocated. */
static void panel_prepare(HDC d)
{
    paneldirty=0; panelfailed=0;
    SelectObject(d,GetStockObject(SYSTEM_FIXED_FONT));
    SetROP2(d,R2_COPYPEN);
    paneldraw(d);
}

/* If memory text is unavailable, paint only failed rows after the copy. */
static void panel_fallback(HDC screen)
{
    if(panelfailed) {
        SelectObject(screen,GetStockObject(SYSTEM_FIXED_FONT));
        SetROP2(screen,R2_COPYPEN);
        paneldraw(screen);
    }
}

static void panel(HDC screen)
{
    HDC d=board ? board : screen;
    int row,end,x=side ? px0 : 0,right=side ? panelright : cw;
    panel_prepare(d);
    if(!board) return;
    for(row=0;row<PANEL_ROWS;row=end) {
        end=row+1;
        if(!(paneldirty & (1U<<row))) continue;
        while(end<PANEL_ROWS && (paneldirty & (1U<<end))) ++end;
        BitBlt(screen,x,py0+row*cy,right-x,(end-row)*cy,
               board,x,py0+row*cy,SRCCOPY);
    }
    panel_fallback(screen);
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

/* ---- window ------------------------------------------------------------ */
static void repaint(HWND w)
{
    HDC d = GetDC(w);
    if (!d) return;
    if (needlayout) {
        SelectObject(d, GetStockObject(SYSTEM_FIXED_FONT));
        layout(d);
        needlayout = 0;
    }
    cache(d);
    cacheflips(d);
    panelvalid=0;
    if (board) {
        /* Include every panel label in the same initial static presentation. */
        panel_prepare(board);
        BitBlt(d, 0, 0, cw, ch, board, 0, 0, SRCCOPY);
        SelectObject(d, GetStockObject(SYSTEM_FIXED_FONT));
        panel_fallback(d);
    } else {
        PatBlt(d, 0, 0, cw, ch, BLACKNESS);
        table(d,1);
        SelectObject(d, GetStockObject(SYSTEM_FIXED_FONT));
        panel(d);
    }
    shown.on = 0;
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
    d = GetDC(w);
    if (!d) { InvalidateRect(w, NULL, FALSE); return; }
    SelectObject(d, GetStockObject(SYSTEM_FIXED_FONT));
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

    switch (m) {
    case WM_CREATE:
        reset();
        soundok=broker_open();
        if(soundok<0)soundok=tandypsg() && OpenSound() > 0;
        if (soundok) psgmute();
        if (!SetTimer(w, 1, 55, NULL)) {
            soundclose();
            return -1L;
        }
        return 0;

    case WM_SIZE:
        cw = LOWORD(lp); ch = HIWORD(lp);
        freeboard();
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
        if (wp == 'A') setflip(1, 1);
        else if (wp == 'L') setflip(0, 1);
        else if (wp == VK_SPACE) setplunger(1);
        else if (wp == 'P' && !(lp & 0x40000000L)) pause(w, !paused);
        else if (wp == 'S' && !(lp & 0x40000000L) && soundok) {
            sound = !sound;
            psgmute();
            pscore = -1;                /* redraw the panel             */
        }
        return 0;

    case WM_KEYUP:
        if (wp == 'A') setflip(1, 0);
        else if (wp == 'L') setflip(0, 0);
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
        ev = tick();
        if (ev & EV_SAVE) say("BALL SAVED", 36);
        if (ev & EV_MULT) {
            static char mm[] = "MULTIPLIER X0";
            mm[12] = (char)('0' + mult);
            say(mm, 36);
        }
        if ((ev & EV_DRAIN) && lastbonus > 0) {
            static char bm[24];
            wsprintf(bm, "BONUS %ld", lastbonus);
            say(bm, 45);
        }
        if (msgt) --msgt;
        sounds(ev);
        d = GetDC(w);
        if (!d) { InvalidateRect(w, NULL, FALSE); return 0; }
        if (ev & (EV_LANE | EV_TARGET)) refresh(d, ev);
        update(d);
        if (score != pscore || ballnum != pball || state != pstate ||
            bonus != pbonus || mult != pmult || (msgt != 0) != pmsg ||
            msgver != pver) {
            SelectObject(d, GetStockObject(SYSTEM_FIXED_FONT));
            SetROP2(d, R2_COPYPEN);
            panel(d);
            pscore = score; pball = ballnum; pstate = state;
            pbonus = bonus; pmult = mult; pmsg = msgt != 0; pver = msgver;
        }
        ReleaseDC(w, d);
        return 0;

    case WM_DESTROY:
        KillTimer(w, 1);
        soundclose();
        freeboard();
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

    if (!prev) {
        wc.style = 0;
        wc.lpfnWndProc = WndProc;
        wc.cbClsExtra = wc.cbWndExtra = 0;
        wc.hInstance = inst;
        wc.hIcon = NULL;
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

