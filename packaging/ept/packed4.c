/* SPDX-License-Identifier: MIT
 * Side-by-side real-mode launcher for the Packed4 evaluation build.
 * Use the stock detector and require our own matching Nano-X server. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define ROOT "/lib/w16p4"
#define SOCKET "/tmp/w16p4"
#define RUNTIME ROOT "/w16"

extern int protected_mode(void), tandy_bios(void), w16_video(void);

int main(int argc,char **argv)
{
    const char *mode=getenv("MODE");
    char *server;
    int ega,tandy;
    if(argc<2 || !strcmp(argv[1],"--help")){
        puts("Usage: w16p4 [W16 options] PROGRAM.EXE [arguments]");
        puts("Real-mode ELKS. MODE=VGA, EGA or TANDY. Use stock w16 on CGA.");
        return argc<2;
    }
    if(protected_mode() || !isatty(0)){
        fputs("w16p4: start from the local real-mode ELKS console.\n",stderr);
        return 2;
    }
    if(!access("/tmp/nxsock",F_OK) || !access("/tmp/w16pv",F_OK) || !access(SOCKET,F_OK)){
        fputs("w16p4: close the active Nano-X session first.\n",stderr);
        return 1;
    }
    if(!mode || !*mode){
        if(tandy_bios())mode="TANDY";
        else {
            int video=w16_video();
            mode=video==2 ? "VGA" : video==1 ? "EGA" : "";
        }
    }
    tandy=!strcmp(mode,"TANDY");
    ega=!strcmp(mode,"EGA");
    if(!tandy && !ega && strcmp(mode,"VGA")){
        fputs("w16p4: requires Tandy, EGA or VGA. Use w16 on CGA.\n",stderr);
        return 2;
    }
    server=tandy ? "NXSERVER=" ROOT "/nx-tandy" : "NXSERVER=" ROOT "/nx-vga";
    if(access(server+9,X_OK)){
        perror(server+9);
        return 1;
    }
    /* The mode switch in the VGA driver tests for presence, not value. */
    if(!ega && getenv("EGAMODE"))(void)putenv("EGAMODE");
    if((ega && putenv("EGAMODE=1")) || putenv(server) ||
       putenv("NXDISPLAY=" SOCKET) || putenv("NXPERSIST=0")){
        fputs("w16p4: out of conventional memory.\n",stderr);
        return 1;
    }
    argv[0]=RUNTIME;
    execv(RUNTIME,argv);
    perror(RUNTIME);
    return 1;
}
