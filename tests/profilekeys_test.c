#include "w16.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

u32 k_GetProfileString(u16, u16);

static void check(u16 s, u16 size, const char *section, u16 result, const char *bytes, u16 n)
{
    u8 *out = host_ptr(s, 220, 68);
    int i;
    memset(out, 0xa5, 68);
    strcpy((char *)host_ptr(s, 40, 24), section);
    wr16(s,0,size);
    assert(k_GetProfileString(s,0) == result);
    assert(!memcmp(out,bytes,n));
    for(i=n;i<68;i++) assert(out[i]==0xa5);
}

int main(void)
{
    u16 s;
    FILE *f=fopen("profiles.ini","w");
    assert(f && fputs("[ListProbe]\nzeta=one\nalpha=two\n[Other]\nnope=no\n",f)>=0 && !fclose(f));
    assert(!setenv("W16INI","profiles.ini",1));
    assert(!seg_alloc(64,&s));
    fcopy_out(s,80,"Fallback",9);
    wr16(s,2,220);wr16(s,4,s);
    wr16(s,6,80);wr16(s,8,s);
    wr16(s,10,0);wr16(s,12,0);
    wr16(s,14,40);wr16(s,16,s);
    check(s,64,"ListProbe",11,"zeta\0alpha\0",12);
    check(s,4,"ListProbe",2,"z\0",3);
    check(s,6,"ListProbe",4,"zet\0",5);
    check(s,10,"ListProbe",8,"zeta\0al\0",9);
    check(s,11,"ListProbe",9,"zeta\0alp\0",10);
    check(s,12,"ListProbe",10,"zeta\0alph\0",11);
    check(s,1,"ListProbe",0,"",1);
    check(s,0,"ListProbe",0,"",0);
    check(s,16,"Missing",8,"Fallback",9);
    seg_free(s);
    return 0;
}
