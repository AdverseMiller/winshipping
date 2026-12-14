#include "platform/ps4/display/ingame/NativeGnmSubmitTrace.hpp"
#include "platform/ps4/display/ingame/NativeFirstSurfaceTrace.hpp"

#include <array>
#include <atomic>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <thread>

namespace {

using namespace Winshipping::Ps4::Ingame;

struct ReadFixture {
    std::array<std::uint32_t, 96> command{};
    std::array<void*, 2> pointers{};
    std::array<std::uint32_t, 2> sizes{{256u, 384u}};
    std::uint32_t reads{};
    bool rejectFullRead{};

    ReadFixture() {
        for (std::size_t index = 32u; index < command.size(); ++index) command[index] = 0xA0000000u + static_cast<std::uint32_t>(index);
        command[32] = 0xC03E1000u;
        command[33] = 0x68750781u;
        command[34] = 0x120000u;
        command[35] = 0x12u;
        command[36] = 0x9AC34211u;
        command[37] = 0x28u;
        command[38] = 0u;
        pointers = {{reinterpret_cast<void*>(0x100000u), command.data()}};
    }

    static bool read(void* context, const void* source, void* destination, std::size_t bytes) {
        auto& fixture = *static_cast<ReadFixture*>(context);
        const std::uintptr_t first = reinterpret_cast<std::uintptr_t>(source);
        const auto inside = [&](const void* base, std::size_t length) {
            const std::uintptr_t begin = reinterpret_cast<std::uintptr_t>(base);
            return first >= begin && bytes <= length && first - begin <= length - bytes;
        };
        if (fixture.rejectFullRead && bytes == NativeGnmTerminalTailWords * sizeof(std::uint32_t) && inside(fixture.command.data(), sizeof(fixture.command))) return false;
        if (inside(fixture.pointers.data(), sizeof(fixture.pointers)) || inside(fixture.sizes.data(), sizeof(fixture.sizes)) || inside(fixture.command.data(), sizeof(fixture.command))) {
            std::memcpy(destination, source, bytes);
            ++fixture.reads;
            return true;
        }
        return false;
    }

    GnmSubmitReadOps ops() { return {this, read, nullptr}; }
    GnmSubmitCall call() { return {2u, pointers.data(), sizes.data(), nullptr, nullptr, 3u, 1u, 2u, 0}; }
};

void tailCapture() {
    ReadFixture fixture{};
    NativeGnmSubmitTraceTail before{};
    assert(captureNativeGnmSubmitTraceTail(fixture.call(), fixture.ops(), before, true));
    assert(before.readable && before.bufferAddress == reinterpret_cast<std::uintptr_t>(fixture.command.data()));
    assert(before.tailAddress == reinterpret_cast<std::uintptr_t>(fixture.command.data() + 32));
    assert(before.byteCount == 384u && before.header == 0xC03E1000u && before.marker == 0x68750781u);
    assert((before.terminalWords == std::array<std::uint32_t, 5>{{0x120000u, 0x12u, 0x9AC34211u, 0x28u, 0u}}));
    assert(before.fullReadable && before.fullWords.front() == before.header && before.fullWords[1] == before.marker && before.fullWords.back() == fixture.command.back());
    fixture.command[33] = 0x68750780u;
    NativeGnmSubmitTraceTail after{};
    assert(captureNativeGnmSubmitTraceTail(fixture.call(), fixture.ops(), after, true));
    assert(after.fullReadable && after.marker == 0x68750780u && before.marker == 0x68750781u && after.fullWords[1] == after.marker && before.fullWords[1] == before.marker);
    assert(fixture.reads == 6u);
    NativeGnmSubmitTraceTail compact{};
    assert((captureNativeGnmSubmitTraceTail(fixture.call(), fixture.ops(), compact) && compact.readable && !compact.fullReadable && compact.fullWords == std::array<std::uint32_t, NativeGnmTerminalTailWords>{}));
    assert(fixture.reads == 9u);
}

void fullReadFallsBack() {
    ReadFixture fixture{};
    fixture.rejectFullRead = true;
    NativeGnmSubmitTraceTail tail{};
    assert(captureNativeGnmSubmitTraceTail(fixture.call(), fixture.ops(), tail, true));
    assert(tail.readable && !tail.fullReadable && tail.header == 0xC03E1000u && tail.marker == 0x68750781u);
    assert(fixture.reads == 3u);
}

void rejectsUnsafeReads() {
    ReadFixture fixture{};
    NativeGnmSubmitTraceTail tail{};
    GnmSubmitCall call = fixture.call();
    call.count = MaximumIntegratedBuffers + 1u;
    assert(!captureNativeGnmSubmitTraceTail(call, fixture.ops(), tail) && fixture.reads == 0u);
    call = fixture.call();
    call.direct = reinterpret_cast<void**>((1ull << 48) - 2u);
    assert(!captureNativeGnmSubmitTraceTail(call, fixture.ops(), tail) && fixture.reads == 0u);
    call = fixture.call();
    fixture.sizes[1] = 128u;
    assert(!captureNativeGnmSubmitTraceTail(call, fixture.ops(), tail) && !tail.readable);
    fixture.sizes[1] = 384u;
    fixture.pointers[1] = reinterpret_cast<void*>(0x300000u);
    assert(!captureNativeGnmSubmitTraceTail(call, fixture.ops(), tail) && !tail.readable);
}

void boundedConcurrentTrace() {
    NativeGnmSubmitTrace trace{};
    std::atomic<std::uint32_t> accepted{};
    std::array<std::thread, NativeGnmSubmitTraceCapacity * 2u> workers{};
    for (auto& worker : workers) {
        worker = std::thread([&]() {
            std::uint32_t sequence{};
            NativeGnmSubmitTraceSlot* slot = trace.begin(sequence);
            if (!slot) { assert(sequence == 0u); return; }
            NativeGnmSubmitTraceRecord record{};
            record.sequence = sequence;
            record.originalResult = 37;
            record.path = GnmSubmitAdapterPath::Rewritten;
            record.dispatchStage = NativeGnmDispatchStage::AdapterCalled;
            record.adapter.stage = GnmSubmitAdapterStage::Rewritten;
            record.holdsTicket = true;
            slot->publish(record);
            accepted.fetch_add(1u, std::memory_order_relaxed);
        });
    }
    for (auto& worker : workers) worker.join();
    assert(accepted.load(std::memory_order_relaxed) == NativeGnmSubmitTraceCapacity);
    std::array<bool, NativeGnmSubmitTraceCapacity + 1u> seen{};
    std::uint32_t drained{};
    trace.drain([&](const NativeGnmSubmitTraceRecord& record) {
        assert(record.sequence > 0u && record.sequence <= NativeGnmSubmitTraceCapacity && !seen[record.sequence]);
        assert(record.originalResult == 37 && record.path == GnmSubmitAdapterPath::Rewritten && record.dispatchStage == NativeGnmDispatchStage::AdapterCalled && record.adapter.stage == GnmSubmitAdapterStage::Rewritten && record.holdsTicket);
        seen[record.sequence] = true;
        ++drained;
    });
    trace.drain([&](const NativeGnmSubmitTraceRecord&) { assert(false); });
    assert(drained == NativeGnmSubmitTraceCapacity);
    for (std::size_t index = 0; index < NativeGnmSubmitTraceCapacity; ++index) {
        NativeGnmSubmitTraceRecord record{};
        assert(trace.snapshot(index, record) && seen[record.sequence]);
    }
}

void firstSurfaceCapture() {
    NativeFirstSurfaceTrace trace{};
    NativeFirstSurfaceSample sample{};
    RegisteredSurface surface{};
    surface.address = 0x20c0000000u;
    surface.allocationBytes = 0x1000000u;
    surface.width = 1920u;
    surface.height = 1080u;
    surface.pixelPitch = 1920u;
    surface.pixelFormat = 0x88000000u;
    surface.tilingMode = 1u;
    surface.gpuMode = GpuMode::Neo;
    WinshippingPs4RasterHeader header{};
    header.sequence = 1u;
    header.magic = WINSHIPPING_PS4_RASTER_MAGIC;
    header.version = WINSHIPPING_PS4_RASTER_VERSION;
    header.headerBytes = sizeof(header);
    header.viewportWidth = 1920u;
    header.viewportHeight = 1080u;
    header.contentX = 4u;
    header.contentY = 8u;
    header.contentWidth = 1u;
    header.contentHeight = 1u;
    header.pixelFormat = WINSHIPPING_PS4_RASTER_FORMAT_RGBA8;
    header.strideBytes = 4u;
    header.pixelBytes = 4u;
    header.totalBytes = sizeof(header) + 4u;
    std::array<std::uint8_t, sizeof(header) + 4u> raster{};
    std::memcpy(raster.data(), &header, sizeof(header));
    assert(!trace.snapshot(sample) && trace.phase.load() == 0u);
    assert(trace.capture(surface, raster.data(), raster.size()) && trace.phase.load() == 2u);
    assert(trace.snapshot(sample) && sample.surface.address == surface.address && sample.surface.width == 1920u && sample.surface.tilingMode == 1u && sample.surface.gpuMode == GpuMode::Neo);
    assert(sample.rasterBytes == raster.size() && sample.rasterError == WINSHIPPING_PS4_RASTER_NONE && sample.viewportWidth == 1920u && sample.viewportHeight == 1080u && sample.contentWidth == 1u && sample.contentHeight == 1u);
    surface.width = 1280u;
    assert(!trace.capture(surface, raster.data(), raster.size()) && trace.snapshot(sample) && sample.surface.width == 1920u);
}

}

int main() {
    tailCapture();
    fullReadFallsBack();
    rejectsUnsafeReads();
    boundedConcurrentTrace();
    firstSurfaceCapture();
}
