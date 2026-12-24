/* Ordinary same-task Win16 window enumeration in native Z order. */
#include "wapi.h"
struct enum_entry {u16 hwnd;GR_WINDOW_ID frame;u32 order;};
static int capture(u16 parent,int recurse,struct enum_entry *list,u16 *n,u16 depth)
{
    u16 h,i;struct wnd *w;
    if(depth>=MAXWIN)return 0;
    for(h=user_window_relative(parent,5);h;h=user_window_relative(h,2)){
        if(*n>=MAXWIN||!(w=win_get(h)))return 0;
        for(i=0;i<*n;i++)if(list[i].hwnd==h)return 0;
        list[*n].hwnd=h;list[*n].frame=w->frame;list[*n].order=w->order;++*n;
        if(recurse&&!capture(h,1,list,n,depth+1))return 0;
    }
    return 1;
}
static u32 run_enum(u16 parent,int recurse,u16 off,u16 seg,u32 arg)
{
    struct enum_entry list[MAXWIN];u16 n=0,k,inst,words[3],result=0;struct wnd *w;
    if(!task_callback_instance(seg,off)||!w16_app_ss||w16_app_sp<18)return 0;
    if(!capture(parent,recurse,list,&n,0))return 0;
    words[1]=(u16)(arg>>16);words[2]=(u16)arg;
    for(k=0;k<n;k++){
        w=win_get(list[k].hwnd);
        if(!w||w->frame!=list[k].frame||w->order!=list[k].order)continue;
        inst=task_callback_instance(seg,off);
        if(!inst||!w16_app_ss||w16_app_sp<18)return 0;
        words[0]=list[k].hwnd;
        result=(u16)w16_call16(off,seg,inst,3,words);if(!result)return 0;
    }
    return result;
}
u32 u_EnumWindows(u16 ss,u16 ap)
{return ap>0xfff8u?0:run_enum(DESKTOP_HWND,0,AW(4),AW(6),AL(0));}
u32 u_EnumChildWindows(u16 ss,u16 ap)
{
    u16 parent;if(ap>0xfff6u||!(parent=AW(8))||!win_get(parent))return 0;
    return run_enum(parent,1,AW(4),AW(6),AL(0));
}
