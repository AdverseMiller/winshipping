#pragma once

#include "box_stream_protocol.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if defined(__cplusplus)
extern "C" {
#endif

struct tu104_raster_metrics {
    unsigned box_thickness;
    unsigned plain_line_radius;
    unsigned outlined_line_radius;
    unsigned health_width;
    unsigned health_gap;
    unsigned health_border;
    unsigned hat_inset;
    unsigned hat_row_stride;
};

typedef bool (*tu104_raster_pixel_fn)(void *context, unsigned x, unsigned y,
                                      uint32_t color, uint8_t priority);

struct tu104_raster_sink {
    void *context;
    tu104_raster_pixel_fn pixel;
};

struct tu104_raster_metrics tu104_raster_metrics_for_surface(
    unsigned surface_width, unsigned surface_height,
    unsigned output_width, unsigned output_height);
bool tu104_scale_frame(unsigned width, unsigned height,
                       struct tu104_box_frame *frame);
bool tu104_same_frame_geometry(const struct tu104_box_frame *left,
                               const struct tu104_box_frame *right);
bool tu104_rasterize_frame(const struct tu104_box_frame *frame,
                           unsigned width, unsigned height,
                           const struct tu104_raster_metrics *metrics,
                           const struct tu104_raster_sink *sink);

#if defined(__cplusplus)
}
#endif
