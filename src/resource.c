/* Load small USER resource payloads from a bound NE module. */
#include <stdlib.h>
#include "wapi.h"

u8 *res_load_module(struct ne_module *m,u16 type, const char *name, u16 id, u16 *len)
{
    u32 off;
    u16 n;
    u8 *p;
    if (!m || ne_res_find(m, type, name && name[0] ? name : 0, id, &off, &n))
        return 0;
    if (n > 4096)
        n = 4096;
    p = malloc(n);
    if (!p)
        return 0;
    if (ne_read(m, off, p, n)) {
        free(p);
        return 0;
    }
    *len = n;
    return p;
}

u8 *res_load(u16 type, const char *name, u16 id, u16 *len)
{
    return res_load_module(w16_mod,type,name,id,len);
}
