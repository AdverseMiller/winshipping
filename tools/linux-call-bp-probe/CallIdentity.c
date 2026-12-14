// SPDX-License-Identifier: GPL-2.0
#include <linux/mm.h>
#include <linux/uaccess.h>

#include "CallState.h"

#define WSCALL_OBJECT_OUTER_OFFSET 0x10UL
#define WSCALL_OBJECT_NAME_OFFSET 0x18UL
#define WSCALL_OBJECT_CLASS_OFFSET 0x20UL
#define WSCALL_FUNCTION_ENCODED_PARMS_OFFSET 0xC0UL
#define WSCALL_FUNCTION_NATIVE_THUNK_OFFSET 0xE0UL
#define WSCALL_PROCESS_EVENT_VTABLE_OFFSET 0x70UL

bool ws_call_identity_request_valid(const struct ws_call_request *request) {
    bool world_guard = request->expected_world_slot || request->expected_world;
    bool controller_guard = request->expected_controller_slot || request->expected_controller;
    bool object_guard = request->expected_object_slot || request->expected_object_outer || request->expected_object_name || request->expected_object_class || request->expected_object_vtable;
    bool function_guard = request->expected_function_outer || request->expected_function_class || request->expected_function_native_thunk || request->expected_function_name_token || request->expected_function_encoded_parms_size;

    if (!world_guard && !controller_guard && !object_guard && !function_guard) return true;
    return request->expected_manager && request->entry && request->object && request->function && request->expected_world_slot && request->expected_world && request->expected_controller_slot && request->expected_controller && (request->object == request->expected_controller || request->expected_object_slot) && request->expected_object_class && request->expected_object_vtable && request->expected_function_outer && request->expected_function_class && request->expected_function_native_thunk && request->expected_function_name_token;
}

static bool ws_call_thunk_executable(u64 address) {
    struct mm_struct *mm = current->mm;
    struct vm_area_struct *vma;
    bool executable = false;

    if (!mm) return false;
    if (!mmap_read_trylock(mm)) return false;
    vma = find_vma(mm, address);
    if (vma && vma->vm_start <= address && vma->vm_end > address && (vma->vm_flags & (VM_READ | VM_EXEC)) == (VM_READ | VM_EXEC) && !(vma->vm_flags & VM_WRITE)) executable = true;
    mmap_read_unlock(mm);
    return executable;
}

static bool ws_call_read_u64_equal(u64 address, u64 expected) {
    u64 actual;

    return address && !copy_from_user(&actual, (const void __user *)(unsigned long)address, sizeof(actual)) && actual == expected;
}

static bool ws_call_read_u32_equal(u64 address, u32 expected) {
    u32 actual;

    return address && !copy_from_user(&actual, (const void __user *)(unsigned long)address, sizeof(actual)) && actual == expected;
}

bool ws_call_identity_matches(const struct ws_call_state *state) {
    u32 encoded_span;

    if (!state->expected_world_slot) return true;
    if (!ws_call_read_u64_equal(state->expected_world_slot, state->expected_world)) return false;
    if (!ws_call_read_u64_equal(state->expected_controller_slot, state->expected_controller)) return false;
    if (state->expected_object_slot && !ws_call_read_u64_equal(state->expected_object_slot, state->object)) return false;
    if (!ws_call_read_u64_equal(state->object + WSCALL_OBJECT_OUTER_OFFSET, state->expected_object_outer)) return false;
    if (!ws_call_read_u64_equal(state->object + WSCALL_OBJECT_NAME_OFFSET, state->expected_object_name)) return false;
    if (!ws_call_read_u64_equal(state->object, state->expected_object_vtable)) return false;
    if (!ws_call_read_u64_equal(state->object + WSCALL_OBJECT_CLASS_OFFSET, state->expected_object_class)) return false;
    if (!ws_call_read_u64_equal(state->expected_object_vtable + WSCALL_PROCESS_EVENT_VTABLE_OFFSET, state->entry)) return false;
    if (!ws_call_read_u64_equal(state->function + WSCALL_OBJECT_OUTER_OFFSET, state->expected_function_outer)) return false;
    if (!ws_call_read_u64_equal(state->function + WSCALL_OBJECT_CLASS_OFFSET, state->expected_function_class)) return false;
    if (!ws_call_read_u64_equal(state->function + WSCALL_FUNCTION_NATIVE_THUNK_OFFSET, state->expected_function_native_thunk)) return false;
    if (!ws_call_thunk_executable(state->expected_function_native_thunk)) return false;
    if (!ws_call_read_u32_equal(state->function + WSCALL_OBJECT_NAME_OFFSET, state->expected_function_name_token)) return false;
    if (!state->function || copy_from_user(&encoded_span, (const void __user *)(unsigned long)(state->function + WSCALL_FUNCTION_ENCODED_PARMS_OFFSET), sizeof(encoded_span))) return false;
    return encoded_span == state->expected_function_encoded_parms_size && ((encoded_span * 0x721BU + 0xEC92U) & 0xFFFFU) == state->parameter_size;
}
