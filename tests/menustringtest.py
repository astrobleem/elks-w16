#!/usr/bin/env python3
import os,pathlib,re,subprocess,tempfile
root=pathlib.Path(__file__).resolve().parents[1]
source=(root/'src/menu.c').read_text()
def func(name):
    m=re.search(r'^.*\b'+name+r'\([^;]*?\)\n\{',source,re.M);assert m
    start=source.index('{',m.start());end=start+1;depth=1
    while depth:
        depth+=(source[end]=='{')-(source[end]=='}');end+=1
    return source[m.start():end]
pre=r"""
#include "w16.h"
#include <assert.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#define MAXMENU 2
#define SYSMENU 2
#define MENU_SLOTS 3
#define HMENU_BASE 0x2000
#define HMENU_STRIDE 0x200
"""
pre+='\n'.join(re.findall(r'^#define MENU_(?:DETACHED|ROOT_LIVE|RETAINED) .*$',source,re.M))+'\n'
pre+=re.search(r'struct menu \{.*?\n\};',source,re.S)[0]
pre+=r"""
struct wnd {u16 hwnd,hmenu;};
static struct wnd win={0x100,HMENU_BASE};
static struct wnd *win_get(u16 h){return h==win.hwnd?&win:0;}
static void redraw_bar(struct wnd *w){assert(w==&win);}
static struct menu *mdi_sync(struct menu *m){return m;}
static void measure(struct menu *m,int x){(void)m;(void)x;}
static void menu_changed(struct menu *m){(void)m;}
static void user_menu_restore_focus(struct wnd *w){assert(w==&win);}
static void ready_write(void){}
static struct menu *menus[3];
static int scr_w=320,scr_h=200;
#define MENUH 13
static int bitmap_menu_size(u16 h,int *w,int *height){if(h!=0x0a20)return 0;*w=22;*height=9;return 1;}
static struct { int open,mi; } pop;
static int closes;
static unsigned alloc_attempts,alloc_failures;
static size_t alloc_sizes[8];
static void *menu_calloc(size_t n,size_t bytes){
 if(alloc_attempts<8)alloc_sizes[alloc_attempts]=n*bytes;
 alloc_attempts++;
 if(alloc_failures){alloc_failures--;return NULL;}
 return calloc(n,bytes);
}
#define calloc menu_calloc

static void close_popup(int redraw){assert(!redraw);pop.open=0;closes++;}
#define USED(i) (menus[i]&&menus[i]->used)
static u8 ram[65536];
u8 *host_ptr(u16 s,u16 o,u16 n){assert(s==0x1000&&(u32)o+n<=65536);return ram+o;}
"""
test=r"""
static void args(u16 h,u16 id,u16 count,u16 flags){
wr16(0x1000,0,flags);wr16(0x1000,2,count);wr16(0x1000,4,200);wr16(0x1000,6,0x1000);wr16(0x1000,8,id);wr16(0x1000,10,h);
}
int main(void){
static struct menu m;static struct menu_item items[3];static i16 metrics[3];
menus[0]=&m;m.used=1;m.hwnd=win.hwnd;m.t.n=3;m.t.it=items;m.x0=metrics;
m.t.it[0].parent=255;m.t.it[0].flags=MF_POPUP;m.t.it[0].id=1;strcpy(m.t.it[0].text,"&File");
m.t.it[1].parent=0;m.t.it[1].id=301;strcpy(m.t.it[1].text,"&Open\tCtrl+O");
m.t.it[2].parent=0;m.t.it[2].flags=MF_SEPARATOR;
wr16(0x1000,0,HMENU_BASE);assert(u_GetMenuItemCount(0x1000,0)==1);
wr16(0x1000,0,HMENU_BASE+2);assert(u_GetMenuItemCount(0x1000,0)==2);
assert(u_GetMenuItemCount(0x1000,0xffff)==0xffff);
wr16(0x1000,0,0);assert(u_GetMenuItemCount(0x1000,0)==0xffff);
wr16(0x1000,0,HMENU_BASE+1);assert(u_GetMenuItemCount(0x1000,0)==0xffff);
wr16(0x1000,0,HMENU_BASE);m.t.n=0;assert(u_GetMenuItemCount(0x1000,0)==0);m.t.n=3;
{
 struct menu_item nested[5];memset(nested,0,sizeof nested);memcpy(nested,items,sizeof items);
 nested[1].flags=MF_POPUP;nested[1].id=2;nested[3].parent=1;nested[3].flags=MF_DISABLED;
 nested[4].parent=1;nested[4].flags=MF_SEPARATOR;m.t.it=nested;m.t.n=5;
 wr16(0x1000,0,HMENU_BASE);assert(u_GetMenuItemCount(0x1000,0)==1);
 wr16(0x1000,0,HMENU_BASE+2);assert(u_GetMenuItemCount(0x1000,0)==2);
 wr16(0x1000,0,HMENU_BASE+4);assert(u_GetMenuItemCount(0x1000,0)==2);
 m.t.it=items;m.t.n=3;
}
args(HMENU_BASE,301,28,0);assert(u_GetMenuString(0x1000,0)==strlen(m.t.it[1].text));
assert(!strcmp((char*)ram+200,m.t.it[1].text));
args(HMENU_BASE,0,28,MF_BYPOSITION);assert(u_GetMenuString(0x1000,0)==5);
wr16(0x1000,0,MF_BYPOSITION|MF_HILITE);wr16(0x1000,2,0);wr16(0x1000,4,HMENU_BASE);wr16(0x1000,6,win.hwnd);
assert(u_HiliteMenuItem(0x1000,0)&&m.t.it[0].flags&MF_HILITE);
wr16(0x1000,0,MF_BYPOSITION);assert(u_HiliteMenuItem(0x1000,0)&&!(m.t.it[0].flags&MF_HILITE));
wr16(0x1000,0,MF_HILITE);wr16(0x1000,2,301);assert(!u_HiliteMenuItem(0x1000,0));
args(HMENU_BASE+2,0,3,MF_BYPOSITION);assert(u_GetMenuString(0x1000,0)==2&&!strcmp((char*)ram+200,"&O"));
args(HMENU_BASE,999,28,0);assert(!u_GetMenuString(0x1000,0)&&!ram[200]);
args(HMENU_BASE+1,301,28,0);assert(!u_GetMenuString(0x1000,0)&&!ram[200]);
args(HMENU_BASE,301,1,0);assert(!u_GetMenuString(0x1000,0)&&!ram[200]);
args(HMENU_BASE,301,28,0);wr16(0x1000,4,65530);ram[65530]=99;
assert(!u_GetMenuString(0x1000,0)&&ram[65530]==99);
strcpy((char*)ram+400,"System");
wr16(0x1000,0,400);wr16(0x1000,2,0x1000);wr16(0x1000,4,333);
wr16(0x1000,6,MF_CHECKED);wr16(0x1000,8,301);wr16(0x1000,10,HMENU_BASE);
assert(u_ModifyMenu(0x1000,0));assert(m.t.it[1].id==333&&m.t.it[1].flags==MF_CHECKED);
assert(!strcmp(m.t.it[1].text,"System")&&m.t.it[1].parent==0);
memset(ram+400,'x',30);wr16(0x1000,8,333);
assert(!u_ModifyMenu(0x1000,0)&&!strcmp(m.t.it[1].text,"System"));
wr16(0x1000,6,MF_POPUP);assert(!u_ModifyMenu(0x1000,0));
wr16(0x1000,0,0);wr16(0x1000,2,333);wr16(0x1000,4,HMENU_BASE);
assert(u_GetMenuState(0x1000,0)==MF_CHECKED);
wr16(0x1000,2,999);assert(u_GetMenuState(0x1000,0)==0xffff);
wr16(0x1000,0,MF_BYPOSITION);wr16(0x1000,2,0);
assert(u_GetMenuState(0x1000,0)==(MF_POPUP | 0x200));
/* Exercise AppendMenu's reallocation with a stable popup index and an
 * existing generated MDI tail. New ordinary item must precede the tail. */
{
 struct menu *menu=calloc(1,sizeof(*menu)+3*(sizeof(*items)+6*sizeof(i16)));
 assert(menu);
 menu->used=1;menu->capacity=menu->t.n=3;menu->mdi_count=1;
 menu->t.it=(struct menu_item*)(menu+1);
 memcpy(menu->t.it,items,sizeof(items));
 menu->x0=(i16*)(menu->t.it+3);menu->x0[0]=5;
 menus[0]=menu;pop.open=1;pop.mi=0;
 strcpy((char*)ram+400,"&Clock");
 wr16(0x1000,0,400);wr16(0x1000,2,0x1000);wr16(0x1000,4,777);
 wr16(0x1000,6,MF_CHECKED);wr16(0x1000,8,HMENU_BASE+2);
 alloc_attempts=0;
 assert(u_AppendMenu(0x1000,0));
 menu=menus[0];
 assert(closes==1&&menu->t.n==4&&menu->capacity==5&&menu->mdi_count==1);
 assert(alloc_attempts==1&&alloc_sizes[0]==sizeof(*menu)+5*(sizeof(*items)+6*sizeof(i16)));
 assert(menu->t.it[0].flags==MF_POPUP&&menu->t.it[2].parent==0);
 assert(menu->t.it[2].id==777&&menu->t.it[2].flags==MF_CHECKED);
 assert(!strcmp(menu->t.it[2].text,"&Clock")&&menu->t.it[3].flags==MF_SEPARATOR);
 wr16(0x1000,6,MF_POPUP);assert(!u_AppendMenu(0x1000,0));
 assert(menus[0]==menu&&menu->t.n==4);
 ram[0xffff]=1;wr16(0x1000,6,0);wr16(0x1000,0,0xffff);assert(!u_AppendMenu(0x1000,0));
 wr16(0x1000,6,MF_SEPARATOR);assert(u_AppendMenu(0x1000,0));
 assert(menus[0]==menu&&alloc_attempts==1);
 menu=menus[0];assert(menu->t.n==5&&menu->t.it[3].flags==MF_SEPARATOR);
 wr16(0x1000,0,HMENU_BASE+2);assert(u_GetMenuItemCount(0x1000,0)==4);
 /* Existing generated row is still owned by MDI, never moved into the app tail. */
 wr16(0x1000,0,MF_BYPOSITION);wr16(0x1000,2,3);wr16(0x1000,4,HMENU_BASE+2);
 assert(!u_DeleteMenu(0x1000,0));
 wr16(0x1000,2,1);assert(u_DeleteMenu(0x1000,0));
 assert(menu->t.n==4&&menu->mdi_count==1&&menu->t.it[3].flags==MF_SEPARATOR);
 /* ChangeMenu's APPEND operation has no position to interpret.
  * The old API accepts MF_BYPOSITION here without reinterpreting pos.
  * Preserve the existing MDI tail, stable popup token and string flags. */
 strcpy((char*)ram+400,"&Recent");
 wr16(0x1000,0,0x0100|MF_BYPOSITION|MF_CHECKED);
 wr16(0x1000,2,778);wr16(0x1000,4,400);wr16(0x1000,6,0x1000);
 wr16(0x1000,8,31415);wr16(0x1000,10,HMENU_BASE+2);
 assert(u_ChangeMenu(0x1000,0));
 menu=menus[0];
 assert(menu->t.n==5&&menu->mdi_count==1&&menu->t.it[3].id==778);
 assert(menu->t.it[3].flags==MF_CHECKED&&menu->t.it[3].parent==0&&
        !strcmp(menu->t.it[3].text,"&Recent")&&menu->t.it[4].flags==MF_SEPARATOR);
 /* Unsupported popup and invalid bitmap handles refuse before mutation. */
 wr16(0x1000,0,0x0100|MF_BYPOSITION|MF_POPUP);
 assert(!u_ChangeMenu(0x1000,0)&&menus[0]==menu&&menu->t.n==5);
 wr16(0x1000,0,0x0100|MF_BYPOSITION|4);
 assert(!u_ChangeMenu(0x1000,0)&&menus[0]==menu&&menu->t.n==5);
 wr16(0x1000,0,0x0100|MF_BYPOSITION|MF_SEPARATOR);
 assert(u_ChangeMenu(0x1000,0));
 menu=menus[0];assert(menu->t.n==6&&menu->mdi_count==1&&
        menu->t.it[4].flags==MF_SEPARATOR&&menu->t.it[5].flags==MF_SEPARATOR);
 menu->used=0;assert(u_GetMenuItemCount(0x1000,0)==0xffff);menu->used=1;
 free(menu);
}
/* Spare-growth refusal falls back to exact capacity without dropping
 * the old menu. Both failures leave pointers/items/IDs unchanged. */
{
 size_t unit=sizeof(*items)+6*sizeof(i16);
 struct menu *menu=calloc(1,sizeof(*menu)+3*unit),*old;
 assert(menu);menu->used=MENU_ROOT_LIVE;menu->capacity=menu->t.n=3;
 menu->t.it=(struct menu_item*)(menu+1);menu->x0=(i16*)(menu->t.it+3);
 memcpy(menu->t.it,items,sizeof(items));menus[0]=menu;
 strcpy((char*)ram+400,"New item");
 alloc_attempts=0;alloc_failures=1;
 assert(insert_menu(HMENU_BASE+2,0,MF_BYPOSITION,701,0x1000,400,0));
 menu=menus[0];assert(alloc_attempts==2&&alloc_sizes[0]==sizeof(*menu)+5*unit&&alloc_sizes[1]==sizeof(*menu)+4*unit);
 assert(menu->capacity==4&&menu->t.n==4&&menu->t.it[1].id==701);
 old=menu;alloc_attempts=0;alloc_failures=2;
 assert(!insert_menu(HMENU_BASE+2,0,MF_BYPOSITION,702,0x1000,400,0));
 assert(alloc_attempts==2&&menus[0]==old&&old->t.n==4&&old->capacity==4&&old->t.it[1].id==701);
 alloc_attempts=0;
 assert(insert_menu(HMENU_BASE+2,0,MF_BYPOSITION,702,0x1000,400,0));
 menu=menus[0];assert(menu->t.n==5&&menu->capacity==6&&alloc_attempts==1);
 assert(insert_menu(HMENU_BASE+2,0,MF_BYPOSITION,703,0x1000,400,0));
 assert(menus[0]==menu&&menu->t.n==6&&alloc_attempts==1&&menu->t.it[1].id==703&&menu->t.it[2].id==702);
 free(menu);
}
{
 int k;size_t unit=sizeof(*items)+6*sizeof(i16);
 struct menu *menu=calloc(1,sizeof(*menu)+127*unit);
 assert(menu);menu->used=MENU_ROOT_LIVE;menu->capacity=menu->t.n=127;
 menu->t.it=(struct menu_item*)(menu+1);menu->x0=(i16*)(menu->t.it+127);
 menu->t.it[0].flags=MF_POPUP;menu->t.it[0].parent=0xff;menu->t.it[0].id=1;
 for(k=1;k<127;k++){menu->t.it[k].id=k+100;menu->t.it[k].parent=0;}
 menus[0]=menu;alloc_attempts=0;
 assert(insert_menu(HMENU_BASE+2,0,MF_BYPOSITION,799,0x1000,400,0));
 menu=menus[0];assert(menu->t.n==128&&menu->capacity==128&&alloc_attempts==1);
 assert(alloc_sizes[0]==sizeof(*menu)+128*unit);
 assert(!insert_menu(HMENU_BASE+2,0,MF_BYPOSITION,800,0x1000,400,0));
 assert(menus[0]==menu&&menu->t.n==128&&alloc_attempts==1&&menu->t.it[1].id==799);
 free(menu);
}
/* Retained roots use only the original slot and token, but are not part
 * of the visible bar's command lookup or destroyed-parent handles. */
{
 struct menu m2={0};struct menu_item a[7]={0};i16 x[7]={0};int sub;
 menus[0]=&m2;m2.used=MENU_ROOT_LIVE;m2.t.n=7;m2.t.it=a;m2.x0=x;
 a[0].parent=0xff;a[0].flags=MF_POPUP;a[0].id=1;
 a[1].parent=0;a[1].id=11;strcpy(a[1].text,"Keep");
 a[2].parent=0;a[2].flags=MF_POPUP;a[2].id=3;
 a[3].parent=2;a[3].id=22;strcpy(a[3].text,"Nested");
 a[4].parent=0xff;a[4].flags=MF_POPUP;a[4].id=5;
 a[5].parent=4;a[5].id=33;
 a[6].parent=2;a[6].id=55;m2.mdi_count=1;
 wr16(0x1000,0,MF_BYPOSITION);wr16(0x1000,2,1);wr16(0x1000,4,HMENU_BASE+2);
 assert(!u_RemoveMenu(0x1000,0)&&a[2].parent==0); /* generated descendant remains owned */
 m2.t.n=6;m2.mdi_count=0;
 wr16(0x1000,0,MF_BYPOSITION|MF_BITMAP);assert(!u_RemoveMenu(0x1000,0));
 wr16(0x1000,0,MF_BYPOSITION);assert(u_RemoveMenu(0x1000,0));
 assert(m2.used==(MENU_ROOT_LIVE|MENU_RETAINED)&&a[2].parent==MENU_DETACHED);
 {struct menu *mm;assert(!find_item(HMENU_BASE,22,0,&mm));}
 {struct menu *mm;assert(find_item(HMENU_BASE+6,22,0,&mm)&&mm==&m2);}
 wr16(0x1000,0,MF_BYPOSITION);wr16(0x1000,2,1);wr16(0x1000,4,HMENU_BASE);
 assert(u_DeleteMenu(0x1000,0)&&m2.t.n==4&&!menu_of(HMENU_BASE+10,&sub));
 assert(menu_of(HMENU_BASE+6,&sub)==&m2&&sub==2);
 menu_free(HMENU_BASE);
 assert(m2.used==MENU_RETAINED&&!menu_of(HMENU_BASE,&sub)&&!menu_of(HMENU_BASE+2,&sub));
 assert(menu_of(HMENU_BASE+6,&sub)==&m2&&sub==2);
}
puts("Raw menu strings, id/position lookup, truncation, terminators, far bounds and retained ownership passed");return 0;
}
"""
with tempfile.TemporaryDirectory() as td:
    p=pathlib.Path(td);(p/'test.c').write_text(pre+''.join(func(n) for n in ['popup_index','menu_popup_handle','menu_descendant','menu_of','menu_free','menu_position','find_item','u_HiliteMenuItem','u_GetMenuString','close_menu_edit','menu_bitmap_ok','modify_menu','u_ModifyMenu','u_GetMenuState','u_GetMenuItemCount','insert_menu','append_menu','u_AppendMenu','u_InsertMenu','delete_menu','u_DeleteMenu','u_RemoveMenu','u_ChangeMenu','u_GetSubMenu'])+test)
    subprocess.run(['cc','-DW16_HOST','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-no-pie','-I'+str(root/'src'),str(p/'test.c'),'-o',str(p/'test')],check=True)
    subprocess.run([str(p/'test')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
