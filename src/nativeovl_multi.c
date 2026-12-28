/* Independent optional real-mode native code banks. Guest imports still
 * point only to resident API wrappers. Keep a loaded bank until task exit:
 * live callbacks/returns never depend on eviction or another cold selector. */
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <stdlib.h>
#include "w16.h"
#if W16_NATIVE_OVL >= 3 && !defined(W16_HOST)
#define OVL_MAX_FIX 768
#if W16_NATIVE_OVL == 4
#include "wapi.h"
#define OVL_BANKS 5
#else
#define OVL_BANKS 2
#endif
enum general_entry {
#define OVL_ENTRY(api,symbol,fail) GENERAL_##api,
#include "nativeovl-entries.h"
#if W16_NATIVE_OVL != 4
#include "nativeovl-dialog-entries.h"
#endif
#undef OVL_ENTRY
    GENERAL_COUNT
};
enum asset_entry {
#define OVL_ENTRY(api,symbol,fail) ASSET_##api,
#include "nativeovl-asset-entries.h"
#undef OVL_ENTRY
    ASSET_COUNT
};
#if W16_NATIVE_OVL == 4
enum doc_entry {
#define OVL_ENTRY(api,symbol,fail) DOC_##api,
#define OVL_TYPED(api,symbol) DOC_##api,
#include "nativeovl-doc-entries.h"
#undef OVL_ENTRY
#undef OVL_TYPED
    DOC_COUNT
};
enum edit_entry {
#define OVL_ENTRY(api,symbol,fail) EDIT_##api,
#define OVL_TYPED(api,symbol) EDIT_##api,
#include "nativeovl-edit-entries.h"
#undef OVL_ENTRY
#undef OVL_TYPED
    EDIT_COUNT
};
enum dialog_entry {
#define OVL_ENTRY(api,symbol,fail) DIALOG_##api,
#include "nativeovl-dialog-entries.h"
#undef OVL_ENTRY
    DIALOG_COUNT
};
#endif
struct native_header {u32 fileoff;u16 bytes,nfix;};
struct general_meta {struct native_header h;u16 entry[GENERAL_COUNT];u32 crc;};
struct asset_meta {struct native_header h;u16 entry[ASSET_COUNT];u32 crc;};
typedef char general_meta_size[(sizeof(struct general_meta)==12+2*GENERAL_COUNT)?1:-1];
typedef char asset_meta_size[(sizeof(struct asset_meta)==12+2*ASSET_COUNT)?1:-1];
/* The NE converter writes two independently CRC-bound payload descriptions. */
volatile struct general_meta w16_native_group={{0xfeedfaceUL,0xffff,0xffff},{[0 ... GENERAL_COUNT-1]=0xffff},0xdeadbeefUL};
volatile struct asset_meta w16_native_assets={{0xfeedfaceUL,0xffff,0xffff},{[0 ... ASSET_COUNT-1]=0xffff},0xdeadbeefUL};
#if W16_NATIVE_OVL == 4
struct doc_meta {struct native_header h;u16 entry[DOC_COUNT];u32 crc;};
typedef char doc_meta_size[(sizeof(struct doc_meta)==12+2*DOC_COUNT)?1:-1];
volatile struct doc_meta w16_native_doc={{0xfeedfaceUL,0xffff,0xffff},{[0 ... DOC_COUNT-1]=0xffff},0xdeadbeefUL};
struct edit_meta {struct native_header h;u16 entry[EDIT_COUNT];u32 crc;};
typedef char edit_meta_size[(sizeof(struct edit_meta)==12+2*EDIT_COUNT)?1:-1];
struct dialog_meta {struct native_header h;u16 entry[DIALOG_COUNT];u32 crc;};
typedef char dialog_meta_size[(sizeof(struct dialog_meta)==12+2*DIALOG_COUNT)?1:-1];
volatile struct dialog_meta w16_native_dialog={{0xfeedfaceUL,0xffff,0xffff},{[0 ... DIALOG_COUNT-1]=0xffff},0xdeadbeefUL};
volatile struct edit_meta w16_native_edit={{0xfeedfaceUL,0xffff,0xffff},{[0 ... EDIT_COUNT-1]=0xffff},0xdeadbeefUL};
#endif
static char overlay_path[128];
static u16 overlay_segments[OVL_BANKS];
#if W16_SELFLOAD
/* Nested calls inside each bank. An idle bank may be dropped to make room for
 * the program's own code; its CRC is checked on the first load only. */
static u8 overlay_busy[OVL_BANKS],overlay_checked[OVL_BANKS],overlay_hand;
int nativeovl_discard(void)
{
    unsigned n;
    for(n=0;n<OVL_BANKS;n++){
        u8 b=overlay_hand;
        u16 seg=overlay_segments[b];
        overlay_hand=b+1<OVL_BANKS?b+1:0;
        if(!seg||overlay_busy[b])continue;
        overlay_segments[b]=0;seg_free(seg);
        if(opt_trace)wlog("w16: native overlay bank %u discarded\n",b+6);
        return 0;
    }
    return -1;
}
#define BANK_ENTER(b) (++overlay_busy[b])
#define BANK_LEAVE(b) (--overlay_busy[b])
#define BANK_CHECKED(b) overlay_checked[b]
#else
#define BANK_ENTER(b) ((void)0)
#define BANK_LEAVE(b) ((void)0)
#define BANK_CHECKED(b) 0
#endif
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

static u16 bank_selector(u8 target,u16 seg,unsigned active)
{
    switch(target){
    case 1:return FSEG(w16_thunk_init);
    case 2:return FSEG(main);
    case 3:return FSEG(g_BitBlt);
    case 4:return w16_get_ds();
    case 5:return FSEG(api_table);
    default: /* self only: even a currently loaded other bank is not a target */
        return target==active+6?seg:0;
    }
}

static int load_bank(unsigned active)
{
    u8 buf[128],target;
    u16 seg=0,n,i,j,off,end,pos,place,previous=0;
    unsigned long total,crc=0xffffffffUL,fileoff,expected_crc;
    int fd=-1,got,k;
    const volatile struct native_header *meta;
    const volatile u16 *entries;
    u16 count,bytes,nfix;
    if(active>=OVL_BANKS)return -1;
    if(overlay_segments[active])return 0;
    if(active==0){meta=&w16_native_group.h;entries=w16_native_group.entry;
        expected_crc=w16_native_group.crc;count=GENERAL_COUNT;}
    #if W16_NATIVE_OVL == 4
    else if(active==1){meta=&w16_native_assets.h;
#else
    else{meta=&w16_native_assets.h;
#endif
        entries=w16_native_assets.entry;
        expected_crc=w16_native_assets.crc;count=ASSET_COUNT;}
#if W16_NATIVE_OVL == 4
    else if(active==2){meta=&w16_native_doc.h;entries=w16_native_doc.entry;
        expected_crc=w16_native_doc.crc;count=DOC_COUNT;}
    else if(active==3){meta=&w16_native_edit.h;entries=w16_native_edit.entry;
        expected_crc=w16_native_edit.crc;count=EDIT_COUNT;}
    else if(active==4){meta=&w16_native_dialog.h;entries=w16_native_dialog.entry;
        expected_crc=w16_native_dialog.crc;count=DIALOG_COUNT;}
#endif
    bytes=meta->bytes;nfix=meta->nfix;fileoff=meta->fileoff;
    if(w16_pm||!overlay_path[0]||!bytes||nfix>OVL_MAX_FIX||!count||count>128)goto failed;
    for(i=0;i<count;i++){
        u16 ep=entries[i];
        if(ep>=bytes)goto failed;
        for(j=0;j<i;j++)if(entries[j]==ep)goto failed;
        for(j=0;j<2;j++){
            crc^=(u8)(ep>>(j*8));
            for(k=0;k<8;k++)crc=(crc>>1)^((crc&1)?0xedb88320UL:0);
        }
    }
    total=(u32)bytes+(u32)nfix*4;
    if(total>0xfff0UL||fileoff<256||fileoff>0x7fffffffUL-total)goto failed;
    fd=open(overlay_path,O_RDONLY);
    if(fd<0||lseek(fd,(long)fileoff,SEEK_SET)!=(long)fileoff)goto failed;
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
        if(!BANK_CHECKED(active))for(i=0;i<n;i++){
            crc^=buf[i];
            for(k=0;k<8;k++)crc=(crc>>1)^((crc&1)?0xedb88320UL:0);
        }
        fcopy_out(seg,off,buf,n);
    }
    close(fd);fd=-1;
    if(!BANK_CHECKED(active)&&(crc^0xffffffffUL)!=expected_crc)goto failed;
    /* Validate every relocation before modifying code. Only ascending,
     * nonoverlapping selector words to resident banks or this bank are legal. */
    for(i=0;i<nfix;i++){
        pos=bytes+i*4;place=rd16(seg,pos);target=rd8(seg,pos+2);
        if((u32)place+2>bytes||rd8(seg,pos+3)||!bank_selector(target,seg,active)||
           rd16(seg,place)!=0xffff||(i&&(u32)previous+2>place))goto failed;
        previous=place;
    }
    for(i=0;i<nfix;i++){
        pos=bytes+i*4;place=rd16(seg,pos);target=rd8(seg,pos+2);
        wr16(seg,place,bank_selector(target,seg,active));
    }
    overlay_segments[active]=seg;
#if W16_SELFLOAD
    overlay_checked[active]=1;
#endif
    if(opt_trace)wlog("w16: native overlay bank %u loaded %u bytes, %u relocations, segment %04x\n",active+6,bytes,nfix,seg);
    return 0;
failed:
    if(fd>=0)close(fd);
    if(seg)seg_free(seg);
    wlog("w16: native cold API bank %u unavailable (memory, file or relocation validation)\n",active+6);
    return -1;
}

#if W16_NATIVE_OVL == 4
static u16 missing_profile_string(u16 ss,u16 ap)
{
    u16 n=0,max,ds,dst,srcseg,src;u8 text[80];
    if(ap>0xfff4u)return 0;
    max=rd16(ss,ap);dst=rd16(ss,ap+2);ds=rd16(ss,ap+4);
    src=rd16(ss,ap+6);srcseg=rd16(ss,ap+8);
    if(!max||(!ds&&!dst)||(u32)dst+max>0x10000UL||
       ((u32)ds<<4)+dst+max>0x100000UL)return 0;
    while(n<max-1&&n<79&&(srcseg||src)&&(u32)src+n<=0xffffUL&&
          ((u32)srcseg<<4)+src+n<0x100000UL){
        u8 c=rd8(srcseg,src+n);if(!c)break;text[n++]=c;
    }
    text[n]=0;fcopy_out(ds,dst,text,n+1);return n;
}
#endif
static u32 overlay_call(unsigned bank,unsigned id,u16 ss,u16 ap,u16 fail)
{
    api_fn volatile handler;
    const volatile u16 *entries;
    if(bank==0){
        if(id>=GENERAL_COUNT)return fail;
#if W16_NATIVE_OVL != 4
        /* The existing HELP_QUIT path needs no dialog. */
        if(id==GENERAL_u_WinHelp&&rd16(ss,ap+4)==2)return 1;
#endif
        entries=w16_native_group.entry;
    }else if(bank==1){
        if(id>=ASSET_COUNT)return fail;
        /* Stock icons without backing images are refused by the real handler. */
        if(id==ASSET_u_LoadIcon&&(ap>0xfffau||!rd16(ss,ap+4)))return 0;
        entries=w16_native_assets.entry;
    }
#if W16_NATIVE_OVL == 4
    else if(bank==2){if(id>=DOC_COUNT)return fail;entries=w16_native_doc.entry;}
    else if(bank==3){if(id>=EDIT_COUNT)return fail;entries=w16_native_edit.entry;}
    else if(bank==4){
        if(id>=DIALOG_COUNT)return fail;
        if(id==DIALOG_u_WinHelp&&rd16(ss,ap+4)==2)return 1;     /* HELP_QUIT needs no dialog */
        entries=w16_native_dialog.entry;}
#endif
    else return fail;
    if(load_bank(bank)){
#if W16_NATIVE_OVL == 4
        if(bank==2){
            switch(id){
            case DOC_k_lopen:case DOC_k_lcreat:case DOC_k_lclose:
            case DOC_k_lread:case DOC_k_lwrite:case DOC_k_OpenFile:
                files_record_dos_error(8,1);return 0xffffu;
            case DOC_k_llseek:files_record_dos_error(8,1);return 0xffffffffUL;
            case DOC_k_GetProfileInt:
                return ap<=0xfffeu?rd16(ss,ap):0;
            case DOC_k_GetPrivateProfileInt:
                return ap<=0xfffau?rd16(ss,ap+4):0;
            case DOC_k_GetProfileString:return missing_profile_string(ss,ap);
            case DOC_k_GetPrivateProfileString:return ap<=0xfff0u?missing_profile_string(ss,ap+4):0;
            default:break;
            }
        }
#endif
        return fail;
    }
    handler=(api_fn)(((u32)overlay_segments[bank]<<16)|entries[id]);
#if W16_SELFLOAD
    {
        u32 r;
        BANK_ENTER(bank);r=handler(ss,ap);BANK_LEAVE(bank);
        return r;
    }
#else
    return handler(ss,ap);
#endif
}
#define OVL_ENTRY(api,symbol,fail) \
    u32 api(u16 ss,u16 ap){return overlay_call(0,GENERAL_##api,ss,ap,fail);}
#include "nativeovl-entries.h"
#if W16_NATIVE_OVL != 4
#include "nativeovl-dialog-entries.h"
#endif
#undef OVL_ENTRY
#define OVL_ENTRY(api,symbol,fail) \
    u32 api(u16 ss,u16 ap){return overlay_call(1,ASSET_##api,ss,ap,fail);}
#include "nativeovl-asset-entries.h"
#undef OVL_ENTRY

#if W16_NATIVE_OVL == 4
/* A document control cannot exist until its bank has loaded; retain it
 * for the whole task.  Free/paint calls on non-editor windows do not load it. */
#define OVL_ENTRY(api,symbol,fail) \
    u32 api(u16 ss,u16 ap){return overlay_call(2,DOC_##api,ss,ap,fail);}
#define OVL_TYPED(api,symbol)
#include "nativeovl-doc-entries.h"
#undef OVL_ENTRY
#define OVL_ENTRY(api,symbol,fail) \
    u32 api(u16 ss,u16 ap){return overlay_call(3,EDIT_##api,ss,ap,fail);}
#include "nativeovl-edit-entries.h"
#undef OVL_ENTRY
#undef OVL_TYPED
#define OVL_ENTRY(api,symbol,fail) \
    u32 api(u16 ss,u16 ap){return overlay_call(4,DIALOG_##api,ss,ap,fail);}
#include "nativeovl-dialog-entries.h"
#undef OVL_ENTRY
static u32 edit_address(unsigned id)
{
    if(id>=EDIT_COUNT||load_bank(3))return 0;
    return ((u32)overlay_segments[3]<<16)|w16_native_edit.entry[id];
}
int editmulti_init(struct wnd *w,u16 s,u16 o)
{
    int (*volatile f)(struct wnd *,u16,u16)=(int (*)(struct wnd *,u16,u16))edit_address(EDIT_editmulti_init);
    {int r=0;BANK_ENTER(3);if(f)r=f(w,s,o);BANK_LEAVE(3);return r;}
}
void editmulti_free(struct wnd *w)
{
    void (*volatile f)(struct wnd *);
    if(!w||!w->multiedit)return;
    f=(void (*)(struct wnd *))edit_address(EDIT_editmulti_free);BANK_ENTER(3);if(f)f(w);BANK_LEAVE(3);
}
void editmulti_paint(struct wnd *w,int focused)
{
    void (*volatile f)(struct wnd *,int);
    if(!w||!w->multiedit)return;
    f=(void (*)(struct wnd *,int))edit_address(EDIT_editmulti_paint);BANK_ENTER(3);if(f)f(w,focused);BANK_LEAVE(3);
}
void editmulti_click(struct wnd *w,int x,int y)
{
    void (*volatile f)(struct wnd *,int,int);
    if(!w||!w->multiedit)return;
    f=(void (*)(struct wnd *,int,int))edit_address(EDIT_editmulti_click);BANK_ENTER(3);if(f)f(w,x,y);BANK_LEAVE(3);
}
u32 editmulti_message(struct wnd *w,u16 msg,u16 wp,u32 lp)
{
    u32 (*volatile f)(struct wnd *,u16,u16,u32);
    if(!w||!w->multiedit)return 0;
    f=(u32 (*)(struct wnd *,u16,u16,u32))edit_address(EDIT_editmulti_message);
    {u32 r=0;BANK_ENTER(3);if(f)r=f(w,msg,wp,lp);BANK_LEAVE(3);return r;}
}
#endif
void nativeovl_finish(void)
{
    unsigned bank;
    for(bank=0;bank<OVL_BANKS;bank++)if(overlay_segments[bank]){
        u16 seg=overlay_segments[bank];overlay_segments[bank]=0;seg_free(seg);
        if(opt_trace)wlog("w16: native overlay bank %u released segment %04x\n",bank+6,seg);
    }
}
#endif
