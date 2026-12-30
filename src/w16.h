/*
 * w16 - a small Wine-inspired Win16 compatibility layer for ELKS.
 *
 * Loads an unchanged Windows 3.x NE executable into real-mode segments owned by
 * this process, binds its KERNEL/USER/GDI imports to native implementations,
 * and runs it on the 8088 with Nano-X as the display.
 *
 * Builds two ways:
 *   ELKS target (ia16-elf-gcc, medium model): the real loader.
 *   W16_HOST (host gcc): NE parsing, loading and relocation only, against a
 *   simulated 1 MB real-mode memory, for host-side tests.
 */
#ifndef W16_H
#define W16_H

/* Assembly thunk boundaries remain stack-based even in register-call builds. */
#ifdef W16_HOST
#define W16_CDECL
#else
#define W16_CDECL __attribute__((cdecl))
#endif

#ifdef W16_HOST
#include <stdint.h>
typedef uint8_t        u8;     /* host build: the exact widths of the ia16 types, so 32-bit arithmetic */
typedef uint16_t       u16;    /* wraps as it does on the target (host unsigned long is 64 bits) */
typedef uint32_t       u32;
typedef int16_t        i16;
typedef int32_t        i32;
#else
typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned long  u32;
typedef short          i16;
typedef long           i32;
#endif

#define MAXSEG   254         /* NE entry bundles reserve segment 0xff for movable entries */
#define MAXMOD   8           /* imported module names */

/* ---------------------------------------------------------------- far memory */
#ifdef W16_HOST
/* Host tests: guest segments live in one array, so every access is checked against the allocation
 * whose base is the segment used; anything outside it (or in a freed block) aborts the test. */
extern u8 host_mem[0x110000];
#define LIN(s, o)   ((((u32)(u16)(s)) << 4) + (u16)(o))
u8 *host_ptr(u16 seg, u16 off, u16 n);
#define rd8(s, o)       (*host_ptr((u16)(s), (u16)(o), 1))
#define wr8(s, o, v)    (*host_ptr((u16)(s), (u16)(o), 1) = (u8)(v))
#define rd16(s, o)      ((u16)(rd8(s, o) | (rd8(s, (u16)((o) + 1)) << 8)))
#define wr16(s, o, v)   do { u16 _v = (v); wr8(s, o, _v); wr8(s, (u16)((o) + 1), _v >> 8); } while (0)
#else
#define FP(s, o)    ((void __far *)((((unsigned long)(u16)(s)) << 16) | (u16)(o)))
#define rd8(s, o)       (*(volatile u8 __far *)FP(s, o))
#define wr8(s, o, v)    (*(volatile u8 __far *)FP(s, o) = (u8)(v))
#define rd16(s, o)      (*(volatile u16 __far *)FP(s, o))
#define wr16(s, o, v)   (*(volatile u16 __far *)FP(s, o) = (u16)(v))
#endif
#define rd32(s, o)      ((u32)rd16(s, o) | ((u32)rd16(s, (u16)((o) + 2)) << 16))
#define wr32(s, o, v)   do { u32 _w = (v); wr16(s, o, (u16)_w); wr16(s, (u16)((o) + 2), (u16)(_w >> 16)); } while (0)

void fcopy_in(void *dst, u16 seg, u16 off, u16 n);         /* far -> near */
void fcopy_out(u16 seg, u16 off, const void *src, u16 n);  /* near -> far */
void fzero(u16 seg, u16 off, u16 n);
u16  fstrncpy_in(char *dst, u16 seg, u16 off, u16 max);    /* NUL-terminated copy, returns length */
void res_name(u16 off, u16 seg, char *name, u16 *id);     /* resource name or ordinal; name[34] */

/* one 2 KB scratch area shared by code that never runs at the same time: segment loading (ne.c),
 * WIN.INI (profile.c), pattern fills, the font query at start and the ready file (gdi.c, user.c), menu
 * templates (menu.c) */
#define W16_SCRATCH 2049
extern u8 w16_scratch[W16_SCRATCH];

/* segment allocation: whole paragraphs, owned by this process */
#ifndef W16_HOST
extern int w16_pm;
void w16_pm_init(void);
void w16_graphics_active(int active);
int w16_pm_seal(u16 seg);
int w16_pm_dos21(u16 stack);
#endif
int  seg_alloc(u16 paras, u16 *seg);
void seg_free(u16 seg);

/* DOS directory helpers: outputs need 124 bytes, except label needs 128. */
int files_directory(const char *input,char *out,int change);
int files_private_profile(const char *input,char *out,int write);
void files_directory_label(char *out);
const char *session_directory(void);
void session_shutdown(void);
int session_end_begin(void);
void session_end_cancel(void);
u16 files_getcwd(u16 drive,u16 seg,u16 off);
u16 files_chdir(u16 seg,u16 off);
u16 files_attributes(u16 seg,u16 off,u16 set,u16 *attr);
void files_reset_dos_error(void);
void files_record_dos_error(u16 error,u16 locus);
u16 files_extended_error(u16 *class_action,u16 *locus);
u16 files_device_info(u16 handle,u16 *info);
u16 files_close(u16 handle);
u16 files_transfer(u16 handle,u16 seg,u16 off,u16 count,int writing,u16 *done);
u16 files_seek(u16 handle,i32 offset,u16 whence,u32 *position);

int palette_valid(u16 h);
int palette_object(u16 h,i16 n,u16 seg,u16 off);
int palette_delete(u16 h);
void palette_shutdown(void);
int palette_entry(u16 h,u16 index,u8 *out);
u16 palette_nearest(u16 h,u32 rgb,const u32 *device,u16 count);

/* Optional native NE read-only bank. Generic pointers stay near; only
 * explicitly qualified objects and their readers use IA-16 far access. */
#if defined(W16_SHARED_RODATA) && !defined(W16_HOST)
#define W16_RO_FAR __far
#define W16_RO_STRING(s) ((const char __far[]){s})
#else
#define W16_RO_FAR
#define W16_RO_STRING(s) s
#endif

/* ---------------------------------------------------------------- logging */
extern int opt_verbose, opt_trace, opt_debugport;
void wlog(const char *fmt, ...);        /* stderr (and port 0xE9 with -e) */
void wlog_far(const char W16_RO_FAR *fmt, ...);
void vlog(const char *fmt, ...);       /* only with -v */
/* The ELKS image has two 64K text banks. Keep API call tracing and actual
 * errors in the compact build, but omit the per-operation verbose strings. */
#if defined(W16_SHARED_RODATA) && !defined(W16_HOST) && !defined(W16_LOG_IMPLEMENTATION)
/* Literal-only adapter: preserve near %s arguments and the existing formatter.
 * Reject oversized formats at compile time rather than truncating them. */
#define wlog(format, ...) ({ \
    static const char __far w16_format_[] = format; \
    (void)sizeof(char[(sizeof(w16_format_) <= 256) ? 1 : -1]); \
    wlog_far(w16_format_, ##__VA_ARGS__); \
})
#endif
#if defined(W16_COMPACT_LOG) && !defined(W16_LOG_IMPLEMENTATION)
#define vlog(...) ((void)0)
#endif
void e9puts(const char *s);             /* debug port only */
#if W16_NATIVE_OVL && !defined(W16_HOST)
void nativeovl_prepare(const char *path);
void nativeovl_finish(void);
#endif

/* ---------------------------------------------------------------- NE module */
struct ne_seg {
    u16 fileoff;        /* sector offset (<< align) */
    u16 file_size;      /* original segment length; locates the disk relocation table */
    u16 size;           /* initialized bytes resident in memory, excluding reserved space */
    u16 flags;
    u16 minalloc;       /* bytes to allocate (0 = 64K, rejected) */
    u16 sel;            /* real-mode segment once loaded */
    u16 paras;          /* allocated paragraphs */
};

struct ne_module {
    u32 discard_notify; /* registered far callback; no task-driven discard/compaction yet */
    const char *path;
    int  fd;
    u32  ne_off;        /* file offset of the NE header */
    u32  filesize;
    u32  nonres_off;
    u16  nonres_len;
    u8   library, loaded, initialized;
    u16  dynamic_refs;               /* LoadLibrary references to resident libraries */
    struct ne_module *dependencies[MAXMOD]; /* borrowed; caller owns their lifetime */
    /* header fields */
    u16  ent_off, ent_len, flags, autodata, heap, stack, ip, cs, sp, ss;
    u16  nseg, nmod, segtab_off, rsrc_off, resn_off, modref_off, impn_off;
    u16  nmov, align, nres, expver;
    u8   target_os, flags2;
    struct ne_seg *seg;         /* allocated for this image, zeroed for partial-load cleanup */
    char modname[MAXMOD][9];
    int  modid[MAXMOD];         /* index into the provided-module table, -1 if unknown */
    u8  *enttab;                /* copy of the entry table */
#if W16_COMPACT_EXPORTS
    u16 compact_export_count;   /* 0: original table; otherwise count + 1 */
#endif
    u8  *rsrc;                  /* copy of the resource table, or 0 */
    u16  rsrc_len;
    char name[9];               /* module name from the resident-name table */
    u16  thunkseg;              /* MakeProcInstance thunks (runtime) */
#if W16_STABLE_ENTRIES
    u16 entryseg, entrycount;   /* resident RM movable code entry stubs */
#endif
    /* runtime */
    u16  dgroup;                /* automatic data segment = hInstance */
    u16  dgroup_size;           /* bytes, including stack and local heap */
    u16  init_sp;
    u16  heap_start;
    u16  local_start, local_end;
    u16  psp, envseg;
    u16  nreloc, nimport, npatched;
    u32  total_bytes;           /* all memory allocated for the module */
};

/* error codes returned by the loader (also used as process exit status) */
enum {
    W16_OK = 0,
    W16_EIO = 10,       /* unreadable or truncated file */
    W16_EFORMAT,        /* not MZ/NE or inconsistent header */
    W16_EUNSUPP,        /* valid NE feature this layer does not implement */
    W16_EIMPORT,        /* imports a module or entry point this layer does not provide */
    W16_ENOMEM,         /* fmemalloc failed or segment over 64K */
    W16_ERELOC          /* relocation record out of range or malformed */
};

int  ne_open(struct ne_module *m, const char *path);   /* read and validate headers */
int  ne_reserve_library_heap(struct ne_module *m, u16 bytes); /* before any load */
int  ne_reserve_program_heap(struct ne_module *m, u16 bytes);
int  ne_open_library(struct ne_module *m, const char *path); /* single-data DLL, not initialized */
int  ne_bind_library(struct ne_module *m, u16 import_index, struct ne_module *dll);
int  ne_export(struct ne_module *m, const char *name, u16 ordinal, u16 *seg, u16 *off);
#if W16_STABLE_ENTRIES
int  ne_export_target(struct ne_module *m, const char *name, u16 ordinal, u16 *seg, u16 *off);
int  ne_stable_callback(struct ne_module *m,u16 seg,u16 off);
#endif
int  ne_check_imports(struct ne_module *m);            /* every import provided? */
int  ne_load(struct ne_module *m);                     /* allocate, read, relocate */
#ifndef W16_HOST
int ne_pm_seal(struct ne_module *m);
#endif
void ne_free(struct ne_module *m);
int  ne_entry(struct ne_module *m, u16 ord, u16 *seg, u16 *off);
const char *ne_errstr(int e);
int  ne_read(struct ne_module *m, u32 off, void *buf, u16 n);

/* resources: type is the RT_ number; name is a string (case-insensitive) or 0 to use id.
 * Names may also resolve through a Windows 3.0 NAMETABLE (type 15). Returns 0 and the file range. */
#define RT_CURSOR     1
#define RT_ICON       3
#define RT_MENU       4
#define RT_DIALOG     5
#define RT_STRING     6
#define RT_ACCELERATOR 9
#define RT_GROUP_CURSOR 12
#define RT_GROUP_ICON 14
#define RT_NAMETABLE  15
int  ne_res_find(struct ne_module *m, u16 type, const char *name, u16 id, u32 *off, u16 *len);
int  ne_load_string(struct ne_module *m, u16 id, char *out, u16 max);   /* STRINGTABLE; -1 if absent */
int  ne_res_find_t(struct ne_module *m, u16 type, const char *tname, const char *name, u16 id, u32 *off, u16 *len);
int ne_res_find_info(struct ne_module *,u16,const char *,const char *,u16,u32 *,u16 *,u16 *);
int ne_res_range(struct ne_module *,u16,u32 *,u16 *);

/* dialog templates (Windows 3.x DLGTEMPLATE) */
#if W16_RM_LARGE_WINDOWS
#define DLG_MAXITEMS 47 /* modeless forms up to the larger window budget */
#else
#define DLG_MAXITEMS 32
#endif
struct dlg_item {
    i16  x, y, cx, cy;
    u16  id;
    u32  style;
    u8   cls;                   /* 0x80 BUTTON, 0x81 EDIT, 0x82 STATIC, 0x83 LISTBOX, 0x84 SCROLLBAR, 0x85 COMBOBOX; 0 named */
    char clsname[16];
    char text[48];
};
struct dlg_tmpl {
    u32  style;
    i16  x, y, cx, cy;
    u8   nitems;
    char menu[16], clsname[16], caption[48], face[24];
    u16  pointsize;
    struct dlg_item item[];
};
struct dlg_tmpl *dlg_alloc(u16 count);
int dlg_header(const u8 *d, u16 len, struct dlg_tmpl *t, u16 *pos);
int dlg_next(const u8 *d, u16 len, u16 *pos, struct dlg_item *it);
struct dlg_tmpl *dlg_parse(const u8 *d, u16 len);  /* caller owns result; null on failure */

/* menu templates (Windows 3.x MENUITEMTEMPLATE) */
#define DESKTOP_HWND 1
#define MF_GRAYED     0x0001
#define MF_DISABLED   0x0002
#define MF_BITMAP     0x0004
#define MF_CHECKED    0x0008
#define MF_POPUP      0x0010
#define MF_END        0x0080  /* serialized resource end only */
#define MF_HILITE     0x0080  /* live menu item state */
#define MF_BYPOSITION 0x0400
#define MF_SEPARATOR  0x0800
#define MENU_MAXITEMS 128
struct menu_item {
    u16  flags, id;           /* command id, or loaded popup token (resource parser leaves 0) */
    u8   parent;                /* index of the popup item it belongs to, 0xFF on the menu bar */
    char text[28];
    u16 bitmap;                /* borrowed HBITMAP for MF_BITMAP; never a guest string pointer */
};
struct menu_tmpl { u8 n; struct menu_item it[MENU_MAXITEMS]; };
int menu_parse_into(const u8 *d,u16 len,struct menu_item *items,u16 capacity,u8 *count,u16 expver);
int  menu_parse(const u8 *d, u16 len, struct menu_tmpl *t,u16 expver);  /* 0 ok, -1 malformed or too many items */

/* ---------------------------------------------------------------- WIN.INI (profile.c, portable) */
const char *prof_path(void);                                 /* $W16INI, else win.ini in the current directory */
int  prof_keys(const char *path, const char *app, u16 seg, u16 off, u16 size);
int  prof_get(const char *path, const char *app, const char *key, char *out, int size);   /* length, or -1 if absent */
int  prof_put_private(const char *,const char *,const char *,const char *);
int  prof_put(const char *path, const char *app, const char *key, const char *val);       /* val 0 deletes; 0 ok */

/* ---------------------------------------------------------------- imports */
#define MOD_KERNEL 0
#define MOD_USER   1
#define MOD_GDI    2
#define MOD_PBRUSH 3       /* diagnostic-only table; no DLL loading implied */
#define MOD_SOUND  4       /* no play device: OpenSound reports zero voices */
#define MOD_SHELL  5       /* built-in application About dialog */
#define MOD_KEYBOARD 6      /* fixed Western ANSI / US OEM conversion */
#define MOD_W16SFX 7      /* optional explicit real-mode sound broker */
#if W16_SFX_BROKER
#define NMODS      8
void w16_sound_shutdown(void);
void w16_sound_trace_begin(void);
void w16_sound_trace_preload(void);
void w16_sound_trace_graphics(void);
void w16_sound_prepare(const char *path);
void w16_sound_trace_lookup(unsigned resolved);
void w16_sound_trace_report(void);
#else
#define NMODS 7
#define w16_sound_shutdown() ((void)0)
#define w16_sound_trace_begin() ((void)0)
#define w16_sound_trace_preload() ((void)0)
#define w16_sound_trace_graphics() ((void)0)
#define w16_sound_prepare(path) ((void)0)
#define w16_sound_trace_report() ((void)0)
#endif
extern const char *const w16_modnames[NMODS];

#define API_MISSING 0x08   /* diagnostic trap, disabled by default */
extern int opt_missing;

#define API_CONST  0x01     /* value import (selector constant), not callable */
#define API_RAW    0x02     /* raw entry point in thunk.S, not via the dispatcher */
#define API_CDECL  0x04     /* caller pops (wsprintf) */

typedef u32 (*api_fn)(u16 ss, u16 ap);   /* ap: offset of the last-pushed argument */
struct api {
    u8   mod;
    u16  ord;
    const char W16_RO_FAR *name;
    u8   argbytes;          /* Pascal: bytes the callee pops */
    u8   flags;
    api_fn fn;              /* or constant value for API_CONST */
    u16  value;
};
extern const struct api W16_RO_FAR api_table[];
const char *api_name(int idx);
extern const int api_count;
int  api_find_ord(int mod, u16 ord);
int  api_find_name(int mod, const char *name);
#if W16_LEAN && W16_NATIVE_OVL == 4 && !defined(W16_HOST)
/* Validated per-task import census and fixed internal cold API routes.
 * Never restrict a runtime API or permit an otherwise unsupported import. */
extern int nativeovl_map_active;
void nativeovl_map_begin(int detail, int companion);
void nativeovl_map_note(int idx);
void nativeovl_map_ready(void);
int nativeovl_api_call(u16 idx, u16 ss, u16 ap, u32 *result);
#endif
const char *api_known_name(int mod, u16 ord);     /* diagnostic names of unimplemented entries */
int  api_target(int idx, u16 *seg, u16 *off);     /* far address an import binds to */

int ic_handle(u16 h,int release);
u32 enum_palette_objects(u16 kind,u16 proc_off,u16 proc_seg,u32 data,
                         const u32 *colors,u16 count);

/* ---------------------------------------------------------------- runtime (ELKS) */
#ifndef W16_HOST
/* medium model: a function's address is a far pointer; these take it apart */
#define FOFF(f) ((u16)(u32)(f))
#define FSEG(f) ((u16)((u32)(f) >> 16))
#endif
u32 enum_system_font(u16,u16,u16,u16,u32,u16,u16,u16,u16);
extern struct ne_module *w16_mod, *w16_aux;
void local_heap_init(struct ne_module *);
void local_heap_shutdown(void);
u16 keyscan_us(u8);
u16 local_data_for(struct ne_module *,u16 handle);
u16 local_alloc_for(struct ne_module *,u16 bytes,u16 flags);
u16 local_resize_for(struct ne_module *,u16 handle,u16 bytes,u16 flags);
u16 local_free_for(struct ne_module *,u16 handle);
u16 local_size_for(struct ne_module *,u16 handle);
struct ne_module *task_instance_module(u16 instance);
u16 task_callback_instance(u16 code,u16 pc);
u16 task_current_handle(void);
extern u16 w16_app_ss, w16_app_sp, w16_ldr_sp;
extern u16 w16_ret_bx, w16_ret_cx, w16_ret_es;
u16  W16_CDECL w16_init16(const u16 *regs); /* far-call DLL initializer; traps unwind here */
u32  W16_CDECL w16_call16(u16 off, u16 seg, u16 ds, u16 nwords, const u16 *words);
void W16_CDECL w16_exit16(u16 code);                  /* terminate the app, unwind to w16_run() */
u16  W16_CDECL w16_get_cs(void);
void W16_CDECL w16_setvect(u16 vec, u16 off, u16 seg);
u32  W16_CDECL w16_getvect(u16 vec);
extern void W16_CDECL w16_stubs(void);
extern void W16_CDECL w16_int21(void);
extern void W16_CDECL w16_dos3call(void);
extern void W16_CDECL w16_debugstring(void);
extern void W16_CDECL w16_getcurpid(void), w16_getcurpid_index(void);
int  W16_CDECL w16_thunk_init(void);                  /* 0 ok, -1 another instance shares our text */

/* argument access inside API handlers */
#define AW(n)   rd16(ss, (u16)(ap + (n)))
#define AL(n)   rd32(ss, (u16)(ap + (n)))

/* subsystem entry points */
int  user_init(void);
void user_shutdown(void);
int  gdi_init(void);
void gdi_shutdown(void);
void dos_init(void);
extern u16 w16_exit_code;
int  w16_dump_frame(const char *tag);       /* frame buffer dump with -d */
extern char opt_dump[40];
extern int  opt_ready;

/* global.c: single-segment task-owned global memory */
int resource_view(u16 h,u16 *seg,u16 *len);
u16 global_alloc(u32 bytes,u16 flags);
u16 global_free(u16 h);
u16 global_realloc(u16 h,u32 bytes,u16 flags);
int global_image(u16 h,int set);
int global_shared_image(u16 h,int take);
u16 image_copy(u16 h);
u16 image_destroy(u16 h);
u8 *image_snapshot(u16 h,u16 *len);
u16 image_from_dib(u16 h,const u8 *data,u16 len);
int global_pointer(u16 h,u32 *ptr);
u32 global_unlock(u16 h);
u32 global_size(u16 h);
void global_shutdown(void);
int global_clipboard_take(u16 h);
void global_clipboard_release(u16 h);
int clipboard_copy_text(u16 hwnd,u16 seg,u16 off,u16 len);
void clipboard_notify_text(void);
u16 clipboard_lock_text(u16 *seg,u16 *capacity);
void clipboard_owner_destroying(u16 hwnd);
void clipboard_window_gone(u16 hwnd);
void clipboard_shutdown(void);
int clipboard_owns_gdi(u16 h);
int gdi_clipboard(u16 h,u16 format,int release);
int bitmap_clipboard(u16 h,int release);
void files_shutdown(void);
u16 files_unlink(u16 seg,u16 off);
u16 files_rename(u16 oldseg,u16 oldoff,u16 newseg,u16 newoff);

#endif
