#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { SHELL_BITMAP_ROOT_UNAVAILABLE = -9 };

__attribute__((visibility("hidden"))) int shell_bitmap_is_active(void);
__attribute__((visibility("hidden"))) int shell_bitmap_show_received_frame_on_ui_thread(void *frame, size_t frameLength);
int shell_probe_show_bitmap_on_ui_thread(void);
int shell_probe_hide_bitmap_on_ui_thread(void);
int shell_probe_show_raster_on_ui_thread(const void *frame, size_t frameLength);

#ifdef __cplusplus
}
#endif
