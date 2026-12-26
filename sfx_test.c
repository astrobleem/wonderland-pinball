/* Register-stream scheduler regression; no hardware I/O and no audio render. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "physics.h"
#include "windows/SFXPLAY.H"

static unsigned hw[8], writes, latched, noise_writes;
static void record(unsigned char v)
{
    unsigned i;
    ++writes;
    if(v&128){
        i=latched=(v>>4)&7;
        if(i==6||(i==7&&(v&15)!=15))noise_writes++;
        if(i&1) hw[i]=v&15;
        else if(i==6)hw[i]=v&7;
        else hw[i]=(hw[i]&0x3f0)|(v&15);
    }else{
        i=latched;
        assert(!(i&1)&&i!=6&&!(v&0x40));
        hw[i]=(hw[i]&15)|((v&63)<<4);
    }
}
static void check(FXPlayer *p)
{
    unsigned i;
    for(i=0;i<8;i++)if(p->sent[i]!=0xffff)assert(hw[i]==p->sent[i]);
}
static void silent(void)
{
    unsigned i;
    for(i=1;i<8;i+=2)assert(hw[i]==15);
}
static void one_shot(unsigned cue,unsigned duration,unsigned step)
{
    FXPlayer p;
    unsigned t=0;
    memset(&p,0,sizeof(p));fx_mute(&p,record);silent();
    fx_start(&p,cue,record);assert(p.cue==cue);
    while(t+step<duration){
        t+=step;fx_elapsed(&p,step,record);assert(p.cue==cue);check(&p);
    }
    fx_elapsed(&p,step,record);assert(!p.cue);silent();
}
static void exact_states(unsigned cue,unsigned frames)
{
    FXPlayer p;
    WLStream ref;
    unsigned char bytes[WL_CAP];
    unsigned i,j,n,after[8],old;
    memset(&p,0,sizeof(p));fx_mute(&p,record);
    fx_start(&p,cue,record);
    wl_begin(&ref,fx_data(cue));
    /* Compute independent reference hardware state by replaying source bytes
       through the same independent recorder, not the scheduler decoder. */
    for(i=0;i<8;i++)after[i]=(i&1)?15:0;
    for(i=0;i<frames;i++){
        unsigned saved_hw[8],saved_latch=latched,saved_writes=writes;
        memcpy(saved_hw,hw,sizeof(hw));
        memcpy(hw,after,sizeof(hw));latched=i?old:0;
        n=wl_next(&ref,bytes);assert(n<=WL_CAP);
        for(j=0;j<n;j++)record(bytes[j]);
        memcpy(after,hw,sizeof(hw));old=latched;
        memcpy(hw,saved_hw,sizeof(hw));latched=saved_latch;writes=saved_writes;
        if(i)fx_elapsed(&p,10,record);
        for(j=0;j<8;j++)if(p.sent[j]!=0xffff)assert(hw[j]==after[j]);
        check(&p);
    }
    fx_mute(&p,record);silent();
}
/* Use exact physics transitions for each gameplay cue, not a mock event
 * bitmask alone. Isolate collisions to avoid unrelated priority effects. */
static unsigned game_step(FXPlayer *p)
{
    unsigned e=tick();
    fx_elapsed(p,55,record);
    fx_events(p,e,state,vx>80||vx<-80||vy>80||vy<-80,record);check(p);return e;
}
static void gameplay_cues(void)
{
    FXPlayer p;unsigned i,e;
    memset(&p,0,sizeof(p));fx_mute(&p,record);
    reset();setplunger(1);setplunger(0);game_step(&p);
    setflip(1,1);assert(game_step(&p)&EV_FLIP);assert(p.cue==FX_FLIP);
    setflip(1,0);
    fx_mute(&p,record);
    setplunger(1);for(i=0;i<CHARGE_MAX;i++)game_step(&p);
    setplunger(0);assert(game_step(&p)&EV_LAUNCH);assert(p.cue==FX_PLUNGE);
    fx_mute(&p,record);
    state=ST_PLAY;bx=bumpx[0]*Q;by=(bumpy[0]-14)*Q;vx=0;vy=400;fx=fy=0;
    assert(game_step(&p)&EV_BUMPER);assert(p.cue==FX_BUMPER);
    fx_mute(&p,record);newgame();
    for(i=0;i<3;i++){
        state=ST_PLAY;bx=lanex[i]*Q;by=(LANE_Y-1)*Q;vx=0;vy=300;fx=fy=0;
        e=game_step(&p);
    }
    assert(e&EV_MULT);assert(p.cue==FX_BONUS);
    fx_mute(&p,record);state=ST_PLAY;e=tick();fx_events(&p,e,state,1,record);
    if(p.cue!=FX_ROLL){fx_mute(&p,record);fx_events(&p,0,state,1,record);}
    assert(p.cue==FX_ROLL);
    saveticks=0;balls=1;drain();
    e=game_step(&p);assert((e&(EV_DRAIN|EV_OVER))==(EV_DRAIN|EV_OVER));assert(p.cue==FX_DRAIN);
    fx_elapsed(&p,760,record);assert(p.cue==FX_OVER);
    fx_elapsed(&p,1200,record);assert(!p.cue);silent();
}
/* Actual Tandy broker mapping: no rolling/no audible noise on two
 * impacts, remaining cues still the original register states. */
static void tandy_impact(unsigned cue,unsigned duration,unsigned step)
{
    FXPlayer p; unsigned t=0,loud=0;
    memset(&p,0,sizeof p); p.tandy=1;fx_mute(&p,record);
    noise_writes=0;fx_start(&p,cue,record);
    while(p.cue){
        assert(!noise_writes&&p.reg[7]==15&&p.reg[5]==15);
        if(cue==FX_FLIP)assert(p.reg[0]==448||p.reg[0]==560||p.reg[0]==744);
        else {assert(cue==FX_BUMPER&&p.reg[0]==560&&p.reg[2]==280);}
        if(p.reg[1]<15)loud++;
        check(&p);assert(t<=duration);t+=step;fx_elapsed(&p,step,record);
    }
    assert(loud&&t>=duration&&t<duration+step);silent();
}
static void tandy_same(unsigned cue,unsigned duration)
{
    FXPlayer a,b;unsigned t;
    memset(&a,0,sizeof a);memset(&b,0,sizeof b);b.tandy=1;
    fx_mute(&a,record);fx_mute(&b,record);
    fx_start(&a,cue,record);fx_start(&b,cue,record);
    for(t=0;t<duration+10;t+=10){
        assert(a.cue==b.cue&&!memcmp(a.reg,b.reg,sizeof a.reg));
        fx_elapsed(&a,10,record);fx_elapsed(&b,10,record);
    }
}
static void tandy_cues(void)
{
    FXPlayer p;unsigned i,n=0,w;
    memset(&p,0,sizeof p);p.tandy=1;fx_mute(&p,record);w=writes;
    for(i=0;i<600;i++){
        fx_elapsed(&p,55,record);
        assert(!fx_events(&p,0,ST_PLAY,1,record));
        assert(!p.cue);silent();n+=fx_idle_due(&p);
    }
    assert(w==writes&&n==150);
    fx_start(&p,FX_ROLL,record);assert(!p.cue);silent();
    tandy_impact(FX_FLIP,80,10);tandy_impact(FX_FLIP,80,55);
    tandy_impact(FX_BUMPER,140,10);tandy_impact(FX_BUMPER,140,55);
    tandy_same(FX_PLUNGE,560);tandy_same(FX_BONUS,920);
    tandy_same(FX_DRAIN,760);tandy_same(FX_OVER,1200);
    reset();setplunger(1);setplunger(0);tick();setflip(1,1);
    assert(tick()&EV_FLIP);
    assert(fx_events(&p,EV_FLIP,ST_PLAY,1,record));
    assert(p.cue==FX_FLIP&&p.reg[7]==15);
    fx_mute(&p,record);assert(fx_idle_due(&p));assert(!fx_idle_due(&p));
    assert(!fx_idle_due(&p));assert(!fx_idle_due(&p));assert(fx_idle_due(&p));
    state=ST_PLAY;bx=bumpx[0]*Q;by=(bumpy[0]-14)*Q;vx=0;vy=400;fx=fy=0;
    assert(tick()&EV_BUMPER);
    assert(fx_events(&p,EV_BUMPER,ST_PLAY,1,record));
    assert(p.cue==FX_BUMPER&&p.reg[7]==15);
    fx_elapsed(&p,500,record);assert(!p.cue);silent();
    assert(!fx_events(&p,0,ST_PLAY,1,record));assert(fx_idle_due(&p));
    assert(fx_events(&p,EV_DRAIN|EV_OVER,ST_OVER,0,record));
    assert(p.cue==FX_DRAIN);fx_elapsed(&p,760,record);assert(p.cue==FX_OVER);
    fx_elapsed(&p,1200,record);assert(!p.cue);silent();assert(p.tandy);
    puts("Tandy: no rolling, pitched impacts, original four other cues and bounded idle PASS");
}
int main(void)
{
    FXPlayer p;
    unsigned i;
    static const unsigned duration[]={0,2000,160,560,150,920,760,1200};
    memset(&p,0,sizeof(p));fx_mute(&p,record);
    for(i=FX_FLIP;i<=FX_OVER;i++){one_shot(i,duration[i],10);one_shot(i,duration[i],55);exact_states(i,duration[i]/10);}
    exact_states(FX_ROLL,401);
    assert(fx_events(&p,0,ST_PLAY,1,record)&&p.cue==FX_ROLL);
    assert(fx_events(&p,EV_FLIP,ST_PLAY,1,record)&&p.cue==FX_FLIP);
    assert(fx_events(&p,EV_LAUNCH,ST_PLAY,1,record)&&p.cue==FX_PLUNGE);
    assert(fx_events(&p,EV_BUMPER,ST_PLAY,1,record)&&p.cue==FX_BUMPER);
    assert(fx_events(&p,EV_MULT,ST_PLAY,1,record)&&p.cue==FX_BONUS);
    assert(!fx_events(&p,EV_FLIP,ST_PLAY,1,record)&&p.cue==FX_BONUS);
    assert(fx_events(&p,EV_DRAIN|EV_OVER,ST_OVER,0,record)&&p.cue==FX_DRAIN&&p.pending_over);
    fx_elapsed(&p,760,record);assert(p.cue==FX_OVER&&!p.pending_over);
    fx_elapsed(&p,1200,record);assert(!p.cue);silent();
    assert(fx_events(&p,0,ST_PLAY,1,record)&&p.cue==FX_ROLL);
    assert(!fx_events(&p,0,ST_PLAY,0,record)&&!p.cue);silent();
    assert(fx_events(&p,0,ST_PLAY,1,record)&&p.cue==FX_ROLL);
    assert(!fx_events(&p,0,ST_LANE,0,record)&&!p.cue);silent();
    fx_start(&p,FX_BUMPER,record);fx_mute(&p,record);silent();assert(!p.cue);
    gameplay_cues();
    tandy_cues();
    puts("Seven existing PSG cues: original register states, 10/55ms deadlines, loop, priority, drain/gameover and mute PASS");
    return 0;
}
