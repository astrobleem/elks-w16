#!/usr/bin/env python3
"""The optional profile really removes bindings and never patches a guest."""
import importlib.util
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("api_profile", root / "scripts/build-api-profile.py")
profile = importlib.util.module_from_spec(spec)
spec.loader.exec_module(profile)
os.environ["ASAN_OPTIONS"] = "detect_leaks=0"
hello = root / "test/hello16/HELLO16.EXE"
dialog = root / "test/dlgtest/DLGTEST.EXE"
full = root / "src/w16host"
h0 = hello.read_bytes()
d0 = dialog.read_bytes()
known = profile.collect_apis(full, [hello])
other = profile.collect_apis(full, [dialog])
assert known and other - known
source = (root / "src/api.c").read_text()
for changed in (source.replace("{ X, 1,", "{ X, 4,", 1),
                source.replace("H(x_SoundAcquire)", "H(k_GlobalHandle)", 1)):
    assert changed != source
    try:
        profile.project(changed, known)
    except ValueError as exc:
        assert "unrecognized broker-only API initializer" in str(exc)
    else:
        raise AssertionError("unknown broker-only row was accepted")
with tempfile.TemporaryDirectory() as td:
    work = Path(td)
    profile.prepare(work, [hello], False)
    small = work / "src/w16host"
    assert profile.collect_apis(small, [hello]) == known
    refused = subprocess.run([str(small), str(dialog)], capture_output=True, text=True)
    assert refused.returncode == 13 and "unsupported import" in refused.stderr
    assert "live allocations after free 0" in refused.stdout
    assert "api_stub_capacity" in (work / "src/api.c").read_text()
    assert "{ X," not in (work / "src/api.c").read_text()
    assert "W16_API_SLOTS" in (work / "src/api-slots.h").read_text()
    assert hello.read_bytes() == h0 and dialog.read_bytes() == d0
print("API profile: exact strict imports and relocation, omitted API refusal, untouched guest binaries passed")
