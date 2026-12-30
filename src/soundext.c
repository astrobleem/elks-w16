/* Optional W16SFX broker interface. Ordinary SOUND remains unsupported.
 * The guest supplies typed cue states, never I/O addresses. A separate
 * real-mode helper owns the cooperative hardware lease and mutes on EOF,
 * watchdog expiry or ordinary signals. No sound I/O in the W16 process. */
#include "w16.h"
#include "sfxwire.h"
#ifndef W16_HOST
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/ioctl.h>
#include <linuxmt/mem.h>
#define SFX_HELPER "/lib/w16/w16snd"
static int request_fd=-1, reply_fd=-1, worker=-1;
static unsigned backend;
static sighandler_t saved_pipe;
static int pipe_changed;
static int early_pending;

/* Opt-in deferred console witness: no diagnostics while graphics owns the
 * display, no extra hardware operations or timing/timeout changes. */
enum {
    A_NONE, A_ENTER, A_NO_MODE, A_PM, A_BAD_MODE, A_OLD_WORKER,
    A_ACCESS, A_REQUEST_PIPE, A_REPLY_PIPE, A_FDS, A_SIGNAL, A_FORK,
    A_CONFIG, A_ACK_READ, A_ACK_VALUE, A_OK, A_ALREADY
};
enum { F_NONE, F_NO_BACKEND, F_ARG, F_DGROUP, F_WIRE, F_WRITE };
static unsigned trace_on, trace_env, trace_module, trace_proc, trace_acq;
static unsigned trace_ack, trace_poll, trace_sent, trace_frame;
static int trace_error, trace_read, trace_frame_error, trace_write, trace_child;
static int trace_pre=-1,trace_fork=-1,trace_late=-1,trace_after=-1,trace_graphics=-1;
static unsigned trace_early;
static int trace_free_kib(void)
{
    struct mem_usage mu;
    int fd=open("/dev/kmem",O_RDONLY|O_ALT),r=-1;
    /* The existing meminfo metadata ioctl only; never read kernel memory. */
    if(fd>=0){if(!ioctl(fd,MEM_GETUSAGE,&mu))r=mu.main_free;close(fd);}
    return r;
}
#define ACQ(stage,err) do{if(trace_on){trace_acq=(stage);trace_error=(err);}}while(0)
#define FRAME(stage,err) do{if(trace_on){trace_frame=(stage);trace_frame_error=(err);}}while(0)


static void close_sound_fd(int *p)
{
    if(*p>=0){close(*p);*p=-1;}
}
static int wait_worker(unsigned tries)
{
    int status,n;
    if(worker<=0)return 1;
    while(tries--){
        n=waitpid(worker,&status,WNOHANG);
        if(n==worker || (n<0&&errno==ECHILD)){
            if(trace_on)trace_child=n==worker?status:-2;
            worker=-1;return 1;
        }
        if(n<0&&errno!=EINTR)return 0;
        usleep(10000L);
    }
    return 0;
}
#endif

void w16_sound_trace_begin(void)
{
#ifndef W16_HOST
    const char *mode;
    trace_on=getenv("W16_SFX_TRACE")!=0;
    if(!trace_on)return;
    mode=getenv("W16_SFX");
    trace_env=!mode?0:!*mode?4:!strcmp(mode,"tandy")?1:
              !strcmp(mode,"adlib")?2:!strcmp(mode,"speaker")?3:
              !strcmp(mode,"26k")?FXS_26K+2:5;
    trace_read=trace_write=trace_child=-1;
#endif
}

void w16_sound_trace_preload(void)
{
#ifndef W16_HOST
    if(trace_on)trace_pre=trace_free_kib();
#endif
}

void w16_sound_trace_graphics(void)
{
#ifndef W16_HOST
    if(trace_on)trace_graphics=trace_free_kib();
#endif
}

void w16_sound_trace_lookup(unsigned resolved)
{
#ifndef W16_HOST
    if(trace_on){if(resolved)trace_proc++;else trace_module=1;}
#else
    (void)resolved;
#endif
}

void w16_sound_trace_report(void)
{
#ifndef W16_HOST
    if(trace_on){
        wlog("W16SFX: env=%u module=%u resolved=%u acquire=%u errno=%d ack=%u read=%d polls=%u child=%d\n",
             trace_env,trace_module,trace_proc,trace_acq,trace_error,trace_ack,trace_read,trace_poll,trace_child);
        wlog("W16SFX: frames sent=%u failure=%u errno=%d write=%d\n",
             trace_sent,trace_frame,trace_frame_error,trace_write);
        wlog("W16SFX: early=%u free KiB preload=%d fork=%d prepared=%d graphics=%d guest-acquire=%d\n",
             trace_early,trace_pre,trace_fork,trace_after,trace_graphics,trace_late);
    }
#endif
}

void w16_sound_shutdown(void)
{
#ifndef W16_HOST
    backend=0;
    /* EOF is the real lifetime lease; the broker performs actual cleanup. */
    close_sound_fd(&request_fd);
    close_sound_fd(&reply_fd);
    if(!wait_worker(30) && worker>0){
        /* Only our own unreaped child; ordinary signal runs its mute handler.
         * Never SIGKILL a hardware owner or guess somebody else's PID. */
        kill(worker,SIGTERM);
        (void)wait_worker(30);
    }
    if(pipe_changed){signal(SIGPIPE,saved_pipe);pipe_changed=0;}
#endif
}

#ifndef W16_HOST
static unsigned start_worker(void)
{
    const char *mode=getenv("W16_SFX");
    int request[2],reply[2],pid,i,n;
    unsigned wanted;
    unsigned char ack=0;
    ACQ(A_ENTER,0);
    if(backend){ACQ(A_ALREADY,0);return backend;}
    if(worker>0){w16_sound_shutdown();if(worker>0){ACQ(A_OLD_WORKER,0);return 0;}}
    if(w16_pm){ACQ(A_PM,0);return 0;}
    if(!mode || !*mode){ACQ(A_NO_MODE,0);return 0;}
    if(!strcmp(mode,"tandy"))wanted=FXS_TANDY;
    else if(!strcmp(mode,"adlib"))wanted=FXS_ADLIB;
    else if(!strcmp(mode,"speaker"))wanted=FXS_SPEAKER;
    else if(!strcmp(mode,"26k"))wanted=FXS_26K;
    else {ACQ(A_BAD_MODE,0);return 0;}
    if(access(SFX_HELPER,X_OK)){ACQ(A_ACCESS,errno);return 0;}
    if(pipe(request)){ACQ(A_REQUEST_PIPE,errno);return 0;}
    if(pipe(reply)){ACQ(A_REPLY_PIPE,errno);close(request[0]);close(request[1]);return 0;}
    if(request[0]<3||request[1]<3||reply[0]<3||reply[1]<3){ACQ(A_FDS,0);goto fail_pipes;}
    saved_pipe=signal(SIGPIPE,SIG_IGN);
    if(saved_pipe==SIG_ERR){ACQ(A_SIGNAL,errno);goto fail_pipes;}
    pipe_changed=1;
    if(trace_on)trace_fork=trace_free_kib();
    pid=fork();
    if(pid<0){ACQ(A_FORK,errno);goto fail_pipes;}
    if(!pid){
        if(dup2(request[0],0)<0||dup2(reply[1],1)<0)_exit(127);
        /* The helper cannot retain a Nano-X, session, guest-file or
         * unrelated pipe descriptor when it execs. */
        for(i=3;i<64;i++)close(i);
        execl(SFX_HELPER,"w16snd",mode,(char*)0);
        _exit(127);
    }
    worker=pid;
    close(request[0]);close(reply[1]);
    request_fd=request[1];reply_fd=reply[0];
    if(fcntl(request_fd,F_SETFD,FD_CLOEXEC)<0 ||
       fcntl(reply_fd,F_SETFD,FD_CLOEXEC)<0 ||
       fcntl(request_fd,F_SETFL,O_NONBLOCK)<0 ||
       fcntl(reply_fd,F_SETFL,O_NONBLOCK)<0){ACQ(A_CONFIG,errno);goto fail_worker;}
    /* Older ELKS pipe fops have no select readiness handler. Never
     * block on a false ready: finite nonblocking reads and timed sleeps. */
    for(i=0;i<100;i++){
        n=read(reply_fd,&ack,1);
        if(n>=0||(errno!=EAGAIN&&errno!=EINTR))break;
        usleep(10000L);
    }
    if(trace_on){trace_read=n;trace_ack=ack;trace_poll=i<100?i+1:100;}
    if(n!=1){ACQ(A_ACK_READ,n<0?errno:0);goto fail_worker;}
    if(ack!=wanted){ACQ(A_ACK_VALUE,0);goto fail_worker;}
    close_sound_fd(&reply_fd);
    backend=wanted;
    ACQ(A_OK,0);
    return backend;
fail_worker:
    w16_sound_shutdown();
    return 0;
fail_pipes:
    close(request[0]);close(request[1]);close(reply[0]);close(reply[1]);
    if(pipe_changed){signal(SIGPIPE,saved_pipe);pipe_changed=0;}
    return 0;
}
#endif

/* The installed Tandy Pinball is the one known low-memory sound client.
 * Launch only its explicitly requested Tandy broker before guest segments
 * consume conventional RAM. Other applications/backends retain on-demand
 * startup. The helper still owns all admission, lease and mute operations.
 * A single pending result is consumed by the guest's first Acquire. */
void w16_sound_prepare(const char *path)
{
#ifndef W16_HOST
    const char *mode=getenv("W16_SFX");
    if(w16_pm || !mode) return;
    if(strcmp(path,"/lib/w16/revw16.exe") &&
       (strcmp(path,"/lib/w16/pinball.exe") || strcmp(mode,"tandy")))return;
    early_pending=1;
    if(trace_on)trace_early=1;
    (void)start_worker();
    /* The server is started next. Do not carry the broker's ignored
     * SIGPIPE disposition into an unrelated Nano-X child. */
    if(backend && pipe_changed){
        if(signal(SIGPIPE,saved_pipe)==SIG_ERR){
            ACQ(A_SIGNAL,errno);w16_sound_shutdown();
        }else pipe_changed=0;
    }
    if(trace_on)trace_after=trace_free_kib();
#else
    (void)path;
#endif
}

u32 x_SoundAcquire(u16 ss,u16 ap)
{
    (void)ss;(void)ap;
#ifdef W16_HOST
    return 0;
#else
    if(trace_on)trace_late=trace_free_kib();
    if(early_pending){
        int n,status;
        early_pending=0;
        if(backend && worker>0){
            saved_pipe=signal(SIGPIPE,SIG_IGN);
            if(saved_pipe==SIG_ERR){ACQ(A_SIGNAL,errno);w16_sound_shutdown();return 0;}
            pipe_changed=1;
            n=waitpid(worker,&status,WNOHANG);
            if(n==worker || (n<0&&errno==ECHILD)){
                if(trace_on)trace_child=n==worker?status:-2;
                worker=-1;
                w16_sound_shutdown();
            }else if(n<0&&errno!=EINTR)w16_sound_shutdown();
        }
        return backend;
    }
    return start_worker();
#endif
}

u32 x_SoundFrame(u16 ss,u16 ap)
{
#ifdef W16_HOST
    (void)ss;(void)ap;return 0;
#else
    FXSoundFrame f;
    unsigned i,seg,off;
    int n;
    if(!backend || w16_pm){FRAME(F_NO_BACKEND,0);return 0;}
    if(ap>0xfffcu){FRAME(F_ARG,0);return 0;}
    off=AW(0);seg=AW(2);
    if(!w16_mod || !w16_mod->loaded || seg!=w16_mod->dgroup ||
       !seg || (u32)off+22>w16_mod->dgroup_size || ((u32)seg<<4)+off+22>0x100000UL){
        FRAME(F_DGROUP,0);return 0;
    }
    f.cue=rd16(seg,off);f.retrigger=rd16(seg,off+2);f.ticks=rd16(seg,off+4);
    for(i=0;i<8;i++)f.reg[i]=rd16(seg,off+6+2*i);
    if(!fxs_valid(&f)){FRAME(F_WIRE,0);return 0;}
    /* One 22-byte bounded message; no long stalls and no partial protocol. */
    n=write(request_fd,&f,sizeof f);
    if(n!=sizeof f){
        FRAME(F_WRITE,n<0?errno:0);
        if(trace_on)trace_write=n;
        w16_sound_shutdown();return 0;
    }
    if(trace_on&&trace_sent<65535U)trace_sent++;
    return 1;
#endif
}
u32 x_SoundRelease(u16 ss,u16 ap)
{
    (void)ss;(void)ap;w16_sound_shutdown();return 0;
}
