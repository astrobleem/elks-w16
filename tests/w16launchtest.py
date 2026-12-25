#!/usr/bin/env python3
"""Test the installed launcher using isolated mock paths, without a video device."""
import json
import os
import pathlib
import subprocess
import tempfile
import shutil
import sys

low_ram = "--low-ram" in sys.argv

root = pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as temp:
    base = pathlib.Path(temp)
    lib = base / "lib" / "w16"
    lib.mkdir(parents=True)
    bindir = base / "bin"
    bindir.mkdir()
    socket = base / "nxsock"
    probe = base / "probes"

    def executable(path, contents):
        path.write_text(contents)
        path.chmod(0o755)

    mock = '''#!/usr/bin/env python3
import json, os, pathlib, sys
if sys.argv[1:] == ["--video"]:
    with open(os.environ["PROBE_LOG"], "a") as f:
        f.write("probe\\n")
    print(os.environ["DETECTED_MODE"])
else:
    print(json.dumps({"entry": pathlib.Path(sys.argv[0]).name,
                      "args": sys.argv[1:],
                      "mode": os.environ.get("MODE"),
                      "server": os.environ.get("NXSERVER"),
                      "ega": os.environ.get("EGAMODE"),
                      "persist": os.environ.get("NXPERSIST")}))
'''
    for f in (lib / "w16", lib / "w16run", lib / "nx-vga",
              lib / "nano-x", bindir / "nano-x"):
        executable(f, mock)
    (lib / "pinball.exe").touch()
    detector = base / "detector.c"
    detector.write_text(r"""
#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
extern int __real_execve(const char *path,char *const argv[],char *const envp[]);
int __wrap_execve(const char *path,char *const argv[],char *const envp[]) {
    const char *m=getenv("EXEC_TEST");
    if(m && !strcmp(m,"ENOMEM")){errno=ENOMEM;return -1;}
    if(m && !strcmp(m,"EACCES")){errno=EACCES;return -1;}
    if(m && !strcmp(m,"ENOEXEC")){errno=ENOEXEC;return -1;}
    return __real_execve(path,argv,envp);
}
extern ssize_t __real_write(int fd,const void *s,size_t n);
ssize_t __wrap_write(int fd,const void *s,size_t n) {
    const char *m=getenv("WRITE_TEST");
    if(m && !strcmp(m,"zero"))return 0;
    if(m && !strcmp(m,"error")){errno=EIO;return -1;}
    if(m && !strcmp(m,"short") && n>2)n=2;
    return __real_write(fd,s,n);
}
static int mode(const char *s){const char *v=getenv("DETECTED_MODE");return v&&!strcmp(v,s);}
static void probe(const char *s){FILE *f=fopen(getenv("PROBE_LOG"),"a");if(f){fputs(s,f);fclose(f);}}
int protected_mode(void){probe("mode\n");return mode("PROTECTED");}
int tandy_bios(void){probe("display\n");return mode("TANDY");}
int w16_video(void){probe("display\n");return mode("VGA")?2:mode("EGA")?1:mode("CGA")?0:-1;}
""")
    subprocess.run(["cc", "-std=c99", "-Wall", "-Wextra", "-Werror", "-O2", "-D_FORTIFY_SOURCE=2", "-Wl,--wrap=write", "-Wl,--wrap=execve",
                    *(["-DW16_EPT_LOW_RAM"] if low_ram else []),
                    f'-DW16_ROOT="{lib}"', f'-DW16_SOCKET="{socket}"',
                    f'-DW16_HWVGA="{bindir / "nano-x"}"',
                    str(root/"packaging/ept/w16sel.c"), str(detector), "-o", str(bindir/"w16")],check=True)
    shutil.copy2(bindir/"w16",bindir/"pinball")

    def run(args=(), mode=None, detected="VGA", server=None, ega=None,
            persist=None, active=False, cmd="w16", write_mode=None, exec_error=None):
        socket.unlink(missing_ok=True)
        probe.unlink(missing_ok=True)
        if active:
            socket.touch()  # fixture represents an already accessible server
        env = {"PATH": os.environ["PATH"], "HOME": str(base),
               "DETECTED_MODE": detected, "PROBE_LOG": str(probe)}
        for k, v in (("MODE", mode), ("NXSERVER", server), ("EGAMODE", ega),
                     ("NXPERSIST", persist), ("WRITE_TEST", write_mode), ("EXEC_TEST", exec_error)):
            if v is not None:
                env[k] = str(v)
        result = subprocess.run([str(bindir / cmd), *args], env=env,
                                text=True, capture_output=True)
        probes = probe.read_text().splitlines() if probe.exists() else []
        if low_ram:
            assert probes.count("mode") == (0 if args and args[0]=="--help" else 1), (result, probes)
        return result, ("display" if low_ram else "mode") in probes

    def successful(result, expected_probe, **expected):
        p, probed = result
        assert p.returncode == 0, p.stderr
        assert probed == expected_probe, (p.stdout, probed)
        actual = json.loads(p.stdout)
        assert actual == expected, (actual, expected)

    successful(run(detected="VGA"), True, entry="w16run", args=[], mode="VGA",
               server=str(lib/"nx-vga"), ega=None, persist="0")
    successful(run(detected="EGA"), True, entry="w16run", args=[], mode="EGA",
               server=str(lib/"nx-vga"), ega="1", persist="0")
    successful(run(detected="CGA"), True, entry="w16run", args=[], mode="CGA",
               server=str(lib/"nano-x"), ega=None, persist="0")
    successful(run(["/folder/my program.exe", "a;b"], mode="VGA", ega="1"),
               False, entry="w16", args=["/folder/my program.exe", "a;b"],
               mode="VGA", server=str(lib/"nx-vga"), ega=None, persist="0")
    successful(run(mode="EGA", persist="1"), False, entry="w16run", args=[],
               mode="EGA", server=str(lib/"nx-vga"), ega="1", persist="1")
    successful(run(mode="HWVGA"), False, entry="w16run", args=[], mode="HWVGA",
               server=str(bindir/"nano-x"), ega=None, persist="0")
    successful(run(mode="TANDY", server=bindir/"nano-x"), False,
               entry="w16run", args=[], mode="TANDY", server=str(bindir/"nano-x"),
               ega=None, persist="0")
    successful(run(mode="EGA", active=True, persist="1"), False,
               entry="w16run", args=[], mode="EGA", server=None, ega=None,
               persist="1")
    successful(run(["app.exe"], active=True, server=base/"missing", mode="CGA"),
               False, entry="w16", args=["app.exe"], mode="CGA",
               server=str(base/"missing"), ega=None, persist=None)
    successful(run(cmd="pinball", mode="VGA"), False, entry="w16",
               args=[str(lib/"pinball.exe")], mode="VGA", server=str(lib/"nx-vga"),
               ega=None, persist="0")
    for mode in ("TANDY", "PCJR", "invalid"):
        p, probed = run(mode=mode)
        assert p.returncode != 0 and not probed and not p.stdout, (mode, p)
    executable(lib/"nx-tandy",mock)
    successful(run(detected="TANDY"),True,entry="w16run",args=[],mode="TANDY",server=str(lib/"nx-tandy"),ega=None,persist="0")
    successful(run(mode="TANDY",cmd="pinball",args=["arg with spaces","a;b"]),False,entry="w16",args=[str(lib/"pinball.exe"),"arg with spaces","a;b"],mode="TANDY",server=str(lib/"nx-tandy"),ega=None,persist="0")
    successful(run(mode="TANDY",active=True,server=base/"missing",ega="1",persist="1"),False,entry="w16run",args=[],mode="TANDY",server=str(base/"missing"),ega="1",persist="1")
    for choice in (({}, {"mode":"HWVGA"}, {"mode":"VGA"},
                   {"server":bindir/"nano-x"}, {"active":True},
                   {"active":True,"server":bindir/"nano-x"},
                   {"cmd":"pinball"}, {"cmd":"pinball","mode":"HWVGA"},
                   {"args":["app.exe"],"mode":"HWVGA"}) if low_ram else ({},)):
        p, probed = run(detected="PROTECTED", **choice)
        assert p.returncode != 0 and not p.stdout and probed != low_ram, (choice,p)
        if low_ram: assert "real-mode ELKS" in p.stderr, (choice,p)
    p, probed = run(detected="unknown")
    assert p.returncode != 0 and probed and not p.stdout, p
    p, probed = run(server=base/"missing")
    assert p.returncode != 0 and not probed and not p.stdout, p
    p, probed = run(["--help"], detected="unknown")
    assert p.returncode == 0 and not probed and "MODE=VGA|EGA|CGA" in p.stdout and ("net stop" in p.stdout)==low_ram
    p, probed = run(["--help"], cmd="pinball")
    assert p.returncode == 0 and not probed and "Usage: pinball" in p.stdout and ("net stop" in p.stdout)==low_ram
    normal, _ = run(["--help"])
    short, _ = run(["--help"], write_mode="short")
    assert short.returncode == 0 and short.stdout == normal.stdout
    for write_mode in ("zero", "error"):
        p, _ = run(["--help"], write_mode=write_mode)
        assert p.returncode == 0 and not p.stdout
        p, _ = run(mode="invalid", write_mode=write_mode)
        assert p.returncode != 0 and not p.stderr
    for cmd, args, target in (("pinball", [], "w16"), ("w16", [], "w16run"),
                              ("w16", ["app.exe"], "w16")):
        p, probed = run(cmd=cmd, args=args, mode="VGA", exec_error="ENOMEM")
        assert p.returncode == 1 and not probed and not p.stdout
        assert f"cannot execute {lib/target} (error 12)" in p.stderr
        assert ("conventional memory" in p.stderr)==low_ram
        assert ("meminfo -mf" in p.stderr)==low_ram
        assert ("If you can pause networking, net stop" in p.stderr)==low_ram
    for error, number in (("EACCES", 13), ("ENOEXEC", 8)):
        p, probed = run(cmd="pinball", mode="VGA", exec_error=error)
        assert p.returncode == 1 and not p.stdout and not probed
        assert f"cannot execute {lib/'w16'} (error {number})" in p.stderr
        assert "conventional memory" not in p.stderr and "net stop" not in p.stderr
    (lib / "w16").unlink()
    p, probed = run()
    assert p.returncode != 0 and not probed and "runtime" in p.stderr

print("W16 launcher ("+("low-memory mode 4" if low_ram else "default")+"): display, session, launch, refusal, exec-error and write checks passed")
