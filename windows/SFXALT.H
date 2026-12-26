/* Alternate chip mapping for the supplied original Wonderland PSG states.
 * All timing, pitch changes, cue priorities and loops come from SFXPLAY.H.
 * No new melody, hardware access, polling, or clock in this header.
 * FM timbres use sine-only, carrier-multiplier-one patches from the supplied
 * gmopl2 bank. White noise is a metallic/noise-clock pitch approximation.
 * The single PC speaker uses the loudest source voice, with short rests
 * for the quieter noise tail. It cannot reproduce PSG noise or volume. */
#ifndef SFXALT_H
#define SFXALT_H
#include "SFXWIRE.H"

typedef void (*FXFMWrite)(unsigned char, unsigned char);
typedef struct {
    unsigned period[4];
    unsigned char level[4], high[4], active, cue;
} FXFM;

typedef struct {
    unsigned char mc,cc,ml,cl,ma,ca,mr,cr,fb;
} FXFMPatch;

/* Exact sine-only operator settings from the supplied bank, in source
 * cue order (pitches and attenuation are supplied by the PSG stream). */
static const FXFMPatch fxa_patch[]={
    {0x21,0x01,0x19,0x05,0xf3,0xf3,0x27,0x77,0x04}, /* p001 */
    {0x03,0x01,0x14,0x07,0xf6,0xe5,0x77,0x77,0x04}, /* p115 */
    {0x02,0x01,0x10,0x05,0xf8,0xf6,0x98,0x78,0x06}, /* p118 */
    {0x0e,0x01,0x19,0x07,0xf5,0xf4,0x77,0x76,0x00}, /* p010 */
    {0x09,0x01,0x1c,0x07,0xf6,0xf5,0x76,0x78,0x02}, /* p011 */
    {0x2f,0x01,0x04,0x03,0xf0,0xf6,0x06,0x89,0x0e}, /* d038 */
    {0x2b,0x01,0x08,0x04,0xf0,0xf6,0x06,0x79,0x0e}  /* d040 */
};
static const unsigned char fxa_tone_patch[8]={0,0,1,2,3,4,2,0};
static const unsigned char fxa_noise_patch[8]={5,6,5,6,5,5,6,5};
/* OPL2 operator pairs for channels 0..3; no rhythm/timer/global registers. */
static const unsigned char fxa_op[4]={0,1,2,8};

static unsigned fxa_period(const FXSoundFrame *p, unsigned voice)
{
    unsigned t;
    if(voice<3){
        t=p->reg[voice*2];
        return t>0 && t<=1023 ? t:0;
    }
    t=p->reg[6];
    if(t>7)return 0;
    switch(t&3){
    case 0:t=16;break;
    case 1:t=32;break;
    case 2:t=64;break;
    default:t=p->reg[4];break;
    }
    /* Noise has no single pitch; use its actual source clock class or
     * linked period one octave lower, with a metallic patch on FM. */
    return t>0 && t<=1023 ? t*2:0;
}

static unsigned fxa_speaker(const FXSoundFrame *p)
{
    unsigned ch=0,best=0,att=15;
    for(ch=0;ch<4;ch++){
        unsigned t=fxa_period(p,ch),a=p->reg[2*ch+1];
        if(ch==3 && a>=11)continue; /* thin noise tail, no full-volume hiss */
        if(t && a<att){best=t;att=a;}
    }
    /* 1193182 Hz PIT and 3579545 Hz PSG have approximately a 1:3
     * clock ratio. Tone period is the original divided by 32. */
    return p->cue && best ? (unsigned)((best*32UL+1UL)/3UL):0;
}

static unsigned fxa_pitch(unsigned period, unsigned char *high)
{
    /* Both chips use 3.579545 MHz. PSG clock/(32*period) equals OPL2
     * clock/72 * f-number * 2^(block-20). Choose the lowest fitting block. */
    unsigned long n;
    unsigned block=0;
    if(!period || period>2046){*high=0;return 0;}
    n=(2359296UL+period/2)/period;
    while(n>1023UL&&block<7){n=(n+1)>>1;block++;}
    if(n>1023UL)n=1023;
    *high=(unsigned char)((block<<2)|((unsigned)n>>8));
    return (unsigned)n;
}

static unsigned char fxa_atten(unsigned char base, unsigned level)
{
    unsigned a=(base&63)+8+(level*8+1)/3; /* slight peak headroom */
    return (unsigned char)((base&0xc0)|(a>63?63:a));
}

static void fxa_fm_off(FXFM *f,unsigned i, FXFMWrite put)
{
    unsigned o=fxa_op[i];
    if(!(f->active&(1U<<i)))return;
    put((unsigned char)(0xb0+i),f->high[i]&0x1f);
    put((unsigned char)(0x40+o),0x3f);
    put((unsigned char)(0x43+o),0x3f);
    put((unsigned char)(0x80+o),0x0f);
    put((unsigned char)(0x83+o),0x0f);
    f->active&=(unsigned char)~(1U<<i);
}

static void fxa_fm_mute(FXFM *f,FXFMWrite put)
{
    unsigned i;
    for(i=0;i<4;i++)fxa_fm_off(f,i,put);
    f->cue=0;
}

static void fxa_fm_render(FXFM *f,const FXSoundFrame *p,int retrigger,FXFMWrite put)
{
    unsigned i;
    if(p->cue>7 || !p->cue){fxa_fm_mute(f,put);return;}
    if(retrigger || p->cue!=f->cue){fxa_fm_mute(f,put);f->cue=p->cue;}
    for(i=0;i<4;i++){
        unsigned t=fxa_period(p,i),level=p->reg[i*2+1],o=fxa_op[i];
        unsigned char high;
        unsigned n,on=f->active&(1U<<i);
        const FXFMPatch *a=&fxa_patch[i==3 ? fxa_noise_patch[p->cue]:fxa_tone_patch[p->cue]];
        if(!t || level>=15){fxa_fm_off(f,i,put);continue;}
        if(!on){
            put((unsigned char)(0x20+o),a->mc);
            put((unsigned char)(0x23+o),a->cc);
            put((unsigned char)(0x60+o),a->ma);
            put((unsigned char)(0x63+o),a->ca);
            put((unsigned char)(0x80+o),a->mr);
            put((unsigned char)(0x83+o),a->cr);
            put((unsigned char)(0xe0+o),0); /* sine, no global waveform enable */
            put((unsigned char)(0xe3+o),0);
            put((unsigned char)(0xc0+i),a->fb);
        }
        if(!on || f->level[i]!=level){
            put((unsigned char)(0x40+o),(a->fb&1)?fxa_atten(a->ml,level):a->ml);
            put((unsigned char)(0x43+o),fxa_atten(a->cl,level));
            f->level[i]=(unsigned char)level;
        }
        if(!on || f->period[i]!=t){
            n=fxa_pitch(t,&high);
            put((unsigned char)(0xa0+i),(unsigned char)n);
            high|=0x20;
            put((unsigned char)(0xb0+i),high);
            f->period[i]=t;
            f->high[i]=high;
        }
        f->active|=(unsigned char)(1U<<i);
    }
}
#endif
