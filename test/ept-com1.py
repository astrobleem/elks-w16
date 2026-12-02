"""Exercise the real Nano-X mouse open logic without opening host devices."""
import errno
import os
from pathlib import Path
import subprocess
import sys
import tempfile

REV = 'ac1063aec73d341db04d5f08aa8eb601215a69bc'
ROOT = Path(__file__).resolve().parents[1]
MW = Path(sys.argv[1]).resolve()
DRIVER = 'src/drivers/mou_ser.c'
PROBE = r'''
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
static char selected[80];
static int injected_error, opened, exclusive;
static int fake_open(const char *path, int flags, ...) {
    snprintf(selected, sizeof(selected), "%s", path);
    exclusive = (flags & (O_EXCL | O_NONBLOCK | O_NOCTTY)) ==
                (O_EXCL | O_NONBLOCK | O_NOCTTY);
    ++opened;
    if (!injected_error) return 9;
    errno = injected_error;
    return -1;
}
static int fake_get(int fd, struct termios *t) {
    (void) fd;
    memset(t, 0, sizeof(*t));
    return 0;
}
static int fake_set(int fd, int action, const struct termios *t) {
    (void) fd; (void) action; (void) t;
    return 0;
}
void __dprintf(const char *format, ...) { (void) format; }
#define open fake_open
#define tcgetattr fake_get
#define tcsetattr fake_set
#include "mou_ser.c"
int main(int argc, char **argv) {
    int status;
    if (argc != 2) return 2;
    injected_error = atoi(argv[1]);
    status = MOU_Open(NULL);
    printf("%d %d %d %s\n", status, opened, exclusive, selected);
    return 0;
}
'''

def git(*args):
    return subprocess.check_output(['git', '-C', str(MW), *args])


with tempfile.TemporaryDirectory(prefix='w16-com1-') as directory:
    work = Path(directory)
    src = work / DRIVER
    src.parent.mkdir(parents=True)
    src.write_bytes(git('show', f'{REV}:{DRIVER}'))
    archive = git('archive', REV, 'src/include')
    subprocess.run(['tar', '-xf', '-'], input=archive, cwd=work, check=True)
    probe = src.with_name('probe.c')
    probe.write_text(PROBE)
    for name in ('stock', 'private'):
        if name == 'private':
            subprocess.run(['patch', '--batch', '-p1', '-i',
                            str(ROOT/'patches/nanox-ept-com1-optional.patch')],
                           check=True, cwd=work, stdout=subprocess.DEVNULL)
        subprocess.run([os.getenv('CC', 'cc'), '-DELKS=1', '-std=gnu99',
                        '-I'+str(work/'src/include'), str(probe),
                        '-o', str(work/name)], check=True)

    common = {k: v for k, v in os.environ.items() if k not in ('MOUSE_TYPE', 'MOUSE_PORT', 'QEMU')}
    def check(name, config, error, status, port):
        result = subprocess.check_output([str(work/name), str(error)], env=common | config, text=True)
        want = f'{status} {int(bool(port))} {int(bool(port))} {port}\n'
        if want != result:
            raise AssertionError((name, config, error, want, result))

    com1 = '/dev/ttyS0'
    com2 = '/dev/ttyS1'
    exported = {'MOUSE_PORT': com1, 'MOUSE_TYPE': 'ms'}
    check('stock', {}, errno.ENXIO, -1, com1)
    check('stock', {'QEMU': '1'}, errno.ENXIO, -1, com2)
    for config in ({}, exported, {'QEMU': '1'}):
        check('private', config, 0, 9, com1)
        for error in (errno.ENXIO, errno.ENODEV, errno.ENOENT, errno.EBUSY):
            check('private', config, error, -2, com1)
    check('private', {}, errno.EACCES, -1, com1)
    check('private', {'MOUSE_PORT': 'none'}, 0, -2, '')
    check('private', {'MOUSE_PORT': com2}, 0, 9, com2)
    check('private', {'MOUSE_PORT': com2}, errno.ENXIO, -1, com2)
    check('private', {'MOUSE_TYPE': 'logi'}, errno.EBUSY, -1, com1)
    check('private', {'MOUSE_TYPE': 'ps2'}, errno.ENXIO, -1, '/dev/psaux')
    print('23 pinned Nano-X mouse startup cases passed')
