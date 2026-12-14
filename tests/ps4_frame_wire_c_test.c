#include "platform/ps4/transport/Wire.h"

#include <assert.h>
#include <stdio.h>

int main(void) {
    WinshippingPs4Frame frame = {0};
    frame.header.sequence = 1;
    frame.header.magic = WINSHIPPING_PS4_FRAME_MAGIC;
    frame.header.version = WINSHIPPING_PS4_FRAME_VERSION;
    frame.header.frameBytes = sizeof(frame);
    frame.header.viewportWidth = 1920;
    frame.header.viewportHeight = 1080;
    frame.header.boxCount = 1;
    frame.boxes[0] = (WinshippingPs4BoxCoordinates){853, 439, 225, 445};
    const unsigned char* bytes = (const unsigned char*)&frame;
    assert(bytes[8] == 'W' && bytes[9] == 'S' && bytes[10] == 'F' && bytes[11] == '1');
    assert(winshipping_ps4_validate_frame(&frame, 0) == WINSHIPPING_PS4_FRAME_NONE);
    assert(winshipping_ps4_validate_frame(&frame, 1) == WINSHIPPING_PS4_FRAME_SEQUENCE);
    frame.boxes[0].width = 1200;
    assert(winshipping_ps4_validate_frame(&frame, 0) == WINSHIPPING_PS4_FRAME_BOX);
    frame.boxes[0].width = 225;
    frame.boxes[1].height = 1;
    assert(winshipping_ps4_validate_frame(&frame, 0) == WINSHIPPING_PS4_FRAME_PADDING);
    assert(winshipping_ps4_validate_frame(NULL, 0) == WINSHIPPING_PS4_FRAME_LENGTH);
    puts("PS4 C frame wire tests passed");
    return 0;
}
