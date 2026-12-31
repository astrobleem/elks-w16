#define W16_SFX_TEST 1
#include "../src/soundext.c"
#include <assert.h>
#include <stdio.h>

static void write_frame(u16 seg,const FXSoundFrame *f)
{
    int i;
    wr16(seg,0,f->cue);wr16(seg,2,f->retrigger);wr16(seg,4,f->ticks);
    for(i=0;i<8;i++) wr16(seg,6+i*2,f->reg[i]);
}
static unsigned reference(const FXSoundFrame *f)
{
    unsigned best=0,att=15,v,t;
    if(!fxs_valid(f))return 0xffff;
    if(!f->cue)return 0;
    for(v=0;v<4;v++){
        t=f->reg[v*2];
        if(v==3){
            if(t>7||f->reg[7]>=11)continue;
            if((t&3)==3)t=f->reg[4];else t=16U<<(t&3);
            t=(t>0&&t<=1023)?t*2:0;
        }else if(t>1023)t=0;
        if(t&&f->reg[v*2+1]<att){best=t;att=f->reg[v*2+1];}
    }
    return (best*32UL+1UL)/3UL;
}
static void check(u16 seg,FXSoundFrame *f)
{
    u16 ticks=0;
    write_frame(seg,f);
    assert(frame_divisor(seg,0,&ticks)==reference(f));
    assert(ticks==f->ticks);
}
int main(void)
{
    unsigned p,v,a,n,invalid=0;
    u16 seg;
    FXSoundFrame f;
    assert(!seg_alloc(2,&seg));
    f.cue=1;f.retrigger=0;f.ticks=6;
    for(v=0;v<4;v++){
        for(p=0;p<=1023;p++){
            for(a=0;a<=15;a++){
                unsigned i;for(i=0;i<8;i++)f.reg[i]=(i&1)?15:0xffff;
                f.reg[4]=p;
                if(v<3){f.reg[v*2]=p;f.reg[v*2+1]=a;check(seg,&f);}
                else for(n=0;n<=7;n++){f.reg[6]=n;f.reg[7]=a;check(seg,&f);}
            }
        }
    }
    for(v=0;v<8;v++){
        unsigned i;
        f.cue=1;f.retrigger=0;f.ticks=6;for(i=0;i<8;i++)f.reg[i]=(i&1)?15:0xffff;
        f.reg[v]=(v&1)?16:(v==6?8:1024);
        check(seg,&f);invalid++;
    }
    f.cue=0;f.retrigger=0;f.ticks=1;for(v=0;v<8;v++)f.reg[v]=(v&1)?15:0xffff;
    check(seg,&f);f.reg[1]=1;check(seg,&f);invalid++;f.reg[1]=15;
    f.cue=8;check(seg,&f);invalid++;f.cue=1;
    f.ticks=0;check(seg,&f);invalid++;f.ticks=7;check(seg,&f);invalid++;
    f.ticks=1;f.retrigger=2;check(seg,&f);invalid++;
    seg_free(seg);
    printf("W16SFX wire: 180224 single-voice/linked-noise cases, %u invalid frames, bounded mute verified\n",invalid);
    return 0;
}
