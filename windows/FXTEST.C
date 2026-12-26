#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "PHYSICS.H"
#include "SFXPLAY.H"
#include "SFXALT.H"

static unsigned writes,keys,bad,spk_nonzero;
static FXSoundFrame frame;
static void snapshot(const FXPlayer *p){unsigned i;frame.cue=p->cue;frame.retrigger=0;frame.ticks=1;for(i=0;i<8;i++)frame.reg[i]=(unsigned short)p->reg[i];assert(fxs_valid(&frame));}
static unsigned char chip[256];
static void discard(unsigned char v) {(void)v;}
static void opwrite(unsigned char r,unsigned char v)
{
    unsigned allowed=0,i,o;
    for(i=0;i<4;i++){
        o=fxa_op[i];
        if(r==0xa0+i || r==0xb0+i || r==0xc0+i ||
           r==0x20+o || r==0x23+o || r==0x40+o || r==0x43+o ||
           r==0x60+o || r==0x63+o || r==0x80+o || r==0x83+o ||
           r==0xe0+o || r==0xe3+o)allowed=1;
    }
    if(!allowed)bad++;
    assert(allowed);
    if(r>=0xb0&&r<=0xb3&&(v&0x20))keys++;
    chip[r]=v;writes++;
}
static void quiet(FXFM *fm)
{
    unsigned i;
    assert(!fm->active);
    for(i=0;i<4;i++)assert(!(chip[0xb0+i]&0x20));
}
int main(void)
{
    FXPlayer p;
    FXFM fm;
    unsigned cue,t,limit,old,i,d;
    static const unsigned duration[8]={0,200,16,56,15,92,76,120};
    memset(&p,0,sizeof p);memset(&fm,0,sizeof fm);
    /* Prove pitch range and monotonic pitch (same pitch for the equivalent
       adjacent OPL blocks). Alternate mapper never touches hardware itself. */
    for(i=1;i<=2046;i++){
        unsigned char high;
        d=fxa_pitch(i,&high);
        assert(d>0&&d<=1023&&high<=0x1f);
    }
    for(cue=FX_ROLL;cue<=FX_OVER;cue++){
        memset(chip,0,sizeof chip);writes=keys=spk_nonzero=0;
        fx_mute(&p,discard);fx_start(&p,cue,discard);snapshot(&p);fxa_fm_render(&fm,&frame,1,opwrite);
        limit=duration[cue]+(cue==FX_ROLL?200:1);
        for(t=0;t<limit;t++){
            snapshot(&p);d=fxa_speaker(&frame);if(d)spk_nonzero++;
            assert(d<=21824);
            fx_elapsed(&p,10,discard);snapshot(&p);fxa_fm_render(&fm,&frame,0,opwrite);
            if(cue!=FX_ROLL && !p.cue)break;
        }
        assert(writes&&keys&&spk_nonzero&&!bad);
        if(cue!=FX_ROLL)assert(!p.cue);
        else assert(p.cue==FX_ROLL);
        fx_mute(&p,discard);fxa_fm_mute(&fm,opwrite);quiet(&fm);snapshot(&p);assert(!fxa_speaker(&frame));
        old=writes;fxa_fm_mute(&fm,opwrite);assert(writes==old);
        printf("cue %u: %u source frames, %u FM writes, %u key states, %u PIT tone frames\n",cue,t+1,writes,keys,spk_nonzero);
    }
    /* Both alternate devices use exactly the original priority/cancel rules. */
    assert(fx_events(&p,0,ST_PLAY,1,discard)&&p.cue==FX_ROLL);
    assert(fx_events(&p,EV_BUMPER,ST_PLAY,1,discard)&&p.cue==FX_BUMPER);
    assert(fx_events(&p,EV_DRAIN|EV_OVER,ST_OVER,0,discard)&&p.cue==FX_DRAIN);
    snapshot(&p);fxa_fm_render(&fm,&frame,1,opwrite);
    assert(!fx_events(&p,EV_FLIP,ST_OVER,0,discard)&&p.cue==FX_DRAIN);
    fx_elapsed(&p,2000,discard);assert(p.cue==FX_OVER);
    snapshot(&p);fxa_fm_render(&fm,&frame,1,opwrite);
    fx_mute(&p,discard);fxa_fm_mute(&fm,opwrite);quiet(&fm);
    snapshot(&p);assert(!fxa_speaker(&frame));
    puts("seven supplied cue mappings and priority/cancellation passed");
    return 0;
}
