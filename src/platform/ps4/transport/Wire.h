#pragma once

#include <stddef.h>
#include <stdint.h>

#if !defined(__BYTE_ORDER__) || __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error PS4 frame transport requires little-endian hosts; add explicit byte encoding before using another architecture.
#endif

#define WINSHIPPING_PS4_FRAME_MAGIC UINT32_C(0x31465357)
#define WINSHIPPING_PS4_FRAME_VERSION 1u
#define WINSHIPPING_PS4_FRAME_MAXIMUM_VIEWPORT_DIMENSION 8192u
#define WINSHIPPING_PS4_FRAME_MAXIMUM_BOXES 256u

typedef struct WinshippingPs4FrameHeader {
    uint64_t sequence;
    uint32_t magic;
    uint16_t version;
    uint16_t frameBytes;
    uint16_t viewportWidth;
    uint16_t viewportHeight;
    uint16_t boxCount;
    uint16_t reserved;
} WinshippingPs4FrameHeader;

typedef struct WinshippingPs4BoxCoordinates {
    uint16_t x;
    uint16_t y;
    uint16_t width;
    uint16_t height;
} WinshippingPs4BoxCoordinates;

typedef struct WinshippingPs4Frame {
    WinshippingPs4FrameHeader header;
    WinshippingPs4BoxCoordinates boxes[WINSHIPPING_PS4_FRAME_MAXIMUM_BOXES];
} WinshippingPs4Frame;

typedef enum WinshippingPs4FrameError {
    WINSHIPPING_PS4_FRAME_NONE = 0,
    WINSHIPPING_PS4_FRAME_LENGTH = 1,
    WINSHIPPING_PS4_FRAME_FORMAT = 2,
    WINSHIPPING_PS4_FRAME_SEQUENCE = 3,
    WINSHIPPING_PS4_FRAME_VIEWPORT = 4,
    WINSHIPPING_PS4_FRAME_COUNT = 5,
    WINSHIPPING_PS4_FRAME_BOX = 6,
    WINSHIPPING_PS4_FRAME_PADDING = 7
} WinshippingPs4FrameError;

static inline WinshippingPs4FrameError winshipping_ps4_validate_frame(const WinshippingPs4Frame* frame, uint64_t last_sequence) {
    if (!frame) return WINSHIPPING_PS4_FRAME_LENGTH;
    const WinshippingPs4FrameHeader* header = &frame->header;
    if (header->magic != WINSHIPPING_PS4_FRAME_MAGIC || header->version != WINSHIPPING_PS4_FRAME_VERSION || header->frameBytes != sizeof(*frame) || header->reserved != 0) return WINSHIPPING_PS4_FRAME_FORMAT;
    if (header->sequence == 0 || header->sequence <= last_sequence) return WINSHIPPING_PS4_FRAME_SEQUENCE;
    if (header->viewportWidth == 0 || header->viewportHeight == 0 || header->viewportWidth > WINSHIPPING_PS4_FRAME_MAXIMUM_VIEWPORT_DIMENSION || header->viewportHeight > WINSHIPPING_PS4_FRAME_MAXIMUM_VIEWPORT_DIMENSION) return WINSHIPPING_PS4_FRAME_VIEWPORT;
    if (header->boxCount > WINSHIPPING_PS4_FRAME_MAXIMUM_BOXES) return WINSHIPPING_PS4_FRAME_COUNT;
    for (size_t index = 0; index < header->boxCount; ++index) {
        const WinshippingPs4BoxCoordinates* box = &frame->boxes[index];
        if (box->width == 0 || box->height == 0 || box->x >= header->viewportWidth || box->y >= header->viewportHeight || box->width > header->viewportWidth - box->x || box->height > header->viewportHeight - box->y) return WINSHIPPING_PS4_FRAME_BOX;
    }
    for (size_t index = header->boxCount; index < WINSHIPPING_PS4_FRAME_MAXIMUM_BOXES; ++index) {
        const WinshippingPs4BoxCoordinates* box = &frame->boxes[index];
        if (box->x != 0 || box->y != 0 || box->width != 0 || box->height != 0) return WINSHIPPING_PS4_FRAME_PADDING;
    }
    return WINSHIPPING_PS4_FRAME_NONE;
}

#ifdef __cplusplus
static_assert(sizeof(WinshippingPs4FrameHeader) == 24);
static_assert(sizeof(WinshippingPs4BoxCoordinates) == 8);
static_assert(offsetof(WinshippingPs4Frame, boxes) == 24);
static_assert(sizeof(WinshippingPs4Frame) == 2072);
#else
_Static_assert(sizeof(WinshippingPs4FrameHeader) == 24, "PS4 frame header layout changed");
_Static_assert(sizeof(WinshippingPs4BoxCoordinates) == 8, "PS4 box coordinate layout changed");
_Static_assert(offsetof(WinshippingPs4Frame, boxes) == 24, "PS4 frame box offset changed");
_Static_assert(sizeof(WinshippingPs4Frame) == 2072, "PS4 frame layout changed");
#endif
