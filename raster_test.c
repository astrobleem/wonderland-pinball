#include <assert.h>
#define RASTER_TEST 1
#include "wonder.c"

static unsigned char a[MAXW*MAXH],b[MAXW*MAXH];
static unsigned char *selected;
static void present(int x,int y,int width,int height)
{
    int row;
    assert(x>=0 && y>=0 && height<=BAND && x+width<=w && y+height<=h);
    for(row=0;row<height;++row)
        memcpy(selected+(unsigned)(y+row)*w+x,buf+row*width,width);
    ++areas;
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
int main(void)
{
    replay(153,192,1);
    replay(160,240,1);
    replay(49,126,0);
    replay(160,244,0);
    return 0;
}
