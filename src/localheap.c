/* Owned Win16 local memory: fixed DGROUP blocks and separately recorded
 * stable movable handle cells. The guest cell is never trusted as a pointer. */
#include <stdlib.h>
#include "w16.h"
struct local_move { struct local_move *next; struct ne_module *owner; u16 handle,data; u8 locks; };
static struct local_move *moves;
static void local_reset(struct ne_module *m)
{
    struct local_move **p=&moves,*r;
    while((r=*p)){if(!m||r->owner==m){*p=r->next;free(r);}else p=&r->next;}
}
void local_heap_shutdown(void){local_reset(0);}
static struct ne_module *local_caller(u16 ss,u16 ap)
{
    return ap>=8 ? task_instance_module(rd16(ss,ap-8)) : 0;
}

void local_heap_init(struct ne_module *m)
{
    u16 lh_start=m->heap_start, lh_end=m->dgroup_size & ~1u;
    local_reset(m);
    if ((u32)lh_end < (u32)lh_start + 4) {
        m->local_start = m->local_end = 0;
        return;
    }
    m->local_start=lh_start; m->local_end=lh_end;
    wr16(m->dgroup, lh_start, lh_end - lh_start);
}

/* the header of the block in use whose data starts at h, or 0; with h 0, the totals of blocks in use */
static u16 lh_walk(struct ne_module *m,u16 h, u16 *used, u16 *blocks)
{
    u16 lh_start=m?m->local_start:0, lh_end=m?m->local_end:0;
    u16 p=lh_start,dg=m?m->dgroup:0;
    if (used) *used = 0;
    if (blocks) *blocks = 0;
    while (lh_start && p + 2 <= lh_end) {
        u16 hd = rd16(dg, p), sz = hd & ~1u;
        if (sz < 2 || (u32)p + sz > lh_end) {
            wlog("w16: local heap damaged at DGROUP:%04x (header %04x)\n", p, hd);
            return 0;
        }
        if (h && p + 2 == h)
            return (hd & 1) ? p : 0;
        if ((hd & 1) && used) {
            *used += sz;
            (*blocks)++;
        }
        p += sz;
    }
    return 0;
}

void lheap_census(u16 *used, u16 *blocks, u16 *size)
{
    lh_walk(w16_mod,0, used, blocks);
    *size = w16_mod->local_end - w16_mod->local_start;
}

/* GetHeapSpaces(hModule): LOWORD free local payload bytes, HIWORD heap
 * extent. Query the selected loaded task/DLL arena, never the loader heap
 * or an invented system-provider heap. Damaged/uninitialized arenas fail. */
u32 k_GetHeapSpaces(u16 ss,u16 ap)
{
 struct ne_module *m;u16 p,end,freebytes=0;
 if(ap>0xfffeu||!(m=task_instance_module(AW(0)))||!m->loaded)return 0;
 p=m->local_start;end=m->local_end;
 if(!p||p>=end||end>m->dgroup_size)return 0;
 while(p<end){
  u16 hd,sz;
  if((u32)p+2>end)return 0;
  hd=rd16(m->dgroup,p);sz=hd&~1u;
  if(sz<2||(u32)p+sz>end)return 0;
  if(!(hd&1))freebytes+=sz-2;
  p+=sz;
 }
 return ((u32)(end-m->local_start)<<16)|freebytes;
}

/* LocalInit(hInstance,start,end). The zero-start DLL startup form passes
 * its NE heap byte count; it must agree with the reserved tail of DGROUP. */
u32 k_LocalInit(u16 ss,u16 ap)
{
    u16 end=AW(0),start=AW(2),ds=AW(4);
    struct ne_module *m;
    if(!ds) { if(ap<8) return 0; ds=rd16(ss,ap-8); }
    m=task_instance_module(ds);
    if(!m) return 0;
    if(!start) {
        if(end!=m->heap) return 0;
        start=m->heap_start; end=m->dgroup_size & ~1u;
    }
    if((start&1) || (end&1) || start<m->heap_start ||
       (u32)start+4>end || end>m->dgroup_size) return 0;
    local_reset(m);
    m->local_start=start; m->local_end=end;
    wr16(ds,start,end-start);
    return 1;
}

static u16 lh_alloc(struct ne_module *m,u16 bytes,u16 flags)
{
    u16 dg,lh_start,lh_end,p,need;
    if(!m) return 0;
    dg=m->dgroup; p=lh_start=m->local_start; lh_end=m->local_end;
    if (bytes > 0xFFF0u)
        return 0;
    need = (u16)((bytes + 3u) & ~1u);
    if (need < 4)
        need = 4;
    while (lh_start && p + 2 <= lh_end) {
        u16 hd = rd16(dg, p), sz = hd & ~1u;
        if (sz < 2 || (u32)p + sz > lh_end)
            break;
        if (!(hd & 1)) {
            while ((u32)p + sz + 2 <= lh_end) {         /* merge the free blocks that follow */
                u16 nx = rd16(dg, p + sz);
                if ((nx & 1) || (nx & ~1u) < 2 || (u32)p + sz + (nx & ~1u) > lh_end)
                    break;
                sz += nx & ~1u;
            }
            wr16(dg, p, sz);
            if (sz >= need) {
                if (sz - need >= 4) {
                    wr16(dg, p + need, sz - need);
                    sz = need;
                }
                wr16(dg, p, sz | 1);
                if (flags & 0x40)                       /* LMEM_ZEROINIT */
                    fzero(dg, p + 2, sz - 2);
                return p + 2;
            }
        }
        p += sz;
    }
    wlog("w16: LocalAlloc(%04x, %u): the %u-byte local heap has no room\n", flags, bytes, lh_end - lh_start);
    return 0;
}

/* Resize a data block without invalidating its address. */
static u16 lh_resize(struct ne_module *m,u16 h,u16 bytes,u16 flags)
{
    u16 b,old,size,need,next,rest;
    if(!m || !bytes || bytes>0xfff0u || (flags&~0x0042u)) return 0;
    b=lh_walk(m,h,0,0);
    if(!b) return 0;
    old=rd16(m->dgroup,b)&~1u;
    need=(bytes+3u)&~1u;
    if(need<4) need=4;
    size=old;
    while(size<need && (u32)b+size+2<=m->local_end) {
        next=rd16(m->dgroup,b+size);
        if((next&1) || (next&~1u)<2 || (u32)b+size+(next&~1u)>m->local_end)
            return 0;
        size+=next&~1u;
    }
    if(size<need) return 0;
    rest=size-need;
    if(rest>=4) {
        wr16(m->dgroup,b+need,rest);
        size=need;
    }
    wr16(m->dgroup,b,size|1);
    if((flags&0x40) && size>old) fzero(m->dgroup,b+old,size-old);
    return h;
}

/* The largest genuinely allocatable free payload; never discard or relocate
 * a live block implicitly to satisfy a minimum-size hint. */
u32 k_LocalCompact(u16 ss,u16 ap)
{
    struct ne_module *m;u16 p,end,hd,sz,run=0,big=0,base=0;
    if(ap>0xfffeu||!(m=local_caller(ss,ap))||!m->loaded)return 0;
    p=m->local_start;end=m->local_end;
    if(!p||p>=end||(p&1)||(end&1)||end>m->dgroup_size)return 0;
    while(p<end){if((u32)p+2>end)return 0;hd=rd16(m->dgroup,p);sz=hd&~1u;
        if(sz<2||(u32)p+sz>end)return 0;
        if(hd&1)run=0;else{run+=sz;if(run-2>big)big=run-2;}p+=sz;
    }
    p=m->local_start;run=0;
    while(p<end){hd=rd16(m->dgroup,p);sz=hd&~1u;
        if(hd&1){if(run)wr16(m->dgroup,base,run);run=0;}
        else{if(!run)base=p;run+=sz;}p+=sz;
    }
    if(run)wr16(m->dgroup,base,run);
    return big;
}

static struct local_move *move_lookup(struct ne_module *m,u16 h)
{
    struct local_move *r;for(r=moves;r;r=r->next)if(r->owner==m&&r->handle==h)return r;return 0;
}
static int move_payload(struct ne_module *m,u16 h)
{
    struct local_move *r;for(r=moves;r;r=r->next)if(r->owner==m&&r->data&&r->data==h)return 1;return 0;
}
static u16 lh_size(struct ne_module *m,u16 h)
{
    u16 b=h?lh_walk(m,h,0,0):0;return b?(rd16(m->dgroup,b)&~1u)-2:0;
}
static void lh_release(struct ne_module *m,u16 h)
{
    u16 b=lh_walk(m,h,0,0);if(b)wr16(m->dgroup,b,rd16(m->dgroup,b)&~1u);
}
static int move_valid(struct local_move *r)
{
    struct ne_module *m=r->owner;
    return lh_size(m,r->handle)>=2&&rd16(m->dgroup,r->handle)==r->data&&(!r->data||lh_size(m,r->data));
}
u16 local_alloc_for(struct ne_module *m,u16 bytes,u16 flags)
{
    struct local_move *r;u16 h,d=0;
    if(!(flags&2))return lh_alloc(m,bytes,flags);
    if(!m||bytes>0xfff0u)return 0;
    r=malloc(sizeof(*r));if(!r)return 0;
    h=lh_alloc(m,2,0);if(h&&bytes)d=lh_alloc(m,bytes,flags);
    if(!h||(bytes&&!d)){if(h)lh_release(m,h);free(r);return 0;}
    r->owner=m;r->handle=h;r->data=d;r->locks=0;r->next=moves;moves=r;
    wr16(m->dgroup,h,d);return h;
}
u16 local_resize_for(struct ne_module *m,u16 h,u16 bytes,u16 flags)
{
    struct local_move *r;u16 d,old,n,i;u8 buf[32];
    if(!m||bytes>0xfff0u||(flags&~0x0042u))return 0;
    r=move_lookup(m,h);if(!r)return move_payload(m,h)?0:lh_resize(m,h,bytes,flags);
    if(!move_valid(r))return 0;
    old=lh_size(m,r->data);
    if(!bytes){
        if(!(flags&2)||r->locks)return 0;
        if(r->data){lh_release(m,r->data);r->data=0;wr16(m->dgroup,h,0);return h;}
        bytes=6;
    }
    if(r->data&&lh_resize(m,r->data,bytes,flags))return h;
    if(r->locks)return 0;
    d=lh_alloc(m,bytes,flags);if(!d)return 0;
    n=old<bytes?old:bytes;for(i=0;i<n;){u16 k=(u16)(n-i)>sizeof(buf)?sizeof(buf):(u16)(n-i);fcopy_in(buf,m->dgroup,r->data+i,k);fcopy_out(m->dgroup,d+i,buf,k);i+=k;}
    if(r->data)lh_release(m,r->data);
    r->data=d;wr16(m->dgroup,h,d);return h;
}
u16 local_data_for(struct ne_module *m,u16 h)
{
    struct local_move *r;if(!m||!h)return 0;r=move_lookup(m,h);
    if(r)return move_valid(r)?r->data:0;
    return !move_payload(m,h)&&lh_size(m,h)?h:0;
}
u16 local_size_for(struct ne_module *m,u16 h)
{
    struct local_move *r=move_lookup(m,h);if(r)return move_valid(r)?lh_size(m,r->data):0;
    return move_payload(m,h)?0:lh_size(m,h);
}
u16 local_free_for(struct ne_module *m,u16 h)
{
    struct local_move **p=&moves,*r;if(!m||!h)return h;
    for(;(r=*p)!=0;p=&r->next)if(r->owner==m&&r->handle==h){
        if(!move_valid(r))return h;
        if(r->data)lh_release(m,r->data);
        lh_release(m,h);*p=r->next;free(r);return 0;
    }
    if(move_payload(m,h)||!lh_size(m,h))return h;
    lh_release(m,h);return 0;
}
u32 k_LocalAlloc(u16 ss,u16 ap){return local_alloc_for(local_caller(ss,ap),AW(0),AW(2));}
u32 k_LocalReAlloc(u16 ss,u16 ap){return local_resize_for(local_caller(ss,ap),AW(4),AW(2),AW(0));}
u32 k_LocalFree(u16 ss,u16 ap)
{
    u16 h=AW(0),result=local_free_for(local_caller(ss,ap),h);
    if(result)wlog("w16: LocalFree(%04x): not a local heap block in use\n",h);
    return result;
}
u32 k_LocalLock(u16 ss,u16 ap)
{
    struct ne_module *m=local_caller(ss,ap);u16 h=AW(0),d=local_data_for(m,h);struct local_move *r=move_lookup(m,h);
    if(d&&r&&r->locks<255)++r->locks;
    return d;
}
u32 k_LocalUnlock(u16 ss,u16 ap)
{
    struct local_move *r=move_lookup(local_caller(ss,ap),AW(0));return r&&move_valid(r)&&r->locks?--r->locks!=0:0;
}
u32 k_LocalSize(u16 ss,u16 ap){return local_size_for(local_caller(ss,ap),AW(0));}
