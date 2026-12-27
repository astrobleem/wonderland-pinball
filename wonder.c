/* Native ELKS/Nano-X adaptation of the enhanced Wonderland Royal Pinball. */
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include "nano-X.h"
#include "physics.h"
#ifndef RASTER_TEST
#include <signal.h>
#include <stdlib.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/utsname.h>
#include "windows/SFXPLAY.H"
static FXPlayer sfxplayer;
static volatile unsigned char stop_sound;
static int sfx_available, sound_enabled;
static unsigned long sfx_clock;
static void on_sound_signal(int sig) {(void)sig;stop_sound=1;}
/* This is an explicit, real-mode Tandy-only user-space sound path.
 * No writes on other hardware or in protected mode. */
static int real_mode_sound(void)
{
    unsigned int flags;
    asm volatile ("pushf; popw %0" : "=a" (flags));
    if ((flags&0xf000U)==0xf000U)return 1;
    asm volatile (".byte 0x0f,0x01,0xe0" : "=a" (flags));
    return !(flags&1);
}
static int tandy_sound_machine(void)
{
    struct utsname os;
    const unsigned char __far *rom=(const unsigned char __far *)0xf0000000UL;
    if(uname(&os)||strcmp(os.machine,"ibmpc i8086")||!real_mode_sound())return 0;
    return rom[0xc000U]==0x21&&rom[0xfffeU]==0xff;
}
static void psgwrite(unsigned char v)
{
    /* Each write is paced for the TI PSG on slow real-mode hardware. */
    asm volatile ("outb %0,$0xc0; nop; nop; nop; nop; nop; nop;"
                  "nop; nop; nop; nop; nop; nop" :: "a"(v));
}
static void sfx_mute(void)
{
    if(sfx_available)fx_mute(&sfxplayer,psgwrite);
}
#endif

#define MAXW 160
#define MAXH 244
#define BAND 8
#define STEP_MS 55UL
#define NONE (-1)
enum { C_BLACK, C_WHITE, C_BLUE, C_RED, C_GOLD, C_CYAN, C_WINE, C_COURT };
static const GR_COLOR rgb[] = {
    GR_RGB(0,0,0), GR_RGB(255,255,255), GR_RGB(0,0,128), GR_RGB(255,0,0),
    GR_RGB(255,255,0), GR_RGB(0,255,255), GR_RGB(128,0,0), GR_RGB(128,0,128)
};
struct pt { int x,y; };
struct box { int l,t,r,b; };           /* right and bottom excluded */
struct frame { int x,y,la,ra,pln,lan,tgt,on; };
static int w,h,rich,paused;
static unsigned sxq[TABLE_W+1], syq[TABLE_H+1];
/* Left flipper outlines, as thick as the physics; the right one mirrors x. */
#define BLADE_PTS 6
static struct pt blade[FLIP_STEPS][BLADE_PTS];
static int mirror;
static struct box clip;
static unsigned char plate[(MAXW/2)*MAXH];  /* 19.1 KiB worst case, four bits/px */
static unsigned char buf[MAXW*BAND];
static int in_plate, stride, contour, fill, stroke=1, cursorx,cursory;
static GR_WINDOW_ID win;
static GR_GC_ID gc;
static unsigned long areas, pixels_sent;
static int x0,y0;
static unsigned bandpitch;
static int min(int a,int b) {return a<b?a:b;}
static int max(int a,int b) {return a>b?a:b;}
#define UX(q) ((int)sxq[(q)])
#define UY(q) ((int)syq[(q)])

static struct box box(int l,int t,int r,int b)
{
    struct box q;
    q.l=l;q.t=t;q.r=r;q.b=b;return q;
}
static int overlaps(struct box a, struct box b)
{
    return a.l<b.r && a.r>b.l && a.t<b.b && a.b>b.t;
}
static struct box intersection(struct box a, struct box b)
{
    return box(max(a.l,b.l),max(a.t,b.t),min(a.r,b.r),min(a.b,b.b));
}
static struct box span(struct box a, struct box b)
{
    return box(min(a.l,b.l),min(a.t,b.t),max(a.r,b.r),max(a.b,b.b));
}
static void dot(int x,int y,int c)
{
    unsigned p;
    if(x<clip.l||x>=clip.r||y<clip.t||y>=clip.b) return;
    if(in_plate) {
        p=(unsigned)y*(unsigned)stride+((unsigned)x>>1);
        if(x&1) plate[p]=(plate[p]&15)|(c<<4);
        else plate[p]=(plate[p]&240)|c;
    } else buf[(y-clip.t)*bandpitch+x-clip.l]=(unsigned char)c;
}
static void rect(int l,int t,int r,int b,int c)
{
    int x,y;
    if(c==NONE) return;
    l=max(l,clip.l);r=min(r,clip.r);t=max(t,clip.t);b=min(b,clip.b);
    for(y=t;y<b;++y)for(x=l;x<r;++x)dot(x,y,c);
}
static void segment(int x,int y,int xx,int yy,int c)
{
    int dx=xx>x?xx-x:x-xx, dy=yy>y?y-yy:yy-y;
    int ds=x<xx?1:-1, dt=y<yy?1:-1, err=dx+dy, e;
    if(c==NONE || !overlaps(clip,box(min(x,xx)-stroke/2,min(y,yy)-stroke/2,
        max(x,xx)+stroke,max(y,yy)+stroke))) return;
    for(;;){
        if(stroke==1) dot(x,y,c);
        else rect(x-stroke/2,y-stroke/2,x-stroke/2+stroke,y-stroke/2+stroke,c);
        if(x==xx && y==yy) return;
        e=2*err;
        if(e>=dy){err+=dy;x+=ds;}
        if(e<=dx){err+=dx;y+=dt;}
    }
}
static void move_to(int x,int y) {cursorx=x;cursory=y;}
static void line_to(int x,int y)
{
    segment(cursorx,cursory,x,y,contour);move_to(x,y);
}
static void polygon(const struct pt *p,int n)
{
    int x[16],i,j,k,count,z,y,top,bottom;
    top=bottom=p[0].y;
    for(i=1;i<n;++i){top=min(top,p[i].y);bottom=max(bottom,p[i].y);}
    if(fill!=NONE)for(y=top;y<bottom;++y){
        count=0;
        for(i=0,j=n-1;i<n;j=i++){
            if((p[i].y>y)==(p[j].y>y)) continue;
            z=p[j].x+(int)((long)(y-p[j].y)*(p[i].x-p[j].x)/(p[i].y-p[j].y));
            for(k=count;k>0 && x[k-1]>z;--k)x[k]=x[k-1];
            x[k]=z;++count;
        }
        for(i=0;i+1<count;i+=2)rect(x[i],y,x[i+1]+1,y+1,fill);
    }
    if(contour!=NONE)for(i=0,j=n-1;i<n;j=i++)segment(p[j].x,p[j].y,p[i].x,p[i].y,contour);
}
static void ellipse(int l,int t,int r,int b)
{
    int x,y,dx,dy,lo,hi;
    long ww=(long)(r-l-1)*(r-l-1), hh=(long)(b-t-1)*(b-t-1);
    for(y=t;y<b;++y){
        dy=2*y-t-b+1;lo=r;hi=l-1;
        for(x=l;x<r;++x) {
            dx=2*x-l-r+1;
            if((long)dx*dx*hh+(long)dy*dy*ww<=ww*hh){lo=min(lo,x);hi=x;}
        }
        if(lo>hi){lo=hi=(l+r-1)/2;}
        if(fill!=NONE)rect(lo,y,hi+1,y+1,fill);
        if(contour!=NONE){
            if(y==t || y==b-1)rect(lo,y,hi+1,y+1,contour);
            else {dot(lo,y,contour);dot(hi,y,contour);}
        }
    }
}
#include "art.h"

static int scaled(int q,const unsigned *axis,int maxq)
{
    int i,f;
    if(q<=0)return 0;
    i=q/Q;if(i>=maxq)return axis[maxq];
    f=q-i*Q;
    return axis[i]+((axis[i+1]-axis[i])*f+Q/2)/Q;
}
static void layout(int width,int height,int color)
{
    int i;
    w=width;h=height;rich=color;
    stride=(w+1)/2;
    for(i=0;i<=TABLE_W;++i)sxq[i]=(unsigned)((long)i*(w-1)/TABLE_W);
    for(i=0;i<=TABLE_H;++i)syq[i]=(unsigned)((long)i*(h-1)/TABLE_H);
    for(i=0;i<FLIP_STEPS;++i) {
        /* Half-thickness 2.5 units at the pivot, 1.5 at the tip; the blade
           is 22 long, so 160*v/1408 is v*5/44. */
        int dx=flipdx[i],dy=flipdy[i],j;
        int hx=(int)((long)dx*5/44),hy=(int)((long)dy*5/44);
        int tx=(int)((long)dx*3/44),ty=(int)((long)dy*3/44);
        struct pt *b=blade[i];
        b[0].x=-hy;b[0].y=hx;       b[1].x=dx-ty;b[1].y=dy+tx;
        b[2].x=dx+tx;b[2].y=dy+ty;  b[3].x=dx+ty;b[3].y=dy-tx;
        b[4].x=hy;b[4].y=-hx;       b[5].x=-hx;b[5].y=-hy;
        for(j=0;j<BLADE_PTS;++j) {
            b[j].x=scaled(LPIV_X*Q+b[j].x,sxq,TABLE_W);
            b[j].y=scaled(PIV_Y*Q+b[j].y,syq,TABLE_H);
        }
    }
    mirror=UX(LPIV_X)+UX(RPIV_X);
    memset(plate,0,(size_t)stride*h);
    clip=box(0,0,w,h);in_plate=1;
    draw_static();
    in_plate=0;
}
static struct frame snapshot(void)
{
    struct frame f;
    f.x=scaled(bx,sxq,TABLE_W);f.y=scaled(by,syq,TABLE_H);
    f.la=lang;f.ra=rang;f.pln=max(0,charge);
    f.lan=lanes;f.tgt=targets;f.on=state!=ST_OVER;
    return f;
}
static struct box ballbox(struct frame f)
{
    int r=max(1,UX(BALL_R)),s=max(1,UY(BALL_R));
    return box(f.x-r,f.y-s,f.x+r+1,f.y+s+1);
}
static struct box flipbox(int left)
{
    return box(UX(left?LPIV_X-3:RPIV_X-25)-1,UY(PIV_Y-13)-1,
        UX(left?LPIV_X+25:RPIV_X+3)+2,UY(PIV_Y+13)+2);
}
static struct box lampbox(void) {return box(UX(52),UY(43),UX(107)+1,UY(47)+1);}
static struct box bankbox(void) {return box(UX(134)-1,UY(104),UX(134)+1,UY(133)+1);}
static struct box plungbox(void) {return box(UX(145),UY(235),UX(155)+1,h);}
static void flipperblade(int a,int left)
{
    struct pt p[BLADE_PTS];
    int i;
    for(i=0;i<BLADE_PTS;++i) {
        p[i]=blade[a][i];
        if(!left)p[i].x=mirror-p[i].x;
    }
    fill=C_WHITE;contour=C_WHITE;
    polygon(p,BLADE_PTS);
}
static void overlay(struct frame f)
{
    int i,l,r,t,b,x,y;
    struct box q;
    if(overlaps(clip,lampbox()))for(i=0;i<3;++i){
        l=UX(lanex[i]-3);r=UX(lanex[i]+3)+1;t=UY(43);b=UY(47)+1;
        if(f.lan&(1<<i))rect(l,t,r,b,rich?C_GOLD:C_WHITE);
        else {
            rect(l,t,r,t+1,C_WHITE);rect(l,b-1,r,b,C_WHITE);
            rect(l,t,l+1,b,C_WHITE);rect(r-1,t,r,b,C_WHITE);
        }
    }
    if(overlaps(clip,bankbox()))for(i=0;i<3;++i)if(!(f.tgt&(1<<i))){
        x=UX(134);rect(x-1,UY(104+10*i),x+1,UY(113+10*i)+1,rich?C_RED:C_WHITE);
    }
    if(overlaps(clip,plungbox())){
        y=UY(236)+(UY(242)-UY(236))*f.pln/CHARGE_MAX;
        x=UX(150);segment(x,y,x,UY(244),rich?C_GOLD:C_WHITE);
        rect(UX(146),y,UX(155)+1,y+2,C_WHITE);
    }
    if(overlaps(clip,flipbox(1)))flipperblade(f.la,1);
    if(overlaps(clip,flipbox(0)))flipperblade(f.ra,0);
    q=ballbox(f);
    if(f.on && overlaps(clip,q)) {
        rect(q.l,q.t+1,q.r,q.b-1,C_WHITE);
        rect(q.l+1,q.t,q.r-1,q.b,C_WHITE);
        dot(f.x,f.y,rich?C_GOLD:C_WHITE);
    }
}
/* Tiny Nano-X has no GrArea. Render one monochrome mask per used color,
 * with a single opaque pass followed by transparent color passes. */
#ifdef RASTER_TEST
static void present(int x,int y,int width,int height);
#else
static void present(int x,int y,int width,int height)
{
    static GR_BITMAP bits[((MAXW+15)/16)*BAND];
    unsigned colors=0;
    int i,j,c,words=(width+15)/16,first=-1,bg=-1;
    for(i=0;i<width*height;++i)colors|=1U<<buf[i];
    for(c=0;c<8;++c)if(colors&(1U<<c)){
        if(bg<0)bg=c;
        else if(first<0)first=c;
    }
    if(first<0){
        GrSetGCForeground(gc,rgb[bg]);GrFillRect(win,gc,x,y,width,height);
        ++areas;return;
    }
    GrSetGCBackground(gc,rgb[bg]);
    GrSetGCUseBackground(gc,GR_TRUE);
    for(c=first;c<8;++c)if(colors&(1U<<c)){
        memset(bits,0,(size_t)words*height*sizeof *bits);
        for(j=0;j<height;++j)for(i=0;i<width;++i)if(buf[j*width+i]==c)
            bits[j*words+(i>>4)]|=(GR_BITMAP)(0x8000U>>(i&15));
        GrSetGCForeground(gc,rgb[c]);
        GrBitmap(win,gc,x,y,width,height,bits);
        ++areas;
        if(c==first)GrSetGCUseBackground(gc,GR_FALSE);
    }
    GrSetGCUseBackground(gc,GR_TRUE);
}
#endif
static void paint(struct box q,struct frame f)
{
    int x,y,bot;
    unsigned char byte;
    const unsigned char *row;
    unsigned char *dst;
    q.l=max(0,q.l);q.t=max(0,q.t);q.r=min(w,q.r);q.b=min(h,q.b);
    if(q.l>=q.r||q.t>=q.b)return;
    bandpitch=q.r-q.l;
    for(bot=q.t;bot<q.b;bot=clip.b) {
        clip=box(q.l,bot,q.r,min(bot+BAND,q.b));dst=buf;
        for(y=clip.t;y<clip.b;++y){
            row=plate+(unsigned)y*stride;
            for(x=clip.l;x<clip.r;++x){
                byte=row[(unsigned)x>>1];
                *dst++=x&1?byte>>4:byte&15;
            }
        }
        overlay(f);
        present(x0+clip.l,y0+clip.t,bandpitch,clip.b-clip.t);
        pixels_sent+=(unsigned long)bandpitch*(clip.b-clip.t);
    }
}
static void redraw(struct frame old,struct frame now)
{
    if(old.x!=now.x||old.y!=now.y||old.on!=now.on) {
        /* A new game/drain jumps far. Two little rectangles beat a big union. */
        struct box a=ballbox(old),b=ballbox(now);
        if(old.on && now.on && overlaps(a,b))paint(span(a,b),now);
        else {if(old.on)paint(a,now);if(now.on)paint(b,now);}
    }
    if(old.la!=now.la)paint(flipbox(1),now);
    if(old.ra!=now.ra)paint(flipbox(0),now);
    if(old.pln!=now.pln)paint(plungbox(),now);
    if(old.lan!=now.lan)paint(lampbox(),now);
    if(old.tgt!=now.tgt)paint(bankbox(),now);
}

static int cw,ch,px,py,side,notice_ticks;
static char notice[28], panel_old[7][36];
static unsigned panel_valid;
static void fill_box(struct box q,int c)
{
    if(q.l>=q.r || q.t>=q.b)return;
    GrSetGCForeground(gc,rgb[c]);
    GrFillRect(win,gc,q.l,q.t,q.r-q.l,q.b-q.t);
}
static struct box row_box(int row)
{
    int top=py+14*row;
    return box(px,top,cw-(side?2:0),min(top+14,side?ch-2:y0));
}
static void row_label(int row,const char *s,int c)
{
    if(!*s)return;
    GrSetGCForeground(gc,rgb[c]);
    GrSetGCUseBackground(gc,GR_FALSE);
    GrText(win,gc,px,py+14*row,(void *)s,(int)strlen(s),GR_TFASCII|GR_TFTOP);
    GrSetGCUseBackground(gc,GR_TRUE);
}
static void text_row(int row,char *s,int title,const struct box *damage)
{
    unsigned marker=1U<<row;
    struct box bounds=row_box(row);
    if(damage) {
        if(!overlaps(bounds,*damage))return;
        bounds=intersection(bounds,*damage);
    } else if((panel_valid&marker) && !strcmp(panel_old[row],s))return;
    strcpy(panel_old[row],s);panel_valid|=marker;
    fill_box(bounds,side&&rich?C_BLUE:C_BLACK);
    /* Tiny Nano-X has no client GC clipping; an exposed text row redraws
     * its transparent glyphs, but never clears the rest of the row. */
    row_label(row,s,title&&rich?C_GOLD:C_WHITE);
}
static void panel(const struct box *damage)
{
    char s[36],*m=notice;
    if(paused)m="PAUSED - P";
    else if(!notice_ticks)m=state==ST_OVER?"SPACE: NEW GAME":state==ST_LANE?"SPACE: PLUNGER":"";
    if(side) {
        text_row(0,"WONDERLAND",1,damage);text_row(1,"ROYAL PINBALL",1,damage);
        sprintf(s,"SCORE %ld",score);text_row(2,s,0,damage);
        if(state==ST_OVER)strcpy(s,"GAME OVER");
        else sprintf(s,"BALL %d OF %d",ballnum,BALLS_PER_GAME);
        text_row(3,s,0,damage);
        sprintf(s,"HIGH %ld",best);text_row(4,s,0,damage);
        sprintf(s,"BONUS %d  X%d",bonus,mult);text_row(5,s,0,damage);
        text_row(6,m,0,damage);
    } else {
        sprintf(s,"%ld  B%d  X%d",score,ballnum,mult);
        text_row(0,s,0,damage);text_row(1,m,0,damage);
    }
}
static void repair(struct box damage)
{
    int edge=rich?C_GOLD:C_WHITE;
    struct box q=intersection(damage,box(x0,y0,x0+w,y0+h));
    paint(box(q.l-x0,q.t-y0,q.r-x0,q.b-y0),snapshot());
    if(side && overlaps(damage,box(px-2,0,cw,ch))) {
        fill_box(intersection(damage,box(px-2,0,cw,2)),edge);
        fill_box(intersection(damage,box(px-2,ch-2,cw,ch)),edge);
        fill_box(intersection(damage,box(px-2,2,px,ch-2)),edge);
        fill_box(intersection(damage,box(cw-2,2,cw,ch-2)),edge);
        /* The seven changing rows supply their own clipped backdrop. */
        fill_box(intersection(damage,box(px,py+14*7,cw-2,ch-2)),rich?C_BLUE:C_BLACK);
        if(overlaps(damage,row_box(8)))row_label(8,"A / L: FLIP",C_WHITE);
        if(overlaps(damage,row_box(9)))row_label(9,"P: PAUSE   Q: QUIT",C_WHITE);
    }
    if(overlaps(damage,box(px,py,cw,side?py+14*7:y0)))panel(&damage);
}
static void expose(const GR_EVENT_EXPOSURE *e)
{
    long r=(long)e->x+e->width,b=(long)e->y+e->height;
    if(e->width<=0 || e->height<=0 || r<=0 || b<=0 || e->x>=cw || e->y>=ch)return;
    repair(box(max(0,e->x),max(0,e->y),r>cw?cw:(int)r,b>ch?ch:(int)b));
}
static void set_paused(int next)
{
    struct frame old;
    if(paused==next)return;
    old=snapshot();paused=next;
    if(paused){setflip(0,0);setflip(1,0);cancelplunger();}
#ifndef RASTER_TEST
    if(paused)sfx_mute();
#endif

    redraw(old,snapshot());panel(NULL);
}
#ifndef RASTER_TEST
static unsigned long clock_ms(void)
{
    struct timeval tv;
    gettimeofday(&tv,NULL);
    return (unsigned long)tv.tv_sec*1000UL+(unsigned long)(tv.tv_usec/1000L);
}
/* The best score lives in $HOME/.wonder as plain digits. A new one is
 * written over the old text without truncating it first: scores only grow, and
 * those few bytes stay in the block the file already has, so a full or
 * read-only disk cannot cost the old one. (ELKS rename() will not replace an
 * existing file, which rules out the usual temporary-file dance.) */
static int unsaved;                     /* 1: to be written, 2: due now */
static char scorefile[64];
static int scorepath(void)
{
    char *home=getenv("HOME");
    if(!home||strlen(home)>sizeof scorefile-9)return 0;
    if(!strcmp(home,"/"))home="";
    sprintf(scorefile,"%s/.wonder",home);
    return 1;
}
/* 0 only if there is a score file that cannot be read. */
static int readhigh(long *v)
{
    char s[12];
    int fd,i,n;
    *v=0;
    fd=open(scorefile,O_RDONLY);
    if(fd<0)return errno==ENOENT;
    n=read(fd,s,sizeof s);close(fd);
    if(n<0)return 0;
    for(i=0;i<n&&i<8&&s[i]>='0'&&s[i]<='9';++i)*v=*v*10+(s[i]-'0');
    if(*v>99999990L)*v=99999990L;
    return 1;
}
static int writehigh(void)
{
    char s[16];
    long old;
    int fd,n,ok;
    if(!scorepath()||!readhigh(&old))return 0;
    if(old>=best){best=old;return 1;}
    n=sprintf(s,"%ld\n",best);
    fd=open(scorefile,O_WRONLY|O_CREAT,0644);
    if(fd<0)return 0;
    ok=write(fd,s,n)==n;
    if(close(fd)<0)ok=0;
    sync();                             /* these machines just get switched off */
    return ok;
}
static void loadhigh(void)
{
    if(scorepath()&&!readhigh(&best)){strcpy(notice,"HIGH NOT READ");notice_ticks=90;}
}
static void savehigh(void)
{
    if(!unsaved)return;
    unsaved=!writehigh();
    if(unsaved){strcpy(notice,"NOT SAVED");notice_ticks=90;}
}
static void advance(void)
{
    long high=best;
    struct frame old=snapshot();
    unsigned ev=tick();
    if(sound_enabled&&fx_events(&sfxplayer,ev,state,vx>80||vx<-80||vy>80||vy<-80,psgwrite))sfx_clock=clock_ms();
    redraw(old,snapshot());
    if(notice_ticks)--notice_ticks;
    if(ev&EV_SAVE){strcpy(notice,"BALL SAVED");notice_ticks=36;}
    if(ev&EV_MULT){sprintf(notice,"MULTIPLIER X%d",mult);notice_ticks=36;}
    if((ev&EV_DRAIN)&&lastbonus>0){sprintf(notice,"BONUS %ld",lastbonus);notice_ticks=45;}
    if((ev&EV_OVER)&&best>high){strcpy(notice,"NEW HIGH SCORE");notice_ticks=72;unsaved=2;}
    else if((ev&EV_OVER)&&unsaved)unsaved=2;
    if((ev&(EV_SAVE|EV_MULT|EV_DRAIN|EV_SCORE|EV_TARGET|EV_LANE|EV_OVER|EV_LAUNCH)) || !notice_ticks)
        panel(NULL);
}
static void bench(int full)
{
    unsigned i;
    unsigned long begin;
    reset();setplunger(1);setplunger(0);setplunger(1);
    repair(box(0,0,cw,ch));GrGetFocus();
    areas=pixels_sent=0;begin=clock_ms();
    for(i=0;i<64;++i) {
        if(i==15)setplunger(0);
        setflip(1,i%20<6);setflip(0,i%23>15);
        if(full){tick();paint(box(0,0,w,h),snapshot());}
        else advance();
    }
    GrGetFocus();
    printf("WONDER %s %lu ms 64 ticks %lu pixels %lu areas; score %ld ball %d hits %u state %d xy %d/%d\n",
           full?"full":"dirty",clock_ms()-begin,pixels_sent,areas,score,ballnum,hits,state,bx,by);
    fflush(stdout);
}
static void gameplay(int hold)
{
    unsigned long next=clock_ms()+STEP_MS,now,wait,elapsed;
    int l=0,r=0,s=0,down;
    GR_KEY key;
    GR_EVENT e;
    for(;;){
        if(stop_sound)return;
        now=clock_ms();
        if(sound_enabled&&!paused){
            elapsed=now-sfx_clock;
            if(elapsed>=10UL){fx_elapsed(&sfxplayer,elapsed,psgwrite);sfx_clock=now;}
        }else sfx_clock=now;
        if((long)(now-next)>=0) {
            if(!paused&&(state!=ST_OVER||lang||rang)) {
                if(l&&!--l)setflip(1,0);
                if(r&&!--r)setflip(0,0);
                if(s&&!--s)setplunger(0);
                advance();
            }
            /* The clock stops between games, so the notice does too. */
            else if(!paused&&notice_ticks&&!--notice_ticks)panel(NULL);
            if(unsaved==2&&state==ST_OVER&&!notice_ticks&&!sfxplayer.cue){savehigh();panel(NULL);}
            next=now+STEP_MS;
            /* A slow display can overrun a tick. Always service one input
             * event before starting another tick so Q and Pause remain usable. */
            GrGetNextEventTimeout(&e,GR_TIMEOUT_POLL);
        } else {
            wait=next-now;
            if(sound_enabled&&!paused&&sfxplayer.cue){
                elapsed=now-sfx_clock;
                if(elapsed<10UL&&wait>10UL-elapsed)wait=10UL-elapsed;
            }
            GrGetNextEventTimeout(&e,wait);
        }
        if(e.type==GR_EVENT_TYPE_EXPOSURE){expose(&e.exposure);continue;}
        if(e.type==GR_EVENT_TYPE_CLOSE_REQ)return;
        if(e.type==GR_EVENT_TYPE_FOCUS_OUT){
            set_paused(1);l=r=s=0;continue;
        }
        if(e.type!=GR_EVENT_TYPE_KEY_DOWN && e.type!=GR_EVENT_TYPE_KEY_UP)continue;
        down=e.type==GR_EVENT_TYPE_KEY_DOWN;
        if(!down&&!hold)continue;
        key=e.keystroke.ch;
        if(down&&(key==27||key=='q'||key=='Q'))return;
        if(down&&(key=='p'||key=='P')){
            set_paused(!paused);
            if(paused)l=r=s=0;
            continue;
        }
        if(down&&(key=='s'||key=='S')&&sfx_available){
            sound_enabled=!sound_enabled;sfx_mute();sfx_clock=clock_ms();continue;
        }
        if(paused)continue;
        if(key=='a'||key=='A'||key==MWKEY_LEFT){setflip(1,down);if(!hold)l=5;}
        if(key=='l'||key=='L'||key==MWKEY_RIGHT){setflip(0,down);if(!hold)r=5;}
        if(key==' '){
            struct frame old=snapshot();
            setplunger(down);
            if(!hold)s=state==ST_LANE&&charge>=0?10:2;
            redraw(old,snapshot());panel(NULL);
        }
    }
}
int main(int argc,char **argv)
{
    GR_SCREEN_INFO si;
    GR_WM_PROPERTIES wm;
    int i,width,height,run=0,hold=0,monochrome=0,want_sound=0;
    for(i=1;i<argc;++i){
        if(!strcmp(argv[i],"--bench"))run=1;
        else if(!strcmp(argv[i],"--bench-full"))run=2;
        else if(!strcmp(argv[i],"--hold-keys"))hold=1;
        else if(!strcmp(argv[i],"--mono"))monochrome=1;
        else if(!strcmp(argv[i],"--tandy-sfx"))want_sound=1;
        else {fprintf(stderr,"usage: wonder [--bench|--bench-full] [--hold-keys] [--mono] [--tandy-sfx]\n");return 2;}
    }
    if(want_sound){
        if(run||!tandy_sound_machine()){
            fprintf(stderr,"wonder: sound requires an idle real-mode Tandy; no I/O performed\n");
            return 2;
        }
        if(signal(SIGINT,on_sound_signal)==SIG_ERR||signal(SIGTERM,on_sound_signal)==SIG_ERR)return 2;
    }
    if(GrOpen()<0){fprintf(stderr,"wonder: start Nano-X first\n");return 1;}
    GrGetScreenInfo(&si);
    if(si.cols<160||si.rows<160){GrClose();return 1;}
    cw=min(306,si.cols-4);ch=min(244,si.rows-4);
    height=ch-4;
    width=(int)(160L*3L*si.cols*height/(244L*4L*si.rows));
    width=min(MAXW,max(48,width));side=cw-width>=146;
    if(!side){
        height-=28;
        width=(int)(160L*3L*si.cols*height/(244L*4L*si.rows));
        width=min(cw-4,min(MAXW,max(48,width)));
    }
    x0=side?1:(cw-width)/2;y0=side?2:29;
    px=side?width+5:2;py=2;
    win=GrNewWindow(GR_ROOT_WINDOW_ID,(si.cols-cw)/2,(si.rows-ch)/2,
                    cw,ch,0,rgb[C_BLACK],rgb[C_WHITE]);
    gc=GrNewGC();
    if(!win||!gc){GrClose();return 1;}
    memset(&wm,0,sizeof wm);
    wm.flags=GR_WM_FLAGS_PROPS;
    wm.props=GR_WM_PROPS_NODECORATE|GR_WM_PROPS_NOAUTOMOVE|
             GR_WM_PROPS_NOMOVE|GR_WM_PROPS_NORESIZE;
    GrSetWMProperties(win,&wm);
    GrSetGCBackground(gc,rgb[C_BLACK]);
    GrSetGCUseBackground(gc,GR_TRUE);
    reset();layout(width,height,!monochrome&&si.ncolors>=8);
    GrSelectEvents(win,GR_EVENT_MASK_EXPOSURE|GR_EVENT_MASK_KEY_DOWN|
                   GR_EVENT_MASK_KEY_UP|GR_EVENT_MASK_CLOSE_REQ|GR_EVENT_MASK_FOCUS_OUT);
    GrMapWindow(win);GrSetFocus(win);
    /* Mapping generates the initial exposure. Do not paint it twice. */
    if(want_sound){sfx_available=sound_enabled=1;sfx_mute();sfx_clock=clock_ms();}
    if(run)bench(run==2);
    else {
        loadhigh();
        gameplay(hold);
        sfx_mute();
        savehigh();
    }
    sfx_mute();
    GrDestroyGC(gc);GrDestroyWindow(win);GrClose();
    return 0;
}
#endif
