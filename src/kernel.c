/*
 * kernel.c - KERNEL entry points, task setup and the INT 21h (DOS) services a
 * Windows program in real mode calls directly.
 */
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <time.h>
#include "w16.h"
#if W16_NATIVE_OVL == 4 && !defined(W16_HOST)
#define k_GetProfileInt w16_doc_k_GetProfileInt
#define k_GetProfileString w16_doc_k_GetProfileString
#define k_GetPrivateProfileInt w16_doc_k_GetPrivateProfileInt
#define k_GetPrivateProfileString w16_doc_k_GetPrivateProfileString
#define k_WriteProfileString w16_doc_k_WriteProfileString
#define k_WritePrivateProfileString w16_doc_k_WritePrivateProfileString
#define k_MapVirtualKey w16_doc_k_MapVirtualKey
#define k_GetKeyNameText w16_doc_k_GetKeyNameText
#endif
#include "launch.h"

struct ne_module *w16_mod,*w16_aux;
u16 w16_exit_code;
int opt_strict_dos;
static u16 dos_vectors[256 * 2 / 16];   /* virtual vectors set by the program: [n] off,seg for a few */
static struct { u8 vec; u16 off, seg; } vtab[8];
static int nvtab;
static char modfile[64];                /* DOS-style module file name */

#define CMDLINE_OFF 0x81

/* ---------------------------------------------------------------- task setup */
int task_setup(struct ne_module *m, const char *path, int argc, char **argv)
{
    const char *base = strrchr(path, '/');
    u16 n = 0, i;
    char *d;

    base = base ? base + 1 : path;
    strcpy(modfile, "C:\\");
    d = modfile + 3;
    for (i = 0; base[i] && i < 12; i++)
        *d++ = (base[i] >= 'a' && base[i] <= 'z') ? base[i] - 32 : base[i];
    *d = 0;

    /* PSP: INT 20h, top of memory, environment segment, command tail */
    if (seg_alloc(16, &m->psp) || seg_alloc(4, &m->envseg)) {
        wlog("w16: no memory for the program segment prefix\n");
        return W16_ENOMEM;
    }
    m->total_bytes += 16 * 16 + 4 * 16;
    fzero(m->psp, 0, 256);
    wr8(m->psp, 0, 0xCD); wr8(m->psp, 1, 0x20);
    wr16(m->psp, 2, 0xA000);
    wr16(m->psp, 0x2C, m->envseg);
    for (i = 0; i < (u16)argc && n < 120; i++) {
        const char *a = argv[i];
        if (i)
            wr8(m->psp, CMDLINE_OFF + n++, ' ');
        while (*a && n < 120)
            wr8(m->psp, CMDLINE_OFF + n++, *a++);
    }
    wr8(m->psp, 0x80, (u8)n);
    wr8(m->psp, CMDLINE_OFF + n, 0);        /* Windows hands the tail over NUL-terminated */

    /* environment: one variable, then the program name (DOS 3+ layout) */
    fzero(m->envseg, 0, 64);
    fcopy_out(m->envseg, 0, "W16=ELKS\0\0\1\0", 12);
    fcopy_out(m->envseg, 12, modfile, strlen(modfile) + 1);

    /* instance data words at DGROUP:0006..000F */
    wr16(m->dgroup, 0x06, 0);                          /* pLocalHeap: no local heap manager */
    wr16(m->dgroup, 0x0A, m->seg[m->autodata - 1].minalloc);   /* pStackTop (lowest) */
    wr16(m->dgroup, 0x0C, m->init_sp);                 /* pStackMin */
    wr16(m->dgroup, 0x0E, m->init_sp);                 /* pStackBottom (highest) */
    local_heap_init(m);
    return W16_OK;
}

/* ---------------------------------------------------------------- KERNEL */
/* Set or clear the per-task movable-memory notification callback. Global
 * storage in this runtime is not compacted or implicitly discarded. */
u32 k_GlobalNotify(u16 ss,u16 ap)
{
    w16_mod->discard_notify=AL(0);
    return 0; /* Win16 void Pascal, not the previous callback */
}

/* The active task owns the synthetic DOS block, including while a
 * companion DLL is executing. Return the same far pointer as PSP:002C. */
u32 k_GetDOSEnvironment(u16 ss, u16 ap)
{
    (void)ss; (void)ap;
    return w16_mod ? (u32)w16_mod->envseg << 16 : 0;
}

u32 k_GetVersion(u16 ss, u16 ap)
{
    (void)ss; (void)ap;
    return 0x031E0003ul;        /* Windows 3.0 (AL=3 AH=0), DOS 3.30 in DX */
}

u32 k_WaitEvent(u16 ss, u16 ap)
{
    (void)ss; (void)ap;
    return 0;
}

/* HMODULEs use the same loaded DGROUP identity as hInstance in this
 * single-task runtime. Built-in API providers have no NE image/heap handle. */
static int module_name_equal(const char *a,const char *b)
{
 for(;*a&&*b;a++,b++) {
  u8 x=(u8)*a,y=(u8)*b;
  if(x>='a'&&x<='z')x-=32;
  if(y>='a'&&y<='z')y-=32;
  if(x!=y)return 0;
 }
 return !*a&&!*b;
}
static struct ne_module *module_from_name(u16 seg,u16 off,int exe)
{
 struct ne_module *m=w16_mod,*dll;char name[13],*dot;u16 i;u8 c;
 if(!m || !m->loaded)return 0;
 if(!off&&!seg)return exe?m:0;
 for(i=0;i<sizeof(name);i++) {
  if((u32)off+i>0xffffUL || ((u32)seg<<4)+off+i>0xfffffUL)return 0;
  c=rd8(seg,off+i);if(c>='a'&&c<='z')c-=32;
  name[i]=(char)c;if(!c)break;
  if(c==':'||c=='/'||c=='\\')return 0; /* resident module names, never a filename search */
 }
 if(i==sizeof(name) || !i)return 0;
 dot=strchr(name,'.');
 if(dot) {
  if(strlen(dot)!=4 || !((dot[1]=='E'&&dot[2]=='X'&&dot[3]=='E') ||
                         (dot[1]=='D'&&dot[2]=='L'&&dot[3]=='L')))return 0;
  *dot=0;
 }
 if(!name[0] || strlen(name)>8)return 0;
 if(w16_aux&&w16_aux->initialized&&module_name_equal(name,w16_aux->name))return w16_aux;
 if(exe&&module_name_equal(name,m->name))return m;
 for(i=0;i<m->nmod;i++) {
  dll=m->dependencies[i];
  if(dll && dll->loaded && (module_name_equal(name,m->modname[i]) || module_name_equal(name,dll->name)))return dll;
 }
 return 0;
}
#define BUILTIN_KEYBOARD 0xfff0u /* not a real-mode DGROUP */
#if W16_SELFLOAD
#define BUILTIN_CORE 0xfff1u     /* KERNEL, USER, GDI follow in MOD_ order */
#endif
static int is_keyboard_module(u16 seg,u16 off)
{
    const char *p="KEYBOARD";
    u16 i;
    if(!(seg||off) || (u32)off+9>0x10000UL ||
       ((u32)seg<<4)+off+9>0x100000UL)return 0;
    for(i=0;i<8;i++){
        u8 c=rd8(seg,off+i);
        if(c>='a'&&c<='z')c-=32;
        if(c!=(u8)p[i])return 0;
    }
    return !rd8(seg,off+8);
}
#include "keynames.h"
u32 k_MapVirtualKey(u16 ss,u16 ap)
{
    u16 code=AW(2),mode=AW(0);
    if(mode==0)return code<sizeof(kbd_to_scan)?kbd_to_scan[code]:0;
    if(mode==1)return code<sizeof(kbd_from_scan)?kbd_from_scan[code]:0;
    if(mode==2||mode==3)return code<sizeof(kbd_unshifted)?kbd_unshifted[code]:0;
    return 0;
}
u32 k_GetKeyNameText(u16 ss,u16 ap)
{
    u16 n=0,max=AW(0),off=AW(2),seg=AW(4),key=AW(8),scan=key&0xff;
    const char W16_RO_FAR *p=(key&0x100)?kbd_extended_names:kbd_names;
    if((i16)max<=0 || !(seg||off) || (u32)off+max>0x10000UL ||
       ((u32)seg<<4)+off+max>0x100000UL)return 0;
    while(*p && (u8)*p!=scan){p++;while(*p)p++;p++;}
    if(*p){p++;while(*p && n+1<max)wr8(seg,off+n++,*p++);}
    wr8(seg,off+n,0);
    return n;
}

u32 k_GetModuleHandle(u16 ss,u16 ap)
{
 struct ne_module *m;
 if(ap>0xfffcu || !w16_mod || !w16_mod->loaded)return 0;
 m=module_from_name(AW(2),AW(0),1);
 if(m)return m->dgroup;
 if(is_keyboard_module(AW(2),AW(0)))return BUILTIN_KEYBOARD;
#if W16_SELFLOAD
 {
  static const char core[4][8]={"KERNEL","USER","GDI","DISPLAY"}; /* first three: MOD_ number */
  char name[9];
  u16 i,off=AW(0),seg=AW(2);
  if(seg||off){
   for(i=0;i<sizeof(name);i++)if(!(name[i]=(char)rd8(seg,off+i)))break;
   if(i<sizeof(name))for(i=0;i<4;i++)if(!strcasecmp(name,core[i]))return BUILTIN_CORE+i;
  }
 }
#endif
 return 0;
}
u32 k_LoadLibrary(u16 ss,u16 ap)
{
 struct ne_module *m=ap<=0xfffcu?module_from_name(AW(2),AW(0),0):0;
 if(!m||!m->initialized)return 2; /* no untrusted filename search from the guest */
 if(m->dynamic_refs==0xffffu)return 8;
 m->dynamic_refs++;
 return m->dgroup;
}
u32 k_FreeLibrary(u16 ss,u16 ap)
{
 struct ne_module *m=ap<=0xfffeu?task_instance_module(AW(0)):0;
 /* CLI-pinned DLL code remains resident until task teardown. */
 if(m&&m->library&&m->dynamic_refs)m->dynamic_refs--;
 return 0;
}
u32 k_GetProcAddress(u16 ss,u16 ap)
{
 struct ne_module *m;
 u16 off,seg,s,o,i,h;
 int builtin,idx,mod=MOD_KEYBOARD;
 char name[64];
 if(ap>0xfffau)return 0;
 h=AW(4);builtin=h==BUILTIN_KEYBOARD;
#if W16_SELFLOAD
 if(h>=BUILTIN_CORE&&h<BUILTIN_CORE+3){builtin=1;mod=h-BUILTIN_CORE;}
#endif
 m=builtin?w16_mod:task_instance_module(h);
 if(!m||!m->loaded||(m->library&&!m->initialized))return 0;
 off=AW(0);seg=AW(2);
 if(seg) {
  for(i=0;i<sizeof(name);i++) {
   if((u32)off+i>0xffffUL||((u32)seg<<4)+off+i>0xfffffUL)return 0;
   if(!(name[i]=(char)rd8(seg,off+i)))break;
  }
  if(!i||i==sizeof(name))return 0;
 }
 if(builtin){
  idx=seg?api_find_name(mod,name):api_find_ord(mod,off);
  return api_target(idx,&s,&o)?0:((u32)s<<16)|o;
 }
#if W16_STABLE_ENTRIES
 return ne_export_target(m,seg?name:0,seg?0:off,&s,&o)?0:((u32)s<<16)|o;
#else
 return ne_export(m,seg?name:0,seg?0:off,&s,&o)?0:((u32)m->seg[s-1].sel<<16)|o;
#endif
}
u32 k_GetNumTasks(u16 ss,u16 ap)
{
 (void)ss;(void)ap;
 /* Bound libraries are modules of this one task, not additional tasks. */
 return w16_mod && w16_mod->loaded && !w16_mod->library?launch_tasks():0;
}

/* A loaded guest task is owned by this native process, not by one particular
 * NE module. A PID is a stable opaque 16-bit identity for its lifetime only.
 * No handle gives access to another process or its address space. */
u16 task_current_handle(void)
{
 u32 id;
 if(!w16_mod||!w16_mod->loaded||w16_mod->library)return 0;
 id=(u32)getpid();
 return id<0xffffUL?(u16)id:0;
}
u32 k_GetCurrentTask(u16 ss,u16 ap)
{
 (void)ss;(void)ap;
 return task_current_handle();
}

/* GetModuleFileName(hModule, lpFilename, nSize) */
u32 k_GetModuleFileName(u16 ss, u16 ap)
{
    u16 size = AW(0), off = AW(2), seg = AW(4), n = strlen(modfile);
    if (!size)
        return 0;
    if (n > size - 1)
        n = size - 1;
    fcopy_out(seg, off, modfile, n);
    wr8(seg, off + n, 0);
    return n;
}

/* InitTask(): AX=1, BX=command line offset, CX=stack size, DX=nCmdShow, ES=PSP, SI=hPrev, DI=hInstance */
u32 k_InitTask(u16 ss, u16 ap)
{
    struct ne_module *m = w16_mod;
    u16 frame = ap - 12;
    wr16(ss, frame + 0, m->dgroup);     /* DI */
    wr16(ss, frame + 2, 0);             /* SI */
    w16_ret_bx = CMDLINE_OFF;
    w16_ret_cx = m->stack;
    w16_ret_es = m->psp;
    if (opt_verbose) {
        char tail[121];
        u16 n = rd8(m->psp, 0x80);
        if (n > sizeof(tail) - 1) n = sizeof(tail) - 1;
        fcopy_in(tail, m->psp, CMDLINE_OFF, n);
        tail[n] = 0;
        vlog("w16: InitTask: hInstance %04x, PSP %04x, command line \"%s\"\n",
             m->dgroup, m->psp, tail);
    }
    return ((u32)launch_show()<<16)|1;   /* actual WinExec nCmdShow */
}

/* GetWinFlags(): real mode on an 8086-class CPU, no EMS frame */
u32 k_GetWinFlags(u16 ss, u16 ap)
{
    (void)ss; (void)ap;
    return 0x0040ul;            /* WF_CPU086 */
}

/* Selector 5's no-EMS result uses a raw entry to retain caller registers.
 * No Windows EMS page frame is exposed by this runtime (see GetWinFlags).
 * Other private selectors require behavior we do not provide. */
u32 k_GetCurPID(u16 ss,u16 ap)
{
#if W16_SELFLOAD
    /* Selector 0: DX carries the expanded-memory flags; none are present. */
    if(!rd16(ss,ap+2))return 0;
#endif
    wlog("w16: unsupported GetCurPID selector %u\n", rd16(ss,ap+2));
    w16_exit16(W16_EIMPORT);
    return W16_EIMPORT;
}

/* GetModuleUsage(hModule): one instance of everything */
u32 k_GetModuleUsage(u16 ss, u16 ap)
{
    (void)ss; (void)ap;
    return 1;
}

/* LockSegment(wSegment) / UnlockSegment(wSegment): segments never move here; -1 means the caller's DS */
u32 k_LockSegment(u16 ss, u16 ap)
{
    u16 s = AW(0);
#if W16_SELFLOAD
    /* Real-mode KERNEL leaves the segment address in DX, and callers test it. */
    if (s == 0xFFFF)
        s = rd16(ss, (u16)(ap - 12 + 4));
    return ((u32)s << 16) | s;
#else
    return s == 0xFFFF ? rd16(ss, (u16)(ap - 12 + 4)) : s;
#endif
}

u32 k_UnlockSegment(u16 ss, u16 ap)
{
    return k_LockSegment(ss, ap);
}

/* MakeProcInstance(lpProc, hInstance): an instance thunk "mov ax,hInstance; jmp far lpProc",
 * the same code Windows builds in real mode. 32 thunks of 8 bytes in one loader-owned segment. */
#define NTHUNK 32
static u8 thunk_used[NTHUNK];
#ifndef W16_HOST
static u16 pm_thunks[NTHUNK];
#endif

u32 k_MakeProcInstance(u16 ss, u16 ap)
{
    struct ne_module *m = w16_mod;
    u16 hinst = AW(0), off = AW(2), seg = AW(4), i, t;
    if (!seg && !off)
        return 0;
#ifndef W16_HOST
    if (w16_pm) {
        u16 slot;
        for (i = 0; i < NTHUNK && pm_thunks[i]; ++i) {}
        if (i == NTHUNK || seg_alloc(1, &slot)) return 0;
        wr8(slot, 0, 0xB8);
        wr16(slot, 1, hinst ? hinst : m->dgroup);
        wr8(slot, 3, 0xEA);
        wr16(slot, 4, off);
        wr16(slot, 6, seg);
        if (w16_pm_seal(slot)) { seg_free(slot); return 0; }
        pm_thunks[i] = slot;
        return (u32)slot << 16;
    }
#endif
    if (!m->thunkseg) {
        if (seg_alloc(NTHUNK * 8 / 16, &m->thunkseg)) {
            wlog("w16: MakeProcInstance: no memory for thunks\n");
            return 0;
        }
        m->total_bytes += NTHUNK * 8;
        memset(thunk_used, 0, sizeof(thunk_used));
    }
    for (i = 0; i < NTHUNK && thunk_used[i]; i++)
        ;
    if (i == NTHUNK) {
        wlog("w16: MakeProcInstance: thunk table full (%d)\n", NTHUNK);
        return 0;
    }
    thunk_used[i] = 1;
    t = i * 8;
    wr8(m->thunkseg, t, 0xB8);                  /* mov ax, hInstance */
    wr16(m->thunkseg, t + 1, hinst ? hinst : m->dgroup);
    wr8(m->thunkseg, t + 3, 0xEA);              /* jmp far seg:off */
    wr16(m->thunkseg, t + 4, off);
    wr16(m->thunkseg, t + 6, seg);
    vlog("w16: MakeProcInstance(%04x:%04x, %04x) -> %04x:%04x\n", seg, off, hinst, m->thunkseg, t);
    return ((u32)m->thunkseg << 16) | t;
}

/* FreeProcInstance(lpProc) */
u32 k_FreeProcInstance(u16 ss, u16 ap)
{
    struct ne_module *m = w16_mod;
    u16 off = AW(0), seg = AW(2);
#ifndef W16_HOST
    if (w16_pm && !off && seg) {
        u16 i;
        for (i = 0; i < NTHUNK; ++i)
            if (pm_thunks[i] == seg) { seg_free(seg); pm_thunks[i] = 0; break; }
        return 0;
    }
#endif
    if (m->thunkseg && seg == m->thunkseg && !(off & 7) && off / 8 < NTHUNK)
        thunk_used[off / 8] = 0;
    return 0;
}

/* Loaded instances and ordinary same-task callback ownership. */
/* A DLL runs on the task stack but has its own DS and local heap. */
/* Loaded modules identify their instances by their DGROUP selector. */
struct ne_module *task_instance_module(u16 ds)
{
    int i;
    if(w16_mod && w16_mod->dgroup==ds) return w16_mod;
    if(w16_aux && w16_aux->loaded && w16_aux->dgroup==ds) return w16_aux;
    for(i=0;w16_mod && i<w16_mod->nmod;i++) {
        struct ne_module *m=w16_mod->dependencies[i];
        if(m && m->loaded && m->dgroup==ds) return m;
    }
    return 0;
}
/* Only resident code (or an active MakeProcInstance thunk targeting it)
 * participates in hosted Win16 subclass calls. */
static u16 code_instance(struct ne_module*m,u16 seg,u16 off)
{
    u16 i;
#if W16_STABLE_ENTRIES
    if(ne_stable_callback(m,seg,off))return m->dgroup;
#endif
    if(m&&m->loaded)for(i=0;i<m->nseg;i++)
        if(m->seg[i].sel==seg && !(m->seg[i].flags&1) &&
           m->seg[i].fileoff && off<m->seg[i].size)return m->dgroup;
    return 0;
}
u16 task_callback_instance(u16 seg,u16 off)
{
    u16 i,inst;
    if(!w16_mod || !seg)return 0;
    if(seg==w16_mod->thunkseg) {
        if((off&7)||off/8>=NTHUNK||!thunk_used[off/8] ||
           rd8(seg,off)!=0xb8||rd8(seg,off+3)!=0xea)return 0;
        i=rd16(seg,off+4);seg=rd16(seg,off+6);off=i;
    }
    inst=code_instance(w16_mod,seg,off);
    if(!inst)inst=code_instance(w16_aux,seg,off);
    for(i=0;!inst && i<w16_mod->nmod;i++)
        inst=code_instance(w16_mod->dependencies[i],seg,off);
    return inst;
}
/* ---------------------------------------------------------------- resources */
/* FindResource returns an HRSRC naming a file range; LoadResource reads it into a segment of its own,
 * whose selector is the HGLOBAL, so GlobalLock/LockResource return seg:0. Programs may write to it. */
struct resource_ref { struct resource_ref *next; u16 info,len,seg,refs; };
static struct resource_ref *rsrc;
static struct resource_ref *rsrc_by_seg(u16 seg)
{
    struct resource_ref *r;
    if(seg)for(r=rsrc;r;r=r->next)if(r->seg==seg)return r;
    return 0;
}

/* FindResource(hInstance, lpName, lpType) */
u32 k_FindResource(u16 ss, u16 ap)
{
    char tname[34], name[34];u16 tid,id,len,info=0;u32 off;
    if(ap>0xfff6u||!w16_mod)return 0;
    if(AW(8)&&AW(8)!=w16_mod->dgroup)return 0;
    res_name(AW(0),AW(2),tname,&tid);res_name(AW(4),AW(6),name,&id);
    if(ne_res_find_info(w16_mod,tid,tname[0]?tname:0,name[0]?name:0,id,&off,&len,&info))return 0;
    return info;
}

/* LoadResource(hInstance,hResInfo): only main task's table is supported. */
u32 k_LoadResource(u16 ss, u16 ap)
{
    struct resource_ref *r;u16 h,len,sel,paras,pos,n;u32 off;
    u8 *buf=w16_scratch;
    if(ap>0xfffcu||!w16_mod)return 0;
    if(AW(2)&&AW(2)!=w16_mod->dgroup)return 0;
    h=AW(0);
    for(r=rsrc;r;r=r->next)if(r->info==h){
        if(r->refs==0xffff)return 0;
        ++r->refs;return r->seg;
    }
    if(ne_res_range(w16_mod,h,&off,&len))return 0;
    r=malloc(sizeof(*r));if(!r)return 0;
    paras=(u16)(((u32)len+15u)>>4);
    if(seg_alloc(paras?paras:1,&sel)){free(r);return 0;}
    for(pos=0;pos<len;pos+=n){
        n=len-pos>1024u?1024u:len-pos;
        if(ne_read(w16_mod,off+pos,buf,n)){seg_free(sel);free(r);return 0;}
        fcopy_out(sel,pos,buf,n);
    }
    r->len=len;r->seg=sel;r->info=h;r->refs=1;r->next=rsrc;rsrc=r;
    return sel;
}

/* DirectResAlloc(hInstance, type, size): an independently allocated movable
 * resource block owned by this task. Type (normally 0x10) is not a flags word.
 * Unloaded/foreign module ownership is unsupported, never silently reassigned. */
u32 k_DirectResAlloc(u16 ss,u16 ap)
{
 if(ap>0xfffau||!w16_mod||!w16_mod->loaded||AW(4)!=w16_mod->dgroup)return 0;
 return global_alloc(AW(0),2);
}

/* Bounded read view for USER's resource handlers. Ordinary movable blocks
 * acquire a lock; loaded resource segments already have a stable address.
 * The caller balances either kind with global_unlock (a no-op for resources). */
int resource_view(u16 h,u16 *seg,u16 *len)
{
    struct resource_ref *r=rsrc_by_seg(h);u32 size,ptr;
    if(r){*seg=h;*len=r->len;return 1;}
    size=global_size(h);
    if(!size || size>65520UL || !global_pointer(h,&ptr))return 0;
    *seg=(u16)(ptr>>16);*len=(u16)size;return 1;
}

/* GlobalLock(hMem) / LockResource(hResData): far pointer to a loaded resource */
u32 k_GlobalLock(u16 ss, u16 ap)
{
    u16 h = AW(0);
    u32 ptr;
    if(global_pointer(h,&ptr)) return ptr;
    if (!rsrc_by_seg(h)) {
        wlog("w16: GlobalLock(%04x): only loaded resources are global memory here\n", h);
        return 0;
    }
    return (u32)h << 16;
}

u32 k_GlobalUnlock(u16 ss, u16 ap) { return global_unlock(AW(0)); }
u32 k_GlobalSize(u16 ss,u16 ap)
{
    struct resource_ref *r=rsrc_by_seg(AW(0));
    return r?((u32)r->len+15)&~15UL:global_size(AW(0));
}

/* FreeResource(hResData): 0 on success */
u32 k_FreeResource(u16 ss, u16 ap)
{
    struct resource_ref **link=&rsrc,*r;u16 h=AW(0);
    while((r=*link)!=0 && r->seg!=h)link=&r->next;
    if(!r)return 1;
    if(--r->refs)return 1;
    *link=r->next;seg_free(r->seg);free(r);return 0;
}

void rsrc_census(u16 *n,u32 *bytes)
{
    struct resource_ref *r;
    *n=0;*bytes=0;
    for(r=rsrc;r;r=r->next){++*n;*bytes+=((u32)r->len+15)&~15ul;}
}

/* resources the program never freed go with the task, as in Windows */
void kernel_shutdown(void)
{
#ifndef W16_HOST
    if (w16_pm) {
        u16 i;
        for (i = 0; i < NTHUNK; ++i)
            if (pm_thunks[i]) { seg_free(pm_thunks[i]); pm_thunks[i] = 0; }
    }
#endif
    int n = 0;
    files_shutdown();
    clipboard_shutdown();
    global_shutdown();
    local_heap_shutdown();
    while(rsrc){struct resource_ref *r=rsrc;rsrc=r->next;seg_free(r->seg);free(r);++n;}
    if (n)
        vlog("w16: freed %d loaded resource(s) at exit\n", n);
}

/* ---------------------------------------------------------------- strings, instance data */
static u16 fstrlen(u16 seg, u16 off)
{
    u16 n = 0;
    while (rd8(seg, (u16)(off + n)) && n < 0xFFF0u)
        n++;
    return n;
}

/* lstrcpy(lpString1, lpString2) / lstrcat(lpString1, lpString2) / lstrlen(lpString) */
u32 k_lstrcpy(u16 ss, u16 ap)
{
    u16 so = AW(0), sg = AW(2), dof = AW(4), dg = AW(6), i = 0;
    u8 c;
    do {
        c = rd8(sg, (u16)(so + i));
        wr8(dg, (u16)(dof + i), c);
        i++;
    } while (c && i < 0xFFF0u);
    return ((u32)dg << 16) | dof;
}

u32 k_lstrcat(u16 ss, u16 ap)
{
    u16 dof = AW(4), dg = AW(6), n = fstrlen(dg, dof);
    wr16(ss, ap + 4, (u16)(dof + n));
    k_lstrcpy(ss, ap);
    wr16(ss, ap + 4, dof);
    return ((u32)dg << 16) | dof;
}

u32 k_lstrlen(u16 ss, u16 ap) { return fstrlen(AW(2), AW(0)); }

/* GetInstanceData(hInstance, pData, nCount): copy from a previous instance's data segment */
u32 k_GetInstanceData(u16 ss, u16 ap)
{
    u16 n = AW(0), off = AW(2), from = AW(4), to = w16_mod->dgroup, i;
    if (from != to)
        for (i = 0; i < n; i++)
            wr8(to, (u16)(off + i), rd8(from, (u16)(off + i)));
    return n;
}

/* ---------------------------------------------------------------- WIN.INI */
static void farstr(char *dst, u16 off, u16 seg, u16 max)
{
    if (seg || off)
        fstrncpy_in(dst, seg, off, max);
    else
        dst[0] = 0;
}

/* GetProfileInt(lpAppName, lpKeyName, nDefault) */
static u32 profile_int(u16 ss, u16 ap, const char *path)
{
    char app[40], key[40], v[16];
    u16 r = 0, k;
    farstr(key, AW(2), AW(4), sizeof(key));
    farstr(app, AW(6), AW(8), sizeof(app));
    if (!path || prof_get(path, app, key, v, sizeof(v)) < 0)
        return AW(0);
    for (k = 0; v[k] >= '0' && v[k] <= '9'; k++)
        r = (u16)(r * 10 + (v[k] - '0'));
    vlog("w16: GetProfileInt [%s] %s = %u\n", app, key, r);
    return r;
}

/* GetProfileString(lpAppName, lpKeyName, lpDefault, lpReturnedString, nSize) */
static u32 profile_string(u16 ss, u16 ap, const char *path)
{
    char app[40], key[40], v[80];
    u16 size = AW(0), ro = AW(2), rs = AW(4), n;
    int r;
    if (!size)
        return 0;
    farstr(app, AW(14), AW(16), sizeof(app));
    farstr(key, AW(10), AW(12), sizeof(key));
    r = -1;
    if (path) {
        if (AW(10) || AW(12))
            r = prof_get(path, app, key, v, sizeof(v));
        else if (AW(14) || AW(16)) {
            if ((!rs && !ro) || (u32)ro + size > 65536UL || ((u32)rs << 4) + ro + size > 0x100000UL)
                return 0;
            r = prof_keys(path, app, rs, ro, size);
            if (r >= 0)
                return r;
        }
    }
    if (r < 0)
        farstr(v, AW(6), AW(8), sizeof(v));
    n = (u16)strlen(v);
    if (n > size - 1)
        n = size - 1;
    fcopy_out(rs, ro, v, n);
    wr8(rs, (u16)(ro + n), 0);
    vlog("w16: GetProfileString [%s] %s = \"%s\"%s\n", app, key, v, r < 0 ? " (default)" : "");
    return n;
}

u32 k_GetProfileInt(u16 ss, u16 ap) { return profile_int(ss, ap, prof_path()); }
u32 k_GetProfileString(u16 ss, u16 ap) { return profile_string(ss, ap, prof_path()); }

/* Private profiles stay inside the established Windows directory mapping. */
static const char *private_ini(u16 seg, u16 off, char *path, int write)
{
    char input[124];
    unsigned n;
    if (!seg) return 0;
    for (n = 0; n < sizeof(input); ++n) {
        if ((u32)off + n > 0xfffful) return 0;
        input[n] = rd8(seg, (u16)(off+n));
        if (!input[n]) return files_private_profile(input,path,write) ? 0 : path;
    }
    return 0;
}

u32 k_GetPrivateProfileInt(u16 ss, u16 ap)
{
    char file[64];
    return profile_int(ss, ap + 4, private_ini(AW(2), AW(0), file, 0));
}

u32 k_GetPrivateProfileString(u16 ss, u16 ap)
{
    char file[64];
    return profile_string(ss, ap + 4, private_ini(AW(2), AW(0), file, 0));
}

/* WriteProfileString(lpAppName, lpKeyName, lpString): NULL string deletes the key, NULL key the section */
static u32 write_settings(u16 ss, u16 ap, const char *file)
{
    char app[40], key[40], v[80];
    int nokey = !AW(4) && !AW(6), noval = !AW(0) && !AW(2), r;
    farstr(v, AW(0), AW(2), sizeof(v));
    farstr(key, AW(4), AW(6), sizeof(key));
    farstr(app, AW(8), AW(10), sizeof(app));
    r = file ? prof_put_private(file, app, nokey ? 0 : key, noval ? 0 : v) :
               prof_put(prof_path(), app, nokey ? 0 : key, noval ? 0 : v);
    if (r)
        wlog("w16: WriteProfileString [%s] %s: cannot rewrite %s\n", app, key, file ? file : prof_path());
    else
        vlog("w16: WriteProfileString [%s] %s = \"%s\"\n", app, nokey ? "(section)" : key, noval ? "(deleted)" : v);
    return r ? 0 : 1;
}

u32 k_WriteProfileString(u16 ss,u16 ap) { return write_settings(ss,ap,0); }

u32 k_WritePrivateProfileString(u16 ss,u16 ap)
{
    char file[64];
    const char *ext;
    if (!private_ini(AW(2),AW(0),file,1) || !(ext=strrchr(file,'.')) || strlen(ext)!=4 ||
        (ext[1]|32)!='i' || (ext[2]|32)!='n' || (ext[3]|32)!='i')
        return 0;
    if (!(AW(12) || AW(14))) return !(AW(8)||AW(10)||AW(4)||AW(6)); /* no cached writes */
    return write_settings(ss,ap+4,file);
}

/* ---------------------------------------------------------------- INT 21h */
/* register frame at w16_app_ss:w16_app_sp: AX BX CX DX SI DI ES DS BP IP CS FLAGS */
#define R_AX 0
#define R_BX 2
#define R_CX 4
#define R_DX 6
#define R_SI 8
#define R_DI 10
#define R_ES 12
#define R_DS 14
#define R_IP 18
#define R_CS 20
#define R_FL 22

void dos_init(void)
{
    nvtab = 0;
    files_reset_dos_error();
    (void)dos_vectors;
}

void W16_CDECL w16_int21_dispatch(void)
{
    u16 ss = w16_app_ss, f = w16_app_sp;
    u16 ax = rd16(ss, f + R_AX), ah = ax >> 8, al = ax & 0xFF;
    u16 fl = rd16(ss, f + R_FL) & ~1u;      /* clear carry */
    int i;

    if (opt_trace)
        wlog("w16: INT 21h AH=%02x AL=%02x BX=%04x from %04x:%04x\n", ah, al, rd16(ss, f + R_BX), rd16(ss, f + R_FL - 2), rd16(ss, f + R_FL - 4));
    switch (ah) {
    case 0x00:                  /* terminate */
        w16_exit_code = 0;
        w16_exit16(0);
        break;
    case 0x4C:                  /* terminate with return code */
        w16_exit_code = al;
        vlog("w16: program exit via INT 21h AH=4Ch, code %u\n", al);
        w16_exit16(al);
        break;
    case 0x30:                  /* DOS version: 3.30 */
        wr16(ss, f + R_AX, 0x1E03);
        wr16(ss, f + R_BX, 0);
        wr16(ss, f + R_CX, 0);
        break;
    case 0x0E:                  /* only mapped C:; unavailable drives do not change it */
        /* AL is the drive-index limit (C + 1), not an error/drive selector.
         * DOS gives no carry result for this call; preserve incoming flags. */
        fl=rd16(ss,f+R_FL);
        wr16(ss,f+R_AX,(ax&0xff00)|3);
        break;
    case 0x19:                  /* current drive: C: */
        wr16(ss, f + R_AX, (ax & 0xFF00) | 2);
        break;
    case 0x25:                  /* set vector: recorded, never installed in the real IVT */
        for (i = 0; i < nvtab && vtab[i].vec != al; i++)
            ;
        if (i == nvtab && nvtab < 8)
            nvtab++;
        if (i < 8) {
            vtab[i].vec = (u8)al; vtab[i].off = rd16(ss, f + R_DX); vtab[i].seg = rd16(ss, f + R_DS);
        }
        vlog("w16: INT 21h set vector %02x to %04x:%04x (virtual, not installed)\n", al,
              rd16(ss, f + R_DS), rd16(ss, f + R_DX));
        break;
    case 0x35:                  /* get vector: virtual table, else 0:0 */
        for (i = 0; i < nvtab && vtab[i].vec != al; i++)
            ;
        wr16(ss, f + R_BX, i < nvtab ? vtab[i].off : 0);
        wr16(ss, f + R_ES, i < nvtab ? vtab[i].seg : 0);
        break;
    case 0x2A: case 0x2C: {     /* date / time */
        time_t t = time(0);
        struct tm *tm = localtime(&t);
        if (ah == 0x2A) {
            wr16(ss, f + R_CX, tm->tm_year + 1900);
            wr16(ss, f + R_DX, ((tm->tm_mon + 1) << 8) | tm->tm_mday);
            wr16(ss, f + R_AX, (ax & 0xFF00) | tm->tm_wday);
        } else {
            wr16(ss, f + R_CX, (tm->tm_hour << 8) | tm->tm_min);
            wr16(ss, f + R_DX, tm->tm_sec << 8);
        }
        break;
    }
    case 0x3B: {               /* task-local logical directory; no native chdir */
        u16 error=files_chdir(rd16(ss,f+R_DS),rd16(ss,f+R_DX));
        if(error){wr16(ss,f+R_AX,error);fl|=1;}
        break;
    }
    case 0x43: {               /* real representable file/directory attributes */
        u16 attr=rd16(ss,f+R_CX),error=files_attributes(rd16(ss,f+R_DS),rd16(ss,f+R_DX),al,&attr);
        if(error){wr16(ss,f+R_AX,error);fl|=1;}
        else if(!al)wr16(ss,f+R_CX,attr);
        break;
    }
    case 0x47: {               /* current directory on our confined C: drive */
        u16 error=files_getcwd(rd16(ss,f+R_DX)&255,rd16(ss,f+R_DS),rd16(ss,f+R_SI));
        wr16(ss,f+R_AX,error?error:0x0100);
        if(error)fl|=1;
        break;
    }
    case 0x41: {               /* unlink within mapped local drive only */
        u16 error=files_unlink(rd16(ss,f+R_DS),rd16(ss,f+R_DX));
        wr16(ss,f+R_AX,error);
        if(error) fl|=1;
        break;
    }
    case 0x56: {               /* rename a closed file within mapped C: */
        u16 error=files_rename(rd16(ss,f+R_DS),rd16(ss,f+R_DX),rd16(ss,f+R_ES),rd16(ss,f+R_DI));
        wr16(ss,f+R_AX,error);
        if(error)fl|=1;
        break;
    }
    case 0x44: {               /* DOS device info, read-only subfunction */
        u16 info,error;
        if(al)goto unsupported;
        error=files_device_info(rd16(ss,f+R_BX),&info);
        if(error){wr16(ss,f+R_AX,error);fl|=1;}
        else{wr16(ss,f+R_AX,info);wr16(ss,f+R_DX,info);}
        break;
    }
    case 0x59: {               /* last extended DOS error (reserved BX=0) */
        u16 detail,locus,error;
        if(rd16(ss,f+R_BX))goto unsupported;
        error=files_extended_error(&detail,&locus);
        wr16(ss,f+R_AX,error);wr16(ss,f+R_BX,detail);wr16(ss,f+R_CX,locus);
        break;
    }
    case 0x3E: {               /* close a mapped ordinary file, not a native fd */
        u16 error=files_close(rd16(ss,f+R_BX));
        wr16(ss,f+R_AX,error);if(error)fl|=1;
        break;
    }
    case 0x42: {               /* seek shared HFILE; signed CX:DX, result DX:AX */
        u32 position;
        i32 offset=(i32)(((u32)rd16(ss,f+R_CX)<<16)|rd16(ss,f+R_DX));
        u16 error=files_seek(rd16(ss,f+R_BX),offset,al,&position);
        if(error){wr16(ss,f+R_AX,error);fl|=1;}
        else{wr16(ss,f+R_AX,(u16)position);wr16(ss,f+R_DX,(u16)(position>>16));}
        break;
    }
    case 0x3F: case 0x40: {   /* actual bounded read/write on a mapped HFILE */
        u16 handle=rd16(ss,f+R_BX),n=rd16(ss,f+R_CX),done,error;
        if(ah==0x40 && (handle==1||handle==2)) {
            char buf[81];u16 k=n>80?80:n;
            fcopy_in(buf,rd16(ss,f+R_DS),rd16(ss,f+R_DX),k);
            buf[k]=0;wlog("w16: program output: %s\n",buf);
            wr16(ss,f+R_AX,n);break;
        }
        error=files_transfer(handle,rd16(ss,f+R_DS),rd16(ss,f+R_DX),n,ah==0x40,&done);
        wr16(ss,f+R_AX,error?error:done);if(error)fl|=1;
        break;
    }
#if W16_SELFLOAD
    case 0x1A:                  /* set disk transfer address, used by find first/next */
        files_set_dta(rd16(ss,f+R_DS),rd16(ss,f+R_DX));
        break;
    case 0x4E: case 0x4F: {     /* find first / next */
        u16 error=files_find(ah==0x4E,rd16(ss,f+R_DS),rd16(ss,f+R_DX),rd16(ss,f+R_CX));
        wr16(ss,f+R_AX,error);if(error)fl|=1;
        break;
    }
#endif
    default:
    unsupported:
        wlog("w16: unsupported INT 21h function AH=%02x AL=%02x at %04x:%04x; returning error 1\n", ah, al,
             rd16(ss, f + R_CS), rd16(ss, f + R_IP));
        if (opt_strict_dos) {
            w16_exit_code = 255;
            w16_exit16(255);
        }
        wr16(ss, f + R_AX, 1);
        fl |= 1;
        break;
    }
    /* AH=0Eh preserves carry but is not a failed DOS operation. */
    if((fl&1)&&ah!=0x0e)
        files_record_dos_error(rd16(ss,f+R_AX),
            ah==0x3b||ah==0x41||ah==0x43||ah==0x47||ah==0x56?2:1);
    wr16(ss, f + R_FL, fl);
}
