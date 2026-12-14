#include "platform/ps4/memory/NativeProcessMemory.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>

namespace Winshipping::Ps4 {
namespace {

constexpr std::size_t InlineReadLimit = 256;
constexpr std::size_t MaximumBatchRequests = 2048;
constexpr std::size_t MaximumBatchOutputBytes = 1024 * 1024;
constexpr std::size_t MaximumCoalescedBytes = 8192;
constexpr std::size_t MaximumMergeGapBytes = 4096;

bool validRead(std::uint64_t address, MutableBytes output) { return output.data() && output.size() <= 65536 && address >= 0x10000 && address <= std::numeric_limits<std::uintptr_t>::max() && output.size() <= std::numeric_limits<std::uintptr_t>::max() - static_cast<std::uintptr_t>(address); }

bool mappedForRead(QueryMemoryProtection query, std::int32_t cpuReadProtection, std::uint64_t address, MutableBytes output) {
    if (!query || !cpuReadProtection || !validRead(address, output)) return false;
    const auto begin = static_cast<std::uintptr_t>(address);
    const std::uintptr_t end = begin + output.size();
    std::uintptr_t cursor = begin;
    std::size_t regions{};
    while (cursor < end) {
        if (++regions > 4096) return false;
        void* mappedBegin{};
        void* mappedEnd{};
        std::int32_t protection{};
        if (query(reinterpret_cast<void*>(cursor), &mappedBegin, &mappedEnd, &protection) != 0) return false;
        const auto first = reinterpret_cast<std::uintptr_t>(mappedBegin);
        const auto last = reinterpret_cast<std::uintptr_t>(mappedEnd);
        if (first > cursor || last <= cursor || (protection & cpuReadProtection) != cpuReadProtection) return false;
        cursor = std::min(last, end);
    }
    return true;
}

}

NativeProcessMemory::NativeProcessMemory(QueryMemoryProtection query, std::int32_t cpuReadProtection, ProtectedRead protectedRead) : query_(query), cpuReadProtection_(cpuReadProtection), protectedRead_(protectedRead) {}

int NativeProcessMemory::read(std::uint64_t address, MutableBytes output) {
    if (output.empty()) return 0;
    if (!protectedRead_ || !mappedForRead(query_, cpuReadProtection_, address, output)) return -1;
    std::array<std::uint8_t, InlineReadLimit> inlineStaging;
    std::uint8_t* staging = inlineStaging.data();
    if (output.size() > inlineStaging.size()) {
        if (heapStaging_.size() < output.size()) heapStaging_.resize(output.size());
        staging = heapStaging_.data();
    }
    if (protectedRead_(address, staging, output.size()) != 0) return -1;
    std::memcpy(output.data(), staging, output.size());
    return 0;
}

int NativeProcessMemory::readBatch(MutableReadRequests reads) {
    // Stage bounded batches before publishing outputs; a failed merged read falls back to its original requests.
    if (reads.empty()) return 0;
    if (!reads.data()) return -1;
    if (reads.size() == 1u) return read(reads.data()[0].address, reads.data()[0].data);
    if (reads.size() > MaximumBatchRequests) return ProcessMemory::readBatch(reads);
    std::size_t totalBytes{};
    for (std::size_t index = 0; index < reads.size(); ++index) {
        const ReadRequest& request = reads.data()[index];
        if (request.data.empty()) continue;
        if (!validRead(request.address, request.data)) return -1;
        if (request.data.size() > MaximumBatchOutputBytes - totalBytes) return ProcessMemory::readBatch(reads);
        totalBytes += request.data.size();
    }
    if (!totalBytes) return 0;
    batchOrder_.clear();
    batchOrder_.reserve(reads.size());
    batchOffsets_.resize(reads.size());
    batchResults_.resize(totalBytes);
    std::size_t offset{};
    for (std::size_t index = 0; index < reads.size(); ++index) {
        const ReadRequest& request = reads.data()[index];
        if (request.data.empty()) continue;
        batchOffsets_[index] = offset;
        offset += request.data.size();
        batchOrder_.push_back(index);
    }
    const auto byAddress = [&](std::size_t left, std::size_t right) {
        if (reads.data()[left].address != reads.data()[right].address) return reads.data()[left].address < reads.data()[right].address;
        return left < right;
    };
    std::sort(batchOrder_.begin(), batchOrder_.end(), byAddress);
    for (std::size_t first = 0; first < batchOrder_.size();) {
        const ReadRequest& start = reads.data()[batchOrder_[first]];
        std::uint64_t groupBegin = start.address;
        std::uint64_t groupEnd = start.address + start.data.size();
        std::size_t last = first + 1;
        while (last < batchOrder_.size()) {
            const ReadRequest& next = reads.data()[batchOrder_[last]];
            const std::uint64_t nextEnd = next.address + next.data.size();
            const std::uint64_t mergedEnd = std::max(groupEnd, nextEnd);
            if (next.address > groupEnd && next.address - groupEnd > MaximumMergeGapBytes) break;
            if (mergedEnd - groupBegin > MaximumCoalescedBytes) break;
            groupEnd = mergedEnd;
            ++last;
        }
        const std::size_t groupBytes = static_cast<std::size_t>(groupEnd - groupBegin);
        batchGroup_.resize(groupBytes);
        if (protectedRead_ && mappedForRead(query_, cpuReadProtection_, groupBegin, MutableBytes{batchGroup_}) && protectedRead_(groupBegin, batchGroup_.data(), groupBytes) == 0) {
            for (std::size_t position = first; position < last; ++position) {
                const std::size_t index = batchOrder_[position];
                const ReadRequest& request = reads.data()[index];
                std::memcpy(batchResults_.data() + batchOffsets_[index], batchGroup_.data() + static_cast<std::size_t>(request.address - groupBegin), request.data.size());
            }
        } else {
            for (std::size_t position = first; position < last; ++position) {
                const std::size_t index = batchOrder_[position];
                const ReadRequest& request = reads.data()[index];
                MutableBytes staging{batchResults_.data() + batchOffsets_[index], request.data.size()};
                if (!protectedRead_ || !mappedForRead(query_, cpuReadProtection_, request.address, staging) || protectedRead_(request.address, staging.data(), staging.size()) != 0) return -1;
            }
        }
        first = last;
    }
    for (std::size_t index = 0; index < reads.size(); ++index) {
        const ReadRequest& request = reads.data()[index];
        if (request.data.empty()) continue;
        std::memcpy(request.data.data(), batchResults_.data() + batchOffsets_[index], request.data.size());
    }
    return 0;
}

int NativeProcessMemory::write(std::uint64_t address, ConstBytes input) {
    (void)address;
    (void)input;
    return -1;
}

}
