"""Exercise the real launcher using the nxselect one-line output contract."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix="w16-browse-") as work:
    work = Path(work)
    launcher, picker, runtime = (work / n for n in ("browse", "nxselect", "w16"))
    subprocess.run([os.getenv("CC", "cc"), "-std=c89", "-Wall", "-Wextra",
                    "-Werror", str(root / "packaging/ept/browse.c"), "-o",
                    str(launcher)], check=True)
    picker.write_text("""#!/bin/sh
[ "$#" = 2 ] && [ "$1" = --ext ] && [ "$2" = exe ] || exit 19
cat "$REPLY"
exit "$PICKER_EXIT"
""")
    runtime.write_text("""#!/bin/sh
[ "$#" = 1 ] || exit 21
printf '%s' "$1" > "$RESULT"
exit 53
""")
    for executable in (picker, runtime):
        executable.chmod(0o755)
    result, reply = work / "result", work / "reply"
    allowed = work / "A space; $character.ExE"
    allowed.touch()
    wrong = work / "wrong.txt"
    wrong.touch()
    folder = work / "folder.EXE"
    folder.mkdir()
    allowed_bytes = os.fsencode(allowed)
    env = dict(os.environ, REPLY=str(reply), RESULT=str(result))
    cases = (
        (allowed_bytes + b"\n", 0, 53),
        (b"[]\n", 0, 0),
        (allowed_bytes + b"\n", 4, 1),
        (allowed_bytes, 0, 1),
        (allowed_bytes + b"\nX\n", 0, 1),
        (allowed_bytes + b"\0\n", 0, 1),
        (b"\n", 0, 1),
        (b"\n[]\n", 0, 1),
        (b"relative.exe\n", 0, 1),
        (b"/" + b"a" * 128 + b".exe\n", 0, 1),
        (os.fsencode(wrong) + b"\n", 0, 1),
        (os.fsencode(folder) + b"\n", 0, 1),
        (os.fsencode(work / "no.exe") + b"\n", 0, 1),
    )
    for data, picker_status, expected in cases:
        reply.write_bytes(data)
        proc = subprocess.run([launcher, runtime, picker],
                              env=dict(env, PICKER_EXIT=str(picker_status)),
                              capture_output=True, timeout=5)
        assert proc.returncode == expected, (data, proc)
        if expected == 53:
            assert result.read_bytes() == allowed_bytes
            result.unlink()
        else:
            assert not result.exists()
    proc = subprocess.run([launcher, runtime, work / "missing-picker"],
                          capture_output=True, timeout=5)
    assert proc.returncode == 1 and not result.exists()
    print("14 W16 Browse launcher checks passed")
