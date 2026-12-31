#!/usr/bin/env python3
"""Boot each actual staged EPT package; require Pinball input, frame and exit proof."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import struct
import subprocess
import sys
import tempfile
import time
import traceback

from PIL import Image, ImageChops

FILES = ('bin/pinball', 'bin/w16', 'lib/w16/w16', 'lib/w16/w16run',
         'lib/w16/nano-x', 'lib/w16/nx-vga', 'lib/w16/nx-tandy', 'lib/w16/pinball.exe')
RC = '''#!/bin/sh
export PATH=/bin HOME=/root MOUSE_PORT=/dev/ttyS1 MOUSE_TYPE=ms CONSOLE=/dev/tty1 MODE=VGA
unset NXSERVER
unset NXPERSIST
cd /root
exec >/dev/ttyS0 2>&1
echo PIN_BEFORE
meminfo -mf
ps
echo PIN_START
/bin/pinball
r=$?
echo PIN_RC=$r
echo PIN_AFTER
meminfo -mf
ps
sync
echo PIN_DONE
shutdown -p
'''


def stage(args, out, mem):
    raw = args.carrier.read_bytes()
    # ELKS fd/minix raw images have the Minix superblock at offset 1024;
    # otherwise require one bootable MBR partition entirely inside the file.
    magic = struct.unpack_from('<H', raw, 1024+16)[0]
    if magic in (0x137f, 0x138f, 0x2468, 0x2478):
        start, end, boot = 0, len(raw), 'a'
    else:
        if raw[510:512] != b'\x55\xaa' or raw[446] != 0x80:
            raise RuntimeError('carrier is not a Minix disk or bootable MBR image')
        lba, sectors = struct.unpack_from('<II', raw, 454)
        start, end, boot = lba*512, (lba+sectors)*512, 'c'
        if not 0 < start < end <= len(raw):
            raise RuntimeError('invalid carrier MBR extent')
    part = out/'part.img'
    part.write_bytes(raw[start:end])

    stage_log = out/'staging.txt'
    stage_log.write_text(f'carrier bytes={len(raw)} partition={start}:{end} boot={boot} mem={mem} KiB\n')

    def fs(*values):
        command = [str(args.mfs), str(part), *map(str, values)]
        result = subprocess.run(command, capture_output=True, text=True,
                                errors='replace', check=False)
        # mfs can report a missing path to stderr while returning zero.
        # Keep both streams and the result for successful and failed commands.
        details = (f'$ {shlex.join(command)}\nrc={result.returncode}\n'
                   f'stdout:\n{result.stdout}\nstderr:\n{result.stderr}\n')
        with stage_log.open('a') as receipt:
            receipt.write(details)
        if result.returncode:
            raise RuntimeError('mfs staging failed:\n'+details)
        return result

    def verify_directory(path):
        result = fs('ls', '-ld', path)
        fields = result.stdout.strip().split()
        if (result.stderr.strip() or not fields or not fields[0].startswith('d')
                or fields[-1] != path):
            raise RuntimeError(f'mfs did not verify {path} as a directory: '
                               f'{result.stdout!r} {result.stderr!r}')

    fs('stat')
    verify_directory('/lib')
    # ELKS mfs mkdir is idempotent (an existing inode is left unchanged).
    # An ls exit status alone is NOT an existence test, so explicitly mkdir
    # even when a previous ls says status 0 and verify the resulting type.
    fs('ls', '-ld', '/lib/w16')
    fs('mkdir', '/lib/w16')
    verify_directory('/lib/w16')
    for rel in FILES:
        source = args.files/rel
        if not source.is_file():
            raise RuntimeError(f'missing staged package file {source}')
        fs('cp', source, '/'+rel)
        check = out/'verify.tmp'
        fs('extract', '/'+rel, check)
        if check.read_bytes() != source.read_bytes():
            raise RuntimeError(f'guest copy mismatch: {rel}')
        check.unlink()
    rc = out/'rc.sys'
    rc.write_text(RC)
    rc.chmod(0o755)
    bootopts = out/'bootopts'
    # Match the real-mode VGA memory-pressure fixture, without enabling a NIC.
    bootopts.write_text(f'## W16 native test\ndmesg=1\nhma=kernel\nxms=on\nxmsbuf=64\nconsole=ttyS0,19200\nmem={mem}\nne0=off\n')
    fs('cp', rc, '/etc/rc.sys')
    fs('cp', bootopts, '/bootopts')
    fs('stat')
    if part.stat().st_size != end-start:
        raise RuntimeError('mfs changed the staged partition extent')
    img = out/'test.img'
    img.write_bytes(raw[:start]+part.read_bytes()+raw[end:])
    part.unlink()
    return img, boot


def memory(log):
    total = re.search(r'Main\s+\d+/\d+K used,\s*(\d+)K free', log)
    blocks = [int(n) for n in re.findall(r'^\s*[0-9A-Fa-f]+\s+[0-9A-Fa-f]+\s+free\s+(\d+)\s+',
                                         log.split('[Arena 2]', 1)[0], re.M)]
    if not total or not blocks:
        raise RuntimeError('meminfo -mf output missing')
    return int(total.group(1)), max(blocks)


def changed(a, b, box):
    diff = ImageChops.difference(a.crop(box), b.crop(box))
    r, g, b = diff.split()
    nonzero = ImageChops.lighter(ImageChops.lighter(r, g), b)
    return diff.width * diff.height - nonzero.histogram()[0]


def run(args, root, name, mem, reduced):
    out = root/name
    out.mkdir()
    try:
        run_case(args, out, name, mem, reduced)
    except Exception:
        # Retained even when staging fails before QEMU starts.
        (out/'failure.txt').write_text(traceback.format_exc())
        raise


def run_case(args, out, name, mem, reduced):
    img, boot = stage(args, out, mem)
    # Select the actual pinned game's known flipper color; do not weaken
    # the pixel witness to accept arbitrary palette changes.
    pin_sha=hashlib.sha256((args.files/'lib/w16/pinball.exe').read_bytes()).hexdigest()
    modern=pin_sha in (
        '09d249a81270caa00373adb5dcadaa112cb3eec6367d8fe0622bd16b4e7a2864',
        '1c64c4240b4772e99b9311768e5458e97cc767c11feb8336afacd99ed9059622',
    )
    blade_color=(255,255,255) if modern else (87,255,87)
    immutable = hashlib.sha256(img.read_bytes()).digest()
    serial = out/'guest.txt'
    command = [str(args.qemu)]
    if args.bios_dir:
        command += ['-L', str(args.bios_dir), '-bios', str(args.bios_dir/'bios-256k.bin')]
    command += ['-machine', 'pc,accel=tcg', '-cpu', '486', '-m', '8', '-boot', boot,
                '-display', 'none', '-monitor', 'none', '-qmp', 'stdio',
                '-serial', 'file:'+str(serial), '-serial', 'msmouse', '-no-reboot',
                '-drive', f'file={img},format=raw,if={"floppy" if boot=="a" else "ide"},snapshot=on',
                '-nic', 'none']
    env = dict(os.environ, QEMU_AUDIO_DRV='none')
    with (out/'qemu.txt').open('wb') as err:
        q = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                             stderr=err, text=True, env=env)

        def req(cmd, arguments=None):
            request = {'execute': cmd}
            if arguments is not None:
                request['arguments'] = arguments
            q.stdin.write(json.dumps(request)+'\n')
            q.stdin.flush()
            for line in q.stdout:
                reply = json.loads(line)
                if 'error' in reply:
                    raise RuntimeError(reply['error'])
                if 'return' in reply:
                    return reply['return']
            raise RuntimeError('QMP disconnected')

        def hmp(cmd):
            reply = req('human-monitor-command', {'command-line': cmd})
            if reply.strip():
                raise RuntimeError(f'QEMU input {cmd}: {reply}')

        def log():
            return serial.read_text(errors='replace') if serial.exists() else ''

        def snap(label):
            ppm = out/(label+'.ppm')
            req('screendump', {'filename': str(ppm)})
            with Image.open(ppm) as im:
                frame = im.convert('RGB')
            ppm.unlink()
            frame.save(out/(label+'.png'))
            if frame.size != (640, 480):
                raise RuntimeError(f'expected VGA 640x480, got {frame.size}')
            return frame

        played = False
        try:
            q.stdout.readline()
            req('qmp_capabilities')
            deadline = time.monotonic()+120
            while time.monotonic() < deadline:
                text = log()
                if 'PIN_DONE' in text or q.poll() is not None:
                    break
                if 'pinball.exe loaded:' in text.lower() and 'PIN_RC=' not in text and not played:
                    # The NE load line precedes first window paint. On a loaded
                    # runner the first paint may take several seconds; require
                    # actual static board and both flippers before sending input.
                    def idle_board(frame):
                        colors = frame.crop((150,66,380,430)).getcolors(256) or []
                        return len(colors) >= 6 and all(
                            sum(frame.getpixel((x,y)) == blade_color
                                for y in range(roi[1],roi[3])
                                for x in range(roi[0],roi[2])) >= 16
                            for roi in ((210,360,255,405),(260,360,320,405)))
                    for _ in range(90):
                        time.sleep(.5)
                        if idle_board(snap('ready')):
                            break
                    else:
                        raise RuntimeError('Pinball full playfield was not painted within 45 seconds')
                    # Board title is not enough: focus it, start a real game and
                    # require two independent native framebuffer transformations.
                    hmp('mouse_move -90 0')
                    hmp('mouse_button 1')
                    time.sleep(.1)
                    hmp('mouse_button 0')
                    for _ in range(30):
                        time.sleep(.5)
                        before = snap('before')
                        if idle_board(before):
                            break
                    else:
                        raise RuntimeError('Pinball playfield did not remain visible after focus')
                    hmp('sendkey spc 150')
                    for _ in range(60):
                        time.sleep(.5)
                        started = snap('started')
                        if idle_board(started) and changed(before, started, (390,118,492,180)) >= 40:
                            break
                    else:
                        raise RuntimeError('Space did not start game/change scoreboard')
                    # While the ball waits at the plunger, prove each actual
                    # guest flipper independently with its green line pixels.
                    # Hold until the redraw is observed, not for a fixed delay.
                    for key, roi in [('a',(210,360,255,405)), ('l',(260,360,320,405))]:
                        def green_mask(frame):
                            return {(x,y) for y in range(roi[1],roi[3])
                                    for x in range(roi[0],roi[2])
                                    if frame.getpixel((x,y)) == blade_color}
                        def key_state(down):
                            req('input-send-event', {'events':[{'type':'key','data':{
                                'down':down,'key':{'type':'qcode','data':key}}}]})
                        idle = snap('flipper-'+key+'-idle')
                        expected = green_mask(idle)
                        if len(expected) < 16:
                            raise RuntimeError(f'flipper {key} idle geometry missing')
                        key_state(True)
                        try:
                            for _ in range(24):
                                time.sleep(.35)
                                held = snap('flipper-'+key+'-held')
                                moved = green_mask(held)
                                if len(expected-moved) >= 16 and len(moved-expected) >= 16:
                                    break
                            else:
                                raise RuntimeError(f'flipper {key} did not rise on press')
                        finally:
                            key_state(False)
                        for _ in range(24):
                            time.sleep(.35)
                            released = snap('flipper-'+key+'-released')
                            if green_mask(released) == expected:
                                break
                        else:
                            raise RuntimeError(f'flipper {key} did not return on release')
                    hmp('sendkey spc 800')
                    time.sleep(.3)
                    for i in range(8):
                        time.sleep(.5)
                        frame = snap('play')
                        # Ball travels through right plunger channel; mouse and
                        # flipper differences are outside this witness rectangle.
                        if changed(started, frame, (345,70,373,415)) >= 8:
                            break
                    else:
                        raise RuntimeError('plunge did not move ball in native framebuffer')
                    hmp('sendkey alt-f4 80')
                    played = True
                time.sleep(.2)
            else:
                raise RuntimeError('native Pinball timed out')
            text = log()
            if 'PIN_DONE' not in text or q.wait(timeout=10) != 0:
                raise RuntimeError('guest did not return and shut down cleanly')
            before = memory(text.split('PIN_BEFORE', 1)[1].split('PIN_START', 1)[0])
            after = memory(text.split('PIN_AFTER', 1)[1])
            if before != after:
                raise RuntimeError(f'conventional memory not restored: {before} -> {after}')
            if re.search(r'^\s*\d+\s+.*\s/lib/w16/(?:w16|nx-vga|nano-x)\s',
                         text.split('PIN_AFTER', 1)[1], re.M):
                raise RuntimeError('W16 or Nano-X remained resident')
            if reduced and not 386 <= before[0] <= 398:
                raise RuntimeError(f'not the reduced-memory fixture: {before[0]} KiB')
            if not reduced and before[0] < 420:
                raise RuntimeError(f'not the normal-memory fixture: {before[0]} KiB')
            if played and 'PIN_RC=0' in text and 'program exited with code 0' in text:
                print(f'PASS {args.profile} {name}: {before[0]} KiB free, largest {before[1]} B; start/plunge/flippers/exit, memory restored', flush=True)
            elif (args.profile == 'full' and reduced and not played
                  and 'PIN_RC=1' in text
                  and 'cannot connect to the Nano-X server before loading the program' in text):
                print(f'LIMIT {args.profile} {name}: {before[0]} KiB free, largest {before[1]} B; known clean Nano-X memory refusal, not a gameplay pass', flush=True)
            else:
                raise RuntimeError('unexpected Pinball result; see '+str(serial))
        finally:
            if q.poll() is None:
                try:
                    req('quit')
                except Exception:
                    q.terminate()
                try:
                    q.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    q.kill()
                    q.wait()
            if hashlib.sha256(img.read_bytes()).digest() != immutable:
                raise RuntimeError('QEMU modified the boot image outside snapshot')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--profile', required=True, choices=('full','lean','small'))
    p.add_argument('--files', required=True, type=Path)
    p.add_argument('--carrier', required=True, type=Path)
    p.add_argument('--mfs', required=True, type=Path)
    p.add_argument('--qemu', type=Path, default=Path('qemu-system-i386'))
    p.add_argument('--bios-dir', type=Path)
    p.add_argument('--output', required=True, type=Path)
    p.add_argument('--normal-mem', type=int, default=638)
    p.add_argument('--low-mem', type=int, default=598)
    args = p.parse_args()
    if not args.carrier.is_file() or not 2048 <= args.carrier.stat().st_size <= 128*1024*1024:
        p.error('carrier must be a regular disposable ELKS image of at most 128 MiB')
    if not args.files.is_dir():
        p.error('files must be a staged EPT package directory')
    args.output.mkdir(parents=True, exist_ok=True)
    cases = ('normal', 'reduced')
    if any((args.output/(args.profile+'-'+name)).exists() for name in cases):
        p.error('choose a fresh output directory for this profile')
    checksum = hashlib.sha256(args.carrier.read_bytes()).digest()
    with tempfile.TemporaryDirectory(prefix=args.profile+'-', dir=args.output) as work:
        work = Path(work)
        try:
            run(args, work, 'normal', args.normal_mem, False)
            run(args, work, 'reduced', args.low_mem, True)
        finally:
            # Keep screenshots, staging/serial/QEMU logs, and failure details
            # even when staging fails. Never retain multi-MB guest images or
            # installed packages in the upload directory.
            for case in work.iterdir():
                if case.is_dir():
                    dest = args.output/(args.profile+'-'+case.name)
                    dest.mkdir(exist_ok=False)
                    for artifact in case.iterdir():
                        if artifact.suffix in ('.png','.txt') or artifact.name in ('bootopts','rc.sys'):
                            (dest/artifact.name).write_bytes(artifact.read_bytes())
            if hashlib.sha256(args.carrier.read_bytes()).digest() != checksum:
                raise RuntimeError('source carrier modified')


if __name__ == '__main__':
    main()
