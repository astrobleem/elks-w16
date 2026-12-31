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
    "GDI": {100, 123, 125, 126, 127, 159, 160, 175, 176, 162, 163, 372, 440, 441, 442, 443},
}
probe = r'''
#include <stdio.h>
#include "w16.h"
#include "api-slots.h"
int main(void) {
    int i,mod; unsigned ord; char name[64];
    printf("S %d %d\n",api_count,W16_API_SLOTS);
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
    rows=[x.split()[1:] for x in lines if x.startswith("A ")]
    counts=[list(map(int,x.split()[1:])) for x in lines if x.startswith("S ")]
    assert counts==[[len(rows),len(rows)]],counts
    return rows, [list(map(int,x.split()[1:])) for x in lines if x.startswith("L ")]

with tempfile.TemporaryDirectory() as tmp:
    work=Path(tmp)
    (work/"probe.c").write_text(probe)
    def compile_probe(small,region=0):
        name=work/(("small" if small else "full")+str(region))
        subprocess.run(["cc","-O1","-g","-DW16_HOST",f"-DW16_SMALL={small}",f"-DW16_RM_CLIP={region}",
                        "-fsanitize=address,undefined","-fno-pie","-no-pie",
                        "-I"+str(root/"src"),str(work/"probe.c"),str(root/"src/api.c"),
                        "-o",str(name)],check=True)
        return name
    full=compile_probe(0);small=compile_probe(1)
    full_rows,_=table(full);small_rows,_=table(small)
    def drop(row):
        return int(row[2]) in omitted.get(row[1],())
    dropped=[row for row in full_rows if drop(row)]
    assert len(dropped)==33 and small_rows==[r for r in full_rows if not drop(r)]
    queries="".join(f"{r[0]} {r[2]} {r[3]}\n" for r in dropped)
    _,full_lookup=table(full,queries);_,small_lookup=table(small,queries)
    assert len(full_lookup)==len(small_lookup)==33
    assert all(min(row)>=0 for row in full_lookup)
    assert all(row==[-1]*4 for row in small_lookup)
    assert len(full_rows)==433 and len(small_rows)==400
    region_full=compile_probe(0,1);region_small=compile_probe(1,1)
    rfull,_=table(region_full);rsmall,_=table(region_small)
    assert len(rfull)==437 and len(rsmall)==404
    assert rsmall==[r for r in rfull if not drop(r)]
    for exe,rows in ((full,full_rows),(small,small_rows),(region_full,rfull),(region_small,rsmall)):
        audio=[r for r in rows if r[1]=="W16SFX"]
        assert [(int(r[2]),r[3],int(r[4]),int(r[5])) for r in audio]==[(1,"Acquire",0,0),(2,"Frame",4,0),(3,"Release",0,0)]
        _,lookup=table(exe,"".join(f"{r[0]} {r[2]} {r[3]}\n" for r in audio))
        assert len(lookup)==3 and all(min(r)>=0 for r in lookup)
        adjust=[r for r in rows if r[1]=="USER" and int(r[2])==102]
        assert len(adjust)==1 and adjust[0][3:6]==["AdjustWindowRect","10","0"]
        _,lookup=table(exe,f"{adjust[0][0]} 102 AdjustWindowRect\n")
        assert len(lookup)==1 and min(lookup[0])>=0
        own=[r for r in rows if (r[1],int(r[2])) in (("USER",129),("KERNEL",21))]
        assert [(r[1],int(r[2]),r[3],int(r[4]),int(r[5])) for r in own]==[
            ("USER",129,"GetClassWord",4,0),("KERNEL",21,"GlobalHandle",2,0)]
        _,lookup=table(exe,"".join(f"{r[0]} {r[2]} {r[3]}\n" for r in own))
        assert len(lookup)==2 and all(min(r)>=0 for r in lookup)
        viewers=[r for r in rows if r[1]=="USER" and int(r[2]) in (147,148,149)]
        assert [(int(r[2]),r[3],int(r[4]),int(r[5])) for r in viewers]==[
            (147,"SetClipboardViewer",2,0),(148,"GetClipboardViewer",0,0),(149,"ChangeClipboardChain",4,0)]
        added=[r for r in rows if r[1]=="USER" and int(r[2]) in (239,412)]
        assert [(int(r[2]),r[3],int(r[4]),int(r[5])) for r in added]==[(239,"DialogBoxParam",16,0),(412,"RemoveMenu",6,0)]
        kernel=next(r[0] for r in rows if r[1]=="KERNEL")
        _,lookups=table(exe,"".join(f"{r[0]} {r[2]} {r[3]}\n" for r in viewers)+f"{kernel} 77 Reserved1\n")
        assert all(min(r)>=0 for r in lookups[:3]) and lookups[3]==[-1]*4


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
                   "userstate/USERSTAT.EXE","clipview/CLIPVIEW.EXE","delayclp/DELAYCLP.EXE","taskenum/TASKENUM.EXE","doserr/DOSERR.EXE",
                   "settext/SETTEXT.EXE"):
        check(loader,sample,0)
    for sample in ("metarec/METATEST.EXE","metabit/METABIT.EXE","nativeovl/OVLTEST.EXE"):
        check(loader,sample,13)
        check(loader,sample,13,("-u",))
    loader=host("full")
    check(loader,"metarec/METATEST.EXE",0)
    check(loader,"metabit/METABIT.EXE",0)
    check(loader,"clipview/CLIPVIEW.EXE",0)
    check(loader,"delayclp/DELAYCLP.EXE",0)
    lean=host("lean")
    for sample in ("metarec/METATEST.EXE","metabit/METABIT.EXE","clipview/CLIPVIEW.EXE","delayclp/DELAYCLP.EXE","nativeovl/OVLTEST.EXE","assetovl/ASSETQA.EXE","ordapi/ORDAPI.EXE"):
        check(lean,sample,0)
    check(host("small"),"nativeovl/OVLTEST.EXE",13)

print(f"SMALL: {len(full_rows)} -> {len(small_rows)} table rows, 33 omitted APIs absent by name and ordinal even with diagnostics, 12 ordinary NE samples, exact full/SMALL and region stub counts, full/lean/small switch and strict refusal passed")
