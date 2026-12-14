#include "platform/ps4/memory/Ps4debugProcessMemory.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>

namespace Winshipping::Ps4 {

namespace {

constexpr std::uint64_t PageBytes = 16384;
constexpr std::uint64_t MaximumMergeGapBytes = 512;

bool validRead(std::uint64_t address, MutableBytes output) {
    return output.data() && output.size() <= Ps4debugProcessMemory::MaximumReadBytes && address >= 0x10000 && address <= std::numeric_limits<std::uint64_t>::max() - output.size();
}

}

Ps4debugProcessMemory::Ps4debugProcessMemory(std::int32_t pid, PidReadMemory read) : pid_(pid), read_(read) {}

std::int32_t Ps4debugProcessMemory::performRead(std::uint64_t address, void* destination, std::size_t length) {
    const bool measured = statisticsActive_.load(std::memory_order_relaxed);
    const std::int32_t result = read_(pid_, address, destination, length);
    if (measured) {
        statisticsCalls_.fetch_add(1, std::memory_order_relaxed);
        statisticsBytes_.fetch_add(length, std::memory_order_relaxed);
        if (result != 0) statisticsFailures_.fetch_add(1, std::memory_order_relaxed);
    }
    return result;
}

int Ps4debugProcessMemory::read(std::uint64_t address, MutableBytes output) {
    if (pid_ <= 0 || !read_) return -1;
    if (output.empty()) return 0;
    if (!output.data() || output.size() > MaximumReadBytes || address < 0x10000 || address > std::numeric_limits<std::uint64_t>::max() - output.size()) return -1;
    std::array<std::uint8_t, 256> inlineStaging;
    if (output.size() <= inlineStaging.size()) {
        if (performRead(address, inlineStaging.data(), output.size()) != 0) return -1;
        std::memcpy(output.data(), inlineStaging.data(), output.size());
        return 0;
    }
    std::lock_guard<std::mutex> lock(readMutex_);
    readStaging_.resize(output.size());
    if (performRead(address, readStaging_.data(), output.size()) != 0) return -1;
    std::memcpy(output.data(), readStaging_.data(), output.size());
    return 0;
}

int Ps4debugProcessMemory::readBatch(MutableReadRequests reads) {
    if (pid_ <= 0 || !read_ || reads.size() > MaximumBatchRequests || (reads.size() && !reads.data())) return -1;
    if (reads.empty()) return 0;
    if (reads.size() == 1) return read(reads.data()[0].address, reads.data()[0].data);
    std::size_t totalBytes = 0;
    for (std::size_t index = 0; index < reads.size(); ++index) {
        const ReadRequest& request = reads.data()[index];
        if (request.data.empty()) continue;
        if (!validRead(request.address, request.data) || request.data.size() > MaximumBatchBytes - totalBytes) return -1;
        totalBytes += request.data.size();
    }
    if (!totalBytes) return 0;
    std::lock_guard<std::mutex> lock(batchMutex_);
    batchOrder_.clear();
    batchOrder_.reserve(reads.size());
    batchOffsets_.resize(reads.size());
    batchResults_.resize(totalBytes);
    std::size_t cursor = 0;
    for (std::size_t index = 0; index < reads.size(); ++index) {
        const ReadRequest& request = reads.data()[index];
        if (request.data.empty()) continue;
        batchOffsets_[index] = cursor;
        cursor += request.data.size();
        batchOrder_.push_back(index);
    }
    std::sort(batchOrder_.begin(), batchOrder_.end(), [&](std::size_t left, std::size_t right) {
        if (reads.data()[left].address != reads.data()[right].address) return reads.data()[left].address < reads.data()[right].address;
        return left < right;
    });
    for (std::size_t first = 0; first < batchOrder_.size();) {
        const ReadRequest& start = reads.data()[batchOrder_[first]];
        const std::uint64_t groupBegin = start.address;
        std::uint64_t groupEnd = start.address + start.data.size();
        std::size_t last = first + 1;
        while (last < batchOrder_.size()) {
            const ReadRequest& next = reads.data()[batchOrder_[last]];
            const std::uint64_t nextEnd = next.address + next.data.size();
            const std::uint64_t mergedEnd = std::max(groupEnd, nextEnd);
            const bool hasGap = next.address > groupEnd;
            if (hasGap && (next.address - groupEnd > MaximumMergeGapBytes || groupBegin / PageBytes != (nextEnd - 1) / PageBytes)) break;
            if (mergedEnd - groupBegin > MaximumReadBytes) break;
            groupEnd = mergedEnd;
            ++last;
        }
        if (last == first + 1) {
            const std::size_t index = batchOrder_[first];
            const ReadRequest& request = reads.data()[index];
            if (performRead(request.address, batchResults_.data() + batchOffsets_[index], request.data.size()) != 0) return -1;
        } else {
            const std::size_t groupBytes = static_cast<std::size_t>(groupEnd - groupBegin);
            batchGroup_.resize(groupBytes);
            if (performRead(groupBegin, batchGroup_.data(), groupBytes) == 0) {
                for (std::size_t position = first; position < last; ++position) {
                    const std::size_t index = batchOrder_[position];
                    const ReadRequest& request = reads.data()[index];
                    std::memcpy(batchResults_.data() + batchOffsets_[index], batchGroup_.data() + request.address - groupBegin, request.data.size());
                }
            } else {
                for (std::size_t position = first; position < last; ++position) {
                    const std::size_t index = batchOrder_[position];
                    const ReadRequest& request = reads.data()[index];
                    if (performRead(request.address, batchResults_.data() + batchOffsets_[index], request.data.size()) != 0) return -1;
                }
            }
        }
        first = last;
    }
    for (std::size_t index = 0; index < reads.size(); ++index) {
        const ReadRequest& request = reads.data()[index];
        if (!request.data.empty()) std::memcpy(request.data.data(), batchResults_.data() + batchOffsets_[index], request.data.size());
    }
    return 0;
}

int Ps4debugProcessMemory::write(std::uint64_t address, ConstBytes input) {
    (void)address;
    (void)input;
    return -1;
}

std::int32_t Ps4debugProcessMemory::pid() const {
    return pid_;
}

void Ps4debugProcessMemory::beginReadStatistics() {
    statisticsActive_.store(false, std::memory_order_relaxed);
    statisticsCalls_.store(0, std::memory_order_relaxed);
    statisticsBytes_.store(0, std::memory_order_relaxed);
    statisticsFailures_.store(0, std::memory_order_relaxed);
    statisticsActive_.store(true, std::memory_order_relaxed);
}

Ps4debugReadStatistics Ps4debugProcessMemory::endReadStatistics() {
    statisticsActive_.store(false, std::memory_order_relaxed);
    return Ps4debugReadStatistics{statisticsCalls_.load(std::memory_order_relaxed), statisticsBytes_.load(std::memory_order_relaxed), statisticsFailures_.load(std::memory_order_relaxed)};
}

}
