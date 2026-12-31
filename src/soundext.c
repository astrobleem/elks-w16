/* W16SFX typed frame endpoint. PC speaker uses ELKS' existing bounded
 * sequencer. The kernel owns the PIT, arbitrates other PIDs, expires every
 * event, and releases it at native process exit. No helper or raw I/O.
 * An unmodified legacy kernel without KIOCSNDSEQ reports no audio. */
#include "w16.h"
#include "sfxwire.h"
#ifndef W16_HOST
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <linuxmt/kd.h>
#ifndef KIOCSNDSEQ
/* Compile on older ELKS headers too; the kernel capability probe remains
 * authoritative and cannot issue tones on a kernel lacking the ioctl. */
#define KIOCSNDSEQ 0x4b30
#define AUDIO_F_TONE 1
struct audio_event { unsigned short divisor,ticks; unsigned char flags,priority; };
struct audio_seq { struct audio_event *events; unsigned short count,rate_hz,flags; };
#endif
static int spkfd=-1;
static u32 due;
static int due_valid;
#endif
#if !defined(W16_HOST) || defined(W16_SFX_TEST)
/* Parse and validate in one pass, without allocating or copying a frame.
 * Volume is attenuated 0..15, noise has a 3-bit selector, and 0xffff
 * preserves a source register. Linked noise uses channel 2 at half pitch. */
static unsigned frame_divisor(u16 seg,u16 off,u16 *ticks)
{
    u16 cue=rd16(seg,off),trig=rd16(seg,off+2);
    unsigned i,t,a,p2=0,best=0,att=15;
    *ticks=rd16(seg,off+4);
    if(cue>7||trig>1||!*ticks||*ticks>6)return 0xffff;
    for(i=0;i<4;i++){
        t=rd16(seg,off+6+4*i);a=rd16(seg,off+8+4*i);
        if(a>15||(!cue&&a!=15)||(t!=0xffff&&t>(i==3?7:1023)))return 0xffff;
        if(i==3){
            if(t==0xffff||a>=11)continue;
            t=(t&3)==3?p2:16U<<(t&3);
            if(t&&t<=1023)t*=2;else t=0;
        }else{
            if(t==0xffff)t=0;
            if(i==2)p2=t;
        }
        if(t&&a<att){best=t;att=a;}
    }
    /* Even with linked noise, best <= 2046: unsigned 16-bit product fits. */
    return cue?(unsigned)((best*32U+1U)/3U):0;
}
extern u32 now_ms(void);
#endif
void w16_sound_shutdown(void)
{
#ifndef W16_HOST
    if(spkfd>=0){close(spkfd);spkfd=-1;}
    /* Never FLUSH/STOP: an older kernel might stop another PID's queue.
     * Keep the deadline across release/reacquire so rapid retries cannot
     * accumulate events. A submitted event expires within six ticks. */
#endif
}
u32 x_SoundAcquire(u16 ss,u16 ap)
{
    (void)ss;(void)ap;
#ifdef W16_HOST
    return 0;
#else
    struct audio_seq s;
    const char *mode=getenv("W16_SFX");
    if(w16_pm || (mode&&*mode&&strcmp(mode,"speaker")&&strcmp(mode,"auto")))return 0;
    if(spkfd>=0)return FXS_SPEAKER;
    memset(&s,0,sizeof s);
    spkfd=open("/dev/tty",O_RDONLY);
    /* The zero-event request is also a non-disruptive capability check. */
    if(spkfd<0 || ioctl(spkfd,KIOCSNDSEQ,&s)!=0 ||
       fcntl(spkfd,F_SETFD,FD_CLOEXEC)<0){w16_sound_shutdown();return 0;}
    return FXS_SPEAKER;
#endif
}
u32 x_SoundFrame(u16 ss,u16 ap)
{
#ifdef W16_HOST
    (void)ss;(void)ap;return 0;
#else
    struct audio_event e;
    struct audio_seq s;
    unsigned off,seg,d;
    u16 ticks;
    u32 now;
    if(spkfd<0||w16_pm||ap>0xfffcu)return 0;
    off=AW(0);seg=AW(2);
    if(!w16_mod||!w16_mod->loaded||!seg||seg!=w16_mod->dgroup||
       (u32)off+22>w16_mod->dgroup_size||((u32)seg<<4)+off+22>0x100000UL)return 0;
    d=frame_divisor(seg,off,&ticks);
    if(d==0xffff)return 0;
    if(!d)return 1;
    now=now_ms();
    /* No queued delayed replay. Skip stream samples while the prior
     * bounded tone is in flight; silence is expiry, always non-blocking. */
    if(due_valid&&(long)(now-due)<0)return 1;
    e.divisor=d;e.ticks=ticks;e.flags=AUDIO_F_TONE;e.priority=0;
    s.events=&e;s.count=1;s.rate_hz=0;s.flags=0;
    if(ioctl(spkfd,KIOCSNDSEQ,&s)!=1){w16_sound_shutdown();return 0;}
    due=now+ticks*10UL;due_valid=1;
    return 1;
#endif
}
u32 x_SoundRelease(u16 ss,u16 ap)
{
    (void)ss;(void)ap;w16_sound_shutdown();return 0;
}
