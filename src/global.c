/* Single-segment Win16 global storage. Movable handles are stable; memory is
 * never implicitly compacted/discarded. Requests over 65520 bytes fail. */
#include "w16.h"
#if W16_SELFLOAD
#define GLOBAL_MAX 96
#else
#define GLOBAL_MAX 48
#endif
#define GLOBAL_BASE 0xf000
#define GM_MOVEABLE 2
#define GM_ZEROINIT 0x40
/* owner: 0 caller allocation, 1 transferred clipboard, 2 owned native image, 3 shared resource image. */
struct global_block { u16 seg, bytes, locks, flags; u8 used, owner; };
static struct global_block blocks[GLOBAL_MAX];
/* GlobalLRUNewest is an advisory ordering request, not an allocation or lock.
 * Maintain the relative order without discarding data behind the guest. */
static u8 lru[GLOBAL_MAX], nlru;
static void mark_newest(u8 slot)
{
    u8 n;
    for(n=0;n<nlru && lru[n]!=slot;n++) ;
    if(n==nlru) nlru++;
    else for(;n+1<nlru;n++) lru[n]=lru[n+1];
    lru[nlru-1]=slot;
}
static int lookup(u16 h)
{
    int i;
    for(i=0;i<GLOBAL_MAX;i++)
        if(blocks[i].used &&
           h==((blocks[i].flags&GM_MOVEABLE)?GLOBAL_BASE+2*i:blocks[i].seg))
            return i;
    return -1;
}
static u16 handle(int i)
{ return blocks[i].flags&GM_MOVEABLE?GLOBAL_BASE+2*i:blocks[i].seg; }
int global_pointer(u16 h,u32 *ptr)
{
    int i=lookup(h);
#if W16_SELFLOAD
    if(i<0 && w16_mod && w16_mod->a0 && h==w16_mod->dgroup) {*ptr=(u32)h<<16;return 1;}
#endif
    if(i<0) return 0;
    *ptr=0;
    if(blocks[i].seg) {
        if(blocks[i].flags&GM_MOVEABLE) {
            if(blocks[i].locks==0xffff) return 1;
            blocks[i].locks++;
        }
        *ptr=(u32)blocks[i].seg<<16;
    }
    return 1;
}
u32 k_GlobalLRUNewest(u16 ss,u16 ap)
{
    u16 h=AW(0);
    int i=lookup(h);
    if(i<0) return 0;
    mark_newest((u8)i);
    return h;
}
u32 global_unlock(u16 h)
{
    int i=lookup(h);
    if(i<0 || !(blocks[i].flags&GM_MOVEABLE) || !blocks[i].locks) return 0;
    return --blocks[i].locks!=0;
}
u32 global_size(u16 h)
{
    int i=lookup(h);
#if W16_SELFLOAD
    if(i<0 && w16_mod && w16_mod->a0 && h==w16_mod->dgroup)return w16_mod->a0_dused;
#endif
    return i<0?0:blocks[i].bytes;
}
#if W16_SELFLOAD
/* DX:AX = segment:handle for a handle or the segment of a block, or 0. */
u32 global_handle_of(u16 h)
{
    int i=lookup(h);
    if(i<0)for(i=GLOBAL_MAX-1;i>=0;i--)if(blocks[i].used&&blocks[i].seg==h&&h)break;
    if(i<0){
        /* the instance and code segments are their own handles */
        u16 k;
        if(w16_mod&&h)for(k=0;k<w16_mod->nseg;k++)
            if(w16_mod->seg[k].paras&&w16_mod->seg[k].sel==h)return ((u32)h<<16)|h;
        return 0;
    }
    return ((u32)blocks[i].seg<<16)|handle(i);
}
u32 global_flags(u16 h)
{
    int i=lookup(h);
    if(i<0)return 0;
    return (blocks[i].flags&GM_MOVEABLE?blocks[i].locks&0xff:0)|(blocks[i].seg?0:0x4000);
}
#endif
#if W16_SELFLOAD
/* Data outlives code that is loaded on demand. Drop that code first, so the
 * block lands beside the other data instead of splitting the free memory. */
static int data_alloc(u16 paras,u16 *seg)
{
    if(paras>=16)while(!a0_discard());
    return seg_alloc(paras,seg);
}
#else
#define data_alloc seg_alloc
#endif
u16 global_alloc(u32 bytes,u16 flags)
{
    u16 seg=0,n;
    int i;
    if(bytes>0xfff0UL) return 0;
    for(i=0;i<GLOBAL_MAX && blocks[i].used;i++);
    if(i==GLOBAL_MAX) return 0;
    if(!bytes && !(flags&GM_MOVEABLE)) bytes=1;
    n=(u16)((bytes+15)&~15UL);
    if(n && data_alloc(n>>4,&seg)) return 0;
    if(n && (flags&GM_ZEROINIT)) fzero(seg,0,n);
    blocks[i].used=1;blocks[i].seg=seg;blocks[i].bytes=n;
    blocks[i].flags=flags;blocks[i].locks=0;blocks[i].owner=0;
    mark_newest((u8)i);
    return handle(i);
}
#if W16_SELFLOAD
/* Slide unlocked movable blocks down to join the free memory, as Windows does
 * when nothing is left to discard. The program's handle table follows. A block
 * whose segment is on the task's stack may be in use and stays. Returns the
 * number of blocks moved; each move goes lower, so repeated calls end. */
int global_compact(void)
{
    int i,moved=0;
    for(i=0;i<GLOBAL_MAX;i++){
        struct global_block *b=&blocks[i];
        u16 seg,pos,part;
        if(!b->used||!b->bytes||!(b->flags&GM_MOVEABLE)||b->locks||a0_word_on_stack(b->seg)||
           seg_alloc_below(b->bytes>>4,b->seg,&seg))continue;
        for(pos=0;pos<b->bytes;pos+=part){
            u8 buf[64];
            part=b->bytes-pos;if(part>sizeof(buf))part=sizeof(buf);
            fcopy_in(buf,b->seg,pos,part);fcopy_out(seg,pos,buf,part);
        }
        seg_free(b->seg);handle_table_moved(b->seg,seg);
        if(opt_trace)wlog("w16: global block %04x moved to %04x\n",b->seg,seg);
        b->seg=seg;moved++;
    }
    return moved;
}
#endif
u32 k_GlobalAlloc(u16 ss,u16 ap) {return global_alloc(AL(0),AW(4));}
/* ELKS cannot relocate real-mode segments or secretly discard guest blocks.
 * Report the largest allocatable Win16 block in this constrained heap.
 * Probe the allocator rather than treating total free memory as contiguous.
 * The minimum argument is a compaction hint, not an allocation request. */
u32 k_GlobalCompact(u16 ss,u16 ap)
{
    u16 lo=0,hi=0xfff0u>>4,mid,seg;
    int i;
    (void)ss;(void)ap;
    for(i=0;i<GLOBAL_MAX && blocks[i].used;i++);
    if(i==GLOBAL_MAX)return 0;
    if(!seg_alloc(hi,&seg)){
        seg_free(seg);
        return 0xfff0UL;
    }
    --hi;
    while(lo<hi){
        mid=lo+(hi-lo+1)/2;
        if(seg_alloc(mid,&seg))hi=mid-1;
        else {seg_free(seg);lo=mid;}
    }
    return (u32)lo<<4;
}

u16 global_free(u16 h)
{
    int i=lookup(h);
    if(!h) return 0;
    if(i<0 || (blocks[i].owner==1||blocks[i].owner==3)) return h;
    if(blocks[i].seg) seg_free(blocks[i].seg);
    blocks[i].used=0; return 0;
}
u32 k_GlobalFree(u16 ss,u16 ap) {return global_free(AW(0));}
u16 global_realloc(u16 h,u32 bytes,u16 flags)
{
    u16 n,seg,copy,pos,part;
    int i=lookup(h);
#if W16_SELFLOAD
    if(i<0 && w16_mod && w16_mod->a0 && h==w16_mod->dgroup && !(flags&0x80)) {
        bytes=(bytes+15)&~15UL;
        if(bytes>w16_mod->dgroup_size)return 0;
        if(bytes>w16_mod->a0_dused)w16_mod->a0_dused=(u16)bytes;
        return h;
    }
#endif
    if(i<0 || (blocks[i].owner==1||blocks[i].owner==3) || bytes>0xfff0UL) return 0;
    /* GMEM_MODIFY changes allocation flags, not size or identity. */
    if(flags&0x80) {
        blocks[i].flags=(blocks[i].flags&GM_MOVEABLE)|(flags&~(GM_MOVEABLE|0x80));
        return h;
    }
    n=(u16)((bytes+15)&~15UL);
    if(n && n<=blocks[i].bytes) return h; /* retain allocation */
    if(!(blocks[i].flags&GM_MOVEABLE) || blocks[i].locks) return 0;
    seg=0;
    if(n && data_alloc(n>>4,&seg)) return 0;
    copy=n<blocks[i].bytes?n:blocks[i].bytes;
    for(pos=0;pos<copy;pos+=part) {
        part=copy-pos; if(part>W16_SCRATCH) part=W16_SCRATCH;
        fcopy_in(w16_scratch,blocks[i].seg,pos,part);
        fcopy_out(seg,pos,w16_scratch,part);
    }
    if(n>copy && (flags&GM_ZEROINIT)) fzero(seg,copy,n-copy);
    if(blocks[i].seg) seg_free(blocks[i].seg);
#if W16_SELFLOAD
    handle_table_moved(blocks[i].seg,seg);
#endif
    blocks[i].seg=seg;blocks[i].bytes=n;
    return h;
}
u32 k_GlobalReAlloc(u16 ss,u16 ap) {return global_realloc(AW(6),AL(2),AW(0));}
int global_image(u16 h,int set)
{
 int i=lookup(h);if(i<0 || blocks[i].owner==1)return 0;
 if(set&&blocks[i].owner!=3)blocks[i].owner=2;
 return blocks[i].owner==2||blocks[i].owner==3;
}
/* Only a validated native image may enter the resource cache. Guest Free,
 * ReAlloc and DestroyIcon cannot release shared storage; task shutdown can. */
int global_shared_image(u16 h,int take)
{
 int i=lookup(h);
 if(i<0)return 0;
 if(take){if(blocks[i].owner!=2||blocks[i].locks)return 0;blocks[i].owner=3;return 1;}
 if(blocks[i].owner!=3)return 0;
 blocks[i].owner=2;return !global_free(h);
}
void global_shutdown(void)
{
    int i;
    nlru=0;
    for(i=0;i<GLOBAL_MAX;i++) {
        if(blocks[i].used && blocks[i].seg) seg_free(blocks[i].seg);
        blocks[i].used=0;
    }
}

/* Ownership is transferred, not copied: returned clipboard handles retain
 * their identity. Caller Free/ReAlloc must not recycle clipboard storage. */
int global_clipboard_take(u16 h)
{
 int i=lookup(h);
 if(i<0||!(blocks[i].flags&GM_MOVEABLE)||!blocks[i].seg||!blocks[i].bytes||blocks[i].locks||blocks[i].owner)return 0;
 blocks[i].owner=1;return 1;
}
void global_clipboard_release(u16 h)
{
 int i=lookup(h);if(i<0||blocks[i].owner!=1)return;
 if(blocks[i].seg)seg_free(blocks[i].seg);
 blocks[i].used=0;blocks[i].owner=0;
}
