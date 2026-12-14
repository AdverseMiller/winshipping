// SPDX-License-Identifier: GPL-2.0
#include <linux/compat.h>
#include <linux/cred.h>
#include <linux/fs.h>
#include <linux/mm.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/pid.h>
#include <linux/sched/mm.h>
#include <linux/sched/signal.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/vmalloc.h>

#include "DirectMemoryProtocol.h"

struct wsmem_session {
    struct mutex lock;
    struct task_struct *target;
};

static int wsmem_open(struct inode *inode, struct file *file) {
    struct wsmem_session *session;

    session = kzalloc(sizeof(*session), GFP_KERNEL);
    if (!session) return -ENOMEM;
    mutex_init(&session->lock);
    file->private_data = session;
    return 0;
}

static int wsmem_release(struct inode *inode, struct file *file) {
    struct wsmem_session *session = file->private_data;

    if (session->target) put_task_struct(session->target);
    kfree(session);
    return 0;
}

static long wsmem_bind(struct wsmem_session *session, unsigned long argument) {
    struct task_struct *target;
    struct task_struct *previous;
    struct mm_struct *mm;
    __s32 pid;

    if (copy_from_user(&pid, (void __user *)argument, sizeof(pid))) return -EFAULT;
    if (pid <= 0) return -EINVAL;
    target = get_pid_task(find_vpid(pid), PIDTYPE_PID);
    if (!target) return -ESRCH;
    mm = get_task_mm(target);
    if (!mm) {
        put_task_struct(target);
        return -ESRCH;
    }
    mmput(mm);
    mutex_lock(&session->lock);
    previous = session->target;
    session->target = target;
    mutex_unlock(&session->lock);
    if (previous) put_task_struct(previous);
    return 0;
}

static long wsmem_transfer(struct wsmem_session *session, unsigned long argument, bool writing) {
    struct wsmem_batch request;
    struct wsmem_span *spans;
    unsigned char *buffer;
    long result = 0;
    unsigned int index;

    if (copy_from_user(&request, (void __user *)argument, sizeof(request))) return -EFAULT;
    if (!request.count || request.count > WSMEM_MAX_BATCH || !request.size || request.size > WSMEM_MAX_TRANSFER) return -EINVAL;
    spans = memdup_user(u64_to_user_ptr(request.spans), request.count * sizeof(*spans));
    if (IS_ERR(spans)) return PTR_ERR(spans);
    buffer = kvzalloc(request.size, GFP_KERNEL);
    if (!buffer) {
        kfree(spans);
        return -ENOMEM;
    }
    for (index = 0; index < request.count; ++index) {
        if (!spans[index].size || spans[index].offset > request.size || spans[index].size > request.size - spans[index].offset || spans[index].address > ULONG_MAX - spans[index].size) {
            result = -EINVAL;
            goto out;
        }
    }
    if (writing && copy_from_user(buffer, u64_to_user_ptr(request.data), request.size)) {
        result = -EFAULT;
        goto out;
    }
    mutex_lock(&session->lock);
    if (!session->target) {
        result = -ENOTCONN;
        goto unlock;
    }
    for (index = 0; index < request.count; ++index) {
        struct wsmem_span *span = &spans[index];
        int transferred = access_process_vm(session->target, (unsigned long)span->address, buffer + span->offset, span->size, writing ? FOLL_WRITE : 0);

        if (transferred != span->size) {
            result = -EFAULT;
            break;
        }
    }
unlock:
    mutex_unlock(&session->lock);
    if (!result && !writing && copy_to_user(u64_to_user_ptr(request.data), buffer, request.size)) result = -EFAULT;
out:
    kvfree(buffer);
    kfree(spans);
    return result;
}

static long wsmem_ioctl(struct file *file, unsigned int command, unsigned long argument) {
    struct wsmem_session *session = file->private_data;

    if (command == WSMEM_BIND) return wsmem_bind(session, argument);
    if (command == WSMEM_READ) return wsmem_transfer(session, argument, false);
    if (command == WSMEM_WRITE) return wsmem_transfer(session, argument, true);
    return -ENOTTY;
}

static const struct file_operations wsmem_operations = {
    .owner = THIS_MODULE,
    .open = wsmem_open,
    .release = wsmem_release,
    .unlocked_ioctl = wsmem_ioctl,
    .compat_ioctl = compat_ptr_ioctl,
    .llseek = noop_llseek,
};

static struct miscdevice wsmem_device = {
    .minor = MISC_DYNAMIC_MINOR,
    .name = "winshipping_mem",
    .fops = &wsmem_operations,
    .mode = 0600,
};

static int __init wsmem_init(void) {
    return misc_register(&wsmem_device);
}

static void __exit wsmem_exit(void) {
    misc_deregister(&wsmem_device);
}

module_init(wsmem_init);
module_exit(wsmem_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Direct batched process memory access for Winshipping");
