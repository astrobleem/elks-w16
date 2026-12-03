/* SPDX-License-Identifier: MIT */
/* Run the external Nano-X picker before loading any Win16 segments. */
#include <errno.h>
#include <stdio.h>
#include <signal.h>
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

static int wait_for(int pid, int *status)
{
    int done;
    do {
        done = waitpid(pid, status, 0);
    } while (done < 0 && errno == EINTR);
    return done == pid;
}

static int owned_server;
static void interrupted(int sig)
{
    if (owned_server > 0)
        kill(owned_server, SIGTERM);
    _exit(128 + sig);
}

static int start_server(const char *server, const char *socket)
{
    int i, status;

    if (access(socket, F_OK) == 0)
        return 0;
    signal(SIGINT, interrupted);
    signal(SIGTERM, interrupted);
    owned_server = fork();
    if (owned_server == 0) {
        execl(server, server, "-p", (char *)0);
        _exit(127);
    }
    if (owned_server < 0)
        return 0;
    for (i = 0; i < 8; ++i) {
        if (waitpid(owned_server, &status, WNOHANG) == owned_server) {
            owned_server = 0;
            return 0;
        }
        if (access(socket, F_OK) == 0)
            return 1;
        sleep(1);
    }
    return 0;
}

static int choose_and_run(char **argv)
{
    int fd[2], pid, status, valid;
    char path[128];
    struct stat st;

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
    if (!wait_for(pid, &status) || !WIFEXITED(status) ||
        WEXITSTATUS(status) || !valid) {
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
    if (!owned_server) {
        execl(argv[1], argv[1], path, (char *)0);
    } else {
        pid = fork();
        if (pid == 0) {
            execl(argv[1], argv[1], path, (char *)0);
            perror("W16 Browse: start w16");
            _exit(127);
        }
        if (pid > 0 && wait_for(pid, &status))
            return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
    }
    perror("W16 Browse: start w16");
    return 1;
}

int main(int argc, char **argv)
{
    int rc, status;

    if ((argc != 3 && argc != 5) || argv[1][0] != '/' ||
        argv[2][0] != '/' || (argc == 5 && (argv[3][0] != '/' || argv[4][0] != '/'))) {
        fputs("usage: w16-browse /w16 /nxselect [/nano-x /socket]\n", stderr);
        return 2;
    }
    if (argc == 5 && !start_server(argv[3], argv[4])) {
        fputs("W16 Browse: could not start the matching Nano-X server.\n", stderr);
        rc = 1;
    } else {
        rc = choose_and_run(argv);
    }
    /* Reap only the server we started. A live desktop belongs to its caller. */
    if (owned_server > 0) {
        kill(owned_server, SIGTERM);
        wait_for(owned_server, &status);
    }
    return rc;
}
