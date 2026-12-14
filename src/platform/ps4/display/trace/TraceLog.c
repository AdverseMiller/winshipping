#include "TraceLog.h"

#include <orbis/VideoOut.h>
#include <orbis/libkernel.h>

#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define TRACE_QUEUE_CAPACITY 2048u
#define TRACE_CAPTURE_US 180000000ULL
#define TRACE_FILE_LIMIT_BYTES (8L * 1024L * 1024L)

typedef struct TraceSlot {
    uint64_t ready;
    TraceEvent event;
    TraceEventKind kind;
} TraceSlot;

static TraceSlot g_queue[TRACE_QUEUE_CAPACITY];
static uint64_t g_claimed;
static uint64_t g_drained;
static uint64_t g_dropped;
static int32_t g_lastHandle = -1;
static uint32_t g_hookMask;
static int g_hooksRestored;
static int g_setupFinished;
static int g_captureActive;
static int g_stopRequested;
static int g_writerStarted;
static OrbisPthread g_writerThread;
static FILE *g_file;
static char g_path[160];

static int pop_event(TraceEventKind *kind, TraceEvent *event) {
    const uint64_t tail = __atomic_load_n(&g_drained, __ATOMIC_RELAXED);
    TraceSlot *slot = &g_queue[tail & (TRACE_QUEUE_CAPACITY - 1u)];
    if (__atomic_load_n(&slot->ready, __ATOMIC_ACQUIRE) != tail + 1u) return 0;
    *kind = slot->kind;
    *event = slot->event;
    __atomic_store_n(&g_drained, tail + 1u, __ATOMIC_RELEASE);
    return 1;
}

static void write_event(TraceEventKind kind, const TraceEvent *event) {
    const char *name = "unknown";
    switch (kind) {
        case TraceEventRegister: name = "register"; break;
        case TraceEventBuffer: name = "buffer"; break;
        case TraceEventUnregister: name = "unregister"; break;
        case TraceEventVideoFlip: name = "video_flip"; break;
        case TraceEventGnmFlip: name = "gnm_flip"; break;
        case TraceEventHook: name = "hook"; break;
    }
    fprintf(g_file, "EVENT kind=%s t_us=%" PRIu64 " call_us=%" PRIu64 " handle=%" PRId32 " index=%" PRId32 " rc=%" PRId32 " group=%" PRId32 " count=%" PRIu32 " mode=%" PRIu32 " address=0x%" PRIx64 " format=0x%" PRIx32 " tiling=%" PRIu32 " aspect=%" PRIu32 " width=%" PRIu32 " height=%" PRIu32 " pitch_pixels=%" PRIu32 " linear_estimate_bytes=%" PRIu64 " flip_arg=%" PRIu64 " first_dcb=0x%" PRIx64 " first_dcb_bytes=%" PRIu64 "\n", name, event->timeUs, event->durationUs, event->handle, event->index, event->result, event->group, event->count, event->mode, event->address, event->format, event->tiling, event->aspect, event->width, event->height, event->pitch, (uint64_t)event->pitch * event->height * 4u, event->flipArg, event->commandAddress, event->commandBytes);
}

static void write_status(int32_t handle) {
    OrbisVideoOutFlipStatus status = {0};
    const int32_t result = sceVideoOutGetFlipStatus(handle, &status);
    fprintf(g_file, "STATUS t_us=%" PRIu64 " handle=%" PRId32 " rc=%" PRId32 " flip_num=%" PRIu64 " process_time=%" PRIu64 " submit_time=%" PRIu64 " current_index=%" PRId32 " gpu_pending=%" PRId32 " flip_pending=%" PRId32 " flip_arg=%" PRId64 "\n", sceKernelGetProcessTime(), handle, result, status.num, status.ptime, status.stime, status.currentBuffer, status.numGpuFlipPending, status.numFlipPending, status.flipArg);
}

static void *writer_thread(void *unused) {
    (void)unused;
    const uint64_t started = sceKernelGetProcessTime();
    uint64_t nextStatus = started;
    for (;;) {
        TraceEventKind kind;
        TraceEvent event;
        unsigned drained = 0;
        while (drained < 512u && pop_event(&kind, &event)) { write_event(kind, &event); ++drained; }
        const uint64_t now = sceKernelGetProcessTime();
        if (now >= nextStatus) {
            const int32_t handle = __atomic_load_n(&g_lastHandle, __ATOMIC_ACQUIRE);
            if (handle >= 0) write_status(handle);
            nextStatus = now + 1000000ULL;
        }
        fflush(g_file);
        if (__atomic_load_n(&g_stopRequested, __ATOMIC_ACQUIRE) || (__atomic_load_n(&g_setupFinished, __ATOMIC_ACQUIRE) && (now - started >= TRACE_CAPTURE_US || ftell(g_file) >= TRACE_FILE_LIMIT_BYTES))) {
            __atomic_store_n(&g_captureActive, 0, __ATOMIC_RELEASE);
            break;
        }
        sceKernelUsleep(100000);
    }
    TraceEventKind kind;
    TraceEvent event;
    const uint64_t drainDeadline = sceKernelGetProcessTime() + 500000ULL;
    for (;;) {
        while (pop_event(&kind, &event)) write_event(kind, &event);
        if (__atomic_load_n(&g_claimed, __ATOMIC_ACQUIRE) == __atomic_load_n(&g_drained, __ATOMIC_ACQUIRE)) break;
        if (sceKernelGetProcessTime() >= drainDeadline) break;
        sceKernelUsleep(1000);
    }
    const uint64_t claimed = __atomic_load_n(&g_claimed, __ATOMIC_ACQUIRE);
    const uint64_t drained = __atomic_load_n(&g_drained, __ATOMIC_ACQUIRE);
    const uint32_t hookMask = __atomic_load_n(&g_hookMask, __ATOMIC_ACQUIRE);
    const int setupFinished = __atomic_load_n(&g_setupFinished, __ATOMIC_ACQUIRE);
    fprintf(g_file, "TRACE_END claimed=%" PRIu64 " drained=%" PRIu64 " pending_reservations=%" PRIu64 " dropped=%" PRIu64 " installed_mask=0x%02" PRIx32 " setup_complete=%d hooks_restored=%d\n", claimed, drained, claimed - drained, __atomic_load_n(&g_dropped, __ATOMIC_RELAXED), hookMask, setupFinished && hookMask == 0x0fu, __atomic_load_n(&g_hooksRestored, __ATOMIC_ACQUIRE));
    fclose(g_file);
    g_file = NULL;
    return NULL;
}

int trace_log_prepare(const struct proc_info *info) {
    if (!info) return 0;
    const long long epoch = (long long)time(NULL);
    for (unsigned suffix = 0; suffix < 64u; ++suffix) {
        snprintf(g_path, sizeof(g_path), "/data/winshipping-videoout-trace-CUSA07022-%d-%lld-%u.log", info->pid, epoch, suffix);
        g_file = fopen(g_path, "wx");
        if (g_file) break;
    }
    if (!g_file) return 0;
    fprintf(g_file, "TRACE_BEGIN title=%.9s package_version=%.6s pid=%d image_base=0x%" PRIx64 " log=%s capture_seconds=180 no_draw=1 no_framebuffer_reads=1\n", info->titleid, info->version, info->pid, info->base_address, g_path);
    fflush(g_file);
    return 1;
}

int trace_log_start(void) {
    if (!g_file) return 0;
    __atomic_store_n(&g_captureActive, 1, __ATOMIC_RELEASE);
    if (scePthreadCreate(&g_writerThread, NULL, writer_thread, NULL, "winship_vo_trace") == 0) {
        __atomic_store_n(&g_writerStarted, 1, __ATOMIC_RELEASE);
        return 1;
    }
    __atomic_store_n(&g_captureActive, 0, __ATOMIC_RELEASE);
    fclose(g_file);
    g_file = NULL;
    return 0;
}

void trace_log_stop(void) {
    __atomic_store_n(&g_stopRequested, 1, __ATOMIC_RELEASE);
    __atomic_store_n(&g_captureActive, 0, __ATOMIC_RELEASE);
    if (__atomic_exchange_n(&g_writerStarted, 0, __ATOMIC_ACQ_REL)) scePthreadJoin(g_writerThread, NULL);
}

void trace_log_enqueue(TraceEventKind kind, const TraceEvent *event) {
    if (!event || !__atomic_load_n(&g_captureActive, __ATOMIC_ACQUIRE)) return;
    for (unsigned attempt = 0; attempt < 4u; ++attempt) {
        uint64_t head = __atomic_load_n(&g_claimed, __ATOMIC_RELAXED);
        const uint64_t tail = __atomic_load_n(&g_drained, __ATOMIC_ACQUIRE);
        if (head - tail >= TRACE_QUEUE_CAPACITY) break;
        if (!__atomic_compare_exchange_n(&g_claimed, &head, head + 1u, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) continue;
        TraceSlot *slot = &g_queue[head & (TRACE_QUEUE_CAPACITY - 1u)];
        slot->kind = kind;
        slot->event = *event;
        __atomic_store_n(&slot->ready, head + 1u, __ATOMIC_RELEASE);
        return;
    }
    __atomic_add_fetch(&g_dropped, 1u, __ATOMIC_RELAXED);
}

void trace_log_note_handle(int32_t handle) { if (handle >= 0) __atomic_store_n(&g_lastHandle, handle, __ATOMIC_RELEASE); }

void trace_log_set_hook_mask(uint32_t mask) {
    flockfile(g_file);
    fprintf(g_file, "SETUP t_us=%" PRIu64 " installed_mask=0x%02" PRIx32 " missing_mask=0x%02" PRIx32 " complete=%d\n", sceKernelGetProcessTime(), mask, 0x0fu & ~mask, mask == 0x0fu);
    fflush(g_file);
    funlockfile(g_file);
    __atomic_store_n(&g_hookMask, mask, __ATOMIC_RELEASE);
    __atomic_store_n(&g_setupFinished, 1, __ATOMIC_RELEASE);
}

void trace_log_set_hooks_restored(void) { __atomic_store_n(&g_hooksRestored, 1, __ATOMIC_RELEASE); }
