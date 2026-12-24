#!/usr/bin/env python3
"""Focused optional saved-DC allocation failure, lifetime and reuse check."""
from pathlib import Path
import os,re,subprocess,tempfile
root=Path(__file__).resolve().parents[1];g=(root/'src/gdi.c').read_text();b=(root/'src/bitmap.c').read_text();h=(root/'src/wapi.h').read_text()
def func(src,name):
 m=re.search(r'^(?:static )?(?:struct dc \*|u32 |u16 |void |int )'+name+r'\(',src,re.M);assert m,name
 a=src.index('{',m.start());e=a+1;n=1
 while n:n+=(src[e]=='{')-(src[e]=='}');e+=1
 return src[m.start():e]+'\n'
code='''#define W16_LAZY_UI
#include "w16.h"
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#undef AW
#define AW(n) args[(n)/2]
static u16 args[3];
#define MAXDC 6
#define HDC_BASE 0x200
#define DBASE 0xc00
#define ND 8
#define NB 16
#define BITMAP_LIMIT NB
#define DC_SAVE_DEPTH 4
#define MEMORY_SAVE_DEPTH 4
typedef unsigned GR_WINDOW_ID;typedef unsigned GR_GC_ID;
struct wnd;
'''+re.search(r'struct text_justify \{.*?\};',h,re.S)[0]+'\n'+re.search(r'struct dc \{.*?\n\};',h,re.S)[0]+'\n'+re.search(r'struct memory_dc \{.*?\};',b,re.S)[0]+'''
static struct dc dcs[MAXDC],*dc_saved[MAXDC];static u8 dc_saved_count[MAXDC];
static struct memory_dc memory[ND],*memory_saved[ND];static u8 memory_saved_count[ND];
static struct{int gc,known;}gcs[MAXDC];static int nocache;
#define GS(d) (&gcs[((d)->hdc-HDC_BASE)>>1])
static int left=-1,live;
static void *checked_calloc(unsigned n,unsigned size){void*p;if(!left)return 0;if(left>0)left--;p=calloc(n,size);if(p)live++;return p;}
static void checked_free(void*p){if(p){assert(live>0);live--;free(p);}}
#define calloc checked_calloc
#define free checked_free
void GrDestroyGC(unsigned gc){(void)gc;}
static struct dc *dc_get(u16 id){unsigned i=(id-HDC_BASE)>>1;return id>=HDC_BASE&&!(id&1)&&i<MAXDC&&dcs[i].used?&dcs[i]:0;}
static void release_bitmap(int i){(void)i;}
'''+''.join(func(b,n) for n in ('di','bitmap_savedc','bitmap_restoredc','bitmap_deletedc','bitmap_shutdown','bitmap_brushorg','bitmap_get_brushorg','bitmap_textmode','bitmap_get_textalign'))+''.join(func(g,n) for n in ('saved_object','g_SaveDC','g_RestoreDC','dc_release','g_SetBrushOrg','g_GetBrushOrg','g_SetTextAlign','g_GetTextAlign'))+'''
static u32 save(u16 h){args[0]=h;return g_SaveDC(0,0);}
static u32 restore(u16 h,i16 n){args[0]=n;args[1]=h;return g_RestoreDC(0,0);}
static u32 getorg(u16 h){args[0]=h;return g_GetBrushOrg(0,0);}
static u32 setorg(u16 h,i16 x,i16 y){args[0]=y;args[1]=x;args[2]=h;return g_SetBrushOrg(0,0);}
static u32 getalign(u16 h){args[0]=h;return g_GetTextAlign(0,0);}
static u32 setalign(u16 h,u16 value){args[0]=value;args[1]=h;return g_SetTextAlign(0,0);}
int main(void){
 unsigned i;struct dc old;struct memory_dc before;
 dcs[0].used=1;dcs[0].hdc=HDC_BASE;dcs[0].pen=42;old=dcs[0];
 left=0;assert(!save(HDC_BASE)&&!dc_saved_count[0]&&!dc_saved[0]&&!memcmp(&old,&dcs[0],sizeof old));
 left=-1;assert(save(HDC_BASE)==1&&live==1);dcs[0].pen=77;assert(saved_object(42));
 for(i=1;i<4;i++)assert(save(HDC_BASE)==i+1);assert(!save(HDC_BASE));
 assert(!restore(HDC_BASE,0)&&!restore(HDC_BASE,-5)&&live==1);
 assert(restore(HDC_BASE,1)&&dcs[0].pen==42&&!live&&!dc_saved_count[0]&&!dc_saved[0]);
 left=0;assert(!save(HDC_BASE));left=-1;assert(save(HDC_BASE));dc_release(HDC_BASE);assert(!live&&!dc_saved[0]&&!dc_saved_count[0]);
 dcs[0]=old;assert(!restore(HDC_BASE,-1));assert(save(HDC_BASE)==1);dc_release(HDC_BASE);assert(!live);
 memory[0].used=1;memory[0].pen=123;before=memory[0];
 left=0;assert(!save(DBASE)&&!memory_saved_count[0]&&!memory_saved[0]&&!memcmp(&before,&memory[0],sizeof before));
 left=-1;assert(save(DBASE)==1);memory[0].pen=321;assert(save(DBASE)==2);assert(restore(DBASE,-2));assert(!memcmp(&before,&memory[0],sizeof before)&&!live&&!memory_saved[0]);
 assert(save(DBASE));assert(bitmap_deletedc(DBASE)==1&&!live&&!memory_saved_count[0]);
 memory[0]=before;assert(!restore(DBASE,-1));assert(save(DBASE)==1);bitmap_shutdown();assert(!live&&!memory_saved[0]&&!memory_saved_count[0]);bitmap_shutdown();assert(!live);
 /* Full original simultaneous capacity and four-deep stacks, not a lower limit. */
 for(i=0;i<MAXDC;i++){dcs[i]=old;dcs[i].hdc=HDC_BASE+2*i;assert(save(HDC_BASE+2*i));}
 for(i=0;i<ND;i++){memory[i]=before;assert(save(DBASE+2*i));}
 assert(live==MAXDC+ND);for(i=0;i<MAXDC;i++)dc_release(HDC_BASE+2*i);bitmap_shutdown();assert(!live);
 /* Exact packed brush origin of each live DC, including signed values
  * already supported by W16 and both kinds of saved DC state. */
 memset(dcs,0,sizeof(dcs));memset(memory,0,sizeof(memory));
 dcs[0].used=dcs[1].used=1;dcs[0].hdc=HDC_BASE;dcs[1].hdc=HDC_BASE+2;
 memory[0].used=memory[1].used=1;
 assert(!getorg(HDC_BASE)&&!getorg(HDC_BASE+2)&&!getorg(DBASE)&&!getorg(DBASE+2));
 assert(!setorg(HDC_BASE,-32768,32767)&&!setorg(DBASE,32767,-32768));
 assert(getorg(HDC_BASE)==0x7fff8000UL&&getorg(DBASE)==0x80007fffUL);
 assert(!getorg(HDC_BASE+2)&&!getorg(DBASE+2));
 assert(!setorg(HDC_BASE+2,2,7)&&!setorg(DBASE+2,7,2));
 assert(getorg(HDC_BASE+2)==0x00070002UL&&getorg(DBASE+2)==0x00020007UL);
 assert(save(HDC_BASE)==1&&save(DBASE)==1);
 assert(setorg(HDC_BASE,3,4)==0x7fff8000UL&&setorg(DBASE,6,1)==0x80007fffUL);
 assert(getorg(HDC_BASE)==0x00040003UL&&getorg(DBASE)==0x00010006UL);
 assert(save(HDC_BASE)==2&&save(DBASE)==2);
 assert(setorg(HDC_BASE,1,5)==0x00040003UL&&setorg(DBASE,5,1)==0x00010006UL);
 assert(restore(HDC_BASE,-1)&&restore(DBASE,-1));
 assert(getorg(HDC_BASE)==0x00040003UL&&getorg(DBASE)==0x00010006UL);
 assert(restore(HDC_BASE,1)&&restore(DBASE,1));
 assert(getorg(HDC_BASE)==0x7fff8000UL&&getorg(DBASE)==0x80007fffUL);
 assert(!restore(HDC_BASE,-1)&&!restore(DBASE,-1));
 assert(getorg(HDC_BASE)==0x7fff8000UL&&getorg(DBASE)==0x80007fffUL);
 assert(!getorg(0)&&!getorg(HDC_BASE+1)&&!getorg(DBASE+1)&&!getorg(0xffff));
 /* Actual paired text-flag queries preserve all other current DC state. */
 {
  static const u16 horizontal[]={0,2,6},vertical[]={0,8,24};
  u16 expected=0,expectedm=0,f,other;
  unsigned x,y,k;
  assert(!getalign(HDC_BASE)&&!getalign(DBASE)&&!getalign(HDC_BASE+2)&&!getalign(DBASE+2));
  assert(!setalign(HDC_BASE+2,0xffff)&&!setalign(DBASE+2,0x8000));
  for(x=0;x<3;x++)for(y=0;y<3;y++)for(k=0;k<2;k++){
   f=horizontal[x]|vertical[y]|k;other=horizontal[2-x]|vertical[2-y]|(1-k);
   assert(setalign(HDC_BASE,f)==expected&&setalign(DBASE,other)==expectedm);
   expected=f;expectedm=other;old=dcs[0];before=memory[0];
   assert(getalign(HDC_BASE)==f&&getalign(DBASE)==other);
   assert(!memcmp(&old,&dcs[0],sizeof old)&&!memcmp(&before,&memory[0],sizeof before));
   assert(getalign(HDC_BASE+2)==0xffff&&getalign(DBASE+2)==0x8000);
  }
  assert(save(HDC_BASE)==1&&save(DBASE)==1);
  assert(setalign(HDC_BASE,1)==expected&&setalign(DBASE,6)==expectedm);
  assert(getalign(HDC_BASE)==1&&getalign(DBASE)==6);
  assert(save(HDC_BASE)==2&&save(DBASE)==2);
  assert(setalign(HDC_BASE,24)==1&&setalign(DBASE,26)==6);
  assert(restore(HDC_BASE,-1)&&restore(DBASE,-1));
  assert(getalign(HDC_BASE)==1&&getalign(DBASE)==6);
  assert(restore(HDC_BASE,1)&&restore(DBASE,1));
  assert(getalign(HDC_BASE)==expected&&getalign(DBASE)==expectedm);
  assert(!getalign(0)&&!getalign(HDC_BASE+1)&&!getalign(DBASE+1)&&!getalign(0xffff));
  args[0]=HDC_BASE;assert(!g_GetTextAlign(0,0xffff));
 }
 dc_release(HDC_BASE);assert(bitmap_deletedc(DBASE)==1);assert(!getorg(HDC_BASE)&&!getorg(DBASE));
 assert(!getalign(HDC_BASE)&&!getalign(DBASE));
 assert(getalign(HDC_BASE+2)==0xffff&&getalign(DBASE+2)==0x8000);
 assert(getorg(HDC_BASE+2)==0x00070002UL&&getorg(DBASE+2)==0x00020007UL);
 dc_release(HDC_BASE+2);bitmap_shutdown();assert(!live);
 return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'test.c').write_text(code)
 subprocess.run(['cc','-DW16_HOST','-I'+str(root/'src'),'-fsanitize=address,undefined','-fno-pie','-no-pie',str(p/'test.c'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
print('PASS: surface/memory SaveDC first-allocation failure, state/reference lifetime, depth, restore/delete/reuse/shutdown and full DC capacity; independent brush origins and restored text alignment values')
