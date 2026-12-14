#pragma once

#include <stddef.h>
#include <stdint.h>

typedef struct ShellRetainedRect {
    uint16_t viewportWidth;
    uint16_t viewportHeight;
    uint16_t contentX;
    uint16_t contentY;
    uint16_t contentWidth;
    uint16_t contentHeight;
} ShellRetainedRect;

typedef struct ShellRetainedCanvas {
    uint16_t x;
    uint16_t y;
    uint16_t width;
    uint16_t height;
    uint16_t pixelX;
    uint16_t pixelY;
    int reusable;
} ShellRetainedCanvas;

int shell_retained_canvas_plan(ShellRetainedRect rect, uint16_t currentWidth, uint16_t currentHeight, ShellRetainedCanvas *out);
int shell_retained_canvas_copy(const ShellRetainedCanvas *layout, const uint8_t *source, size_t sourceLength, uint16_t sourceWidth, uint16_t sourceHeight, uint8_t *destination, size_t destinationLength);
