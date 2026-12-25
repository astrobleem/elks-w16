/* SPDX-License-Identifier: MIT */
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#ifndef W16_ROOT
#define W16_ROOT "/lib/w16"
#endif
#ifndef W16_SOCKET
#define W16_SOCKET "/tmp/nxsock"
#endif
#ifndef W16_HWVGA
#define W16_HWVGA "/bin/nano-x"
#endif
#define RUNTIME W16_ROOT "/w16"
#define BROWSER W16_ROOT "/w16run"
#define GAME W16_ROOT "/pinball.exe"
extern int protected_mode(void), tandy_bios(void), w16_video(void);
extern char **environ;
static void out(int fd,const char*s)
{
    size_t left=strlen(s);
    while(left) {
        ssize_t written=write(fd,s,left);
        if(written<=0)break;
        s+=written;
        left-=(size_t)written;
    }
}
static int fail(const char*s){out(2,s);return 1;}
#ifdef W16_EPT_LOW_RAM
static const char *detect(void){int n;if(tandy_bios())return "TANDY";n=w16_video();return n==2?"VGA":n==1?"EGA":n==0?"CGA":NULL;}
#else
static const char *detect(void){int n;if(protected_mode())return NULL;if(tandy_bios())return "TANDY";n=w16_video();return n==2?"VGA":n==1?"EGA":n==0?"CGA":NULL;}
#endif
struct choice {char *mode,*server;int ega;};
static const struct choice choices[]={
 {"MODE=VGA","NXSERVER=" W16_ROOT "/nx-vga",-1},
 {"MODE=EGA","NXSERVER=" W16_ROOT "/nx-vga",1},
 {"MODE=CGA","NXSERVER=" W16_ROOT "/nano-x",0},
 {"MODE=TANDY","NXSERVER=" W16_ROOT "/nx-tandy",0},
 {"MODE=HWVGA","NXSERVER=" W16_HWVGA,0}
};
struct edit {const char*key;char*value;};
static char **edited_env(const struct edit*e,unsigned k){size_t n=0,j;unsigned i;char **v,**p;if(!k)return environ;while(environ[n])++n;if(n>((size_t)-1)/sizeof(*v)-k-1)return NULL;v=malloc((n+k+1)*sizeof(*v));if(!v)return NULL;p=v;for(j=0;j<n;j++){for(i=0;i<k;i++)if(!strncmp(environ[j],e[i].key,strlen(e[i].key)))break;if(i==k)*p++=environ[j];}for(i=0;i<k;i++)if(e[i].value)*p++=e[i].value;*p=NULL;return v;}
#ifdef W16_EPT_LOW_RAM
static int exec_error(const char*path)
{
    int err=errno;
    unsigned n=(unsigned)err;
    char b[16],*p=b+sizeof(b);
    *--p=0;
    do{*--p='0'+n%10;n/=10;}while(n);
    out(2,"W16: cannot execute ");out(2,path);out(2," (error ");out(2,p);out(2,")\n");
    if(err==ENOMEM) {
        out(2,"Not enough conventional memory to start W16. Run meminfo -mf to inspect free blocks.\n");
        out(2,"Close unused programs. If you can pause networking, net stop frees its memory.\n");
    }
    return 1;
}
#else
static int exec_error(const char*path){unsigned n=(unsigned)errno;char b[16];char*p=b+sizeof(b);*--p=0;do{*--p='0'+n%10;n/=10;}while(n);out(2,"W16: cannot execute ");out(2,path);out(2," (error ");out(2,p);out(2,")\n");return 1;}
#endif
int main(int argc,char**argv){const char*base=strrchr(argv[0],'/');int pin,i;const char*target;char**args=argv,**envp;struct edit e[4];unsigned k=0;base=base?base+1:argv[0];pin=!strcmp(base,"pinball");
#ifdef W16_EPT_LOW_RAM
 if(argc>1&&!strcmp(argv[1],"--help")){if(pin)out(1,"Wonderland Pinball: A and L flippers, Space to plunge, P pause, S sound.\nUsage: pinball\n");else{out(1,"W16: run compatible Windows 3.0 real-mode programs.\nUsage: w16 [options] PROGRAM.EXE [arguments]\nWith no arguments, open the graphical program browser.\nDisplay is detected automatically; MODE=VGA|EGA|CGA|TANDY overrides.\nStock Tandy requires the real-mode boot option mem=608 for 32K video RAM.\n");if(!access(GAME,R_OK))out(1,"Try the bundled game: pinball\n");}out(1,"Requires real-mode ELKS. If an app runs out of RAM, inspect meminfo -mf; net stop frees networking memory.\n");return 0;}
 if(protected_mode())return fail("W16: this EPT build requires a real-mode ELKS kernel; protected-mode ELKS is unsupported.\n");
#else
 if(argc>1&&!strcmp(argv[1],"--help")){if(pin)out(1,"Wonderland Pinball: A and L flippers, Space to plunge, P pause, S sound.\nUsage: pinball\n");else{out(1,"W16: run compatible Windows 3.0 real-mode programs.\nUsage: w16 [options] PROGRAM.EXE [arguments]\nWith no arguments, open the graphical program browser.\nDisplay is detected automatically; MODE=VGA|EGA|CGA|TANDY overrides.\nStock Tandy requires the real-mode boot option mem=608 for 32K video RAM.\n");if(!access(GAME,R_OK))out(1,"Try the bundled game: pinball\n");}return 0;}
#endif
 if(access(RUNTIME,X_OK)||access(BROWSER,X_OK))return fail("W16: runtime and program browser are required.\n");
 if(access(W16_SOCKET,R_OK)&&access(W16_SOCKET,W_OK)){const char*server=getenv("NXSERVER"),*mode=getenv("MODE"),*persist=getenv("NXPERSIST");if(!server||!*server){int automatic=!mode||!*mode;const struct choice*c=NULL;if(automatic)mode=detect();if(mode&&!strcmp(mode,"PCJR"))return fail("W16: use your configured Tandy/PCjr Nano-X server (NXSERVER).\n");for(i=0;mode&&i<(int)(sizeof(choices)/sizeof(choices[0]));i++)if(!strcmp(mode,choices[i].mode+5)){c=choices+i;break;}if(!c)return fail("W16: unknown display; specify MODE or NXSERVER.\n");server=c->server+9;e[k++]=(struct edit){"NXSERVER=",c->server};if(automatic)e[k++]=(struct edit){"MODE=",c->mode};if(c->ega)e[k++]=(struct edit){"EGAMODE=",c->ega>0?"EGAMODE=1":NULL};}if(access(server,X_OK))return fail("W16: selected Nano-X server is not installed.\n");if(!persist||!*persist)e[k++]=(struct edit){"NXPERSIST=","NXPERSIST=0"};}
 envp=edited_env(e,k);if(!envp)return fail("W16: not enough memory to prepare program.\n");
 target=pin||argc>1?RUNTIME:BROWSER;
 if(pin){if((size_t)argc>((size_t)-1)/sizeof(*args)-2)return fail("W16: too many arguments.\n");args=malloc(((size_t)argc+2)*sizeof(*args));if(!args)return fail("W16: not enough memory to prepare program.\n");args[1]=GAME;for(i=1;i<argc;i++)args[i+1]=argv[i];args[argc+1]=NULL;}
 args[0]=(char*)target;execve(target,args,envp);return exec_error(target);
}
