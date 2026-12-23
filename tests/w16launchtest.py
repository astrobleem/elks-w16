#!/usr/bin/env python3
"""Test the installed launcher using isolated mock paths, without a video device."""
import json
import os
import pathlib
import subprocess
import tempfile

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
    launcher = (root / "packaging/ept/w16").read_text()
    launcher = (launcher.replace("/lib/w16", str(lib))
                .replace("/tmp/nxsock", str(socket))
                .replace("/bin/nano-x", str(bindir / "nano-x")))
    executable(bindir / "w16", launcher)
    pinball = (root / "packaging/ept/pinball").read_text()
    pinball = pinball.replace("/bin/w16", str(bindir/"w16")).replace("/lib/w16", str(lib))
    executable(bindir / "pinball", pinball)

    def run(args=(), mode=None, detected="VGA", server=None, ega=None,
            persist=None, active=False, cmd="w16"):
        socket.unlink(missing_ok=True)
        probe.unlink(missing_ok=True)
        if active:
            socket.touch()  # fixture represents an already accessible server
        env = {"PATH": os.environ["PATH"], "HOME": str(base),
               "DETECTED_MODE": detected, "PROBE_LOG": str(probe)}
        for k, v in (("MODE", mode), ("NXSERVER", server), ("EGAMODE", ega),
                     ("NXPERSIST", persist)):
            if v is not None:
                env[k] = str(v)
        result = subprocess.run([str(bindir / cmd), *args], env=env,
                                text=True, capture_output=True)
        return result, probe.exists()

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
    p, probed = run(detected="unknown")
    assert p.returncode != 0 and probed and not p.stdout, p
    p, probed = run(server=base/"missing")
    assert p.returncode != 0 and not probed and not p.stdout, p
    p, probed = run(["--help"], detected="unknown")
    assert p.returncode == 0 and not probed and "MODE=VGA|EGA|CGA" in p.stdout
    p, probed = run(["--help"], cmd="pinball")
    assert p.returncode == 0 and not probed and "Usage: pinball" in p.stdout
    (lib / "w16").unlink()
    p, probed = run()
    assert p.returncode != 0 and not probed and "runtime" in p.stderr

print("W16 launcher: 18 display-selection, existing-session, direct launch and refusal checks passed")
