#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>
#include <stdio.h>
#include <sys/resource.h>

int main(int argc, char **argv) {
    int s[2];
    char fd[32];
    struct rlimit lim;
    if (argc < 3) return 1;
    if (!getrlimit(RLIMIT_NOFILE, &lim)) {
        lim.rlim_cur = lim.rlim_max;
        setrlimit(RLIMIT_NOFILE, &lim);
    }
    if (socketpair(AF_UNIX, SOCK_SEQPACKET, 0, s)) {perror("socketpair");return 1;}
    pid_t pid = fork();
    if (pid < 0) {perror("fork");return 1;}
    if (!pid) {
        close(s[0]);
        snprintf(fd, sizeof(fd), "%d", s[1]);
        execl(argv[1], argv[1], "--socket-fd", fd, (char *)NULL);
        perror("render_server");
        _exit(1);
    }
    close(s[1]);
    snprintf(fd, sizeof(fd), "%d", s[0]);
    if(setenv("AIRDROID_RENDER_SERVER_FD",fd,1))return 1;
    execv(argv[2], &argv[2]);
    perror("qemu");
    return 1;
}
