/* Shared scheduler for the supplied Wonderland PSG register streams.
 * No clock or hardware I/O in this header. The caller owns the PSG and
 * supplies elapsed milliseconds and a paced single-byte output routine.
 * Original cues are not synthesized again: replay their existing states.
 */
#ifndef SFXPLAY_H
#define SFXPLAY_H
#include "WLSFX.H"
enum { FX_NONE, FX_ROLL, FX_FLIP, FX_PLUNGE, FX_BUMPER, FX_BONUS,
       FX_DRAIN, FX_OVER };
typedef void (*FXWrite)(unsigned char);
typedef struct {
    WLStream stream;
    unsigned reg[8], sent[8];
    unsigned char latch, cue, pending_over, last_state, remainder;
    unsigned char tandy, idle;
} FXPlayer;

static void fx_mute(FXPlayer *p, FXWrite write)
{
    unsigned i;
    p->stream.cur=p->stream.repeat=0;
    p->cue=p->pending_over=p->remainder=p->idle=0;
    p->latch=0;
    for(i=0;i<8;i++) p->reg[i]=p->sent[i]=(i&1)?15:0xffff;
    for(i=0;i<4;i++) write((unsigned char)(0x9f+(i<<5)));
}

/* Interpret the existing SN76489 latches without reconstructing sound.
 * When multiple 10ms frames elapse between callbacks, coalesce to their
 * last complete register state instead of bursting intermediate writes. */
static void fx_decode(FXPlayer *p,const unsigned char *bytes,unsigned n)
{
    unsigned i,v,r;
    for(i=0;i<n;i++){
        v=bytes[i];
        if(v&128){
            r=p->latch=(unsigned char)((v>>4)&7);
            if(r&1)p->reg[r]=v&15;
            else if(r==6)p->reg[r]=v&7;
            else p->reg[r]=(p->reg[r]&0x3f0)|(v&15);
        }else{
            r=p->latch;
            if(!(r&1)&&r!=6)p->reg[r]=(p->reg[r]&15)|((v&63)<<4);
        }
    }
}
static void fx_flush(FXPlayer *p,FXWrite write)
{
    unsigned r,v;
    /* Tone/noise before volume; do not reset the noise LFSR gratuitously. */
    for(r=0;r<8;r+=2){
        v=p->reg[r];
        if(v!=p->sent[r]&&v!=0xffff){
            write((unsigned char)(0x80|(r<<4)|(v&15)));
            if(r!=6)write((unsigned char)((v>>4)&63));
            p->sent[r]=v;
        }
    }
    for(r=1;r<8;r+=2) if(p->reg[r]!=p->sent[r]){
        write((unsigned char)(0x80|(r<<4)|p->reg[r]));
        p->sent[r]=p->reg[r];
    }
}
static WLPtr fx_data(unsigned cue)
{
    switch(cue){
    case FX_ROLL:return wl_rolling;
    case FX_FLIP:return wl_flipper;
    case FX_PLUNGE:return wl_plunger;
    case FX_BUMPER:return wl_bumper;
    case FX_BONUS:return wl_cheshire;
    case FX_DRAIN:return wl_drain;
    case FX_OVER:return wl_gameover;
    default:return 0;
    }
}
static void fx_frame(FXPlayer *p)
{
    unsigned char bytes[WL_CAP];
    unsigned n=wl_next(&p->stream,bytes);
    fx_decode(p,bytes,n);
}
/* A Tandy idle heartbeat remains bounded, but use one in four timer
 * callbacks. First idle callback follows every explicit mute/active
 * transition immediately: the broker gets another opportunity to send
 * a priority mute even if the previous credit was temporarily busy.
 * Active cues and explicit pause/stop/transition mutes are not throttled. */
static int fx_idle_due(FXPlayer *p)
{
    if(!p->tandy)return 1;
    p->idle=(unsigned char)((p->idle+1)&3);
    return p->idle==1;
}
static void fx_start(FXPlayer *p,unsigned cue,FXWrite write)
{
    unsigned state=p->last_state;
    unsigned pending=p->pending_over;
    fx_mute(p,write);
    p->last_state=(unsigned char)state;
    p->pending_over=(unsigned char)pending;
    if(p->tandy&&cue==FX_ROLL)return;
    p->cue=(unsigned char)cue;
    wl_begin(&p->stream,p->tandy&&cue==FX_FLIP?wl_tandy_flip:
             p->tandy&&cue==FX_BUMPER?wl_tandy_bumper:fx_data(cue));
    fx_frame(p);
    fx_flush(p,write);
}
static void fx_elapsed(FXPlayer *p,unsigned long ms,FXWrite write)
{
    unsigned count, span;
    if(!p->cue)return;
    /* The longest loop is 200 frames. After a long scheduling stall,
       play only its current state, not a backlog of output instructions. */
    if(ms>2000UL)ms=2000UL;
    span=(unsigned)ms+p->remainder;
    count=span/10;
    p->remainder=(unsigned char)(span%10);
    while(count--&&p->stream.cur)fx_frame(p);
    if(!p->stream.cur){
        unsigned pending=p->pending_over;
        fx_mute(p,write);
        if(pending)fx_start(p,FX_OVER,write);
    }else fx_flush(p,write);
}
static int fx_events(FXPlayer *p,unsigned ev,unsigned state,int moving,FXWrite write)
{
    unsigned cue=FX_NONE;
    if(p->last_state==ST_OVER&&state!=ST_OVER&&p->cue){
        fx_mute(p,write);
    }
    p->last_state=(unsigned char)state;
    if(ev&EV_DRAIN){
        p->pending_over=(ev&EV_OVER)?1:0;
        fx_start(p,FX_DRAIN,write);
        return 1;
    }
    if(ev&EV_OVER)cue=FX_OVER;
    else if(ev&(EV_MULT|EV_SAVE))cue=FX_BONUS;
    else if(ev&EV_LAUNCH)cue=FX_PLUNGE;
    else if(ev&(EV_BUMPER|EV_SLING|EV_TARGET))cue=FX_BUMPER;
    else if(ev&EV_FLIP)cue=FX_FLIP;
    /* Drain and game-over are uninterrupted; bonus is permitted to finish
       over lower-priority table chatter. Other impacts can retrigger. */
    if(cue && (p->cue<FX_BONUS || cue>=p->cue)){fx_start(p,cue,write);return 1;}
    if(p->cue==FX_ROLL&&(p->tandy||state!=ST_PLAY||!moving))fx_mute(p,write);
    if(!p->tandy&&!p->cue&&state==ST_PLAY&&moving){fx_start(p,FX_ROLL,write);return 1;}
    return 0;
}
#endif
