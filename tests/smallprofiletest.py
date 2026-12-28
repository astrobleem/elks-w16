#!/usr/bin/env python3
"""Fixed general API surface, strict omission and incremental profile switch."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
env = dict(os.environ, ASAN_OPTIONS="detect_leaks=0")
omitted = {
    "KERNEL": {154, 164, 168, 138},
    "USER": {447, 451, 445, 462, 463, 464, 170, 460, 461, 408, 459, 456, 455},
    "GDI": {100, 123, 125, 126, 127, 175, 176, 162, 163, 372, 440, 441, 442, 443},
}
probe = r'''
#include <stdio.h>
#include "w16.h"
int main(void) {
    int i,mod; unsigned ord; char name[64];
    for (i=0;i<api_count;i++) {
        const struct api *a=&api_table[i];
        printf("A %u %s %u %s %u %u %u\n",a->mod,w16_modnames[a->mod],
               a->ord,a->name,a->argbytes,a->flags,a->value);
    }
    while(scanf("%d %u %63s",&mod,&ord,name)==3) {
        int a,b,c,d;
        opt_missing=0; a=api_find_ord(mod,ord);b=api_find_name(mod,name);
        opt_missing=1; c=api_find_ord(mod,ord);d=api_find_name(mod,name);
        printf("L %d %d %d %d\n",a,b,c,d);
    }
    return 0;
}
'''
def invoke(exe, args=(), input=None):
    return subprocess.run([str(exe),*map(str,args)], input=input, env=env,
                          capture_output=True,text=True)
def table(exe, input=None):
    proc=invoke(exe,input=input)
    assert proc.returncode==0,proc.stderr
    lines=proc.stdout.splitlines()
    return [x.split()[1:] for x in lines if x.startswith("A ")], [list(map(int,x.split()[1:])) for x in lines if x.startswith("L ")]

with tempfile.TemporaryDirectory() as tmp:
    work=Path(tmp)
    (work/"probe.c").write_text(probe)
    def compile_probe(small):
        name=work/("small" if small else "full")
        subprocess.run(["cc","-O1","-g","-DW16_HOST",f"-DW16_SMALL={small}",
                        "-fsanitize=address,undefined","-fno-pie","-no-pie",
                        "-I"+str(root/"src"),str(work/"probe.c"),str(root/"src/api.c"),
                        "-o",str(name)],check=True)
        return name
    full=compile_probe(0);small=compile_probe(1)
    full_rows,_=table(full);small_rows,_=table(small)
    def drop(row):
        return int(row[2]) in omitted.get(row[1],())
    dropped=[row for row in full_rows if drop(row)]
    assert len(dropped)==31 and small_rows==[r for r in full_rows if not drop(r)]
    queries="".join(f"{r[0]} {r[2]} {r[3]}\n" for r in dropped)
    _,full_lookup=table(full,queries);_,small_lookup=table(small,queries)
    assert len(full_lookup)==len(small_lookup)==31
    assert all(min(row)>=0 for row in full_lookup)
    assert all(row==[-1]*4 for row in small_lookup)

    # Normal host Make entry point; test changes without cleaning in between.
    src=work/"src";src.mkdir()
    for f in (root/"src").iterdir():
        if f.is_file() and (f.name=="Makefile" or f.suffix in (".c",".h",".S")):
            shutil.copyfile(f,src/f.name)
    def host(profile):
        args=["make","-s","-C",str(src),"host",f"W16_PROFILE={profile}"]
        if profile=="lean":args.append("W16_NATIVE_OVL=4")
        subprocess.run(args,check=True,env=env,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        return src/"w16host"
    def check(loader, sample, want, flags=()):
        path=root/"test"/sample
        proc=invoke(loader,[*flags,path])
        assert proc.returncode==want,(sample,flags,proc.returncode,proc.stdout,proc.stderr)
        assert "live allocations after free 0" in proc.stdout,proc.stdout
        if want!=0:
            assert "unsupported import" in proc.stderr,proc.stderr

    loader=host("small")
    for sample in ("dlgtest/DLGTEST.EXE","mbtest/MBTEST.EXE","apimem/APIMEM.EXE",
                   "mixedio/MIXEDIO.EXE","ordapi/ORDAPI.EXE","etotext/ETOTEXT.EXE",
                   "userstate/USERSTAT.EXE","taskenum/TASKENUM.EXE","doserr/DOSERR.EXE",
                   "settext/SETTEXT.EXE"):
        check(loader,sample,0)
    for sample in ("metarec/METATEST.EXE","nativeovl/OVLTEST.EXE"):
        check(loader,sample,13)
        check(loader,sample,13,("-u",))
    check(host("full"),"metarec/METATEST.EXE",0)
    lean=host("lean")
    for sample in ("metarec/METATEST.EXE","nativeovl/OVLTEST.EXE","assetovl/ASSETQA.EXE","ordapi/ORDAPI.EXE"):
        check(lean,sample,0)
    check(host("small"),"nativeovl/OVLTEST.EXE",13)

print(f"SMALL: {len(full_rows)} -> {len(small_rows)} table rows, 31 omitted APIs absent by name and ordinal even with diagnostics, 10 ordinary NE samples, full/lean/small switch and strict refusal passed")
