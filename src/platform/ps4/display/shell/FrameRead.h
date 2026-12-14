#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ShellOwnedFrame {
    size_t length;
    uint8_t bytes[];
} ShellOwnedFrame;

typedef int32_t (*ShellFrameReadSome)(void *context, void *bytes, size_t length);

enum ShellFrameReadResult {
    SHELL_FRAME_READ_OK = 0,
    SHELL_FRAME_READ_DROPPED = 1,
    SHELL_FRAME_READ_IO = -1,
    SHELL_FRAME_READ_INVALID = -2,
    SHELL_FRAME_READ_MEMORY = -3
};

int shell_frame_read(ShellFrameReadSome readSome, void *context, uint64_t lastSequence, int retain, ShellOwnedFrame **output, uint64_t *sequence, int *empty);
void shell_frame_free(ShellOwnedFrame *frame);

#ifdef __cplusplus
}
#endif
