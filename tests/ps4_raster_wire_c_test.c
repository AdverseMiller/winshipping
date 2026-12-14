#include "platform/ps4/transport/RasterWire.h"

#include <assert.h>
#include <stdio.h>

static WinshippingPs4RasterHeader header(uint64_t sequence) {
    WinshippingPs4RasterHeader result = {0};
    result.sequence = sequence;
    result.magic = WINSHIPPING_PS4_RASTER_MAGIC;
    result.version = WINSHIPPING_PS4_RASTER_VERSION;
    result.headerBytes = sizeof(result);
    result.viewportWidth = 16;
    result.viewportHeight = 16;
    result.pixelFormat = WINSHIPPING_PS4_RASTER_FORMAT_RGBA8;
    result.totalBytes = sizeof(result);
    return result;
}

int main(void) {
    unsigned char bytes[sizeof(WinshippingPs4RasterHeader) + 16] = {0};
    WinshippingPs4RasterHeader source = header(1);
    WinshippingPs4RasterHeader observed = {0};
    memcpy(bytes, &source, sizeof(source));
    assert(winshipping_ps4_validate_raster_frame(bytes, sizeof(source), 0, &observed) == WINSHIPPING_PS4_RASTER_NONE && observed.sequence == 1 && observed.pixelBytes == 0);
    assert(winshipping_ps4_validate_raster_frame(bytes, sizeof(source), 1, NULL) == WINSHIPPING_PS4_RASTER_SEQUENCE);
    assert(winshipping_ps4_validate_raster_frame(bytes, sizeof(source) - 1, 0, NULL) == WINSHIPPING_PS4_RASTER_LENGTH);
    source.contentX = 3;
    source.contentY = 4;
    source.contentWidth = 2;
    source.contentHeight = 2;
    source.strideBytes = 8;
    source.pixelBytes = 16;
    source.totalBytes = sizeof(bytes);
    memcpy(bytes, &source, sizeof(source));
    assert(winshipping_ps4_validate_raster_frame(bytes, sizeof(bytes), 0, &observed) == WINSHIPPING_PS4_RASTER_NONE && observed.contentWidth == 2 && observed.contentY == 4);
    assert(winshipping_ps4_validate_raster_frame(bytes, sizeof(bytes) - 1, 0, NULL) == WINSHIPPING_PS4_RASTER_FORMAT);
    source.magic ^= 1;
    memcpy(bytes, &source, sizeof(source));
    assert(winshipping_ps4_validate_raster_frame(bytes, sizeof(bytes), 0, NULL) == WINSHIPPING_PS4_RASTER_FORMAT);
    source = header(2);
    source.viewportWidth = 8192;
    source.viewportHeight = 8192;
    memcpy(bytes, &source, sizeof(source));
    assert(winshipping_ps4_validate_raster_frame(bytes, sizeof(source), 0, NULL) == WINSHIPPING_PS4_RASTER_VIEWPORT);
    source = header(2);
    source.contentX = 15;
    source.contentWidth = 2;
    source.contentHeight = 1;
    source.strideBytes = 8;
    source.pixelBytes = 8;
    source.totalBytes = sizeof(source) + 8;
    memcpy(bytes, &source, sizeof(source));
    assert(winshipping_ps4_validate_raster_frame(bytes, sizeof(source) + 8, 0, NULL) == WINSHIPPING_PS4_RASTER_CONTENT);
    source = header(2);
    source.contentX = 1;
    memcpy(bytes, &source, sizeof(source));
    assert(winshipping_ps4_validate_raster_frame(bytes, sizeof(source), 0, NULL) == WINSHIPPING_PS4_RASTER_CONTENT);
    source = header(2);
    source.reserved = 1;
    memcpy(bytes, &source, sizeof(source));
    assert(winshipping_ps4_validate_raster_frame(bytes, sizeof(source), 0, NULL) == WINSHIPPING_PS4_RASTER_FORMAT);
    assert(winshipping_ps4_validate_raster_frame(NULL, sizeof(source), 0, NULL) == WINSHIPPING_PS4_RASTER_LENGTH);
    puts("PS4 C raster wire tests passed");
    return 0;
}
