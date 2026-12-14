#include "RetainedCanvas.h"

#include <string.h>

enum { CHANNELS = 4, CANVAS_STEP = 256, MAX_PIXEL_BYTES = 33554432 };

static uint16_t rounded_size(uint16_t content, uint16_t viewport) {
    const unsigned rounded = ((unsigned)content + CANVAS_STEP - 1u) / CANVAS_STEP * CANVAS_STEP;
    return (uint16_t)(rounded > viewport ? viewport : rounded);
}

int shell_retained_canvas_plan(ShellRetainedRect rect, uint16_t currentWidth, uint16_t currentHeight, ShellRetainedCanvas *out) {
    if (!out || !rect.viewportWidth || !rect.viewportHeight || !rect.contentWidth || !rect.contentHeight || rect.contentX >= rect.viewportWidth || rect.contentY >= rect.viewportHeight || rect.contentWidth > rect.viewportWidth - rect.contentX || rect.contentHeight > rect.viewportHeight - rect.contentY || (uint64_t)rect.viewportWidth * rect.viewportHeight * CHANNELS > MAX_PIXEL_BYTES) return 0;
    const uint16_t roundedWidth = rounded_size(rect.contentWidth, rect.viewportWidth);
    const uint16_t roundedHeight = rounded_size(rect.contentHeight, rect.viewportHeight);
    const uint16_t width = currentWidth <= rect.viewportWidth && currentWidth > roundedWidth ? currentWidth : roundedWidth;
    const uint16_t height = currentHeight <= rect.viewportHeight && currentHeight > roundedHeight ? currentHeight : roundedHeight;
    if (width < rect.contentWidth || height < rect.contentHeight) return 0;
    const uint16_t x = rect.contentX > rect.viewportWidth - width ? rect.viewportWidth - width : rect.contentX;
    const uint16_t y = rect.contentY > rect.viewportHeight - height ? rect.viewportHeight - height : rect.contentY;
    *out = (ShellRetainedCanvas){x, y, width, height, (uint16_t)(rect.contentX - x), (uint16_t)(rect.contentY - y), width == currentWidth && height == currentHeight};
    return 1;
}

int shell_retained_canvas_copy(const ShellRetainedCanvas *layout, const uint8_t *source, size_t sourceLength, uint16_t sourceWidth, uint16_t sourceHeight, uint8_t *destination, size_t destinationLength) {
    if (!layout || !source || !destination || !sourceWidth || !sourceHeight || sourceWidth > layout->width || sourceHeight > layout->height || layout->pixelX > layout->width - sourceWidth || layout->pixelY > layout->height - sourceHeight || sourceLength != (size_t)sourceWidth * sourceHeight * CHANNELS || destinationLength != (size_t)layout->width * layout->height * CHANNELS || destinationLength > MAX_PIXEL_BYTES) return 0;
    memset(destination, 0, destinationLength);
    for (uint16_t row = 0; row < sourceHeight; ++row) memcpy(destination + ((size_t)(layout->pixelY + row) * layout->width + layout->pixelX) * CHANNELS, source + (size_t)row * sourceWidth * CHANNELS, (size_t)sourceWidth * CHANNELS);
    return 1;
}
