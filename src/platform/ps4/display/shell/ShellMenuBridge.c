#include "ShellMenuBridge.h"
#include "FrameEventMailbox.h"
#include "ShellFramePool.h"
#include "PuiBitmap.h"
#include "ShellPadSampler.h"
#include "ShellUpdateHook.h"
#include "menu/ShellMenu.h"
#include "runtime/ShellGameSession.h"
#include "runtime/ShellAgentClient.h"
#include "runtime/WallClockC.h"
#include "../../transport/RasterWire.h"

#include <orbis/libkernel.h>

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef WINSHIPPING_SHELL_FRAME_POOL
#define WINSHIPPING_SHELL_FRAME_POOL 0
#endif

#if WINSHIPPING_SHELL_FRAME_POOL != 0 && WINSHIPPING_SHELL_FRAME_POOL != 1
#error WINSHIPPING_SHELL_FRAME_POOL must be 0 or 1
#endif

enum { MenuWidth = 1920, MenuHeight = 1080, MenuChannels = 4 };
enum { MenuStopped = 0, MenuStarting = 1, MenuRunning = 2, MenuStopping = 3 };

__attribute__((visibility("default"))) ShellMenuBridgeStats g_shellMenuBridgeStats = {.magic = UINT64_C(0x57534d454e553031), .lastRenderResult = -9999, .lastApplyResult = -9999, .lastPadResult = -9999};
__attribute__((visibility("default"))) ShellMenuWorkerTiming g_shellMenuWorkerTiming = {.magic = UINT64_C(0x57534d57544d3031)};

#if WINSHIPPING_SHELL_FRAME_POOL
static ShellFramePool framePool;
#else
static ShellFrameEventMailbox frameMailbox;
#endif
static atomic_int bridgeState;
static atomic_int stopRequested;
static OrbisPthread menuWorker;
#if WINSHIPPING_SHELL_FRAME_POOL
static ShellFramePoolSlot *pendingSlot;
#else
static ShellOwnedFrame *pendingFrame;
static uint64_t lastAppliedRevision;
#endif
static uint64_t nextSequence;
static uint64_t nextApplyAfter;

static uint64_t monotonic_microseconds(void) { return shell_wall_microseconds(); }

static void update_maximum(uint64_t *maximum, uint64_t elapsed) {
    uint64_t previous = __atomic_load_n(maximum, __ATOMIC_RELAXED);
    while (elapsed > previous && !__atomic_compare_exchange_n(maximum, &previous, elapsed, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
}

static int publish_menu_frame(void) {
    const size_t pixelBytes = (size_t)MenuWidth * MenuHeight * MenuChannels;
    const size_t frameBytes = sizeof(WinshippingPs4RasterHeader) + pixelBytes;
#if WINSHIPPING_SHELL_FRAME_POOL
    ShellFramePoolSlot *slot = shell_frame_pool_acquire(&framePool);
    if (!slot) return 1;
    ShellOwnedFrame *frame = slot->frame;
#else
    ShellOwnedFrame *frame = malloc(sizeof(*frame) + frameBytes);
    if (!frame) return -1;
#endif
    frame->length = frameBytes;
    const WinshippingPs4RasterHeader header = {.sequence = ++nextSequence, .magic = WINSHIPPING_PS4_RASTER_MAGIC, .version = WINSHIPPING_PS4_RASTER_VERSION, .headerBytes = sizeof(WinshippingPs4RasterHeader), .viewportWidth = MenuWidth, .viewportHeight = MenuHeight, .contentX = 0, .contentY = 0, .contentWidth = MenuWidth, .contentHeight = MenuHeight, .pixelFormat = WINSHIPPING_PS4_RASTER_FORMAT_RGBA8, .strideBytes = MenuWidth * MenuChannels, .pixelBytes = pixelBytes, .totalBytes = frameBytes};
    memcpy(frame->bytes, &header, sizeof(header));
    const uint64_t start = sceKernelGetProcessTime();
    const int result = shell_menu_render_rgba(frame->bytes + sizeof(header), pixelBytes, MenuWidth, MenuHeight);
    const uint64_t end = sceKernelGetProcessTime();
    const uint64_t elapsed = end >= start ? end - start : 0;
    __atomic_store_n(&g_shellMenuBridgeStats.lastRenderResult, result, __ATOMIC_RELEASE);
    __atomic_store_n(&g_shellMenuBridgeStats.lastBuildMicroseconds, elapsed, __ATOMIC_RELEASE);
    update_maximum(&g_shellMenuBridgeStats.maxBuildMicroseconds, elapsed);
    if (result != 0) {
#if WINSHIPPING_SHELL_FRAME_POOL
        shell_frame_pool_abandon(slot);
#else
        shell_frame_free(frame);
#endif
        return result;
    }
#if WINSHIPPING_SHELL_FRAME_POOL
    if (!shell_frame_pool_publish(&framePool, slot)) {
        shell_frame_pool_abandon(slot);
        return -2;
    }
#else
    if (!shell_frame_event_mailbox_publish_frame(&frameMailbox, frame)) return -2;
#endif
    __atomic_add_fetch(&g_shellMenuBridgeStats.framesBuilt, 1, __ATOMIC_RELAXED);
    return 0;
}

static int consume_pad_samples(void) {
    int changed = 0;
    ShellPadSample sample;
    for (unsigned processed = 0; processed < 128u && shell_pad_sampler_take(&sample); ++processed) {
        const uint64_t now = monotonic_microseconds();
        const uint64_t age = now >= sample.sampledAtMicroseconds ? now - sample.sampledAtMicroseconds : 0;
        if (shell_menu_input_delayed(sample.buttons, age) > 0) changed = 1;
    }
    __atomic_store_n(&g_shellMenuBridgeStats.padSamples, shell_pad_sampler_successful_reads(), __ATOMIC_RELEASE);
    __atomic_store_n(&g_shellMenuBridgeStats.lastPadResult, shell_pad_sampler_last_result(), __ATOMIC_RELEASE);
    return changed;
}

static void *menu_worker(void *unused) {
    (void)unused;
    if (shell_menu_create() != 0) {
        __atomic_store_n(&g_shellMenuBridgeStats.state, -1, __ATOMIC_RELEASE);
        return NULL;
    }
    if (publish_menu_frame() != 0) {
        shell_menu_destroy();
        __atomic_store_n(&g_shellMenuBridgeStats.state, -2, __ATOMIC_RELEASE);
        return NULL;
    }
    if (shell_pad_sampler_start() != 0) {
        shell_menu_destroy();
        __atomic_store_n(&g_shellMenuBridgeStats.state, -5, __ATOMIC_RELEASE);
        return NULL;
    }
    const int gameReady = shell_game_create() == 0;
    (void)shell_agent_start();
    __atomic_store_n(&g_shellMenuBridgeStats.state, MenuRunning, __ATOMIC_RELEASE);
    uint64_t nextScene = 0;
    uint64_t lastScene = 0;
    int dirty = 0;
    ShellMacStatus shownMacStatus = {0};
    int macStatusKnown = 0;
    while (!atomic_load(&stopRequested)) {
        const uint64_t now = monotonic_microseconds();
        int changed = consume_pad_samples();
        if (shell_menu_set_cannon_agent_status(__atomic_load_n(&g_shellAgentStats.status, __ATOMIC_ACQUIRE)) > 0) changed = 1;
        ShellMacStatus macStatus;
        if (shell_agent_get_mac_status(&macStatus) == 0 && (!macStatusKnown || memcmp(&macStatus, &shownMacStatus, sizeof(macStatus)) != 0)) {
            shownMacStatus = macStatus;
            macStatusKnown = 1;
            if (shell_menu_set_mac_status(&macStatus) > 0) changed = 1;
        }
        if (gameReady && (!now || now >= nextScene)) {
            if (now && lastScene && now >= lastScene) {
                const uint64_t gap = now - lastScene;
                __atomic_store_n(&g_shellMenuWorkerTiming.lastSceneGapMicroseconds, gap, __ATOMIC_RELEASE);
                update_maximum(&g_shellMenuWorkerTiming.maxSceneGapMicroseconds, gap);
            }
            if (now) lastScene = now;
            __atomic_add_fetch(&g_shellMenuWorkerTiming.sceneTicks, 1, __ATOMIC_RELAXED);
            const int gameChanged = shell_game_tick(shell_menu_effective_settings());
            shell_agent_game_pid_changed(shell_game_pid());
            shell_menu_set_world_draw_list(shell_game_draw_list());
            const int statusChanged = shell_menu_set_game_attached(shell_game_attached());
            const int manualStatusChanged = shell_menu_set_manual_teleport_status(shell_game_manual_teleport_status());
            const int boatStatusChanged = shell_menu_set_boat_projectile_status(shell_game_boat_projectile_status());
            const int noSweepStatusChanged = shell_menu_set_cannon_no_sweep_status(shell_game_cannon_no_sweep_status());
            if (gameChanged > 0 || statusChanged > 0 || manualStatusChanged > 0 || boatStatusChanged > 0 || noSweepStatusChanged > 0) changed = 1;
            const uint16_t refresh = shell_menu_refresh_rate_hz();
            const uint64_t afterScene = monotonic_microseconds();
            nextScene = (afterScene ? afterScene : now) + UINT64_C(1000000) / (refresh ? refresh : 60u);
        }
        if (consume_pad_samples()) changed = 1;
        if (changed) dirty = 1;
        if (dirty) {
            const int publishResult = publish_menu_frame();
            if (publishResult < 0) {
                __atomic_store_n(&g_shellMenuBridgeStats.state, -3, __ATOMIC_RELEASE);
                break;
            }
            if (publishResult == 0) dirty = 0;
        }
        const uint64_t after = monotonic_microseconds();
        const uint64_t wait = shell_pad_sampler_pending() ? 1000u : gameReady && after && nextScene > after ? nextScene - after : 16000u;
        const uint64_t requested = wait < 1000u ? 1000u : wait > 16000u ? 16000u : wait;
        if (now && after >= now) {
            const uint64_t work = after - now;
            __atomic_store_n(&g_shellMenuWorkerTiming.lastWorkMicroseconds, work, __ATOMIC_RELEASE);
            update_maximum(&g_shellMenuWorkerTiming.maxWorkMicroseconds, work);
        }
        __atomic_store_n(&g_shellMenuWorkerTiming.lastSleepRequestedMicroseconds, requested, __ATOMIC_RELEASE);
        sceKernelUsleep((unsigned)requested);
        const uint64_t resumed = monotonic_microseconds();
        if (resumed >= after) {
            const uint64_t actual = resumed - after;
            __atomic_store_n(&g_shellMenuWorkerTiming.lastSleepActualMicroseconds, actual, __ATOMIC_RELEASE);
            update_maximum(&g_shellMenuWorkerTiming.maxSleepActualMicroseconds, actual);
        }
        __atomic_add_fetch(&g_shellMenuWorkerTiming.loops, 1, __ATOMIC_RELAXED);
    }
    shell_pad_sampler_stop();
    shell_agent_stop();
    shell_menu_set_world_draw_list(NULL);
    if (gameReady) shell_game_destroy();
    shell_menu_destroy();
    return NULL;
}

int shell_menu_bridge_start(void) {
    int expected = MenuStopped;
    if (!atomic_compare_exchange_strong(&bridgeState, &expected, MenuStarting)) return -1;
#if WINSHIPPING_SHELL_FRAME_POOL
    const size_t frameBytes = sizeof(WinshippingPs4RasterHeader) + (size_t)MenuWidth * MenuHeight * MenuChannels;
    if (!shell_frame_pool_init(&framePool, frameBytes)) {
        atomic_store(&bridgeState, MenuStopped);
        __atomic_store_n(&g_shellMenuBridgeStats.state, -6, __ATOMIC_RELEASE);
        return -3;
    }
#else
    shell_frame_event_mailbox_init(&frameMailbox);
#endif
    atomic_store(&stopRequested, 0);
#if WINSHIPPING_SHELL_FRAME_POOL
    pendingSlot = NULL;
#else
    lastAppliedRevision = 0;
    pendingFrame = NULL;
#endif
    nextSequence = 0;
    nextApplyAfter = 0;
    __atomic_store_n(&g_shellMenuBridgeStats.state, MenuStarting, __ATOMIC_RELEASE);
    if (scePthreadCreate(&menuWorker, NULL, menu_worker, NULL, "winship_shell_menu") != 0) {
#if WINSHIPPING_SHELL_FRAME_POOL
        shell_frame_pool_destroy(&framePool);
#endif
        atomic_store(&bridgeState, MenuStopped);
        __atomic_store_n(&g_shellMenuBridgeStats.state, -4, __ATOMIC_RELEASE);
        return -2;
    }
    atomic_store(&bridgeState, MenuRunning);
    return 0;
}

void shell_menu_bridge_stop(void) {
    int expected = MenuRunning;
    if (!atomic_compare_exchange_strong(&bridgeState, &expected, MenuStopping)) return;
    atomic_store(&stopRequested, 1);
    (void)scePthreadJoin(menuWorker, NULL);
#if WINSHIPPING_SHELL_FRAME_POOL
    shell_frame_pool_drain(&framePool);
#else
    shell_frame_event_mailbox_drain(&frameMailbox);
#endif
    atomic_store(&bridgeState, MenuStopped);
    __atomic_store_n(&g_shellMenuBridgeStats.state, MenuStopped, __ATOMIC_RELEASE);
}

void shell_menu_bridge_release(void) {
    if (atomic_load(&bridgeState) != MenuStopped || !shell_update_hook_is_quiescent()) return;
#if WINSHIPPING_SHELL_FRAME_POOL
    if (pendingSlot && !shell_frame_pool_release(pendingSlot)) {
        __atomic_store_n(&g_shellMenuBridgeStats.state, -7, __ATOMIC_RELEASE);
        return;
    }
    pendingSlot = NULL;
    if (!shell_frame_pool_destroy(&framePool)) __atomic_store_n(&g_shellMenuBridgeStats.state, -7, __ATOMIC_RELEASE);
#else
    shell_frame_free(pendingFrame);
    pendingFrame = NULL;
#endif
}

int shell_menu_bridge_update_on_ui_thread(void) {
    if (!shell_update_hook_is_ui_thread() || atomic_load(&bridgeState) != MenuRunning) return -1;
#if WINSHIPPING_SHELL_FRAME_POOL
    ShellFramePoolSlot *latest = shell_frame_pool_take(&framePool);
    if (latest) {
        if (pendingSlot && !shell_frame_pool_release(pendingSlot)) {
            shell_frame_pool_release(latest);
            __atomic_store_n(&g_shellMenuBridgeStats.lastApplyResult, -8, __ATOMIC_RELEASE);
            return -8;
        }
        pendingSlot = latest;
    }
    ShellOwnedFrame *frame = pendingSlot ? pendingSlot->frame : NULL;
#else
    ShellFrameEvent event = shell_frame_event_mailbox_take(&frameMailbox, lastAppliedRevision);
    if (event.kind == SHELL_FRAME_EVENT_FRAME) {
        shell_frame_free(pendingFrame);
        pendingFrame = event.frame;
        event.frame = NULL;
        lastAppliedRevision = event.revision;
    }
    shell_frame_event_release(&event);
    ShellOwnedFrame *frame = pendingFrame;
#endif
    if (!frame) return 0;
    const uint64_t start = sceKernelGetProcessTime();
    if (start < nextApplyAfter) return 0;
    const int result = shell_bitmap_show_received_frame_on_ui_thread(frame->bytes, frame->length);
    const uint64_t end = sceKernelGetProcessTime();
    const uint64_t elapsed = end >= start ? end - start : 0;
    __atomic_store_n(&g_shellMenuBridgeStats.lastApplyResult, result, __ATOMIC_RELEASE);
    __atomic_store_n(&g_shellMenuBridgeStats.lastApplyMicroseconds, elapsed, __ATOMIC_RELEASE);
    update_maximum(&g_shellMenuBridgeStats.maxApplyMicroseconds, elapsed);
    if (result == 0) {
        nextApplyAfter = 0;
        __atomic_add_fetch(&g_shellMenuBridgeStats.framesApplied, 1, __ATOMIC_RELAXED);
#if WINSHIPPING_SHELL_FRAME_POOL
        if (!shell_frame_pool_release(pendingSlot)) {
            __atomic_store_n(&g_shellMenuBridgeStats.lastApplyResult, -8, __ATOMIC_RELEASE);
            return -8;
        }
        pendingSlot = NULL;
#else
        shell_frame_free(pendingFrame);
        pendingFrame = NULL;
#endif
    } else nextApplyAfter = start <= UINT64_MAX - 1000000u ? start + 1000000u : UINT64_MAX;
    return result;
}
