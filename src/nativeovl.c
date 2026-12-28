/* Optional real-mode user-process native handler bank. Retain until task exit:
 * a guest thunk never points to this bank and no live return can be evicted. */
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <stdlib.h>
#include "w16.h"
#if W16_NATIVE_OVL && !defined(W16_HOST)
#if W16_NATIVE_OVL == 2
#define OVL_MAX_FIX 768
enum native_entry {
#define OVL_ENTRY(api, symbol, fail) NATIVE_##api,
#include "nativeovl-entries.h"
#include "nativeovl-dialog-entries.h"
#undef OVL_ENTRY
    NATIVE_COUNT
};
struct native_meta {u32 fileoff; u16 bytes, nfix; u16 entry[NATIVE_COUNT]; u32 crc;};
typedef char native_meta_size[(sizeof(struct native_meta)==12+2*NATIVE_COUNT)?1:-1];
volatile struct native_meta w16_native_group={0xfeedfaceUL,0xffff,0xffff,{[0 ... NATIVE_COUNT-1]=0xffff},0xdeadbeefUL};
#define w16_native_meta w16_native_group
#else
#define OVL_MAX_FIX 256
struct native_meta {u32 fileoff; u16 bytes, entry, nfix; u32 crc;};
typedef char native_meta_size[(sizeof(struct native_meta)==14)?1:-1];
/* The NE converter changes this initialized sentinel, not a guest pointer. */
volatile struct native_meta w16_native_meta={0xfeedfaceUL,0xffff,0xffff,0xffff,0xdeadbeefUL};
#endif
static char overlay_path[128];
static u16 overlay_seg;
extern int W16_CDECL w16_thunk_init(void);
extern int main(int,char **);
extern u32 g_BitBlt(u16,u16);
extern u16 W16_CDECL w16_get_ds(void);
extern int w16_pm;

void nativeovl_prepare(const char *path)
{
    unsigned n,len;
    const char *p,*start;
    if(!path||!*path)return;
    len=strlen(path);
    if(len>=sizeof(overlay_path))return;
    /* Guest directory changes are logical only (files_directory); our native
     * cwd stays at launch. Copy the actual relative/absolute executable path
     * into the pristine task image, not an argv pointer or inherited fd. */
    if(strchr(path,'/')){strcpy(overlay_path,path);return;}
    p=getenv("PATH");if(!p)p="";
    for(;;){
        start=p;while(*p&&*p!=':')p++;
        n=(unsigned)(p-start);
        if(n+len+2<sizeof(overlay_path)){
            memcpy(overlay_path,start,n);
            if(n&&overlay_path[n-1]!='/')overlay_path[n++]='/';
            strcpy(overlay_path+n,path);
            if(!access(overlay_path,R_OK|X_OK))return;
        }
        if(!*p)break;
        p++;
    }
    overlay_path[0]=0;
}

static u16 bank_selector(u8 bank,u16 seg)
{
    /* Link-time checks bind the first three and RO anchors to the expected
     * logical banks; DS and the new private bank are resolved per task. */
    switch(bank){
    case 1:return FSEG(w16_thunk_init);
    case 2:return FSEG(main);
    case 3:return FSEG(g_BitBlt);
    case 4:return w16_get_ds();
    case 5:return FSEG(api_table);
    case 6:return seg;
    }
    return 0;
}

static int overlay_load(void)
{
    u8 buf[128];
    u16 seg=0,n,i,j,off,end,pos,place,other;
    u8 bank;
    unsigned long total,crc=0xffffffffUL;
    int fd=-1,got,k;
    u16 bytes=w16_native_meta.bytes,nfix=w16_native_meta.nfix;
    if(overlay_seg)return 0;
#if W16_NATIVE_OVL == 2
    if(w16_pm || !overlay_path[0] || !bytes || nfix>OVL_MAX_FIX)goto failed;
    for(i=0;i<NATIVE_COUNT;i++){
        u16 ep=w16_native_meta.entry[i];
        if(ep>=bytes)goto failed;
        for(j=0;j<i;j++)if(w16_native_meta.entry[j]==ep)goto failed;
        for(j=0;j<2;j++){
            crc^=(u8)(ep>>(j*8));
            for(k=0;k<8;k++)crc=(crc>>1)^((crc&1)?0xedb88320UL:0);
        }
    }
#else
    if(w16_pm || !overlay_path[0] || !bytes || nfix>OVL_MAX_FIX ||
       w16_native_meta.entry>=bytes)goto failed;
#endif
    total=(u32)bytes+(u32)nfix*4;
    if(total>0xfff0UL || w16_native_meta.fileoff>0x7fffffffUL-total)goto failed;
    fd=open(overlay_path,O_RDONLY);
    if(fd<0||lseek(fd,(long)w16_native_meta.fileoff,SEEK_SET)!=(long)w16_native_meta.fileoff)goto failed;
    if(seg_alloc((u16)((total+15)/16),&seg))goto failed;
    end=(u16)total;
    for(off=0;off<end;off+=n){
        n=end-off;if(n>sizeof(buf))n=sizeof(buf);
        pos=0;
        while(pos<n){
            got=read(fd,buf+pos,n-pos);
            if(got<0&&errno==EINTR)continue;
            if(got<=0)goto failed;
            pos+=got;
        }
        for(i=0;i<n;i++){
            crc^=buf[i];
            for(k=0;k<8;k++)crc=(crc>>1)^((crc&1)?0xedb88320UL:0);
        }
        fcopy_out(seg,off,buf,n);
    }
    close(fd);fd=-1;
    if((crc^0xffffffffUL)!=w16_native_meta.crc)goto failed;
    /* Validate every record and duplicate/place before modifying any word. */
    for(i=0;i<nfix;i++){
        pos=bytes+i*4;place=rd16(seg,pos);bank=rd8(seg,pos+2);
        if((u32)place+2>bytes || rd8(seg,pos+3) || !bank_selector(bank,seg) || rd16(seg,place)!=0xffff)goto failed;
#if W16_NATIVE_OVL == 2
        /* Converter emits strictly ascending nonoverlapping relocation words. */
        if(i && (u32)other+2>place)goto failed;
        other=place;
#else
        for(j=0;j<i;j++){
            other=rd16(seg,bytes+j*4);
            if((u32)other+2>place&&(u32)place+2>other)goto failed;
        }
#endif
    }
    for(i=0;i<nfix;i++){
        pos=bytes+i*4;place=rd16(seg,pos);bank=rd8(seg,pos+2);
        wr16(seg,place,bank_selector(bank,seg));
    }
    overlay_seg=seg;
    if(opt_trace)wlog("w16: native overlay loaded %u bytes, %u relocations, segment %04x\n",bytes,nfix,seg);
    return 0;
failed:
    if(fd>=0)close(fd);
    if(seg)seg_free(seg);
#if W16_NATIVE_OVL == 2
    wlog("w16: native cold API bank unavailable (memory, file or relocation validation)\n");
#else
    wlog("w16: native metafile overlay unavailable (memory, file or relocation validation)\n");
#endif
    return -1;
}

#if W16_NATIVE_OVL == 2
static u32 overlay_call(enum native_entry id,u16 ss,u16 ap,u16 fail)
{
    api_fn volatile handler;
    if((unsigned)id>=NATIVE_COUNT)return fail;
    /* The existing HELP_QUIT path has no side effects and needs no dialog. */
    if(id==NATIVE_u_WinHelp && rd16(ss,ap+4)==2)return 1;
    if(overlay_load())return fail;
    handler=(api_fn)(((u32)overlay_seg<<16)|w16_native_meta.entry[id]);
    return handler(ss,ap);
}
#define OVL_ENTRY(api, symbol, fail) \
    u32 api(u16 ss,u16 ap){return overlay_call(NATIVE_##api,ss,ap,fail);}
#include "nativeovl-entries.h"
#include "nativeovl-dialog-entries.h"
#undef OVL_ENTRY
#else
u32 g_PlayMetaFile(u16 ss,u16 ap)
{
    api_fn volatile handler;
    if(overlay_load())return 0;
    /* Same medium-model far ABI as the ordinary native dispatcher's call. */
    handler=(api_fn)(((u32)overlay_seg<<16)|w16_native_meta.entry);
    return handler(ss,ap);
}
#endif
void nativeovl_finish(void)
{
    if(overlay_seg){
        u16 seg=overlay_seg;overlay_seg=0;seg_free(seg);
        if(opt_trace)wlog("w16: native overlay released segment %04x\n",seg);
    }
}
#endif
