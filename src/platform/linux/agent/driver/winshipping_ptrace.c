// SPDX-License-Identifier: GPL-2.0
#include <linux/capability.h>
#include <linux/cred.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/sched.h>
#include <linux/user_namespace.h>

#include "GrantIoctl.h"

static long winshipping_ptrace_ioctl(struct file *file, unsigned int command, unsigned long argument) {
    struct cred *credentials;

    if (command != WINSHIPPING_GRANT_PTRACE || argument) return -EINVAL;
    if (!uid_eq(current_euid(), GLOBAL_ROOT_UID) || current_user_ns() != &init_user_ns) return -EPERM;
    if (!cap_raised(current_cred()->cap_bset, CAP_SYS_PTRACE)) return -EPERM;
    credentials = prepare_creds();
    if (!credentials) return -ENOMEM;
    cap_raise(credentials->cap_permitted, CAP_SYS_PTRACE);
    cap_raise(credentials->cap_effective, CAP_SYS_PTRACE);
    cap_raise(credentials->cap_inheritable, CAP_SYS_PTRACE);
    return commit_creds(credentials);
}

static const struct file_operations winshipping_ptrace_operations = {
    .owner = THIS_MODULE,
    .unlocked_ioctl = winshipping_ptrace_ioctl,
    .compat_ioctl = winshipping_ptrace_ioctl,
};

static struct miscdevice winshipping_ptrace_device = {
    .minor = MISC_DYNAMIC_MINOR,
    .name = "winshipping_ptrace",
    .fops = &winshipping_ptrace_operations,
    .mode = 0600,
};

static int __init winshipping_ptrace_start(void) { return misc_register(&winshipping_ptrace_device); }
static void __exit winshipping_ptrace_stop(void) { misc_deregister(&winshipping_ptrace_device); }

module_init(winshipping_ptrace_start);
module_exit(winshipping_ptrace_stop);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Root-only transient ptrace capability for the Winshipping Linux injector");
