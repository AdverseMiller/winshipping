#pragma once

#include <stdint.h>

#include <GoldHEN.h>

typedef enum TraceEventKind {
    TraceEventRegister = 1,
    TraceEventBuffer = 2,
    TraceEventUnregister = 3,
    TraceEventVideoFlip = 4,
    TraceEventGnmFlip = 5,
    TraceEventHook = 6,
} TraceEventKind;

typedef struct TraceEvent {
    uint64_t timeUs;
    uint64_t durationUs;
    uint64_t address;
    uint64_t flipArg;
    uint64_t commandAddress;
    uint64_t commandBytes;
    int32_t handle;
    int32_t index;
    int32_t result;
    int32_t group;
    uint32_t count;
    uint32_t mode;
    uint32_t format;
    uint32_t tiling;
    uint32_t aspect;
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
} TraceEvent;

int trace_log_prepare(const struct proc_info *info);
int trace_log_start(void);
void trace_log_stop(void);
void trace_log_enqueue(TraceEventKind kind, const TraceEvent *event);
void trace_log_note_handle(int32_t handle);
void trace_log_set_hook_mask(uint32_t mask);
void trace_log_set_hooks_restored(void);
