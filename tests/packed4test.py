#!/usr/bin/env python3
"""Replay the opt-in display escape, Nano-X packets and both native pixel layouts."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
patch = (root / "patches/nanox-packed4.patch").read_text()
gdi = (root / "src/gdi.c").read_text()


def added(filename):
    chunk = patch.split("+++ b/src/" + filename + "\n")[1].split("--- a/src/")[0]
    return "\n".join(line[1:] for line in chunk.splitlines() if line.startswith("+"))


def function(source, name):
    i = source.index(name)
    return source[i:source.index("\n}", i)+2]


# Compile the actual wire types and drawing code. Simulate the VGA plane
# mask, not the transposition. Compare every byte to an independent oracle.
common = r"""
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <assert.h>
typedef uint8_t u8, BYTE8;
typedef uint16_t u16, IDTYPE, UINT16;
typedef int16_t i16, INT16;
typedef uint32_t u32;
typedef int GR_COORD, GR_DRAW_ID, GR_GC_ID;
typedef u8 *FARADDR;
#define PSF_SCREEN 1
#define MWPF_PALETTE 2
#define MWROP_COPY 0
#define GR_MODE_DRAWMASK 255
#define GR_DRAW_TYPE_WINDOW 1
#define SERVER_LOCK()
#define SERVER_UNLOCK()
#define CLIP_VISIBLE 1
#define CLIP_INVISIBLE 2
#define CLIP_PARTIAL 3
typedef struct screen *PSD;
struct screen {
    int flags,ncolors,pixtype,xres,yres;
    void (*DrawPixel)(PSD,int,int,int);
};
typedef struct { int x,y; PSD psd; } GR_DRAWABLE;
typedef struct { int mode; } GC;
static GC gc, *curgcp=&gc;
static struct screen device;
static GR_DRAWABLE win={0,0,&device};
static u8 tandy[32768], planes[4][480*80], direct[480][640];
static int vga, mode, enable, plane_mask, fixes, fast, fallback, calls;
#define BYTESPERLINE 80
#define SCREENBASE planes[0]
#define DRAWON (void)psd
#define DRAWOFF ((void)0)
#define set_enable_sr(m) (enable=(m))
#define set_write_planes(m) (plane_mask=(m))
#define select_and_set_mask(m) assert((m)==255)
#define set_op(m) assert((m)==0)
static void put(u8 *where, unsigned pixel)
{
    int p=0;
    assert(!enable && where>=SCREENBASE && where<SCREENBASE+sizeof(planes[0]));
    while (p<4 && plane_mask!=(1<<p)) ++p;
    assert(p<4);
    planes[p][where-SCREENBASE]=(u8)pixel;
}
#define PUTBYTE_FP(a,v) put((a),(v))
static FARADDR pixeladdr(PSD p,int x,int y)
{
    assert(!vga && x>=0 && x<p->xres && y>=0 && y<p->yres);
    return tandy+(y%4)*8192+(y/4)*160+x/2;
}
static void point(PSD p,int x,int y,int color)
{
    assert(x>=0 && x<p->xres && y>=0 && y<p->yres && color<=15);
    ++fallback;
    direct[y][x]=(u8)color;
}
static int GsPrepareDrawing(int id,int g,GR_DRAWABLE **w)
{
    *w=&win;
    return id==3 && g==4;
}
static int GdClipArea(PSD p,int x,int y,int r,int b)
{
    if(mode==2) return CLIP_INVISIBLE;
    return x>=0 && y>=0 && r<p->xres && b<p->yres && mode==0 ? CLIP_VISIBLE : CLIP_PARTIAL;
}
static int GdClipPoint(PSD p,int x,int y)
{
    return x>=0 && y>=0 && x<p->xres && y<p->yres && !(mode==1 && x==3);
}
static void GdFixCursor(PSD p) { assert(p==&device); ++fixes; }
"""
drivers = added("drivers/tandy4.c").replace("screen_packed4", "tandy_row") + "\n"
drivers += added("drivers/vgaplan4_vga.c").replace("screen_packed4", "vga_row") + "\n"
drivers += r"""
void screen_packed4(PSD p,int x,int y,unsigned w,unsigned sx,unsigned sy,const u8 *data)
{
    ++fast;
    assert(!(x&7) && !((sx*w)&7) && mode==0 && x>=0 && y>=0);
    assert(x+(int)(w*sx)<=p->xres && y+(int)sy<=p->yres);
    if(vga) vga_row(p,x,y,w,sx,sy,data);
    else tandy_row(p,x,y,w,sx,sy,data);
}
"""
packet = added("nanox/nxproto.h") + r"""
typedef char check_header[sizeof(nxPacked4Req)==16 ? 1 : -1];
static struct { nxPacked4Req header; u8 payload[320]; } packet;
#define GetReqLen(r) ((r)->length)
#define GetReqVarLen(r) ((r)->length-sizeof(*(r)))
#define GetReqData(r) ((void *)((r)+1))
#define LOCK(n) ((void)0)
#define UNLOCK(n) GrPacked4Wrapper(&packet)
#define AllocReqExtra(name,n) request(n)
static nxPacked4Req *request(unsigned bytes)
{
    assert(bytes<=320);
    ++calls;
    packet.header.reqType=GrNumPacked4;
    packet.header.hilength=0;
    packet.header.length=16+bytes;
    return &packet.header;
}
"""
server = function(added("nanox/srvfunc.c"), "void GrPacked4(")
wrapper = "static void " + function(added("nanox/srvnet.c"), "GrPacked4Wrapper(")
client = function(added("nanox/client.c"), "void GrPacked4(")
guest = r"""
#define W16_PACKED4 0x5744
#define GR_MODE_HAVE_PACKED4 0x8000U
#define W16_SCRATCH 2049
#define GR_MODE_COPY 0
#define GS(d) (d)
#define gs_mode(d,m) assert((d)->gc==4 && (m)==0)
struct dc { int w,mapmode,wid,gc; };
static struct dc dc={1,1,3,4};
static struct dc *dc_get(u16 h) { return h==2 ? &dc : NULL; }
static int srv_packed4, shift;
static u8 mem[1048576], w16_scratch[W16_SCRATCH];
static int gdi_map_point(struct dc *d,int *x,int *y)
{
    (void)d;
    *x+=shift; *y+=shift;
    return shift!=99;
}
static void fcopy_in(void *dst, u16 s,u16 o,u16 n)
{
    assert((unsigned)o+n<=65536);
    memcpy(dst,mem+16*s+o,n);
}
static u16 rd16(u16 s,u16 o)
{
    u16 word;
    fcopy_in(&word,s,o,2);
    return word;
}
typedef struct { u8 r,g,b; } GR_PALENTRY;
typedef struct { int count; GR_PALENTRY palette[16]; } GR_PALETTE;
typedef struct { int ncolors; } GR_SCREEN_INFO;
#define AW(n) rd16(ss,ap+(n))
#define GrGetScreenInfo(p) ((p)->ncolors=16)
#define GrGetSystemPalette(p) ((p)->count=16)
#define wr32(s,o,v) ((void)(v))
"""
guest += function(gdi, "static int dc_guest_span(") + "\n"
guest += gdi[gdi.index("struct packed4 {"):gdi.index("\n#endif", gdi.index("struct packed4 {"))]
guest += "\n" + function(gdi, "u32 g_Escape(")
checks = r"""
static int escape(u16 fn, u16 size, u16 o, u16 s)
{
    u16 args[7]={0,0,o,s,size,fn,2};
    memcpy(mem+16,args,14);
    return g_Escape(1,0);
}
static int submit(struct packed4 b)
{
    memcpy(mem+32,&b,sizeof(b));
    return escape(W16_PACKED4,16,0,2);
}
static void test_descriptor(void)
{
    struct packed4 b={0,0,320,4,8192,2,3,0,4096},q;
    int before;
    u16 fn=W16_PACKED4;
    memcpy(mem+32,&fn,2);
    assert(!escape(8,2,0,2));
    assert(!submit(b));
    srv_packed4=1;
    memcpy(mem+32,&fn,2);
    assert(escape(8,2,0,2));
    dc.w=0;
    assert(!escape(8,2,0,2) && !submit(b));
    dc.w=1;
    dc.mapmode=8;
    assert(!submit(b));
    dc.mapmode=1;
    shift=99; assert(!submit(b)); shift=0;
    assert(!escape(W16_PACKED4,15,0,2));
    assert(!escape(W16_PACKED4,16,65521,2));
    assert(!escape(W16_PACKED4,16,1,65535));
    before=calls;
#define BAD(field,value) q=b; q.field=value; assert(!submit(q) && calls==before)
    BAD(width,0); BAD(width,321); BAD(width,65535); BAD(rows,0);
    BAD(rows,161); BAD(rows,65535); BAD(sx,0); BAD(sx,3); BAD(sy,0); BAD(sy,5);
    BAD(top,32760); BAD(pitch,159); BAD(pitch,65535); BAD(off,40960);
    BAD(seg,65535); BAD(seg,0);
    b.off=65536-3*8192-160;
    memset(mem+65536+b.off,0x12,160);
    memset(mem+65536+b.off+8192,0x34,160);
    memset(mem+65536+b.off+16384,0x56,160);
    memset(mem+65536+b.off+24576,0x78,160);
    b.left=b.top=-8; shift=8;
    assert(submit(b) && calls==before+4 && fast==4);
    for(int j=0;j<12;++j) for(int k=0;k<4;k++) {
        unsigned odd=2*(j/3)+1;
        for(int i=0;i<80;i++)
            assert(planes[k][j*80+i]==((odd>>k&1)*204+((odd+1)>>k&1)*51));
    }
    shift=0;
    puts("Packed4 negotiation, segment limits, mapping and interleaved bands passed.");
}
static void test_native(void)
{
    u8 bits[320],want[4][480*80],flat[32768];
    for(unsigned i=0;i<320;i++) bits[i]=(i*73+183) & 255;
    for(vga=0;vga<=1;vga++) for(int sx=1;sx<=2;sx++) for(int sy=1;sy<=4;sy++) {
        int w=vga ? 640 : 320,h=vga ? 480 : 200;
        device.xres=w; device.yres=h;
        memset(planes,0xa5,sizeof(planes)); memset(want,0xa5,sizeof(want));
        memset(tandy,0xa5,sizeof(tandy)); memset(flat,0xa5,sizeof(flat));
        for(int n=0;n<4;n++) {
            int x=n==0 ? 0 : (n==1 ? 8 : w-16), y=n==0 ? 0 : (n==1 ? 3 : h-sy);
            int width=(n==0 ? w : (n==1 ? w/2 : 8))/sx;
            int f=fast;
            GrPacked4(3,4,x,y,width,sx,sy,bits);
            assert(fast==f+1 && (!vga || (plane_mask==15 && enable==15)));
            for(int j=y;j<y+sy;j++) for(int i=x;i<x+width*sx;i++) {
                int k=(i-x)/sx, c=(bits[k/2]>>(k%2 ? 0 : 4))&15;
                if(vga) for(int p=0;p<4;p++) {
                    u8 *dst=&want[p][j*80+i/8],mask=128>>(i%8);
                    *dst=(*dst&~mask)|((c>>p&1) ? mask : 0);
                } else {
                    u8 *dst=&flat[j%4*8192+j/4*160+i/2];
                    if(i%2) *dst=(*dst&240)|c;
                    else *dst=(*dst&15)|(c*16);
                }
            }
            assert(!memcmp(planes,want,sizeof(planes)));
            assert(!memcmp(flat,tandy,sizeof(flat)));
        }
    }
    puts("All colors, VGA plane masks, Tandy banks, repeats and edges passed.");
}
static void test_clip(void)
{
    u8 bits[8]={0x01,0x23,0x45,0x67,0x89,0xab,0xcd,0xef};
    int n;
    vga=1;
    fast=fallback=fixes=0;
    memset(direct,0xcc,sizeof(direct));
    mode=1; win.x=1; win.y=2;
    GrPacked4(3,4,-4,-3,15,2,3,bits);
    assert(!fast && fallback==52 && fixes==1);
    for(int y=0;y<3;y++) for(int x=0;x<30;x++)
        assert(direct[y][x]==((y==2 || x==3 || x>=27) ? 204 : (x+3)/2));
    mode=0;
    GrPacked4(3,4,638,477,9,1,4,bits);
    assert(!fast && fallback==53 && !direct[479][639] && fixes==2);
    GrPacked4(3,4,0,1,5,1,1,bits);
    assert(fallback==58 && fixes==3 && direct[3][5]==4 && direct[3][6]==204);
    mode=2; GrPacked4(3,4,0,0,8,1,1,bits);
    mode=0; gc.mode=1; GrPacked4(3,4,0,0,8,1,1,bits); gc.mode=0;
    device.ncolors=2; GrPacked4(3,4,0,0,8,1,1,bits); device.ncolors=16;
    GrPacked4(3,4,32767,32767,8,1,1,bits);
    GrPacked4(3,4,-32768,0,8,1,1,bits);
    GrPacked4(0,4,0,0,8,1,1,bits);
    GrPacked4(3,0,0,0,8,1,1,bits);
    n=calls;
    GrPacked4(3,4,0,0,641,1,1,bits);
    GrPacked4(3,4,0,0,8,0,1,bits);
    GrPacked4(3,4,0,0,8,1,5,bits);
    GrPacked4(3,4,0,0,8,1,1,NULL);
    assert(calls==n);
    packet.header.gcid=4;
    packet.header.hilength=1; GrPacked4Wrapper(&packet);
    packet.header.hilength=0;
    packet.header.length=4; GrPacked4Wrapper(&packet);
    packet.header.length=19; GrPacked4Wrapper(&packet);
    packet.header.length=21; GrPacked4Wrapper(&packet);
    packet.header.length=20; packet.header.sx=0; GrPacked4Wrapper(&packet);
    assert(!fast && fallback==58 && fixes==3);
    puts("Packet bounds, GC mode, non-window, partial clips and cursor fixes passed.");
}
int main(void)
{
    device=(struct screen){PSF_SCREEN,16,MWPF_PALETTE,640,480,point};
    vga=1;
    test_descriptor(); test_native(); test_clip();
    return 0;
}
"""
code = "\n".join((common, drivers, packet, "#define GrPacked4 server_draw", server,
                  wrapper, "#undef GrPacked4", client, guest, checks))
with tempfile.TemporaryDirectory() as name:
    path = Path(name)
    (path/"test.c").write_text(code)
    subprocess.run(["cc", "-std=c99", "-Wall", "-Werror", "-Wextra", "-no-pie",
                    "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                    str(path/"test.c"), "-o", str(path/"test")], check=True)
    subprocess.run([str(path/"test")], check=True, env=dict(os.environ, ASAN_OPTIONS="detect_leaks=0"))
