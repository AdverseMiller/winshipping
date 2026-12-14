#include "ShellPadSampler.h"
#include "runtime/WallClockC.h"

#include <orbis/Pad.h>
#include <orbis/UserService.h>
#include <orbis/libkernel.h>

#include <stdatomic.h>
#include <stdint.h>
#include <string.h>

enum { PadPeriodMicroseconds = 16667, PadRetryMicroseconds = 250000 };

static ShellPadQueue samples;
static OrbisPthread samplerThread;
static atomic_int stopRequested;
static atomic_int running;
static atomic_uint_fast64_t successfulReads;
static atomic_int lastResult;

static uint64_t monotonic_microseconds(void) { return shell_wall_microseconds(); }

static int read_buttons(int32_t *handle, int32_t *user, int *owned, uint32_t *buttons) {
    if (!handle || !user || !owned || !buttons) return -1;
    *buttons = 0;
    if (*handle < 0) {
        int32_t currentUser = -1;
        if (sceUserServiceGetForegroundUser(&currentUser) != 0 || currentUser < 0 || currentUser == 0xff) {
            if (sceUserServiceGetInitialUser(&currentUser) != 0 || currentUser < 0 || currentUser == 0xff) return -2;
        }
        *handle = scePadGetHandle(currentUser, ORBIS_PAD_PORT_TYPE_STANDARD, 0);
        *owned = 0;
        if (*handle < 0) {
            (void)scePadInit();
            *handle = scePadOpen(currentUser, ORBIS_PAD_PORT_TYPE_STANDARD, 0, NULL);
            if (*handle >= 0) *owned = 1;
        }
        if (*handle < 0) return -3;
        *user = currentUser;
    }
    OrbisPadData data;
    memset(&data, 0, sizeof(data));
    const int result = scePadReadState(*handle, &data);
    if (result != 0 || !data.connected) {
        if (*owned) (void)scePadClose(*handle);
        *handle = -1;
        *user = -1;
        *owned = 0;
        return result != 0 ? result : -4;
    }
    *buttons = data.buttons;
    return 0;
}

static void *sample_worker(void *unused) {
    (void)unused;
    int32_t handle = -1;
    int32_t user = -1;
    int owned = 0;
    uint64_t nextRead = 0;
    while (!atomic_load_explicit(&stopRequested, memory_order_acquire)) {
        const uint64_t now = monotonic_microseconds();
        if (!now || now >= nextRead) {
            uint32_t buttons = 0;
            const int result = read_buttons(&handle, &user, &owned, &buttons);
            atomic_store_explicit(&lastResult, result, memory_order_release);
            if (result == 0) atomic_fetch_add_explicit(&successfulReads, 1, memory_order_relaxed);
            (void)shell_pad_queue_push(&samples, (ShellPadSample){.sampledAtMicroseconds = now, .buttons = buttons, .result = result});
            nextRead = now + (result == 0 ? PadPeriodMicroseconds : PadRetryMicroseconds);
        }
        const uint64_t after = monotonic_microseconds();
        const uint64_t wait = after && nextRead > after ? nextRead - after : 1000u;
        (void)sceKernelUsleep((unsigned)(wait < 1000u ? 1000u : wait > 16000u ? 16000u : wait));
    }
    if (owned && handle >= 0) (void)scePadClose(handle);
    return NULL;
}

int shell_pad_sampler_start(void) {
    if (atomic_exchange_explicit(&running, 1, memory_order_acq_rel)) return -1;
    shell_pad_queue_init(&samples);
    atomic_store_explicit(&stopRequested, 0, memory_order_release);
    atomic_store_explicit(&successfulReads, 0, memory_order_relaxed);
    atomic_store_explicit(&lastResult, -9999, memory_order_relaxed);
    if (scePthreadCreate(&samplerThread, NULL, sample_worker, NULL, "winship_shell_pad") == 0) return 0;
    atomic_store_explicit(&running, 0, memory_order_release);
    return -2;
}

void shell_pad_sampler_stop(void) {
    if (!atomic_exchange_explicit(&running, 0, memory_order_acq_rel)) return;
    atomic_store_explicit(&stopRequested, 1, memory_order_release);
    (void)scePthreadJoin(samplerThread, NULL);
}

int shell_pad_sampler_take(ShellPadSample *sample) { return shell_pad_queue_pop(&samples, sample); }
int shell_pad_sampler_pending(void) { return shell_pad_queue_pending(&samples); }
uint64_t shell_pad_sampler_successful_reads(void) { return atomic_load_explicit(&successfulReads, memory_order_acquire); }
int32_t shell_pad_sampler_last_result(void) { return atomic_load_explicit(&lastResult, memory_order_acquire); }
