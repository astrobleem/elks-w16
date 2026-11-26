#include "dib.h"
#include <string.h>

static u16 word(const u8 *p) { return (u16)(p[0] | ((u16)p[1] << 8)); }
static u32 dword(const u8 *p) { return word(p) | ((u32)word(p+2) << 16); }
/* Validated positive signed-WORD width and depth 1 or 4: result <=16384. */
static u16 row_stride(u16 width, u16 bpp)
{ return (u16)((((width-1) >> (bpp==1 ? 5 : 3))+1) << 2); }

#if W16_PM_SCREEN_REGION
#define RLE_PROTO ,int rle
#define RLE_ARG ,0
#else
#define RLE_PROTO
#define RLE_ARG
#endif
static int dib_parse(struct dib_info *out,dib_reader read,void *ctx,u32 length,u32 *and_pixels RLE_PROTO)
{
    struct dib_info d;
    u8 h[40], rgb[4];
    u32 w, height, used=0,mask=0;
    u16 header, entry, bpp, i;
    if (!out || !read || length<12 || !read(ctx,0,h,12)) return 0;
    if (dword(h)==12) {
#if W16_PM_SCREEN_REGION
        if (rle) return 0;
#endif
        header=12; entry=3; w=word(h+4); height=word(h+6);
        if (word(h+8)!=1) return 0;
        bpp=word(h+10);
    } else {
        if (dword(h)!=40 || length<40 || !read(ctx,12,h+12,28)) return 0;
        header=40; entry=4; w=dword(h+4); height=dword(h+8);
        if (word(h+12)!=1 || dword(h+16)!=
#if W16_PM_SCREEN_REGION
            (rle ? 2UL : 0UL)
#else
            0
#endif
            ) return 0;
        bpp=word(h+14); used=dword(h+32);
    }
    if(and_pixels) {
        if(height&1)return 0;
        height/=2;
        if(w>32 || height>32)return 0;
    }
    if (!w || w>32767 || !height || height>32767 ||
        (bpp!=1 && bpp!=4) || used>(1u<<bpp)) return 0;
    d.width=(u16)w; d.height=(u16)height; d.bpp=bpp;
    d.colors=used ? (u16)used : (1u<<bpp);
    if (header==40 && dword(h+36)>d.colors) return 0;
    d.stride=row_stride(d.width,bpp);
    d.pixels=header+d.colors*entry; d.length=length;
    if (d.pixels>length) return 0;
#if W16_PM_SCREEN_REGION
    if (rle) {
        u32 size=dword(h+20);
        if (bpp!=4 || size>length-d.pixels) return 0;
        if (size) d.length=d.pixels+size;
    } else
#endif
    if (d.height>(length-d.pixels)/d.stride) return 0;
    if(and_pixels) {
        mask=d.pixels+d.stride*d.height;
        if(d.height>(length-mask)/row_stride(d.width,1))return 0;
    }
    /* Some Windows resources have stale biSizeImage; the payload bounds govern. */
    for (i=0;i<d.colors;i++) {
        if (!read(ctx,(u16)(header+i*entry),rgb,entry)) return 0;
        d.palette[i].r=rgb[2]; d.palette[i].g=rgb[1]; d.palette[i].b=rgb[0];
    }
    for (;i<16;i++) d.palette[i].r=d.palette[i].g=d.palette[i].b=0;
    *out=d;
    if(and_pixels)*and_pixels=mask;
    return 1;
}

int dib_open(struct dib_info *out,dib_reader read,void *ctx,u32 length)
{ return dib_parse(out,read,ctx,length,0 RLE_ARG); }
int dib_icon_open(struct dib_info *out,dib_reader read,void *ctx,u32 length,u32 *and_pixels)
{ return and_pixels && dib_parse(out,read,ctx,length,and_pixels RLE_ARG); }
#if W16_PM_SCREEN_REGION
int dib_rle4_open(struct dib_info *out,dib_reader read,void *ctx,u32 length)
{ return dib_parse(out,read,ctx,length,0,1); }

struct rle_reader {
    dib_reader read;
    void *ctx;
    u32 next, end;
    u16 pos, len;
    u8 data[128];
};
static int rle_byte(struct rle_reader *s)
{
    if (s->pos==s->len) {
        u32 left=s->end-s->next;
        if (!left) return -1;
        u16 n=left>sizeof(s->data)?sizeof(s->data):(u16)left;
        if (!s->read(s->ctx,s->next,s->data,n)) return -1;
        s->pos=0;s->len=n;s->next+=n;
    }
    return s->data[s->pos++];
}
int dib_rle4_decode(const struct dib_info *d,dib_reader read,void *ctx,dib_rle4_span span,void *out)
{
    struct rle_reader s;
    u8 packed[128];
    u16 x=0,y=0,n,i,bytes;
    int count,code,v;
    if (!d || !read || !span || d->bpp!=4 || !d->width || !d->height ||
        !d->colors || d->colors>16 || d->pixels>=d->length) return 0;
    s.read=read;s.ctx=ctx;s.next=d->pixels;s.end=d->length;s.pos=s.len=0;
    for (;;) {
        if ((count=rle_byte(&s))<0 || (code=rle_byte(&s))<0) return 0;
        if (!count && code==1) return 1;       /* end of bitmap */
        if (y>=d->height) return 0;
        if (!count && !code) { x=0;y++;continue; }
        if (!count && code==2) {             /* delta: skip zero-filled pixels */
            if ((count=rle_byte(&s))<0 || (code=rle_byte(&s))<0 ||
                (u16)count>d->width-x || (u16)code>=d->height-y) return 0;
            x+=count;y+=code;continue;
        }
        n=count?(u16)count:(u16)code;
        if (n>d->width-x) return 0;         /* never bleed into the next scan */
        bytes=(n+1)/2;
        if (count) memset(packed,code,bytes);
        else {
            for (i=0;i<bytes;i++) {
                v=rle_byte(&s);if (v<0) return 0;
                packed[i]=(u8)v;
            }
            if ((bytes&1) && rle_byte(&s)<0) return 0; /* word-aligned absolute run */
        }
        for (i=0;i<n;i++)
            if (((i&1)?packed[i/2]&15:packed[i/2]>>4)>=d->colors) return 0;
        span(out,x,d->height-1-y,packed,n);
        x+=n;
    }
}
#endif
int dib_read_memory(void *ctx,u32 off,void *dst,u16 count)
{
 const struct dib_memory *m=ctx;
 if(!m || !m->data || off>m->length || count>m->length-off)return 0;
 memcpy(dst,m->data+(u16)off,count);return 1;
}

int dib_read_indices(const struct dib_info *d, dib_reader read, void *ctx,
                     u16 x,u16 y,u8 *out,u16 count)
{
    u8 packed[32];
    u16 shift, perbyte, phase, n, bytes, i, index, mask;
    u32 row;
    if (!d || !read || !out || !d->width || d->width>32767 ||
        !d->height || d->height>32767 || (d->bpp!=1 && d->bpp!=4) ||
        !d->colors || d->colors>(1u<<d->bpp) || y>=d->height ||
        x>d->width || count>d->width-x ||
        d->stride!=row_stride(d->width,d->bpp) || d->pixels>d->length ||
        d->height>(d->length-d->pixels)/d->stride) return 0;
    row=d->pixels+(u32)(d->height-1-y)*d->stride;
    shift=d->bpp==1 ? 3 : 1; perbyte=1u<<shift; mask=(1u<<d->bpp)-1;
    while (count) {
        phase=x&(perbyte-1); n=count;
        if (n>32*perbyte-phase) n=32*perbyte-phase;
        bytes=(n+phase+perbyte-1)>>shift;
        if (!read(ctx,row+(x>>shift),packed,bytes)) return 0;
        for (i=0;i<n;i++) {
            index=i+phase;
            index=(packed[index>>shift] >>
                (8-d->bpp-(index&(perbyte-1))*d->bpp)) & mask;
            if (index>=d->colors) return 0;
            out[i]=(u8)index;
        }
        out+=n; x+=n; count-=n;
    }
    return 1;
}
