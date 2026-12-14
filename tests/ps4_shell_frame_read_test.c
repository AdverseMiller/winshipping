#include "platform/ps4/display/shell/FrameRead.h"
#include "platform/ps4/transport/RasterWire.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct FakeStream {
    const uint8_t *bytes;
    size_t length;
    size_t cursor;
    size_t maximumChunk;
    int overrun;
} FakeStream;

static int32_t fake_read(void *context, void *bytes, size_t length) {
    FakeStream *stream = context;
    if (stream->overrun) return (int32_t)length + 1;
    if (stream->cursor == stream->length) return 0;
    size_t count = stream->length - stream->cursor;
    if (count > length) count = length;
    if (count > stream->maximumChunk) count = stream->maximumChunk;
    memcpy(bytes, stream->bytes + stream->cursor, count);
    stream->cursor += count;
    return (int32_t)count;
}

static WinshippingPs4RasterHeader valid_header(uint64_t sequence) {
    WinshippingPs4RasterHeader header = {0};
    header.sequence = sequence;
    header.magic = WINSHIPPING_PS4_RASTER_MAGIC;
    header.version = WINSHIPPING_PS4_RASTER_VERSION;
    header.headerBytes = sizeof(header);
    header.viewportWidth = 2;
    header.viewportHeight = 2;
    header.contentWidth = 2;
    header.contentHeight = 2;
    header.pixelFormat = WINSHIPPING_PS4_RASTER_FORMAT_RGBA8;
    header.strideBytes = 8;
    header.pixelBytes = 16;
    header.totalBytes = sizeof(header) + 16;
    return header;
}

static void encode_frame(uint8_t *bytes, uint64_t sequence) {
    WinshippingPs4RasterHeader header = valid_header(sequence);
    memcpy(bytes, &header, sizeof(header));
    for (size_t index = sizeof(header); index < sizeof(header) + 16; ++index) bytes[index] = (uint8_t)index;
}

static void test_chunked_read_and_ownership(void) {
    uint8_t bytes[2 * 64];
    encode_frame(bytes, 1);
    encode_frame(bytes + 64, 2);
    FakeStream stream = {bytes, sizeof(bytes), 0, 3, 0};
    ShellOwnedFrame *first = NULL;
    uint64_t sequence = 0;
    assert(shell_frame_read(fake_read, &stream, sequence, 1, &first, &sequence, NULL) == SHELL_FRAME_READ_OK);
    assert(first && first->length == 64 && sequence == 1 && stream.cursor == 64);
    assert(memcmp(first->bytes, bytes, 64) == 0);
    ShellOwnedFrame *second = NULL;
    assert(shell_frame_read(fake_read, &stream, sequence, 1, &second, &sequence, NULL) == SHELL_FRAME_READ_OK);
    assert(second && second != first && second->length == 64 && sequence == 2 && stream.cursor == sizeof(bytes));
    assert(memcmp(first->bytes, bytes, 64) == 0);
    assert(memcmp(second->bytes, bytes + 64, 64) == 0);
    shell_frame_free(first);
    shell_frame_free(second);
}

static void test_backpressure_drains_without_retaining(void) {
    uint8_t bytes[2 * 64];
    encode_frame(bytes, 1);
    encode_frame(bytes + 64, 2);
    FakeStream stream = {bytes, sizeof(bytes), 0, 7, 0};
    ShellOwnedFrame *frame = NULL;
    uint64_t sequence = 0;
    assert(shell_frame_read(fake_read, &stream, sequence, 0, &frame, &sequence, NULL) == SHELL_FRAME_READ_DROPPED);
    assert(frame == NULL && sequence == 1 && stream.cursor == 64);
    assert(shell_frame_read(fake_read, &stream, sequence, 1, &frame, &sequence, NULL) == SHELL_FRAME_READ_OK);
    assert(frame && sequence == 2 && stream.cursor == sizeof(bytes));
    shell_frame_free(frame);
}

static void test_invalid_and_replayed_headers(void) {
    uint8_t bytes[64];
    encode_frame(bytes, 4);
    FakeStream stream = {bytes, sizeof(bytes), 0, 64, 0};
    ShellOwnedFrame *frame = NULL;
    uint64_t sequence = 4;
    assert(shell_frame_read(fake_read, &stream, sequence, 1, &frame, &sequence, NULL) == SHELL_FRAME_READ_INVALID);
    assert(frame == NULL && sequence == 4 && stream.cursor == sizeof(WinshippingPs4RasterHeader));
    WinshippingPs4RasterHeader header = valid_header(5);
    header.totalBytes = UINT32_MAX;
    memcpy(bytes, &header, sizeof(header));
    stream.cursor = 0;
    assert(shell_frame_read(fake_read, &stream, sequence, 1, &frame, &sequence, NULL) == SHELL_FRAME_READ_INVALID);
    assert(frame == NULL && stream.cursor == sizeof(header));
    header = valid_header(5);
    header.strideBytes = 7;
    memcpy(bytes, &header, sizeof(header));
    stream.cursor = 0;
    assert(shell_frame_read(fake_read, &stream, sequence, 0, &frame, &sequence, NULL) == SHELL_FRAME_READ_INVALID);
    assert(frame == NULL && stream.cursor == sizeof(header));
}

static void test_incomplete_and_bad_read(void) {
    uint8_t bytes[64];
    encode_frame(bytes, 1);
    FakeStream stream = {bytes, sizeof(bytes) - 1, 0, 5, 0};
    ShellOwnedFrame *frame = NULL;
    uint64_t sequence = 0;
    assert(shell_frame_read(fake_read, &stream, sequence, 1, &frame, &sequence, NULL) == SHELL_FRAME_READ_IO);
    assert(frame == NULL && sequence == 0);
    stream.length = sizeof(bytes);
    stream.cursor = 0;
    stream.overrun = 1;
    assert(shell_frame_read(fake_read, &stream, sequence, 1, &frame, &sequence, NULL) == SHELL_FRAME_READ_IO);
    assert(frame == NULL && sequence == 0);
}

static void test_aggregate_callback_budget(void) {
    uint8_t bytes[sizeof(WinshippingPs4RasterHeader) + 1024] = {0};
    WinshippingPs4RasterHeader header = valid_header(1);
    header.viewportWidth = 32;
    header.viewportHeight = 8;
    header.contentWidth = 32;
    header.contentHeight = 8;
    header.strideBytes = 128;
    header.pixelBytes = 1024;
    header.totalBytes = sizeof(bytes);
    memcpy(bytes, &header, sizeof(header));
    FakeStream stream = {bytes, sizeof(bytes), 0, 1, 0};
    ShellOwnedFrame *frame = NULL;
    uint64_t sequence = 0;
    assert(shell_frame_read(fake_read, &stream, sequence, 1, &frame, &sequence, NULL) == SHELL_FRAME_READ_IO);
    assert(frame == NULL && sequence == 0 && stream.cursor == 1024);
    stream.cursor = 0;
    assert(shell_frame_read(fake_read, &stream, sequence, 0, &frame, &sequence, NULL) == SHELL_FRAME_READ_IO);
    assert(frame == NULL && sequence == 0 && stream.cursor == 1024);
}

static void test_large_dropped_frame_uses_bounded_callbacks(void) {
    const size_t length = sizeof(WinshippingPs4RasterHeader) + 1280u * 1024u * 4u;
    uint8_t *bytes = calloc(length, 1);
    assert(bytes);
    WinshippingPs4RasterHeader header = valid_header(1);
    header.viewportWidth = 1280;
    header.viewportHeight = 1024;
    header.contentWidth = 1280;
    header.contentHeight = 1024;
    header.strideBytes = 1280u * 4u;
    header.pixelBytes = 1280u * 1024u * 4u;
    header.totalBytes = length;
    memcpy(bytes, &header, sizeof(header));
    FakeStream stream = {bytes, length, 0, 65536, 0};
    ShellOwnedFrame *frame = NULL;
    uint64_t sequence = 0;
    assert(shell_frame_read(fake_read, &stream, sequence, 0, &frame, &sequence, NULL) == SHELL_FRAME_READ_DROPPED);
    assert(frame == NULL && sequence == 1 && stream.cursor == length);
    free(bytes);
}

static void test_empty_frame_reports_clear(void) {
    WinshippingPs4RasterHeader header = valid_header(3);
    header.contentWidth = 0;
    header.contentHeight = 0;
    header.strideBytes = 0;
    header.pixelBytes = 0;
    header.totalBytes = sizeof(header);
    FakeStream stream = {(const uint8_t *)&header, sizeof(header), 0, 2, 0};
    ShellOwnedFrame *frame = NULL;
    uint64_t sequence = 0;
    int empty = 0;
    assert(shell_frame_read(fake_read, &stream, sequence, 0, &frame, &sequence, &empty) == SHELL_FRAME_READ_DROPPED);
    assert(frame == NULL && sequence == 3 && empty == 1 && stream.cursor == sizeof(header));
}

int main(void) {
    test_chunked_read_and_ownership();
    test_backpressure_drains_without_retaining();
    test_invalid_and_replayed_headers();
    test_incomplete_and_bad_read();
    test_aggregate_callback_budget();
    test_large_dropped_frame_uses_bounded_callbacks();
    test_empty_frame_reports_clear();
    puts("ps4 shell frame read: ok");
    return 0;
}
