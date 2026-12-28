/*
 * dlgtmpl.c - parse a Windows 3.x dialog template (RT_DIALOG resource). Portable and bounds-checked:
 * used by the ELKS dialog manager and by the host tests.
 *
 * DLGTEMPLATE: DWORD style, BYTE count, WORD x, y, cx, cy, menu, class, caption strings,
 *              [WORD pointsize, face string if DS_SETFONT]
 * DLGITEMTEMPLATE: WORD x, y, cx, cy, id, DWORD style, class (BYTE 0x80.. or string), text, BYTE extra, extra bytes
 * A string is 0xFF + WORD ordinal (kept as "#n") or NUL-terminated text.
 */
#include <string.h>
#include <stdlib.h>
#include "w16.h"

#define DS_SETFONT 0x40

static u16 g16(const u8 *p) { return (u16)(p[0] | (p[1] << 8)); }

static int get_str(const u8 *d, u16 len, u16 *p, char *out, u16 max)
{
    u16 i = 0;
    if (*p >= len)
        return -1;
    if (d[*p] == 0xFF) {
        u16 v, k = 0;
        char tmp[8];
        if ((u32)*p + 3 > len)
            return -1;
        v = g16(d + *p + 1);
        *p += 3;
        do { tmp[k++] = (char)('0' + v % 10); v /= 10; } while (v && k < 6);
        out[i++] = '#';
        while (k && i + 1 < max)
            out[i++] = tmp[--k];
        out[i] = 0;
        return 0;
    }
    while (*p < len && d[*p]) {
        if (i + 1 < max)
            out[i++] = (char)d[*p];
        (*p)++;
    }
    if (*p >= len)
        return -1;              /* unterminated */
    (*p)++;
    out[i] = 0;
    return 0;
}

struct dlg_tmpl *dlg_alloc(u16 count)
{
    struct dlg_tmpl *t;
    if (count > DLG_MAXITEMS)
        return 0;
    t = calloc(1, sizeof(*t) + count * sizeof(t->item[0]));
    if (t) t->nitems = (u8)count;
    return t;
}

int dlg_header(const u8 *d, u16 len, struct dlg_tmpl *t, u16 *pos)
{
    u16 p = 13, clsstart;
    if (len < 13 || d[4] > DLG_MAXITEMS)
        return -1;
    memset(t, 0, sizeof(*t));
    t->nitems = d[4];
    t->style = (u32)g16(d) | ((u32)g16(d + 2) << 16);
    t->x = (i16)g16(d + 5); t->y = (i16)g16(d + 7); t->cx = (i16)g16(d + 9); t->cy = (i16)g16(d + 11);
    if (get_str(d, len, &p, t->menu, sizeof(t->menu))) return -1;
    clsstart=p;
    /* Class identity must be exact, never a truncated registered name. */
    if (get_str(d, len, &p, t->clsname, sizeof(t->clsname)) ||
        (d[clsstart]!=0xff && (u16)(p-clsstart)>sizeof(t->clsname)) ||
        get_str(d, len, &p, t->caption, sizeof(t->caption)))
        return -1;
    if (t->style & DS_SETFONT) {
        if ((u32)p + 2 > len)
            return -1;
        t->pointsize = g16(d + p);
        p += 2;
        if (get_str(d, len, &p, t->face, sizeof(t->face)))
            return -1;
    }
    *pos = p;
    return 0;
}

int dlg_next(const u8 *d, u16 len, u16 *pos, struct dlg_item *it)
{
    u16 p = *pos;
    if ((u32)p + 14 >= len)
        return -1;
    memset(it, 0, sizeof(*it));
    it->x = (i16)g16(d + p); it->y = (i16)g16(d + p + 2); it->cx = (i16)g16(d + p + 4); it->cy = (i16)g16(d + p + 6);
    it->id = g16(d + p + 8);
    it->style = (u32)g16(d + p + 10) | ((u32)g16(d + p + 12) << 16);
    p += 14;
    if (d[p] & 0x80) it->cls = d[p++];
    else if (get_str(d, len, &p, it->clsname, sizeof(it->clsname))) return -1;
    if (get_str(d, len, &p, it->text, sizeof(it->text)) ||
        p >= len || (u32)p + 1 + d[p] > len)
        return -1;
    *pos = p + 1 + d[p];         /* creation data */
    return 0;
}

/* The host resource inspector wants every expanded descriptor. Runtime modal
 * creation instead validates and streams records from the small raw resource. */
struct dlg_tmpl *dlg_parse(const u8 *d, u16 len)
{
    u16 p, k;
    struct dlg_tmpl *t;
    if (len < 13 || !(t = dlg_alloc(d[4]))) return 0;
    if (dlg_header(d, len, t, &p)) goto invalid;
    for (k = 0; k < t->nitems; k++)
        if (dlg_next(d, len, &p, &t->item[k])) goto invalid;
    return t;
invalid:
    free(t);
    return 0;
}

/* 3.x: MENUITEMTEMPLATEHEADER and WORD flags. 1.x/2.x: no header,
 * BYTE flags. Both have WORD command ids and ANSI NUL-terminated labels;
 * MF_END terminates each level. Popups nest at most two deep. */
static int menu_items(const u8 *d, u16 len, u16 *p, struct menu_item *items, u16 capacity, u8 *count, u8 parent, int depth, u16 flagbytes)
{
    for (;;) {
        struct menu_item dummy, *it;
        u16 fl, id = 0, k = 0;
        if ((u32)*p + flagbytes > len || *count >= capacity)
            return -1;
        fl = d[*p];
        if (flagbytes == 2)
            fl |= (u16)d[*p + 1] << 8;
        *p += flagbytes;
        if (!(fl & MF_POPUP)) {
            if ((u32)*p + 2 > len)
                return -1;
            id = g16(d + *p);
            *p += 2;
        }
        it = items ? &items[*count] : &dummy;
        (*count)++;
        it->flags = fl & (u16)~MF_END;
        it->id = id;
        it->parent = parent;
        it->bitmap = 0;
        while (*p < len && d[*p]) {
            if (k + 1u < sizeof(it->text))
                it->text[k++] = (char)d[*p];
            (*p)++;
        }
        if (*p >= len)
            return -1;
        (*p)++;
        it->text[k] = 0;
        if (!k && !id && !(fl & MF_POPUP))
            it->flags |= MF_SEPARATOR;
        if (fl & MF_POPUP) {
            if (depth >= 2 || menu_items(d, len, p, items, capacity, count, (u8)(*count - 1), depth + 1, flagbytes))
                return -1;
        }
        if (fl & MF_END)
            return 0;
    }
}

/* With items == NULL, validate and count without allocating a maximum-sized
 * template. The second pass writes into exactly capacity items. */
int menu_parse_into(const u8 *d,u16 len,struct menu_item *items,u16 capacity,u8 *count,u16 expver)
{
    u16 p=0,flagbytes=2;
    *count=0;
    if(!capacity||capacity>MENU_MAXITEMS)return -1;
    if(items)memset(items,0,capacity*sizeof(*items));
    /* The NE expected Windows version is already available from the
     * owning module. Never retry a malformed 3.x resource as old format. */
    if (expver >= 0x0100 && expver < 0x0300)
        flagbytes=1;
    else {
        if (len < 6 || g16(d) != 0 || g16(d + 2) > len - 4u)
            return -1;
        p = (u16)(4 + g16(d + 2));
        if (p >= len)
            return -1;
    }
    return menu_items(d,len,&p,items,capacity,count,0xFF,0,flagbytes);
}
int menu_parse(const u8 *d,u16 len,struct menu_tmpl *t,u16 expver)
{
    return menu_parse_into(d,len,t->it,MENU_MAXITEMS,&t->n,expver);
}
