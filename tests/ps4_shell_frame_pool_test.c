#include "platform/ps4/display/shell/ShellFramePool.h"

#include <assert.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { FrameBytes = 512, StressFrames = 50000 };

typedef struct StressContext {
    ShellFramePool pool;
    atomic_int producerDone;
    atomic_uint_fast64_t consumed;
} StressContext;

static void *producer(void *context) {
    StressContext *stress = context;
    for (uint32_t sequence = 1; sequence <= StressFrames; ++sequence) {
        ShellFramePoolSlot *slot = NULL;
        while (!(slot = shell_frame_pool_acquire(&stress->pool))) sched_yield();
        assert(slot->frame->length == FrameBytes);
        memcpy(slot->frame->bytes, &sequence, sizeof(sequence));
        memset(slot->frame->bytes + sizeof(sequence), (int)(sequence & 255u), FrameBytes - sizeof(sequence));
        assert(shell_frame_pool_publish(&stress->pool, slot));
        if ((sequence & 63u) == 0) while (atomic_load(&stress->consumed) < sequence / 64u) sched_yield();
    }
    atomic_store(&stress->producerDone, 1);
    return NULL;
}

static void *consumer(void *context) {
    StressContext *stress = context;
    uint32_t lastSequence = 0;
    while (!atomic_load(&stress->producerDone) || atomic_load(&stress->pool.latest)) {
        ShellFramePoolSlot *slot = shell_frame_pool_take(&stress->pool);
        if (!slot) { sched_yield(); continue; }
        uint32_t sequence = 0;
        memcpy(&sequence, slot->frame->bytes, sizeof(sequence));
        assert(sequence > lastSequence && sequence <= StressFrames);
        lastSequence = sequence;
        if ((sequence & 31u) == 0) for (int pause = 0; pause < 32; ++pause) sched_yield();
        for (size_t byte = sizeof(sequence); byte < FrameBytes; ++byte) assert(slot->frame->bytes[byte] == (uint8_t)(sequence & 255u));
        assert(shell_frame_pool_release(slot));
        atomic_fetch_add(&stress->consumed, 1);
    }
    return NULL;
}

int main(void) {
    ShellFramePool pool = {0};
    assert(shell_frame_pool_init(&pool, FrameBytes));
    ShellFramePoolSlot *first = shell_frame_pool_acquire(&pool);
    ShellFramePoolSlot *second = shell_frame_pool_acquire(&pool);
    ShellFramePoolSlot *third = shell_frame_pool_acquire(&pool);
    assert(first && second && third && first != second && first != third && second != third);
    assert(!shell_frame_pool_acquire(&pool));
    assert(!shell_frame_pool_destroy(&pool));
    assert(shell_frame_pool_abandon(third));
    assert(shell_frame_pool_publish(&pool, first));
    assert(shell_frame_pool_publish(&pool, second));
    ShellFramePoolSlot *held = shell_frame_pool_take(&pool);
    assert(held == second);
    assert(shell_frame_pool_acquire(&pool) == first);
    assert(shell_frame_pool_acquire(&pool) == third);
    assert(!shell_frame_pool_acquire(&pool));
    assert(!shell_frame_pool_destroy(&pool));
    assert(shell_frame_pool_abandon(first));
    assert(shell_frame_pool_abandon(third));
    assert(shell_frame_pool_release(held));
    assert(shell_frame_pool_destroy(&pool));
    assert(shell_frame_pool_init(&pool, FrameBytes));
    third = shell_frame_pool_acquire(&pool);
    assert(third);
    assert(shell_frame_pool_publish(&pool, third));
    shell_frame_pool_drain(&pool);
    assert(shell_frame_pool_destroy(&pool));

    StressContext stress = {0};
    assert(shell_frame_pool_init(&stress.pool, FrameBytes));
    pthread_t producerThread;
    pthread_t consumerThread;
    assert(pthread_create(&producerThread, NULL, producer, &stress) == 0);
    assert(pthread_create(&consumerThread, NULL, consumer, &stress) == 0);
    assert(pthread_join(producerThread, NULL) == 0);
    assert(pthread_join(consumerThread, NULL) == 0);
    const uint64_t consumed = atomic_load(&stress.consumed);
    assert(consumed >= StressFrames / 64u && consumed <= StressFrames);
    assert(shell_frame_pool_destroy(&stress.pool));
    printf("PS4 ShellUI frame pool stress passed: published=%d consumed=%llu slots=%d\n", StressFrames, (unsigned long long)consumed, SHELL_FRAME_POOL_SLOTS);
}
