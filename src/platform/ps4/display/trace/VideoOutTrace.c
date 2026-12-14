#include "HookSafety.h"
#include "TraceLog.h"

#include <Detour.h>
#include <GoldHEN.h>

#include <orbis/VideoOut.h>
#include <orbis/libkernel.h>

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define TRACE_PUBLIC __attribute__((visibility("default")))

_Static_assert(sizeof(OrbisVideoOutBufferAttribute) == 40, "unexpected VideoOut buffer attribute ABI");
_Static_assert(sizeof(OrbisVideoOutFlipStatus) == 64, "unexpected VideoOut flip status ABI");

int32_t sceGnmSubmitAndFlipCommandBuffers(uint32_t count, void *dcb[], uint32_t *dcbBytes, void *ccb[], uint32_t *ccbBytes, uint32_t handle, uint32_t index, uint32_t mode, int64_t flipArg);

typedef int32_t (*RegisterBuffersFn)(int32_t, int32_t, void *const *, int32_t, const OrbisVideoOutBufferAttribute *);
typedef int32_t (*UnregisterBuffersFn)(int32_t, int32_t);
typedef int32_t (*VideoFlipFn)(int32_t, int32_t, uint32_t, int64_t);
typedef int32_t (*GnmFlipFn)(uint32_t, void **, uint32_t *, void **, uint32_t *, uint32_t, uint32_t, uint32_t, int64_t);

static Detour g_registerHook;
static Detour g_unregisterHook;
static Detour g_videoFlipHook;
static Detour g_gnmFlipHook;
static uint32_t g_installedMask;
static uint32_t g_activeHooks;
static int g_lifecycle;
static int g_cleanupStarted;

TRACE_PUBLIC const char *g_pluginName = "winshipping_videoout_trace";
TRACE_PUBLIC const char *g_pluginDesc = "Passive target VideoOut metadata trace";
TRACE_PUBLIC const char *g_pluginAuth = "Winshipping";
TRACE_PUBLIC uint32_t g_pluginVersion = 0x00000100;

static TraceEvent make_event(uint64_t started, uint64_t ended, int32_t handle, int32_t index, int32_t result) {
    TraceEvent event = {0};
    event.timeUs = started;
    event.durationUs = ended >= started ? ended - started : 0;
    event.handle = handle;
    event.index = index;
    event.result = result;
    return event;
}

static void enter_hook(void) { __atomic_add_fetch(&g_activeHooks, 1u, __ATOMIC_ACQ_REL); }

static void leave_hook(void) { __atomic_sub_fetch(&g_activeHooks, 1u, __ATOMIC_ACQ_REL); }

static int32_t register_buffers_hook(int32_t handle, int32_t first, void *const *addresses, int32_t count, const OrbisVideoOutBufferAttribute *attribute) {
    enter_hook();
    const uint64_t started = sceKernelGetProcessTime();
    OrbisVideoOutBufferAttribute copied = {0};
    uint64_t copiedAddresses[16] = {0};
    const int32_t copiedCount = addresses && count > 0 ? (count < 16 ? count : 16) : 0;
    const int32_t result = Detour_Stub(&g_registerHook, RegisterBuffersFn, handle, first, addresses, count, attribute);
    if (result >= 0) {
        if (attribute) copied = *attribute;
        for (int32_t index = 0; index < copiedCount; ++index) copiedAddresses[index] = (uint64_t)(uintptr_t)addresses[index];
    }
    TraceEvent event = make_event(started, sceKernelGetProcessTime(), handle, first, result);
    event.count = count > 0 ? (uint32_t)count : 0;
    event.group = result;
    event.format = (uint32_t)copied.format;
    event.tiling = (uint32_t)copied.tmode;
    event.aspect = (uint32_t)copied.aspect;
    event.width = copied.width;
    event.height = copied.height;
    event.pitch = copied.pixelPitch;
    trace_log_enqueue(TraceEventRegister, &event);
    if (result >= 0) trace_log_note_handle(handle);
    for (int32_t index = 0; result >= 0 && index < copiedCount; ++index) {
        event.index = first + index;
        event.address = copiedAddresses[index];
        trace_log_enqueue(TraceEventBuffer, &event);
    }
    leave_hook();
    return result;
}

static int32_t unregister_buffers_hook(int32_t handle, int32_t group) {
    enter_hook();
    const uint64_t started = sceKernelGetProcessTime();
    const int32_t result = Detour_Stub(&g_unregisterHook, UnregisterBuffersFn, handle, group);
    TraceEvent event = make_event(started, sceKernelGetProcessTime(), handle, -1, result);
    event.group = group;
    trace_log_enqueue(TraceEventUnregister, &event);
    leave_hook();
    return result;
}

static int32_t video_flip_hook(int32_t handle, int32_t index, uint32_t mode, int64_t flipArg) {
    enter_hook();
    const uint64_t started = sceKernelGetProcessTime();
    const int32_t result = Detour_Stub(&g_videoFlipHook, VideoFlipFn, handle, index, mode, flipArg);
    TraceEvent event = make_event(started, sceKernelGetProcessTime(), handle, index, result);
    event.mode = mode;
    event.flipArg = (uint64_t)flipArg;
    trace_log_note_handle(handle);
    trace_log_enqueue(TraceEventVideoFlip, &event);
    leave_hook();
    return result;
}

static int32_t gnm_flip_hook(uint32_t count, void *dcb[], uint32_t *dcbBytes, void *ccb[], uint32_t *ccbBytes, uint32_t handle, uint32_t index, uint32_t mode, int64_t flipArg) {
    enter_hook();
    const uint64_t started = sceKernelGetProcessTime();
    const int32_t result = Detour_Stub(&g_gnmFlipHook, GnmFlipFn, count, dcb, dcbBytes, ccb, ccbBytes, handle, index, mode, flipArg);
    const uint64_t firstDcb = result >= 0 && count && count <= 64u && dcb ? (uint64_t)(uintptr_t)dcb[0] : 0;
    const uint64_t firstDcbBytes = result >= 0 && count && count <= 64u && dcbBytes ? dcbBytes[0] : 0;
    TraceEvent event = make_event(started, sceKernelGetProcessTime(), (int32_t)handle, (int32_t)index, result);
    event.count = count;
    event.mode = mode;
    event.flipArg = (uint64_t)flipArg;
    event.commandAddress = firstDcb;
    event.commandBytes = firstDcbBytes;
    trace_log_note_handle((int32_t)handle);
    trace_log_enqueue(TraceEventGnmFlip, &event);
    leave_hook();
    return result;
}

static int install_hook(Detour *detour, uint64_t target, void *replacement, int32_t number) {
    Detour_Construct(detour, DetourMode_x64);
    const int success = Detour_DetourFunction(detour, target, replacement) != NULL && detour->StubPtr != NULL;
    TraceEvent event = make_event(sceKernelGetProcessTime(), sceKernelGetProcessTime(), -1, number, success ? 0 : -1);
    event.address = target;
    trace_log_enqueue(TraceEventHook, &event);
    return success;
}

static int stop_hooks(void) {
    if (__atomic_exchange_n(&g_cleanupStarted, 1, __ATOMIC_ACQ_REL)) return __atomic_load_n(&g_lifecycle, __ATOMIC_ACQUIRE) == 4 ? 0 : -1;
    __atomic_store_n(&g_lifecycle, 3, __ATOMIC_RELEASE);
    const uint32_t mask = __atomic_load_n(&g_installedMask, __ATOMIC_ACQUIRE);
    if (mask & (1u << 3)) Detour_RestoreFunction(&g_gnmFlipHook);
    if (mask & (1u << 2)) Detour_RestoreFunction(&g_videoFlipHook);
    if (mask & (1u << 1)) Detour_RestoreFunction(&g_unregisterHook);
    if (mask & (1u << 0)) Detour_RestoreFunction(&g_registerHook);
    if (mask) trace_log_set_hooks_restored();
    const uint64_t deadline = sceKernelGetProcessTime() + 500000ULL;
    while (__atomic_load_n(&g_activeHooks, __ATOMIC_ACQUIRE) && sceKernelGetProcessTime() < deadline) sceKernelUsleep(1000);
    const int quiescent = __atomic_load_n(&g_activeHooks, __ATOMIC_ACQUIRE) == 0;
    trace_log_stop();
    __atomic_store_n(&g_lifecycle, 4, __ATOMIC_RELEASE);
    return quiescent ? 0 : -1;
}

typedef struct HookTarget {
    Detour *detour;
    uint64_t address;
    void *replacement;
} HookTarget;

TRACE_PUBLIC int plugin_load(void) {
    int expected = 0;
    if (!__atomic_compare_exchange_n(&g_lifecycle, &expected, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return -1;
    struct proc_info info = {0};
    if (sys_sdk_proc_info(&info) != 0 || memcmp(info.titleid, "CUSA07022", 9) != 0 || info.titleid[9] != '\0' || memcmp(info.version, "05.28", 5) != 0 || info.version[5] != '\0') {
        __atomic_store_n(&g_lifecycle, 4, __ATOMIC_RELEASE);
        return 0;
    }
    if (!trace_log_prepare(&info) || !trace_log_start()) {
        __atomic_store_n(&g_lifecycle, 4, __ATOMIC_RELEASE);
        return -1;
    }
    if (!hook_goldhen_fps_disabled()) {
        TraceEvent event = make_event(sceKernelGetProcessTime(), sceKernelGetProcessTime(), -1, 0, -3);
        trace_log_enqueue(TraceEventHook, &event);
        trace_log_set_hook_mask(0);
        stop_hooks();
        return -1;
    }
    const HookTarget targets[] = {
        {&g_registerHook, (uint64_t)(uintptr_t)sceVideoOutRegisterBuffers, (void *)register_buffers_hook},
        {&g_unregisterHook, (uint64_t)(uintptr_t)sceVideoOutUnregisterBuffers, (void *)unregister_buffers_hook},
        {&g_videoFlipHook, (uint64_t)(uintptr_t)sceVideoOutSubmitFlip, (void *)video_flip_hook},
        {&g_gnmFlipHook, (uint64_t)(uintptr_t)sceGnmSubmitAndFlipCommandBuffers, (void *)gnm_flip_hook},
    };
    for (unsigned index = 0; index < 4u; ++index) {
        int safe = hook_target_external(targets[index].address, (uint64_t)(uintptr_t)plugin_load) && hook_prologue_safe(targets[index].address);
        for (unsigned other = 0; other < index; ++other) {
            if (targets[index].address == targets[other].address) safe = 0;
        }
        if (safe) continue;
        TraceEvent event = make_event(sceKernelGetProcessTime(), sceKernelGetProcessTime(), -1, (int32_t)index + 1, -2);
        event.address = targets[index].address;
        trace_log_enqueue(TraceEventHook, &event);
        trace_log_set_hook_mask(0);
        stop_hooks();
        return -1;
    }
    uint32_t installed = 0;
    for (unsigned index = 0; index < 4u; ++index) {
        if (!install_hook(targets[index].detour, targets[index].address, targets[index].replacement, (int32_t)index + 1)) {
            trace_log_set_hook_mask(installed);
            stop_hooks();
            return -1;
        }
        installed |= 1u << index;
        __atomic_store_n(&g_installedMask, installed, __ATOMIC_RELEASE);
    }
    trace_log_set_hook_mask(installed);
    __atomic_store_n(&g_lifecycle, 2, __ATOMIC_RELEASE);
    return 0;
}

TRACE_PUBLIC int plugin_unload(void) { return stop_hooks(); }

int module_start(size_t argc, const void *args) {
    (void)argc;
    (void)args;
    return 0;
}

int module_stop(size_t argc, const void *args) {
    (void)argc;
    (void)args;
    return stop_hooks();
}
