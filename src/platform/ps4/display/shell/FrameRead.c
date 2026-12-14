#include "FrameRead.h"
#include "../../transport/RasterWire.h"

#include <stdlib.h>
#include <string.h>

enum { MAXIMUM_TRANSFER = 65536, MAXIMUM_CALLBACKS_PER_FRAME = 1024 };

static int header_valid(const WinshippingPs4RasterHeader *header, uint64_t lastSequence) {
    if (header->magic != WINSHIPPING_PS4_RASTER_MAGIC || header->version != WINSHIPPING_PS4_RASTER_VERSION || header->headerBytes != sizeof(*header) || header->pixelFormat != WINSHIPPING_PS4_RASTER_FORMAT_RGBA8 || header->reserved != 0 || header->sequence == 0 || header->sequence <= lastSequence) return 0;
    if (header->totalBytes < sizeof(*header) || header->totalBytes > sizeof(*header) + WINSHIPPING_PS4_RASTER_MAX_PIXEL_BYTES) return 0;
    if (header->viewportWidth == 0 || header->viewportHeight == 0 || header->viewportWidth > WINSHIPPING_PS4_RASTER_MAX_DIMENSION || header->viewportHeight > WINSHIPPING_PS4_RASTER_MAX_DIMENSION || (uint64_t)header->viewportWidth * header->viewportHeight * 4 > WINSHIPPING_PS4_RASTER_MAX_PIXEL_BYTES) return 0;
    if (header->contentWidth == 0 || header->contentHeight == 0) return header->contentX == 0 && header->contentY == 0 && header->contentWidth == 0 && header->contentHeight == 0 && header->strideBytes == 0 && header->pixelBytes == 0 && header->totalBytes == sizeof(*header);
    if (header->contentX >= header->viewportWidth || header->contentY >= header->viewportHeight || header->contentWidth > header->viewportWidth - header->contentX || header->contentHeight > header->viewportHeight - header->contentY || header->strideBytes != (uint32_t)header->contentWidth * 4 || header->pixelBytes != (uint64_t)header->strideBytes * header->contentHeight || header->pixelBytes > WINSHIPPING_PS4_RASTER_MAX_PIXEL_BYTES) return 0;
    return header->totalBytes == sizeof(*header) + header->pixelBytes;
}

static int read_exact(ShellFrameReadSome readSome, void *context, uint8_t *bytes, size_t length, unsigned *callbacks) {
    size_t offset = 0;
    while (offset < length) {
        if (*callbacks >= MAXIMUM_CALLBACKS_PER_FRAME) return 0;
        size_t requested = length - offset;
        if (requested > MAXIMUM_TRANSFER) requested = MAXIMUM_TRANSFER;
        ++*callbacks;
        const int32_t count = readSome(context, bytes + offset, requested);
        if (count <= 0 || (size_t)count > requested) return 0;
        offset += (size_t)count;
    }
    return 1;
}

int shell_frame_read(ShellFrameReadSome readSome, void *context, uint64_t lastSequence, int retain, ShellOwnedFrame **output, uint64_t *sequence, int *empty) {
    if (output) *output = NULL;
    if (sequence) *sequence = lastSequence;
    if (empty) *empty = 0;
    if (!readSome || !output || !sequence) return SHELL_FRAME_READ_INVALID;
    unsigned callbacks = 0;
    WinshippingPs4RasterHeader header;
    if (!read_exact(readSome, context, (uint8_t *)&header, sizeof(header), &callbacks)) return SHELL_FRAME_READ_IO;
    if (!header_valid(&header, lastSequence)) return SHELL_FRAME_READ_INVALID;
    if (empty) *empty = header.pixelBytes == 0;
    if (!retain) {
        if (header.pixelBytes == 0) {
            *sequence = header.sequence;
            return SHELL_FRAME_READ_DROPPED;
        }
        uint8_t *discard = malloc(MAXIMUM_TRANSFER);
        if (!discard) return SHELL_FRAME_READ_MEMORY;
        size_t remaining = header.pixelBytes;
        while (remaining) {
            size_t chunk = remaining;
            if (chunk > MAXIMUM_TRANSFER) chunk = MAXIMUM_TRANSFER;
            if (!read_exact(readSome, context, discard, chunk, &callbacks)) {
                free(discard);
                return SHELL_FRAME_READ_IO;
            }
            remaining -= chunk;
        }
        free(discard);
        *sequence = header.sequence;
        return SHELL_FRAME_READ_DROPPED;
    }
    ShellOwnedFrame *frame = malloc(sizeof(*frame) + header.totalBytes);
    if (!frame) return SHELL_FRAME_READ_MEMORY;
    frame->length = header.totalBytes;
    memcpy(frame->bytes, &header, sizeof(header));
    if (!read_exact(readSome, context, frame->bytes + sizeof(header), header.pixelBytes, &callbacks)) {
        free(frame);
        return SHELL_FRAME_READ_IO;
    }
    if (winshipping_ps4_validate_raster_frame(frame->bytes, frame->length, lastSequence, NULL) != WINSHIPPING_PS4_RASTER_NONE) {
        free(frame);
        return SHELL_FRAME_READ_INVALID;
    }
    *output = frame;
    *sequence = header.sequence;
    return SHELL_FRAME_READ_OK;
}

void shell_frame_free(ShellOwnedFrame *frame) {
    free(frame);
}
