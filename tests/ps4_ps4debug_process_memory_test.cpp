#include "platform/ps4/memory/Ps4debugProcessMemory.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <limits>
#include <utility>
#include <vector>

namespace {

std::int32_t observedPid{};
std::uint64_t observedAddress{};
std::size_t observedLength{};
std::size_t readCount{};
bool failAfterPartialWrite{};
constexpr std::uint64_t batchBase = 0x200000;
enum class BatchMode { Healthy, GapUnreadable, GapAndSecondUnreadable, SecondGroupUnreadable };
BatchMode batchMode{BatchMode::Healthy};
std::vector<std::pair<std::uint64_t, std::size_t>> batchCalls;

std::int32_t readTarget(std::int32_t pid, std::uint64_t address, void* destination, std::size_t length) {
    observedPid = pid;
    observedAddress = address;
    observedLength = length;
    ++readCount;
    auto* bytes = static_cast<std::uint8_t*>(destination);
    const auto written = failAfterPartialWrite ? length / 2 : length;
    for (std::size_t index = 0; index < written; ++index) bytes[index] = static_cast<std::uint8_t>(index ^ 0x5a);
    return failAfterPartialWrite ? -1 : 0;
}

std::int32_t readBatchTarget(std::int32_t pid, std::uint64_t address, void* destination, std::size_t length) {
    assert(pid == 66 && address >= batchBase && address < batchBase + 2048 && length <= 2048);
    batchCalls.emplace_back(address, length);
    const bool intersectsGap = address < batchBase + 16 && address + length > batchBase + 8;
    const bool failGap = batchMode == BatchMode::GapUnreadable || batchMode == BatchMode::GapAndSecondUnreadable;
    const bool failSecond = (batchMode == BatchMode::GapAndSecondUnreadable && address >= batchBase + 16) || (batchMode == BatchMode::SecondGroupUnreadable && address >= batchBase + 1024);
    const bool shouldFail = (failGap && intersectsGap) || failSecond;
    auto* bytes = static_cast<std::uint8_t*>(destination);
    const auto written = shouldFail ? length / 2 : length;
    for (std::size_t index = 0; index < written; ++index) bytes[index] = static_cast<std::uint8_t>((address - batchBase + index) ^ 0xa5);
    return shouldFail ? -1 : 0;
}

std::int32_t readPageTarget(std::int32_t pid, std::uint64_t address, void* destination, std::size_t length) {
    assert(pid == 66 && address >= batchBase && address - batchBase <= 32768 && length <= 32768 - (address - batchBase));
    batchCalls.emplace_back(address, length);
    auto* bytes = static_cast<std::uint8_t*>(destination);
    for (std::size_t index = 0; index < length; ++index) bytes[index] = static_cast<std::uint8_t>((address - batchBase + index) ^ 0xa5);
    return 0;
}

void expectBatchBytes(const std::array<std::uint8_t, 8>& bytes, std::uint64_t address) {
    for (std::size_t index = 0; index < bytes.size(); ++index) assert(bytes[index] == static_cast<std::uint8_t>((address - batchBase + index) ^ 0xa5));
}

}

int main() {
    constexpr std::uint64_t address = 0x20c0000000;
    Winshipping::Ps4::Ps4debugProcessMemory memory{66, readTarget};
    std::array<std::uint8_t, 16> output{};
    assert(memory.pid() == 66);
    memory.beginReadStatistics();
    assert(memory.read(address, MutableBytes{output}) == 0);
    assert(observedPid == 66 && observedAddress == address && observedLength == output.size() && readCount == 1);
    for (std::size_t index = 0; index < output.size(); ++index) assert(output[index] == static_cast<std::uint8_t>(index ^ 0x5a));

    output.fill(0xa5);
    failAfterPartialWrite = true;
    assert(memory.read(address, MutableBytes{output}) == -1 && readCount == 2);
    for (const auto byte : output) assert(byte == 0xa5);
    failAfterPartialWrite = false;
    const auto initialStatistics = memory.endReadStatistics();
    assert(initialStatistics.calls == 2 && initialStatistics.requestedBytes == 32 && initialStatistics.failedCalls == 1);

    const auto previousReads = readCount;
    assert(memory.read(0, MutableBytes{output}) == -1);
    assert(memory.read(std::numeric_limits<std::uint64_t>::max() - 3, MutableBytes{output}) == -1);
    assert(memory.read(address, MutableBytes{static_cast<std::uint8_t*>(nullptr), output.size()}) == -1);
    std::vector<std::uint8_t> oversized(Winshipping::Ps4::Ps4debugProcessMemory::MaximumReadBytes + 1, 0xa5);
    assert(memory.read(address, MutableBytes{oversized}) == -1);
    assert(readCount == previousReads);

    std::vector<std::uint8_t> large(300, 0xa5);
    assert(memory.read(address, MutableBytes{large}) == 0 && observedLength == large.size());
    const auto stoppedStatistics = memory.endReadStatistics();
    assert(stoppedStatistics.calls == initialStatistics.calls && stoppedStatistics.requestedBytes == initialStatistics.requestedBytes && stoppedStatistics.failedCalls == initialStatistics.failedCalls);
    memory.beginReadStatistics();
    assert(memory.read(address, MutableBytes{large}) == 0);
    const auto restartedStatistics = memory.endReadStatistics();
    assert(restartedStatistics.calls == 1 && restartedStatistics.requestedBytes == large.size() && restartedStatistics.failedCalls == 0);
    for (std::size_t index = 0; index < large.size(); ++index) assert(large[index] == static_cast<std::uint8_t>(index ^ 0x5a));
    assert(memory.read(address, MutableBytes{static_cast<std::uint8_t*>(nullptr), 0}) == 0);
    assert(memory.write(address, ConstBytes{large}) == -1);

    Winshipping::Ps4::Ps4debugProcessMemory zeroPid{0, readTarget};
    Winshipping::Ps4::Ps4debugProcessMemory negativePid{-1, readTarget};
    Winshipping::Ps4::Ps4debugProcessMemory noReader{66, nullptr};
    const auto readsBeforeInvalid = readCount;
    assert(zeroPid.read(address, MutableBytes{output}) == -1);
    assert(negativePid.read(address, MutableBytes{output}) == -1);
    assert(noReader.read(address, MutableBytes{output}) == -1);
    assert(zeroPid.read(address, MutableBytes{static_cast<std::uint8_t*>(nullptr), 0}) == -1);
    assert(readCount == readsBeforeInvalid);

    Winshipping::Ps4::Ps4debugProcessMemory batched{66, readBatchTarget};
    std::array<std::uint8_t, 8> first{};
    std::array<std::uint8_t, 8> second{};
    std::array<std::uint8_t, 8> third{};
    std::array<ReadRequest, 3> nearReads{{{batchBase + 32, MutableBytes{third}}, {batchBase, MutableBytes{first}}, {batchBase + 16, MutableBytes{second}}}};
    assert(batched.readBatch(MutableReadRequests{nearReads}) == 0);
    assert(batchCalls.size() == 1 && batchCalls[0].first == batchBase && batchCalls[0].second == 40);
    expectBatchBytes(first, batchBase);
    expectBatchBytes(second, batchBase + 16);
    expectBatchBytes(third, batchBase + 32);

    Winshipping::Ps4::Ps4debugProcessMemory pageBatched{66, readPageTarget};
    std::array<ReadRequest, 2> withinPage{{{batchBase + 64, MutableBytes{first}}, {batchBase + 576, MutableBytes{second}}}};
    batchCalls.clear();
    assert(pageBatched.readBatch(MutableReadRequests{withinPage}) == 0);
    assert(batchCalls.size() == 1 && batchCalls[0].first == batchBase + 64 && batchCalls[0].second == 520);
    expectBatchBytes(first, batchBase + 64);
    expectBatchBytes(second, batchBase + 576);

    std::array<ReadRequest, 2> crossPage{{{batchBase + 16376, MutableBytes{first}}, {batchBase + 16392, MutableBytes{second}}}};
    batchCalls.clear();
    assert(pageBatched.readBatch(MutableReadRequests{crossPage}) == 0);
    assert(batchCalls.size() == 2 && batchCalls[0].second == 8 && batchCalls[1].second == 8);
    expectBatchBytes(first, batchBase + 16376);
    expectBatchBytes(second, batchBase + 16392);

    std::array<ReadRequest, 2> gapReads{{{batchBase, MutableBytes{first}}, {batchBase + 16, MutableBytes{second}}}};
    batchCalls.clear();
    batchMode = BatchMode::GapUnreadable;
    batched.beginReadStatistics();
    assert(batched.readBatch(MutableReadRequests{gapReads}) == 0);
    assert(batchCalls.size() == 3 && batchCalls[0].second == 24 && batchCalls[1].second == 8 && batchCalls[2].second == 8);
    const auto fallbackStatistics = batched.endReadStatistics();
    assert(fallbackStatistics.calls == 3 && fallbackStatistics.requestedBytes == 40 && fallbackStatistics.failedCalls == 1);
    expectBatchBytes(first, batchBase);
    expectBatchBytes(second, batchBase + 16);

    first.fill(0x5c);
    second.fill(0x5c);
    batchCalls.clear();
    batchMode = BatchMode::GapAndSecondUnreadable;
    assert(batched.readBatch(MutableReadRequests{gapReads}) == -1 && batchCalls.size() == 3);
    for (const auto byte : first) assert(byte == 0x5c);
    for (const auto byte : second) assert(byte == 0x5c);

    std::array<ReadRequest, 2> farReads{{{batchBase, MutableBytes{first}}, {batchBase + 1024, MutableBytes{second}}}};
    batchCalls.clear();
    batchMode = BatchMode::SecondGroupUnreadable;
    assert(batched.readBatch(MutableReadRequests{farReads}) == -1 && batchCalls.size() == 2);
    for (const auto byte : first) assert(byte == 0x5c);
    for (const auto byte : second) assert(byte == 0x5c);

    batchCalls.clear();
    std::array<ReadRequest, 1> invalidReads{{{0, MutableBytes{first}}}};
    assert(batched.readBatch(MutableReadRequests{invalidReads}) == -1 && batchCalls.empty());
    std::vector<ReadRequest> tooMany(Winshipping::Ps4::Ps4debugProcessMemory::MaximumBatchRequests + 1);
    assert(batched.readBatch(MutableReadRequests{tooMany}) == -1 && batchCalls.empty());
    std::vector<std::uint8_t> maximum(Winshipping::Ps4::Ps4debugProcessMemory::MaximumReadBytes, 0x5c);
    std::vector<ReadRequest> tooLarge(17, ReadRequest{batchBase, MutableBytes{maximum}});
    assert(batched.readBatch(MutableReadRequests{tooLarge}) == -1 && batchCalls.empty());
    assert(zeroPid.readBatch(MutableReadRequests{nearReads}) == -1 && batchCalls.empty());
    std::cout << "PS4 ps4debug process memory tests passed\n";
}
