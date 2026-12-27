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
    // NVIDIA's resource manager provides a Vulkan ICD but no DRM render
    // node. Match airDroid's Zink path for QEMU's surfaceless EGL only.
    // Keep the separate Venus server on the native Vulkan driver.
    const char* vendor = "/boot/system/lib/summit-webkit/mesa/egl_vendor.d/50_mesa.json";
    if (access("/dev/nvidiactl", F_OK) == 0 && access("/dev/dri/renderD128", F_OK) != 0
        && access(vendor, R_OK) == 0) {
        if (setenv("__EGL_VENDOR_LIBRARY_FILENAMES", vendor, 1)
            || setenv("LIBRARY_PATH", "/boot/system/lib/summit-webkit/mesa/lib:%A/lib:"
                "/boot/home/config/non-packaged/lib:/boot/home/config/lib:"
                "/boot/system/non-packaged/lib:/boot/system/lib", 1)) {
            perror("EGL environment");
            return 1;
        }
    }
    execv(argv[2], &argv[2]);
    perror("qemu");
    return 1;
}
