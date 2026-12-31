/* Bounded far-owned bitmaps and memory DCs. Unsupported raster operations
 * fail; screen capture commits only after a complete negotiated snapshot. */
#include <string.h>
#include <stdlib.h>
#include "wapi.h"
#if W16_NATIVE_OVL >= 3 && !defined(W16_HOST)
#define u_LoadBitmap w16_asset_u_LoadBitmap
#define g_SetBitmapDimension w16_asset_g_SetBitmapDimension
#define g_CreateBitmapIndirect w16_asset_g_CreateBitmapIndirect
#define g_GetBitmapDimension w16_asset_g_GetBitmapDimension
#define g_SetStretchBltMode w16_asset_g_SetStretchBltMode
#define g_StretchBlt w16_asset_g_StretchBlt
#define g_GetDIBits w16_asset_g_GetDIBits
#define g_CreateDIBitmap w16_asset_g_CreateDIBitmap
#define g_SetDIBitsToDevice w16_asset_g_SetDIBitsToDevice
#endif
#include "polygon.h"
#include "dib.h"
#define BBASE 0x0a00
#define DBASE 0x0c00
#define NB 16
#define DEFAULT_BITMAP 0x0aff
#include "bitmap-storage.h"
#if W16_RM_RESOURCE_BITMAPS
#define BITMAP_LIMIT 96
/* The resource profile keeps more live sprite and mask DCs. */
#define ND 40
#define DDB_HEIGHT_LIMIT 2048
#else
#define BITMAP_LIMIT NB
#define ND 8
#define DDB_HEIGHT_LIMIT 480
#define bitmap_writable(b) 1
#endif
/* The compact build spends near heap only on live handles. The normal
 * runtime retains its preallocated table and allocation behavior. */
#ifdef W16_LAZY_BITMAPS
static struct bitmap *bitmaps[BITMAP_LIMIT];
#define BITMAP(i) (*bitmaps[(i)])
#define BITMAP_PRESENT(i) (bitmaps[(i)]!=0)
static int bitmap_slot(void)
{
 int i;
 for(i=0;i<BITMAP_LIMIT&&bitmaps[i];i++);
 if(i==BITMAP_LIMIT||!(bitmaps[i]=calloc(1,sizeof(*bitmaps[i]))))return -1;
 return i;
}
#else
static struct bitmap bitmaps[BITMAP_LIMIT];
#define BITMAP(i) bitmaps[(i)]
#define BITMAP_PRESENT(i) (BITMAP(i).used!=0)
static int bitmap_slot(void)
{
 int i;
 for(i=0;i<BITMAP_LIMIT&&BITMAP_PRESENT(i);i++);
 return i<BITMAP_LIMIT?i:-1;
}
#endif
struct memory_dc {u16 bitmap,pen,brush,font,palette,bkmode,textalign;struct text_justify justify;u8 used,stretchmode,rop2;i16 brushx,brushy,curx,cury,wx,wy,vx,vy;u32 textcolor,bkcolor;};
static struct memory_dc memory[ND];
#define MEMORY_SAVE_DEPTH 4
#ifdef W16_LAZY_UI
static struct memory_dc *memory_saved[ND];
#else
static struct memory_dc memory_saved[ND][MEMORY_SAVE_DEPTH];
#endif
static u8 memory_saved_count[ND];
static int bi(u16 h){u16 n=(h-BBASE)/2;return h>=BBASE&&!(h&1)&&n<BITMAP_LIMIT&&BITMAP_PRESENT(n)&&BITMAP(n).used?n:-1;}
static int di(u16 h){u16 n=(h-DBASE)/2;return h>=DBASE&&!(h&1)&&n<ND&&memory[n].used?n:-1;}
struct text_justify *bitmap_justification(u16 h)
{int m=di(h);return m<0?0:&memory[m].justify;}
u32 bitmap_current_position(u16 h)
{int m=di(h);return m<0?0:(u16)memory[m].curx|((u32)(u16)memory[m].cury<<16);}
static int bitmap_referenced(u16 h,int exclude)
{
 int i,j;
 if(h==DEFAULT_BITMAP)return 0;
 for(i=0;i<ND;i++)if(i!=exclude&&memory[i].used){
  if(memory[i].bitmap==h)return 1;
  for(j=0;j<memory_saved_count[i];j++)if(memory_saved[i][j].bitmap==h)return 1;
 }
 return 0;
}
u32 bitmap_origin(u16 h,int set,int viewport,i16 x,i16 y)
{
 int m=di(h);i16 *px,*py;u32 old;if(m<0)return 0;
 px=viewport?&memory[m].vx:&memory[m].wx;py=viewport?&memory[m].vy:&memory[m].wy;
 old=(u16)*px|((u32)(u16)*py<<16);if(set){*px=x;*py=y;}return old;
}
static int memory_point(int m,int*x,int*y)
{
 long a=(long)*x-memory[m].wx+memory[m].vx,b=(long)*y-memory[m].wy+memory[m].vy;
 if(a< -32768L||a>32767L||b< -32768L||b>32767L)return 0;
 *x=a;*y=b;return 1;
}
u16 bitmap_savedc(u16 h)
{
 int i=di(h),n;if(i<0)return 0;n=memory_saved_count[i];
 if(n==MEMORY_SAVE_DEPTH)return 0;
#ifdef W16_LAZY_UI
 if(!memory_saved[i] && !(memory_saved[i]=calloc(MEMORY_SAVE_DEPTH,sizeof(*memory_saved[i]))))return 0;
#endif
 memory_saved[i][n]=memory[i];memory_saved_count[i]++;return n+1;
}
u16 bitmap_restoredc(u16 h,i16 level)
{
 int i=di(h),target;if(i<0)return 0;
 target=level<0?(long)memory_saved_count[i]+level:(long)level-1;
 if(!level||target<0||target>=memory_saved_count[i])return 0;
 memory[i]=memory_saved[i][target];memory_saved_count[i]=target;
#ifdef W16_LAZY_UI
 if(!target){free(memory_saved[i]);memory_saved[i]=0;}
#endif
 return 1;
}
u16 bitmap_rop2(u16 h,u16 mode)
{
 int i=di(h);u16 old;if(i<0)return 0;old=memory[i].rop2;
 if(mode>=1&&mode<=16)memory[i].rop2=mode;return old;
}
u16 bitmap_object(u16 h,u16 type,u16 object)
{
 int i=di(h);u16 *slot,old;if(i<0)return 0;
 slot=type==1?&memory[i].pen:type==2?&memory[i].brush:type==3?&memory[i].font:type==5?&memory[i].palette:0;
 if(!slot)return 0;old=*slot;if(object)*slot=object;return old;
}
int bitmap_object_used(u16 object)
{
 int i,j;
 for(i=0;i<ND;i++)if(memory[i].used){
  if(memory[i].pen==object||memory[i].brush==object||memory[i].font==object||memory[i].palette==object)return 1;
  for(j=0;j<memory_saved_count[i];j++)
   if(memory_saved[i][j].pen==object||memory_saved[i][j].brush==object||memory_saved[i][j].font==object||memory_saved[i][j].palette==object)return 1;
 }
 return 0;
}
static void release_pixels(struct bitmap*b)
{int j;
#if W16_RM_RESOURCE_BITMAPS
 if(bitmap_asset(b))return;
#endif
 for(j=0;j<BITMAP_BANKS;j++)if(b->bank[j]){seg_free(b->bank[j]);b->bank[j]=0;}}
static void release_bitmap(int i){
#ifdef W16_LAZY_BITMAPS
 if(!BITMAP_PRESENT(i))return;
#endif
 struct bitmap *b=&BITMAP(i);
 release_pixels(b);
#if W16_RM_RESOURCE_BITMAPS
 if(b->palette&&!asset_palette_shared(b->palette))free(b->palette);
#endif
#ifdef W16_LAZY_BITMAPS
 free(b);bitmaps[i]=0;
#else
 memset(b,0,sizeof(*b));
#endif
}
static int allocate_pixels(struct bitmap*b,u32 bytes)
{
 int j;u16 n,seg;
 if(!bytes||bytes>BITMAP_BANKS*BITMAP_BANK_BYTES)return 0;
 for(j=0;bytes;j++){
  n=bytes>BITMAP_BANK_BYTES?BITMAP_BANK_BYTES:(u16)bytes;
  if(seg_alloc((n+15)/16,&seg)){release_pixels(b);return 0;}
  b->bank[j]=seg;
  fzero(b->bank[j],0,n);bytes-=n;
 }
 return 1;
}
static void bitmap_write(struct bitmap*b,u32 at,const u8*src,u16 n)
{
 u16 off,part;unsigned bank;
 while(n){
  bank=(unsigned)(at/BITMAP_BANK_BYTES);off=(u16)(at%BITMAP_BANK_BYTES);
  part=(u16)(BITMAP_BANK_BYTES-off);if(part>n)part=n;
  fcopy_out(b->bank[bank],off,src,part);src+=part;at+=part;n-=part;
 }
}
void bitmap_shutdown(void){int i;
#ifdef W16_LAZY_UI
 for(i=0;i<ND;i++){free(memory_saved[i]);memory_saved[i]=0;}
#endif
for(i=0;i<BITMAP_LIMIT;i++)release_bitmap(i);
#if W16_RM_RESOURCE_BITMAPS
 asset_shutdown();
#endif
 memset(memory,0,sizeof(memory));memset(memory_saved_count,0,sizeof(memory_saved_count));}
/* Clipboard transfer/release is refused while a live or saved DC selects it. */
int bitmap_clipboard(u16 h,int release)
{int i=bi(h);if(i<0||bitmap_referenced(h,-1))return 0;if(release)release_bitmap(i);return 1;}
int bitmap_delete(u16 h){int i=bi(h);if(i<0)return -1;if(bitmap_referenced(h,-1))return 0;release_bitmap(i);return 1;}
int bitmap_deletedc(u16 h){int i=di(h);if(i<0)return -1;
#ifdef W16_LAZY_UI
 free(memory_saved[i]);memory_saved[i]=0;
#endif
memset(&memory[i],0,sizeof(memory[i]));memory_saved_count[i]=0;return 1;}
u16 bitmap_select(u16 dc,u16 h){int i=di(dc),j=bi(h);u16 old;if(i<0||(j<0&&h!=DEFAULT_BITMAP))return 0;if(bitmap_referenced(h,i))return 0;old=memory[i].bitmap;memory[i].bitmap=h;return old;}
u32 g_CreateCompatibleDC(u16 ss,u16 ap){u16 src=AW(0);int i;if(src&&!dc_get(src)&&di(src)<0)return 0;for(i=0;i<ND&&memory[i].used;i++);if(i==ND)return 0;memory_saved_count[i]=0;memory[i].wx=memory[i].wy=memory[i].vx=memory[i].vy=0;memory[i].used=1;memory[i].bkmode=2;memory[i].textalign=0;memory[i].rop2=13;memory[i].stretchmode=1;memory[i].pen=0x030e;memory[i].brush=0x0300;memory[i].font=0x031a;memory[i].palette=0x031e;memory[i].bitmap=DEFAULT_BITMAP;memory[i].bkcolor=0xffffffUL;return DBASE+2*i;}
/* SkiFree's protected-mode scratch DDBs need a longer axis. Real-mode
 * defaults retain the small atlas limit; the compact WEP profile can
 * already use taller bitmaps. All profiles share the byte/bank cap. */
static int ddb_oversize(u16 w,u16 h)
{
 return w16_pm ? w>4096||h>4096 : w>640||h>DDB_HEIGHT_LIMIT;
}
/* All owned pixels use bounded far storage, never the server near heap. */
static int allocate_bitmap(u16 w,u16 h,u16 bpp)
{
 int i;u16 stride=((w*bpp+15)/16)*2;
 if(!w||!h||ddb_oversize(w,h)||(bpp!=1&&bpp!=4))return -1;
 i=bitmap_slot();if(i<0)return -1;
#if W16_RM_RESOURCE_BITMAPS
 if(bpp==4&&!(BITMAP(i).palette=calloc(16,sizeof(struct dib_rgb)))){release_bitmap(i);return -1;}
#endif
 if(!allocate_pixels(&BITMAP(i),(u32)stride*h)){release_bitmap(i);return -1;}
 BITMAP(i).w=w;BITMAP(i).h=h;BITMAP(i).stride=stride;BITMAP(i).bpp=bpp;
 return i;
}
#if !W16_RM_RESOURCE_BITMAPS
static u8 bitmap_byte(struct bitmap*b,u32 at)
{
#if W16_RM_RESOURCE_BITMAPS
 if(bitmap_asset(b))return asset_read(b,at);
#endif
 return rd8(b->bank[(unsigned)(at/BITMAP_BANK_BYTES)],(u16)(at%BITMAP_BANK_BYTES));
}
#endif
static u8 bitmap_index(struct bitmap*b,u16 x,u16 y)
{
 u32 at=(u32)y*b->stride+(b->bpp==1?x/8:x/2);
 u8 v=bitmap_byte(b,at);
 return b->bpp==1?(v>>(7-(x&7)))&1:(v>>((x&1)?0:4))&15;
}
#if !W16_RM_RESOURCE_BITMAPS
static void bitmap_put(struct bitmap*b,u16 x,u16 y,u8 index)
{
 u32 at=(u32)y*b->stride+(b->bpp==1?x/8:x/2);
 u16 seg=b->bank[(unsigned)(at/BITMAP_BANK_BYTES)],off=(u16)(at%BITMAP_BANK_BYTES);
 u8 shift=b->bpp==1?7-(x&7):(x&1)?0:4;
 u8 mask=(b->bpp==1?1:15)<<shift;
 wr8(seg,off,(rd8(seg,off)&~mask)|(index<<shift));
}
static u32 bitmap_rgb(struct bitmap*b,u8 index)
{struct dib_rgb*c;if(b->bpp==1)return index?0xffffffUL:0;c=&b->palette[index];
 return (u32)c->r|((u32)c->g<<8)|((u32)c->b<<16);}
static u8 bitmap_nearest(struct bitmap*b,u32 rgb)
{
 long closest=0x7fffffffL,dr,dg,db,dist;u32 c;u8 i,best=0;
 /* Usual Win16 colors are exact palette entries; avoid 32-bit multiplies. */
 for(i=0;i<(b->bpp==1?2:16);i++)if(bitmap_rgb(b,i)==(rgb&0xffffffUL))return i;
 for(i=0;i<(b->bpp==1?2:16);i++){
  c=bitmap_rgb(b,i);dr=(long)(rgb&255)-(long)(c&255);dg=(long)((rgb>>8)&255)-(long)((c>>8)&255);db=(long)((rgb>>16)&255)-(long)((c>>16)&255);
  dist=dr*dr+dg*dg+db*db;if(dist<closest){closest=dist;best=i;}
 }return best;
}
#endif
/* Menu bitmaps borrow ordinary application-owned DDB handles.  Draw into
 * USER's scratch GC without allocating another DC, selecting the bitmap or
 * changing the application's bitmap pixels.  Monochrome labels use the
 * row's current menu foreground/background (including keyboard highlight). */
int bitmap_menu_size(u16 h,int *w,int *height)
{
 int b=bi(h);if(b<0)return 0;
 *w=BITMAP(b).w;*height=BITMAP(b).h;return 1;
}
/* Copy one clipped solid span. Preserve partial edge bytes and padding.
 * Bulk writes use the existing bounded far-bank copier rather than per-pixel
 * read/modify/write, particularly important on real 8088 machines. */
static void bitmap_solid_span(struct bitmap *b,int x,int end,int y,u8 index)
{
 u8 bytes[64],fill;int unit=b->bpp==1?8:2,whole;u32 at;u16 n;
 if(y<0||y>=(int)b->h||end<=0||x>=(int)b->w)return;
 if(x<0)x=0;if(end>(int)b->w)end=b->w;
 if(x>=end)return;
 while(x<end&&(x&(unit-1)))bitmap_put(b,x++,y,index);
 whole=(end-x)/unit;
 if(whole){
   fill=b->bpp==1?(index?255:0):(u8)(index*17);
   memset(bytes,fill,sizeof(bytes));
   at=(u32)y*b->stride+x/unit;
   while(whole){n=whole>(int)sizeof(bytes)?sizeof(bytes):(u16)whole;
     bitmap_write(b,at,bytes,n);at+=n;x+=n*unit;whole-=n;}
 }
 while(x<end)bitmap_put(b,x++,y,index);
}
/* ExtTextOut with zero glyphs and ETO_OPAQUE fills the supplied logical
 * rectangle with the DC background, regardless of BkMode, brush or ROP2.
 * Map and clip endpoints in wide arithmetic before touching owned pixels. */
int bitmap_opaque_rect(u16 h,int l,int t,int r,int b)
{
 int m=di(h),i,y;long left=l,top=t,right=r,bottom=b,q;u8 color;
 struct bitmap *bm;
 if(m<0||(i=bi(memory[m].bitmap))<0)return 0;
 bm=&BITMAP(i);
 if(left>right){q=left;left=right;right=q;}
 if(top>bottom){q=top;top=bottom;bottom=q;}
 left+=(long)memory[m].vx-memory[m].wx;right+=(long)memory[m].vx-memory[m].wx;
 top+=(long)memory[m].vy-memory[m].wy;bottom+=(long)memory[m].vy-memory[m].wy;
 if(left<0)left=0;if(top<0)top=0;
 if(right>bm->w)right=bm->w;if(bottom>bm->h)bottom=bm->h;
 if(left>=right||top>=bottom)return 1;
 if(!bitmap_writable(bm))return 0;
 color=bitmap_nearest(bm,memory[m].bkcolor);
 for(y=(int)top;y<bottom;y++)bitmap_solid_span(bm,(int)left,(int)right,y,color);
 return 1;
}
int bitmap_patblt(u16 h,i16 x,i16 y,i16 w,i16 height,u32 rop,u32 color,u16 style,int nullbrush)
{
 int m=di(h),i,row,col;u8 index=0,mask;struct bitmap*b;
 long l=x,t=y,r,bot,ww=w,hh=height;
 if(m<0||(i=bi(memory[m].bitmap))<0)return 0;b=&BITMAP(i);
 if(rop!=0x00f00021UL&&rop!=0x005a0049UL&&rop!=0x00550009UL&&rop!=0x00000042UL&&rop!=0x00ff0062UL)return 0;
 if(rop==0x00f00021UL||rop==0x005a0049UL){
  if(nullbrush)return 1;if(style!=0)return 0;index=bitmap_nearest(b,color);
 }
 l-=memory[m].wx;l+=memory[m].vx;t-=memory[m].wy;t+=memory[m].vy;
 if(ww<0){l+=ww;ww=-ww;}if(hh<0){t+=hh;hh=-hh;}r=l+ww;bot=t+hh;
 if(l<0)l=0;if(t<0)t=0;if(r>b->w)r=b->w;if(bot>b->h)bot=b->h;
 if(r>l&&bot>t&&!bitmap_writable(b))return 0;
 mask=b->bpp==1?1:15;
 if(rop==0x00ff0062UL)index=mask;
 if(rop==0x00f00021UL||rop==0x00000042UL||rop==0x00ff0062UL){
  for(row=t;row<bot;row++)bitmap_solid_span(b,(int)l,(int)r,row,index);
  return 1;
 }
 for(row=t;row<bot;row++)for(col=l;col<r;col++){
  u8 out=index;
  if(rop==0x00550009UL)out=bitmap_index(b,col,row)^mask;
  else if(rop==0x005a0049UL)out=bitmap_index(b,col,row)^index;
  bitmap_put(b,col,row,out);
 }
 return 1;
}

/* Bound and retain the original edges before clipping to the selected DDB.
 * The DDB checker starts on odd pixel parity. */
static void bitmap_focus_edge(struct bitmap *b,int fixed,int n,int end,int across)
{
 int limit=across?b->w:b->h;u8 mask=b->bpp==1?1:15;
 if(n<0)n=0;
 if(end>limit)end=limit;
 if(!((fixed^n)&1))n++;
 for(;n<end;n+=2){
  int x=across?n:fixed,y=across?fixed:n;
  bitmap_put(b,x,y,bitmap_index(b,x,y)^mask);
 }
}
void bitmap_focus_rect(u16 h,int l,int t,int r,int b)
{
 int m=di(h),i,w,ht;struct bitmap *bm;
 if(m<0||(i=bi(memory[m].bitmap))<0)return;
 bm=&BITMAP(i);w=bm->w;ht=bm->h;
 if(!memory_point(m,&l,&t)||!memory_point(m,&r,&b)||!bitmap_writable(bm)||
    r<=0||b<=0||l>=w||t>=ht)return;
 if(t>=0)bitmap_focus_edge(bm,t,l,r,1);
 if(b-1!=t&&b<=ht)bitmap_focus_edge(bm,b-1,l,r,1);
 if(l>=0)bitmap_focus_edge(bm,l,t+1,b-1,0);
 if(r-1!=l&&r<=w)bitmap_focus_edge(bm,r-1,t+1,b-1,0);
}
static void memory_rop_pixel(struct bitmap*b,int x,int y,u8 source,u8 rop)
{
 u8 dst,result=0,bit,table=rop-1;
 if(x<0||y<0||x>=b->w||y>=b->h)return;
 if(rop==13){bitmap_put(b,x,y,source);return;}
 dst=bitmap_index(b,x,y);
 for(bit=0;bit<(b->bpp==1?1:4);bit++)
  result|=((table>>((((source>>bit)&1)<<1)|((dst>>bit)&1)))&1)<<bit;
 bitmap_put(b,x,y,result);
}
u32 bitmap_moveto(u16 h,i16 x,i16 y)
{
 int m=di(h);u32 old;if(m<0)return 0;
 old=(u16)memory[m].curx|((u32)(u16)memory[m].cury<<16);
 memory[m].curx=x;memory[m].cury=y;return old;
}
int bitmap_lineto(u16 h,i16 x,i16 y,u32 color,u16 style,u16 width,int nullpen)
{
 int m=di(h),i,ax,ay,bx=x,by=y;long xx,yy,dx,dy,err,e2,sx,sy;u8 index;struct bitmap*b;
 if(m<0||(i=bi(memory[m].bitmap))<0)return 0;
 if(!nullpen&&(style!=0||width>1))return 0;
 b=&BITMAP(i);index=bitmap_nearest(b,color);
 ax=memory[m].curx;ay=memory[m].cury;
 if(!memory_point(m,&ax,&ay)||!memory_point(m,&bx,&by))return 0;
 if(!nullpen&&(ax!=bx||ay!=by)&&!bitmap_writable(b))return 0;
 memory[m].curx=x;memory[m].cury=y;x=bx;y=by;
 xx=ax;yy=ay;dx=(long)x-xx;dy=(long)y-yy;
 sx=dx<0?-1:1;sy=dy<0?-1:1;if(dx<0)dx=-dx;if(dy>0)dy=-dy;err=dx+dy;
 if(!nullpen)while(xx!=x||yy!=y){
  memory_rop_pixel(b,(int)xx,(int)yy,index,memory[m].rop2);
  e2=2*err;if(e2>=dy){err+=dy;xx+=sx;}if(e2<=dx){err+=dx;yy+=sy;}
 }
 return 1;
}
struct polygon_memory {
 struct bitmap *b;u8 pen,brush,rop,gray;i16 brushx,brushy;
#if W16_RM_PATTERN_BRUSH >= 4
 const struct polygon_brush *tile;u8 colors[2];
#endif
};
static void polygon_memory_span(void *ctx,int x,int y,int width,int kind)
{
 struct polygon_memory *s=ctx;int end=x+width;
#if W16_RM_PATTERN_BRUSH >= 4
 if(kind==1&&s->tile){
  int px=((long)x-s->brushx)%s->tile->w,py=((long)y-s->brushy)%s->tile->h;
  u16 row;
  if(px<0)px+=s->tile->w;if(py<0)py+=s->tile->h;
  row=s->tile->rows[py];
  for(;x<end;x++){
   memory_rop_pixel(s->b,x,y,s->colors[(row>>(15-px))&1],s->rop);
   if(++px==s->tile->w)px=0;
  }
  return;
 }
#endif
 if(s->rop==13 && !(kind==1&&s->gray)){
  bitmap_solid_span(s->b,x,end,y,kind==2?s->pen:s->brush);return;
 }
 for(;x<end;x++){
  u8 color=kind==2?s->pen:s->brush;
  if(kind==1&&s->gray)color=(s->gray>>((((unsigned)y-s->brushy)&1)*2+(((unsigned)x-s->brushx)&1)))&1;
  memory_rop_pixel(s->b,x,y,color,s->rop);
 }
}
#if W16_RM_PATTERN_BRUSH >= 4
static int bitmap_polygon_impl(u16 h,struct poly_point*p,int n,u32 pen,int stroke,u32 brush,int nb,
                               const struct polygon_brush *tile)
#else
int bitmap_polygon(u16 h,struct poly_point*p,int n,u32 pen,int stroke,u32 brush,int nb)
#endif
{
 int m=di(h),b,i,arc=n==OVAL_ARC,count=arc?4:n<0?-n:n;struct polygon_memory out;
 if(m<0||(b=bi(memory[m].bitmap))<0)return 0;
 for(i=0;i<(count?count:2);i++)if(!memory_point(m,&p[i].x,&p[i].y))return 0;
 out.b=&BITMAP(b);if((stroke||!nb)&&!bitmap_writable(out.b))return 0;out.pen=bitmap_nearest(out.b,pen);
 out.brush=bitmap_nearest(out.b,brush);out.rop=memory[m].rop2;
#if W16_RM_PATTERN_BRUSH >= 4
 out.tile=tile;
 if(tile){out.colors[0]=bitmap_nearest(out.b,tile->colors[0]);out.colors[1]=bitmap_nearest(out.b,tile->colors[1]);}
#endif
 /* Stock gray brushes realize as 2x2 stipples on monochrome targets, not
  * nearest black/white. Paintbrush uses DKGRAY_BRUSH for its spray mask. */
 out.gray=0;out.brushx=memory[m].brushx;out.brushy=memory[m].brushy;
 if(out.b->bpp==1)switch(memory[m].brush){
  case 0x0302:out.gray=13;break; /* LTGRAY: rows 01,11 (LSB first) */
  case 0x0304:out.gray=6;break;  /* GRAY:   rows 10,01 */
  case 0x0306:out.gray=1;break;  /* DKGRAY: rows 01,00 */
 }
 if(arc)return arc_raster(p,out.b->w,out.b->h,stroke,polygon_memory_span,&out);
 return n?polygon_raster(p,n,out.b->w,out.b->h,stroke,!nb,polygon_memory_span,&out):

          oval_raster(p,out.b->w,out.b->h,stroke,!nb,polygon_memory_span,&out);
}
#if W16_RM_PATTERN_BRUSH >= 4
int bitmap_polygon(u16 h,struct poly_point*p,int n,u32 pen,int stroke,u32 brush,int nb)
{
 return bitmap_polygon_impl(h,p,n,pen,stroke,brush,nb,0);
}
int bitmap_pattern_polygon(u16 h,struct poly_point*p,int n,u32 pen,int stroke,const struct polygon_brush *tile)
{
 return bitmap_polygon_impl(h,p,n,pen,stroke,0,0,tile);
}
#endif
int bitmap_rectangle(u16 h,i16 l,i16 t,i16 r,i16 bot,u32 pen,u16 ps,u16 pw,int np,u32 brush,u16 bs,int nb)
{
 int m=di(h),i,x,y,x0,y0,x1,y1;u8 pi,bindex;struct bitmap*b;
 if(m<0||(i=bi(memory[m].bitmap))<0||r<=l||bot<=t)return 0;
 if((!np&&(ps!=0||pw>1))||(!nb&&bs!=0))return 0;
 x0=l;y0=t;x1=r;y1=bot;
 if(!memory_point(m,&x0,&y0)||!memory_point(m,&x1,&y1))return 0;
 l=x0;t=y0;r=x1;bot=y1;
 b=&BITMAP(i);pi=bitmap_nearest(b,pen);bindex=bitmap_nearest(b,brush);
 x0=l<0?0:l;y0=t<0?0:t;x1=(long)r>b->w?b->w:r;y1=(long)bot>b->h?b->h:bot;
 if((!np||!nb)&&x0<x1&&y0<y1&&!bitmap_writable(b))return 0;
 for(y=y0;y<y1;y++)for(x=x0;x<x1;x++){
  int edge=x==l||x==(long)r-1||y==t||y==(long)bot-1;
  if(!np&&edge)memory_rop_pixel(b,x,y,pi,memory[m].rop2);
  else if(!nb)memory_rop_pixel(b,x,y,bindex,memory[m].rop2);
 }
 return 1;
}
/* Memory DC geometry. The stock default has a 1x1 logical surface;
 * this query does not create or read any pixels. */
int bitmap_rect_visible(u16 h,int l,int t,int r,int b)
{
 int m=di(h),i,w=1,height=1;
 if(m<0||l>=r||t>=b||!memory_point(m,&l,&t)||!memory_point(m,&r,&b))return 0;
 if(memory[m].bitmap!=DEFAULT_BITMAP){
  i=bi(memory[m].bitmap);if(i<0)return 0;
  w=BITMAP(i).w;height=BITMAP(i).h;
 }
 return r>0&&b>0&&l<w&&t<height;
}
/* Both native memory pixel operations use the same checked logical
 * origin translation and selected bitmap/device bounds. */
static struct bitmap *mapped_pixel(u16 h,int *x,int *y)
{
 int m=di(h),i;struct bitmap *b;
 if(m<0||(i=bi(memory[m].bitmap))<0||!memory_point(m,x,y))return 0;
 b=&BITMAP(i);
 return *x>=0&&*y>=0&&*x<b->w&&*y<b->h?b:0;
}
u32 bitmap_getpixel(u16 h,int x,int y)
{
 struct bitmap *b=mapped_pixel(h,&x,&y);
 if(!b)return 0xffffffffUL;
 return bitmap_rgb(b,bitmap_index(b,x,y));
}
u32 bitmap_setpixel(u16 h,int x,int y,u32 rgb)
{
 struct bitmap *b;u8 index;
 if((rgb&0xff000000UL)||!(b=mapped_pixel(h,&x,&y))||!bitmap_writable(b))return 0xffffffffUL;
 index=bitmap_nearest(b,rgb);bitmap_put(b,x,y,index);return bitmap_rgb(b,index);
}
u32 bitmap_getcolor(u16 h,int bk)
{
 int m=di(h);if(m<0)return 0xffffffffUL;
 return bk?memory[m].bkcolor:memory[m].textcolor;
}
u32 bitmap_setcolor(u16 h,u32 rgb,int bk)
{
 int m=di(h);u32 old;if(m<0||(rgb&0xff000000UL))return 0xffffffffUL;
 old=bk?memory[m].bkcolor:memory[m].textcolor;if(bk)memory[m].bkcolor=rgb;else memory[m].textcolor=rgb;return old;
}
struct resource {struct ne_module *module;u32 off;u16 len;};
static int read_bitmap(void *ctx,u32 off,void *dst,u16 n){struct resource*r=ctx;if(off>r->len||n>r->len-off||r->off+off<r->off)return 0;return ne_read(r->module,r->off+off,dst,n)==0;}
#if W16_RM_RLE4
static void put_rle4_pixel(void *out,u16 x,u16 y,u8 index)
{ bitmap_put(out,x,y,index); }
#endif
/* Legacy OEM scroll arrows. Draw an independent monochrome pictogram at
 * the dimensions used by the corresponding display family; do not borrow
 * proprietary bitmap payloads. Each successful load owns a genuine DDB. */
static u16 old_arrow_bitmap(u16 id)
{
 GR_SCREEN_INFO si;u16 w,h,x,y,tip,base,tail,half,shaft;int i;
 if(id!=32762u&&id!=32763u)return 0;
 memset(&si,0,sizeof(si));GrGetScreenInfo(&si);
 if(si.cols<=0||si.rows<=0)return 0;
 if(si.rows>=400){w=15;h=15;}
 else if(si.rows>=300){w=20;h=13;}
 else {w=23;h=9;}
 i=allocate_bitmap(w,h,1);if(i<0)return 0;
 tip=w/5;base=(3*w)/5;tail=w-1-tip;half=h/3;shaft=h>=13?1:0;
 for(y=0;y<h;y++){
  u16 dy=y>h/2?y-h/2:h/2-y;
  u16 start=tip+(dy*(base-tip)+half-1)/half;
  for(x=0;x<w;x++){
   u16 nx=id==32762u?x:w-1-x;
   int ink=(dy<=half&&nx>=start&&nx<=base)||
           (dy<=shaft&&nx>=base&&nx<=tail);
   bitmap_put(&BITMAP(i),x,y,!ink);
  }
 }
 BITMAP(i).used=1;return BBASE+2*i;
}
/* Early Windows RT_BITMAP: type 2 followed by a 14-byte BITMAP and
 * top-down, word-aligned scan lines. Only handle small, inline 1bpp data.
 * The packed rows already match our owned device bitmap storage. */
static u16 load_mono_ddb(struct resource *r)
{
 u16 hdr[8],width,height,stride,y;
 u8 row[32];
 int i;
 if(!read_bitmap(r,0,hdr,sizeof hdr) || hdr[0]!=2 || hdr[1] ||
    hdr[5]!=0x0101 || hdr[6] || hdr[7])return 0;
 width=hdr[2];height=hdr[3];stride=hdr[4];
 if(!width || width>sizeof(row)*8 || !height || height>200 ||
    stride!=((width+15)/16)*2 || sizeof hdr+(u32)stride*height>r->len)return 0;
 i=allocate_bitmap(width,height,1);if(i<0)return 0;
 for(y=0;y<height;y++){
  if(!read_bitmap(r,sizeof hdr+y*stride,row,stride)){release_bitmap(i);return 0;}
  bitmap_write(&BITMAP(i),y*stride,row,stride);
 }
 BITMAP(i).used=1;
 return BBASE+2*i;
}

u32 u_LoadBitmap(u16 ss,u16 ap)
{
 struct resource r;struct dib_info d;char name[34];u16 id,x,y,n,j,bpp;u8 pixels[32];int i;
#if W16_RM_RLE4
 int rle=0;
#endif
 if(ap>0xfffau)return 0;
 if(!AW(4))return AW(2)?0:old_arrow_bitmap(AW(0));
 r.module=task_instance_module(AW(4));if(!r.module)return 0;
 res_name(AW(0),AW(2),name,&id);
 if(ne_res_find(r.module,2,name[0]?name:0,id,&r.off,&r.len))return 0;
 if(!dib_open(&d,read_bitmap,&r,r.len)){
#if W16_RM_RLE4
  if(dib_rle4_open(&d,read_bitmap,&r,r.len))rle=1;
  else
#endif
   return load_mono_ddb(&r);
 }
 bpp=d.bpp;
 if(bpp==1){
  int black0=!d.palette[0].r&&!d.palette[0].g&&!d.palette[0].b;
  int white1=d.colors==2&&d.palette[1].r==255&&d.palette[1].g==255&&d.palette[1].b==255;
  /* A colored 1bpp DIB is not a monochrome DDB. Preserve its RGBs in
   * color storage; only black/white resources use text/background expansion. */
  if(!(black0&&white1))bpp=4;
 }
#if W16_RM_RESOURCE_BITMAPS
#if W16_RM_RLE4
 if(!rle)
#endif
 {
  i=bitmap_slot();
  if(i>=0){
   if(asset_open(&BITMAP(i),r.module,r.off+d.pixels,&d,bpp))return BBASE+2*i;
   release_bitmap(i);
  }
 }
#endif
 i=allocate_bitmap(d.width,d.height,bpp);if(i<0){
#if W16_RM_RESOURCE_BITMAPS
  if(opt_trace)wlog("w16: cannot allocate bitmap %u x %u x %u\n",d.width,d.height,bpp);
#endif
  return 0;
 }
#if W16_RM_RESOURCE_BITMAPS
 if(bpp==4)
#endif
 memcpy(BITMAP(i).palette,d.palette,d.colors*sizeof(d.palette[0]));
#if W16_RM_RLE4
 if(rle){
  if(!dib_rle4_decode(&d,read_bitmap,&r,put_rle4_pixel,&BITMAP(i))){release_bitmap(i);return 0;}
  BITMAP(i).used=1;return BBASE+2*i;
 }
#endif
 for(y=0;y<d.height;y++)for(x=0;x<d.width;x+=n){
  n=d.width-x;if(n>32)n=32;if(!dib_read_indices(&d,read_bitmap,&r,x,y,pixels,n)){release_bitmap(i);return 0;}
  for(j=0;j<n;j++)bitmap_put(&BITMAP(i),x+j,y,pixels[j]);
 }
 BITMAP(i).used=1;return BBASE+2*i;
}
/* Clip both rectangles together in widened arithmetic, preserving source phase. */
static int clip_axis(long *dst,long *src,long *n,long limit,long slimit){long q;if(*dst<0){q=-*dst;*dst=0;*src+=q;*n-=q;}if(*src<0){q=-*src;*src=0;*dst+=q;*n-=q;}if(*n>limit-*dst)*n=limit-*dst;if(*n>slimit-*src)*n=slimit-*src;return *n>0;}
/* Prevalidated clipped memory copy. Direction handles same-bitmap overlap;
 * conversion tables are completed before the first destination mutation. */
/* Keep the operation word-sized: ia16 -Os miscompiles the narrowed
 * high-word argument (u8)(rop >> 16), passing the low ROP word instead. */
#if W16_RM_RESOURCE_BITMAPS
/* Larger resource build uses the first native code bank for this helper.
 * Keep the ordinary compact runtime's symbol and placement unchanged. */
#define memory_copy memory_copy_region
#endif
static int memory_copy(struct bitmap*d,int dm,int dx,int dy,struct bitmap*s,int sm,int sx,int sy,int w,int h,u16 rop)
{
 u8 map[16],i,index;int row,col,yy,xx;u32 rgb;struct dc pattern;
 if(rop==0xe2){
  memset(&pattern,0,sizeof pattern);pattern.brush=memory[dm].brush;
  pattern.brushx=memory[dm].brushx;pattern.brushy=memory[dm].brushy;
  pattern.textcolor=memory[dm].textcolor;pattern.bkcolor=memory[dm].bkcolor;
  if(!gdi_pattern_color(&pattern,dx,dy,&rgb))return 0;
#if W16_RM_RESOURCE_BITMAPS
  if(bitmap_asset(d)&&d->bpp==4&&!bitmap_asset(s)&&s->bpp==1&&
     !dx&&!dy&&!sx&&!sy&&w==d->w&&h==d->h){
   int mapped=asset_mask_e2(d,s,&pattern,bitmap_nearest(d,memory[dm].textcolor),
                            bitmap_nearest(d,memory[dm].bkcolor));
   if(mapped)return mapped>0;
  }
#endif
 }
 if(!bitmap_writable(d))return 0;
 for(i=0;i<(s->bpp==1?2:16);i++){
  if(d==s|| (s->bpp==1&&d->bpp==1))map[i]=i;
  else if(d->bpp==1)map[i]=bitmap_rgb(s,i)==memory[sm].bkcolor;
  else{rgb=s->bpp==1?(i?memory[dm].bkcolor:memory[dm].textcolor):bitmap_rgb(s,i);map[i]=bitmap_nearest(d,rgb);}
 }
 for(row=0;row<h;row++){
  yy=d==s&&dy>sy?h-1-row:row;
  for(col=0;col<w;col++){
   xx=d==s&&dy==sy&&dx>sx?w-1-col:col;
   index=map[bitmap_index(s,sx+xx,sy+yy)];
   if(rop==0x22)index=(~index)&bitmap_index(d,dx+xx,dy+yy);
   else if(rop==0x66)index^=bitmap_index(d,dx+xx,dy+yy);
   else if(rop==0x88)index&=bitmap_index(d,dx+xx,dy+yy);
   else if(rop==0xee)index|=bitmap_index(d,dx+xx,dy+yy);
   else if(rop==0xe2){
    u8 dest=bitmap_index(d,dx+xx,dy+yy);
    gdi_pattern_color(&pattern,dx+xx,dy+yy,&rgb);
    index=(index&bitmap_nearest(d,rgb))|((~index)&dest);
   }
   bitmap_put(d,dx+xx,dy+yy,index);
  }
 }
 return 1;
}
#ifdef GR_MODE_HAVE_CAPTUREPIXELS
struct capture_stage {struct bitmap image;u8 *near_pixels;u16 rows,base;int valid;};
static void capture_row(void *ctx,unsigned row,const unsigned char *packed,unsigned len)
{
 struct capture_stage*c=ctx;row+=c->base;
 if(!c->valid||row!=c->rows||row>=c->image.h||len!=c->image.stride){c->valid=0;return;}
 if(c->near_pixels)memcpy(c->near_pixels+row*c->image.stride,packed,len);
 else bitmap_write(&c->image,(u32)row*c->image.stride,packed,len);
 c->rows++;
}
#endif
static int capture_copy(struct dc*src,int dm,int dx,int dy,int sx,int sy,int w,int h)
{
#ifdef GR_MODE_HAVE_CAPTUREPIXELS
 struct capture_stage c;struct bitmap*d;GR_PALETTE*p=(GR_PALETTE*)w16_scratch;
#if W16_RM_RESOURCE_BITMAPS
 struct dib_rgb capture_palette[16];
#endif
 GR_SCREEN_INFO si;long xx=dx,yy=dy,ax=sx,ay=sy,ww=w,hh=h;int db=bi(memory[dm].bitmap),sw,sh,j,ok,rows,limit;
 if(db<0||BITMAP(db).bpp!=4)return 0;d=&BITMAP(db);
 if(src->w){sw=src->w->cw;sh=src->w->ch;}else{memset(&si,0,sizeof(si));GrGetScreenInfo(&si);sw=si.cols;sh=si.rows;}
 if(!clip_axis(&xx,&ax,&ww,d->w,sw)||!clip_axis(&yy,&ay,&hh,d->h,sh))return 1;
 memset(&c,0,sizeof(c));
#if W16_RM_RESOURCE_BITMAPS
 c.image.palette=capture_palette;
#endif
 c.image.w=ww;c.image.h=hh;c.image.stride=(ww+1)/2;c.image.bpp=4;c.valid=1;

 memset(p,0,sizeof(*p));GrGetSystemPalette(p);if(p->count<1||p->count>16)return 0;
 for(j=0;j<16;j++){c.image.palette[j].r=p->palette[j].r;c.image.palette[j].g=p->palette[j].g;c.image.palette[j].b=p->palette[j].b;}
 /* Small selection captures can outlive the last free far block. Keep the
  * same atomic staging contract using bounded near storage in that case. */
 if(!allocate_pixels(&c.image,(u32)c.image.stride*c.image.h)){
  u32 bytes=(u32)c.image.stride*c.image.h;
  if(bytes>2048||!(c.near_pixels=malloc((u16)bytes)))return 0;
 }
 ok=1;limit=16384/c.image.stride;
 while(c.rows<c.image.h){
  c.base=c.rows;rows=c.image.h-c.rows;if(rows>limit)rows=limit;
  /* BitBlt's clip applies to the destination. The source drawable still
   * undergoes Nano-X's actual window and occlusion checks. */
#if W16_RM_CLIP
  if(!GrCapturePixels(src->wid,gdi_gc,ax,ay+c.base,ww,rows,capture_row,&c)||
#else
  if(!GrCapturePixels(src->wid,src->gc,ax,ay+c.base,ww,rows,capture_row,&c)||
#endif
     !c.valid||c.rows!=c.base+rows){ok=0;break;}
 }
 if(ok&&c.near_pixels&&!bitmap_writable(d))ok=0;
 if(ok&&c.near_pixels){
  u8 map[16];int x,y;
  for(j=0;j<16;j++)map[j]=bitmap_nearest(d,bitmap_rgb(&c.image,j));
  for(y=0;y<hh;y++)for(x=0;x<ww;x++){
   u8 packed=c.near_pixels[y*c.image.stride+x/2];
   bitmap_put(d,xx+x,yy+y,map[(packed>>((x&1)?0:4))&15]);
  }
 }else if(ok)ok=memory_copy(d,dm,xx,yy,&c.image,0,0,0,ww,hh,0xcc);
 free(c.near_pixels);release_pixels(&c.image);return ok;
#else
 (void)src;(void)dm;(void)dx;(void)dy;(void)sx;(void)sy;(void)w;(void)h;return 0;
#endif
}
/* Discover connected scanline spans before drawing. The bounded near worklist
 * avoids any far mask allocation; capture or complexity failures are atomic. */
#define FLOOD_SPANS 512
struct flood_span {i16 l,r,y;};
struct flood_row {u8 bits[80],accept[16];u16 w;int valid,rows;};
static int flood_bit(struct flood_row*c,int x){return (c->bits[x>>3]>>(x&7))&1;}
#ifdef GR_MODE_HAVE_CAPTUREPIXELS
static void flood_row_data(void*ctx,unsigned row,const unsigned char*data,unsigned len)
{
 struct flood_row*c=ctx;unsigned x;
 if(!c->valid||row||c->rows||len!=(c->w+1)/2){c->valid=0;return;}
 for(x=0;x<c->w;x++)if(c->accept[(data[x/2]>>((x&1)?0:4))&15])c->bits[x>>3]|=1<<(x&7);
 c->rows=1;
}
#endif
static int flood_read_row(struct flood_row*c,struct dc*d,struct bitmap*b,int y,u32 boundary,int mode)
{
 int x;memset(c->bits,0,sizeof c->bits);c->valid=1;c->rows=0;
 if(d){
#ifdef GR_MODE_HAVE_CAPTUREPIXELS
  return GrCapturePixels(d->wid,d->gc,0,y,c->w,1,flood_row_data,c)&&c->valid&&c->rows==1;
#else
  return 0;
#endif
 }
 for(x=0;x<c->w;x++)if((bitmap_rgb(b,bitmap_index(b,x,y))==boundary)==mode)c->bits[x>>3]|=1<<(x&7);
 return 1;
}
int bitmap_flood(u16 h,struct dc*d,int x,int y,u32 boundary,int mode,u32 brush,
                 void (*output)(void*,int,int,int,int),void *ctx)
{
 struct bitmap*dest=0;struct flood_row row;struct flood_span*spans;
 int m=di(h),i,j,w,hgt,head,count=1,limit,l,r,ny,xx,known,ok=0;u8 pi=0;
 GR_SCREEN_INFO si;GR_PALETTE*palette=(GR_PALETTE*)w16_scratch;
 if(mode<0||mode>1||(boundary&0xff000000UL))return 0;
 if(d){
  if(d->w){w=d->w->cw;hgt=d->w->ch;}
  else{memset(&si,0,sizeof(si));GrGetScreenInfo(&si);w=si.cols;hgt=si.rows;}
 }else{
  if(m<0||(i=bi(memory[m].bitmap))<0||!memory_point(m,&x,&y))return 0;
  dest=&BITMAP(i);w=dest->w;hgt=dest->h;pi=bitmap_nearest(dest,brush);
 }
 if(w<1||hgt<1||w>640||hgt>480||x<0||y<0||x>=w||y>=hgt)return 0;
 memset(&row,0,sizeof row);row.w=w;
 if(d){
  memset(palette,0,sizeof(*palette));GrGetSystemPalette(palette);if(palette->count<1||palette->count>16)return 0;
  for(i=0;i<16;i++){
   u32 rgb=(u32)palette->palette[i].r|((u32)palette->palette[i].g<<8)|((u32)palette->palette[i].b<<16);
   row.accept[i]=(rgb==boundary)==mode;
  }
 }
 for(limit=FLOOD_SPANS;limit>=32;limit/=2){spans=malloc(limit*sizeof(*spans));if(spans)break;}
 if(!spans){wlog("w16: flood near worklist unavailable\n");return 0;}
 if(!flood_read_row(&row,d,dest,y,boundary,mode)||!flood_bit(&row,x))goto done;
 l=r=x;while(l>0&&flood_bit(&row,l-1))l--;while(r+1<w&&flood_bit(&row,r+1))r++;
 spans[0].l=l;spans[0].r=r;spans[0].y=y;
 for(head=0;head<count;head++)for(j=-1;j<=1;j+=2){
  ny=spans[head].y+j;if(ny<0||ny>=hgt)continue;
  if(!flood_read_row(&row,d,dest,ny,boundary,mode))goto done;
  for(xx=spans[head].l;xx<=spans[head].r;){
   if(!flood_bit(&row,xx)){xx++;continue;}
   l=r=xx;while(l>0&&flood_bit(&row,l-1))l--;while(r+1<w&&flood_bit(&row,r+1))r++;
   known=0;for(i=0;i<count;i++)if(spans[i].y==ny&&spans[i].l==l&&spans[i].r==r){known=1;break;}
   if(!known){
    if(count==limit)goto done;
    spans[count].l=l;spans[count].r=r;spans[count++].y=ny;
   }
   xx=r+1;
  }
 }
 if(dest&&!bitmap_writable(dest))goto done;
 for(i=0;i<count;i++){
  l=spans[i].l;r=spans[i].r;y=spans[i].y;
  if(d)output(ctx,l,y,r-l+1,1);
  else for(x=l;x<=r;x++)memory_rop_pixel(dest,x,y,pi,memory[m].rop2);
 }
 ok=1;
 done:if(opt_trace)wlog("w16: flood result %d discovered spans %d\n",ok,count);free(spans);return ok;
}

/* The two pixels in each packed source byte share a far or resource
 * read. Start at the clipped nibble, and never read padding past the span. */
static u16 copy_color_row(struct bitmap*s,u16 x,u16 y,u8 *dst,int w)
{
 u32 at=(u32)y*s->stride+(x>>1);
 u16 present=0;
 int low=x&1;
 if(!w)return 0;
#if W16_RM_RESOURCE_BITMAPS
 /* A resource view may remap or expand its packed source; keep its accessor. */
 if(bitmap_asset(s)){
  while(w){
   u8 c=bitmap_byte(s,at++),index;
   if(!low){index=c>>4;*dst++=index;present|=(u16)(1u<<index);w--;}
   if(w){index=c&15;*dst++=index;present|=(u16)(1u<<index);w--;}
   low=0;
  }
  return present;
 }
#endif
 /* The owned row slice fits the caller's scratch. Read only its packed bytes,
  * splitting at the far-bank boundary, then expand backwards in place. */
 {
  u16 bank=at/BITMAP_BANK_BYTES,off=at%BITMAP_BANK_BYTES,n=(w+low+1)>>1;
  u16 part=(u16)BITMAP_BANK_BYTES-off;
  u8 *packed=dst+n,c,index;
  if(part>n)part=n;
  fcopy_in(dst,s->bank[bank],off,part);
  if(part<n)fcopy_in(dst+part,s->bank[bank+1],0,n-part);
  dst+=w;
  /* Peel a high-nibble-only tail, then expand whole bytes backwards.
   * A remaining one-pixel start is necessarily the low nibble. */
  if((w+low)&1){
   index=*--packed>>4;*--dst=index;present|=(u16)(1u<<index);w--;
  }
  while(w>=2){
   c=*--packed;index=c&15;*--dst=index;present|=(u16)(1u<<index);
   index=c>>4;*--dst=index;present|=(u16)(1u<<index);w-=2;
  }
  if(w){index=*--packed&15;*--dst=index;present|=(u16)(1u<<index);}
 }
 return present;
}

#if W16_RM_CLIP
/* Nano-X still clips holes and other windows. Keep the source phase
 * as the destination's left and top edges move inward. */
static int crop_paint_copy(struct dc *d,long *x,long *y,long *sx,long *sy,long *w,long *h)
{
 GR_RECT r;int kind=dc_clip_paint_box(d,&r);
 long left,top,right,bottom;
 if(kind==MWREGION_NULL)return 0;
 if(kind!=MWREGION_SIMPLE&&kind!=MWREGION_COMPLEX)return 1;
 left=*x>r.x?*x:r.x;top=*y>r.y?*y:r.y;
 right=*x+*w;bottom=*y+*h;
 if(right>(long)r.x+r.width)right=(long)r.x+r.width;
 if(bottom>(long)r.y+r.height)bottom=(long)r.y+r.height;
 if(left>=right||top>=bottom)return 0;
 *sx+=left-*x;*sy+=top-*y;*x=left;*y=top;*w=right-left;*h=bottom-top;
 return 1;
}
#endif

/* A saved Nano-X foreground may be a raw indexed pixel, not RGB.
 * Restoring it as RGB changes the server's XOR mask while the GDI cache
 * still believes that the original pixel value is installed. */
static void restore_bitmap_fg(struct dc *d,const GR_GC_INFO *old)
{
 if(old->fgispixelval)GrSetGCForegroundPixelVal(d->gc,(GR_PIXELVAL)old->foreground);
 else GrSetGCForeground(d->gc,old->foreground);
}

/* A short run pattern repeated vertically can become a small set of
 * opaque rectangles instead of scanning a separate mask for each color.
 * Bound the decision and only emit after the complete block qualifies. */
static int copy_simple_rects(struct dc*d,struct bitmap*s,int dx,int dy,
                             int w,int h,const u8*pixels)
{
 int row,col,end,next,count=0,pass;
 for(pass=0;pass<2;pass++){
  for(row=0;row<h;row=next){
   for(next=row+1;next<h&&!memcmp(pixels+row*w,pixels+next*w,w);next++);
   for(col=0;col<w;col=end){
    int index=pixels[row*w+col];
    for(end=col+1;end<w&&pixels[row*w+end]==index;end++);
    if(!pass){if(++count>8)return 0;}
    else{
     GrSetGCForeground(d->gc,rgb_to_gr(bitmap_rgb(s,index)));
     GrFillRect(d->wid,d->gc,dx+col,dy+row,end-col,next-row);
    }
   }
  }
 }
 return 1;
}

/* The Lean native overlay layout has room for the accelerated monochrome
 * path. Keep the fixed legacy developer layouts unchanged; the bitmap host
 * regression explicitly compiles and exercises the same implementation. */
#if defined(W16_LEAN) || defined(W16_MONO_COPY_TEST)
/* Opaque monochrome SRCCOPY is one binary mask, not a sequence of
 * foreground changes and horizontal rectangles. Preserve both GC colors,
 * batch into existing bounded scratch storage, and keep the source phase
 * across clipped starts and the far-bank boundaries. */
static int display_mono_copy(struct dc*d,struct bitmap*s,int dx,int dy,
 int sx,int sy,int w,int h,const GR_GC_INFO*old)
{
 GR_BITMAP *bits=(GR_BITMAP*)w16_scratch;
 int wpr=(w+15)>>4,batch=480/(2*wpr),bytes=(w+7)>>3;
 int base,rows,y,k,phase=sx&7,first=sx>>3;
 if(w>640||!batch||old->fgispixelval||old->bgispixelval||
    ((d->textcolor|d->bkcolor)&0xff000000UL))return 0;
 GrSetGCForeground(d->gc,rgb_to_gr(d->bkcolor));
 GrSetGCBackground(d->gc,rgb_to_gr(d->textcolor));
 GrSetGCUseBackground(d->gc,1);
 for(base=0;base<h;base+=rows){
  rows=h-base;if(rows>batch)rows=batch;
  memset(bits,0,2*wpr*rows);
  for(y=0;y<rows;y++){
   u32 at=(u32)(sy+base+y)*s->stride+first;
   for(k=0;k<bytes;k++){
    u8 v=bitmap_byte(s,at+k);
    if(phase){
     v<<=phase;
     if(first+k+1<s->stride)v|=bitmap_byte(s,at+k+1)>>(8-phase);
    }
    if(k==bytes-1&&(w&7))v&=0xffu<<(8-(w&7));
    bits[y*wpr+(k>>1)]|=(GR_BITMAP)v<<((k&1)?0:8);
   }
  }
  GrBitmap(d->wid,d->gc,dx,dy+base,w,rows,bits);
 }
 GrSetGCBackground(d->gc,old->background);
 GrSetGCUseBackground(d->gc,old->usebackground);
 return 1;
}
#endif

/* Opaque 4bpp device COPY, shared by BitBlt and SetDIBitsToDevice.
 * Each index mask is transparent outside its exact pixels: the display GC
 * still applies its clip/visibility, and no image-sized allocation is added.
 * Packets retain the existing 480-byte payload cap and shared scratch. */
static void display_copy4(struct dc*d,struct bitmap*s,int dx,int dy,
                          int sx,int sy,int w,int h,int oldbg,int simple)
{
  GR_BITMAP *mask=(GR_BITMAP*)w16_scratch;
  int offset,iw,wpr,batch,rows,base,k,row,col;
  u8 *pixels=(u8*)w16_scratch+480;
  GrSetGCUseBackground(d->gc,0);
  /* Split wider copies into the same bounded packets as compact windows.
   * Masks are independent, opaque and nonoverlapping across strips. */
  for(offset=0;offset<w;offset+=iw){
   iw=(int)w-offset;if(iw>112)iw=112;
   wpr=(iw+15)>>4;batch=480/(2*wpr);
   if(batch>(W16_SCRATCH-480)/iw)batch=(W16_SCRATCH-480)/iw;
   for(base=0;base<h;base+=rows){
    u16 present=0;
    rows=h-base;if(rows>batch)rows=batch;
    for(row=0;row<rows;row++)
     present|=copy_color_row(s,sx+offset,sy+base+row,pixels+row*iw,iw);
    if(simple&&copy_simple_rects(d,s,dx+offset,dy+base,iw,rows,pixels))continue;
    for(k=0;k<16;k++)if(present&(u16)(1u<<k)){
     memset(mask,0,2*wpr*rows);
     for(row=0;row<rows;row++)for(col=0;col<iw;col++)
      if(pixels[row*iw+col]==k)mask[row*wpr+(col>>4)]|=(GR_BITMAP)(0x8000u>>(col&15));
     GrSetGCForeground(d->gc,rgb_to_gr(bitmap_rgb(s,k)));
     GrBitmap(d->wid,d->gc,dx+offset,dy+base,iw,rows,mask);
    }
   }
  }
  GrSetGCUseBackground(d->gc,oldbg);

}

/* A negotiated 16-color server can take an opaque, indexed device
 * copy in one packet per row. Match the pinned server's GdFindNearestColor
 * (Manhattan RGB distance, first match wins) against the live palette.
 * Small glyphs, unavailable palettes and other servers keep their masks. */
#ifdef GR_MODE_HAVE_PACKED4
static void display_device4(struct dc*d,struct bitmap*s,int dx,int dy,
                            int sx,int sy,int w,int h,const GR_GC_INFO*old,int simple)
{
 GR_PALETTE16 live;
 u8 map[16],*p=w16_scratch;
 int i,j,y;
 if(d->w && w>=64 && w<=640 && h>=4 && h<=480 &&
    (old->mode&GR_MODE_HAVE_PACKED4) && (old->mode&GR_MODE_HAVE_PALETTE16)){
  GrGetSystemPalette16(&live);
  if(live.count==16){
   for(i=0;i<16;i++){
    struct dib_rgb *c=s->palette+i;
    int best=766;
    for(j=0;j<16 && best;j++){
     GR_PALENTRY *e=live.palette+j;
     int dist=abs(e->r-c->r)+abs(e->g-c->g)+abs(e->b-c->b);
     if(dist<best){best=dist;map[i]=j;}
    }
   }
   for(y=0;y<h;y++){
    copy_color_row(s,sx,sy+y,p,w);
    for(i=0;i+1<w;i+=2)p[i>>1]=(map[p[i]]<<4)|map[p[i+1]];
    if(i<w)p[i>>1]=map[p[i]]<<4;
    GrPacked4(d->wid,d->gc,dx,dy+y,w,1,1,p);
   }
   return;
  }
 }
 display_copy4(d,s,dx,dy,sx,sy,w,h,old->usebackground,simple);
}
#else
#define display_device4(d,s,x,y,a,b,w,h,old,f) \
 display_copy4(d,s,x,y,a,b,w,h,(old)->usebackground,f)
#endif

void bitmap_menu_draw(u16 h,GR_WINDOW_ID wid,int x,int y,int width,int height,GR_COLOR fg,GR_COLOR bg)
{
 int b=bi(h),row,col,end;struct bitmap*s;u8 bit;
 if(b<0)return;
 s=&BITMAP(b);
 if(width>s->w)width=s->w;
 if(height>s->h)height=s->h;
 if(width<=0||height<=0)return;
 if(s->bpp==4){
  /* Use the same bounded packet masks as an ordinary color device copy.
   * The scratch GC cache remains valid after restoring the saved state. */
  struct dc d;GR_GC_INFO old;
  d.wid=wid;d.gc=gdi_gc;
  GrGetGCInfo(d.gc,&old);
  display_copy4(&d,s,x,y,0,0,width,height,old.usebackground,1);
  restore_bitmap_fg(&d,&old);
  return;
 }
 /* Monochrome labels use the normal/selected text and background colors.
  * Avoid a temporary DC and do not modify the application's bitmap. */
 gdi_fill(wid,bg,x,y,width,height);
 for(row=0;row<height;row++)for(col=0;col<width;col=end){
  bit=bitmap_index(s,col,row);
  for(end=col+1;end<width&&bitmap_index(s,end,row)==bit;end++);
  if(!bit)gdi_fill(wid,fg,x+col,y+row,end-col,1);
 }
}

/* Shared checked display scaling for ordinary memory-source raster copies. */
static u32 __attribute__((noinline,noclone))
display_scaled_copy(struct dc*d,int m,long dx,long dy,long dw,long dh,
                               long sx,long sy,long sw,long sh);

u32 g_BitBlt(u16 ss,u16 ap)
{
 struct dc*d=dc_get(AW(18));int m=di(AW(8)),dm=di(AW(18)),db=-1,b,row,col,end,bit;struct bitmap*s;long dx=(i16)AW(16),dy=(i16)AW(14),w=(i16)AW(12),h=(i16)AW(10),sx=(i16)AW(6),sy=(i16)AW(4);int dw,dh;GR_SCREEN_INFO screen;GR_GC_INFO old;u32 rop=AL(0);
 if((!d&&dm<0)||(rop!=0x00cc0020UL&&rop!=0x008800c6UL&&rop!=0x00e20746UL&&rop!=0x00220326UL&&rop!=0x00660046UL
    &&(rop!=0x00ee0086UL||dm<0)
#if W16_RM_RESOURCE_BITMAPS
    &&(rop!=0x00330008UL||dm>=0||m<0)
#endif
    )||w<=0||h<=0)return 0;
 {
  int ax=dx,ay=dy,bx=sx,by=sy;struct dc*src=dc_get(AW(8));
  if(!(dm>=0?memory_point(dm,&ax,&ay):gdi_map_point(d,&ax,&ay)))return 0;
  if(m>=0){if(!memory_point(m,&bx,&by))return 0;}
  else if(!src||!gdi_map_point(src,&bx,&by))return 0;
  /* A positive anisotropic destination changes BitBlt's pixel extent,
   * even though the source memory DC is MM_TEXT. Reuse StretchBlt's
   * checked sampling path for the supported ordinary SRCCOPY case. */
  if(d&&m>=0&&rop==0x00cc0020UL&&d->mapmode==8){
   long ex=dx+w,ey=dy+h;int rx,ry;
   if(ex>32767L||ey>32767L)return 0;
   rx=(int)ex;ry=(int)ey;
   if(!gdi_map_point(d,&rx,&ry)||rx<=ax||ry<=ay)return 0;
   if((long)rx-ax!=w||(long)ry-ay!=h)
    return display_scaled_copy(d,m,ax,ay,(long)rx-ax,(long)ry-ay,bx,by,w,h);
  }
  dx=ax;dy=ay;sx=bx;sy=by;
  if(m<0)return dm>=0&&rop==0x00cc0020UL?capture_copy(src,dm,dx,dy,sx,sy,w,h):0;
 }
 b=bi(memory[m].bitmap);if(b<0)return 0;s=&BITMAP(b);
 /* All admitted memory-destination ROPs use the checked owned-bitmap
  * copy path. AND/OR combine remapped destination palette indices. */
 if(dm>=0){db=bi(memory[dm].bitmap);if(db<0)return 0;dw=BITMAP(db).w;dh=BITMAP(db).h;}
 else if(d->w){dw=d->w->cw;dh=d->w->ch;}else{GrGetScreenInfo(&screen);dw=screen.cols;dh=screen.rows;}
 if(!clip_axis(&dx,&sx,&w,dw,s->w)||!clip_axis(&dy,&sy,&h,dh,s->h))return 1;
 if(dm>=0)return memory_copy(&BITMAP(db),dm,dx,dy,s,m,sx,sy,w,h,(u16)(rop>>16));
#if W16_RM_CLIP
 if(rop==0x00cc0020UL&&s->bpp==4&&!crop_paint_copy(d,&dx,&dy,&sx,&sy,&w,&h))return 1;
#endif
#if W16_RM_RESOURCE_BITMAPS
 if(rop==0x00330008UL)return bitmap_draw_inverted(d,s,dx,dy,sx,sy,w,h);
#endif
 if(rop==0x00220326UL
#if !W16_RM_RESOURCE_BITMAPS
    ||rop==0x00660046UL
#endif
    )return 0;
 /* E2 is S ? P : D. A monochrome source expands using the destination
  * text/background colours; admit only full-bit masks (also their inverse).
  * No readback or destination rewrite is needed for the zero-mask pixels. */
 if(rop==0x00e20746UL){
  u32 rgb;int invert;
  if(s->bpp!=1||!((d->textcolor==0&&d->bkcolor==0xffffffUL)||
     (d->textcolor==0xffffffUL&&d->bkcolor==0))||
     !gdi_pattern_color(d,dx,dy,&rgb))return 0;
  invert=d->textcolor!=0;
  GrGetGCInfo(d->gc,&old);GrSetGCMode(d->gc,GR_MODE_COPY);
  for(row=0;row<h;row++)for(col=0;col<w;col++){
   if(bitmap_index(s,sx+col,sy+row)==invert)continue;
   gdi_pattern_color(d,dx+col,dy+row,&rgb);
   GrSetGCForeground(d->gc,rgb_to_gr(rgb));
   GrFillRect(d->wid,d->gc,dx+col,dy+row,1,1);
  }
  restore_bitmap_fg(d,&old);GrSetGCMode(d->gc,old.mode);return 1;
 }
 GrGetGCInfo(d->gc,&old);
 /* Query-only native screen-AND capability; old/Tandy backends refuse. */
 if(rop==0x008800c6UL&&!(old.mode&0x2000))return 0;
 GrSetGCMode(d->gc,rop==0x008800c6UL?GR_MODE_AND:
#if W16_RM_RESOURCE_BITMAPS
   rop==0x00660046UL?GR_MODE_XOR:
#endif
   GR_MODE_COPY);
 if(rop==0x00cc0020UL&&s->bpp==4)
  display_device4(d,s,dx,dy,sx,sy,w,h,&old,0);
#if defined(W16_LEAN) || defined(W16_MONO_COPY_TEST)
 else if(rop==0x00cc0020UL&&s->bpp==1&&display_mono_copy(d,s,dx,dy,sx,sy,w,h,&old)){}
#endif
 else
 for(row=0;row<h;row++)for(col=0;col<w;col=end){
  u32 rgb;bit=bitmap_index(s,sx+col,sy+row);
  for(end=col+1;end<w&&bitmap_index(s,sx+end,sy+row)==bit;end++);
  if(s->bpp==1)rgb=bit?d->bkcolor:d->textcolor;
  else{struct dib_rgb*c=&s->palette[bit];rgb=(u32)c->r|((u32)c->g<<8)|((u32)c->b<<16);}
  GrSetGCForeground(d->gc,rgb_to_gr(rgb));GrFillRect(d->wid,d->gc,dx+col,dy+row,end-col,1);
 }
 restore_bitmap_fg(d,&old);GrSetGCMode(d->gc,old.mode);return 1;
}

/* Win16 BITMAP: four WORDs, two BYTEs, then a null far bmBits pointer.
 * Owned backing pixels are not a caller-accessible DIB section. */
u32 g_GetObject(u16 ss,u16 ap)
{
 int i=bi(AW(6));u16 off=AW(0),seg=AW(2),bpp;u8 out[14];
 if(i<0) {
  u16 h=AW(6);i16 n=(i16)AW(4);int size=palette_object(h,n,seg,off);
  return size?size:gdi_logobject(h,n,seg,off);
 }
 if((i16)AW(4)<14||!seg||(u32)off+14>65536UL)return 0;
 memset(out,0,sizeof(out));bpp=BITMAP(i).bpp;
 out[2]=BITMAP(i).w;out[3]=BITMAP(i).w>>8;
 out[4]=BITMAP(i).h;out[5]=BITMAP(i).h>>8;
 {u16 stride=((BITMAP(i).w*bpp+15)/16)*2;out[6]=stride;out[7]=stride>>8;}
 out[8]=1;out[9]=bpp;fcopy_out(seg,off,out,14);return 14;
}

/* Physical size metadata in 0.1 mm; pixels and raster operations are unchanged. */
u32 g_SetBitmapDimension(u16 ss,u16 ap)
{
 int i=bi(AW(4));u32 old;if(i<0)return 0;
 old=(u32)BITMAP(i).dimx|((u32)BITMAP(i).dimy<<16);
 BITMAP(i).dimx=AW(2);BITMAP(i).dimy=AW(0);return old;
}

u16 bitmap_create(u16,u16,u16,u16,u16,u16);
/* Win16 BITMAP descriptor: bounded 14 bytes and owned packed DDB pixels. */
u32 g_CreateBitmapIndirect(u16 ss,u16 ap)
{
    u16 off=AW(0),seg=AW(2),w,h,stride,bs,bo;u8 planes,bpp;
    if(ap>0xfffcu||(!seg&&!off)||(u32)off+14>65536UL||((u32)seg<<4)+off+14>0x100000UL)return 0;
    if(rd16(seg,off))return 0;
    w=rd16(seg,off+2);h=rd16(seg,off+4);stride=rd16(seg,off+6);
    planes=rd8(seg,off+8);bpp=rd8(seg,off+9);bo=rd16(seg,off+10);bs=rd16(seg,off+12);
    if((i16)w<=0||(i16)h<=0||planes!=1||(bpp!=1&&bpp!=4))return 0;
    if((bo||bs)&&stride!=((u32)w*bpp+15)/16*2)return 0;
    return bitmap_create(w,h,planes,bpp,bs,bo);
}
u32 g_GetBitmapDimension(u16 ss,u16 ap)
{
    int i=bi(AW(0));if(i<0)return 0;
    return (u32)BITMAP(i).dimx|((u32)BITMAP(i).dimy<<16);
}

/* DDB byte order is top-down, WORD-aligned packed rows, matching GetObject.
 * A single far span must fit its segment; larger images use DIB scan bands. */
u32 bitmap_bits(u16 h,u32 count,u16 seg,u16 off,int set)
{
 int i=bi(h);u32 size,at;struct bitmap*b;
 if(i<0 || (count & 0x80000000UL))return 0;
 b=&BITMAP(i);size=(u32)b->stride*b->h;
 if(!seg&&!off)return set?0:size;
 if(count>size)count=size;
 if((u32)off+count>65536UL || ((u32)seg<<4)+off+count>0x100000UL)return 0;
 if(set&&count&&!bitmap_writable(b))return 0;
 for(at=0;at<count;at++){
  if(set)wr8(b->bank[(unsigned)(at/BITMAP_BANK_BYTES)],(u16)(at%BITMAP_BANK_BYTES),rd8(seg,(u16)(off+at)));
  else wr8(seg,(u16)(off+at),bitmap_byte(b,at));
 }
 return count;
}

/* Snapshot mono or two-colour DDBs without retaining the source handle.
 * A third colour is rejected, never approximated into a monochrome pattern. */
int bitmap_pattern(u16 h,u8*w,u8*height,u16*rows,u32*colors)
{
 int i=bi(h),x,y,two=0;struct bitmap*b;u16 row;u8 v;u32 rgb;
 if(i<0)return 0;b=&BITMAP(i);
 if(b->w>16||b->h>16)return 0;
 colors[0]=colors[1]=bitmap_rgb(b,bitmap_index(b,0,0));
 for(y=0;y<b->h;y++){
  row=0;
  for(x=0;x<b->w;x++){
   v=bitmap_index(b,x,y);
   if(b->bpp!=1){
    rgb=bitmap_rgb(b,v);v=rgb!=colors[0];
    if(v){if(!two){colors[1]=rgb;two=1;}else if(rgb!=colors[1])return 0;}
   }
   if(v)row|=0x8000u>>x;
  }
  rows[y]=row;
 }
 *w=b->w;*height=b->h;return b->bpp==1?1:2;
}

/* Compatibility follows the supplied DC's selected bitmap, not merely the
 * display from which a memory DC was created. The default memory bitmap is mono. */
typedef char bitmap_palette_fits_scratch[(sizeof(GR_PALETTE)<=W16_SCRATCH)?1:-1];
u32 g_CreateCompatibleBitmap(u16 ss,u16 ap)
{
 u16 hdc=AW(4);int w=(i16)AW(2),h=(i16)AW(0),m=di(hdc),i,b,j,mono=0;
 GR_PALETTE*p=(GR_PALETTE*)w16_scratch;
 if(w<0||h<0||ddb_oversize(w,h))return 0;
 if(m>=0){b=bi(memory[m].bitmap);mono=b<0||BITMAP(b).bpp==1;}
 else if(!dc_get(hdc))return 0;
 if(!w||!h){w=h=1;mono=1;}
 if(!mono){memset(p,0,sizeof(*p));GrGetSystemPalette(p);if(opt_trace)wlog("bitmap: palette count %d\n",p->count);if(p->count<1||p->count>16)return 0;}
 i=allocate_bitmap(w,h,mono?1:4);if(i<0){wlog("bitmap: allocation failed\n");return 0;}
 if(!mono)for(j=0;j<16;j++){
  BITMAP(i).palette[j].r=p->palette[j].r;BITMAP(i).palette[j].g=p->palette[j].g;BITMAP(i).palette[j].b=p->palette[j].b;
 }
 BITMAP(i).used=1;return BBASE+2*i;
}

/* General 1-plane DDBs; small monochrome brush patterns retain their old path.
 * lpBits is a bounded single far span, WORD-aligned rows, top row first. */
u16 bitmap_create(u16 w,u16 h,u16 planes,u16 bpp,u16 seg,u16 off)
{
 int i,j;u16 stride,x,y;u32 bytes;GR_PALETTE*p=(GR_PALETTE*)w16_scratch;
 if(opt_trace)wlog("bitmap: CreateBitmap %ux%u planes=%u bpp=%u bits=%04x:%04x\n",w,h,planes,bpp,seg,off);
 planes=(u8)planes; bpp=(u8)bpp;
 if(planes!=1||(bpp!=1&&bpp!=4)||!w||!h||ddb_oversize(w,h))return 0;
 stride=((w*bpp+15)/16)*2;bytes=(u32)stride*h;
 if((seg||off)&&((u32)off+bytes>65536UL||((u32)seg<<4)+off+bytes>0x100000UL))return 0;
 if(bpp==4){memset(p,0,sizeof(*p));GrGetSystemPalette(p);if(p->count<1||p->count>16)return 0;}
 i=allocate_bitmap(w,h,bpp);if(i<0)return 0;
 if(bpp==4)for(j=0;j<16;j++){
  BITMAP(i).palette[j].r=p->palette[j].r;BITMAP(i).palette[j].g=p->palette[j].g;BITMAP(i).palette[j].b=p->palette[j].b;
 }
 if(seg||off)for(y=0;y<h;y++)for(x=0;x<stride;x++){
  u8 v=rd8(seg,(u16)(off+(u32)y*stride+x));
  bitmap_write(&BITMAP(i),(u32)y*stride+x,&v,1);
 }
 BITMAP(i).used=1;return BBASE+2*i;
}

int bitmap_brushorg(u16 h,i16 x,i16 y,u32 *old)
{
 int i=di(h);if(i<0)return 0;
 *old=(u16)memory[i].brushx|((u32)(u16)memory[i].brushy<<16);
 memory[i].brushx=x;memory[i].brushy=y;return 1;
}

u32 bitmap_get_brushorg(u16 h)
{
 int i=di(h);
 return i<0?0:(u16)memory[i].brushx|((u32)(u16)memory[i].brushy<<16);
}

/* SetStretchBltMode: state belongs to the destination DC, including memory DCs.
 * Unsupported modes leave the old value untouched. */
u32 g_SetStretchBltMode(u16 ss,u16 ap)
{
 u16 h=AW(2),mode=AW(0);struct dc*d=dc_get(h);int m=di(h);u8 old;
 if((!d&&m<0)||mode<1||mode>3)return 0;
 if(d){old=d->stretchmode;d->stretchmode=mode;}
 else{old=memory[m].stretchmode;memory[m].stretchmode=mode;}
 return old;
}

/* Bounded memory-to-display scaling. Positive nonshrinking modes replicate
 * source pixels; COLORONCOLOR also supports nearest-neighbour reduction,
 * and BLACKONWHITE the exact vertical row pair below. Clipping preserves phase. */
/* BLACKONWHITE for the observed 2:1 vertical reduction combines both rows.
 * The source is an owned 1/4bpp DDB: combine its stored pixel bits before RGB expansion. */
static u8 stretch_index(struct bitmap *s,u16 x,u16 y,int pair)
{
 u8 c=bitmap_index(s,x,y);
 return pair?(c&bitmap_index(s,x,y+1)):c;
}
/* Expand a 4bpp row pair from packed bytes, including odd source starts
 * and independently crossed far-bank boundaries. Each packed byte is fetched
 * once per source row; the two nibbles share that address calculation. */
#if !W16_RM_RESOURCE_BITMAPS
static void stretch_color_row(struct bitmap*s,u16 x,u16 y,u8*out,int w)
{
 u32 at=(u32)y*s->stride+x/2,next=at+s->stride;
 u16 bank=at/BITMAP_BANK_BYTES,off=at%BITMAP_BANK_BYTES;
 u16 bank2=next/BITMAP_BANK_BYTES,off2=next%BITMAP_BANK_BYTES;
 int low=x&1;
 while(w){
  u8 c=rd8(s->bank[bank],off)&rd8(s->bank[bank2],off2);
  if(!low){*out++=c>>4;w--;}
  if(w){*out++=c&15;w--;}
  low=0;
  if(++off==BITMAP_BANK_BYTES){off=0;bank++;}
  if(++off2==BITMAP_BANK_BYTES){off2=0;bank2++;}
 }
}
#endif
/* The pinned palette server uses RGB Manhattan distance. Only its live,
 * canonical black/white palette permits exact color-index merging here;
 * other palettes retain the per-index path. No luminance approximation. */
static int stretch_mono_colors(struct bitmap*s,struct dc*d,GR_GC_INFO*old,
 int sx,int sy,int dx,int dy,int w,int h)
{
 GR_PALETTE*p=(GR_PALETTE*)w16_scratch;GR_BITMAP*bits=(GR_BITMAP*)w16_scratch;
 u8*row=(u8*)w16_scratch+480;u16 light=0;int i,x,y,base,rows,wpr=(w+15)>>4,batch=480/(2*wpr);
 if(!batch||480+w>W16_SCRATCH)return 0;
 memset(p,0,sizeof(*p));GrGetSystemPalette(p);
 if(p->count!=2||p->palette[0].r||p->palette[0].g||p->palette[0].b||
    p->palette[1].r!=255||p->palette[1].g!=255||p->palette[1].b!=255)return 0;
 for(i=0;i<16;i++)if((unsigned)s->palette[i].r+s->palette[i].g+s->palette[i].b>382)light|=(u16)(1u<<i);
 GrSetGCForeground(d->gc,rgb_to_gr(0xffffffUL));GrSetGCBackground(d->gc,rgb_to_gr(0));
 GrSetGCUseBackground(d->gc,1);
 for(base=0;base<h;base+=rows){
  rows=h-base;if(rows>batch)rows=batch;memset(bits,0,2*wpr*rows);
  for(y=0;y<rows;y++){
   stretch_color_row(s,sx,sy+2*(base+y),row,w);
   for(x=0;x<w;x++)if(light&(u16)(1u<<row[x]))bits[y*wpr+(x>>4)]|=(GR_BITMAP)(0x8000u>>(x&15));
  }
  GrBitmap(d->wid,d->gc,dx,dy+base,w,rows,bits);
 }
 GrSetGCBackground(d->gc,old->background);GrSetGCUseBackground(d->gc,old->usebackground);return 1;
}
/* Cache one bounded tile of reduced indices, then send transparent COPY
 * masks for its present palette entries. Each destination pixel belongs to one
 * mask; neither the DC clip nor palette lookup is approximated. */
static int stretch_color_pair(struct bitmap*s,struct dc*d,GR_GC_INFO*old,
 int sx,int sy,int dx,int dy,int w,int h)
{
 GR_BITMAP *bits=(GR_BITMAP*)w16_scratch;u8 *indices;
 int wpr=(w+15)>>4,batch=480/(2*wpr),base,rows,x,y,i;u16 present;
 if(stretch_mono_colors(s,d,old,sx,sy,dx,dy,w,h))return 1;
 if(batch>W16_SCRATCH/(w+2*wpr))batch=W16_SCRATCH/(w+2*wpr);
 if(!batch)return 0;
 indices=(u8*)bits+2*wpr*batch;
 GrSetGCUseBackground(d->gc,0);
 for(base=0;base<h;base+=rows){
  rows=h-base;if(rows>batch)rows=batch;present=0;
  for(y=0;y<rows;y++){
   u8 *row=indices+y*w;
   stretch_color_row(s,sx,sy+2*(base+y),row,w);
   for(x=0;x<w;x++)present|=(u16)(1u<<row[x]);
  }
  for(i=0;i<16;i++)if(present&(u16)(1u<<i)){
   memset(bits,0,2*wpr*rows);
   for(y=0;y<rows;y++)for(x=0;x<w;x++)
    if(indices[y*w+x]==i)bits[y*wpr+(x>>4)]|=(GR_BITMAP)(0x8000u>>(x&15));
   GrSetGCForeground(d->gc,rgb_to_gr(bitmap_rgb(s,i)));
   GrBitmap(d->wid,d->gc,dx,dy+base,w,rows,bits);
  }
 }
 GrSetGCUseBackground(d->gc,old->usebackground);return 1;
}
/* Exact opaque mono/two-index color row-pair copy. Each packet has <=480 bytes of MSB-first
 * words, leaving room for the Nano-X header in its 512-byte request limit.
 * SRCAND deliberately retains the run path: GrBitmap's background prefill and
 * conversion blitters do not promise equivalent raster operations. */
static int stretch_pair_bitmap(struct bitmap*s,struct dc*d,GR_GC_INFO*old,
 int sx,int sy,int dx,int dy,int w,int h)
{
 GR_BITMAP *bits=(GR_BITMAP*)w16_scratch;int x,y,base,rows,wpr,batch;u32 fg,bg;
 if(old->fgispixelval||old->bgispixelval||
    (s->bpp==1&&((d->textcolor|d->bkcolor)&0xff000000UL))||w>640)return 0;
 wpr=(w+15)>>4;batch=480/(2*wpr);
 if(!batch||2*wpr*batch>W16_SCRATCH)return 0;
 /* A colored one-bit resource lives in a 4bpp DDB. Prove the sampled
  * output still has only indices 0/1 before changing any destination pixel. */
 if(s->bpp!=1){
  if(s->bpp!=4)return 0;
  for(y=0;y<h;y++)for(x=0;x<w;x++)
   if(stretch_index(s,sx+x,sy+2*y,1)>1)
    return stretch_color_pair(s,d,old,sx,sy,dx,dy,w,h);
 }
 fg=s->bpp==1?d->bkcolor:bitmap_rgb(s,1);
 bg=s->bpp==1?d->textcolor:bitmap_rgb(s,0);
 GrSetGCForeground(d->gc,rgb_to_gr(fg));
 GrSetGCBackground(d->gc,rgb_to_gr(bg));
 GrSetGCUseBackground(d->gc,1);
 for(base=0;base<h;base+=rows){
  rows=h-base;if(rows>batch)rows=batch;
  memset(bits,0,2*wpr*rows);
  for(y=0;y<rows;y++)for(x=0;x<w;x++)
   if(stretch_index(s,sx+x,sy+2*(base+y),1))
    bits[y*wpr+(x>>4)]|=(GR_BITMAP)(0x8000u>>(x&15));
  GrBitmap(d->wid,d->gc,dx,dy+base,w,rows,bits);
 }
 GrSetGCBackground(d->gc,old->background);
 GrSetGCUseBackground(d->gc,old->usebackground);
 return 1;
}
/* Equal positive extents have identical SRCCOPY pixels under all three
 * Win16 stretch modes. Use the real owned-DDB copy and synchronized clipping,
 * including same-bitmap overlap. Resampling memory destinations remains
 * unsupported; the display path below retains its existing stretch modes. */
static int memory_stretch_identity(int dm,int sm,int dx,int dy,int sx,int sy,int w,int h)
{
 int db,sb;long x=dx,y=dy,ax=sx,ay=sy,ww=w,hh=h;
 struct bitmap *d,*s;
 if(sm<0||(db=bi(memory[dm].bitmap))<0||(sb=bi(memory[sm].bitmap))<0)return 0;
 d=&BITMAP(db);s=&BITMAP(sb);
 if(!memory_point(dm,&dx,&dy)||!memory_point(sm,&sx,&sy))return 0;
 x=dx;y=dy;ax=sx;ay=sy;
 if(!clip_axis(&x,&ax,&ww,d->w,s->w)||!clip_axis(&y,&ay,&hh,d->h,s->h))return 1;
 return memory_copy(d,dm,x,y,s,sm,ax,ay,ww,hh,0xcc);
}
#if W16_RM_RESOURCE_BITMAPS
/* Equal-length DDB spans with signed source extents use pixel-for-pixel
 * mirroring. Respect both DC origins, clip before writing, and preserve
 * palette conversion (including monochrome text/background expansion).
 * Same-bitmap mirrored feedback is unsupported; normal overlap remains
 * handled by memory_stretch_identity. */
static int memory_stretch_signed(int dm,int sm,int dx,int dy,int sx,int sy,
                                  int w,int h,int flipx,int flipy,u16 rop)
{
 int db,sb,row,col,i,m;long l,t,r,b,px,py;
 struct bitmap *d,*s;u8 map[16],index;u32 rgb;
 if(sm<0||(db=bi(memory[dm].bitmap))<0||(sb=bi(memory[sm].bitmap))<0||db==sb)return 0;
 d=&BITMAP(db);s=&BITMAP(sb);
 if(!memory_point(dm,&dx,&dy)||!memory_point(sm,&sx,&sy))return 0;
 l=dx<0?-(long)dx:0;t=dy<0?-(long)dy:0;
 r=(long)d->w-dx;if(r>w)r=w;
 b=(long)d->h-dy;if(b>h)b=h;
 if(flipx){px=(long)sx-s->w;if(l<px)l=px;if(r>sx)r=sx;}
 else{px=-(long)sx;if(l<px)l=px;px=(long)s->w-sx;if(r>px)r=px;}
 if(flipy){py=(long)sy-s->h;if(t<py)t=py;if(b>sy)b=sy;}
 else{py=-(long)sy;if(t<py)t=py;py=(long)s->h-sy;if(b>py)b=py;}
 if(l>=r||t>=b)return 1;
 if(!bitmap_writable(d))return 0;
 m=d->bpp==1?1:15;
 for(i=0;i<(s->bpp==1?2:16);i++){
  if(s->bpp==1&&d->bpp==1)map[i]=i;
  else if(d->bpp==1)map[i]=bitmap_rgb(s,i)==memory[sm].bkcolor;
  else{rgb=s->bpp==1?(i?memory[dm].bkcolor:memory[dm].textcolor):bitmap_rgb(s,i);map[i]=bitmap_nearest(d,rgb);}
  if(rop==0x33)map[i]^=m;
 }
 for(row=t;row<b;row++)for(col=l;col<r;col++){
  px=flipx?(long)sx-1-col:(long)sx+col;
  py=flipy?(long)sy-1-row:(long)sy+row;
  index=map[bitmap_index(s,(int)px,(int)py)];
  bitmap_put(d,dx+col,dy+row,index);
 }
 return 1;
}
#endif
static void display_scale_rows(struct dc*d,struct bitmap*s,
                               long dx,long dy,long dw,long dh,long sx,long sy,
                               long sw,long sh,long left,long top,long right,long bottom,
                               int pair)
{
 int x,y,end;
 for(y=(int)top;y<bottom;y++){
  u16 yy=(u16)(sy+((long)y-dy)*sh/dh);
  for(x=(int)left;x<right;x=end){
   u8 index=stretch_index(s,(u16)(sx+((long)x-dx)*sw/dw),yy,pair);u32 rgb;
   for(end=x+1;end<right;end++)
    if(stretch_index(s,(u16)(sx+((long)end-dx)*sw/dw),yy,pair)!=index)break;
   rgb=s->bpp==1?(index?d->bkcolor:d->textcolor):bitmap_rgb(s,index);
   GrSetGCForeground(d->gc,rgb_to_gr(rgb));
   GrFillRect(d->wid,d->gc,x,y,end-x,1);
  }
 }
}

/* Positive mapped BitBlt copies the source device rectangle into the
 * transformed destination device extent. Validate full source bounds
 * and clip in device coordinates before writing any pixels. */
static u32 __attribute__((noinline,noclone))
display_scaled_copy(struct dc*d,int m,long dx,long dy,long dw,long dh,
                               long sx,long sy,long sw,long sh)
{
 int b,limitx,limity;long left,top,right,bottom;
 struct bitmap*s;GR_SCREEN_INFO si;GR_GC_INFO old;
 if(!d||m<0||(b=bi(memory[m].bitmap))<0||
    d->stretchmode<1||d->stretchmode>3||dw<=0||dh<=0||sw<=0||sh<=0)return 0;
 if((dw<sw||dh<sh)&&d->stretchmode!=3)return 0;
 s=&BITMAP(b);
 if(sx<0||sy<0||sx+sw>s->w||sy+sh>s->h)return 0;
 if(d->w){limitx=d->w->cw;limity=d->w->ch;}
 else{GrGetScreenInfo(&si);limitx=si.cols;limity=si.rows;}
 left=dx<0?0:dx;top=dy<0?0:dy;right=dx+dw;bottom=dy+dh;
 if(right>limitx)right=limitx;if(bottom>limity)bottom=limity;
 if(left>=right||top>=bottom)return 1;
 GrGetGCInfo(d->gc,&old);GrSetGCMode(d->gc,GR_MODE_COPY);
 display_scale_rows(d,s,dx,dy,dw,dh,sx,sy,sw,sh,left,top,right,bottom,0);
 restore_bitmap_fg(d,&old);GrSetGCMode(d->gc,old.mode);
 return 1;
}

u32 g_StretchBlt(u16 ss,u16 ap)
{
 struct dc*d=dc_get(AW(22));int m=di(AW(12)),dm=di(AW(22)),b,limitx,limity,pair;u32 rop=AL(0);
 long dx=(i16)AW(20),dy=(i16)AW(18),dw=(i16)AW(16),dh=(i16)AW(14);
 long sx=(i16)AW(10),sy=(i16)AW(8),sw=(i16)AW(6),sh=(i16)AW(4),left,top,right,bottom;
 struct bitmap*s;GR_SCREEN_INFO si;GR_GC_INFO old;
 int ax,ay,bx,by,srcx,srcy;
 if(dm>=0){
#if W16_RM_RESOURCE_BITMAPS
  if(ap>0xffe8u||dw<=0||dh<=0||(rop!=0x00cc0020UL&&rop!=0x00330008UL)
     ||dw!=(sw<0?-sw:sw)||dh!=(sh<0?-sh:sh))return 0;
  if(sw<0||sh<0||rop==0x00330008UL)
   return memory_stretch_signed(dm,m,dx,dy,sx,sy,dw,dh,sw<0,sh<0,(u16)(rop>>16));
#else
  if(ap>0xffe8u||rop!=0x00cc0020UL||dw<=0||dh<=0||dw!=sw||dh!=sh)return 0;
#endif
  return memory_stretch_identity(dm,m,dx,dy,sx,sy,dw,dh);
 }
 if(!d||m<0||(b=bi(memory[m].bitmap))<0)return 0;
 if((rop!=0x00cc0020UL&&rop!=0x008800c6UL
#if W16_RM_RESOURCE_BITMAPS
     &&rop!=0x00bb0226UL
#endif
    )||dw<=0||dh<=0||sw<=0||sh<=0)return 0;
 pair=d->stretchmode==1;
 if(d->stretchmode<1||d->stretchmode>3)return 0;
 /* Logical destination extents are transformed without losing the source phase.
  * Mirrored destination extents remain explicitly unsupported here. */
 if(dx+dw>32767L||dy+dh>32767L)return 0;
 ax=(int)dx;ay=(int)dy;bx=(int)(dx+dw);by=(int)(dy+dh);
 srcx=(int)sx;srcy=(int)sy;
 if(!gdi_map_point(d,&ax,&ay)||!gdi_map_point(d,&bx,&by)||
    !memory_point(m,&srcx,&srcy))return 0;
 sx=srcx;sy=srcy;
 dx=ax;dy=ay;dw=(long)bx-ax;dh=(long)by-ay;
 if(dw<=0||dh<=0)return 0;
 /* For positive enlargement no source rows or columns are discarded. */
 if(dw>=sw&&dh>=sh)pair=0;
 else if(d->stretchmode==2)return 0;
 if(pair&&(dw!=sw||sh!=2*dh))return 0;
 s=&BITMAP(b);
 if(sx<0||sy<0||sx+sw>s->w||sy+sh>s->h)return 0;
 if(d->w){limitx=d->w->cw;limity=d->w->ch;}
 else{GrGetScreenInfo(&si);limitx=si.cols;limity=si.rows;}
 left=dx<0?0:dx;top=dy<0?0:dy;right=dx+dw;bottom=dy+dh;
 if(right>limitx)right=limitx;if(bottom>limity)bottom=limity;
 if(left>=right||top>=bottom)return 1;
 GrGetGCInfo(d->gc,&old);
#if W16_RM_RESOURCE_BITMAPS
 if(s->bpp==1&&dw>=sw&&dh>=sh&&rop!=0x00cc0020UL&&
    bitmap_scale_mask(s,d,&old,left,top,right-left,bottom-top,
                      left-dx,top-dy,sx,sy,sw,sh,dw,dh,rop==0x00bb0226UL))return 1;
 if(rop==0x00bb0226UL)return 0;
#endif
 if(rop==0x008800c6UL&&!(old.mode&0x2000))return 0;
 GrSetGCMode(d->gc,rop==0x008800c6UL?GR_MODE_AND:GR_MODE_COPY);
 if(!pair&&rop==0x00cc0020UL&&s->bpp==4&&dw==sw&&dh==sh){
  display_device4(d,s,(int)left,(int)top,(int)(sx+left-dx),(int)(sy+top-dy),
                (int)(right-left),(int)(bottom-top),&old,1);
  goto restore;
 }
 if(pair&&rop==0x00cc0020UL&&
#if W16_RM_RESOURCE_BITMAPS
    (s->bpp==1||!bitmap_asset(s))&&
#endif
    stretch_pair_bitmap(s,d,&old,(int)(sx+left-dx),(int)(sy+2*(top-dy)),
                      (int)left,(int)top,(int)(right-left),(int)(bottom-top)))goto restore;
 display_scale_rows(d,s,dx,dy,dw,dh,sx,sy,sw,sh,left,top,right,bottom,pair);
restore:
 restore_bitmap_fg(d,&old);GrSetGCMode(d->gc,old.mode);
 return 1;
}

/* DIB scan bands use bottom-up numbering and a band-local far buffer. No
 * full-image staging allocation: a 640x480 DDB remains in its existing banks.
 * BI_RGB indexed RGB and SetDIBits logical-palette tables are supported. */
static int dib_span(u16 s,u16 o,u32 n)
{return s && (u32)o+n<=65536UL && ((u32)s<<4)+o+n<=0x100000UL;}
static u32 dib_long(u16 s,u16 o)
{return (u32)rd16(s,o)|((u32)rd16(s,o+2)<<16);}
static void dib_wlong(u16 s,u16 o,u32 v)
{wr16(s,o,(u16)v);wr16(s,o+2,(u16)(v>>16));}
/* The read and write handlers share all checked header, palette and
 * scan-band geometry. Only GetDIBits emits metadata/pixels; its output
 * code can remain in the existing asset overlay. */
struct dib_scan {u16 size,depth,colors,step,stride,count;};
static struct bitmap *dib_target(u16 hdc,u16 hb,u16 is,u16 io,struct dib_scan *scan)
{
 int i=bi(hb);u32 size;
 if(i<0||(!dc_get(hdc)&&di(hdc)<0)||!dib_span(is,io,4))return 0;
 size=dib_long(is,io);
 if((size!=40&&size!=12)||!dib_span(is,io,size))return 0;
 scan->size=(u16)size;scan->depth=rd16(is,io+(size==12?10:14));
 return &BITMAP(i);
}
static int dib_layout(struct bitmap *b,u16 is,u16 io,u16 bs,u16 bo,
                      u16 start,u16 count,u16 usage,int get,struct dib_scan *scan)
{
 int core=scan->size==12;u16 depth=scan->depth;u32 w,h,colors,stride,bytes;
 if(depth!=1&&depth!=4)return 0;
 w=core?rd16(is,io+4):dib_long(is,io+4);h=core?rd16(is,io+6):dib_long(is,io+8);
 if(w!=b->w||h!=b->h||rd16(is,io+(core?8:12))!=1||(!core&&dib_long(is,io+16)))return 0;
 if(get&&depth!=b->bpp)return 0;
 colors=core?1U<<depth:dib_long(is,io+32);if(!colors)colors=1U<<depth;
 if(colors>(1U<<depth))return 0;
 scan->step=usage?2:core?3:4;
 /* Get emits the complete native palette, not a silently truncated table. */
 if(get)colors=1U<<depth;
 if(!dib_span(is,io,scan->size+colors*scan->step))return 0;
 stride=((w*depth+31)/32)*4;
 if(start>=h)return 0;if(count>h-start)count=(u16)(h-start);
 bytes=stride*count;
 if((bs||bo)&&!dib_span(bs,bo,bytes))return 0;
 if(!get&&(!count||(!bs&&!bo)))return 0;
 scan->colors=(u16)colors;scan->stride=(u16)stride;scan->count=count;
 return 1;
}
static u32 bitmap_dib_transfer(u16 hdc,u16 hb,u16 start,u16 count,
                               u16 bs,u16 bo,u16 is,u16 io,u16 usage)
{
 struct dib_scan scan;struct bitmap*b;
 u32 rgb;u16 x,y,row,at,j,depth;
 u8 map[16],v,shift,entry[4];u16 pal=0;struct dc*dc;
 GR_PALETTE*p=(GR_PALETTE*)w16_scratch;
 if(usage>1||!(b=dib_target(hdc,hb,is,io,&scan))||
    !dib_layout(b,is,io,bs,bo,start,count,usage,0,&scan))return 0;
 depth=scan.depth;count=scan.count;
 if(usage){
  dc=dc_get(hdc);pal=dc?dc->palette:memory[di(hdc)].palette;
  memset(p,0,sizeof(*p));GrGetSystemPalette(p);
 }
 for(j=0;j<scan.colors;j++){
  at=io+scan.size+j*scan.step;
  if(usage){
   if(!palette_entry(pal,rd16(is,at),entry))return 0;
   if(entry[3]&2){u16 k=entry[0]|((u16)entry[1]<<8);
    if(k>=p->count)return 0;rgb=(u32)p->palette[k].r|((u32)p->palette[k].g<<8)|((u32)p->palette[k].b<<16);
   }else rgb=(u32)entry[0]|((u32)entry[1]<<8)|((u32)entry[2]<<16);
  }else rgb=((u32)rd8(is,at)<<16)|((u32)rd8(is,at+1)<<8)|rd8(is,at+2);
  map[j]=bitmap_nearest(b,rgb);
 }
 /* Validate every source index before modifying any destination pixel. */
 for(y=0;y<count;y++)for(x=0;x<b->w;x++){
  v=rd8(bs,bo+(u16)((u32)y*scan.stride)+x/(8/depth));shift=depth==1?7-(x&7):(x&1)?0:4;
  if(((v>>shift)&((1U<<depth)-1))>=scan.colors)return 0;
 }
 if(!bitmap_writable(b))return 0;
 for(y=0;y<count;y++){
  row=b->h-1-start-y;at=bo+(u16)((u32)y*scan.stride);
  for(x=0;x<b->w;x++){
   v=rd8(bs,at+x/(8/depth));shift=depth==1?7-(x&7):(x&1)?0:4;
   bitmap_put(b,x,row,map[(v>>shift)&((1U<<depth)-1)]);
  }
 }
 return count;
}
u32 g_SetDIBits(u16 ss,u16 ap)
{return bitmap_dib_transfer(AW(16),AW(14),AW(12),AW(10),AW(8),AW(6),AW(4),AW(2),AW(0));}
u32 g_GetDIBits(u16 ss,u16 ap)
{
 u16 hdc=AW(16),hb=AW(14),start=AW(12),count=AW(10),bs=AW(8),bo=AW(6),is=AW(4),io=AW(2),usage=AW(0);
 struct bitmap*b;struct dib_scan scan;
 u16 x,y,row,at,j,depth;u8 index,shift;u32 rgb;
 if(usage||!(b=dib_target(hdc,hb,is,io,&scan)))return 0;
 if(!bs&&!bo&&!scan.depth){
  if(scan.size==12){wr16(is,io+4,b->w);wr16(is,io+6,b->h);wr16(is,io+8,1);wr16(is,io+10,b->bpp);}
  else{
   dib_wlong(is,io+4,b->w);dib_wlong(is,io+8,b->h);wr16(is,io+12,1);wr16(is,io+14,b->bpp);
   dib_wlong(is,io+16,0);dib_wlong(is,io+20,(u32)(((b->w*b->bpp+31)/32)*4)*b->h);
   dib_wlong(is,io+24,0);dib_wlong(is,io+28,0);dib_wlong(is,io+32,1U<<b->bpp);dib_wlong(is,io+36,0);
  }return b->h;
 }
 if(!dib_layout(b,is,io,bs,bo,start,count,usage,1,&scan))return 0;
 depth=scan.depth;count=scan.count;
 for(j=0;j<scan.colors;j++){
  rgb=bitmap_rgb(b,j);at=io+scan.size+j*scan.step;
  wr8(is,at,(u8)(rgb>>16));wr8(is,at+1,(u8)(rgb>>8));wr8(is,at+2,(u8)rgb);if(scan.size!=12)wr8(is,at+3,0);
 }
 if(scan.size!=12){dib_wlong(is,io+20,(u32)scan.stride*b->h);dib_wlong(is,io+32,scan.colors);}
 if(!bs&&!bo)return b->h;
 for(y=0;y<count;y++){
  row=b->h-1-start-y;at=bo+(u16)((u32)y*scan.stride);
  /* Zero alignment and unused tail bits, then pack high nibble/bit first. */
  for(j=0;j<scan.stride;j++)wr8(bs,at+j,0);
  for(x=0;x<b->w;x++){
   j=at+x/(8/depth);shift=depth==1?7-(x&7):(x&1)?0:4;
   index=bitmap_index(b,x,row);wr8(bs,j,rd8(bs,j)|(index<<shift));
  }
 }
 return count;
}

/* CreateDIBitmap produces a device-colour DDB. lpHeader and lpInfo can differ;
 * the former supplies dimensions, the latter supplies the initialization data.
 * Unsupported compression, depth, direction, or far span fails atomically. */
static int dib_dimensions(u16 seg,u16 off,u16 *w,u16 *h)
{
 u32 size,x,y;int core;
 if(!dib_span(seg,off,4))return 0;
 size=dib_long(seg,off);core=size==12;
 if((!core&&size!=40)||!dib_span(seg,off,size))return 0;
 x=core?rd16(seg,off+4):dib_long(seg,off+4);
 y=core?rd16(seg,off+6):dib_long(seg,off+8);
 if(!x||!y||x>640||y>480||rd16(seg,off+(core?8:12))!=1)return 0;
 if(rd16(seg,off+(core?10:14))!=1&&rd16(seg,off+(core?10:14))!=4)return 0;
 if(!core&&dib_long(seg,off+16))return 0;
 *w=x;*h=y;return 1;
}
static int dib_device_bitmap(u16 hdc,u16 width,u16 height)
{
 GR_PALETTE*p=(GR_PALETTE*)w16_scratch;int i,j;
 if(!dc_get(hdc)&&di(hdc)<0)return -1;
 memset(p,0,sizeof(*p));GrGetSystemPalette(p);if(p->count<1||p->count>16)return -1;
 i=allocate_bitmap(width,height,4);if(i<0)return -1;
 for(j=0;j<16;j++){
  BITMAP(i).palette[j].r=p->palette[j].r;
  BITMAP(i).palette[j].g=p->palette[j].g;
  BITMAP(i).palette[j].b=p->palette[j].b;
 }
 BITMAP(i).used=1;return i;
}
u32 g_CreateDIBitmap(u16 ss,u16 ap)
{
 u16 width,height,hdc=AW(18),usage=AW(0);u32 init=AL(10);int i;
 if(usage>1||(init!=0&&init!=4)||!dib_dimensions(AW(16),AW(14),&width,&height))return 0;
 i=dib_device_bitmap(hdc,width,height);if(i<0)return 0;
 if(init==4&&bitmap_dib_transfer(hdc,BBASE+2*i,0,height,AW(8),AW(6),AW(4),AW(2),usage)!=height){
  release_bitmap(i);return 0;
 }
 return BBASE+2*i;
}

/* SetDIBitsToDevice consumes scan-band-local bits, with bottom-up source
 * coordinates, and never changes a DC's selected bitmap or colours. */
u32 g_SetDIBitsToDevice(u16 ss,u16 ap)
{
 u16 hdc=AW(26),width,height,count=AW(10),start=AW(12);
 struct dc*d=dc_get(hdc);int dm=di(hdc),i,db=-1,row,col,x,y,dw,dh;
 long dx=(i16)AW(24),dy=(i16)AW(22),sx=(i16)AW(16),sy,ww=AW(20),hh=AW(18),top,bottom,q;
 GR_SCREEN_INFO screen;GR_GC_INFO old;struct bitmap*s;
 if((!d&&dm<0)||!ww||!hh||AW(0)>1||!dib_dimensions(AW(4),AW(2),&width,&height)||start>=height||!count)return 0;
 if(count>height-start)count=height-start;
 sy=(long)height-(i16)AW(14)-hh;
 x=dx;y=dy;if(!(dm>=0?memory_point(dm,&x,&y):gdi_map_point(d,&x,&y)))return 0;
 dx=x;dy=y;
 if(dm>=0){db=bi(memory[dm].bitmap);if(db<0)return 0;dw=BITMAP(db).w;dh=BITMAP(db).h;}
 else if(d->w){dw=d->w->cw;dh=d->w->ch;}
 else{GrGetScreenInfo(&screen);dw=screen.cols;dh=screen.rows;}
 /* Only the supplied scan band is valid; clipping keeps destination phase. */
 top=(long)height-start-count;bottom=(long)height-start;
 if(sy<top){q=top-sy;sy+=q;dy+=q;hh-=q;}
 if(sy+hh>bottom)hh=bottom-sy;
 if(hh<=0||!clip_axis(&dx,&sx,&ww,dw,width)||!clip_axis(&dy,&sy,&hh,dh,height))return 0;
 i=dib_device_bitmap(hdc,width,height);if(i<0)return 0;s=&BITMAP(i);
 if(bitmap_dib_transfer(hdc,BBASE+2*i,start,count,AW(8),AW(6),AW(4),AW(2),AW(0))!=count){
  release_bitmap(i);return 0;
 }
 if(dm>=0){
  u8 map[16];if(!bitmap_writable(&BITMAP(db))){release_bitmap(i);return 0;}
  for(col=0;col<16;col++)map[col]=bitmap_nearest(&BITMAP(db),bitmap_rgb(s,col));
  for(row=0;row<hh;row++)for(col=0;col<ww;col++)
   bitmap_put(&BITMAP(db),dx+col,dy+row,map[bitmap_index(s,sx+col,sy+row)]);
 }else{
  GrGetGCInfo(d->gc,&old);GrSetGCMode(d->gc,GR_MODE_COPY);
  display_device4(d,s,dx,dy,sx,sy,ww,hh,&old,1);
  restore_bitmap_fg(d,&old);GrSetGCMode(d->gc,old.mode);
 }
 release_bitmap(i);return hh;
}

/* Losslessly packed from the same proportional font used by screen DCs. */

u16 bitmap_textmode(u16 h,u16 value,int align)
{
 int m=di(h);u16 old;if(m<0)return 0;
 if(align){old=memory[m].textalign;memory[m].textalign=value;}
 else{if(value!=1&&value!=2)return 0;old=memory[m].bkmode;memory[m].bkmode=value;}
 return old;
}
u16 bitmap_get_textalign(u16 h)
{
 int m=di(h);return m<0?0:memory[m].textalign;
}
int bitmap_text(u16 h,int x,int y,u16 seg,u16 off,int n,u16 opts,const int *rc)
{
 struct bitmap *b;struct memory_dc *d;int m=di(h),bb,k,row,col,cw;long width=0,cell;struct text_justify j;
 u16 a;u8 fg,bg,c;long px,py,drawx,tx,ty,left=0,top=0,right,bottom;static int checked,compatible;
 if(m<0||(bb=bi(memory[m].bitmap))<0||n<0||n>128||(u32)off+n>65536UL)return 0;
 if(!checked){
  int i;GR_SIZE sw,sh,sb;char ch;
  compatible=1;
  for(i=0;i<256;i++){ch=(char)i;gdi_text_size(&ch,1,&sw,&sh,&sb);
   if(sw!=rasterfont_width(i)||sh!=13||sb!=11){
    wlog("w16: memory text font mismatch char %u native %d/%d/%d expected %u/13/11\n",i,sw,sh,sb,rasterfont_width(i));compatible=0;break;}}
  checked=1;
 }
 if(!compatible)return 0;
 d=&memory[m];b=&BITMAP(bb);a=d->textalign;j=d->justify;
 for(k=0;k<n;k++){c=rd8(seg,off+k);cell=rasterfont_width(c);if(c==32)cell+=justify_step(&j);width+=cell;}
 if(width<0||width>32767L)return 0;
 j=d->justify;
 if(a&1){x=d->curx;y=d->cury;}
 tx=x;ty=y;
 if((a&6)==6)tx-=width/2;else if(a&2)tx-=width;
 if((a&24)==24)ty-=11;else if(a&8)ty-=13;
 if(tx< -32768L||tx>32767L||ty< -32768L||ty>32767L)return 0;
 x=tx;y=ty;
 if(!memory_point(m,&x,&y))return 0;
 right=b->w;bottom=b->h;
 /* Text and clip rectangle are in the same logical coordinate system.
  * Keep wide endpoints until intersected with the selected owned DDB. */
 if(rc&&(opts&4)){
  if(rc[0]>rc[2]||rc[1]>rc[3])return 0;
  tx=(long)d->vx-d->wx;ty=(long)d->vy-d->wy;
  if(rc[0]+tx>left)left=rc[0]+tx;
  if(rc[1]+ty>top)top=rc[1]+ty;
  if(rc[2]+tx<right)right=rc[2]+tx;
  if(rc[3]+ty<bottom)bottom=rc[3]+ty;
 }
 if(n&&!bitmap_writable(b))return 0;
 if(rc&&(opts&2)&&!bitmap_opaque_rect(h,rc[0],rc[1],rc[2],rc[3]))return 0;
 fg=bitmap_nearest(b,d->textcolor);bg=bitmap_nearest(b,d->bkcolor);drawx=x;
 for(k=0;k<n;k++){
  c=rd8(seg,off+k);
  if(c==32&&j.count){
    cell=(long)rasterfont_width(c)+justify_step(&j);
    if(cell>0&&d->bkmode==2&&left<right&&drawx<right&&drawx+cell>left){
      int l=drawx<left?(int)left:(int)drawx,r=drawx+cell>right?(int)right:(int)(drawx+cell);
      for(row=0;row<13;row++){py=(long)y+row;if(py>=top&&py<bottom)bitmap_solid_span(b,l,r,(int)py,bg);}
    }
    drawx+=cell;continue;
  }
  if(c<32)c=32;cw=rasterfont_width(c);
  for(row=0;row<13;row++){
   u16 bits=rasterfont_row(c,row);py=(long)y+row;
   if(py<top||py>=bottom)continue;
   for(col=0;col<cw;col++){
    int ink=(bits&(0x8000u>>col))!=0;px=drawx+col;
    if(px>=left&&px<right&&(ink||d->bkmode==2))bitmap_put(b,(int)px,(int)py,ink?fg:bg);
   }
  }
  drawx+=cw;
 }
 d->justify=j;
 if(a&1)d->curx=(i16)((a&2)?(long)d->curx-width:(long)d->curx+width);
 return 1;
}
