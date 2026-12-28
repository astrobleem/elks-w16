/* Ordinary same-task Win16 window enumeration in native Z order. */
#include "wapi.h"
#if W16_NATIVE_OVL == 4 && !defined(W16_HOST)
#define u_EnumWindows w16_edit_u_EnumWindows
#define u_EnumChildWindows w16_edit_u_EnumChildWindows
#define u_EnumTaskWindows w16_edit_u_EnumTaskWindows
#endif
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
static u32 run_enum(u16 parent,int recurse,u16 off,u16 seg,u32 arg,int task_enum)
{
    struct enum_entry list[MAXWIN];u16 n=0,k,inst,words[3],result=0;struct wnd *w;
    if(!task_callback_instance(seg,off)||!w16_app_ss||w16_app_sp<18)return 0;
    if(!capture(parent,recurse,list,&n,0))return 0;
    if(task_enum){
        /* A transport failure can look like an empty/short Z-order walk.
         * Compare with the actual owned top-level registry before callbacks. */
        u16 expected=0;
        for(k=0;k<MAXWIN;k++)if(wins[k].used&&!wins[k].parent)expected++;
        if(n!=expected)return 0;
    }
    words[1]=(u16)(arg>>16);words[2]=(u16)arg;
    for(k=0;k<n;k++){
        w=win_get(list[k].hwnd);
        if(!w||w->frame!=list[k].frame||w->order!=list[k].order)continue;
        inst=task_callback_instance(seg,off);
        if(!inst||!w16_app_ss||w16_app_sp<18)return 0;
        words[0]=list[k].hwnd;
        result=(u16)w16_call16(off,seg,inst,3,words);if(!result)return 0;
    }
    return task_enum?1:result;
}
u32 u_EnumWindows(u16 ss,u16 ap)
{return ap>0xfff8u?0:run_enum(DESKTOP_HWND,0,AW(4),AW(6),AL(0),0);}
u32 u_EnumChildWindows(u16 ss,u16 ap)
{
    u16 parent;if(ap>0xfff6u||!(parent=AW(8))||!win_get(parent))return 0;
    return run_enum(parent,1,AW(4),AW(6),AL(0),0);
}
/* Win3 EnumTaskWindows(Htask,WNDENUMPROC,LPARAM): empty means completed.
 * The zero-handle case is an observed empty enumeration on Win3.0.
 * Nonzero other-task handles are explicitly unsupported: no foreign window
 * table or guest callback can be invoked with our private HWND/segment IDs. */
u32 u_EnumTaskWindows(u16 ss,u16 ap)
{
    u16 h;
    if(ap>0xfff6u)return 0;
    h=AW(8);
    if(!h)return 1;
    if(h!=task_current_handle())return 0;
    return run_enum(DESKTOP_HWND,0,AW(4),AW(6),AL(0),1);
}
