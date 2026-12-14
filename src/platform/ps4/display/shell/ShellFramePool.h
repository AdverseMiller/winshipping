#pragma once

#include "FrameRead.h"

#include <stdatomic.h>
#include <stddef.h>

enum { SHELL_FRAME_POOL_SLOTS = 3 };

typedef struct ShellFramePoolSlot {
    atomic_int state;
    ShellOwnedFrame *frame;
} ShellFramePoolSlot;

typedef struct ShellFramePool {
    ShellFramePoolSlot slots[SHELL_FRAME_POOL_SLOTS];
    _Atomic(ShellFramePoolSlot *) latest;
} ShellFramePool;

/* One producer acquires/writes/publishes; one consumer takes/reads/releases. */
int shell_frame_pool_init(ShellFramePool *pool, size_t frameBytes);
ShellFramePoolSlot *shell_frame_pool_acquire(ShellFramePool *pool);
int shell_frame_pool_abandon(ShellFramePoolSlot *slot);
int shell_frame_pool_publish(ShellFramePool *pool, ShellFramePoolSlot *slot);
ShellFramePoolSlot *shell_frame_pool_take(ShellFramePool *pool);
int shell_frame_pool_release(ShellFramePoolSlot *slot);
void shell_frame_pool_drain(ShellFramePool *pool);
int shell_frame_pool_destroy(ShellFramePool *pool);
