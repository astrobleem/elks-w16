/*
 * ne.c - Win16 New Executable (NE) parsing, loading and relocation.
 *
 * Portable C: the same code runs on ELKS (real-mode segments from fmemalloc)
 * and on the host test harness (simulated 1 MB memory). Every rejection names
 * the feature that is not supported instead of guessing.
 */
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include "w16.h"
#ifdef W16_HOST
#include <stdio.h>
int w16_host_api_usage;
#endif

/* NE header offsets */
#define NE_ENTOFF   0x04
#define NE_ENTLEN   0x06
#define NE_FLAGS    0x0C
#define NE_AUTODATA 0x0E
#define NE_HEAP     0x10
#define NE_STACK    0x12
#define NE_IP       0x14
#define NE_CS       0x16
#define NE_SP       0x18
#define NE_SS       0x1A
#define NE_NSEG     0x1C
#define NE_NMOD     0x1E
#define NE_SEGTAB   0x22
#define NE_RSRCTAB  0x24
#define NE_RESNTAB  0x26
#define NE_MODREF   0x28
#define NE_IMPNAMES 0x2A
#define NE_NMOV     0x30
#define NE_ALIGN    0x32
#define NE_NRES     0x34
#define NE_OS       0x36
#define NE_FLAGS2   0x37
#define NE_EXPVER   0x3E

/* program flags */
#define NEF_SINGLEDATA  0x0001
#define NEF_MULTIDATA   0x0002
#define NEF_PROTMODE    0x0008
#define NEF_I286        0x0020
#define NEF_I386        0x0040
#define NEF_I87         0x0080
#define NEF_SELFLOAD    0x0800
#define NEF_LINKERR     0x2000
#define NEF_LIBRARY     0x8000

/* segment flags */
#define NES_DATA        0x0001
#define NES_ITERATED    0x0008
#define NES_MOVEABLE    0x0010
#define NES_RELOC       0x0100

/* relocation source types and target flags */
#define RS_LOBYTE   0
#define RS_SEGMENT  2
#define RS_FARADDR  3
#define RS_OFFSET   5
#define RT_INTERNAL 0
#define RT_IMPORDINAL 1
#define RT_IMPNAME  2
#define RT_OSFIXUP  3
#define RF_ADDITIVE 4

static u16 g16(const u8 *p) { return (u16)(p[0] | (p[1] << 8)); }
static const struct ne_module *rmod;    /* owner of the cached relocation block (each_reloc) */
static int res_validate(struct ne_module *m);
static u32 g32(const u8 *p) { return (u32)g16(p) | ((u32)g16(p + 2) << 16); }

const char *ne_errstr(int e)
{
    switch (e) {
    case W16_OK:      return "ok";
    case W16_EIO:     return "unreadable or truncated file";
    case W16_EFORMAT: return "not a valid NE executable";
    case W16_EUNSUPP: return "unsupported executable feature";
    case W16_EIMPORT: return "unsupported imports";
    case W16_ENOMEM:  return "out of memory";
    case W16_ERELOC:  return "bad relocation";
    }
    return "error";
}

static int rd_at(struct ne_module *m, u32 off, void *buf, u16 n, const char *what)
{
    if (off > m->filesize || (u32)n > m->filesize - off) {
        wlog("w16: %s: %s at file offset %lu (+%u) lies beyond the end of the file (%lu bytes)\n",
             m->path, what, (unsigned long)off, n, (unsigned long)m->filesize);
        return W16_EIO;
    }
    if (lseek(m->fd, (long)off, SEEK_SET) != (long)off || read(m->fd, buf, n) != (int)n) {
        wlog("w16: %s: read error in %s\n", m->path, what);
        return W16_EIO;
    }
    return 0;
}

/* NE iteration records: repeat count, unit length, followed by a literal unit.
 * File bytes locate relocations; expanded bytes determine initialized bounds. */
static int iterated_data(struct ne_module *m,struct ne_seg *sp,int load)
{
    u32 base=(u32)sp->fileoff<<m->align,out=0,limit=load?sp->size:0xfffful;
    u16 pos=0;
    u8 hdr[4],*buf=w16_scratch;
    int e;
    while(pos<sp->file_size){
        u16 count,unit;
        u32 total;
        if(sp->file_size-pos<4)goto bad;
        if((e=rd_at(m,base+pos,hdr,4,"iterated record")))return e;
        pos+=4;count=g16(hdr);unit=g16(hdr+2);total=(u32)count*unit;
        if(!count||!unit||unit>sp->file_size-pos||total>limit-out)goto bad;
        if(load){
            if(unit<=1024u){
                u16 copies=1024u/unit,built=1,k,left=count,offset=(u16)out;
                if(copies>count)copies=count;
                if((e=rd_at(m,base+pos,buf,unit,"iterated data")))return e;
                while(built<copies){
                    k=copies-built;if(k>built)k=built;
                    memcpy(buf+built*unit,buf,k*unit);built+=k;
                }
                while(left){k=left>copies?copies:left;
                    fcopy_out(sp->sel,offset,buf,k*unit);offset+=k*unit;left-=k;}
            }else{
                u16 at=0,k,r;
                while(at<unit){k=unit-at>1024u?1024u:unit-at;
                    if((e=rd_at(m,base+pos+at,buf,k,"iterated data")))return e;
                    for(r=0;r<count;r++)fcopy_out(sp->sel,(u16)(out+(u32)r*unit+at),buf,k);
                    at+=k;
                }
            }
        }
        pos+=unit;out+=total;
    }
    if(!pos||!out||(load&&out!=sp->size))goto bad;
    if(!load)sp->size=(u16)out;
    return 0;
bad:
    wlog("w16: %s: invalid iterated segment data\n",m->path);
    return W16_EFORMAT;
}

/* read a Pascal string from the NE header area; returns length or -1 */
static int rd_pstr(struct ne_module *m, u32 off, char *out, int max, const char *what)
{
    u8 len;
    if (rd_at(m, off, &len, 1, what))
        return -1;
    if (len > max) {
        wlog("w16: %s: %s of %u characters (limit %d)\n", m->path, what, len, max);
        return -1;
    }
    if (len && rd_at(m, off + 1, out, len, what))
        return -1;
    out[len] = 0;
    return len;
}

static int modindex(const char *name)
{
    int i;
    for (i = 0; i < NMODS; i++)
        if ((i != MOD_PBRUSH || opt_missing) && !strcmp(name, w16_modnames[i]))
            return i;
    return -1;
}

#if W16_SELFLOAD
/* Self-loading "A0" images (Word for Windows 1.x). Segment 1 holds the
 * application's own real-mode loader, which writes into KERNEL's private
 * global-heap arena. It is never run. Its segments are stored verbatim; only
 * the relocation tables differ from NE, and they are read here directly.
 *   segment 1: "A0", WORD table  (offset of the code relocation table)
 *              +20h WORD         (table offset inside the data segment)
 *   table: WORD ?, WORD special segment, WORD first segment, WORD special
 *          entry, then {WORD entry, WORD ?} for each segment from "first".
 *   entry & 3fffh: offset from the table of {WORD n, n * {WORD target, WORD src}} */
static int a0_open(struct ne_module *m)
{
    struct ne_seg *s1 = &m->seg[0], *d = &m->seg[m->autodata - 1];
    u32 base = (u32)s1->fileoff << m->align;
    u8 h[0x22];
    int e;
    if (!s1->fileoff || s1->size < 0x40 || (s1->flags & (NES_DATA | NES_ITERATED)) || (d->flags & NES_ITERATED))
        return W16_EUNSUPP;
    if ((e = rd_at(m, base, h, sizeof(h), "self-loader header")))
        return e;
    m->a0_code = g16(h + 2);
    m->a0_data = g16(h + 0x20);
    if (h[0] != 'A' || h[1] != '0' || m->a0_code < 0x40 || m->a0_code >= s1->size - 8 ||
        m->a0_data >= d->size - 8 || d->minalloc < m->a0_data) {
        wlog("w16: %s: unknown self-loading format\n", m->path);
        return W16_EUNSUPP;
    }
    m->a0_dsize = d->size;              /* the table occupies the tail of the file data */
    d->size = d->file_size = m->a0_data;
    vlog("w16: %s: self-loading A0 image, tables at 1:%04x and data:%04x\n", m->path, m->a0_code, m->a0_data);
    return 0;
}
#endif

static int ne_open_image(struct ne_module *m, const char *path, int library)
{
    u8 h[64];
    u16 i, lfarlc;
    long size;
    int e;

    memset(m, 0, sizeof(*m));
    rmod = 0;
    m->path = path;
    m->library = library;
    m->fd = open(path, O_RDONLY);
    if (m->fd < 0) {
        wlog("w16: cannot open %s\n", path);
        return W16_EIO;
    }
    size = lseek(m->fd, 0L, SEEK_END);
    if (size < 0) {
        wlog("w16: %s: cannot determine file size\n", path);
        return W16_EIO;
    }
    m->filesize = (u32)size;
    if (m->filesize < 64) {
        wlog("w16: %s: %lu bytes is too small for an MZ header\n", path, (unsigned long)m->filesize);
        return W16_EFORMAT;
    }
    if ((e = rd_at(m, 0, h, 64, "MZ header")))
        return e;
    if (h[0] != 'M' || h[1] != 'Z') {
        wlog("w16: %s: not an MZ executable (starts %02x %02x)\n", path, h[0], h[1]);
        return W16_EFORMAT;
    }
    lfarlc = g16(h + 0x18);
    m->ne_off = g32(h + 0x3C);
    if (lfarlc < 0x40) {
        wlog("w16: %s: plain DOS program (no new-executable header)\n", path);
        return W16_EFORMAT;
    }
    if (m->ne_off < 0x40 || m->ne_off > m->filesize - 64) {
        wlog("w16: %s: new-executable header offset %lu is outside the file\n", path, (unsigned long)m->ne_off);
        return W16_EFORMAT;
    }
    if ((e = rd_at(m, m->ne_off, h, 64, "NE header")))
        return e;
    if (h[0] == 'P' && h[1] == 'E') {
        wlog("w16: %s: 32-bit PE executable; only 16-bit NE (Windows 3.x) is supported\n", path);
        return W16_EUNSUPP;
    }
    if (h[0] == 'L' && (h[1] == 'E' || h[1] == 'X')) {
        wlog("w16: %s: %c%c executable (VxD/OS2 2.x); only 16-bit NE is supported\n", path, h[0], h[1]);
        return W16_EUNSUPP;
    }
    if (h[0] != 'N' || h[1] != 'E') {
        wlog("w16: %s: no NE signature at offset %lu\n", path, (unsigned long)m->ne_off);
        return W16_EFORMAT;
    }
    m->nonres_off = g32(h + 0x2c); m->nonres_len = g16(h + 0x20);
    m->ent_off = g16(h + NE_ENTOFF);  m->ent_len = g16(h + NE_ENTLEN);
    m->flags = g16(h + NE_FLAGS);     m->autodata = g16(h + NE_AUTODATA);
    m->heap = g16(h + NE_HEAP);       m->stack = g16(h + NE_STACK);
    m->ip = g16(h + NE_IP);           m->cs = g16(h + NE_CS);
    m->sp = g16(h + NE_SP);           m->ss = g16(h + NE_SS);
    m->nseg = g16(h + NE_NSEG);       m->nmod = g16(h + NE_NMOD);
    m->segtab_off = g16(h + NE_SEGTAB); m->rsrc_off = g16(h + NE_RSRCTAB);
    m->resn_off = g16(h + NE_RESNTAB);  m->modref_off = g16(h + NE_MODREF);
    m->impn_off = g16(h + NE_IMPNAMES); m->nmov = g16(h + NE_NMOV);
    m->align = g16(h + NE_ALIGN);     m->nres = g16(h + NE_NRES);
    m->target_os = h[NE_OS];          m->flags2 = h[NE_FLAGS2];
    m->expver = g16(h + NE_EXPVER);

    vlog("w16: %s: NE linker %u.%u, target OS %u, flags %04x, expected Windows %u.%02u\n", path,
          h[2], h[3], m->target_os, m->flags, m->expver >> 8, m->expver & 0xFF);

    /* what kind of NE is this? */
    if (m->target_os == 1) {
        wlog("w16: %s: OS/2 1.x executable, not Windows (ELKS can exec some OS/2 programs itself)\n", path);
        return W16_EUNSUPP;
    }
    if (m->target_os != 0 && m->target_os != 2) {
        wlog("w16: %s: target OS %u is not Windows\n", path, m->target_os);
        return W16_EUNSUPP;
    }
    if (!library && (m->flags & NEF_LIBRARY)) {
        wlog("w16: %s: is a library (DLL), not an application\n", path);
        return W16_EUNSUPP;
    }
    if (library && !(m->flags & NEF_LIBRARY))
        return W16_EUNSUPP;
    if (m->flags & NEF_LINKERR) {
        wlog("w16: %s: the linker marked this image as containing errors\n", path);
        return W16_EFORMAT;
    }
#if W16_SELFLOAD
    if ((m->flags & NEF_SELFLOAD) && !library && m->nseg && m->autodata && m->autodata <= m->nseg)
        m->a0 = 1;                      /* format verified below, once the segment table is read */
    else
#endif
    if (m->flags & NEF_SELFLOAD) {
        wlog("w16: %s: self-loading application (custom segment loader) is not supported\n", path);
        return W16_EUNSUPP;
    }
    if (m->flags & NEF_PROTMODE) {
        wlog("w16: %s: marked protected-mode only; an 8088 runs real mode\n", path);
        return W16_EUNSUPP;
    }
    if (m->flags & (NEF_I286 | NEF_I386)) {
        wlog("w16: %s: linker flags say it needs an 80%s86 CPU; refusing on an 8088 target\n", path,
             (m->flags & NEF_I386) ? "3" : "2");
        return W16_EUNSUPP;
    }
    if ((m->flags & 3) != (library ? NEF_SINGLEDATA : NEF_MULTIDATA)) {
        wlog("w16: %s: data model %s; applications use one automatic data segment per instance\n", path,
             (m->flags & 3) == 0 ? "NOAUTODATA" : (m->flags & 3) == 1 ? "SINGLEDATA (library style)" : "invalid");
        return W16_EUNSUPP;
    }
    if (m->nseg == 0 || m->nseg > MAXSEG) {
        wlog("w16: %s: %u segments (this layer handles 1..%d)\n", path, m->nseg, MAXSEG);
        return m->nseg ? W16_EUNSUPP : W16_EFORMAT;
    }
    if (!m->autodata || m->autodata > m->nseg || !m->cs || m->cs > m->nseg || (!library && !m->ss) || m->ss > m->nseg) {
        wlog("w16: %s: segment numbers out of range (autodata %u, CS %u, SS %u, %u segments)\n", path,
             m->autodata, m->cs, m->ss, m->nseg);
        return W16_EFORMAT;
    }
    if ((!library && m->ss != m->autodata) || (library && (m->ss || m->sp || m->stack))) {
        wlog("w16: %s: stack segment %u is not the automatic data segment %u\n", path, m->ss, m->autodata);
        return W16_EUNSUPP;
    }
    if (m->nmod > MAXMOD) {
        wlog("w16: %s: imports from %u modules (limit %d)\n", path, m->nmod, MAXMOD);
        return W16_EUNSUPP;
    }
    if (m->align == 0)
        m->align = 9;
    if (m->align > 15) {
        wlog("w16: %s: sector alignment shift %u is invalid\n", path, m->align);
        return W16_EFORMAT;
    }

    /* Allocate only the descriptors this image uses, not MAXSEG entries in DGROUP. */
    m->seg = calloc(m->nseg, sizeof(*m->seg));
    if (!m->seg)
        return W16_ENOMEM;
    /* segment table */
    for (i = 0; i < m->nseg; i++) {
        u8 s[8];
        struct ne_seg *sp = &m->seg[i];
        if ((e = rd_at(m, m->ne_off + m->segtab_off + 8u * i, s, 8, "segment table")))
            return e;
        sp->fileoff = g16(s); sp->file_size = g16(s + 2); sp->size = sp->file_size;
        sp->flags = g16(s + 4); sp->minalloc = g16(s + 6);
        if ((sp->fileoff && sp->file_size == 0) || sp->minalloc == 0) {
            wlog("w16: %s: segment %u is 64 KB; not supported by this layer\n", path, i + 1);
            return W16_EUNSUPP;
        }
        if (sp->fileoff) {
            u32 start = (u32)sp->fileoff << m->align;
            if (start > m->filesize || sp->file_size > m->filesize - start) {
                wlog("w16: %s: segment %u data (%u bytes at %lu) runs past the end of the file\n", path, i + 1,
                     sp->file_size, (unsigned long)start);
                return W16_EIO;
            }
        } else if (sp->flags & NES_RELOC) {
            wlog("w16: %s: segment %u has relocations but no data\n", path, i + 1);
            return W16_EFORMAT;
        }
        if (sp->flags & NES_ITERATED) {
            if (!sp->fileoff || !sp->file_size) return W16_EFORMAT;
            if ((e=iterated_data(m,sp,0))) return e;
        }
#if W16_SELFLOAD
        if (m->a0 && i + 1 == m->autodata)
            ;                           /* its tail is load-time tables */
        else
#endif
        if (sp->size > sp->minalloc)
            sp->minalloc = sp->size;
        if ((i + 1 == m->cs) && (sp->flags & NES_DATA)) {
            wlog("w16: %s: entry segment %u is a data segment\n", path, i + 1);
            return W16_EFORMAT;
        }
    }
#if W16_SELFLOAD
    if (m->a0 && (e = a0_open(m)))
        return e;
#endif
    if (!(m->seg[m->autodata - 1].flags & NES_DATA)) {
        wlog("w16: %s: automatic data segment %u is a code segment\n", path, m->autodata);
        return W16_EFORMAT;
    }
    /* entry point: inside the code that is actually loaded for its segment */
    if (!m->seg[m->cs - 1].fileoff || (u32)m->ip >= m->seg[m->cs - 1].size) {
        wlog("w16: %s: entry point %u:%04x is outside the %u bytes of code in segment %u\n", path, m->cs, m->ip,
             m->seg[m->cs - 1].fileoff ? m->seg[m->cs - 1].size : 0, m->cs);
        return W16_EFORMAT;
    }
    /* automatic data segment: static data, then the stack, then the local heap. Sized in 32 bits and
     * checked before anything is narrowed to 16 bits or allocated. */
    {
        u32 data = m->seg[m->autodata - 1].minalloc;            /* already max(size, minalloc) */
        u32 hs = (data + m->stack + 1) & ~(u32)1;
        u32 total = hs + m->heap, sp;
        if (total > 0xFFF0ul) {
            wlog("w16: %s: automatic data segment would be %lu bytes (data %lu + stack %u + heap %u), over 64 KB\n",
                 path, (unsigned long)total, (unsigned long)data, m->stack, m->heap);
            return W16_ENOMEM;
        }
        /* the startup code builds an 18-byte register frame below SP, so SP must leave room for it
         * above the static data, be even, and lie inside the segment */
        sp = m->sp ? m->sp : (data + m->stack) & ~(u32)1;
        if (!library && ((sp & 1) || sp < data + 18 || sp > total)) {
            wlog("w16: %s: initial SP %04lx is invalid: it must be even, at least 18 bytes above the %lu bytes "
                 "of static data, and inside the %lu-byte data segment\n", path, (unsigned long)sp,
                 (unsigned long)data, (unsigned long)total);
            return W16_EFORMAT;
        }
        m->heap_start = (u16)hs;
        m->dgroup_size = (u16)total;
        m->init_sp = library ? 0 : (u16)sp;
    }

    /* imported module names */
    for (i = 0; i < m->nmod; i++) {
        u8 w[2];
        int k;
        if ((e = rd_at(m, m->ne_off + m->modref_off + 2u * i, w, 2, "module reference table")))
            return e;
        if (rd_pstr(m, m->ne_off + m->impn_off + g16(w), m->modname[i], 8, "imported module name") < 0)
            return W16_EFORMAT;
        for (k = 0; m->modname[i][k]; k++)
            if (m->modname[i][k] >= 'a' && m->modname[i][k] <= 'z')
                m->modname[i][k] -= 32;
        m->modid[i] = modindex(m->modname[i]);
    }

    /* entry table */
    if (m->ent_len > 4096) {
        wlog("w16: %s: entry table of %u bytes (limit 4096)\n", path, m->ent_len);
        return W16_EUNSUPP;
    }
    m->enttab = malloc(m->ent_len + 1);
    if (!m->enttab)
        return W16_ENOMEM;
    if (m->ent_len && (e = rd_at(m, m->ne_off + m->ent_off, m->enttab, m->ent_len, "entry table")))
        return e;
    m->enttab[m->ent_len] = 0;

    /* resource table: from its offset up to the resident-name table that follows it */
    if (m->rsrc_off != m->resn_off) {
        if (m->resn_off < m->rsrc_off || m->resn_off - m->rsrc_off > 4096) {
            wlog("w16: %s: resource table of %d bytes is invalid or too large\n", path, (int)m->resn_off - (int)m->rsrc_off);
            return W16_EUNSUPP;
        }
        m->rsrc_len = m->resn_off - m->rsrc_off;
        m->rsrc = malloc(m->rsrc_len);
        if (!m->rsrc)
            return W16_ENOMEM;
        if ((e = rd_at(m, m->ne_off + m->rsrc_off, m->rsrc, m->rsrc_len, "resource table")))
            return e;
        if (res_validate(m)) {
            wlog("w16: %s: the resource table or its NAMETABLE is malformed\n", path);
            return W16_EFORMAT;
        }
    }

    /* module name (first resident name) */
    if (rd_pstr(m, m->ne_off + m->resn_off, m->name, 8, "module name") < 0)
        strcpy(m->name, "?");

    if (m->rsrc_off != m->resn_off)
        vlog("w16: %s: resource table of %u bytes; resources are read from the file on demand\n", path, m->rsrc_len);
    vlog("w16: %s: module %s, %u segments, entry %u:%04x, autodata %u (heap %u, stack %u), imports from %u modules\n",
          path, m->name, m->nseg, m->cs, m->ip, m->autodata, m->heap, m->stack, m->nmod);
    return W16_OK;
}

int ne_open(struct ne_module *m, const char *path)
{
    return ne_open_image(m,path,0);
}

/* A real-mode DGROUP cannot be moved after selector fixups. Reserve
 * optional capacity before loading and retain the NE-declared minimum. */
static int reserve_local_heap(struct ne_module *m,u16 bytes,int library)
{
    u32 total=(u32)m->heap_start+bytes;
    int i;
    if(!!m->library!=library || !m->seg || m->loaded || bytes<m->heap || total>0xfff0UL)
        return W16_EUNSUPP;
    for(i=0;i<m->nseg;i++) if(m->seg[i].paras) return W16_EUNSUPP;
    m->dgroup_size=(u16)((total+1)&~1UL);
    return 0;
}

int ne_reserve_library_heap(struct ne_module *m,u16 bytes)
{
    return reserve_local_heap(m,bytes,1);
}

int ne_reserve_program_heap(struct ne_module *m,u16 bytes)
{
    return reserve_local_heap(m,bytes,0);
}

int ne_open_library(struct ne_module *m, const char *path)
{
    return ne_open_image(m,path,1);
}

#if W16_COMPACT_EXPORTS
/* Internal entries are needed until relocation and exported prologue patching
 * finish. After that the only entry consumers are DLL binding and public
 * GetProcAddress, both of which require the exported bit. Snapshot those
 * entries rather than rereading a potentially changed executable on demand.
 * Retain the original if malformed, allocation fails, or not actually smaller. */
#define COMPACT_EXPORT_BYTES 5u
static int collect_exports(struct ne_module *m,u8 *out,u16 *count)
{
    u16 p=0,used=0;
    u32 ord=1;
    while((u32)p+2<=m->ent_len){
        u8 cnt=m->enttab[p],type=m->enttab[p+1];
        u16 stride=type==0?0:type==0xff?6:3,k;
        u32 end=(u32)p+2+(u32)cnt*stride;
        p+=2;
        if(!cnt){*count=used;return 1;}
        if(end>m->ent_len||ord+cnt>0x10000UL)return 0;
        for(k=0;stride&&k<cnt;k++){
            const u8 *entry=m->enttab+p+k*stride;
            u16 o,n;
            if(!(entry[0]&1))continue;
            n=(u16)(ord+k);
            o=g16(entry+(type==0xff?4:1));
            if(out){
                u8 *q=out+used*COMPACT_EXPORT_BYTES;
                q[0]=(u8)n;q[1]=(u8)(n>>8);
                q[2]=type==0xff?entry[3]:type;
                q[3]=(u8)o;q[4]=(u8)(o>>8);
            }
            ++used;
        }
        ord+=cnt;p=(u16)end;
    }
    return 0;
}
static void compact_exports(struct ne_module *m)
{
    u16 count,again;u8 *out=0;
    if(m->compact_export_count||!m->enttab||!collect_exports(m,0,&count)||
       (u32)count*COMPACT_EXPORT_BYTES>=m->ent_len+1u)return;
    if(count){
        out=malloc(count*COMPACT_EXPORT_BYTES);
        if(!out)return;
        if(!collect_exports(m,out,&again)||again!=count){free(out);return;}
    }
    free(m->enttab);m->enttab=out;m->compact_export_count=count+1;
}
static int compact_entry(struct ne_module *m,u16 ord,u16 *seg,u16 *off)
{
    u16 i,n,s;
    for(i=0;i+1<m->compact_export_count;i++){
        const u8 *q=m->enttab+i*COMPACT_EXPORT_BYTES;
        n=g16(q);if(n>ord)break;
        if(n==ord){
            s=q[2];if(s<1||s>m->nseg)return -1;
            *seg=s;*off=g16(q+3);return 0;
        }
    }
    return -1;
}
#endif

/* find an entry point by ordinal; returns 0 if found */
int ne_entry(struct ne_module *m, u16 ord, u16 *seg, u16 *off)
{
    u16 p = 0, n = 1;
#if W16_COMPACT_EXPORTS
    if(m->compact_export_count)return compact_entry(m,ord,seg,off);
#endif
    while (p + 2 <= m->ent_len) {
        u8 cnt = m->enttab[p], type = m->enttab[p + 1];
        u16 size = type == 0 ? 0 : type == 0xFF ? 6 : 3;
        p += 2;
        if (cnt == 0)
            break;
        if (ord < n + cnt) {
            u16 q = p + (ord - n) * size;
            if (type == 0 || q + size > m->ent_len)
                return -1;
            if (type == 0xFF) { *seg = m->enttab[q + 3]; *off = g16(m->enttab + q + 4); }
            else { *seg = type; *off = g16(m->enttab + q + 1); }
            return (*seg >= 1 && *seg <= m->nseg) ? 0 : -1;
        }
        n += cnt;
        p += cnt * size;
    }
    return -1;
}

#if W16_STABLE_ENTRIES
/*
 * The real-mode guest owns a single segment of stable far JMP entry stubs.
 * Keep all image segments resident; this does not implement discard or move.
 * A tail jump retains the caller's original far return and all registers.
 * The immutable logical entry table supplies the ordinal-to-slot mapping.
 */
#define STABLE_ENTRY_BYTES 5u
enum { SE_COUNT, SE_WRITE, SE_ORDINAL, SE_SLOT };
static int stable_entries(struct ne_module *m,int mode,u16 key,u16 *seg,u16 *off,u16 *slot)
{
    u16 p=0,used=0;
    u32 ord=1;
    if(!m->ent_len){*slot=0;return 0;}
    while(p<m->ent_len){
        u8 cnt=m->enttab[p++],type;
        u16 stride,i;
        u32 end;
        if(!cnt){*slot=used;return 0;}
        if(p>=m->ent_len)return -1;
        type=m->enttab[p++];
        stride=type==0?0:type==0xff?6:3;
        end=(u32)p+(u32)cnt*stride;
        if(end>m->ent_len||ord+cnt>0x10000UL)return -1;
        if(type==0xff)for(i=0;i<cnt;i++){
            const u8 *q=m->enttab+p+6*i;
            u16 s=q[3],o=g16(q+4),at;
            struct ne_seg *sp;
            if(!s||s>m->nseg)return -1;
            sp=&m->seg[s-1];
            if(sp->flags&NES_DATA)continue; /* data addresses remain real */
            if(!(sp->flags&NES_MOVEABLE)||!sp->fileoff||o>=sp->size||
               q[1]!=0xcd||q[2]!=0x3f)return -1;
            if((mode==SE_ORDINAL&&ord+i==key)||(mode==SE_SLOT&&used==key)){
                *seg=s;*off=o;*slot=used;return 1;
            }
            if(mode==SE_WRITE&&key&&key!=s){++used;continue;}
            if(mode==SE_WRITE){
                if(used>=m->entrycount)return -1;
                at=used*STABLE_ENTRY_BYTES;
#if W16_SELFLOAD
                if(m->a0&&!sp->paras){
                    /* absent: near call to the trap jump, then the segment number */
                    wr8(m->entryseg,at,0xe8);
                    wr16(m->entryseg,at+1,m->entrycount*STABLE_ENTRY_BYTES-(at+3));
                    wr16(m->entryseg,at+3,s);
                    ++used;
                    continue;
                }
#endif
                if(!sp->paras)return -1;
                wr8(m->entryseg,at,0xea);
                wr16(m->entryseg,at+1,o);
                wr16(m->entryseg,at+3,sp->sel);
            }
            ++used;
        }
        ord+=cnt;p=(u16)end;
    }
    return -1;
}

static int stable_allocate(struct ne_module *m)
{
    u16 count,s,o,paras;
#ifndef W16_HOST
    if(w16_pm)return 0; /* no additional executable selectors in PM */
#endif
    if(stable_entries(m,SE_COUNT,0,&s,&o,&count)<0)return W16_ERELOC;
    if(!count)return 0;
    paras=(u16)(((u32)count*STABLE_ENTRY_BYTES+15)>>4);
#if W16_SELFLOAD
    if(m->a0)paras=(u16)(((u32)(count+1)*STABLE_ENTRY_BYTES+15)>>4);    /* and the trap jump */
#endif
    if(seg_alloc(paras,&m->entryseg))return W16_ENOMEM;
    m->entrycount=count;
    fzero(m->entryseg,0,paras<<4);
#if W16_SELFLOAD
    if(m->a0){                          /* the trap jump follows the last stub */
        wr8(m->entryseg,count*STABLE_ENTRY_BYTES,0xea);
#ifndef W16_HOST
        wr16(m->entryseg,count*STABLE_ENTRY_BYTES+1,FOFF(w16_segfault));
        wr16(m->entryseg,count*STABLE_ENTRY_BYTES+3,FSEG(w16_segfault));
#endif
    }
#endif
    m->total_bytes+=(u32)paras<<4;
    return stable_entries(m,SE_WRITE,0,&s,&o,&count)<0||count!=m->entrycount?W16_ERELOC:0;
}

/* Returns a real data/fixed address or the corresponding stable code stub.
 * ne_entry itself remains logical so exported prologue patching is unchanged. */
static int entry_target(struct ne_module *m,u16 ord,u16 *seg,u16 *off)
{
    u16 s,o,slot;
    int found;
    if(!ord||ne_entry(m,ord,&s,&o))return -1;
    if(m->entryseg){
        found=stable_entries(m,SE_ORDINAL,ord,&s,&o,&slot);
        if(found<0)return -1;
        if(found){*seg=m->entryseg;*off=slot*STABLE_ENTRY_BYTES;return 0;}
        /* stable_entries does not alter s/o on a miss. */
    }
    *seg=m->seg[s-1].sel;*off=o;return 0;
}

/* Reject interior/padding addresses and altered jump targets. Accept only
 * an exact generated entry of this loaded module, to its own resident code. */
int ne_stable_callback(struct ne_module *m,u16 seg,u16 off)
{
    u16 s,o,slot;
    return m&&m->loaded&&m->entryseg&&seg==m->entryseg&&
           !(off%STABLE_ENTRY_BYTES)&&off/STABLE_ENTRY_BYTES<m->entrycount&&
           stable_entries(m,SE_SLOT,off/STABLE_ENTRY_BYTES,&s,&o,&slot)==1&&
#if W16_SELFLOAD
           ((m->a0&&!m->seg[s-1].paras&&rd8(seg,off)==0xe8&&rd16(seg,off+3)==s)||
            (m->seg[s-1].paras&&rd8(seg,off)==0xea&&rd16(seg,off+1)==o&&
             rd16(seg,off+3)==m->seg[s-1].sel));
#else
           m->seg[s-1].paras&&rd8(seg,off)==0xea&&rd16(seg,off+1)==o&&
           rd16(seg,off+3)==m->seg[s-1].sel;
#endif
}
#endif

/* Read export names within their own table, never into adjacent NE records.
 * Ordinal zero is a module name/description, not an exported entry point. */
static int export_name(struct ne_module *m,u32 pos,u32 size,const char *name,u16 *ordinal)
{
    u8 data[255], b[2], len;
    u32 end;
    int found=0;
    if(pos>m->filesize || size>m->filesize-pos) return -1;
    end=pos+size;
    while(pos<end) {
        u16 i;
        int equal=1;
        if(rd_at(m,pos++,&len,1,"export name length")) return -1;
        if(!len) return found;
        if((u32)len+2>end-pos) return -1;
        if(rd_at(m,pos,data,len,"export name") ||
           rd_at(m,pos+len,b,2,"export ordinal")) return -1;
        for(i=0;i<len;i++) {
            u8 c=data[i], d=(u8)name[i];
            if(!d) { equal=0; break; }
            if(c>='a'&&c<='z') c-=32;
            if(d>='a'&&d<='z') d-=32;
            if(c!=d) { equal=0; break; }
        }
        if(equal && !name[len] && g16(b)) {
            if(found && *ordinal!=g16(b)) return -1;
            *ordinal=g16(b); found=1;
        }
        pos+=(u32)len+2;
    }
    return -1; /* missing table terminator */
}

#if W16_STABLE_ENTRIES
static int export_ordinal(struct ne_module *m,const char *name,u16 *ordinal)
{
    int found;
    if(m->modref_off<m->resn_off)return -1;
    found=export_name(m,m->ne_off+m->resn_off,m->modref_off-m->resn_off,name,ordinal);
    if(found<0)return -1;
    if(!found&&m->nonres_len)found=export_name(m,m->nonres_off,m->nonres_len,name,ordinal);
    return found==1?0:-1;
}
#endif

int ne_export(struct ne_module *m,const char *name,u16 ordinal,u16 *seg,u16 *off)
{
    u16 p=0,first=1,s,o;
#if W16_STABLE_ENTRIES
    if(name&&export_ordinal(m,name,&ordinal))return -1;
#else
    if(name) {
        int found;
        if(m->modref_off<m->resn_off) return -1;
        found=export_name(m,m->ne_off+m->resn_off,m->modref_off-m->resn_off,name,&ordinal);
        if(found<0) return -1;
        if(!found && m->nonres_len)
            found=export_name(m,m->nonres_off,m->nonres_len,name,&ordinal);
        if(found!=1) return -1;
    }
#endif
    if(!ordinal || ne_entry(m,ordinal,&s,&o) ||
       (m->seg[s-1].flags&NES_DATA) || !m->seg[s-1].fileoff || o>=m->seg[s-1].size)
        return -1;
#if W16_COMPACT_EXPORTS
    /* The compact snapshot includes only originally exported entries. */
    if(m->compact_export_count){*seg=s;*off=o;return 0;}
#endif
    /* Internal entry references may address unexported functions. Imports may not. */
    while(p+2<=m->ent_len) {
        u8 count=m->enttab[p],type=m->enttab[p+1];
        u16 stride=type==0?0:type==255?6:3;
        u32 next;
        p+=2;
        if(!count) return -1;
        next=(u32)p+(u32)count*stride;
        if(next>m->ent_len) return -1;
        if(ordinal>=first && ordinal<(u32)first+count) {
            if(!type || !(m->enttab[p+(ordinal-first)*stride]&1)) return -1;
            *seg=s; *off=o; return 0;
        }
        first+=count; p=(u16)next;
    }
    return -1;
}

#if W16_STABLE_ENTRIES
int ne_export_target(struct ne_module *m,const char *name,u16 ordinal,u16 *seg,u16 *off)
{
    u16 s,o;
    if(!m->loaded||(name&&export_ordinal(m,name,&ordinal))||ne_export(m,0,ordinal,&s,&o))return -1;
    return entry_target(m,ordinal,seg,off);
}
#endif

/* Binding is explicit: never search the current directory or silently select a
 * DLL from its filename. The caller must initialize it before running imports.
 * Dependencies are borrowed and must outlive the importing image. */
int ne_bind_library(struct ne_module *m,u16 index,struct ne_module *dll)
{
    if(index>=m->nmod || !dll || dll==m || !dll->library || !dll->loaded || m->loaded)
        return W16_EIMPORT;
    m->dependencies[index]=dll;
    return 0;
}

/* ------------------------------------------------------------------ relocation records */
struct reloc { u8 st, fl; u16 src, t1, t2; };

typedef int (*reloc_cb)(struct ne_module *m, int segi, struct reloc *r, void *ctx);

/* Relocation records are read 128 at a time, and the last block read is kept, so the load pass
 * reuses what the check pass read (file reads are slow on an 8088: about 0.1 s each here). */
#define RBLOCK 128
/* Segment loading uses the first 1024 bytes; the other half is idle
 * during the synchronous NE check/load phases. Never retain its cache
 * into guest dispatch, which uses the complete scratch area. */
typedef char reloc_cache_fits[(W16_SCRATCH >= 1024 + 8 * RBLOCK) ? 1 : -1];
#define rbuf (w16_scratch + 1024)
static u32 rpos;
static u16 rcnt;

#if W16_SELFLOAD
static int a0_relocs(struct ne_module *m, int segi, reloc_cb cb, void *ctx)
{
    struct ne_seg *sp = &m->seg[segi], *ts;
    u16 tab, lim, p, q, n, i, k, segno = (u16)(segi + 1);
    u32 base;
    u8 h[6], *buf = rbuf;
    int e;
    if (!(sp->flags & NES_RELOC))
        return 0;
    if (segno == m->autodata) { ts = sp; tab = m->a0_data; lim = m->a0_dsize; }
    else { ts = &m->seg[0]; tab = m->a0_code; lim = ts->size; }
    base = (u32)ts->fileoff << m->align;
    if ((e = rd_at(m, base + tab, h, 6, "relocation table")))
        return e;
    if (segno == g16(h + 2))
        q = 6;
    else {
        if (segno < g16(h + 4))
            return W16_ERELOC;
        q = 10 + 4 * (segno - g16(h + 4));
    }
    if ((u32)tab + q + 2 > lim || (e = rd_at(m, base + tab + q, h, 2, "relocation index")))
        return W16_ERELOC;
    p = tab + (g16(h) & 0x3fff);
    if ((u32)p + 2 > lim || (e = rd_at(m, base + p, h, 2, "relocation count")))
        return W16_ERELOC;
    n = g16(h);
    p += 2;
    if (n > (lim - p) / 4)
        return W16_ERELOC;
    rmod = 0;
    for (i = 0; i < n; i += k) {
        k = n - i > 2 * RBLOCK ? 2 * RBLOCK : n - i;
        if ((e = rd_at(m, base + p + 4u * i, buf, 4 * k, "relocation records")))
            return e;
        for (q = 0; q < k; q++) {
            static const u8 kind[8] = { RS_SEGMENT, RS_OFFSET, RS_SEGMENT, RS_FARADDR, RS_SEGMENT, 0xff, 0xff, 0xff };
            u16 c = g16(buf + 4 * q);
            struct reloc r;
            r.src = g16(buf + 4 * q + 2);
            r.st = kind[(c >> 12) & 7];
            if (r.st == 0xff)
                return W16_ERELOC;
            r.fl = ((c >> 12) & 7) == 4 ? RF_ADDITIVE : 0;
            if (c & 0x8000) { r.fl |= RT_IMPORDINAL; r.t1 = ((c >> 9) & 7) + 1; r.t2 = c & 0x1ff; }
            else if (c & 0x3000) { r.t1 = 0xff; r.t2 = c & 0xfff; }
            else { r.t1 = c & 0xff; r.t2 = 0; }
            if ((e = cb(m, segi, &r, ctx)))
                return e;
        }
    }
    return 0;
}
#endif

static int each_reloc(struct ne_module *m, int segi, reloc_cb cb, void *ctx)
{
    struct ne_seg *sp = &m->seg[segi];
    u8 *buf = rbuf, cnt[2];
    u32 pos;
    u16 n, i, k;
    int e;

#if W16_SELFLOAD
    if (m->a0 && segi)                  /* segment 1 itself carries standard records */
        return a0_relocs(m, segi, cb, ctx);
#endif
    if (!(sp->flags & NES_RELOC))
        return 0;
    pos = ((u32)sp->fileoff << m->align) + sp->file_size;
    if ((e = rd_at(m, pos, cnt, 2, "relocation count")))
        return e;
    n = g16(cnt);
    pos += 2;
    for (i = 0; i < n; i += k) {
        k = n - i > RBLOCK ? RBLOCK : n - i;
        if (rmod != m || rpos != pos + 8ul * i || rcnt < k) {
            rmod = 0;
            if ((e = rd_at(m, pos + 8ul * i, buf, 8 * k, "relocation records")))
                return e;
            rmod = m;
            rpos = pos + 8ul * i;
            rcnt = k;
        }
        {
            u16 j;
            for (j = 0; j < k; j++) {
                struct reloc r;
                u8 *q = buf + 8 * j;
                r.st = q[0]; r.fl = q[1]; r.src = g16(q + 2); r.t1 = g16(q + 4); r.t2 = g16(q + 6);
                if ((e = cb(m, segi, &r, ctx)))
                    return e;
            }
        }
    }
    return 0;
}

/* resolve an import record to an api_table index (or <0) */
static int resolve_import(struct ne_module *m, struct reloc *r, char *desc, int dlen)
{
    int mi = r->t1 - 1, idx;
    char nm[33];
    if (mi < 0 || mi >= m->nmod) {
        strcpy(desc, "import module index out of range");
        return -2;
    }
    if ((r->fl & 3) == RT_IMPORDINAL) {
        idx = m->modid[mi] >= 0 ? api_find_ord(m->modid[mi], r->t2) : -1;
        if (idx < 0) {
            const char *known = m->modid[mi] >= 0 ? api_known_name(m->modid[mi], r->t2) : 0;
            if (strlen(m->modname[mi]) + 30 < (unsigned)dlen) {
                strcpy(desc, m->modname[mi]); strcat(desc, ".");
                {   char num[8]; int v = r->t2, j = 7; num[j] = 0;
                    do { num[--j] = '0' + v % 10; v /= 10; } while (v && j);
                    strcat(desc, num + j); }
                if (known && strlen(desc) + strlen(known) + 4 < (unsigned)dlen) {
                    strcat(desc, " ("); strcat(desc, known); strcat(desc, ")");
                }
            }
        }
        return idx;
    }
    if (rd_pstr(m, m->ne_off + m->impn_off + r->t2, nm, 32, "imported entry name") < 0) {
        strcpy(desc, "unreadable imported name");
        return -2;
    }
    idx = m->modid[mi] >= 0 ? api_find_name(m->modid[mi], nm) : -1;
    if (idx < 0 && strlen(m->modname[mi]) + strlen(nm) + 2 < (unsigned)dlen) {
        strcpy(desc, m->modname[mi]); strcat(desc, "."); strcat(desc, nm);
    }
    return idx;
}

/* Resolve only explicitly bound DLLs; return 0 when the normal API resolver
 * should be used, 1 on a library target, and -1 for a missing/invalid export. */
static int library_target(struct ne_module *m,struct reloc *r,u16 *seg,u16 *off)
{
    struct ne_module *dll;
    u16 s,o;
    char name[33];
    if(r->t1<1 || r->t1>m->nmod || !(dll=m->dependencies[r->t1-1])) return 0;
    if(!dll->loaded) return -1;
#if W16_STABLE_ENTRIES
    if((r->fl&3)==RT_IMPORDINAL) {
        if(ne_export_target(dll,0,r->t2,&s,&o))return -1;
    } else {
        if(rd_pstr(m,m->ne_off+m->impn_off+r->t2,name,32,"imported entry name")<0||
           ne_export_target(dll,name,0,&s,&o))return -1;
    }
    *seg=s;*off=o;
    return dll->entryseg&&s==dll->entryseg?2:1; /* stable entry for interior-addend checking */
#else
    if((r->fl&3)==RT_IMPORDINAL) {
        if(ne_export(dll,0,r->t2,&s,&o)) return -1;
    } else {
        if(rd_pstr(m,m->ne_off+m->impn_off+r->t2,name,32,"imported entry name")<0 ||
           ne_export(dll,name,0,&s,&o)) return -1;
    }
    *seg=dll->seg[s-1].sel; *off=o;
    return 1;
#endif
}

/* pass 1: every relocation is of a supported kind and every import is provided */
struct chk { int missing, bad, nimp; char seen[16][64]; };

static int chk_one(struct ne_module *m, int segi, struct reloc *r, void *ctx)
{
    struct chk *c = ctx;
    char desc[64];
    int t = r->fl & 3, idx, k;

    desc[0] = 0;
    if (r->st != RS_LOBYTE && r->st != RS_SEGMENT && r->st != RS_FARADDR && r->st != RS_OFFSET) {
        wlog("w16: %s: segment %d: relocation source type %u (32-bit/48-bit fixup) not supported\n",
             m->path, segi + 1, r->st);
        c->bad++;
        return 0;
    }
    if (t == RT_OSFIXUP) {
        wlog("w16: %s: segment %d: OS fixup type %u (8087 emulation patching) not supported\n",
             m->path, segi + 1, r->t1);
        c->bad++;
        return 0;
    }
    if (t == RT_INTERNAL) {
        u16 s, o;
        if (r->t1 == 0xFF ? ne_entry(m, r->t2, &s, &o) : (r->t1 < 1 || r->t1 > m->nseg)) {
            wlog("w16: %s: segment %d: internal reference to %s %u is invalid\n", m->path, segi + 1,
                 r->t1 == 0xFF ? "entry" : "segment", r->t1 == 0xFF ? r->t2 : r->t1);
            c->bad++;
        }
        return 0;
    }
    c->nimp++;
    {
        u16 seg,off;
        int bound=library_target(m,r,&seg,&off);
        if(bound>0) return 0;
        if(bound<0) {
            wlog("w16: %s: invalid or missing bound-library export in segment %u\n",m->path,segi+1);
            c->bad++; return 0;
        }
    }
    idx = resolve_import(m, r, desc, sizeof(desc));
    if (idx >= 0) {
#ifdef W16_HOST
        /* For development-only compact runtime builds. This is the actual
         * validated table entry, including resolved named aliases. */
        if(w16_host_api_usage)
            printf("api %u %u\n",(unsigned)api_table[idx].mod,(unsigned)api_table[idx].ord);
#endif
        if ((api_table[idx].flags & API_CONST) && r->st == RS_FARADDR) {
            wlog("w16: %s: constant import %s used as a far address\n", m->path, api_name(idx));
            c->bad++;
        }
        return 0;
    }
    if (idx == -2) {
        wlog("w16: %s: segment %d: %s\n", m->path, segi + 1, desc);
        c->bad++;
        return 0;
    }
    for (k = 0; k < c->missing && k < 16; k++)
        if (!strcmp(c->seen[k], desc))
            return 0;
    if (c->missing < 16)
        strcpy(c->seen[c->missing], desc);
    c->missing++;
    return 0;
}

int ne_check_imports(struct ne_module *m)
{
    struct chk c;
    int i, e;

    rmod = 0;
    memset(&c, 0, sizeof(c));
    for (i = 0; i < m->nmod; i++)
        if (m->modid[i] < 0 && !m->dependencies[i])
            wlog("w16: %s: imports module %s, which this layer does not provide (no matching built-in module)\n",
                 m->path, m->modname[i]);
    for (i = 0; i < m->nseg; i++)
        if ((e = each_reloc(m, i, chk_one, &c)))
            return e;
    for (i = 0; i < c.missing && i < 16; i++)
        wlog("w16: %s: unsupported import %s\n", m->path, c.seen[i]);
    if (c.missing > 16)
        wlog("w16: %s: ... and %d more unsupported imports\n", m->path, c.missing - 16);
    m->nimport = c.nimp;
    if (c.bad)
        return c.bad && !c.missing ? W16_ERELOC : W16_EIMPORT;
    if (c.missing)
        return W16_EIMPORT;
    for (i = 0; i < m->nmod; i++)
        if (m->modid[i] < 0 && !m->dependencies[i])
            return W16_EIMPORT;
    vlog("w16: %s: all %u import references resolve to provided entry points\n", m->path, c.nimp);
    return W16_OK;
}

/* pass 2: apply */
static int apply_one(struct ne_module *m, int segi, struct reloc *r, void *ctx)
{
    struct ne_seg *sp = &m->seg[segi];
    u16 sel = sp->sel, tseg = 0, toff = 0, src = r->src, width, guard = 0;
    int t = r->fl & 3, isconst = 0;
    char desc[64];
#if W16_STABLE_ENTRIES
    int stable=0;
#endif

    (void)ctx;
    if (t == RT_INTERNAL) {
        if (r->t1 == 0xFF) {
#if W16_STABLE_ENTRIES
            if(entry_target(m,r->t2,&tseg,&toff))return W16_ERELOC;
            stable=m->entryseg&&tseg==m->entryseg;
#else
            u16 s, o;
            if (ne_entry(m, r->t2, &s, &o))
                return W16_ERELOC;
            tseg = m->seg[s - 1].sel; toff = o;
#endif
        } else {
            if (r->t1 < 1 || r->t1 > m->nseg)
                return W16_ERELOC;
            tseg = m->seg[r->t1 - 1].sel; toff = r->t2;
        }
    } else if (t == RT_IMPORDINAL || t == RT_IMPNAME) {
        int idx, bound=library_target(m,r,&tseg,&toff);
        if(bound<0) return W16_EIMPORT;
#if W16_STABLE_ENTRIES
        if(bound==2)stable=1;
#endif
        if(bound>0) goto resolved_import;
        idx = resolve_import(m, r, desc, sizeof(desc));
        if (idx < 0)
            return W16_EIMPORT;
        if (api_table[idx].flags & API_CONST) {
            isconst = 1; tseg = toff = api_table[idx].value;
            if (r->st == RS_FARADDR)
                return W16_ERELOC;
        } else if (api_target(idx, &tseg, &toff))
            return W16_EIMPORT;
    } else
        return W16_EUNSUPP;
resolved_import:
    (void)isconst;

    width = r->st == RS_LOBYTE ? 1 : r->st == RS_FARADDR ? 4 : 2;
#if W16_STABLE_ENTRIES
    /* An interior address into a five-byte entry stub is not the original
     * code address. The measured split segment/offset fixups use zero addends. */
    if(stable&&(r->st==RS_LOBYTE||((r->fl&RF_ADDITIVE)&&
       ((u32)src+width>sp->size||rd16(sel,src)||(width==4&&rd16(sel,src+2)))))){
        wlog("w16: unsupported movable-entry relocation addend or low byte\n");
        return W16_ERELOC;
    }
#endif
    if (r->fl & RF_ADDITIVE) {
        if ((u32)src + width > sp->size) {
            wlog("w16: %s: segment %d: additive fixup at %04x outside the segment data (%u bytes)\n",
                 m->path, segi + 1, src, sp->size);
            return W16_ERELOC;
        }
        switch (r->st) {
        case RS_LOBYTE:  wr8(sel, src, rd8(sel, src) + (toff & 0xFF)); break;
        case RS_SEGMENT: wr16(sel, src, rd16(sel, src) + tseg); break;
        case RS_OFFSET:  wr16(sel, src, rd16(sel, src) + toff); break;
        case RS_FARADDR: wr16(sel, src, rd16(sel, src) + toff); wr16(sel, src + 2, tseg); break;
        }
        m->nreloc++;
        return 0;
    }
    for (;;) {
        u16 next;
        if ((u32)src + width > sp->size || (width == 1 && (u32)src + 2 > sp->size)) {
            wlog("w16: %s: segment %d: fixup chain reaches %04x, outside the segment data (%u bytes)\n",
                 m->path, segi + 1, src, sp->size);
            return W16_ERELOC;
        }
        if (++guard > 8192) {
            wlog("w16: %s: segment %d: fixup chain does not terminate\n", m->path, segi + 1);
            return W16_ERELOC;
        }
        next = rd16(sel, src);
        if (next == src) {
            wlog("w16: %s: segment %d: fixup chain at %04x loops back to itself\n", m->path, segi + 1, src);
            return W16_ERELOC;
        }
        switch (r->st) {
        case RS_LOBYTE:  wr8(sel, src, toff & 0xFF); next = 0xFFFF; break;
        case RS_SEGMENT: wr16(sel, src, tseg); break;
        case RS_OFFSET:  wr16(sel, src, toff); break;
        case RS_FARADDR: wr16(sel, src, toff); wr16(sel, src + 2, tseg); break;
        }
        m->nreloc++;
        if (next == 0xFFFF)
            break;
        src = next;
    }
    return 0;
}

static int load_segment_data(struct ne_module *m, int i)
{
    struct ne_seg *sp = &m->seg[i];
    u8 *buf = w16_scratch;             /* 1 KB of the shared scratch */
    u16 done = 0, n;
    u32 pos = (u32)sp->fileoff << m->align;
    int e;

    fzero(sp->sel, 0, sp->paras >= 0x1000 ? 0 : (u16)(sp->paras << 4));
    if (sp->paras >= 0x1000) { fzero(sp->sel, 0, 0x8000); fzero(sp->sel, 0x8000, 0x8000); }
    if (!sp->fileoff)
        return 0;
    if (sp->flags & NES_ITERATED) return iterated_data(m,sp,1);
    while (done < sp->file_size) {
        n = (u16)(sp->file_size - done) > 1024u ? 1024u : (u16)(sp->file_size - done);
        if ((e = rd_at(m, pos + done, buf, n, "segment data")))
            return e;
        fcopy_out(sp->sel, done, buf, n);
        done += n;
    }
    return 0;
}

/* Windows patches the prologue of exported functions in applications:
 * "push ds; pop ax; nop" (1E 58 90) or "mov ax,ds; nop" (8C D8 90) becomes three NOPs, so the
 * caller's AX (the instance data segment) is loaded into DS by the rest of the prologue.
 * Single-data DLL exports instead load AX with their own DGROUP selector. */
static void patch_prologues(struct ne_module *m, u16 only)
{
    u16 p = 0, ord = 1;
    while (p + 2 <= m->ent_len) {
        u8 cnt = m->enttab[p], type = m->enttab[p + 1], k;
        u16 size = type == 0 ? 0 : type == 0xFF ? 6 : 3;
        p += 2;
        if (!cnt)
            break;
        for (k = 0; k < cnt && p + size <= m->ent_len; k++, ord++, p += size) {
            u16 s, o, sel;
            u8 b0, b1, b2;
            if (type == 0 || !(m->enttab[p] & 1))
                continue;
            if (ne_entry(m, ord, &s, &o) || (m->seg[s - 1].flags & NES_DATA) || (only ? s != only : !m->seg[s - 1].paras) || (u32)o + 3 > m->seg[s - 1].size)
                continue;
            sel = m->seg[s - 1].sel;
            b0 = rd8(sel, o); b1 = rd8(sel, o + 1); b2 = rd8(sel, o + 2);
            if ((b0 == 0x1E && b1 == 0x58 && b2 == 0x90) || (b0 == 0x8C && b1 == 0xD8 && b2 == 0x90)) {
                if (m->library) {
                    wr8(sel,o,0xb8); wr16(sel,o+1,m->dgroup); /* mov ax, DLL DGROUP */
                } else {
                    wr8(sel, o, 0x90); wr8(sel, o + 1, 0x90);
                }
                m->npatched++;
                vlog("w16: exported entry %u at %u:%04x: prologue patched for %s data in AX\n", ord, s, o,
                     m->library ? "library" : "instance");
            }
        }
    }
}

#if W16_SELFLOAD
/* Demand loading for A0 images. Code segments are fixed while resident and
 * discarded, never moved. Far calls between segments and every exported
 * address go through the entry stubs, so only return addresses and saved
 * segment registers can name a resident segment; all live on the task stack. */
static struct ne_module *a0_mod;
static u16 a0_hand;                     /* round-robin discard position */
static u16 a0_busy;                     /* segment being loaded */
u16 a0_loads, a0_drops;

static int a0_on_stack(struct ne_module *m, u16 sel)
{
#ifdef W16_HOST
    (void)m; (void)sel;
    return 0;
#else
    u16 p = w16_app_sp & ~1, regs = p + 28, ip, k;
    if (w16_app_ss != m->dgroup)
        return 1;
    /* Odd-aligned words: Pascal pushes keep SP even, so none are expected. */
    for (; p < m->init_sp; p += 2) {
        u8 b[8];
        if (rd16(m->dgroup, p) != sel)
            continue;
        if (p < regs)                       /* saved DS and ES of the current call */
            return 1;
        /* Deep stacks are full of stale words. Only a return address keeps the
         * segment: the word below it must follow a far call or INT there. */
        ip = rd16(m->dgroup, p - 2);
        if (ip < 5)
            continue;
        for (k = 0; k < 5; k++)
            b[k] = rd8(sel, ip - 5 + k);
        if (b[0] == 0x9a || (b[1] == 0x0e && b[2] == 0xe8) || b[3] == 0xcd ||
            (b[1] == 0xff && ((b[2] & 0xf8) == 0x98 || b[2] == 0x1e)) ||
            (b[2] == 0xff && (b[3] & 0xf8) == 0x58) || (b[3] == 0xff && (b[4] & 0xf8) == 0x18))
            return 1;
    }
    return 0;
#endif
}

/* Is this segment number anywhere on the task's stack? */
int a0_word_on_stack(u16 seg)
{
#ifdef W16_HOST
    (void)seg;
    return 0;
#else
    u16 p;
    if (!a0_mod || w16_app_ss != a0_mod->dgroup)
        return 1;
    for (p = w16_app_sp & ~1; p < a0_mod->init_sp; p += 2)
        if (rd16(a0_mod->dgroup, p) == seg)
            return 1;
    return 0;
#endif
}

/* Free one discardable code segment that is not in use. Returns 0 if done. */
int a0_discard(void)
{
    struct ne_module *m = a0_mod;
    u16 n, i, s, o, c;
    if (!m)
        return -1;
    for (n = 0; n < m->nseg; n++) {
        struct ne_seg *sp;
        i = a0_hand;
        a0_hand = i + 1 < m->nseg ? i + 1 : 0;
        sp = &m->seg[i];
        if (!sp->paras || i == a0_busy || (sp->flags & (NES_DATA | NES_MOVEABLE)) != NES_MOVEABLE ||
            !(sp->flags & 0xf000) || a0_on_stack(m, sp->sel))
            continue;
        seg_free(sp->sel);
        handle_table_moved(sp->sel, 0);
        m->total_bytes -= (u32)sp->paras << 4;
        sp->paras = 0;
        sp->sel = 0;
        if (stable_entries(m, SE_WRITE, i + 1, &s, &o, &c) < 0)
            return -1;
        a0_drops++;
        return 0;
    }
#if W16_NATIVE_OVL >= 3 && !defined(W16_HOST)
    return nativeovl_discard();
#else
    return -1;
#endif
}

u16 ne_code_segment(struct ne_module *m, u16 seg, u16 off)
{
    u16 s, o, slot;
    if (!m || seg != m->entryseg)
        return seg;
    if (off % STABLE_ENTRY_BYTES || stable_entries(m, SE_SLOT, off / STABLE_ENTRY_BYTES, &s, &o, &slot) != 1 ||
        a0_load(m, s - 1))
        return 0;
    return m->seg[s - 1].sel;
}

int a0_load(struct ne_module *m, u16 i)
{
    struct ne_seg *sp = &m->seg[i];
    u16 paras, s, o, c;
    int e;
    if (sp->paras)
        return 0;
    a0_busy = i;
    paras = (u16)(((u32)sp->minalloc + 15) >> 4);
    if (seg_alloc(paras, &sp->sel)) {
        wlog("w16: %s: no memory for segment %u (%u bytes), nothing left to discard\n", m->path, i + 1, paras << 4);
        return W16_ENOMEM;
    }
    sp->paras = paras;
    m->total_bytes += (u32)paras << 4;
    a0_loads++;
    if ((e = load_segment_data(m, i)) || (e = each_reloc(m, i, apply_one, 0)))
        return e;
    rmod = 0;
    patch_prologues(m, i + 1);
    if (m->entryseg && stable_entries(m, SE_WRITE, i + 1, &s, &o, &c) < 0)
        return W16_ERELOC;
    return 0;
}

#ifndef W16_HOST
/* Program frame: AX BX CX DX SI DI ES DS BP x FLAGS IP; IRET needs IP CS FLAGS. */
void W16_CDECL w16_segfault_dispatch(void)
{
    struct ne_module *m = a0_mod;
    u16 ss = w16_app_ss, sp = w16_app_sp, ip = rd16(ss, sp + 22), fl = rd16(ss, sp + 20), n;
    int e = W16_ERELOC;
    n = m ? rd16(m->entryseg, ip) : 0;
    if (n && n <= m->nseg)
        e = a0_load(m, n - 1);
    if (opt_trace)
        wlog("w16: load segment %u at %04x (%d), from %04x:%04x\n", n, e ? 0 : m->seg[n-1].sel, e, rd16(ss, sp + 26), rd16(ss, sp + 24));
    if (e) {
        wlog("w16: cannot load segment %u: %s\n", n, ne_errstr(e));
        w16_exit16(e);
    }
    wr16(ss, sp + 18, ip - 3);
    wr16(ss, sp + 20, m->entryseg);
    wr16(ss, sp + 22, fl);
}
#endif

static int a0_start(struct ne_module *m)
{
    int i, e;
    u16 d = m->autodata - 1;
    struct ne_seg *sp = &m->seg[d];
    w16_seg_odd = 1;
    /* These programs grow DGROUP with GlobalReAlloc, which cannot move it here. */
    m->a0_dused = m->dgroup_size;
    m->dgroup_size = m->a0_dused < 0xee00 ? (m->a0_dused + 0x100f) & ~15 : 0xfff0;
    sp->paras = (u16)(((u32)m->dgroup_size + 15) >> 4);
    if (seg_alloc(sp->paras, &sp->sel)) {
        wlog("w16: %s: no memory for the data segment\n", m->path);
        sp->paras = 0;
        return W16_ENOMEM;
    }
    m->dgroup = sp->sel;
    m->total_bytes += (u32)sp->paras << 4;
    if ((e = load_segment_data(m, d)))
        return e;
    /* Fixed segments first: other segments hold direct references to them. */
    for (i = 0; i < m->nseg; i++)
        if (!(m->seg[i].flags & (NES_DATA | NES_MOVEABLE))) {
            struct ne_seg *f = &m->seg[i];
            f->paras = (u16)(((u32)f->minalloc + 15) >> 4);
            if (seg_alloc(f->paras, &f->sel)) { f->paras = 0; return W16_ENOMEM; }
            m->total_bytes += (u32)f->paras << 4;
            if ((e = load_segment_data(m, i)))
                return e;
        }
    if ((e = stable_allocate(m)))
        return e;
    for (i = 0; i < m->nseg; i++)
        if (m->seg[i].paras && (e = each_reloc(m, i, apply_one, 0)))
            return e;
    patch_prologues(m, 0);
    rmod = 0;
    a0_mod = m;
    if ((e = a0_load(m, m->cs - 1)))
        return e;
    m->loaded = 1;
    return 0;
}
#endif

int ne_load(struct ne_module *m)
{
    int i, e;
#if W16_STABLE_ENTRIES
    if(m->loaded||m->entryseg)return W16_EUNSUPP;
#endif
#if W16_COMPACT_EXPORTS
    /* The post-load snapshot is never a relocation input. */
    if(m->loaded||m->compact_export_count)return W16_EUNSUPP;
#endif
#if W16_SELFLOAD
    if (m->a0)
        return a0_start(m);
#endif

    for (i = 0; i < m->nseg; i++) {
        struct ne_seg *sp = &m->seg[i];
        u32 bytes = sp->minalloc;
        if (i + 1 == m->autodata)
            bytes = m->dgroup_size;         /* validated in ne_open: data + stack + heap <= 0xFFF0 */
        sp->paras = (u16)((bytes + 15) >> 4);
        if (seg_alloc(sp->paras, &sp->sel)) {
            wlog("w16: %s: no memory for segment %u (%u bytes)\n", m->path, i + 1, sp->paras << 4);
            sp->paras = 0;
            return W16_ENOMEM;
        }
        m->total_bytes += (u32)sp->paras << 4;
        if ((e = load_segment_data(m, i)))
            return e;
        vlog("w16: segment %u: %s %5u bytes in file, %5u allocated at %04x:0000%s\n", i + 1,
              (sp->flags & NES_DATA) ? "data" : "code", sp->file_size, sp->paras << 4, sp->sel,
              (sp->flags & NES_RELOC) ? ", has relocations" : "");
    }
    m->dgroup = m->seg[m->autodata - 1].sel;
#if W16_STABLE_ENTRIES
    if((e=stable_allocate(m))){
        wlog("w16: cannot prepare stable movable entries\n");
        return e;
    }
#endif
    for (i = 0; i < m->nseg; i++)
        if ((e = each_reloc(m, i, apply_one, 0)))
            return e;
    patch_prologues(m, 0);
    rmod = 0;
    m->loaded = 1;
#if W16_COMPACT_EXPORTS
#if W16_STABLE_ENTRIES
    if(!m->entryseg)
#endif
    compact_exports(m);
#endif
    vlog("w16: %s: %u fixups applied, %u prologues patched, %lu bytes of segments\n", m->path, m->nreloc,
          m->npatched, (unsigned long)m->total_bytes);
    return W16_OK;
}

#ifndef W16_HOST
int ne_pm_seal(struct ne_module *m)
{
    int i;
    for (i = 0; i < m->nseg; ++i)
        if (!(m->seg[i].flags & NES_DATA) && w16_pm_seal(m->seg[i].sel)) {
            wlog("w16: kernel could not make Win16 code executable\n");
            return W16_EUNSUPP;
        }
    return 0;
}
#endif

void ne_free(struct ne_module *m)
{
    int i;
    if (rmod == m) rmod = 0;
    m->loaded = 0;
#if W16_SELFLOAD
    if (a0_mod == m) a0_mod = 0;
#endif
    for (i = 0; m->seg && i < m->nseg; i++)
        if (m->seg[i].paras) {
            seg_free(m->seg[i].sel);
            m->seg[i].paras = 0;
        }
    if (m->seg) { free(m->seg); m->seg = 0; }
    if (m->psp) { seg_free(m->psp); m->psp = 0; }
    if (m->envseg) { seg_free(m->envseg); m->envseg = 0; }
    if (m->enttab) { free(m->enttab); m->enttab = 0; }
#if W16_COMPACT_EXPORTS
    m->compact_export_count=0;
#endif
    if (m->rsrc) { free(m->rsrc); m->rsrc = 0; }
    if (m->thunkseg) { seg_free(m->thunkseg); m->thunkseg = 0; }
#if W16_STABLE_ENTRIES
    if(m->entryseg){seg_free(m->entryseg);m->entryseg=0;}
    m->entrycount=0;
#endif
    if (m->fd >= 0) { close(m->fd); m->fd = -1; }
}

int ne_read(struct ne_module *m, u32 off, void *buf, u16 n)
{
    return rd_at(m, off, buf, n, "resource data");
}

/* ------------------------------------------------------------------ resources */
static int name_eq(const u8 *p, u8 n, const char *name)
{
    u8 i;
    for (i = 0; i < n; i++) {
        char a = (char)p[i], b = name[i];
        if (!b)
            return 0;
        if (a >= 'a' && a <= 'z') a -= 32;
        if (b >= 'a' && b <= 'z') b -= 32;
        if (a != b)
            return 0;
    }
    return name[n] == 0;
}

/* scan the resource table; name == 0 matches by id */
/* traw: the type word as stored (0x8000 | RT_n for numbered types); or 0 and tname for a type stored by name */
static int res_scan(struct ne_module *m, u16 traw, const char *tname, const char *name, u16 id, u32 *off, u16 *len, u16 *info)
{
    const u8 *r = m->rsrc;
    u16 n = m->rsrc_len, p = 2, shift, k;
    if (!r || n < 4)
        return -1;
    shift = g16(r);
    if (shift > 15)
        return -1;
    while (p + 8 <= n) {
        u16 t = g16(r + p), cnt = g16(r + p + 2);
        int tmatch;
        if (!t)
            break;
        p += 8;
        if ((u32)p + 12ul * cnt > n)
            return -1;
        if (traw)
            tmatch = t == traw;
        else
            tmatch = tname && !(t & 0x8000) && t < n && (u32)t + r[t] < n && name_eq(r + t + 1, r[t], tname);
        for (k = 0; k < cnt; k++, p += 12) {
            u16 roff = g16(r + p), rlen = g16(r + p + 2), rid = g16(r + p + 6);
            if (!tmatch)
                continue;
            if (name) {
                if (rid & 0x8000 || rid >= n || r[rid] + rid >= n || !name_eq(r + rid + 1, r[rid], name))
                    continue;
            } else if (rid != (0x8000 | id))
                continue;
            *off = (u32)roff << shift;
            *len = (u16)((u32)rlen << shift > 0xFFF0ul ? 0xFFF0u : (u32)rlen << shift);
            if (*off > m->filesize || *len > m->filesize - *off)
                return -1;
            if (info) *info=p;
            return 0;
        }
    }
    return -1;
}

int ne_res_find(struct ne_module *m, u16 type, const char *name, u16 id, u32 *off, u16 *len)
{
    return ne_res_find_t(m, type, 0, name, id, off, len);
}

/* NAMETABLE walk. Windows 3.0 replaced resource names by numbers and recorded them in a NAMETABLE
 * resource of entries {WORD size, WORD type, WORD id, type name\0 (empty for a numbered type),
 * resource name\0}; a zero size ends the table (the resource is padded to its sector). The table
 * is read in windows of 256 bytes, so any length works on the 6 KB loader stack, and every bound is
 * checked as a subtraction so nothing can wrap in the target's 16-bit int. cb returns nonzero to
 * stop; nt_walk returns that value, 0 at the end, or -1 for a malformed table. */
typedef int (*nt_cb)(void *ctx, u16 type, u16 id, const char *tname, const char *rname);

static int nt_walk(struct ne_module *m, nt_cb cb, void *ctx)
{
    u8 buf[257];
    u32 noff;
    u16 nlen, pos = 0;
    if (res_scan(m, 0x8000 | RT_NAMETABLE, 0, 0, 1, &noff, &nlen, 0))
        return 0;
    while (pos + 1 < nlen) {
        u16 n = nlen - pos > 256 ? 256 : nlen - pos, sz, tl;
        int r;
        if (ne_read(m, noff + pos, buf, n))
            return -1;
        buf[n] = 0;
        sz = g16(buf);
        if (!sz)
            return 0;                                /* the rest is padding */
        if (sz < 8 || sz > n || buf[sz - 1])
            return -1;
        tl = (u16)strlen((char *)buf + 6);
        if (tl > sz - 8u)                            /* leaves no room for the resource name */
            return -1;
        r = cb(ctx, g16(buf + 2), g16(buf + 4), (char *)buf + 6, (char *)buf + 7 + tl);
        if (r)
            return r;
        pos += sz;
    }
    return 0;
}

struct nt_find { struct ne_module *m; u16 type, id; const char *tname, *name; u32 *off; u16 *len,*info; };

static int nt_match(void *ctx, u16 t, u16 ord, const char *tn, const char *rn)
{
    struct nt_find *f = ctx;
    u16 tr;
    if (f->tname ? !(*tn && name_eq((const u8 *)tn, (u8)strlen(tn), f->tname)) : *tn || (t & 0x7FFF) != f->type)
        return 0;
    tr = f->tname ? (u16)(t | 0x8000) : (u16)(0x8000 | f->type);
    if (f->name) {
        if (!(ord & 0x8000) || !name_eq((const u8 *)rn, (u8)strlen(rn), f->name))
            return 0;
        ord &= 0x7FFF;
    } else
        ord = f->id;
    /* a named type is stored either as the number the entry gives (RC 3.0) or by its name (other linkers) */
    return !res_scan(f->m, tr, 0, 0, ord, f->off, f->len, f->info) ||
           (f->tname && !res_scan(f->m, 0, tn, 0, ord, f->off, f->len, f->info));
}

static int nt_ok(void *ctx, u16 t, u16 ord, const char *tn, const char *rn)
{
    (void)ctx; (void)t; (void)ord; (void)tn; (void)rn;
    return 0;
}

/* type is an RT_ number, or tname names the type ("DATA"); name is a string or 0 to use id. */
int ne_res_find_info(struct ne_module *m, u16 type, const char *tname, const char *name, u16 id, u32 *off, u16 *len, u16 *info)
{
    struct nt_find f;
    if (!res_scan(m, tname ? 0 : 0x8000 | type, tname, name, id, off, len, info))
        return 0;
    if (!name && !tname)
        return -1;
    f.m = m; f.type = type; f.id = id; f.tname = tname; f.name = name; f.off = off; f.len = len; f.info=info;
    return nt_walk(m, nt_match, &f) == 1 ? 0 : -1;
}

int ne_res_find_t(struct ne_module *m,u16 type,const char *tname,const char *name,u16 id,u32 *off,u16 *len)
{ return ne_res_find_info(m,type,tname,name,id,off,len,0); }

/* HRSRC is a stable offset of one complete entry within this task's validated table. */
int ne_res_range(struct ne_module *m,u16 info,u32 *off,u16 *len)
{
    const u8 *r=m?m->rsrc:0;
    u16 n=m?m->rsrc_len:0,p=2,shift,c,k;
    if(!r||n<4||(shift=g16(r))>15)return -1;
    while(p+8<=n && g16(r+p)){
        c=g16(r+p+2);p+=8;
        if(c>(n-p)/12)return -1;
        for(k=0;k<c;k++,p+=12)if(p==info){
            u32 z=(u32)g16(r+p+2)<<shift;
            *off=(u32)g16(r+p)<<shift;
            *len=z>0xfff0ul?0xfff0u:(u16)z;
            return *off<=m->filesize && *len<=m->filesize-*off?0:-1;
        }
    }
    return -1;
}

/* Check the resource table and the NAMETABLE once at open, so malformed metadata is reported up
 * front (also by -n) and the lookups above can trust the structure. 0 ok, -1 malformed. */
static int res_validate(struct ne_module *m)
{
    const u8 *r = m->rsrc;
    u16 n = m->rsrc_len, p = 2, shift, k;
    if (!r)
        return 0;
    if (n < 4 || (shift = g16(r)) > 15)
        return -1;
    while (p + 8 <= n) {
        u16 t = g16(r + p), cnt = g16(r + p + 2);
        if (!t)
            break;
        if (!(t & 0x8000) && (t >= n || r[t] >= n - t))
            return -1;
        p += 8;
        if (cnt > (n - p) / 12)
            return -1;
        for (k = 0; k < cnt; k++, p += 12) {
            u32 off = (u32)g16(r + p) << shift, len = (u32)g16(r + p + 2) << shift;
            u16 rid = g16(r + p + 6);
            if (off > m->filesize || len > m->filesize - off)
                return -1;
            if (!(rid & 0x8000) && (rid >= n || r[rid] >= n - rid))
                return -1;
        }
    }
    return nt_walk(m, nt_ok, 0);
}

/* STRINGTABLE: block (id / 16) + 1 holds 16 strings of {BYTE length, text}. Returns the length copied
 * (truncated to max - 1), or -1 if the string does not exist. */
int ne_load_string(struct ne_module *m, u16 id, char *out, u16 max)
{
    u8 buf[256], size;
    u32 off;
    u16 len, cached, p = 0, k, slot = id & 15;
    if (!max)
        return -1;
    out[0] = 0;
    if (ne_res_find(m, RT_STRING, 0, (u16)((id >> 4) + 1), &off, &len))
        return -1;
    cached = len < sizeof(buf) ? len : sizeof(buf);
    if (ne_read(m, off, buf, cached))
        return -1;
    for (k = 0; ; k++) {
        if (p >= len)
            return -1;
        if (p < cached)
            size = buf[p];
        else if (ne_read(m, off + p, &size, 1))
            return -1;
        p++;
        if (size > len - p)
            return -1;
        if (k == slot)
            break;
        p += size;
    }
    if (!size)
        return -1;
    k = size < max - 1 ? size : (u16)(max - 1);
    if (p < cached && k <= cached - p)
        memcpy(out, buf + p, k);
    else if (k && ne_read(m, off + p, out, k)) {
        out[0] = 0;
        return -1;
    }
    out[k] = 0;
    return k;
}
