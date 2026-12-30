/* Original mechanical-effect translation for the 26/K YM2203.
 * Three FM tone channels, plus the native SSG noise generator on A.
 * No musical sequence or guest hardware address interface. */
#ifndef SFX26K_H
#define SFX26K_H
#include "SFXWIRE.H"
typedef int (*FXOPNWrite)(unsigned char,unsigned char);
typedef struct {
    unsigned period[3];
    unsigned char level[3],active,cue;
    unsigned char savedmix,noise_live,noise_period,noise_level;
} FXOPN;

/* Reset-divider clock: FM sample rate 3993600/72, unit-multiplier
 * phase step = FNUM*2^block/2, 20-bit phase accumulator.
 * Input PSG period uses 3579545/(32*period). No musical pitch table. */
static unsigned fxo_pitch(unsigned period,unsigned char *hi)
{
    unsigned long n;
    unsigned block=0;
    if(!period || period>1023){*hi=0;return 0;}
    n=(4229370UL+period/2)/period;
    while(n>2047 && block<7){n=(n+1)>>1;block++;}
    if(n>2047)n=2047;
    *hi=(unsigned char)((block<<3)|((unsigned)n>>8));
    return (unsigned)n;
}
static void fxo_init(FXOPN *s,unsigned char mixer)
{
    unsigned i;
    s->active=s->cue=s->noise_live=0;s->savedmix=mixer;
    s->noise_period=s->noise_level=0;
    for(i=0;i<3;i++){s->period[i]=0;s->level[i]=15;}
}
static int fxo_off(FXOPN *s,unsigned i,FXOPNWrite put)
{
    unsigned k;int err=0;
    if(!(s->active&(1U<<i)))return 0;
    if(put(0x28,(unsigned char)i))err=1;
    for(k=0;k<4;k++)if(put((unsigned char)(0x40+4*k+i),127))err=1;
    if(!err){s->active&=(unsigned char)~(1U<<i);s->level[i]=15;s->period[i]=0;}
    return err?-1:0;
}
static int fxo_noise_off(FXOPN *s,FXOPNWrite put)
{
    int err=0;
    if(!s->noise_live)return 0;
    if(put(8,0))err=1;
    /* Restore only after the owned noise voice is silent. The original
     * mixer contains unrelated B/C and I/O direction bits. */
    if(!err && put(7,s->savedmix))err=1;
    if(!err){s->noise_live=0;s->noise_level=s->noise_period=0;}
    return err?-1:0;
}
static int fxo_mute(FXOPN *s,FXOPNWrite put)
{
    unsigned i;int err=0;
    for(i=0;i<3;i++)if(fxo_off(s,i,put))err=1;
    if(fxo_noise_off(s,put))err=1;
    s->cue=0;
    return err?-1:0;
}
/* Algorithm 4: two independent modulation/carrier pairs. Slots 0,4
 * are modulators, 8,12 carriers, as in the existing qualified 26K
 * transport. Three original timbres: exhaust, harmonics, compressor. */
static const unsigned char fxo_mult[3][4]={{1,2,1,1},{2,3,1,1},{1,2,1,2}};
static const unsigned char fxo_base[3][4]={{22,35,22,32},{28,39,24,36},{18,30,24,32}};
static int fxo_program(unsigned i,FXOPNWrite put)
{
    unsigned k,o;
    if(put(0x28,(unsigned char)i))return -1;
    for(k=0;k<4;k++){
        o=k*4+i;
        if(put((unsigned char)(0x30+o),fxo_mult[i][k])||
           put((unsigned char)(0x40+o),127)||
           put((unsigned char)(0x50+o),31)||
           put((unsigned char)(0x60+o),0)||
           put((unsigned char)(0x70+o),0)||
           put((unsigned char)(0x80+o),0x09)||
           put((unsigned char)(0x90+o),0))return -1;
    }
    return put((unsigned char)(0xb0+i),(unsigned char)(((i==1?3:4)<<3)|4));
}
static int fxo_gain(FXOPN *s,unsigned i,unsigned level,FXOPNWrite put)
{
    unsigned k,a;
    for(k=0;k<4;k++){
        a=fxo_base[i][k]+(k>=2?level*4:0);
        if(a>127)a=127;
        if(put((unsigned char)(0x40+4*k+i),(unsigned char)a))return -1;
    }
    s->level[i]=(unsigned char)level;return 0;
}
static int fxo_noise(FXOPN *s,const FXSoundFrame *f,FXOPNWrite put)
{
    unsigned t=f->reg[6],a=f->reg[7],n;
    if(t>7||a>=15)return fxo_noise_off(s,put);
    /* The source noise classes and linked period are approximate on the
     * AY-compatible divider; use its legal 1..31 range, no timer or I/O ports. */
    if((t&3)==3){n=f->reg[4];if(n>1023||!n)return fxo_noise_off(s,put);n=(n+3)/4;}
    else n=4U<<(t&3);
    if(n>31)n=31;
    a=(15-a)*2/3; /* headroom against the three active FM voices */
    if(!a)return fxo_noise_off(s,put);
    if(!s->noise_live){
        s->noise_live=1;
        if(put(8,0)||put(7,(unsigned char)((s->savedmix|1)&~8U)))return -1;
        s->noise_period=s->noise_level=0;
    }
    if(n!=s->noise_period){if(put(6,(unsigned char)n))return -1;s->noise_period=(unsigned char)n;}
    if(a!=s->noise_level){if(put(8,(unsigned char)a))return -1;s->noise_level=(unsigned char)a;}
    return 0;
}
static int fxo_render(FXOPN *s,const FXSoundFrame *f,FXOPNWrite put)
{
    unsigned i,t,a,n,on;unsigned char hi;
    if(!f->cue)return fxo_mute(s,put);
    if(f->retrigger||f->cue!=s->cue){if(fxo_mute(s,put))return -1;s->cue=(unsigned char)f->cue;}
    for(i=0;i<3;i++){
        t=f->reg[2*i];a=f->reg[2*i+1];on=s->active&(1U<<i);
        if(!t||t>1023||a>=15){if(fxo_off(s,i,put))return -1;continue;}
        /* Mark before the first write: partial programming is cleaned too. */
        if(!on){s->active|=(unsigned char)(1U<<i);if(fxo_program(i,put))return -1;}
        if(!on||s->level[i]!=a)if(fxo_gain(s,i,a,put))return -1;
        if(!on||s->period[i]!=t){
            n=fxo_pitch(t,&hi);
            /* The OPN FNUM high latch must be set before its low commit. */
            if(put((unsigned char)(0xa4+i),hi)||put((unsigned char)(0xa0+i),(unsigned char)n))return -1;
            s->period[i]=t;
        }
        if(!on&&put(0x28,(unsigned char)(0xf0|i)))return -1;
    }
    return fxo_noise(s,f,put);
}
#endif
