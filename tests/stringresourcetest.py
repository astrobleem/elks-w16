#!/usr/bin/env python3
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'src/ne.c').read_text()
a = source.index('int ne_load_string(')
b = source.index('\n}', a) + 2
code = r'''
#include "w16.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static u8 file[2300];
static u16 count, fail;
int ne_res_find(struct ne_module *m, u16 type, const char *name, u16 id, u32 *off, u16 *len)
{
 (void)m;(void)name;
 if(type!=RT_STRING || id!=3)return -1;
 *off=5;*len=count;return 0;
}
int ne_read(struct ne_module *m,u32 off,void *out,u16 n)
{
 (void)m;
 assert(off>=5 && off+n<=(u32)5+count);
 if(fail && off==fail)return -1;
 memcpy(out,file+off,n);return 0;
}
''' + source[a:b] + r'''
int main(void)
{
 u16 k,p=5;char text[65];struct ne_module m;
 for(k=0;k<16;k++){
  file[p++]=128;memset(file+p,'A'+k,128);p+=128;
 }
 count=p-5;
 assert(ne_load_string(&m,32,text,sizeof(text))==64&&text[0]=='A'&&text[64]==0);
 assert(ne_load_string(&m,33,text,sizeof(text))==64&&text[0]=='B'&&text[63]=='B');
 assert(ne_load_string(&m,41,text,sizeof(text))==64&&text[0]=='J'&&text[63]=='J');
 assert(ne_load_string(&m,47,text,1)==0&&!text[0]);
 assert(ne_load_string(&m,47,text,sizeof(text))==64&&text[0]=='P');
 fail=5+9*129+1;assert(ne_load_string(&m,41,text,sizeof(text))==-1&&!text[0]);fail=0;
 count=9*129+3;assert(ne_load_string(&m,41,text,sizeof(text))==-1&&!text[0]);
 assert(ne_load_string(&m,16,text,sizeof(text))==-1&&!text[0]);
 puts("Win16 string table: late entries, cache boundary, short blocks and failed reads passed");
 return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    p = Path(d)
    (p / 'test.c').write_text(code)
    subprocess.run(['cc','-DW16_HOST','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',
                    '-no-pie','-I'+str(root/'src'),str(p/'test.c'),'-o',str(p/'test')], check=True)
    subprocess.run([str(p/'test')], env=dict(os.environ, ASAN_OPTIONS='detect_leaks=0'), check=True)
