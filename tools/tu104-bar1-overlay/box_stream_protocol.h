#pragma once

#include <stdint.h>

#define TU104_BOX_STREAM_MAGIC UINT32_C(0x31425854)
#define TU104_BOX_STREAM_VERSION UINT16_C(12)
// A set high bit in width marks a line: x/y are the first endpoint, the low
// 13 width bits and height are the second endpoint. Bit 14 requests a 1px
// foreground over a 3px black outline; bit 13 requests a single-pixel line.
// The fixed-size frame stays pipe-atomic.
#define TU104_BOX_STREAM_LINE_FLAG UINT16_C(0x8000)
#define TU104_BOX_STREAM_LINE_OUTLINE_FLAG UINT16_C(0x4000)
#define TU104_BOX_STREAM_LINE_THIN_FLAG UINT16_C(0x2000)
#define TU104_BOX_STREAM_LINE_X_MASK UINT16_C(0x1fff)
// Non-line records store a 0..100 health percentage in the low seven color
// bits and use bit seven to enable its bar. The renderer restores the metadata
// byte before drawing the box outline.
// A zero width is an icon record: x/y are its top-left position, height is
// its displayed width, and the low five color bits contain a TU104_ICON_* ID.
// The displayed height follows the source mask aspect ratio. Icon tint uses
// the remaining color bits, with the low five blue bits cleared on drawing.
// The icon is clipped to the scanout edge. No other zero-width record is valid.
#define TU104_BOX_STREAM_ICON_ID_MASK UINT32_C(0x1f)
#define TU104_BOX_STREAM_HEALTH_MASK UINT32_C(0x7f)
#define TU104_BOX_STREAM_HEALTH_FLAG UINT32_C(0x80)
#define TU104_BOX_STREAM_METADATA_MASK UINT32_C(0xff)
#define TU104_BOX_STREAM_MAX_BOXES 256
#define TU104_BOX_STREAM_ATOMIC_LIMIT 4096
#define TU104_HAT_POINTS 17
#define TU104_MAX_HATS 12

// Projected tip followed by the 16 rim vertices. Signed coordinates allow a
// partially off-screen hat to be clipped by the renderer.
struct tu104_hat {
    int16_t xy[TU104_HAT_POINTS][2];
    // Zero preserves the legacy 25%-coverage white hat fill. A nonzero value
    // requests a solid A2R10G10B10 fan, used by host-rendered silhouettes.
    uint32_t color;
};

struct tu104_box {
    uint16_t x;
    uint16_t y;
    uint16_t width;
    uint16_t height;
    uint32_t color;
};

struct tu104_box_frame {
    uint32_t magic;
    uint16_t version;
    uint16_t count;
    uint16_t reference_width;
    uint16_t reference_height;
    uint64_t sequence;
    struct tu104_box boxes[TU104_BOX_STREAM_MAX_BOXES];
    uint16_t hat_count;
    struct tu104_hat hats[TU104_MAX_HATS];
};

#if defined(__cplusplus)
static_assert(sizeof(tu104_box) == 12);
static_assert(sizeof(tu104_hat) == 72);
static_assert(sizeof(tu104_box_frame) == 3968);
static_assert(sizeof(tu104_box_frame) <= TU104_BOX_STREAM_ATOMIC_LIMIT);
#else
_Static_assert(sizeof(struct tu104_box) == 12, "box protocol ABI");
_Static_assert(sizeof(struct tu104_hat) == 72, "hat protocol ABI");
_Static_assert(sizeof(struct tu104_box_frame) == 3968, "frame protocol ABI");
_Static_assert(sizeof(struct tu104_box_frame) <= TU104_BOX_STREAM_ATOMIC_LIMIT,
               "box stream frame must remain an atomic pipe write");
#endif
