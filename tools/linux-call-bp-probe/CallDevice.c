// SPDX-License-Identifier: GPL-2.0
#include <linux/compat.h>
#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/jiffies.h>
#include <linux/kallsyms.h>
#include <linux/mm.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/pid.h>
#include <linux/sched/mm.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/vmalloc.h>

#include "CallState.h"

struct ws_call_state ws_call;
ws_task_work_add_fn ws_task_work_add_call;
ws_task_work_cancel_fn ws_task_work_cancel_call;

static unsigned long task_work_add_address;
static unsigned long task_work_cancel_address;
static bool ws_call_module_held;

module_param(task_work_add_address, ulong, 0400);
module_param(task_work_cancel_address, ulong, 0400);

static bool ws_call_symbol_matches(unsigned long address, const char *expected) {
    char symbol[KSYM_SYMBOL_LEN];
    size_t length = strlen(expected);

    if (!address) return false;
    sprint_symbol(symbol, address);
    return !strncmp(symbol, expected, length) && !strncmp(symbol + length, "+0x0/", 5);
}

static bool ws_call_executable(struct mm_struct *mm, u64 address) {
    struct vm_area_struct *vma = find_vma(mm, address);

    return vma && vma->vm_start <= address && vma->vm_end > address && (vma->vm_flags & (VM_READ | VM_EXEC)) == (VM_READ | VM_EXEC) && !(vma->vm_flags & VM_WRITE);
}

static bool ws_call_writable(struct mm_struct *mm, u64 address) {
    struct vm_area_struct *vma = find_vma(mm, address);

    return vma && vma->vm_start <= address && vma->vm_end > address && (vma->vm_flags & (VM_READ | VM_WRITE)) == (VM_READ | VM_WRITE) && !(vma->vm_flags & VM_EXEC);
}

static bool ws_call_readable_data(struct mm_struct *mm, u64 address, u64 size) {
    struct vm_area_struct *vma = find_vma(mm, address);

    return vma && vma->vm_start <= address && vma->vm_end >= address + size && address + size >= address && (vma->vm_flags & VM_READ) && !(vma->vm_flags & VM_EXEC);
}

static int ws_call_validate_target(struct task_struct *target, const struct ws_call_request *request) {
    struct mm_struct *mm;
    u8 spin_bytes[2];
    bool mapped;

    if (!request->safe_rip_start || request->safe_rip_end <= request->safe_rip_start || request->safe_rip_end - request->safe_rip_start > 0x10000 || request->expected_stack_low < 0x10000 || request->expected_stack_high <= request->expected_stack_low) return -EINVAL;
    if (!(request->flags & WSCALL_DRY_RUN) && (!request->entry || !request->spin)) return -EINVAL;
    if (request->expected_stack_high - request->expected_stack_low < WSCALL_STACK_GAP + WSCALL_PARAMETER_OFFSET + request->parameter_size + 256) return -EINVAL;
    mm = get_task_mm(target);
    if (!mm) return -ESRCH;
    mmap_read_lock(mm);
    mapped = ws_call_executable(mm, request->safe_rip_start) && ws_call_executable(mm, request->safe_rip_end - 1);
    if (request->expected_manager) mapped = mapped && ws_call_writable(mm, request->expected_manager);
    if (request->expected_object_slot) mapped = mapped && ws_call_readable_data(mm, request->expected_object_slot, sizeof(u64));
    if (!(request->flags & WSCALL_DRY_RUN)) mapped = mapped && ws_call_executable(mm, request->entry) && ws_call_executable(mm, request->spin) && ws_call_executable(mm, request->spin + 1);
    mmap_read_unlock(mm);
    mmput(mm);
    if (!mapped) return -EACCES;
    if (!(request->flags & WSCALL_DRY_RUN)) {
        if (access_process_vm(target, (unsigned long)request->spin, spin_bytes, sizeof(spin_bytes), 0) != sizeof(spin_bytes)) return -EFAULT;
        if (spin_bytes[0] != 0xEB || spin_bytes[1] != 0xFE) return -EINVAL;
    }
    return 0;
}

static void ws_call_copy_result(struct ws_call_request *request) {
    mutex_lock(&ws_call.work_lock);
    request->abi_version = WSCALL_ABI_VERSION;
    request->abi_size = sizeof(*request);
    request->stage = atomic_read(&ws_call.stage);
    request->entry = ws_call.entry;
    request->object = ws_call.object;
    request->function = ws_call.function;
    request->expected_manager = ws_call.expected_manager;
    request->expected_world_slot = ws_call.expected_world_slot;
    request->expected_world = ws_call.expected_world;
    request->expected_controller_slot = ws_call.expected_controller_slot;
    request->expected_controller = ws_call.expected_controller;
    request->expected_object_slot = ws_call.expected_object_slot;
    request->expected_object_outer = ws_call.expected_object_outer;
    request->expected_object_name = ws_call.expected_object_name;
    request->expected_object_class = ws_call.expected_object_class;
    request->expected_object_vtable = ws_call.expected_object_vtable;
    request->expected_function_outer = ws_call.expected_function_outer;
    request->expected_function_class = ws_call.expected_function_class;
    request->expected_function_native_thunk = ws_call.expected_function_native_thunk;
    request->expected_function_name_token = ws_call.expected_function_name_token;
    request->expected_function_encoded_parms_size = ws_call.expected_function_encoded_parms_size;
    request->status = ws_call.status;
    request->xstate_size = ws_call.xstate_size;
    request->injected_ns = ws_call.injected_ns;
    request->completed_ns = ws_call.completed_ns;
    request->armed_ns = ws_call.armed_ns;
    request->entry_hit_ns = ws_call.entry_hit_ns;
    request->return_hit_ns = ws_call.return_hit_ns;
    request->entry_handler_ns = ws_call.entry_handler_ns;
    request->return_handler_ns = ws_call.return_handler_ns;
    request->entry_disable_status = ws_call.entry_disable_status;
    request->return_disable_status = ws_call.return_disable_status;
    request->capture_checks = ws_call.capture_checks;
    request->restore_checks = ws_call.restore_checks;
    request->max_restore_checks = ws_call.max_restore_checks;
    request->sample_count = ws_call.sample_count;
    request->sample_overflow = ws_call.sample_overflow;
    request->last_rip = ws_call.last_rip;
    request->last_sp = ws_call.last_sp;
    memcpy(request->samples, ws_call.samples, sizeof(request->samples));
    if (request->stage == WS_CALL_DONE && ws_call.target) memcpy(request->parameters, ws_call.parameters, ws_call.parameter_size);
    mutex_unlock(&ws_call.work_lock);
}

static void ws_call_cleanup_locked(void) {
    ws_call_disarm_breakpoints(&ws_call);
    mutex_lock(&ws_call.work_lock);
    hrtimer_cancel(&ws_call.timer);
    if (ws_call.target) {
        ws_task_work_cancel_call(ws_call.target, &ws_call.enter_work);
        ws_task_work_cancel_call(ws_call.target, &ws_call.restore_work);
        put_task_struct(ws_call.target);
        ws_call.target = NULL;
    }
    ws_call.saved_fpstate = NULL;
    ws_call.user_parameters = 0;
    atomic_set(&ws_call.stage, WS_CALL_IDLE);
    mutex_unlock(&ws_call.work_lock);
    if (ws_call_module_held) {
        ws_call_module_held = false;
        module_put(THIS_MODULE);
    }
}

static void ws_call_initialize_locked(struct task_struct *target, const struct ws_call_request *request) {
    ws_call.target = target;
    ws_call.entry = request->entry;
    ws_call.object = request->object;
    ws_call.function = request->function;
    ws_call.safe_rip_start = request->safe_rip_start;
    ws_call.safe_rip_end = request->safe_rip_end;
    ws_call.expected_manager = request->expected_manager;
    ws_call.expected_world_slot = request->expected_world_slot;
    ws_call.expected_world = request->expected_world;
    ws_call.expected_controller_slot = request->expected_controller_slot;
    ws_call.expected_controller = request->expected_controller;
    ws_call.expected_object_slot = request->expected_object_slot;
    ws_call.expected_object_outer = request->expected_object_outer;
    ws_call.expected_object_name = request->expected_object_name;
    ws_call.expected_object_class = request->expected_object_class;
    ws_call.expected_object_vtable = request->expected_object_vtable;
    ws_call.expected_function_outer = request->expected_function_outer;
    ws_call.expected_function_class = request->expected_function_class;
    ws_call.expected_function_native_thunk = request->expected_function_native_thunk;
    ws_call.expected_function_name_token = request->expected_function_name_token;
    ws_call.expected_function_encoded_parms_size = request->expected_function_encoded_parms_size;
    ws_call.spin = request->spin;
    ws_call.expected_stack_low = request->expected_stack_low;
    ws_call.expected_stack_high = request->expected_stack_high;
    ws_call.parameter_size = request->parameter_size;
    ws_call.flags = request->flags;
    ws_call.max_capture_checks = request->max_capture_checks ? request->max_capture_checks : 32;
    ws_call.max_restore_checks = request->max_restore_checks ? request->max_restore_checks : 1000;
    ws_call.status = 0;
    ws_call.xstate_size = 0;
    ws_call.injected_ns = 0;
    ws_call.completed_ns = 0;
    ws_call.armed_ns = 0;
    ws_call.entry_hit_ns = 0;
    ws_call.return_hit_ns = 0;
    ws_call.entry_handler_ns = 0;
    ws_call.return_handler_ns = 0;
    ws_call.entry_disable_status = 0;
    ws_call.return_disable_status = 0;
    ws_call.entry_breakpoint = NULL;
    ws_call.return_breakpoint = NULL;
    ws_call.capture_checks = 0;
    ws_call.restore_checks = 0;
    ws_call.sample_count = 0;
    ws_call.sample_overflow = 0;
    ws_call.last_rip = 0;
    ws_call.last_sp = 0;
    memset(ws_call.samples, 0, sizeof(ws_call.samples));
    ws_call.stack_size = 0;
    ws_call.call_sp = 0;
    ws_call.parameter_status = 0;
    ws_call.parameters_captured = false;
    atomic_set(&ws_call.cancel_requested, 0);
    memcpy(ws_call.parameters, request->parameters, request->parameter_size);
    reinit_completion(&ws_call.entered);
    reinit_completion(&ws_call.done);
    init_task_work(&ws_call.enter_work, ws_call_enter);
    init_task_work(&ws_call.restore_work, ws_call_restore);
    atomic_set(&ws_call.stage, WS_CALL_ENTER_QUEUED);
}

static bool ws_call_stop_before_injection_locked(void) {
    int stage;
    bool finished = false;

    atomic_set(&ws_call.cancel_requested, 1);
    mutex_lock(&ws_call.work_lock);
    stage = atomic_read(&ws_call.stage);
    if (stage == WS_CALL_RUNNING || stage == WS_CALL_RESTORE_QUEUED || stage == WS_CALL_STALLED) {
        mutex_unlock(&ws_call.work_lock);
        return false;
    }
    if (stage == WS_CALL_QUEUED && atomic_cmpxchg(&ws_call.stage, WS_CALL_QUEUED, WS_CALL_DONE) == WS_CALL_QUEUED) finished = true;
    mutex_unlock(&ws_call.work_lock);
    ws_call_disarm_breakpoints(&ws_call);
    hrtimer_cancel(&ws_call.timer);
    mutex_lock(&ws_call.work_lock);
    stage = atomic_read(&ws_call.stage);
    if (!finished && stage == WS_CALL_ENTER_QUEUED && ws_task_work_cancel_call(ws_call.target, &ws_call.enter_work)) {
        atomic_set(&ws_call.stage, WS_CALL_DONE);
        finished = true;
    }
    if (!finished && atomic_read(&ws_call.stage) == WS_CALL_DONE && completion_done(&ws_call.done)) finished = true;
    mutex_unlock(&ws_call.work_lock);
    return finished;
}

static long ws_call_run(unsigned long argument) {
    struct ws_call_request *request;
    struct task_struct *target;
    struct pid *pid;
    unsigned long timeout;
    long result = 0;
    bool finished = false;

    request = memdup_user((void __user *)argument, sizeof(*request));
    if (IS_ERR(request)) return PTR_ERR(request);
    if (request->abi_version != WSCALL_ABI_VERSION || request->abi_size != sizeof(*request) || request->tid <= 0 || request->parameter_size > WSCALL_MAX_PARAMETERS || !request->timeout_ms || request->timeout_ms > 5000 || request->flags & ~(WSCALL_DRY_RUN | WSCALL_ENTRY_BP | WSCALL_RETURN_BP) || !(request->flags & WSCALL_ENTRY_BP) || ((request->flags & WSCALL_DRY_RUN) && (request->flags & WSCALL_RETURN_BP)) || request->max_capture_checks > 5000 || request->max_restore_checks > 5000 || !ws_call_identity_request_valid(request)) {
        result = -EINVAL;
        goto out;
    }
    mutex_lock(&ws_call.lock);
    if (atomic_read(&ws_call.stage) != WS_CALL_IDLE) {
        result = -EBUSY;
        goto unlock;
    }
    pid = find_get_pid(request->tid);
    if (!pid) {
        result = -ESRCH;
        goto unlock;
    }
    target = get_pid_task(pid, PIDTYPE_PID);
    put_pid(pid);
    if (!target) {
        result = -ESRCH;
        goto unlock;
    }
    result = ws_call_validate_target(target, request);
    if (result) {
        put_task_struct(target);
        goto unlock;
    }
    ws_call_initialize_locked(target, request);
    if (!try_module_get(THIS_MODULE)) {
        result = -ENODEV;
        atomic_set(&ws_call.stage, WS_CALL_DONE);
        goto cleanup;
    }
    ws_call_module_held = true;
    result = ws_call_arm_breakpoints(&ws_call);
    if (result) {
        atomic_set(&ws_call.stage, WS_CALL_DONE);
        goto cleanup;
    }
    timeout = msecs_to_jiffies(request->timeout_ms);
    if (!wait_for_completion_timeout(&ws_call.entered, timeout)) {
        finished = ws_call_stop_before_injection_locked();
        ws_call_copy_result(request);
        request->status = -ETIMEDOUT;
        goto report;
    }
    if (atomic_read(&ws_call.stage) == WS_CALL_DONE) {
        if (!wait_for_completion_timeout(&ws_call.done, timeout)) {
            ws_call_copy_result(request);
            request->status = -ETIMEDOUT;
            goto report;
        }
        finished = true;
        ws_call_copy_result(request);
        goto report;
    }
    if (!wait_for_completion_timeout(&ws_call.done, timeout)) {
        ws_call_copy_result(request);
        request->status = -ETIMEDOUT;
        goto report;
    }
    finished = atomic_read(&ws_call.stage) == WS_CALL_DONE;
    ws_call_copy_result(request);
    goto report;

cleanup:
    ws_call_cleanup_locked();
    goto unlock;

report:
    if (finished) ws_call_cleanup_locked();
    if (copy_to_user((void __user *)argument, request, sizeof(*request))) result = -EFAULT;
unlock:
    mutex_unlock(&ws_call.lock);
out:
    kfree(request);
    return result;
}

static long ws_call_status(unsigned long argument) {
    struct ws_call_request *request;
    long result = 0;

    request = kzalloc(sizeof(*request), GFP_KERNEL);
    if (!request) return -ENOMEM;
    request->abi_version = WSCALL_ABI_VERSION;
    request->abi_size = sizeof(*request);
    mutex_lock(&ws_call.lock);
    if (atomic_read(&ws_call.stage) != WS_CALL_IDLE) {
        if (ws_call.target && (ws_call.target->flags & PF_EXITING)) {
            ws_call_disarm_breakpoints(&ws_call);
            hrtimer_cancel(&ws_call.timer);
            mutex_lock(&ws_call.work_lock);
            if (atomic_read(&ws_call.stage) == WS_CALL_QUEUED || atomic_read(&ws_call.stage) == WS_CALL_RUNNING || atomic_read(&ws_call.stage) == WS_CALL_STALLED) {
                atomic_set(&ws_call.stage, WS_CALL_DONE);
                ws_call.status = -ESRCH;
                complete_all(&ws_call.entered);
                complete_all(&ws_call.done);
            }
            mutex_unlock(&ws_call.work_lock);
        }
        request->tid = ws_call.target ? task_pid_nr(ws_call.target) : 0;
        request->parameter_size = ws_call.parameter_size;
        ws_call_copy_result(request);
        if (request->stage == WS_CALL_DONE && completion_done(&ws_call.done)) ws_call_cleanup_locked();
    }
    if (copy_to_user((void __user *)argument, request, sizeof(*request))) result = -EFAULT;
    mutex_unlock(&ws_call.lock);
    kfree(request);
    return result;
}

static long ws_call_retry(unsigned long argument) {
    struct ws_call_request *request;
    long result = 0;

    request = kzalloc(sizeof(*request), GFP_KERNEL);
    if (!request) return -ENOMEM;
    request->abi_version = WSCALL_ABI_VERSION;
    request->abi_size = sizeof(*request);
    mutex_lock(&ws_call.lock);
    mutex_lock(&ws_call.work_lock);
    if (atomic_read(&ws_call.stage) != WS_CALL_STALLED || !ws_call.target || (ws_call.target->flags & PF_EXITING)) {
        result = -EINVAL;
    } else {
        reinit_completion(&ws_call.done);
        ws_call.restore_checks = 0;
        ws_call.status = 0;
        ws_call.restore_delay_us = WSCALL_RESTORE_FIRST_US;
        atomic_set(&ws_call.stage, WS_CALL_RUNNING);
        hrtimer_start(&ws_call.timer, ns_to_ktime(WSCALL_RESTORE_FIRST_US * 1000ULL), HRTIMER_MODE_REL);
    }
    mutex_unlock(&ws_call.work_lock);
    if (!result) ws_call_copy_result(request);
    if (!result && copy_to_user((void __user *)argument, request, sizeof(*request))) result = -EFAULT;
    mutex_unlock(&ws_call.lock);
    kfree(request);
    return result;
}

static long ws_call_ioctl(struct file *file, unsigned int command, unsigned long argument) {
    if (command == WSCALL_RUN) return ws_call_run(argument);
    if (command == WSCALL_STATUS) return ws_call_status(argument);
    if (command == WSCALL_RETRY) return ws_call_retry(argument);
    return -ENOTTY;
}

static const struct file_operations ws_call_operations = {
    .owner = THIS_MODULE,
    .unlocked_ioctl = ws_call_ioctl,
    .compat_ioctl = compat_ptr_ioctl,
    .llseek = noop_llseek,
};

static struct miscdevice ws_call_device = {
    .minor = MISC_DYNAMIC_MINOR,
    .name = "winshipping_call_bp_probe",
    .fops = &ws_call_operations,
    .mode = 0600,
};

static int __init ws_call_init(void) {
    int result;

    if (!ws_call_symbol_matches(task_work_add_address, "task_work_add") || !ws_call_symbol_matches(task_work_cancel_address, "task_work_cancel")) return -EINVAL;
    ws_task_work_add_call = (ws_task_work_add_fn)task_work_add_address;
    ws_task_work_cancel_call = (ws_task_work_cancel_fn)task_work_cancel_address;
    mutex_init(&ws_call.lock);
    mutex_init(&ws_call.work_lock);
    init_completion(&ws_call.entered);
    init_completion(&ws_call.done);
    atomic_set(&ws_call.stage, WS_CALL_IDLE);
    hrtimer_setup(&ws_call.timer, ws_call_timer, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
    ws_call.xstate_allocation = kvzalloc(WSCALL_XSTATE_CAPACITY + 63, GFP_KERNEL);
    if (!ws_call.xstate_allocation) return -ENOMEM;
    ws_call.xstate_image = PTR_ALIGN(ws_call.xstate_allocation, 64);
    result = misc_register(&ws_call_device);
    if (result) kvfree(ws_call.xstate_allocation);
    return result;
}

static void __exit ws_call_exit(void) {
    misc_deregister(&ws_call_device);
    hrtimer_cancel(&ws_call.timer);
    kvfree(ws_call.xstate_allocation);
}

module_init(ws_call_init);
module_exit(ws_call_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("One-shot breakpoint reflected-call probe");
