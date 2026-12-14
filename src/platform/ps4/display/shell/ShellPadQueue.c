#include "ShellPadQueue.h"

#include <stddef.h>

void shell_pad_queue_init(ShellPadQueue *queue) {
    if (!queue) return;
    atomic_store_explicit(&queue->written, 0, memory_order_relaxed);
    atomic_store_explicit(&queue->read, 0, memory_order_relaxed);
}

int shell_pad_queue_push(ShellPadQueue *queue, ShellPadSample sample) {
    if (!queue) return 0;
    const uint64_t written = atomic_load_explicit(&queue->written, memory_order_relaxed);
    const uint64_t read = atomic_load_explicit(&queue->read, memory_order_acquire);
    if (written - read >= ShellPadQueueCapacity) return 0;
    queue->samples[written % ShellPadQueueCapacity] = sample;
    atomic_store_explicit(&queue->written, written + 1, memory_order_release);
    return 1;
}

int shell_pad_queue_pop(ShellPadQueue *queue, ShellPadSample *sample) {
    if (!queue || !sample) return 0;
    const uint64_t read = atomic_load_explicit(&queue->read, memory_order_relaxed);
    const uint64_t written = atomic_load_explicit(&queue->written, memory_order_acquire);
    if (read == written) return 0;
    *sample = queue->samples[read % ShellPadQueueCapacity];
    atomic_store_explicit(&queue->read, read + 1, memory_order_release);
    return 1;
}

int shell_pad_queue_pending(const ShellPadQueue *queue) {
    if (!queue) return 0;
    return atomic_load_explicit(&queue->written, memory_order_acquire) != atomic_load_explicit(&queue->read, memory_order_acquire);
}
