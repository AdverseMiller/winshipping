#include "frame_raster.h"
#include "weapon_icon_masks.h"

#include <limits.h>
#include <math.h>
#include <string.h>

_Static_assert(TU104_ICON_COUNT <= TU104_BOX_STREAM_ICON_ID_MASK + 1,
               "icon ID must fit in the frame color metadata");

static unsigned icon_id(const struct tu104_box *record) {
    return record->color & TU104_BOX_STREAM_ICON_ID_MASK;
}

static unsigned scaled_metric(unsigned value, unsigned surface, unsigned output) {
    if (!surface || !output)
        return value;
    const uint64_t numerator = (uint64_t)value * surface;
    const unsigned result = (unsigned)((numerator + output - 1) / output);
    return result ? result : 1;
}

struct tu104_raster_metrics tu104_raster_metrics_for_surface(
    unsigned surface_width, unsigned surface_height,
    unsigned output_width, unsigned output_height) {
    if (!output_width)
        output_width = surface_width;
    if (!output_height)
        output_height = surface_height;
    const bool native = surface_width == output_width && surface_height == output_height;
    return (struct tu104_raster_metrics) {
        .box_thickness = scaled_metric(2, surface_width, output_width),
        .plain_line_radius = native ? 1U : 0U,
        // Preserve a visible black edge on scaled retained surfaces.
        .outlined_line_radius = 1,
        .health_width = scaled_metric(6, surface_width, output_width),
        .health_gap = scaled_metric(3, surface_width, output_width),
        .health_border = 1,
        .hat_inset = 2,
        .hat_row_stride = 4,
    };
}

static unsigned scale_floor(unsigned value, unsigned source, unsigned destination) {
    return (unsigned)((uint64_t)value * destination / source);
}

static unsigned scale_ceil(unsigned value, unsigned source, unsigned destination) {
    return (unsigned)(((uint64_t)value * destination + source - 1) / source);
}

bool tu104_scale_frame(unsigned width, unsigned height, struct tu104_box_frame *frame) {
    if (!frame)
        return false;
    const unsigned source_width = frame->reference_width;
    const unsigned source_height = frame->reference_height;
    if (!source_width || !source_height || source_width > 16384 || source_height > 16384 ||
        !width || !height || width > 16384 || height > 16384 ||
        frame->count > TU104_BOX_STREAM_MAX_BOXES || frame->hat_count > TU104_MAX_HATS)
        return false;

    for (uint16_t index = 0; index < frame->hat_count; ++index) {
        struct tu104_hat *hat = &frame->hats[index];
        for (unsigned point = 0; point < TU104_HAT_POINTS; ++point) {
            const int64_t x = (int64_t)hat->xy[point][0] * width / (int64_t)source_width;
            const int64_t y = (int64_t)hat->xy[point][1] * height / (int64_t)source_height;
            if (x < INT16_MIN || x > INT16_MAX || y < INT16_MIN || y > INT16_MAX)
                return false;
            hat->xy[point][0] = (int16_t)x;
            hat->xy[point][1] = (int16_t)y;
        }
    }

    for (uint16_t index = 0; index < frame->count; ++index) {
        struct tu104_box *box = &frame->boxes[index];
        if (box->width == 0) {
            if (box->height == 0 || box->height > source_width ||
                icon_id(box) == TU104_ICON_NONE || icon_id(box) >= TU104_ICON_COUNT ||
                box->x >= source_width || box->y >= source_height)
                return false;
            unsigned x = scale_floor(box->x, source_width, width);
            unsigned y = scale_floor(box->y, source_height, height);
            unsigned icon_width = scale_ceil(box->height, source_width, width);
            box->x = (uint16_t)(x < width ? x : width - 1);
            box->y = (uint16_t)(y < height ? y : height - 1);
            box->height = (uint16_t)(icon_width < width ? icon_width : width);
            continue;
        }
        if (box->width & TU104_BOX_STREAM_LINE_FLAG) {
            const unsigned source_x1 = box->width & TU104_BOX_STREAM_LINE_X_MASK;
            if (box->x >= source_width || source_x1 >= source_width ||
                box->y >= source_height || box->height >= source_height)
                return false;
            unsigned x0 = scale_floor(box->x, source_width, width);
            unsigned y0 = scale_floor(box->y, source_height, height);
            unsigned x1 = scale_floor(source_x1, source_width, width);
            unsigned y1 = scale_floor(box->height, source_height, height);
            if (x0 >= width) x0 = width - 1;
            if (x1 >= width) x1 = width - 1;
            if (y0 >= height) y0 = height - 1;
            if (y1 >= height) y1 = height - 1;
            if (x1 > TU104_BOX_STREAM_LINE_X_MASK)
                return false;
            box->x = (uint16_t)x0;
            box->y = (uint16_t)y0;
            box->width = (uint16_t)(x1 | TU104_BOX_STREAM_LINE_FLAG |
                                    (box->width & (TU104_BOX_STREAM_LINE_OUTLINE_FLAG |
                                                   TU104_BOX_STREAM_LINE_THIN_FLAG)));
            box->height = (uint16_t)y1;
            continue;
        }

        if (!box->width || !box->height || box->x > source_width ||
            box->width > source_width - box->x || box->y > source_height ||
            box->height > source_height - box->y)
            return false;
        const unsigned source_right = box->x + box->width;
        const unsigned source_bottom = box->y + box->height;
        unsigned left = scale_floor(box->x, source_width, width);
        unsigned top = scale_floor(box->y, source_height, height);
        unsigned right = scale_ceil(source_right, source_width, width);
        unsigned bottom = scale_ceil(source_bottom, source_height, height);
        if (left >= width) left = width - 1;
        if (top >= height) top = height - 1;
        if (right > width) right = width;
        if (bottom > height) bottom = height;
        if (right <= left) right = left + 1;
        if (bottom <= top) bottom = top + 1;
        box->x = (uint16_t)left;
        box->y = (uint16_t)top;
        box->width = (uint16_t)(right - left);
        box->height = (uint16_t)(bottom - top);
    }
    frame->reference_width = (uint16_t)width;
    frame->reference_height = (uint16_t)height;
    return true;
}

bool tu104_same_frame_geometry(const struct tu104_box_frame *left,
                               const struct tu104_box_frame *right) {
    return left && right && left->count == right->count &&
           left->hat_count == right->hat_count &&
           memcmp(left->hats, right->hats,
                  (size_t)left->hat_count * sizeof(left->hats[0])) == 0 &&
           memcmp(left->boxes, right->boxes,
                  (size_t)left->count * sizeof(left->boxes[0])) == 0;
}

static bool emit(const struct tu104_raster_sink *sink, unsigned x, unsigned y,
                 uint32_t color, uint8_t priority) {
    return sink->pixel(sink->context, x, y, color, priority);
}

static bool valid_box(const struct tu104_box *box, unsigned width, unsigned height) {
    if (box->width == 0)
        return box->height > 0 && box->height <= width &&
               icon_id(box) > TU104_ICON_NONE && icon_id(box) < TU104_ICON_COUNT &&
               box->x < width && box->y < height;
    if (box->width & TU104_BOX_STREAM_LINE_FLAG) {
        const unsigned x1 = box->width & TU104_BOX_STREAM_LINE_X_MASK;
        return box->x < width && x1 < width && box->y < height && box->height < height;
    }
    return box->width && box->height && box->x <= width && box->width <= width - box->x &&
           box->y <= height && box->height <= height - box->y;
}

static bool raster_line_cap(int center_x, int center_y, unsigned width, unsigned height,
                            unsigned radius, uint32_t color, uint8_t priority,
                            const struct tu104_raster_sink *sink) {
    for (int offset_y = -(int)radius; offset_y <= (int)radius; ++offset_y) {
        for (int offset_x = -(int)radius; offset_x <= (int)radius; ++offset_x) {
            int x = center_x + offset_x;
            int y = center_y + offset_y;
            if (x < 0) x = 0;
            if (y < 0) y = 0;
            if ((unsigned)x >= width) x = (int)width - 1;
            if ((unsigned)y >= height) y = (int)height - 1;
            if (!emit(sink, (unsigned)x, (unsigned)y, color, priority))
                return false;
        }
    }
    return true;
}

static bool raster_line(const struct tu104_box *box, unsigned width, unsigned height,
                        unsigned radius, uint32_t color, uint8_t priority,
                        const struct tu104_raster_sink *sink) {
    int x0 = box->x;
    int y0 = box->y;
    const int x1 = box->width & TU104_BOX_STREAM_LINE_X_MASK;
    const int y1 = box->height;
    const int dx = x0 > x1 ? x0 - x1 : x1 - x0;
    const int sx = x0 < x1 ? 1 : -1;
    const int dy = -(y0 > y1 ? y0 - y1 : y1 - y0);
    const int sy = y0 < y1 ? 1 : -1;
    int error = dx + dy;
    const bool horizontal = dx >= -dy;
    const int start_x = x0;
    const int start_y = y0;
    if (radius && !raster_line_cap(start_x, start_y, width, height, radius, color, priority, sink))
        return false;
    for (;;) {
        for (int edge = -(int)radius; edge <= (int)radius; ++edge) {
            int x = x0 + (horizontal ? 0 : edge);
            int y = y0 + (horizontal ? edge : 0);
            if (x < 0) x = 0;
            if (y < 0) y = 0;
            if ((unsigned)x >= width) x = (int)width - 1;
            if ((unsigned)y >= height) y = (int)height - 1;
            if (!emit(sink, (unsigned)x, (unsigned)y, color, priority))
                return false;
        }
        if (x0 == x1 && y0 == y1) {
            if (radius &&
                !raster_line_cap(x1, y1, width, height, radius, color, priority, sink))
                return false;
            return true;
        }
        const int twice = 2 * error;
        if (twice >= dy) { error += dy; x0 += sx; }
        if (twice <= dx) { error += dx; y0 += sy; }
    }
}

static bool raster_box(const struct tu104_box *box,
                       const struct tu104_raster_metrics *metrics,
                       const struct tu104_raster_sink *sink) {
    const unsigned top = box->height < metrics->box_thickness
                             ? box->height : metrics->box_thickness;
    const unsigned bottom_space = box->height - top;
    const unsigned bottom = bottom_space < metrics->box_thickness
                                ? bottom_space : metrics->box_thickness;
    const unsigned middle = box->height - top - bottom;
    const unsigned left = box->width < metrics->box_thickness
                              ? box->width : metrics->box_thickness;
    const unsigned right_space = box->width - left;
    const unsigned right = right_space < metrics->box_thickness
                               ? right_space : metrics->box_thickness;
    const unsigned x0 = box->x;
    const unsigned x1 = box->x + box->width;
    const unsigned y0 = box->y;
    const unsigned y1 = box->y + box->height;
    const uint32_t color = (box->color & ~TU104_BOX_STREAM_METADATA_MASK) |
                           TU104_BOX_STREAM_METADATA_MASK;
    for (unsigned y = y0; y < y0 + top; ++y)
        for (unsigned x = x0; x < x1; ++x)
            if (!emit(sink, x, y, color, 1)) return false;
    for (unsigned y = y1 - bottom; y < y1; ++y)
        for (unsigned x = x0; x < x1; ++x)
            if (!emit(sink, x, y, color, 1)) return false;
    for (unsigned y = y0 + top; y < y0 + top + middle; ++y) {
        for (unsigned x = x0; x < x0 + left; ++x)
            if (!emit(sink, x, y, color, 1)) return false;
        for (unsigned x = x1 - right; x < x1; ++x)
            if (!emit(sink, x, y, color, 1)) return false;
    }
    return true;
}

static uint32_t health_color(unsigned health) {
    if (health > 50) return UINT32_C(0xC00FFC00);
    if (health > 25) return UINT32_C(0xFFFFFC00);
    return UINT32_C(0xFFF00000);
}

static bool raster_health(const struct tu104_box *box, unsigned width,
                          const struct tu104_raster_metrics *metrics,
                          const struct tu104_raster_sink *sink) {
    if (!box->width || (box->width & TU104_BOX_STREAM_LINE_FLAG) ||
        !(box->color & TU104_BOX_STREAM_HEALTH_FLAG))
        return true;
    const int right = (int)box->x - (int)metrics->health_gap;
    const int left = right - (int)metrics->health_width;
    const int first_x = left < 0 ? 0 : left;
    const int last_x = right > (int)width ? (int)width : right;
    if (last_x <= first_x)
        return true;
    const unsigned health = box->color & TU104_BOX_STREAM_HEALTH_MASK;
    const unsigned border = metrics->health_border;
    const unsigned inner_height = box->height > 2 * border
                                      ? box->height - 2 * border : 0;
    const unsigned filled = (inner_height * (health > 100 ? 100 : health) + 99) / 100;
    const unsigned fill_start = box->y + box->height - border - filled;
    const uint32_t fill = health_color(health);
    for (unsigned y = box->y; y < box->y + box->height; ++y) {
        for (int x = first_x; x < last_x; ++x) {
            const bool interior = x >= left + (int)border && x < right - (int)border &&
                                  y >= box->y + border &&
                                  y < box->y + box->height - border;
            if (!emit(sink, (unsigned)x, y,
                      interior && y >= fill_start ? fill : UINT32_C(0xC0000000), 1))
                return false;
        }
    }
    return true;
}

static bool raster_icon(const struct tu104_box *record, unsigned width, unsigned height,
                        const struct tu104_raster_sink *sink) {
    const unsigned id = icon_id(record);
    const struct tu104_icon_mask *icon = &tu104_icon_masks[id];
    if (!(record->color >> 30))
        return true;
    const unsigned displayed_width = record->height;
    const unsigned rounded_height =
        (displayed_width * icon->height + icon->width / 2) / icon->width;
    const unsigned displayed_height = rounded_height ? rounded_height : 1;
    const uint32_t tint = record->color & ~TU104_BOX_STREAM_ICON_ID_MASK;
    for (unsigned row = 0; row < displayed_height && record->y + row < height; ++row) {
        const unsigned source_y0 = row * icon->height / displayed_height;
        const unsigned source_y1 = ((row + 1) * icon->height +
                                    displayed_height - 1) / displayed_height;
        for (unsigned column = 0;
             column < displayed_width && record->x + column < width; ++column) {
            const unsigned source_x0 = column * icon->width / displayed_width;
            const unsigned source_x1 = ((column + 1) * icon->width +
                                        displayed_width - 1) / displayed_width;
            const uint64_t span = ((UINT64_C(1) << source_x1) - 1) ^
                                  ((UINT64_C(1) << source_x0) - 1);
            bool painted = false;
            bool dark = true;
            for (unsigned source_y = source_y0; source_y < source_y1; ++source_y) {
                const uint64_t covered = icon->rows[source_y] & span;
                painted |= covered != 0;
                if (id == TU104_ICON_SPIKE && displayed_width >= 8)
                    dark &= (covered & ~tu104_spike_dark_rows[source_y]) == 0;
            }
            dark &= id == TU104_ICON_SPIKE && displayed_width >= 8;
            const uint32_t color = dark ? UINT32_C(0xC0000000) : tint;
            if (painted && !emit(sink, record->x + column, record->y + row, color, 2))
                return false;
        }
    }
    return true;
}

static void hat_span(const int16_t from[2], const int16_t to[2], double y,
                     double *left, double *right) {
    if (!((from[1] <= y && to[1] > y) || (to[1] <= y && from[1] > y)))
        return;
    const double x = from[0] + (y - from[1]) * (to[0] - from[0]) /
                     (to[1] - from[1]);
    if (x < *left) *left = x;
    if (x > *right) *right = x;
}

static bool raster_hat(const struct tu104_hat *hat, unsigned width, unsigned height,
                       const struct tu104_raster_metrics *metrics,
                       const struct tu104_raster_sink *sink) {
    int left = hat->xy[0][0], right = left;
    int top = hat->xy[0][1], bottom = top;
    for (unsigned index = 1; index < TU104_HAT_POINTS; ++index) {
        if (hat->xy[index][0] < left) left = hat->xy[index][0];
        if (hat->xy[index][0] > right) right = hat->xy[index][0];
        if (hat->xy[index][1] < top) top = hat->xy[index][1];
        if (hat->xy[index][1] > bottom) bottom = hat->xy[index][1];
    }
    if (left < 0) left = 0;
    if (right >= (int)width) right = (int)width - 1;
    if (top < 0) top = 0;
    if (bottom >= (int)height) bottom = (int)height - 1;
    if (right <= left || bottom <= top)
        return true;
    const bool solid = hat->color != 0;
    const size_t rows = solid ? (size_t)(bottom - top + 1)
                              : ((size_t)(bottom - top) + metrics->hat_row_stride) /
                                    metrics->hat_row_stride;
    const size_t capacity = (size_t)(right - left + 1) * rows;
    if (capacity > (solid ? 131072U : 32768U))
        return true;
    for (int y = top; y <= bottom; ++y) {
        if (!solid && ((unsigned)y % metrics->hat_row_stride) != 0)
            continue;
        double span_left = 32768.0, span_right = -32768.0;
        for (unsigned index = 1; index < TU104_HAT_POINTS; ++index) {
            const unsigned next = index + 1 == TU104_HAT_POINTS ? 1 : index + 1;
            hat_span(hat->xy[0], hat->xy[index], y + 0.5, &span_left, &span_right);
            hat_span(hat->xy[index], hat->xy[next], y + 0.5, &span_left, &span_right);
        }
        const int inset = solid ? 0 : (int)metrics->hat_inset;
        int first = (int)ceil(span_left) + inset;
        int last = (int)floor(span_right) - inset;
        if (first < 0) first = 0;
        if (last >= (int)width) last = (int)width - 1;
        for (int x = first; x <= last; ++x)
            if (!emit(sink, (unsigned)x, (unsigned)y,
                      solid ? hat->color : UINT32_C(0xFFFFFFFF), 0))
                return false;
    }
    return true;
}

bool tu104_rasterize_frame(const struct tu104_box_frame *frame,
                           unsigned width, unsigned height,
                           const struct tu104_raster_metrics *metrics,
                           const struct tu104_raster_sink *sink) {
    if (!frame || !metrics || !sink || !sink->pixel || !width || !height ||
        frame->reference_width != width || frame->reference_height != height ||
        frame->count > TU104_BOX_STREAM_MAX_BOXES || frame->hat_count > TU104_MAX_HATS ||
        !metrics->box_thickness || !metrics->health_width ||
        !metrics->health_border || !metrics->hat_row_stride)
        return false;
    for (uint16_t index = 0; index < frame->count; ++index)
        if (!valid_box(&frame->boxes[index], width, height))
            return false;
    for (uint16_t index = 0; index < frame->hat_count; ++index)
        if (!raster_hat(&frame->hats[index], width, height, metrics, sink))
            return false;
    for (uint16_t index = 0; index < frame->count; ++index)
        if (!raster_health(&frame->boxes[index], width, metrics, sink))
            return false;
    for (uint16_t index = 0; index < frame->count; ++index) {
        const struct tu104_box *box = &frame->boxes[index];
        if (!box->width) {
            if (!raster_icon(box, width, height, sink))
                return false;
        } else if (box->width & TU104_BOX_STREAM_LINE_FLAG) {
            const bool outlined = (box->width & TU104_BOX_STREAM_LINE_OUTLINE_FLAG) != 0;
            const bool thin = (box->width & TU104_BOX_STREAM_LINE_THIN_FLAG) != 0;
            const uint32_t color = outlined ? UINT32_C(0xC0000000) : box->color;
            const unsigned radius = thin ? 0U
                                         : (outlined ? metrics->outlined_line_radius
                                                     : metrics->plain_line_radius);
            if (!raster_line(box, width, height, radius, color, 1, sink))
                return false;
        } else if (!raster_box(box, metrics, sink)) {
            return false;
        }
    }
    for (uint16_t index = 0; index < frame->count; ++index) {
        const struct tu104_box *box = &frame->boxes[index];
        if ((box->width & (TU104_BOX_STREAM_LINE_FLAG |
                           TU104_BOX_STREAM_LINE_OUTLINE_FLAG)) ==
            (TU104_BOX_STREAM_LINE_FLAG | TU104_BOX_STREAM_LINE_OUTLINE_FLAG)) {
            if (!raster_line(box, width, height, 0, box->color, 2, sink))
                return false;
        }
    }
    return true;
}
