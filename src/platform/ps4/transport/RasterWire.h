#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#if !defined(__BYTE_ORDER__) || __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error PS4 raster transport requires little-endian hosts; add explicit byte encoding before using another architecture.
#endif

#define WINSHIPPING_PS4_RASTER_MAGIC UINT32_C(0x32525357)
#define WINSHIPPING_PS4_RASTER_VERSION 2u
#define WINSHIPPING_PS4_RASTER_FORMAT_RGBA8 1u
#define WINSHIPPING_PS4_RASTER_MAX_DIMENSION 8192u
#define WINSHIPPING_PS4_RASTER_MAX_PIXEL_BYTES UINT32_C(33554432)

typedef struct WinshippingPs4RasterHeader {
    uint64_t sequence;
    uint32_t magic;
    uint16_t version;
    uint16_t headerBytes;
    uint16_t viewportWidth;
    uint16_t viewportHeight;
    uint16_t contentX;
    uint16_t contentY;
    uint16_t contentWidth;
    uint16_t contentHeight;
    uint32_t pixelFormat;
    uint32_t strideBytes;
    uint32_t pixelBytes;
    uint32_t totalBytes;
    uint32_t reserved;
} WinshippingPs4RasterHeader;

typedef enum WinshippingPs4RasterError {
    WINSHIPPING_PS4_RASTER_NONE = 0,
    WINSHIPPING_PS4_RASTER_LENGTH = 1,
    WINSHIPPING_PS4_RASTER_FORMAT = 2,
    WINSHIPPING_PS4_RASTER_SEQUENCE = 3,
    WINSHIPPING_PS4_RASTER_VIEWPORT = 4,
    WINSHIPPING_PS4_RASTER_CONTENT = 5
} WinshippingPs4RasterError;

#ifdef __cplusplus
static_assert(sizeof(WinshippingPs4RasterHeader) == 48);
static_assert(offsetof(WinshippingPs4RasterHeader, pixelFormat) == 28);
#else
_Static_assert(sizeof(WinshippingPs4RasterHeader) == 48, "PS4 raster header layout changed");
_Static_assert(offsetof(WinshippingPs4RasterHeader, pixelFormat) == 28, "PS4 raster format offset changed");
#endif

static inline WinshippingPs4RasterError winshipping_ps4_validate_raster_frame(const void* bytes, size_t length, uint64_t last_sequence, WinshippingPs4RasterHeader* output) {
    if (!bytes || length < sizeof(WinshippingPs4RasterHeader) || length > sizeof(WinshippingPs4RasterHeader) + WINSHIPPING_PS4_RASTER_MAX_PIXEL_BYTES) return WINSHIPPING_PS4_RASTER_LENGTH;
    WinshippingPs4RasterHeader header;
    memcpy(&header, bytes, sizeof(header));
    if (header.magic != WINSHIPPING_PS4_RASTER_MAGIC || header.version != WINSHIPPING_PS4_RASTER_VERSION || header.headerBytes != sizeof(header) || header.pixelFormat != WINSHIPPING_PS4_RASTER_FORMAT_RGBA8 || header.reserved != 0 || header.totalBytes != length) return WINSHIPPING_PS4_RASTER_FORMAT;
    if (header.sequence == 0 || header.sequence <= last_sequence) return WINSHIPPING_PS4_RASTER_SEQUENCE;
    if (header.viewportWidth == 0 || header.viewportHeight == 0 || header.viewportWidth > WINSHIPPING_PS4_RASTER_MAX_DIMENSION || header.viewportHeight > WINSHIPPING_PS4_RASTER_MAX_DIMENSION || (uint64_t)header.viewportWidth * header.viewportHeight * 4 > WINSHIPPING_PS4_RASTER_MAX_PIXEL_BYTES) return WINSHIPPING_PS4_RASTER_VIEWPORT;
    if (header.contentWidth == 0 || header.contentHeight == 0) {
        if (header.contentX != 0 || header.contentY != 0 || header.contentWidth != 0 || header.contentHeight != 0 || header.strideBytes != 0 || header.pixelBytes != 0 || length != sizeof(header)) return WINSHIPPING_PS4_RASTER_CONTENT;
    } else {
        if (header.contentX >= header.viewportWidth || header.contentY >= header.viewportHeight || header.contentWidth > header.viewportWidth - header.contentX || header.contentHeight > header.viewportHeight - header.contentY || header.strideBytes != (uint32_t)header.contentWidth * 4 || header.pixelBytes != (uint64_t)header.strideBytes * header.contentHeight || header.pixelBytes > WINSHIPPING_PS4_RASTER_MAX_PIXEL_BYTES || length != sizeof(header) + header.pixelBytes) return WINSHIPPING_PS4_RASTER_CONTENT;
    }
    if (output) *output = header;
    return WINSHIPPING_PS4_RASTER_NONE;
}
