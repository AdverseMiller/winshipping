#include "platform/ps4/display/shell/RetainedCanvas.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void test_moving_and_shrinking_content_keeps_texture(void) {
    ShellRetainedRect first = {1920, 1080, 600, 300, 300, 180};
    ShellRetainedCanvas layout;
    assert(shell_retained_canvas_plan(first, 0, 0, &layout));
    assert(layout.width == 512 && layout.height == 256 && layout.x == 600 && layout.y == 300 && !layout.reusable);
    ShellRetainedRect moved = {1920, 1080, 1880, 1060, 40, 20};
    assert(shell_retained_canvas_plan(moved, layout.width, layout.height, &layout));
    assert(layout.reusable && layout.x == 1408 && layout.y == 824 && layout.pixelX == 472 && layout.pixelY == 236);
    uint8_t source[40 * 20 * 4];
    uint8_t pixels[512 * 256 * 4];
    memset(source, 0x7a, sizeof(source));
    assert(shell_retained_canvas_copy(&layout, source, sizeof(source), 40, 20, pixels, sizeof(pixels)));
    assert(pixels[0] == 0 && pixels[((size_t)236 * 512 + 472) * 4] == 0x7a && pixels[sizeof(pixels) - 1] == 0x7a);
    assert(!shell_retained_canvas_copy(&layout, source, sizeof(source) - 1, 40, 20, pixels, sizeof(pixels)));
}

static void test_growth_and_viewport_change(void) {
    ShellRetainedCanvas layout;
    ShellRetainedRect larger = {1920, 1080, 100, 50, 600, 300};
    assert(shell_retained_canvas_plan(larger, 512, 256, &layout));
    assert(layout.width == 768 && layout.height == 512 && !layout.reusable);
    ShellRetainedRect smallerViewport = {1280, 720, 0, 0, 300, 180};
    assert(shell_retained_canvas_plan(smallerViewport, 1920, 1080, &layout));
    assert(layout.width == 512 && layout.height == 256 && !layout.reusable);
    assert(!shell_retained_canvas_plan((ShellRetainedRect){1920, 1080, 1900, 0, 40, 20}, 0, 0, &layout));
}

int main(void) {
    test_moving_and_shrinking_content_keeps_texture();
    test_growth_and_viewport_change();
    puts("ps4 shell retained canvas: ok");
    return 0;
}
