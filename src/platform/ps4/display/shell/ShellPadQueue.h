#pragma once

#include <stdatomic.h>
#include <stdint.h>

enum { ShellPadQueueCapacity = 1024 };

typedef struct ShellPadSample {
    uint64_t sampledAtMicroseconds;
    uint32_t buttons;
    int32_t result;
} ShellPadSample;

typedef struct ShellPadQueue {
    _Atomic uint64_t written;
    _Atomic uint64_t read;
    ShellPadSample samples[ShellPadQueueCapacity];
} ShellPadQueue;

void shell_pad_queue_init(ShellPadQueue *queue);
int shell_pad_queue_push(ShellPadQueue *queue, ShellPadSample sample);
int shell_pad_queue_pop(ShellPadQueue *queue, ShellPadSample *sample);
int shell_pad_queue_pending(const ShellPadQueue *queue);
