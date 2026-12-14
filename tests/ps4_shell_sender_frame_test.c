#include "../src/platform/ps4/display/shell/send/FramePattern.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

int main(void) {
    ShellSenderFrame frame;
    uint64_t previous = 0;
    for (unsigned index = 0; index < SHELL_SENDER_COUNT; ++index) {
        memset(&frame, 0xa5, sizeof(frame));
        assert(shell_sender_make_frame(&frame, index));
        WinshippingPs4RasterHeader header = {0};
        assert(winshipping_ps4_validate_raster_frame(&frame, sizeof(frame), previous, &header) == WINSHIPPING_PS4_RASTER_NONE);
        assert(header.sequence == index + 1 && header.contentX == 80 + index * 24 && header.contentY == 160 + index * 8);
        assert(header.contentWidth == SHELL_SENDER_WIDTH && header.contentHeight == SHELL_SENDER_HEIGHT && header.pixelBytes == sizeof(frame.rgba));
        assert(frame.rgba[0] == 242 && frame.rgba[1] == 184 && frame.rgba[2] == 63 && frame.rgba[3] == 255);
        const size_t inside = (8 * SHELL_SENDER_WIDTH + 8) * SHELL_SENDER_CHANNELS;
        assert(frame.rgba[inside] == 25 && frame.rgba[inside + 1] == 105 && frame.rgba[inside + 2] == 220 && frame.rgba[inside + 3] == 255);
        assert(winshipping_ps4_validate_raster_frame(&frame, sizeof(frame), header.sequence, NULL) == WINSHIPPING_PS4_RASTER_SEQUENCE);
        previous = header.sequence;
    }
    ShellSenderFrame saved = frame;
    assert(!shell_sender_make_frame(&frame, SHELL_SENDER_COUNT));
    assert(memcmp(&frame, &saved, sizeof(frame)) == 0);
    return 0;
}
