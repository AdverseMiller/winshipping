#pragma once

#include <linux/atomic.h>
#include <linux/completion.h>
#include <linux/hrtimer.h>
#include <linux/mutex.h>
#include <linux/perf_event.h>
#include <linux/sched.h>
#include <linux/task_work.h>
#include <asm/fpu/types.h>
#include <asm/ptrace.h>

#include "../../src/platform/linux/call/CallProtocol.h"

#define WSCALL_XSTATE_CAPACITY (64U * 1024U)
#define WSCALL_STACK_GAP 0x4000UL
#define WSCALL_PARAMETER_OFFSET 0x88UL
#define WSCALL_CAPTURE_RETRY_US 100U
#define WSCALL_RESTORE_FIRST_US 50U
#define WSCALL_RESTORE_MAX_US 1000U

typedef int (*ws_task_work_add_fn)(struct task_struct *, struct callback_head *, enum task_work_notify_mode);
typedef bool (*ws_task_work_cancel_fn)(struct task_struct *, struct callback_head *);

struct ws_call_state {
    struct mutex lock;
    struct mutex work_lock;
    struct completion entered;
    struct completion done;
    struct hrtimer timer;
    struct callback_head enter_work;
    struct callback_head restore_work;
    struct perf_event *entry_breakpoint;
    struct perf_event *return_breakpoint;
    struct task_struct *target;
    struct pt_regs saved_regs;
    struct fpstate *saved_fpstate;
    void *xstate_allocation;
    void *xstate_image;
    unsigned int xstate_size;
    u64 xstate_features;
    u64 xstate_xfd;
    u64 entry;
    u64 object;
    u64 function;
    u64 safe_rip_start;
    u64 safe_rip_end;
    u64 expected_manager;
    u64 expected_world_slot;
    u64 expected_world;
    u64 expected_controller_slot;
    u64 expected_controller;
    u64 expected_object_slot;
    u64 expected_object_outer;
    u64 expected_object_name;
    u64 expected_object_class;
    u64 expected_object_vtable;
    u64 expected_function_outer;
    u64 expected_function_class;
    u64 expected_function_native_thunk;
    u32 expected_function_name_token;
    u32 expected_function_encoded_parms_size;
    u64 spin;
    u64 expected_stack_low;
    u64 expected_stack_high;
    u64 user_parameters;
    u64 call_sp;
    u64 injected_ns;
    u64 completed_ns;
    u64 armed_ns;
    u64 entry_hit_ns;
    u64 return_hit_ns;
    u32 entry_handler_ns;
    u32 return_handler_ns;
    s32 entry_disable_status;
    s32 return_disable_status;
    u32 parameter_size;
    u32 capture_checks;
    u32 max_capture_checks;
    u32 restore_checks;
    u32 max_restore_checks;
    u32 flags;
    u32 sample_count;
    u32 sample_overflow;
    u64 last_rip;
    u64 last_sp;
    struct ws_call_ip_sample samples[WSCALL_MAX_SAMPLES];
    u32 restore_delay_us;
    u32 stack_size;
    s32 status;
    s32 parameter_status;
    bool parameters_captured;
    atomic_t stage;
    atomic_t cancel_requested;
    u8 parameters[WSCALL_MAX_PARAMETERS];
    u8 stack_original[WSCALL_PARAMETER_OFFSET + WSCALL_MAX_PARAMETERS];
};

extern struct ws_call_state ws_call;
extern ws_task_work_add_fn ws_task_work_add_call;
extern ws_task_work_cancel_fn ws_task_work_cancel_call;

void ws_call_enter(struct callback_head *work);
void ws_call_restore(struct callback_head *work);
enum hrtimer_restart ws_call_timer(struct hrtimer *timer);
int ws_call_arm_breakpoints(struct ws_call_state *state);
void ws_call_disarm_breakpoints(struct ws_call_state *state);
bool ws_call_identity_request_valid(const struct ws_call_request *request);
bool ws_call_identity_matches(const struct ws_call_state *state);
