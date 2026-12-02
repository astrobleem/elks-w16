/* CGA BIOS mode 6 (640x200 mono) or mode 4 (320x200 four colors).
 * Both use two interleaved 8K banks; CGA_COLOR selects mode 4 at build time.
 * Recreated from the earlier elks-w16 CGA implementation for native-size use.
 * CGA_PAN optionally uses a bounded far-memory shadow; defaults remain native-size.
 * Copyright (c) 2026 elks-w16 contributors. MPL 1.1 / GPLv2 alternative,
 * as for the Microwindows drivers this integrates with.
 */
#if CGA_PAN
#include <malloc.h>
#include <string.h>
#else
#include <stddef.h>
#endif
#if ELKS
#include <malloc.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linuxmt/ntty.h>
#endif
#include "device.h"
#include "vgaplan4.h"
#include "genmem.h"
#include "genfont.h"
#include "fb.h"
#if CGA_COLOR
#define CGA_BPP 2
#define CGA_WIDTH 320
#define CGA_FORMAT MWIF_PAL2
/* BIOS palette 1, high intensity: black, cyan, magenta, white. */
const MWPALENTRY mwstdpal2[4]={
    RGBDEF(0,0,0),RGBDEF(85,255,255),RGBDEF(255,85,255),RGBDEF(255,255,255)
};
#else
#define CGA_BPP 1
#define CGA_WIDTH 640
#define CGA_FORMAT MWIF_MONOBYTEMSB
#endif
#define CGA_PPB (8/CGA_BPP)
#define CGA_MASK ((1u<<CGA_BPP)-1)
DEFINE_applyOpR
#ifndef CGA_BASE
#define CGA_BASE MK_FP(0xb800,0)
#endif
#if CGA_PAN
#ifndef CGA_VWIDTH
#define CGA_VWIDTH CGA_WIDTH
#endif
#ifndef CGA_VHEIGHT
#define CGA_VHEIGHT 300
#endif
#if CGA_VWIDTH < CGA_WIDTH || CGA_VHEIGHT < 200 || CGA_VWIDTH % (2*CGA_PPB) || (CGA_VWIDTH/CGA_PPB)*CGA_VHEIGHT > 65520L
#error Invalid CGA virtual dimensions
#endif
static FARADDR shadow;
static unsigned short shadow_seg;
int cga_viewx,cga_viewy;
/* Visible dirty rows only; off-screen writes remain in the shadow for panning. */
static int dirty_top,dirty_bottom;
static void dirty_row(int x,int end,int y)
{
    if(end<cga_viewx || x>=cga_viewx+CGA_WIDTH || y<cga_viewy || y>=cga_viewy+200)return;
    y-=cga_viewy;
    if(y<dirty_top)dirty_top=y;
    if(y>dirty_bottom)dirty_bottom=y;
}
static int present(PSD p)
{
    int y,x;
    if(dirty_top>dirty_bottom)return 0;
    for(y=dirty_top;y<=dirty_bottom;y++){
        volatile unsigned short __far *d=(volatile unsigned short __far *)(CGA_BASE+((y&1)<<13)+(y>>1)*80);
        volatile unsigned short __far *s=(volatile unsigned short __far *)(shadow+(unsigned)(y+cga_viewy)*p->pitch+cga_viewx/CGA_PPB);
        for(x=0;x<40;x++)d[x]=s[x];
    }
    dirty_top=200;dirty_bottom=-1;return 0;
}
/* Alt+I/J/K/L pans up/left/down/right; Alt+H returns to the origin. */
int cga_pan_key(MWKEY key,int *dx,int *dy)
{
    int x=cga_viewx,y=cga_viewy;
    switch(key){
    case 'i': y-=100;break;case 'k': y+=100;break;
    case 'j': x-=CGA_WIDTH/2;break;case 'l': x+=CGA_WIDTH/2;break;
    case 'h': x=y=0;break;default:return 0;
    }
    if(x<0)x=0;
    if(x>CGA_VWIDTH-CGA_WIDTH)x=CGA_VWIDTH-CGA_WIDTH;
    if(y<0)y=0;
    if(y>CGA_VHEIGHT-200)y=CGA_VHEIGHT-200;
    *dx=x-cga_viewx;*dy=y-cga_viewy;cga_viewx=x;cga_viewy=y;dirty_top=0;dirty_bottom=199;
    EPRINTF("CGA-PAN viewport=%d,%d\n",x,y);
    return 1;
}
#endif
static FARADDR address(PSD p,int x,int y)
{
#if CGA_PAN
    if(p->flags&PSF_SCREEN)return shadow+(unsigned)y*p->pitch+x/CGA_PPB;
#else
    if(p->flags&PSF_SCREEN)
        return CGA_BASE+((y&1)<<13)+(y>>1)*80+(x/CGA_PPB);
#endif
    return (FARADDR)(p->addr+(unsigned)y*p->pitch+(x/CGA_PPB));
}
static MWPIXELVAL readpixel(PSD p,MWCOORD x,MWCOORD y)
{return (*address(p,x,y)>>((CGA_PPB-1-(x&(CGA_PPB-1)))*CGA_BPP))&CGA_MASK;}
static void putpixel(PSD p,int x,int y,MWPIXELVAL c,int op)
{
    FARADDR a=address(p,x,y);unsigned shift=(CGA_PPB-1-(x&(CGA_PPB-1)))*CGA_BPP,old=*a;
    unsigned value=op==MWROP_COPY?c:(unsigned)applyOpR(op,c,(old>>shift)&CGA_MASK);
    *a=(old&~(CGA_MASK<<shift))|((value&CGA_MASK)<<shift);
#if CGA_PAN
    if(p->flags&PSF_SCREEN)dirty_row(x,x,y);
#endif
}
static void pixel(PSD p,MWCOORD x,MWCOORD y,MWPIXELVAL c)
{putpixel(p,x,y,c,gr_mode);}
static void hline(PSD p,MWCOORD x,MWCOORD end,MWCOORD y,MWPIXELVAL c)
{
    unsigned char value=(c&CGA_MASK)*(255/CGA_MASK);
#if CGA_PAN
    if(p->flags&PSF_SCREEN)dirty_row(x,end,y);
#endif
    if(gr_mode!=MWROP_COPY){while(x<=end)putpixel(p,x++,y,c,gr_mode);return;}
    while(x<=end&&(x&(CGA_PPB-1)))putpixel(p,x++,y,c,MWROP_COPY);
    while(x+CGA_PPB-1<=end){*address(p,x,y)=value;x+=CGA_PPB;}
    while(x<=end)putpixel(p,x++,y,c,MWROP_COPY);
}
static void vline(PSD p,MWCOORD x,MWCOORD y,MWCOORD end,MWPIXELVAL c)
{while(y<=end)putpixel(p,x,y++,c,gr_mode);}
static void blit(PSD d,MWCOORD dx,MWCOORD dy,MWCOORD w,MWCOORD h,
                 PSD s,MWCOORD sx,MWCOORD sy,int op)
{
    int i,j,x,y,reverse=d==s&&(dy>sy||(dy==sy&&dx>sx));
    for(j=0;j<h;j++)for(i=0;i<w;i++){
        MWPIXELVAL c;x=reverse?w-1-i:i;y=reverse?h-1-j:j;
        c=s->ReadPixel(s,sx+x,sy+y);
        if(op==MWROP_SRCTRANSCOPY){if(c==(MWPIXELVAL)s->transcolor)continue;putpixel(d,dx+x,dy+y,c,MWROP_COPY);}
        else putpixel(d,dx+x,dy+y,c,op);
    }
}
static SUBDRIVER packed={pixel,readpixel,hline,vline,gen_fillrect,blit};
/* The ELKS memory selector expects this symbol; the build rejects other bpp. */
PSUBDRIVER memplan4[4]={&packed};
#ifndef CGA_BIOS_MODE
#define CGA_BIOS_MODE() (GETBYTE_FP(MK_FP(0x0040,0x0049)) & 0x7f)
#endif
static int graphics_active;
#if ELKS
static int console_fd=-1;
/* All text pages share 16 KiB with graphics (including unused padding).
 * Save each word exactly. A run is stored as two words, count then value;
 * retry with a raw copy when the page contents do not compress. */
#define CGA_TEXT_WORDS 8192
#define CGA_TEXT_PARAS (CGA_TEXT_WORDS/8)
#ifndef CGA_BIOS_PAGE
#define CGA_BIOS_PAGE() GETBYTE_FP(MK_FP(0x0040,0x0062))
#endif
#ifndef CGA_TEXT_BUFFER
#define CGA_TEXT_BUFFER(seg) ((unsigned short __far *)MK_FP((seg),0))
#endif
static unsigned short text_save_seg, text_run_words;
static unsigned char saved_text_mode, saved_text_page;

static unsigned int pack_text(const volatile unsigned short __far *src,
                             unsigned short __far *dst, unsigned int cap)
{
    unsigned int in=0,out=0,n;
    unsigned short cell;
    while(in<CGA_TEXT_WORDS){
        cell=src[in]; n=1;
        while(in+n<CGA_TEXT_WORDS && src[in+n]==cell)++n;
        if(out+2>cap)return 0;
        if(dst){dst[out]=n;dst[out+1]=cell;}
        in+=n;out+=2;
    }
    return out;
}

static int save_text_pages(void)
{
    const volatile unsigned short __far *hw=(const volatile unsigned short __far *)CGA_BASE;
    unsigned short __far *saved;
    unsigned int i,paras;
    /* Count first, without allocating a second framebuffer or using the
     * stack. Only choose runs that save at least one paragraph. */
    i=pack_text(hw,NULL,CGA_TEXT_WORDS-8);
    if(i){
        paras=(i+7)/8;
        if(_fmemalloc(paras,&text_save_seg)<0){text_save_seg=0;return 0;}
        saved=CGA_TEXT_BUFFER(text_save_seg);
        text_run_words=pack_text(hw,saved,paras*8);
        if(text_run_words)return 1;
        /* If anything changed between the two reads, never overrun the
         * compact buffer. Try a one-pass raw snapshot instead. */
        _fmemfree(text_save_seg);
        text_save_seg=0;
    }
    if(_fmemalloc(CGA_TEXT_PARAS,&text_save_seg)<0){text_save_seg=0;return 0;}
    saved=CGA_TEXT_BUFFER(text_save_seg);
    for(i=0;i<CGA_TEXT_WORDS;i++)saved[i]=hw[i];
    text_run_words=0;
    return 1;
}

static void restore_text_pages(void)
{
    volatile unsigned short __far *hw=(volatile unsigned short __far *)CGA_BASE;
    const unsigned short __far *saved=CGA_TEXT_BUFFER(text_save_seg);
    unsigned int i,out=0,n;
    unsigned short cell;
    if(!text_run_words){
        for(i=0;i<CGA_TEXT_WORDS;i++)hw[i]=saved[i];
        return;
    }
    for(i=0;i<text_run_words;i+=2){
        n=saved[i]; cell=saved[i+1];
        if(!n||n>CGA_TEXT_WORDS-out)return;
        while(n--)hw[out++]=cell;
    }
}

#endif
static void close_screen(PSD p);
static PSD open_screen(PSD p)
{
#if ELKS
    const char *console,*save_text;
    if(console_fd>=0)return NULL;
    /* The console owns text pages and keyboard routing. Match the other
     * ELKS screen drivers; stderr may be redirected to a file. */
    console=getenv("CONSOLE");
    console_fd=open(console?console:"/dev/tty1",O_WRONLY|O_NONBLOCK);
    if(console_fd<0)return NULL;
    if(ioctl(console_fd,DCGET_GRAPH,0)<0){
        close(console_fd);console_fd=-1;return NULL;
    }
#endif
    p->xres=p->xvirtres=CGA_WIDTH;p->yres=p->yvirtres=200;
    p->planes=1;p->bpp=CGA_BPP;p->ncolors=1u<<CGA_BPP;p->pixtype=MWPF_PALETTE;
    p->data_format=CGA_FORMAT;p->flags=PSF_SCREEN;
    p->pitch=80;p->addr=0;p->size=0;
#if CGA_PAN
    if(_fmemalloc(((unsigned long)(CGA_VWIDTH/CGA_PPB)*CGA_VHEIGHT+15)/16,&shadow_seg)<0){
        EPRINTF("CGA-PAN cannot allocate %lu shadow bytes\n",(unsigned long)(CGA_VWIDTH/CGA_PPB)*CGA_VHEIGHT);close_screen(p);return NULL;
    }
    shadow=MK_FP(shadow_seg,0);
    fmemset((void __far *)shadow,0,(CGA_VWIDTH/CGA_PPB)*CGA_VHEIGHT);
    p->xres=p->xvirtres=CGA_VWIDTH;p->yres=p->yvirtres=CGA_VHEIGHT;
    p->pitch=CGA_VWIDTH/CGA_PPB;p->PreSelect=present;
    cga_viewx=cga_viewy=0;dirty_top=0;dirty_bottom=199;
    EPRINTF("CGA-PAN allocated %lu bytes; virtual=%dx%d physical=%dx200\n",(unsigned long)p->pitch*CGA_VHEIGHT,CGA_VWIDTH,CGA_VHEIGHT,CGA_WIDTH);
#endif
    set_subdriver(p,&packed);
#if ELKS
    saved_text_mode=CGA_BIOS_MODE();
    saved_text_page=CGA_BIOS_PAGE();
    /* The default keeps all conventional RAM available for the guest. */
    save_text=getenv("CGA_SAVETEXT");
    if(save_text && save_text[0]=='1' && save_text[1]=='\0' &&
       saved_text_mode<=3 && !save_text_pages()){
        close_screen(p);
        EPRINTF("CGA: could not reserve memory to preserve console text\n");
        return NULL;
    }
#endif
    graphics_active=1;
#if CGA_COLOR
    int10(4,0);
    if(CGA_BIOS_MODE()!=4){close_screen(p);return NULL;}
    int10(0x0b00,0x0010); /* black background, high-intensity palette bit */
    int10(0x0b00,0x0101); /* palette 1 (cyan/magenta/white) */
#else
    int10(6,0);
    if(CGA_BIOS_MODE()!=6){close_screen(p);return NULL;}
    int10(0x0b00,0x000f); /* explicit white foreground in the high-resolution mode */
#endif
    return p;
}
static void close_screen(PSD p){
    (void)p;
    if(graphics_active){
#if ELKS
        int10(saved_text_mode<=3?saved_text_mode:3,0);
        if(text_save_seg){
            restore_text_pages();
            _fmemfree(text_save_seg);
            text_save_seg=text_run_words=0;
            int10(0x0500|saved_text_page,0);
        }
#else
        int10(3,0);
#endif
        graphics_active=0;
    }
#if CGA_PAN
    if(shadow_seg){_fmemfree(shadow_seg);shadow_seg=0;shadow=0;}
#endif
#if ELKS
    if(console_fd>=0){
        if(ioctl(console_fd,DCREL_GRAPH,0)<0){
            static const char message[]="CGA: console release failed\n";
            write(2,message,sizeof(message)-1);
        }
        close(console_fd);console_fd=-1;
    }
#endif
}
static void palette(PSD p,int first,int count,MWPALENTRY *pal)
{(void)p;(void)first;(void)count;(void)pal;}
static void info(PSD p,PMWSCREENINFO s)
{
    s->rows=p->yvirtres;s->cols=p->xvirtres;s->planes=1;s->bpp=p->bpp;
    s->ncolors=p->ncolors;s->pixtype=p->pixtype;s->fonts=NUMBER_FONTS;
    s->xdpcm=27;s->ydpcm=11;
}
SCREENDEVICE scrdev={
    0,0,0,0,0,0,0,NULL,0,NULL,0,0,0,0,0,0,gen_fonts,
    open_screen,close_screen,palette,info,
    gen_allocatememgc,gen_mapmemgc,gen_freememgc,0,NULL
};
