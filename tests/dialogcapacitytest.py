#!/usr/bin/env python3
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = r'''
#include "w16.h"
#include <assert.h>
#include <stdlib.h>
int main(void)
{
    u8 raw[16+34*17]={0};
    u16 i,p=16;
    struct dlg_tmpl *t;
    raw[4]=34;
    for(i=0;i<34;i++,p+=17){
        raw[p+8]=(u8)(i+1);
        raw[p+14]=0x80;
    }
    t=dlg_parse(raw,sizeof(raw));
#if W16_RM_LARGE_WINDOWS
    assert(t && t->nitems==34 && t->item[33].id==34);
    free(t);
    assert(!dlg_parse(raw,sizeof(raw)-1));
#else
    assert(!t);
#endif
    return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    p = Path(d)
    (p/'test.c').write_text(source)
    for mode in (0, 1):
        subprocess.run(['cc', '-DW16_HOST', f'-DW16_RM_LARGE_WINDOWS={mode}',
                        '-Wall','-Wextra','-Werror','-fsanitize=address,undefined',
                        '-no-pie','-I'+str(root/'src'), str(p/'test.c'),
                        str(root/'src/dlgtmpl.c'), '-o', str(p/'probe')], check=True)
        subprocess.run([str(p/'probe')], env=dict(os.environ, ASAN_OPTIONS='detect_leaks=0'), check=True)
print('Large-window dialog profile parses 34 controls; default and truncation checks still reject.')
