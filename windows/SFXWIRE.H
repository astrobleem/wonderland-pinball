/* Fixed-size, typed frame protocol for an optional local sound broker.
 * Not a port-address API. The caller supplies only bounded PSG states.
 * Used on native ELKS, Win16 and the W16 extension with 16-bit shorts. */
#ifndef SFXWIRE_H
#define SFXWIRE_H
#define FXS_TANDY 1
#define FXS_ADLIB 2
#define FXS_SPEAKER 3
typedef struct {
    unsigned short cue, retrigger, ticks;
    unsigned short reg[8];
} FXSoundFrame;
typedef char fxs_wire_size[(sizeof(FXSoundFrame)==22)?1:-1];

static int fxs_valid(const FXSoundFrame *p)
{
    unsigned i;
    if(p->cue>7 || p->retrigger>1 || !p->ticks || p->ticks>6)return 0;
    for(i=0;i<8;i++){
        unsigned n=p->reg[i];
        if(i&1){
            if(n>15 || (!p->cue&&n!=15))return 0;
        }else if(n!=0xffff && n>(i==6?7:1023))return 0;
    }
    return 1;
}
#endif
