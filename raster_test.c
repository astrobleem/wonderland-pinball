#include <assert.h>
#define RASTER_TEST 1
#include "wonder.c"

static unsigned char a[306*MAXH],b[306*MAXH];
static unsigned char *selected;
static int width,height,fg,solid_calls,glyph_calls;
static unsigned long solid_pixels;

static void present(int x,int y,int ww,int hh)
{
    int row;
    assert(x>=0 && y>=0 && hh<=BAND && x+ww<=width && y+hh<=height);
    for(row=0;row<hh;++row)
        memcpy(selected+(unsigned)(y+row)*width+x,buf+row*ww,ww);
    ++areas;
}
void GrSetGCForeground(GR_GC_ID id,GR_COLOR color)
{
    (void)id;
    for(fg=0;fg<8;++fg)if(color==rgb[fg])return;
    assert(0);
}
void GrSetGCUseBackground(GR_GC_ID id,GR_BOOL use) {(void)id;(void)use;}
void GrFillRect(GR_DRAW_ID id,GR_GC_ID gcid,GR_COORD x,GR_COORD y,GR_SIZE ww,GR_SIZE hh)
{
    int row;
    (void)id;(void)gcid;
    assert(x>=0 && y>=0 && x+ww<=width && y+hh<=height);
    for(row=y;row<y+hh;++row)memset(selected+(unsigned)row*width+x,fg,ww);
    ++solid_calls;solid_pixels+=(unsigned long)ww*hh;
}
void GrText(GR_DRAW_ID id,GR_GC_ID gcid,GR_COORD x,GR_COORD y,void *s,GR_COUNT n,GR_TEXTFLAGS flags)
{
    int i,j,k;
    const unsigned char *chars=s;
    (void)id;(void)gcid;(void)flags;
    /* Stand-in for Nano-X glyphs: the client still uses its real row geometry. */
    ++glyph_calls;
    for(k=0;k<7 && y+k<height;++k)for(i=0;i<n;++i)for(j=0;j<5 && x+6*i+j<width;++j)
        if(chars[i]!=' ' && ((chars[i]>>(j+(k&1)))&1))
            selected[(unsigned)(y+k)*width+x+6*i+j]=(unsigned char)fg;
}
static void clear_counts(void)
{
    solid_calls=glyph_calls=0;areas=pixels_sent=solid_pixels=0;
}
static unsigned long area_of(struct box q)
{
    q=intersection(q,box(0,0,w,h));
    return (unsigned long)max(0,q.r-q.l)*max(0,q.b-q.t);
}
static void compare(struct frame from,struct frame to)
{
    selected=a;redraw(from,to);
    selected=b;paint(box(0,0,w,h),to);
    assert(!memcmp(a,b,(size_t)w*h));
}
static void replay(int ww,int hh,int color)
{
    unsigned i,random=7;
    struct frame old,now;
    unsigned events_seen=0,colors=0;
    width=ww;height=hh;
    layout(ww,hh,color);
    reset();old=snapshot();
    selected=a;paint(box(0,0,w,h),old);
    for(i=0;i<(unsigned)w*h;++i)colors|=1U<<a[i];
    assert(colors==(color?255:3));
    for(i=0;i<2048;++i) {
        random=(random*109U+89U)&32767U;
        if(state==ST_OVER){setplunger(1);setplunger(0);}
        if(state==ST_LANE && (i%60)==2)setplunger(1);
        if((i%60)==19)setplunger(0);
        setflip(1,(random>>3)&1);
        setflip(0,(random>>7)&1);
        events_seen|=tick();
        now=snapshot();compare(old,now);old=now;
    }
    assert((events_seen & (EV_LAUNCH|EV_FLIP|EV_DRAIN|EV_SCORE))==
           (EV_LAUNCH|EV_FLIP|EV_DRAIN|EV_SCORE));
    /* Exercise both stateful boards even when the particular replay misses
       those switches, plus a long ball move and a narrow edge rectangle. */
    now.lan=5;now.tgt=1;now.pln=CHARGE_MAX;
    compare(old,now);old=now;now.lan=7;now.tgt=7;now.la=0;now.ra=0;
    now.x=w-1;now.y=0;now.on=1;compare(old,now);
    printf("PASS %dx%d %s: 2050 dirty frames equal complete redraws; replay events=%04x\n",
           w,h,color?"color":"mono",events_seen);
}
static void partial(int x,int y,int ww,int hh,unsigned long table,unsigned long solid,int glyphs)
{
    GR_EVENT_EXPOSURE e;
    int row;
    selected=a;
    /* Nano-X clears the damaged area to the window background before exposure. */
    for(row=max(0,y);row<min(height,y+hh);++row)
        if(max(0,x)<min(width,x+ww))
            memset(a+(unsigned)row*width+max(0,x),C_BLACK,min(width,x+ww)-max(0,x));
    memset(&e,0,sizeof e);e.x=x;e.y=y;e.width=ww;e.height=hh;
    clear_counts();expose(&e);
    if(pixels_sent!=table || solid_pixels!=solid || glyph_calls!=glyphs)
        fprintf(stderr,"partial %d %d %d %d: table %lu/%lu solid %lu/%lu glyphs %d/%d\n", x,y,ww,hh,pixels_sent,table,solid_pixels,solid,glyph_calls,glyphs);
    assert(pixels_sent==table && solid_pixels==solid && glyph_calls==glyphs);
    assert(!memcmp(a,b,(size_t)width*height));
}
static void window_damage(int separate)
{
    struct frame f,moved;
    cw=width=separate?306:160;ch=height=196;side=separate;
    x0=separate?1:25;y0=separate?2:29;px=separate?158:2;py=2;
    layout(separate?153:110,separate?192:164,1);
    paused=notice_ticks=panel_valid=0;
    reset();f=snapshot();
    selected=a;memset(a,0,(size_t)width*height);repair(box(0,0,cw,ch));
    memcpy(b,a,(size_t)width*height);
    clear_counts();redraw(f,f);panel(NULL);set_paused(0);
    assert(!areas && !pixels_sent && !solid_calls && !glyph_calls);
    partial(x0+10,y0+18,7,5,35,0,0);
    partial(x0-3,y0-2,7,5,12,separate?0:14,separate?0:1);
    partial(px+1,py+2,8,6,0,48,1);
    if(separate){
        partial(px-3,22,4,5,0,15,1);
        partial(px+1,py+14*8+2,8,4,0,32,1);
        partial(cw-3,ch-3,4,4,0,9,0);
    } else {
        partial(x0+2,y0-1,7,3,14,7,1);
    }
    partial(-32768,0,32767,7,0,0,0);
    partial(cw-1,ch-1,32767,32767,0,separate?1:0,0);
    clear_counts();set_paused(1);
    assert(!areas && !pixels_sent && solid_calls==1 && glyph_calls==1);
    clear_counts();set_paused(1);
    assert(!areas && !pixels_sent && !solid_calls && !glyph_calls);
    clear_counts();set_paused(0);
    assert(!areas && !pixels_sent && solid_calls==1 && glyph_calls==1);

    f.on=1;f.x=6;f.y=6;
    selected=a;paint(box(0,0,w,h),f);
    moved=f;moved.x=w-1;moved.y=h-1;
    clear_counts();redraw(f,moved);
    assert(pixels_sent==area_of(ballbox(f))+area_of(ballbox(moved)));
    selected=b;paint(box(0,0,w,h),moved);
    assert(!memcmp(a,b,(size_t)width*height));
    f=moved;moved.x--;
    selected=a;clear_counts();redraw(f,moved);
    assert(pixels_sent==area_of(span(ballbox(f),ballbox(moved))));
    selected=b;paint(box(0,0,w,h),moved);
    assert(!memcmp(a,b,(size_t)width*height));
    printf("PASS %s: zero idle/repeated pause draws, bounded motion and exposure match full paint\n",
           separate?"sidebar":"compact");
}
int main(void)
{
    replay(153,192,1);
    replay(160,240,1);
    replay(49,126,0);
    replay(160,244,0);
    window_damage(1);
    window_damage(0);
    return 0;
}
