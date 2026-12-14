#include "platform/ps4/display/shell/ShellPadQueue.h"

#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>

enum { ConcurrentSamples = 100000 };

static ShellPadQueue concurrentQueue;
static atomic_int producerDone;

static void *produce_samples(void *unused) {
    (void)unused;
    for (uint32_t index = 1; index <= ConcurrentSamples; ++index) {
        const ShellPadSample sample = {.sampledAtMicroseconds = index * 16667u, .buttons = index, .result = 0};
        while (!shell_pad_queue_push(&concurrentQueue, sample)) {}
    }
    atomic_store(&producerDone, 1);
    return NULL;
}

static void test_capacity_and_order(void) {
    ShellPadQueue queue;
    shell_pad_queue_init(&queue);
    assert(!shell_pad_queue_pending(&queue));
    for (uint32_t index = 0; index < ShellPadQueueCapacity; ++index) {
        assert(shell_pad_queue_push(&queue, (ShellPadSample){.sampledAtMicroseconds = index, .buttons = index, .result = 0}));
    }
    assert(shell_pad_queue_pending(&queue));
    assert(!shell_pad_queue_push(&queue, (ShellPadSample){.sampledAtMicroseconds = 9999, .buttons = 9999, .result = 0}));
    ShellPadSample sample;
    for (uint32_t index = 0; index < ShellPadQueueCapacity; ++index) {
        assert(shell_pad_queue_pop(&queue, &sample));
        assert(sample.sampledAtMicroseconds == index);
        assert(sample.buttons == index);
    }
    assert(!shell_pad_queue_pending(&queue));
    assert(!shell_pad_queue_pop(&queue, &sample));
    assert(shell_pad_queue_push(&queue, (ShellPadSample){.sampledAtMicroseconds = 10000, .buttons = 123, .result = -4}));
    assert(shell_pad_queue_pop(&queue, &sample));
    assert(sample.buttons == 123 && sample.result == -4);
}

static void test_concurrent_samples(void) {
    shell_pad_queue_init(&concurrentQueue);
    pthread_t producer;
    assert(pthread_create(&producer, NULL, produce_samples, NULL) == 0);
    for (uint32_t expected = 1; expected <= ConcurrentSamples; ++expected) {
        ShellPadSample sample;
        while (!shell_pad_queue_pop(&concurrentQueue, &sample)) {}
        assert(sample.buttons == expected);
        assert(sample.sampledAtMicroseconds == (uint64_t)expected * 16667u);
    }
    assert(pthread_join(producer, NULL) == 0);
    assert(atomic_load(&producerDone));
}

int main(void) {
    test_capacity_and_order();
    test_concurrent_samples();
    puts("PS4 ShellUI pad queue tests passed");
    return 0;
}
