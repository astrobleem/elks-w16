import os,pathlib,subprocess,tempfile
root=pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
    exe=pathlib.Path(d)/"sfxframe"
    subprocess.run([os.environ.get("CC","cc"),"-DW16_HOST","-O1","-g",
        "-fsanitize=address,undefined","-fno-pie","-no-pie","-I"+str(root/"src"),
        str(root/"tests/sfxframe_test.c"),str(root/"src/mem.c"),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True,env=dict(os.environ,ASAN_OPTIONS="detect_leaks=0"))
