/* Distribute actual break spacing in pixels, with a retained rounding error. */
#include "wapi.h"
#if W16_NATIVE_OVL >= 2 && !defined(W16_HOST)
#define g_SetTextJustification w16_overlay_g_SetTextJustification
#define g_GetCurrentPosition w16_overlay_g_GetCurrentPosition
#endif
struct text_justify *gdi_justification(u16 h)
{struct dc *d=dc_get(h);return d?&d->justify:bitmap_justification(h);}
int justify_step(struct text_justify *j)
{
    int v=j->whole;
    if(!j->count)return 0;
    j->error+=j->rem;
    if(j->error>=j->count){j->error-=j->count;++v;}
    return v;
}
long justify_extra(const char *s,u16 n,struct text_justify j)
{
    long extra=0;while(n--)if(*s++==' ')extra+=justify_step(&j);return extra;
}
u32 g_SetTextJustification(u16 ss,u16 ap)
{
    u16 h=AW(4);i16 count=(i16)AW(0);long total=(i16)AW(2),q,r;
    struct dc *d=dc_get(h);struct text_justify *j=gdi_justification(h);
    if(ap>0xfffau||!j||count<0)return 0;
    if(!total){j->whole=0;j->rem=j->count=j->error=0;return 1;}
    if(!count)return 0;
    if(d&&d->mapmode!=1){long a=d->vex,b=d->wex,v;
      if(!a||!b)return 0;
      if(a<0)a=-a;
      if(b<0)b=-b;
      v=total*a;total=v<0?-((-v+b/2)/b):(v+b/2)/b;}
    if(total< -32768L||total>32767L)return 0;
    q=total/count;r=total%count;if(r<0){--q;r+=count;}
    j->whole=(i16)q;j->rem=(u16)r;j->count=count;j->error=count/2u;return 1;
}
u32 g_GetCurrentPosition(u16 ss,u16 ap)
{
    struct dc *d=dc_get(AW(0));if(ap>0xfffeu)return 0;
    return d?(u16)d->curx|((u32)(u16)d->cury<<16):bitmap_current_position(AW(0));
}
