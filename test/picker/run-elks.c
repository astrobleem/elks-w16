#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
int main(void)
{
    /* W16 roots DOS C: at its launch directory. Keep the fixture's
     * C:\ROOT mapping the same after getty login or a direct-shell boot. */
    if (chdir("/") < 0) {
        perror("pick: chdir /");
        return 1;
    }
    putenv("NXSERVER=/bin/nano-w16");
    putenv("MOUSE_PORT=none");
    execl("/bin/w16","w16","/root/picker.exe",(char*)0);
    perror("w16");
    return 1;
}
