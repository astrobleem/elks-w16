/* Optional ELKS sound broker for Wonderland. An explicit caller selects
 * one known real-mode profile. One cooperative lease for participating
 * clients; it does not claim ownership of non-cooperating raw I/O programs.
 * The broker, not a Win16 guest, owns all hardware operations. A bounded
 * frame channel, EOF, signals and a missing-active-frame watchdog release
 * a stalled/dead client. No probing or direct writes in protected mode. */
#include <string.h>
#include <stdlib.h>
#include <signal.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/ioctl.h>
#include <sys/utsname.h>
#include <linuxmt/kd.h>
#include "windows/SFXALT.H"
#include "windows/SFX26K.H"
#include "opn-port.h"

#define LEASE "/tmp/w16snd.lck"
#define WATCH_MS 300
static volatile unsigned char stopping;
static int lockfd=-1,spkfd=-1,backend;
static unsigned char psg_live,psg_cue;
static unsigned psg_sent[8];
static FXFM fm;
static FXOPN opn;
static int opn_fault;
static unsigned long due;
static int due_valid;
static int live, trace;
static unsigned long frames,raw_writes,speaker_events,discarded,continued;
static unsigned long expiries,max_gap,max_speaker_gap,last_speaker;
static unsigned speaker_cont;
static void on_signal(int sig){(void)sig;stopping=1;}
static void say(const char *s){(void)write(2,s,strlen(s));}
static void tell(unsigned long n)
{
    char b[11],*p=b+sizeof b;
    do{*--p=(char)('0'+n%10UL);n/=10UL;}while(n);
    (void)write(2,p,(unsigned)(b+sizeof b-p));
}

static int real_profile(const char *machine)
{
    unsigned flags;
    struct utsname os;
    if(uname(&os)||strcmp(os.machine,machine))return 0;
    asm volatile ("pushf; popw %0" : "=a" (flags));
    if((flags&0xf000U)==0xf000U)return 1; /* 8086, same proven guard as wonder */
    asm volatile (".byte 0x0f,0x01,0xe0" : "=a" (flags)); /* SMSW */
    return !(flags&1);
}
static int tandy_profile(void)
{
    const unsigned char __far *rom=(const unsigned char __far *)0xf0000000UL;
    return rom[0xc000U]==0x21&&rom[0xfffeU]==0xff;
}
static void psg_put(unsigned char v)
{
    if(trace)raw_writes++;
    asm volatile ("outb %0,$0xc0; nop; nop; nop; nop; nop; nop;"
                  "nop; nop; nop; nop; nop; nop" :: "a"(v));
}
static unsigned char opl_status(void)
{
    unsigned s;
    asm volatile ("inb %%dx,%%al" : "=a"(s) : "d"(0x388U));
    return (unsigned char)s;
}
static void opl_put(unsigned char r,unsigned char v)
{
    unsigned i;
    if(trace)raw_writes++;
    asm volatile ("outb %%al,%%dx" :: "a"((unsigned)r),"d"(0x388U));
    for(i=0;i<16;i++)(void)opl_status();
    asm volatile ("outb %%al,%%dx" :: "a"((unsigned)v),"d"(0x389U));
    for(i=0;i<80;i++)(void)opl_status();
}
static int opn_checked_put(unsigned char r,unsigned char v)
{
    if(opn_put(r,v))return -1;
    if(trace)raw_writes++;
    return 0;
}
static void psg_reset(void)
{
    unsigned i;
    if(psg_live)for(i=0;i<4;i++)psg_put((unsigned char)(0x9f+(i<<5)));
    for(i=0;i<8;i++)psg_sent[i]=(i&1)?15:0xffff;
    psg_cue=psg_live=0;
}
static void psg_render(const FXSoundFrame *f)
{
    unsigned i,t;
    if(!f->cue){psg_reset();return;}
    if(f->retrigger||f->cue!=psg_cue)psg_reset();
    psg_cue=(unsigned char)f->cue;
    /* This is the original SFXPLAY tone/noise-before-volume flush order. */
    for(i=0;i<8;i+=2){
        t=f->reg[i];
        if(t!=0xffff&&t!=psg_sent[i]){
            psg_put((unsigned char)(0x80|(i<<4)|(t&15)));
            if(i!=6)psg_put((unsigned char)((t>>4)&63));
            psg_sent[i]=t;
        }
    }
    for(i=1;i<8;i+=2)if(f->reg[i]!=psg_sent[i]){
        psg_put((unsigned char)(0x80|(i<<4)|f->reg[i]));
        psg_sent[i]=f->reg[i];
    }
    psg_live=1;
}
static int now_ms(unsigned long *ms)
{
    struct timeval tv;
    if(gettimeofday(&tv,0))return 0;
    *ms=(unsigned long)tv.tv_sec*1000UL+(unsigned long)tv.tv_usec/1000UL;
    return 1;
}
static int speaker_open(void)
{
    struct audio_seq s;
    memset(&s,0,sizeof s);
    spkfd=open("/dev/tty",O_RDONLY);
    /* Count=0, flags=0 performs no sound I/O or ownership stealing. */
    return spkfd>=0 && ioctl(spkfd,KIOCSNDSEQ,&s)==0;
}
static int speaker_frame(const FXSoundFrame *f)
{
    struct audio_event e;
    struct audio_seq s;
    unsigned long n;
    unsigned d=fxa_speaker(f);
    int r;
    if(!now_ms(&n))return 0;
    /* Only one short event at a time: never feed a delayed queue. No
     * STOP/FLUSH, which on older kernels can stop another PID's queue.
     * Silence is expiry (at most 60ms), exit uses the kernel's owner cleanup. */
    if(!d){speaker_cont=0;return 1;}
    if(due_valid&&(long)(n-due)<0)return 1;
    e.divisor=d;e.ticks=f->ticks;e.flags=AUDIO_F_TONE;e.priority=0;
    s.events=&e;s.count=1;s.rate_hz=0;s.flags=0;
    r=ioctl(spkfd,KIOCSNDSEQ,&s);
    if(r!=1)return 0; /* EBUSY or unsupported: stop, never interfere */
    if(trace){
        unsigned long gap=n-last_speaker;
        if(speaker_cont && gap>max_speaker_gap)max_speaker_gap=gap;
        last_speaker=n;speaker_events++;
    }
    speaker_cont=1;
    due=n+(unsigned long)f->ticks*10UL;due_valid=1;
    return 1;
}
static void cleanup(void)
{
    struct stat a,b;
    if(lockfd<0)return;
    if(backend==FXS_TANDY)psg_reset();
    if(backend==FXS_ADLIB)fxa_fm_mute(&fm,opl_put);
    if(backend==FXS_26K && fxo_mute(&opn,opn_checked_put)){
        opn_fault=1;say("SFX: 26K mute failed; reset idle board before retrying\n");
    }
    if(spkfd>=0){close(spkfd);spkfd=-1;}
    /* Remove only our own still-identical cooperative lease, after muting. */
    if(!fstat(lockfd,&a)&&!stat(LEASE,&b)&&a.st_ino==b.st_ino&&a.st_dev==b.st_dev)
        unlink(LEASE);
    close(lockfd);lockfd=-1;
}
/* Claim only the same existing cooperative lease, after the explicit
 * real-mode target checks. Do not acquire or probe while dormant. */
static int claim(void)
{
    unsigned char mixer;
    if(opn_fault)return -1;
    lockfd=open(LEASE,O_WRONLY|O_CREAT|O_EXCL,0600);
    if(lockfd<0){if(trace)say("SFX: lease refused\n");return 0;}
    if((backend==FXS_ADLIB && opl_status()==0xff && opl_status()==0xff) ||
       (backend==FXS_SPEAKER&&!speaker_open()) || stopping){
        if(trace)say("SFX: backend unavailable or busy\n");
        cleanup();return -1;
    }
    if(backend==FXS_26K){
        if(opn_ready() || opn_ssg_read(7,&mixer)){
            if(trace)say("SFX: no ready idle 26K interface\n");
            cleanup();return -1;
        }
        fxo_init(&opn,mixer);
    }
    psg_reset();
    due_valid=0;speaker_cont=0;
    return 1;
}
static int eligible(const FXSoundFrame *p)
{
    unsigned i;
    if(!p->cue)return 0;
    if(backend==FXS_SPEAKER)return fxa_speaker(p)!=0;
    for(i=0;i<4;i++)
        if(p->reg[i*2+1]<15 && fxa_period(p,i))return 1;
    return 0;
}
/* At most three 22-byte messages can have been queued in the ordinary
 * 80-byte ELKS pipe. On expiry discard them, then only a NEW attack may
 * reclaim sound. Never replay buffered state or extend the watchdog. */
static int drain_expired(unsigned *cue)
{
    FXSoundFrame old;unsigned i;int n;
    for(i=0;i<4;i++){
        if(stopping)return -1;
        n=read(0,&old,sizeof old);
        if(!n)return 0;
        if(n<0&&errno==EAGAIN)return 1;
        if(n<0&&errno==EINTR)continue;
        if(n!=sizeof old||!fxs_valid(&old))return -1;
        *cue=old.cue;
        if(trace)discarded++;
    }
    return -1;
}
int main(int argc,char **argv)
{
    unsigned char ack;
    FXSoundFrame f;
    int n,r=1,dormant=0,await_new=0;
    unsigned expired_cue=0;
    unsigned long last,now;
    if(argc!=2)return 2;
    trace=getenv("W16_SFX_TRACE")!=0;
    if(!strcmp(argv[1],"tandy"))backend=FXS_TANDY;
    else if(!strcmp(argv[1],"adlib"))backend=FXS_ADLIB;
    else if(!strcmp(argv[1],"speaker"))backend=FXS_SPEAKER;
    else if(!strcmp(argv[1],"26k"))backend=FXS_26K;
    else return 2;
    if(!real_profile(backend==FXS_26K?"pc-98 i8086":"ibmpc i8086") ||
       (backend==FXS_TANDY&&!tandy_profile()))return 2;
    if(signal(SIGINT,on_signal)==SIG_ERR||signal(SIGTERM,on_signal)==SIG_ERR||
       signal(SIGPIPE,SIG_IGN)==SIG_ERR || fcntl(0,F_SETFL,O_NONBLOCK)<0 ||
       !now_ms(&last))return 2;
    n=claim();
    if(n!=1)return n==0?2:1;
    ack=(unsigned char)backend;
    if(write(1,&ack,1)!=1)goto done;
    if(trace){say("SFX: backend ");tell((unsigned)backend);say(" acquired\n");}
    for(;;){
        if(stopping || !now_ms(&now))break;
        if(!dormant){
            if(live && now-last>=WATCH_MS){
                unsigned long gap=now-last;
                if(trace){expiries++;if(gap>max_gap)max_gap=gap;}
                cleanup();if(opn_fault)break;speaker_cont=0;expired_cue=f.cue;live=0;await_new=1;
                if(trace)say("SFX: active watchdog muted and lease released\n");
                n=drain_expired(&expired_cue);
                if(n<=0){if(!n)r=0;break;}
                if(fcntl(0,F_SETFL,0)<0)break;
                dormant=1;
            }else if(!live && now-last>=10000UL){
                cleanup();if(opn_fault)break;speaker_cont=0;
                if(fcntl(0,F_SETFL,0)<0)break;
                dormant=1;
                if(trace)say("SFX: silent idle lease released\n");
            }
        }
        n=read(0,&f,sizeof f);
        if(!n){r=0;break;}
        if(n<0&&errno==EINTR){if(stopping)break;continue;}
        if(n<0&&errno==EAGAIN){usleep(10000L);continue;}
        if(n!=sizeof f || !fxs_valid(&f))break;
        /* A dormant read may have blocked for seconds. Time only actual
         * receipt and never renew a live deadline from stale queued data. */
        if(!now_ms(&now)||stopping)break;
        /* If the scheduler delayed this nonblocking read past the live
         * watchdog, do not accept its potentially stale frame. End the
         * connection with ordinary cleanup; the client can retry Acquire. */
        if(!dormant && live && now-last>=WATCH_MS){
            unsigned long gap=now-last;
            if(trace){expiries++;if(gap>max_gap)max_gap=gap;
                say("SFX: expired state refused at receipt\n");}
            break;
        }
        if(trace)frames++;
        if(dormant){
            if(await_new){
                if(f.cue&&f.cue==expired_cue&&!f.retrigger){
                    if(trace)continued++;
                    continue;
                }
                await_new=0;
            }
            if(!eligible(&f))continue;
            if(claim()!=1)break;
            if(fcntl(0,F_SETFL,O_NONBLOCK)<0)break;
            dormant=0;
            if(trace)say("SFX: audible cue lease reacquired\n");
        }else if(trace && live && f.cue){
            unsigned long gap=now-last;
            if(gap>max_gap)max_gap=gap;
        }
        last=now;
        if(backend==FXS_TANDY)psg_render(&f);
        else if(backend==FXS_ADLIB)fxa_fm_render(&fm,&f,f.retrigger,opl_put);
        else if(backend==FXS_26K){if(fxo_render(&opn,&f,opn_checked_put))break;}
        else if(!speaker_frame(&f))break;
        live=f.cue!=0;
    }
done:
    cleanup();
    if(trace){
        say("SFX: ");tell(frames);say(" frames, ");tell(raw_writes);
        say(" raw writes, ");tell(speaker_events);say(" speaker events, released\n");
        say("SFX: ");tell(discarded);say(" queued discarded, ");tell(continued);
        say(" expired-cue states ignored; ");tell(expiries);say(" expiries, max active gap ");
        tell(max_gap);say("ms, max speaker-event gap ");tell(max_speaker_gap);say("ms\n");
    }
    return opn_fault?1:r;
}
