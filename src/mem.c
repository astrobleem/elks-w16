/*
 * mem.c - segments, far copies and logging, for ELKS and for the host test build.
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#ifndef W16_HOST
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <linuxmt/devnum.h>
#include <linuxmt/mem.h>
#endif
#define W16_LOG_IMPLEMENTATION
#include "w16.h"

int opt_verbose, opt_trace, opt_debugport;
#ifndef W16_HOST
/* Native libc's three 1K buffers are unnecessary for W16's direct logs
 * and event I/O. Retain the standard descriptors and stream modes. */
static unsigned char w16_inbuf[1], w16_outbuf[64], w16_errbuf[64];
#define W16_STD_STREAM(storage, number, flags) { \
 .bufpos=(storage), .bufread=(storage), .bufwrite=(storage), \
 .bufstart=(storage), .bufend=(storage)+sizeof(storage), \
 .fd=(number), .mode=(flags)|__MODE_IOTRAN, .unbuf={0}, .next=0 }
FILE stdin[1]={W16_STD_STREAM(w16_inbuf,0,_IOFBF|__MODE_READ)};
FILE stdout[1]={W16_STD_STREAM(w16_outbuf,1,_IOFBF|__MODE_WRITE)};
FILE stderr[1]={W16_STD_STREAM(w16_errbuf,2,_IONBF|__MODE_WRITE)};
#undef W16_STD_STREAM
int w16_pm;
static int quiet_graphics_console;
void w16_pm_init(void)
{
    extern int W16_CDECL w16_is_pm(void);
    w16_pm = w16_is_pm();
}
void w16_graphics_active(int active)
{
    struct stat st;
    quiet_graphics_console = 0;
    if (!active)
        return;
    /* ELKS's virtual console queue stops draining while Nano-X holds the
     * graphics lock. Writing diagnostics there can block the client that
     * must exit to release that lock. Files and explicit serial ports are
     * not subject to this console lock. Preserve PM's existing tty rule. */
    if (w16_pm && isatty(2)) {
        quiet_graphics_console = 1;
    } else if (fstat(2, &st) == 0 && S_ISCHR(st.st_mode) &&
               MAJOR(st.st_rdev) == TTY_MAJOR &&
               (st.st_rdev <= DEV_TTY4 || MINOR(st.st_rdev) == 254)) {
        quiet_graphics_console = 1;
    }
}
/* Private prototype ioctl numbers; kernel header defines the same ABI. */
static int pm_ioctl(unsigned cmd, void *arg)
{
    int rc, fd = open("/dev/kmem", O_RDONLY);
    if (fd < 0) return -1;
    rc = ioctl(fd, cmd, arg);
    close(fd);
    return rc;
}
int w16_pm_seal(u16 seg) { return pm_ioctl(0x5700, &seg); }
int w16_pm_dos21(u16 stack)
{
    u16 route[3];
    route[0] = stack;
    route[1] = FOFF(w16_int21);
    route[2] = FSEG(w16_int21);
    return pm_ioctl(0x5701, route);
}

#else
#define quiet_graphics_console 0
#endif
u8 w16_scratch[W16_SCRATCH];

#ifdef W16_HOST
/* ---------------------------------------------------------------- host: simulated memory */
u8 host_mem[0x110000];
#if W16_SELFLOAD
int w16_seg_odd;
#endif
static u16 host_next = 0x1000;          /* first simulated paragraph handed out */
int host_fail_after = -1;               /* tests: make the Nth allocation fail */
int host_live;                          /* allocations not yet freed */

struct halloc { u16 seg; u32 bytes; u8 live; };
static struct halloc allocs[512];
static int nallocs;

static void violation(const char *what, u16 seg, u16 off, u16 n)
{
    fprintf(stderr, "HOST BOUNDS VIOLATION: %s at %04x:%04x (+%u)\n", what, seg, off, n);
    abort();
}

static int seg_alloc_once(u16 paras, u16 *seg)
{
#if W16_SELFLOAD
    if (w16_seg_odd && !(host_next & 1))
        host_next++;
#endif
    if (host_fail_after == 0)
        return -1;
    if (host_fail_after > 0)
        host_fail_after--;
#if W16_SELFLOAD
    /* demand-loading tests outgrow the bump range: reuse freed blocks only then */
    if ((u32)host_next + paras + 1 > 0xA000) {
        int i;
        for (i = 0; i < nallocs; i++)
            if (!allocs[i].live && allocs[i].bytes >= (u32)paras << 4) {
                *seg = allocs[i].seg;
                memset(host_mem + ((u32)*seg << 4), 0xCC, allocs[i].bytes);
                allocs[i].live = 1;
                host_live++;
                return 0;
            }
    }
#endif
    if ((u32)host_next + paras + 1 > 0xA000 || nallocs == (int)(sizeof(allocs) / sizeof(allocs[0])))
        return -1;
    *seg = host_next;
    memset(host_mem + ((u32)host_next << 4), 0xCC, (u32)paras << 4);   /* poison: loader must clear */
    allocs[nallocs].seg = host_next;
    allocs[nallocs].bytes = (u32)paras << 4;
    allocs[nallocs].live = 1;
    nallocs++;
    host_next += paras + 1;                 /* one guard paragraph between blocks */
    host_live++;
    return 0;
}

void seg_free(u16 seg)
{
    int i;
    for (i = nallocs - 1; i >= 0 && allocs[i].seg != seg; i--)
        ;
    if (i < 0 || !allocs[i].live)
        violation(i < 0 ? "free of a segment that was never allocated" : "double free", seg, 0, 0);
    allocs[i].live = 0;
    memset(host_mem + ((u32)seg << 4), 0xDD, allocs[i].bytes);
    host_live--;
}

/* every guest access goes through here: it must lie inside the live allocation based at seg */
u8 *host_ptr(u16 seg, u16 off, u16 n)
{
    int i;
    for (i = nallocs - 1; i >= 0 && allocs[i].seg != seg; i--)
        ;
    if (i < 0)
        violation("access through a segment that is not an allocation", seg, off, n);
    if (!allocs[i].live)
        violation("access to a freed segment", seg, off, n);
    if ((u32)off + n > allocs[i].bytes)
        violation("access outside its allocation", seg, off, n);
    return &host_mem[LIN(seg, off)];
}

void fcopy_in(void *dst, u16 seg, u16 off, u16 n) { u16 i; for (i = 0; i < n; i++) ((u8 *)dst)[i] = rd8(seg, (u16)(off + i)); }
void fcopy_out(u16 seg, u16 off, const void *src, u16 n) { u16 i; for (i = 0; i < n; i++) wr8(seg, (u16)(off + i), ((const u8 *)src)[i]); }
void fzero(u16 seg, u16 off, u16 n) { u16 i; for (i = 0; i < n; i++) wr8(seg, (u16)(off + i), 0); }
void e9puts(const char *s) { (void)s; }
#else
/* ---------------------------------------------------------------- ELKS */
#include <malloc.h>
void W16_CDECL w16_farcpy(u16 dseg, u16 doff, u16 sseg, u16 soff, u16 n);
void W16_CDECL w16_farset(u16 seg, u16 off, u16 val, u16 n);
u16  W16_CDECL w16_get_ds(void);
void W16_CDECL w16_outb(u16 port, u16 val);

#if W16_SELFLOAD
/* Word 1.1a can stall or leave its window blank when some of its data blocks
 * start at an even paragraph. Not every block needs an odd address, and the
 * exact rule is unknown, so all of them get one. Sizes are rounded to even so
 * a run of blocks keeps its parity; a block that would still start even is
 * taken one paragraph later. */
#define NSHIFTED 48
int w16_seg_odd;
static u16 shifted[NSHIFTED];

static int seg_alloc_once(u16 paras, u16 *seg)
{
    u16 i;
    if (!w16_seg_odd)
        return _fmemalloc(paras, seg) ? -1 : 0;
    if (_fmemalloc(paras = (paras + 1) & ~1, seg))
        return -1;
    if (*seg & 1)
        return 0;
    _fmemfree(*seg);
    for (i = 0; i < NSHIFTED && shifted[i]; i++)
        ;
    if (i == NSHIFTED || _fmemalloc(paras + 1, seg))
        return -1;
    if (!(*seg & 1))
        shifted[i] = ++*seg;
    return 0;
}

void seg_free(u16 seg)
{
    u16 i;
    for (i = 0; i < NSHIFTED; i++)
        if (shifted[i] == seg && seg) {
            shifted[i] = 0;
            seg--;
            break;
        }
    _fmemfree(seg);
}
#else
static int seg_alloc_once(u16 paras, u16 *seg)
{
    return _fmemalloc(paras, seg) ? -1 : 0;
}

void seg_free(u16 seg)
{
    _fmemfree(seg);
}
#endif

void fcopy_in(void *dst, u16 seg, u16 off, u16 n) { if (n) w16_farcpy(w16_get_ds(), (u16)(unsigned)dst, seg, off, n); }
void fcopy_out(u16 seg, u16 off, const void *src, u16 n) { if (n) w16_farcpy(seg, off, w16_get_ds(), (u16)(unsigned)src, n); }
void fzero(u16 seg, u16 off, u16 n) { if (n) w16_farset(seg, off, 0, n); }

void e9puts(const char *s)
{
    while (*s)
        w16_outb(0xE9, (u8)*s++);
}
#endif

#if W16_SELFLOAD
/* For a block that can move to seg: returns 0 with *lower set if there is room below it. */
int seg_alloc_below(u16 paras, u16 seg, u16 *lower)
{
    if (seg_alloc_once(paras, lower))
        return -1;
    if (*lower < seg)
        return 0;
    seg_free(*lower);
    return -1;
}
#endif

int seg_alloc(u16 paras, u16 *seg)
{
#if W16_SELFLOAD
    while (seg_alloc_once(paras, seg))
        if (a0_discard() && !global_compact())
            return -1;
    return 0;
#else
    return seg_alloc_once(paras, seg);
#endif
}

u16 fstrncpy_in(char *dst, u16 seg, u16 off, u16 max)
{
    u16 i = 0;
    if (!max)
        return 0;
    while (i + 1 < max) {
        char c = (char)rd8(seg, (u16)(off + i));
        if (!c)
            break;
        dst[i++] = c;
    }
    dst[i] = 0;
    return i;
}

/* resource name from the program: MAKEINTRESOURCE (segment 0) or a string, "#n" meaning ordinal n.
 * name must hold 34 bytes; on return either name[0] is set or *id is the ordinal. */
void res_name(u16 off, u16 seg, char *name, u16 *id)
{
    *id = 0;
    name[0] = 0;
    if (!seg) {
        *id = off;
        return;
    }
    fstrncpy_in(name, seg, off, 33);
    if (name[0] == '#') {
        *id = (u16)atoi(name + 1);
        name[0] = 0;
    }
}

static char logbuf[256];

#ifndef W16_HOST
extern int opt_metrics;
extern u32 w16_t0;
u32 now_ms(void);
#endif

static void emit(void)
{
#ifndef W16_HOST
    if (opt_metrics) {                  /* -m: every log line carries its time since w16 started */
        char t[12];
        sprintf(t, "+%lu ", (unsigned long)(now_ms() - w16_t0));
        if (!quiet_graphics_console) write(2, t, strlen(t));
        if (opt_debugport)
            e9puts(t);
    }
#endif
    if (!quiet_graphics_console) write(2, logbuf, strlen(logbuf));
#ifdef W16_TRACE_SYNC
    sync(); /* diagnostic build: retain the last API line on an owned guest disk */
#endif
    if (opt_debugport)
        e9puts(logbuf);
}

void wlog(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(logbuf, sizeof(logbuf), fmt, ap);
    va_end(ap);
    emit();
}

#if defined(W16_SHARED_RODATA) && !defined(W16_HOST)
void wlog_far(const char __far *fmt, ...)
{
    char nearfmt[256];
    unsigned i;
    va_list ap;
    /* Every caller is bounded by the literal adapter's compile-time check. */
    for (i = 0; i < sizeof(nearfmt); i++) {
        nearfmt[i] = fmt[i];
        if (!nearfmt[i]) break;
    }
    if (i == sizeof(nearfmt)) abort();
    va_start(ap, fmt);
    vsnprintf(logbuf, sizeof(logbuf), nearfmt, ap);
    va_end(ap);
    emit();
}
#endif

void vlog(const char *fmt, ...)
{
    va_list ap;
    if (!opt_verbose)
        return;
    va_start(ap, fmt);
    vsnprintf(logbuf, sizeof(logbuf), fmt, ap);
    va_end(ap);
    emit();
}

#ifndef W16_HOST
#include <sys/ioctl.h>
#include <fcntl.h>
/* Only conventional memory can hold our real-mode far segments. Do not count
 * the ELKS XMS buffer cache or promise that free bytes are contiguous. */
u32 k_GetFreeSpace(u16 ss,u16 ap)
{
    struct mem_usage mu; int fd,rc;
    (void)ss;(void)ap;
    fd=open("/dev/kmem",O_RDONLY);
    if(fd<0) return 0;
    rc=ioctl(fd,MEM_GETUSAGE,&mu);close(fd);
    if(rc<0)return 0;
    vlog("w16: GetFreeSpace: %u KiB conventional memory free\n",mu.main_free);
    return (u32)mu.main_free<<10;
}
#endif
