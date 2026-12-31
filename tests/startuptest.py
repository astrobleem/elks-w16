#!/usr/bin/env python3
"""Exercise the actual ELKS entry point with instrumented subsystem stubs."""
import os
import pathlib
import subprocess
import tempfile

root = pathlib.Path(__file__).resolve().parents[1]
source = (root / 'src/main.c').read_text()
source = source.split('/* ---------------------------------------------------------------- ELKS */', 1)[1]
source = source.rsplit('#endif', 1)[0].replace('#include "nano-X.h"', '')
stubs = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include "w16.h"
#undef FOFF
#undef FSEG
#define FOFF(x) 0
#define FSEG(x) 0
int opt_verbose, opt_trace, opt_debugport, opt_missing, opt_ready;
int opt_strict_dos, opt_metrics, opt_quit_s;
char opt_dump[40];
u32 w16_t0;
struct ne_module *w16_mod, *w16_aux;
static int connected, pm_routed, pm_graphics;
int w16_pm;
static struct ne_seg segment;
static void event(const char *s) { puts(s); fflush(stdout); }
static int fail(const char *s) {
    const char *f = getenv("FAIL_STAGE");
    return f && !strcmp(f, s);
}
static int stage(const char *s) { event(s); return fail(s) ? 7 : 0; }
void wlog(const char *fmt, ...) { (void)fmt; }
void vlog(const char *fmt, ...) { (void)fmt; }
void e9puts(const char *s) { (void)s; }
u32 now_ms(void) { return 0; }
int w16_cpu_is_nec(void) { return 0; }
void w16_nanox_regparm_abi(void) {}
void w16_pm_init(void) { w16_pm = getenv("TEST_PM") != NULL; }
void w16_graphics_active(int active) {
    if (!w16_pm) return;
    assert(active == connected);
    pm_graphics = active;
    event(active ? "pm_graphics_on" : "pm_graphics_off");
}
int w16_pm_dos21(u16 stack) {
    assert(w16_pm && pm_graphics);
    if (stack) {
        if (stage("pm_route")) return 1;
        pm_routed = 1;
    } else {
        event("pm_unroute");
        pm_routed = 0;
    }
    return 0;
}
int w16_thunk_init(void) { return stage("thunk_init"); }
void w16_thunk_done(void) { event("thunk_done"); }
int GrOpen(void) {
    event(connected ? "reuse" : "connect");
    if (fail("connect")) return -1;
    connected = 1;
    return 3;
}
void GrClose(void) {
    assert(connected); event("close"); connected = 0;
}
static void module_init(struct ne_module *m) {
    memset(m, 0, sizeof(*m)); m->cs = 1; m->dgroup = 0x300; m->seg = &segment;
    m->nmod = 1; strcpy(m->modname[0], "PBRUSH");
}
int ne_open(struct ne_module *m, const char *p) {
    (void)p; module_init(m); return stage("metadata");
}
int ne_open_library(struct ne_module *m, const char *p) {
    (void)p; module_init(m); m->library = 1; return stage("dll_metadata");
}
int ne_reserve_library_heap(struct ne_module *m, u16 n) {
    (void)m; (void)n; return stage("dll_heap");
}
int ne_reserve_program_heap(struct ne_module *m, u16 n) {
    assert(!m->library && !m->loaded && !connected && n==8192);
    return stage("exe_heap");
}
int ne_check_imports(struct ne_module *m) {
    return stage(m->library ? "dll_imports" : "exe_imports");
}
int ne_load(struct ne_module *m) {
    assert(connected || getenv("CHECK_ONLY"));
    m->loaded = 1; return stage(m->library ? "dll_load" : "exe_load");
}
int ne_pm_seal(struct ne_module *m) {
    assert(w16_pm && pm_graphics && m->loaded);
    return stage("pm_seal");
}
int ne_bind_library(struct ne_module *m, u16 i, struct ne_module *d) {
    (void)m; (void)i; (void)d; return stage("bind");
}
int task_setup(struct ne_module *m, const char *p, int n, char **a) {
    (void)m; (void)p; (void)n; (void)a; return stage("task");
}
void ne_free(struct ne_module *m) {
    /* The real loader accepts cleanup of initialized or unopened slots. */
    if (m->fd == -1 && !m->loaded) return;
    event(m->library ? "free_dll" : "free_exe"); m->loaded = 0; m->fd = -1;
}
const char *ne_errstr(int e) { (void)e; return "injected"; }
int user_init(void) { event("user_init"); assert(GrOpen() >= 0); return fail("user_init"); }
void user_shutdown(void) { event("user_shutdown"); GrClose(); }
/* This fixture exercises a standalone task (no -T and no shared launcher).
 * Replies/finish are therefore no-ops; attaching still owns a router. */
static int router_attached, router_left;
u16 task_image_sp(void) { assert(0); return 0; }
int launch_prepare(u16 sp) { (void)sp; assert(0); return 0; }
int launch_attach(u16 ss) {
    (void)ss; assert(connected && !router_attached); router_attached = 1; return 0;
}
void launch_reply(u16 result) { (void)result; }
u16 launch_error(int e) { (void)e; return 11; }
void launch_finish(void) { assert(!router_attached); }
/* No shared session was opened by the standalone fixture. */
void session_shutdown(void) {}
void launch_poll(void) { assert(0); }
void int21_router_leave(void) { assert(router_attached); router_left = 1; }
int int21_router_close(void) {
    if (w16_pm) { assert(!pm_routed && !pm_graphics); return 0; }
    assert(router_attached && router_left && !connected);
    router_attached = 0; return 0;
}
void w16_sound_shutdown(void) {
    /* Audio is silenced before graphics/session teardown, and after the
     * active task's DOS route has been released. */
    assert(connected);
    if (w16_pm) assert(!pm_routed && pm_graphics);
    else assert(router_attached && router_left);
    event("sound_shutdown");
}
void dos_init(void) { event("dos_init"); }
void kernel_shutdown(void) { event("kernel_shutdown"); }
u32 w16_getvect(u16 v) { (void)v; return 0; }
void w16_setvect(u16 v, u16 o, u16 s) { (void)v; (void)o; (void)s; }
void w16_int21(void) {}
u16 w16_init16(const u16 *r) { (void)r; event("dll_init"); return fail("dll_init") ? 7 : 1; }
u16 w16_start16(const u16 *r) { (void)r; assert(!w16_pm || pm_routed); event("run"); return 0; }
/* A host main return also exits successfully, so record explicit libc exit
 * separately. This checks the selected teardown path, not ELKS CRT execution. */
static void test_exit(int status) __attribute__((noreturn));
static void test_exit(int status) {
    printf("libc_exit:%d\n", status); fflush(stdout); exit(status);
}
#define exit test_exit
'''

with tempfile.TemporaryDirectory() as tmp:
    c = pathlib.Path(tmp) / 'startup.c'
    exe = pathlib.Path(tmp) / 'startup'
    c.write_text(stubs + source)
    subprocess.run(['gcc', '-DW16_HOST', '-I' + str(root / 'src'),
                    '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                    '-fno-pie', '-no-pie', str(c), '-o', str(exe)], check=True)

    def run(failure='', check=False, dll=True, pm=False, tasks=False, aux=False, heap=None):
        args = [str(exe)] + (['-n'] if check else [])
        if heap is not None:
            args += ['-H', str(heap)]
        if tasks:
            args += ['-T']
        if dll:
            args += ['-l', 'PBRUSH=pbrush.dll']
        if aux:
            args += ['-L', 'extra.dll']
        args += ['pbrush.exe']
        env = {**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0', 'FAIL_STAGE': failure}
        env.pop('CHECK_ONLY', None)
        env.pop('TEST_PM', None)
        if pm:
            env['TEST_PM'] = '1'
        if check:
            env['CHECK_ONLY'] = '1'
        result = subprocess.run(args, env=env, text=True, capture_output=True)
        events = result.stdout.splitlines()
        pm_refused = pm and not check and (tasks or dll or aux)
        heap_refused = heap is not None and (pm or tasks or heap!=8192)
        expected = (2 if heap_refused else 1 if pm_refused or failure in ('connect', 'thunk_init', 'user_init', 'pm_route')
                    else 7 if failure else 0)
        assert result.returncode == expected, (failure, check, result.returncode, events, result.stderr)
        return events

    for dll in (False, True):
        events = run(dll=dll)
        assert events.index('metadata') < events.index('connect') < events.index('exe_load')
        if dll:
            assert events.index('connect') < events.index('dll_metadata') < events.index('dll_load')
        assert events.count('connect') == events.count('reuse') == events.count('close') == 1
        assert events.index('reuse') < events.index('run') < events.index('sound_shutdown') < events.index('user_shutdown') < events.index('close')
        assert events.count('sound_shutdown') == 1
        assert events[-2:] == ['thunk_done', 'libc_exit:0']
        events = run(check=True, dll=dll)
        assert not set(events) & {'connect', 'reuse', 'close', 'user_init', 'run', 'sound_shutdown'}
        assert events[-2:] == ['thunk_done', 'libc_exit:0']
        assert events.index('free_exe') < events.index('thunk_done')
        if dll:
            assert events.index('free_dll') < events.index('thunk_done')

    events=run(heap=8192,dll=False)
    assert events.index('metadata') < events.index('exe_heap') < events.index('connect')
    events=run('exe_heap',heap=8192,dll=False)
    assert 'connect' not in events and events[-2:] == ['thunk_done', 'libc_exit:7']
    events=run(heap=8192,check=True,dll=False)
    assert 'exe_heap' in events and 'connect' not in events
    assert run(heap=8192,pm=True,dll=False)==['libc_exit:2']
    assert run(heap=65521,dll=False)==['libc_exit:2']
    assert run('thunk_init') == ['thunk_init', 'libc_exit:1']
    events = run('metadata')
    assert not set(events) & {'connect', 'close', 'dll_metadata', 'exe_load'}
    assert events[-2:] == ['thunk_done', 'libc_exit:7']
    events = run('connect')
    assert not set(events) & {'close', 'dll_metadata', 'exe_load', 'task'}
    assert events[-3:] == ['free_exe', 'thunk_done', 'libc_exit:1']
    for failure in ('dll_metadata', 'dll_heap', 'dll_imports', 'dll_load',
                    'bind', 'exe_imports', 'exe_load', 'task'):
        events = run(failure)
        assert events.count('close') == 1 and 'user_init' not in events
        assert events[-3:] == ['close', 'thunk_done', 'libc_exit:7']
        assert events.index('free_exe') < events.index('close')
        events = run(failure, check=True)
        assert not set(events) & {'connect', 'close', 'user_init'}
        assert events[-2:] == ['thunk_done', 'libc_exit:7']
    events = run('user_init')
    assert events.count('close') == 1 and 'run' not in events and 'sound_shutdown' not in events and events[-2:] == ['thunk_done', 'libc_exit:1']
    events = run('dll_init')
    assert 'run' not in events and events.count('close') == 1
    assert events.count('sound_shutdown') == 1 and events.index('sound_shutdown') < events.index('user_shutdown')
    assert events[-2:] == ['thunk_done', 'libc_exit:7']

    for dll, tasks in ((True, False), (False, True)):
        assert run(dll=dll, tasks=tasks, pm=True) == ['libc_exit:1']
    assert run(dll=False, aux=True, pm=True) == ['libc_exit:1']
    events = run(dll=True, check=True, pm=True)
    assert not any(x.startswith('pm_') for x in events)
    assert events[-2:] == ['thunk_done', 'libc_exit:0']
    events = run(dll=False, pm=True)
    milestones = ['connect', 'pm_graphics_on', 'exe_load', 'pm_seal', 'pm_route',
                  'run', 'pm_unroute', 'sound_shutdown', 'user_shutdown', 'close', 'pm_graphics_off', 'libc_exit:0']
    assert [e for e in events if e in milestones] == milestones
    events = run('pm_seal', dll=False, pm=True)
    assert not set(events) & {'pm_route', 'run', 'pm_unroute'}
    assert events[-4:] == ['close', 'pm_graphics_off', 'thunk_done', 'libc_exit:7']
    events = run('pm_route', dll=False, pm=True)
    assert 'run' not in events and 'pm_unroute' in events and 'pm_graphics_off' in events
    assert events.count('sound_shutdown') == 1 and events.index('pm_unroute') < events.index('sound_shutdown') < events.index('user_shutdown')

print('ELKS real/protected startup ordering, check-only isolation and failure cleanup checks passed')
