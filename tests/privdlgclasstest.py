#!/usr/bin/env python3
import os,pathlib,re,subprocess,tempfile
root=pathlib.Path(__file__).resolve().parents[1]
source=(root/'src/user.c').read_text()
m=re.search(r'^static int private_dialog_class\([^;]*?\)\n\{',source,re.M);assert m
start=source.index('{',m.start());end=start+1;depth=1
while depth:
 depth+=(source[end]=='{')-(source[end]=='}');end+=1
helper=source[m.start():end]
pre=r"""
#include "w16.h"
#include <assert.h>
#include <string.h>
#define MAXCLASS 3
#define WS_CHILD 0x40000000UL
struct wclass {u8 used;char name[24];u16 procoff,procseg,hinst,cbwndextra;char menu[16];};
static struct wclass classes[MAXCLASS];
u16 task_callback_instance(u16 s,u16 o){return s==0x2000&&o==0x40?0x3000:0;}
"""
test=r"""
int main(void){
 struct dlg_tmpl t={0};struct wclass *c=&classes[1];
 strcpy(t.clsname,"private");strcpy(c->name,"Private");c->used=1;c->hinst=0x3000;c->cbwndextra=30;c->procseg=0x2000;c->procoff=0x40;
 assert(private_dialog_class(&t,0,0,0x3000,1)==1);
 assert(private_dialog_class(&t,0,0,0x3000,0)<0);
 assert(private_dialog_class(&t,1,0,0x3000,1)<0);
 assert(private_dialog_class(&t,0,1,0x3000,1)<0);
 assert(private_dialog_class(&t,0,0,0,1)<0);
 assert(private_dialog_class(&t,0,0,0x3001,1)<0);
 c->used=0;assert(private_dialog_class(&t,0,0,0x3000,1)<0);c->used=1;
 c->cbwndextra=29;assert(private_dialog_class(&t,0,0,0x3000,1)<0);c->cbwndextra=30;
 c->procoff=0x41;assert(private_dialog_class(&t,0,0,0x3000,1)<0);c->procoff=0x40;
 c->menu[0]='M';assert(private_dialog_class(&t,0,0,0x3000,1)<0);c->menu[0]=0;
 t.menu[0]='M';assert(private_dialog_class(&t,0,0,0x3000,1)<0);t.menu[0]=0;
 t.style=WS_CHILD;assert(private_dialog_class(&t,0,0,0x3000,1)<0);t.style=0;
 strcpy(t.clsname,"#123");assert(private_dialog_class(&t,0,0,0x3000,1)<0);
 strcpy(t.clsname,"PrivateX");assert(private_dialog_class(&t,0,0,0x3000,1)<0);
 strcpy(t.clsname,"Private");assert(private_dialog_class(&t,0,0,0x3000,1)==1);
 return 0;
}
"""
with tempfile.TemporaryDirectory() as td:
 p=pathlib.Path(td);(p/'test.c').write_text(pre+helper+test)
 subprocess.run(['cc','-DW16_HOST','-std=c99','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-no-pie','-I'+str(root/'src'),str(p/'test.c'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'},check=True)
print('Registered private modeless class identity and strict refusal checks passed')
