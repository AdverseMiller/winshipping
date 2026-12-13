#pragma once

#include <linux/ioctl.h>
#include <linux/types.h>

#define WSCALL_ABI_VERSION 4U
#define WSCALL_MAX_PARAMETERS 1024U
#define WSCALL_MAX_SAMPLES 16U
#define WSCALL_DRY_RUN 1U
#define WSCALL_ENTRY_BP 2U
#define WSCALL_RETURN_BP 4U

struct ws_call_ip_sample {
    __u64 rip;
    __u32 count;
    __u32 reserved;
};

enum ws_call_stage {
    WS_CALL_IDLE = 0,
    WS_CALL_QUEUED = 1,
    WS_CALL_ENTER_QUEUED = 2,
    WS_CALL_RUNNING = 3,
    WS_CALL_RESTORE_QUEUED = 4,
    WS_CALL_DONE = 5,
    WS_CALL_STALLED = 6,
};

struct ws_call_request {
    __u32 abi_version;
    __u32 abi_size;
    __s32 tid;
    __u32 parameter_size;
    __u64 entry;
    __u64 object;
    __u64 function;
    __u64 safe_rip_start;
    __u64 safe_rip_end;
    __u64 expected_manager;
    __u64 expected_world_slot;
    __u64 expected_world;
    __u64 expected_controller_slot;
    __u64 expected_controller;
    __u64 expected_object_slot;
    __u64 expected_object_outer;
    __u64 expected_object_name;
    __u64 expected_object_class;
    __u64 expected_object_vtable;
    __u64 expected_function_outer;
    __u64 expected_function_class;
    __u64 expected_function_native_thunk;
    __u32 expected_function_name_token;
    __u32 expected_function_encoded_parms_size;
    __u64 spin;
    __u64 expected_stack_low;
    __u64 expected_stack_high;
    __u32 timeout_ms;
    __u32 flags;
    __u32 max_capture_checks;
    __u32 max_restore_checks;
    __s32 status;
    __u32 stage;
    __u32 xstate_size;
    __u64 injected_ns;
    __u64 completed_ns;
    __u64 armed_ns;
    __u64 entry_hit_ns;
    __u64 return_hit_ns;
    __u32 entry_handler_ns;
    __u32 return_handler_ns;
    __s32 entry_disable_status;
    __s32 return_disable_status;
    __u32 capture_checks;
    __u32 restore_checks;
    __u32 sample_count;
    __u32 sample_overflow;
    __u64 last_rip;
    __u64 last_sp;
    struct ws_call_ip_sample samples[WSCALL_MAX_SAMPLES];
    __u8 parameters[WSCALL_MAX_PARAMETERS];
};

#define WSCALL_RUN _IOWR('W', 0x60, struct ws_call_request)
#define WSCALL_STATUS _IOR('W', 0x61, struct ws_call_request)
#define WSCALL_RETRY _IOR('W', 0x62, struct ws_call_request)
