/* Win16 CallWindowProc for application procedures and native control defaults. */
#include "wapi.h"

u32 u_CallWindowProc(u16 ss,u16 ap)
{
    struct wnd*w;
    u16 instance,seg,off,arg[5];
    if(ap>0xfff2u || !(w=win_get(AW(8))))return 0;
    seg=AW(12);off=AW(10);
    if(w->ctl && AL(10)==W16_NATIVE_CONTROL_PROC(w->ctl))
        return user_control_default(w,AW(6),AW(4),AL(0));
    instance=task_callback_instance(seg,off);
    if(!instance || w16_app_sp<18)return 0;
    arg[0]=AW(8);arg[1]=AW(6);arg[2]=AW(4);arg[3]=AW(2);arg[4]=AW(0);
    return w16_call16(off,seg,instance,5,arg);
}
