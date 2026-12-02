#include "dib.h"
#include <string.h>

static u16 word(const u8 *p) { return (u16)(p[0] | ((u16)p[1] << 8)); }
static u32 dword(const u8 *p) { return word(p) | ((u32)word(p+2) << 16); }
/* Validated positive signed-WORD width and depth 1 or 4: result <=16384. */
static u16 row_stride(u16 width, u16 bpp)
{ return (u16)((((width-1) >> (bpp==1 ? 5 : 3))+1) << 2); }

static int dib_parse(struct dib_info *out,dib_reader read,void *ctx,u32 length,u32 *and_pixels
#if W16_RM_RLE4
    ,int rle
#endif
    )
{
    struct dib_info d;
    u8 h[40], rgb[4];
    u32 w, height, used=0,mask=0;
    u16 header, entry, bpp, i;
    if (!out || !read || length<12 || !read(ctx,0,h,12)) return 0;
    if (dword(h)==12) {
#if W16_RM_RLE4
        if (rle) return 0;
#endif
        header=12; entry=3; w=word(h+4); height=word(h+6);
        if (word(h+8)!=1) return 0;
        bpp=word(h+10);
    } else {
        if (dword(h)!=40 || length<40 || !read(ctx,12,h+12,28)) return 0;
        header=40; entry=4; w=dword(h+4); height=dword(h+8);
        if (word(h+12)!=1 || dword(h+16)!=
#if W16_RM_RLE4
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
#if W16_RM_RLE4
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
{ return dib_parse(out,read,ctx,length,0
#if W16_RM_RLE4
    ,0
#endif
    ); }
int dib_icon_open(struct dib_info *out,dib_reader read,void *ctx,u32 length,u32 *and_pixels)
{ return and_pixels && dib_parse(out,read,ctx,length,and_pixels
#if W16_RM_RLE4
    ,0
#endif
    ); }
#if W16_RM_RLE4
int dib_rle4_open(struct dib_info *out,dib_reader read,void *ctx,u32 length)
{ return dib_parse(out,read,ctx,length,0,1); }

int dib_rle4_decode(const struct dib_info *d,dib_reader read,void *ctx,
                    dib_rle4_pixel pixel,void *out)
{
    u8 pair[2], literal[128];
    u16 x=0,y=0,n,bytes,i,index;
    u32 at=d->pixels;
    while (at<=d->length && d->length-at>=2) {
        if (!read(ctx,at,pair,2)) return 0;
        at+=2;
        if (!pair[0] && pair[1]==1) return 1;
        if (y>=d->height) return 0;
        if (!pair[0] && pair[1]==0) { x=0; y++; continue; }
        if (!pair[0] && pair[1]==2) {
            if (d->length-at<2 || !read(ctx,at,pair,2)) return 0;
            at+=2;
            if (pair[0]>d->width-x || pair[1]>=d->height-y) return 0;
            x+=pair[0]; y+=pair[1];
            continue;
        }
        n=pair[0] ? pair[0] : pair[1];
        if (n>d->width-x) return 0;
        if (!pair[0]) {
            bytes=((n+1)/2+1)&~1u;
            if (bytes>d->length-at || !read(ctx,at,literal,bytes)) return 0;
            at+=bytes;
        }
        for (i=0;i<n;i++) {
            index=pair[0] ? pair[1] : literal[i/2];
            index=(i&1) ? index&15 : index>>4;
            if (index>=d->colors) return 0;
            pixel(out,x++,d->height-1-y,(u8)index);
        }
    }
    return 0;
}

/* Compact file-backed rows only use streams with explicit EOL on every
 * row; all other valid RLE4 variants can still use dib_rle4_decode. */
struct rle4_window {
    dib_reader read;
    void *ctx;
    u16 next, first, count, limit;
    u8 data[128];
};

static int rle4_byte(struct rle4_window *r)
{
    if (r->next >= r->limit) return -1;
    if (!r->count || r->next - r->first >= r->count) {
        r->first = r->next;
        r->count = r->limit - r->next;
        if (r->count > sizeof(r->data)) r->count = sizeof(r->data);
        if (!r->read(r->ctx, r->next, r->data, r->count)) {
            r->count = 0;
            return -1;
        }
    }
    return r->data[r->next++ - r->first];
}

static int rle4_row(const struct dib_info *d, struct rle4_window *r, u8 *out)
{
    u16 x = 0, i, n;
    int run, data, pair, index;
    for (;;) {
        run = rle4_byte(r);
        if (run < 0) return 0;
        data = rle4_byte(r);
        if (data < 0) return 0;
        if (!run && !data) return 1;
        if (!run && data < 3) return 0;
        n = run ? (u16)run : (u16)data;
        if (n > d->width - x) return 0;
        pair = data;
        for (i = 0; i < n; ++i, ++x) {
            if (!run && !(i & 1)) {
                pair = rle4_byte(r);
                if (pair < 0) return 0;
            }
            index = i & 1 ? pair & 15 : pair >> 4;
            if ((u16)index >= d->colors) return 0;
            if (out) {
                if (x & 1) out[x >> 1] |= (u8)index;
                else out[x >> 1] = (u8)(index << 4);
            }
        }
        if (!run && (((n + 1) >> 1) & 1) && rle4_byte(r) < 0) return 0;
    }
}

static int rle4_rows_valid(const struct dib_info *d)
{
    return d && d->bpp == 4 && d->width && d->width <= 640 &&
           d->height && d->colors && d->colors <= 16 &&
           d->stride == row_stride(d->width, 4) &&
           d->pixels < d->length && d->length <= 65535UL;
}

int dib_rle4_index_rows(const struct dib_info *d, dib_reader read, void *ctx,
                        u16 *rows, u16 count)
{
    u16 y;
    struct rle4_window r;
    if (!rle4_rows_valid(d) || !read || !rows || count <= d->height) return 0;
    r.read = read; r.ctx = ctx; r.count = 0;
    r.next = (u16)d->pixels; r.limit = (u16)d->length;
    for (y = 0; y < d->height; ++y) {
        rows[y] = r.next;
        if (!rle4_row(d, &r, 0)) return 0;
    }
    rows[d->height] = r.next;
    return rle4_byte(&r) == 0 && rle4_byte(&r) == 1;
}

int dib_rle4_read_row(const struct dib_info *d, dib_reader read, void *ctx,
                     u16 start, u16 end, u8 *out, u16 count)
{
    struct rle4_window r;
    if (!rle4_rows_valid(d) || !read || !out || count < d->stride ||
        start < d->pixels || end < start || end > d->length) return 0;
    r.read = read; r.ctx = ctx; r.count = 0; r.next = start; r.limit = end;
    memset(out, 0, (u16)d->stride);
    return rle4_row(d, &r, out) && r.next == end;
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
