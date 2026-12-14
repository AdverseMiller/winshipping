// SPDX-License-Identifier: GPL-2.0
#include <linux/errno.h>
#include <linux/ktime.h>
#include <linux/mm.h>
#include <linux/sched/mm.h>
#include <linux/sched/task_stack.h>
#include <linux/uaccess.h>
#include <asm/fpu/api.h>
#include <asm/fpu/types.h>
#include <asm/processor.h>
#include <asm/processor-flags.h>

#include "CallState.h"

static bool ws_call_stack_usable(struct ws_call_state *state, unsigned long old_sp, unsigned long new_sp) {
    struct vm_area_struct *vma;
    struct mm_struct *mm = current->mm;
    unsigned long frame_end = new_sp + WSCALL_PARAMETER_OFFSET + state->parameter_size;
    bool usable = false;

    if (!mm || new_sp < state->expected_stack_low || old_sp >= state->expected_stack_high || frame_end >= old_sp - 128 || frame_end < new_sp) return false;
    if (!mmap_read_trylock(mm)) return false;
    vma = find_vma(mm, new_sp);
    if (vma && vma->vm_start <= new_sp && vma->vm_end > old_sp && (vma->vm_flags & (VM_READ | VM_WRITE)) == (VM_READ | VM_WRITE) && !(vma->vm_flags & VM_EXEC)) usable = true;
    mmap_read_unlock(mm);
    return usable;
}

static int ws_call_save_xstate(struct ws_call_state *state) {
    struct fpstate *fpstate;
    int result = 0;

    kernel_fpu_begin_mask(KFPU_MXCSR);
    fpstate = x86_task_fpu(current)->fpstate;
    if (!fpstate || !fpstate->size || fpstate->size > WSCALL_XSTATE_CAPACITY) {
        result = -EOVERFLOW;
    } else {
        state->saved_fpstate = fpstate;
        state->xstate_size = fpstate->size;
        state->xstate_features = fpstate->xfeatures;
        state->xstate_xfd = fpstate->xfd;
        memcpy(state->xstate_image, &fpstate->regs, state->xstate_size);
    }
    kernel_fpu_end();
    return result;
}

static int ws_call_restore_xstate(struct ws_call_state *state) {
    struct fpstate *fpstate;
    int result = 0;

    kernel_fpu_begin_mask(KFPU_MXCSR);
    fpstate = x86_task_fpu(current)->fpstate;
    if (fpstate != state->saved_fpstate || !fpstate || fpstate->size != state->xstate_size || fpstate->xfeatures != state->xstate_features || fpstate->xfd != state->xstate_xfd) {
        result = -EUCLEAN;
    } else {
        memcpy(&fpstate->regs, state->xstate_image, state->xstate_size);
    }
    kernel_fpu_end();
    return result;
}

static void ws_call_finish(struct ws_call_state *state, int status) {
    state->status = status;
    atomic_set(&state->stage, WS_CALL_DONE);
}

static void ws_call_retry_capture(struct ws_call_state *state) {
    atomic_set(&state->stage, WS_CALL_QUEUED);
    hrtimer_start(&state->timer, ns_to_ktime(WSCALL_CAPTURE_RETRY_US * 1000ULL), HRTIMER_MODE_REL);
}

static void ws_call_record_capture(struct ws_call_state *state, const struct pt_regs *regs) {
    u32 index;

    state->last_rip = regs->ip;
    state->last_sp = regs->sp;
    for (index = 0; index < state->sample_count; index++) {
        if (state->samples[index].rip == regs->ip) {
            state->samples[index].count++;
            return;
        }
    }
    if (state->sample_count == WSCALL_MAX_SAMPLES) {
        state->sample_overflow++;
        return;
    }
    index = state->sample_count++;
    state->samples[index].rip = regs->ip;
    state->samples[index].count = 1;
}

void ws_call_enter(struct callback_head *work) {
    union { void (*typed)(struct completion *); void (*tail)(struct callback_head *); } completion_call = {.typed = complete};
    union { void (*typed)(struct mutex *); void (*tail)(struct callback_head *); } unlock_call = {.typed = mutex_unlock};
    struct ws_call_state *state = container_of(work, struct ws_call_state, enter_work);
    struct pt_regs *regs;
    unsigned long new_sp;
    u64 return_address;
    int result;
    bool notify_enter = false;
    bool notify_done = false;

    mutex_lock(&state->work_lock);
    if (atomic_read(&state->cancel_requested)) {
        ws_call_finish(state, -ECANCELED);
        notify_enter = true;
        notify_done = true;
        goto out;
    }
    if (current != state->target || (current->flags & PF_EXITING)) {
        ws_call_finish(state, -ESRCH);
        notify_enter = true;
        notify_done = true;
        goto out;
    }
    regs = task_pt_regs(current);
    state->capture_checks++;
    ws_call_record_capture(state, regs);
    if ((state->flags & WSCALL_ENTRY_BP) && (state->entry_disable_status || state->return_disable_status)) {
        ws_call_finish(state, state->entry_disable_status ? state->entry_disable_status : state->return_disable_status);
        notify_enter = true;
        notify_done = true;
        goto out;
    }
    if (!user_mode(regs) || regs->ip < state->safe_rip_start || regs->ip >= state->safe_rip_end || (state->expected_manager && regs->cx != state->expected_manager) || regs->sp <= WSCALL_STACK_GAP + WSCALL_PARAMETER_OFFSET + state->parameter_size + 256) {
        if (state->capture_checks >= state->max_capture_checks) {
            ws_call_finish(state, -ETIMEDOUT);
            notify_enter = true;
            notify_done = true;
            goto out;
        }
        if (state->flags & WSCALL_ENTRY_BP) {
            ws_call_finish(state, -EAGAIN);
            notify_enter = true;
            notify_done = true;
        } else {
            ws_call_retry_capture(state);
        }
        goto out;
    }
    if (!ws_call_identity_matches(state)) {
        ws_call_finish(state, -ESTALE);
        notify_enter = true;
        notify_done = true;
        goto out;
    }
    new_sp = ((regs->sp - WSCALL_STACK_GAP) & ~0xFUL) - 8;
    if (!ws_call_stack_usable(state, regs->sp, new_sp)) {
        if (state->capture_checks >= state->max_capture_checks) {
            ws_call_finish(state, -ETIMEDOUT);
            notify_enter = true;
            notify_done = true;
            goto out;
        }
        if (state->flags & WSCALL_ENTRY_BP) {
            ws_call_finish(state, -EAGAIN);
            notify_enter = true;
            notify_done = true;
        } else {
            ws_call_retry_capture(state);
        }
        goto out;
    }
    if (state->flags & WSCALL_DRY_RUN) {
        ws_call_finish(state, 0);
        notify_enter = true;
        notify_done = true;
        goto out;
    }
    state->saved_regs = *regs;
    result = ws_call_save_xstate(state);
    if (result) {
        ws_call_finish(state, result);
        notify_enter = true;
        notify_done = true;
        goto out;
    }
    state->call_sp = new_sp;
    state->stack_size = WSCALL_PARAMETER_OFFSET + state->parameter_size;
    state->user_parameters = new_sp + WSCALL_PARAMETER_OFFSET;
    if (copy_from_user(state->stack_original, (const void __user *)new_sp, state->stack_size)) {
        ws_call_finish(state, -EFAULT);
        notify_enter = true;
        notify_done = true;
        goto out;
    }
    return_address = state->spin;
    if (copy_to_user((void __user *)new_sp, &return_address, sizeof(return_address)) || copy_to_user((void __user *)state->user_parameters, state->parameters, state->parameter_size)) {
        result = copy_to_user((void __user *)new_sp, state->stack_original, state->stack_size) ? -EUCLEAN : -EFAULT;
        ws_call_finish(state, result);
        notify_enter = true;
        notify_done = true;
        goto out;
    }
    state->injected_ns = ktime_get_ns();
    state->restore_delay_us = WSCALL_RESTORE_FIRST_US;
    atomic_set(&state->stage, WS_CALL_RUNNING);
    regs->ip = state->entry;
    regs->sp = new_sp;
    regs->cx = state->object;
    regs->dx = state->function;
    regs->r8 = state->user_parameters;
    regs->r9 = 0;
    regs->orig_ax = -1L;
    regs->flags &= ~(X86_EFLAGS_TF | X86_EFLAGS_DF | X86_EFLAGS_RF);
    if (!(state->flags & WSCALL_RETURN_BP)) hrtimer_start(&state->timer, ns_to_ktime(WSCALL_RESTORE_FIRST_US * 1000ULL), HRTIMER_MODE_REL);
    notify_enter = true;

out:
    if (notify_enter) {
        mutex_unlock(&state->work_lock);
        if (notify_done) complete(&state->done);
        [[clang::musttail]] return completion_call.tail((struct callback_head *)&state->entered);
    }
    [[clang::musttail]] return unlock_call.tail((struct callback_head *)&state->work_lock);
}

void ws_call_restore(struct callback_head *work) {
    union { void (*typed)(struct completion *); void (*tail)(struct callback_head *); } completion_call = {.typed = complete};
    union { void (*typed)(struct mutex *); void (*tail)(struct callback_head *); } unlock_call = {.typed = mutex_unlock};
    struct ws_call_state *state = container_of(work, struct ws_call_state, restore_work);
    struct pt_regs *regs;
    int result;
    bool notify_done = false;

    mutex_lock(&state->work_lock);
    if (current != state->target || (current->flags & PF_EXITING)) {
        ws_call_finish(state, -ESRCH);
        notify_done = true;
        goto out;
    }
    regs = task_pt_regs(current);
    state->restore_checks++;
    if (!user_mode(regs) || regs->ip != state->spin) {
        if (state->restore_checks >= state->max_restore_checks) {
            state->status = -ETIMEDOUT;
            atomic_set(&state->stage, WS_CALL_STALLED);
            notify_done = true;
            goto out;
        }
        state->restore_delay_us = min(state->restore_delay_us * 2, WSCALL_RESTORE_MAX_US);
        atomic_set(&state->stage, WS_CALL_RUNNING);
        hrtimer_start(&state->timer, ns_to_ktime(state->restore_delay_us * 1000ULL), HRTIMER_MODE_REL);
        goto out;
    }
    if (!state->parameters_captured) {
        state->parameter_status = copy_from_user(state->parameters, (const void __user *)state->user_parameters, state->parameter_size) ? -EFAULT : 0;
        state->parameters_captured = true;
    }
    if (regs->sp != state->call_sp + 8) state->parameter_status = -EUCLEAN;
    result = copy_to_user((void __user *)state->call_sp, state->stack_original, state->stack_size) ? -EUCLEAN : 0;
    if (ws_call_restore_xstate(state)) result = -EUCLEAN;
    *regs = state->saved_regs;
    state->completed_ns = ktime_get_ns();
    ws_call_finish(state, result ? result : state->return_disable_status ? state->return_disable_status : state->parameter_status);
    notify_done = true;
    goto out;
out:
    if (notify_done) {
        mutex_unlock(&state->work_lock);
        [[clang::musttail]] return completion_call.tail((struct callback_head *)&state->done);
    }
    [[clang::musttail]] return unlock_call.tail((struct callback_head *)&state->work_lock);
}

enum hrtimer_restart ws_call_timer(struct hrtimer *timer) {
    struct ws_call_state *state = container_of(timer, struct ws_call_state, timer);
    int stage = atomic_read(&state->stage);
    int result;

    if (stage == WS_CALL_QUEUED && atomic_cmpxchg(&state->stage, WS_CALL_QUEUED, WS_CALL_ENTER_QUEUED) == WS_CALL_QUEUED) {
        result = ws_task_work_add_call(state->target, &state->enter_work, TWA_RESUME);
        if (!result) return HRTIMER_NORESTART;
        ws_call_finish(state, result);
        complete(&state->entered);
        complete(&state->done);
    } else if (stage == WS_CALL_RUNNING && atomic_cmpxchg(&state->stage, WS_CALL_RUNNING, WS_CALL_RESTORE_QUEUED) == WS_CALL_RUNNING) {
        result = ws_task_work_add_call(state->target, &state->restore_work, TWA_RESUME);
        if (!result) return HRTIMER_NORESTART;
        if (result == -ESRCH || (state->target->flags & PF_EXITING)) {
            ws_call_finish(state, -ESRCH);
            complete(&state->done);
        } else {
            atomic_set(&state->stage, WS_CALL_RUNNING);
            hrtimer_forward_now(timer, ns_to_ktime(WSCALL_RESTORE_MAX_US * 1000ULL));
            return HRTIMER_RESTART;
        }
    }
    return HRTIMER_NORESTART;
}
