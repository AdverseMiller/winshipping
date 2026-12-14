// SPDX-License-Identifier: GPL-2.0
#include <linux/errno.h>
#include <linux/hw_breakpoint.h>
#include <linux/ktime.h>
#include <linux/perf_event.h>
#include <asm/ptrace.h>

#include "CallState.h"

static void ws_call_entry_hit(struct perf_event *event, struct perf_sample_data *sample, struct pt_regs *regs) {
    union { void (*typed)(struct completion *); void (*tail)(struct perf_event *, struct perf_sample_data *, struct pt_regs *); } completion_call = {.typed = complete};
    struct ws_call_state *state = event->overflow_handler_context;
    u64 started = ktime_get_mono_fast_ns();
    struct perf_event_attr attributes;
    int result;

    (void)sample;
    if (current != state->target || !user_mode(regs) || regs->ip != state->safe_rip_start || (state->expected_manager && regs->cx != state->expected_manager)) return;
    if (atomic_cmpxchg(&state->stage, WS_CALL_QUEUED, WS_CALL_ENTER_QUEUED) != WS_CALL_QUEUED) return;
    state->entry_hit_ns = started;
    attributes = event->attr;
    attributes.disabled = 1;
    state->entry_disable_status = modify_user_hw_breakpoint(event, &attributes);
    result = ws_task_work_add_call(state->target, &state->enter_work, TWA_RESUME);
    state->entry_handler_ns = ktime_get_mono_fast_ns() - started;
    if (!result) return;
    state->status = result;
    atomic_set(&state->stage, WS_CALL_DONE);
    complete(&state->done);
    [[clang::musttail]] return completion_call.tail((struct perf_event *)&state->entered, sample, regs);
}

static void ws_call_return_hit(struct perf_event *event, struct perf_sample_data *sample, struct pt_regs *regs) {
    union { void (*typed)(struct completion *); void (*tail)(struct perf_event *, struct perf_sample_data *, struct pt_regs *); } completion_call = {.typed = complete};
    struct ws_call_state *state = event->overflow_handler_context;
    u64 started = ktime_get_mono_fast_ns();
    struct perf_event_attr attributes;
    int result;

    (void)sample;
    if (current != state->target || !user_mode(regs) || regs->ip != state->spin) return;
    state->return_hit_ns = started;
    attributes = event->attr;
    attributes.disabled = 1;
    state->return_disable_status = modify_user_hw_breakpoint(event, &attributes);
    if (atomic_cmpxchg(&state->stage, WS_CALL_RUNNING, WS_CALL_RESTORE_QUEUED) != WS_CALL_RUNNING) {
        if (!state->return_disable_status) state->return_disable_status = -EAGAIN;
        state->return_handler_ns = ktime_get_mono_fast_ns() - started;
        return;
    }
    result = ws_task_work_add_call(state->target, &state->restore_work, TWA_RESUME);
    state->return_handler_ns = ktime_get_mono_fast_ns() - started;
    if (!result) return;
    state->status = result;
    atomic_set(&state->stage, WS_CALL_STALLED);
    [[clang::musttail]] return completion_call.tail((struct perf_event *)&state->done, sample, regs);
}

static struct perf_event *ws_call_register_breakpoint(struct ws_call_state *state, u64 address, perf_overflow_handler_t handler) {
    struct perf_event_attr attributes;

    hw_breakpoint_init(&attributes);
    attributes.bp_addr = address;
    attributes.bp_len = HW_BREAKPOINT_LEN_8;
    attributes.bp_type = HW_BREAKPOINT_X;
    attributes.exclude_kernel = 1;
    attributes.exclude_hv = 1;
    attributes.disabled = 1;
    return register_user_hw_breakpoint(&attributes, handler, state, state->target);
}

int ws_call_arm_breakpoints(struct ws_call_state *state) {
    int result;

    if (state->flags & WSCALL_RETURN_BP) {
        state->return_breakpoint = ws_call_register_breakpoint(state, state->spin, ws_call_return_hit);
        if (IS_ERR(state->return_breakpoint)) {
            result = PTR_ERR(state->return_breakpoint);
            state->return_breakpoint = NULL;
            return result;
        }
    }
    state->entry_breakpoint = ws_call_register_breakpoint(state, state->safe_rip_start, ws_call_entry_hit);
    if (IS_ERR(state->entry_breakpoint)) {
        result = PTR_ERR(state->entry_breakpoint);
        state->entry_breakpoint = NULL;
        ws_call_disarm_breakpoints(state);
        return result;
    }
    state->armed_ns = ktime_get_mono_fast_ns();
    atomic_set(&state->stage, WS_CALL_QUEUED);
    if (state->return_breakpoint) perf_event_enable(state->return_breakpoint);
    perf_event_enable(state->entry_breakpoint);
    return 0;
}

void ws_call_disarm_breakpoints(struct ws_call_state *state) {
    if (state->entry_breakpoint) {
        unregister_hw_breakpoint(state->entry_breakpoint);
        state->entry_breakpoint = NULL;
    }
    if (state->return_breakpoint) {
        unregister_hw_breakpoint(state->return_breakpoint);
        state->return_breakpoint = NULL;
    }
}
