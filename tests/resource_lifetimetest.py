import struct,tempfile,subprocess,os
from pathlib import Path
with tempfile.TemporaryDirectory() as tmp:
 d=Path(tmp);b=bytearray(704);N=64
 w=lambda o,*v:struct.pack_into('<'+'H'*len(v),b,o,*v)
 b[:2]=b'MZ';w(24,64);w(60,N);b[N:N+2]=b'NE'
 for o,v in ((12,2),(14,2),(18,256),(22,1),(26,2),(28,2),(34,64),(36,80),(38,236),(50,4)):w(N+o,v)
 b[N+54]=2;w(N+64,30,5,0,16);w(N+72,0,0,1,16)
 w(N+80,0,0x800a,12,0,0)
 for i in range(12):
  w(N+90+12*i,512+16*i,16,0x10,0x8001+i,0,0)
  b[512+16*i:528+16*i]=bytes([i+1])*16
 w(N+234,0);b[N+236:N+242]=b'\x05RTEST';b[480:485]=bytes.fromhex('b8 2a 4c cd 21');(d/'data.exe').write_bytes(b)
 src=r'''
#include "w16.h"
#include <assert.h>
#include <stdio.h>
extern int host_live,host_fail_after;
u32 k_FindResource(u16,u16),k_LoadResource(u16,u16),k_GlobalLock(u16,u16),k_FreeResource(u16,u16),k_GlobalSize(u16,u16);
void rsrc_census(u16*,u32*);
static u16 find(u16 a,u16 i,u16 inst){wr16(a,0,10);wr16(a,2,0);wr16(a,4,i);wr16(a,6,0);wr16(a,8,inst);return k_FindResource(a,0);}
static u16 load(u16 a,u16 h,u16 inst){wr16(a,0,h);wr16(a,2,inst);return k_LoadResource(a,0);}
int main(int argc,char **argv){struct ne_module m;u16 h[12],s[12],a,i,j,n;u32 bytes;
 assert(argc==2&&!ne_open(&m,argv[1])&&!ne_load(&m));w16_mod=&m;assert(!seg_alloc(1,&a));
 for(i=0;i<12;i++){h[i]=find(a,i+1,m.dgroup);assert(h[i]);for(j=0;j<i;j++)assert(h[i]!=h[j]);}
 rsrc_census(&n,&bytes);assert(!n&&!bytes);
 host_fail_after=0;assert(!load(a,h[0],m.dgroup));host_fail_after=-1;
 for(i=0;i<12;i++){s[i]=load(a,h[i],m.dgroup);assert(s[i]);wr16(a,0,s[i]);assert(k_GlobalLock(a,0)==((u32)s[i]<<16)&&k_GlobalSize(a,0)==16);for(j=0;j<16;j++)assert(rd8(s[i],j)==i+1);}
 rsrc_census(&n,&bytes);assert(n==12&&bytes==192);
 assert(load(a,h[0],m.dgroup)==s[0]);wr16(a,0,s[0]);assert(k_FreeResource(a,0));assert(k_GlobalLock(a,0)==((u32)s[0]<<16));assert(!k_FreeResource(a,0));
 for(i=1;i<12;i++){wr16(a,0,s[i]);assert(!k_FreeResource(a,0));}
 rsrc_census(&n,&bytes);assert(!n&&!bytes);
 assert(find(a,1,m.dgroup)==h[0]);s[0]=load(a,h[0],m.dgroup);assert(s[0]&&rd8(s[0],15)==1);wr16(a,0,s[0]);assert(!k_FreeResource(a,0));
 seg_free(a);w16_mod=0;ne_free(&m);assert(!host_live);puts("12 independent resources: all bytes, same handle on reload, reference lifetime, allocation-failure recovery and zero leaks PASS");return 0;}
'''
 (d/'test.c').write_text(src)
 subprocess.run(['cc','-DW16_HOST','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-fsanitize=address,undefined','-fno-pie','-no-pie','-Isrc',str(d/'test.c'),*[f'src/{f}.c' for f in ('ne','mem','api','kernel','global','dlgtmpl')],'-o',str(d/'rtest')],check=True)
 subprocess.run([str(d/'rtest'),str(d/'data.exe')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
