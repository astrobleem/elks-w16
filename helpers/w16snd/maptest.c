#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "windows/SFX26K.H"
static unsigned char reg[256];static unsigned keys,n,fail;
static int put(unsigned char r,unsigned char v){
 if(++n==fail)return -1;
 assert(r==6||r==7||r==8||r==0x28||(r>=0x30&&r<=0x9e&&(r&3)!=3)||(r>=0xa0&&r<=0xa6&&(r&3)!=3)||(r>=0xb0&&r<=0xb2));
 if(r==0x28){if(v&0xf0)keys|=1<<(v&3);else keys&=~(1<<(v&3));}
 reg[r]=v;return 0;
}
int main(void){
 FXOPN s; FXSoundFrame f={1,1,6,{980,3,600,5,400,5,4,6}};
 unsigned i,b; unsigned char hi;
 assert(fxs_valid(&f)); assert(fxo_pitch(980,&hi)>0 && hi<64);
 fxo_init(&s,0xd6);assert(!fxo_render(&s,&f,put)); assert(keys==7 && reg[7]==((0xd6|1)&~8) && reg[8]>0);
 f.retrigger=0;b=n;assert(!fxo_render(&s,&f,put)&&n==b);
 f.reg[0]=500;assert(!fxo_render(&s,&f,put)&&n==b+2);
 assert(!fxo_mute(&s,put)&&keys==0&&reg[8]==0&&reg[7]==0xd6);
 for(i=0;i<3;i++)assert(reg[0x40+i]==127&&reg[0x4c+i]==127);
 for(i=1;i<110;i++){n=keys=0;fail=i;fxo_init(&s,0xd6);f.retrigger=1;fxo_render(&s,&f,put);fail=0;assert(!fxo_mute(&s,put)&&!keys&&!s.active&&!s.noise_live);}
 puts("26K_MAP_PASS 109 fault points, cached frame, three voices and mixer restore");return 0;
}
