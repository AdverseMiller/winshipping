#include "ShellFramePool.h"

#include <stdint.h>
#include <stdlib.h>

enum { SlotFree = 0, SlotWriting = 1, SlotPublished = 2, SlotHeld = 3 };

int shell_frame_pool_init(ShellFramePool *pool, size_t frameBytes) {
    if (!pool || !frameBytes || frameBytes > SIZE_MAX - sizeof(ShellOwnedFrame)) return 0;
    for (size_t index = 0; index < SHELL_FRAME_POOL_SLOTS; ++index) if (pool->slots[index].frame) return 0;
    atomic_init(&pool->latest, NULL);
    for (size_t index = 0; index < SHELL_FRAME_POOL_SLOTS; ++index) {
        ShellFramePoolSlot *slot = &pool->slots[index];
        atomic_init(&slot->state, SlotFree);
        slot->frame = malloc(sizeof(ShellOwnedFrame) + frameBytes);
        if (!slot->frame) {
            for (size_t previous = 0; previous < index; ++previous) {
                free(pool->slots[previous].frame);
                pool->slots[previous].frame = NULL;
            }
            return 0;
        }
        slot->frame->length = frameBytes;
    }
    return 1;
}

ShellFramePoolSlot *shell_frame_pool_acquire(ShellFramePool *pool) {
    if (!pool) return NULL;
    for (size_t index = 0; index < SHELL_FRAME_POOL_SLOTS; ++index) {
        ShellFramePoolSlot *slot = &pool->slots[index];
        int expected = SlotFree;
        if (slot->frame && atomic_compare_exchange_strong_explicit(&slot->state, &expected, SlotWriting, memory_order_acquire, memory_order_relaxed)) return slot;
    }
    return NULL;
}

int shell_frame_pool_abandon(ShellFramePoolSlot *slot) {
    if (!slot) return 0;
    int expected = SlotWriting;
    return atomic_compare_exchange_strong_explicit(&slot->state, &expected, SlotFree, memory_order_release, memory_order_relaxed);
}

int shell_frame_pool_publish(ShellFramePool *pool, ShellFramePoolSlot *slot) {
    if (!pool || !slot) return 0;
    int owned = 0;
    for (size_t index = 0; index < SHELL_FRAME_POOL_SLOTS; ++index) if (slot == &pool->slots[index]) owned = 1;
    if (!owned || !slot->frame) return 0;
    int expected = SlotWriting;
    if (!atomic_compare_exchange_strong_explicit(&slot->state, &expected, SlotPublished, memory_order_release, memory_order_relaxed)) return 0;
    ShellFramePoolSlot *displaced = atomic_exchange_explicit(&pool->latest, slot, memory_order_acq_rel);
    if (displaced) atomic_store_explicit(&displaced->state, SlotFree, memory_order_release);
    return 1;
}

ShellFramePoolSlot *shell_frame_pool_take(ShellFramePool *pool) {
    if (!pool) return NULL;
    ShellFramePoolSlot *slot = atomic_exchange_explicit(&pool->latest, NULL, memory_order_acq_rel);
    if (!slot) return NULL;
    atomic_store_explicit(&slot->state, SlotHeld, memory_order_release);
    return slot;
}

int shell_frame_pool_release(ShellFramePoolSlot *slot) {
    if (!slot) return 0;
    int expected = SlotHeld;
    return atomic_compare_exchange_strong_explicit(&slot->state, &expected, SlotFree, memory_order_release, memory_order_relaxed);
}

void shell_frame_pool_drain(ShellFramePool *pool) {
    if (!pool) return;
    ShellFramePoolSlot *slot = atomic_exchange_explicit(&pool->latest, NULL, memory_order_acq_rel);
    if (slot) atomic_store_explicit(&slot->state, SlotFree, memory_order_release);
}

int shell_frame_pool_destroy(ShellFramePool *pool) {
    if (!pool || atomic_load_explicit(&pool->latest, memory_order_acquire)) return 0;
    for (size_t index = 0; index < SHELL_FRAME_POOL_SLOTS; ++index) if (atomic_load_explicit(&pool->slots[index].state, memory_order_acquire) != SlotFree) return 0;
    for (size_t index = 0; index < SHELL_FRAME_POOL_SLOTS; ++index) {
        free(pool->slots[index].frame);
        pool->slots[index].frame = NULL;
    }
    return 1;
}
