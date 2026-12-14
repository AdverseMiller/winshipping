#include "platform/linux/agent/driver/GrantIoctl.h"

#include <fcntl.h>
#include <linux/capability.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <unistd.h>

int main(int argc, char **argv) {
    int device;

    if (argc < 2 || geteuid() != 0) { fprintf(stderr, "run as root with GDB arguments\n"); return 2; }
    device = open("/dev/winshipping_ptrace", O_RDONLY | O_CLOEXEC);
    if (device < 0) { perror("open /dev/winshipping_ptrace"); return 1; }
    if (ioctl(device, WINSHIPPING_GRANT_PTRACE, 0) != 0) { perror("grant CAP_SYS_PTRACE"); close(device); return 1; }
    close(device);
    if (prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_RAISE, CAP_SYS_PTRACE, 0, 0) != 0) { perror("raise ambient CAP_SYS_PTRACE"); return 1; }
    argv[0] = "/usr/bin/gdb";
    execv("/usr/bin/gdb", argv);
    perror("exec gdb");
    return 1;
}
