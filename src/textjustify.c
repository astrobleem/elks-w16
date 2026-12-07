#include "w16.h"
#include "textjustify.h"

int text_justify_set(struct text_justify *j,i16 extra,i16 count)
{
    if(!j||count<0||(!count&&extra))return 0;
    j->count=extra?(u16)count:0;
    j->extra=j->count?extra/count:0;
    j->rem=j->count?extra%count:0;
    j->error=j->count/2+1;
    return 1;
}

int text_justify_step(struct text_justify *j)
{
    u16 rem=(u16)(j->rem<0?-j->rem:j->rem);
    if(!rem)return j->extra;
    if(j->error>rem){j->error-=rem;return j->extra;}
    j->error+=j->count-rem;
    return j->extra+(j->rem<0?-1:1);
}

long text_justify_delta(const struct text_justify *state,const char *s,int n)
{
    struct text_justify j;
    long total=0;
    if(!state||!state->count)return 0;
    j=*state;
    while(n-->0)if(*s++==' ')total+=text_justify_step(&j);
    return total;
}
