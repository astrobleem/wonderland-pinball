/* Wonderland artwork from the enhanced Window 3.0 table, drawn once.
 * The original low-color fallback keeps the checker court outlined. */

static void tile(int x, int y, int w, int h, int brush)
{

    int l = UX(x), t = UY(y), r = UX(x+w), b = UY(y+h);
    rect(l,t,r>l?r:l+1,b>t?b:t+1,brush);
}

/* Small original pixel portraits. Palette keys: hair/crown, skin,
   dress, white apron/collar. Runs become rectangles at cache time. */
static const char *alice[] = {
    "...HHHHHH...",
    "..HHHHHHHH..",
    "..HHSSSSHH..",
    "..HSSSSSSH..",
    "..HSKSSKSH..",
    "..HSSSSSSH..",
    "..HHSSSSHH..",
    "..HHHSSHHH..",
    ".HHHHWWHHHH.",
    "...DDWWDD...",
    "..DDDWWDDD..",
    ".DDDDWWDDDD.",
    ".DDDWWWWDDD.",
    "DDDDWWWWDDDD",
    "DDDDWWWWDDDD",
    "DDDDWWWWDDDD"
};
static const char *queen[] = {
    "..H..H..H...",
    "..HHHHHHH...",
    "...HHHHH....",
    "..HSSSSSH...",
    "..HSSSSSH...",
    "..HSKSKSH...",
    "..HSSSSSH...",
    "...SSDSS....",
    "...SSSSS....",
    "..WWSSSWW...",
    ".WWWWWWWWW..",
    "..DDDWDDD...",
    ".DDDDWDDDD..",
    "DDDDWWWDDDDD",
    "DDDWWDWWDDDD",
    "DDWWDDDWWDDD"
};

static void portrait(int x, int y, const char **rows,
                     int hair, int skin, int dress)
{
    int row, col, end;
    int b;
    for (row = 0; row < 16; ++row) {
        for (col = 0; col < 12; col = end) {
            char key = rows[row][col];
            end = col + 1;
            while (end < 12 && rows[row][end] == key) ++end;
            if (key == '.') continue;
            b = key == 'H' ? hair : key == 'S' ? skin :
                key == 'D' ? dress : key == 'K' ?
                C_BLACK : C_WHITE;
            tile(x + col * 2, y + row * 2, (end-col)*2, 2, b);
        }
    }
}

static void heart(int x, int y, int b)
{
    tile(x-3, y-2, 2, 2, b); tile(x+1, y-2, 2, 2, b);
    tile(x-4, y, 8, 2, b); tile(x-3, y+2, 6, 2, b);
    tile(x-2, y+4, 4, 2, b); tile(x-1, y+6, 2, 2, b);
}

/* Solid cabinet shapes and engraved borders, not physics obstacles. */
static void boxart(int x, int y, int w, int h,
                   int edge, int inside)
{
    tile(x, y, w, h, edge);
    tile(x+2, y+2, w-4, h-4, inside);
}

static void wonderland(void)
{
    static const int depth[] = {27, 36, 49, 68, 94, 129, 173, 224};
    static const int width[] = {26, 36, 48, 59, 65, 65, 65, 65};
    int blue, red, gold, dress, wine, court, ink, white;
    struct pt p[16];

    int row, col, y0, y1, w0, w1, x, y, i;
    white = C_WHITE;
    ink = C_BLACK;
    blue = rich ? C_BLUE : ink;
    red = rich ? C_RED : white;
    gold = rich ? C_GOLD : white;
    dress = rich ? C_CYAN : white;
    wine = rich ? C_WINE : ink;
    court = rich ? C_COURT : ink;
    contour = NONE;
    fill = wine;
    /* The arch and lower apron make the cabinet a solid object. */
    for (i=0;i<12;++i) {p[i].x=UX(segs[i].ax);p[i].y=UY(segs[i].ay);}
    p[12].x=UX(156);p[12].y=UY(80);
    p[13].x=UX(156);p[13].y=UY(244);
    p[14].x=UX(4);p[14].y=UY(244);
    polygon(p,15);
    fill = blue;
    for(i=0;i<13;++i) {
        p[i].x += p[i].x < UX(80) ? 2 : -2;
        p[i].y += 2;
    }
    p[13].x=UX(140);p[13].y=UY(226);
    p[14].x=UX(8);p[14].y=UY(226);
    polygon(p,15);
    /* Full-height checker court: a shallow horizon opens toward the player. */

    contour = rich ? C_COURT : C_WHITE;
    fill = rich ? court : NONE;
    for(row=0;row<7;++row) {
        y0=depth[row];y1=depth[row+1];w0=width[row];w1=width[row+1];
        for(col=0;col<6;++col) {
            if((row+col)&1) continue;
            p[0].x=UX(74-w0+col*w0/3);p[0].y=UY(y0);
            p[1].x=UX(74-w0+(col+1)*w0/3);p[1].y=UY(y0);
            p[2].x=UX(74-w1+(col+1)*w1/3);p[2].y=UY(y1);
            p[3].x=UX(74-w1+col*w1/3);p[3].y=UY(y1);
            polygon(p,4);
        }
    }
    contour = NONE;
    /* The way out is down the rabbit hole, under white flippers. */
    fill = gold;
    ellipse(UX(31),UY(191),UX(118),UY(238));
    fill = wine;
    ellipse(UX(32),UY(192),UX(117),UY(237));
    fill = ink;
    ellipse(UX(35),UY(195),UX(114),UY(235));
    tile(8,226,132,18,wine);
    tile(145,226,11,18,ink);
    /* Slingshot rubbers over solid bodies. */
    fill = red;
    for(i=0;i<2;++i) {
        p[0].x=UX(i?126:22);p[0].y=UY(150);
        p[1].x=UX(i?112:36);p[1].y=UY(186);
        p[2].x=UX(i?126:22);p[2].y=UY(174);
        polygon(p,3);
    }
    /* Recessed lamp sockets and target cabinet preserve the black erase
       strips used by the incremental lamps/targets drawing functions. */
    boxart(130,97,15,46,gold,ink);
    for(x=0;x<3;++x) boxart(lanex[x]-5,41,10,8,gold,ink);
    /* Royal playing-card portraits, with corner pips and double frames. */
    boxart(19,104,36,49,gold,wine);
    boxart(94,104,34,49,dress,blue);
    portrait(25,114,queen,gold,white,red);
    portrait(99,114,alice,gold,white,dress);
    heart(25,108,red);heart(122,139,red);
    /* Porcelain bumper caps on red pedestals. */
    for(x=0;x<3;++x) {
        fill = wine;
        ellipse(UX(bumpx[x]-10),UY(bumpy[x]-8),UX(bumpx[x]+11),UY(bumpy[x]+12));
        fill = gold;
        ellipse(UX(bumpx[x]-9),UY(bumpy[x]-9),UX(bumpx[x]+10),UY(bumpy[x]+10));
        fill = white;
        ellipse(UX(bumpx[x]-7),UY(bumpy[x]-7),UX(bumpx[x]+8),UY(bumpy[x]+8));
        heart(bumpx[x],bumpy[x]-2,rich ? red : ink);
    }
    /* Jewel arch, brass shooter guide, and royal apron. */
    for(x=42;x<=118;x+=19) {
        tile(x,17,2,2,gold);tile(x-1,19,4,2,gold);tile(x,21,2,2,gold);
    }
    tile(147,104,2,121,gold);
    for(y=111;y<225;y+=12) tile(150,y,4,2,rich ? red : white);
    tile(11,231,127,2,gold);
    for(x=23;x<132;x+=24) heart(x,235,rich ? red : white);
    /* A small gilded key on a dark shield between the cards. */
    boxart(64,151,20,32,gold,blue);
    contour = C_WHITE;
    fill = NONE;
    ellipse(UX(69),UY(156),UX(79)+1,UY(166)+1);
    move_to(UX(74),UY(166));line_to(UX(74),UY(178));
    move_to(UX(74),UY(173));line_to(UX(80),UY(173));
    move_to(UX(74),UY(177));line_to(UX(78),UY(177));

}

static void draw_static(void)
{
    int i, thick = UX(4)-UX(0);

    wonderland();
    if(thick<3) thick=3;
    contour = C_BLACK; stroke = thick;

    for(i=0;i<NSEGS;++i) {
        const TSEG *s=&segs[i];
        if(s->kind==K_TARGET || s->ax==134 || s->bx==134 ||
           (s->ay==236 && s->by==236)) continue;
        move_to(UX(s->ax),UY(s->ay));line_to(UX(s->bx),UY(s->by));
    }
    stroke = 1;
    contour = C_WHITE;
    fill = NONE;
    for (i = 0; i < NSEGS; ++i) {
        const TSEG *s = &segs[i];
        if (s->kind == K_TARGET) continue;
        if (s->ay == 236 && s->by == 236) continue;   /* plunger: dynamic */
        segment(UX(s->ax), UY(s->ay), UX(s->bx), UY(s->by), C_WHITE);
    }
    for (i = 0; i < 3; ++i) {
        ellipse(UX(bumpx[i] - BUMP_R), UY(bumpy[i] - BUMP_R),
                UX(bumpx[i] + BUMP_R) + 1, UY(bumpy[i] + BUMP_R) + 1);

    }

}

