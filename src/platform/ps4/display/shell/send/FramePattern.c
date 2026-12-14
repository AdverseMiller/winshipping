#include "FramePattern.h"

#include <stddef.h>

int shell_sender_make_frame(ShellSenderFrame *frame, unsigned index) {
    if (!frame || index >= SHELL_SENDER_COUNT) return 0;
    frame->header = (WinshippingPs4RasterHeader){.sequence = (uint64_t)index + 1, .magic = WINSHIPPING_PS4_RASTER_MAGIC, .version = WINSHIPPING_PS4_RASTER_VERSION, .headerBytes = sizeof(WinshippingPs4RasterHeader), .viewportWidth = 1920, .viewportHeight = 1080, .contentX = (uint16_t)(80u + index * 24u), .contentY = (uint16_t)(160u + index * 8u), .contentWidth = SHELL_SENDER_WIDTH, .contentHeight = SHELL_SENDER_HEIGHT, .pixelFormat = WINSHIPPING_PS4_RASTER_FORMAT_RGBA8, .strideBytes = SHELL_SENDER_WIDTH * SHELL_SENDER_CHANNELS, .pixelBytes = sizeof(frame->rgba), .totalBytes = sizeof(*frame), .reserved = 0};
    for (unsigned y = 0; y < SHELL_SENDER_HEIGHT; ++y) {
        for (unsigned x = 0; x < SHELL_SENDER_WIDTH; ++x) {
            const size_t offset = (y * SHELL_SENDER_WIDTH + x) * SHELL_SENDER_CHANNELS;
            const int border = x == 0 || y == 0 || x == SHELL_SENDER_WIDTH - 1 || y == SHELL_SENDER_HEIGHT - 1;
            frame->rgba[offset] = border ? 242 : 25;
            frame->rgba[offset + 1] = border ? 184 : 105;
            frame->rgba[offset + 2] = border ? 63 : 220;
            frame->rgba[offset + 3] = 255;
        }
    }
    return 1;
}
