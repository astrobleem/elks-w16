/* SPDX-License-Identifier: MIT */
/* Run the external Nano-X picker before loading any Win16 segments. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static int read_path(int fd, char *path, unsigned size)
{
    char chunk[32];
    unsigned n = 0;
    int end = 0, got, i;

    do {
        got = read(fd, chunk, sizeof(chunk));
        if (got < 0 && errno == EINTR)
            continue;
        for (i = 0; i < got; ++i) {
            unsigned char c = chunk[i];
            if (end)
                return 0;
            if (c == '\n')
                end = 1;
            else if (n + 1 == size || c < 32 || c == 127)
                return 0;
            else
                path[n++] = c;
        }
    } while (got > 0 || (got < 0 && errno == EINTR));

    path[n] = 0;
    return got == 0 && end && n != 0;
}

static int is_exe(const char *path)
{
    unsigned n = strlen(path);
    return n > 4 && path[n-4] == '.' &&
        (path[n-3] == 'e' || path[n-3] == 'E') &&
        (path[n-2] == 'x' || path[n-2] == 'X') &&
        (path[n-1] == 'e' || path[n-1] == 'E');
}

int main(int argc, char **argv)
{
    int fd[2], pid, done, status, valid;
    char path[128];
    struct stat st;

    if (argc != 3 || argv[1][0] != '/' || argv[2][0] != '/') {
        fputs("usage: w16-browse /path/to/w16 /path/to/nxselect\n", stderr);
        return 2;
    }
    if (pipe(fd)) {
        perror("W16 Browse: pipe");
        return 1;
    }
    pid = fork();
    if (pid == 0) {
        close(fd[0]);
        if (fd[1] != STDOUT_FILENO) {
            /* ELKS dup2 is F_DUPFD: the target must already be free. */
            close(STDOUT_FILENO);
            if (dup2(fd[1], STDOUT_FILENO) != STDOUT_FILENO)
                _exit(126);
            close(fd[1]);
        }
        execl(argv[2], argv[2], "--ext", "exe", (char *)0);
        _exit(127);
    }
    close(fd[1]);
    if (pid < 0) {
        close(fd[0]);
        perror("W16 Browse: fork");
        return 1;
    }
    valid = read_path(fd[0], path, sizeof(path));
    close(fd[0]);
    do {
        done = waitpid(pid, &status, 0);
    } while (done < 0 && errno == EINTR);
    if (done != pid || !WIFEXITED(status) || WEXITSTATUS(status) || !valid) {
        fputs("W16 Browse: the file picker did not return a selection.\n", stderr);
        return 1;
    }
    if (!strcmp(path, "[]"))
        return 0;
    if (path[0] != '/' || !is_exe(path) ||
        stat(path, &st) || !S_ISREG(st.st_mode)) {
        fputs("W16 Browse: choose a Windows .EXE file.\n", stderr);
        return 1;
    }
    /* Selection is one argument, not a shell command. W16 verifies the NE. */
    execl(argv[1], argv[1], path, (char *)0);
    perror("W16 Browse: start w16");
    return 1;
}
