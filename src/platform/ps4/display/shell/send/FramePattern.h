#ifndef WINSHIPPING_PS4_SHELL_SENDER_FRAME_PATTERN_H
#define WINSHIPPING_PS4_SHELL_SENDER_FRAME_PATTERN_H

#include "../../../transport/RasterWire.h"

#include <stdint.h>

enum { SHELL_SENDER_WIDTH = 16, SHELL_SENDER_HEIGHT = 16, SHELL_SENDER_CHANNELS = 4, SHELL_SENDER_COUNT = 8 };

typedef struct ShellSenderFrame {
    WinshippingPs4RasterHeader header;
    uint8_t rgba[SHELL_SENDER_WIDTH * SHELL_SENDER_HEIGHT * SHELL_SENDER_CHANNELS];
} ShellSenderFrame;

_Static_assert(sizeof(ShellSenderFrame) == 1072, "ShellUI synthetic raster frame size changed");

int shell_sender_make_frame(ShellSenderFrame *frame, unsigned index);

#endif
