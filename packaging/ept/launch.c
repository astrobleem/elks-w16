/* Start the VGA preview without replacing the system Nano-X or W16. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define ROOT "/lib/w16pv"
#define SERVER ROOT "/nano-x"
#define SOCKET "/tmp/w16pv"
#define RUNTIME ROOT "/w16-ne"

int protected_mode(void);

int main(int argc, char **argv)
{
    char *demo[] = {RUNTIME, ROOT "/dlgtest.exe", NULL};

    if (protected_mode()) {
        fputs("w16vga: boot real-mode ELKS to use this preview.\n", stderr);
        return 2;
    }
    if (!isatty(0)) {
        fputs("w16vga: start from the local ELKS text console.\n", stderr);
        return 2;
    }
    if (access("/tmp/nxsock", F_OK) == 0 || access(SOCKET, F_OK) == 0) {
        fputs("w16vga: exit the active Nano-X session before starting W16.\n", stderr);
        return 1;
    }
    if (putenv("NXSERVER=" SERVER) || putenv("NXDISPLAY=" SOCKET) ||
        putenv("NXPERSIST=0")) {
        fputs("w16vga: not enough memory to start the preview.\n", stderr);
        return 1;
    }
    if (argc > 1 && !strcmp(argv[1], "--browse")) {
        const char *picker = getenv("NXSELECT");
        if (argc != 2) {
            fputs("Usage: w16vga --browse\n", stderr);
            return 2;
        }
        if (!picker || !*picker) picker = "/bin/nxselect";
        if (picker[0] != '/' || access(picker, X_OK)) {
            fputs("W16 Browse: install a matching Nano-X nxselect client.\n", stderr);
            return 1;
        }
        execl(ROOT "/w16-browse", ROOT "/w16-browse", RUNTIME, picker, SERVER, SOCKET, (char *)0);
        perror("W16 Browse");
        return 1;
    }
    argv[0] = RUNTIME;
    execv(RUNTIME, argc == 1 ? demo : argv);
    perror(RUNTIME);
    return 1;
}
