#include "platform/ps4/memory/NativeProcessMemory.hpp"
#include "platform/ps4/Offsets.hpp"

#include <array>
#include <cassert>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <new>
#include <utility>
#include <vector>

std::size_t allocations{};

void* operator new(std::size_t size) {
    ++allocations;
    if (void* memory = std::malloc(size)) return memory;
    throw std::bad_alloc();
}

void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete(void* memory, std::size_t) noexcept { std::free(memory); }

namespace {

struct MemoryRegion {
    std::uintptr_t begin{};
    std::uintptr_t end{};
    std::int32_t protection{};
};

std::vector<MemoryRegion> regions;
std::size_t queryCount{};
bool badBoundary{};
bool protectedReadFails{};
std::size_t protectedReadCount{};

std::int32_t protectedRead(std::uint64_t address, void* destination, std::size_t length) {
    ++protectedReadCount;
    if (protectedReadFails) { static_cast<std::uint8_t*>(destination)[0] = 0x42; return -1; }
    std::memcpy(destination, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(address)), length);
    return 0;
}

std::int32_t queryProtection(void* address, void** mappedBegin, void** mappedEnd, std::int32_t* protection) {
    ++queryCount;
    const auto point = reinterpret_cast<std::uintptr_t>(address);
    for (const MemoryRegion& region : regions) {
        if (point < region.begin || point >= region.end) continue;
        *mappedBegin = reinterpret_cast<void*>(badBoundary ? point + 1 : region.begin);
        *mappedEnd = reinterpret_cast<void*>(region.end);
        *protection = region.protection;
        return 0;
    }
    return -1;
}

}

int main() {
    std::array<std::uint8_t, 24> source{};
    for (std::size_t index = 0; index < source.size(); ++index) source[index] = static_cast<std::uint8_t>(index + 1);
    const auto address = reinterpret_cast<std::uintptr_t>(source.data());
    regions = {{address, address + 8, 1}, {address + 8, address + 16, 1}, {address + 16, address + 24, 0}};
    Winshipping::Ps4::NativeProcessMemory memory{queryProtection, 1, protectedRead};
    std::array<std::uint8_t, 16> result{};
    const auto beforeSmallRead = allocations;
    assert(memory.read(address, MutableBytes{result}) == 0 && queryCount == 2 && protectedReadCount == 1);
    assert(allocations == beforeSmallRead);
    for (std::size_t index = 0; index < result.size(); ++index) assert(result[index] == source[index]);
    std::array<std::uint8_t, 24> denied{};
    denied.fill(0xAA);
    assert(memory.read(address, MutableBytes{denied}) == -1);
    for (std::uint8_t byte : denied) assert(byte == 0xAA);
    protectedReadFails = true;
    result.fill(0xAA);
    assert(memory.read(address, MutableBytes{result}) == -1 && protectedReadCount == 2);
    for (std::uint8_t byte : result) assert(byte == 0xAA);
    protectedReadFails = false;
    regions[1].begin = address + 9;
    queryCount = 0;
    assert(memory.read(address, MutableBytes{result}) == -1 && queryCount == 2);
    regions[1].begin = address + 8;
    badBoundary = true;
    assert(memory.read(address, MutableBytes{result}) == -1);
    badBoundary = false;
    queryCount = 0;
    assert(memory.read(std::numeric_limits<std::uint64_t>::max() - 3, MutableBytes{result}) == -1 && queryCount == 0);
    assert(memory.read(0, MutableBytes{result}) == -1 && queryCount == 0);
    assert(memory.read(address, MutableBytes{static_cast<std::uint8_t*>(nullptr), 8}) == -1 && queryCount == 0);
    assert(memory.write(address, ConstBytes{source}) == -1);
    Winshipping::Ps4::NativeProcessMemory noQuery{nullptr, 1, protectedRead};
    assert(noQuery.read(address, MutableBytes{result}) == -1);
    Winshipping::Ps4::NativeProcessMemory noFlag{queryProtection, 0, protectedRead};
    assert(noFlag.read(address, MutableBytes{result}) == -1);
    Winshipping::Ps4::NativeProcessMemory noSafeReader{queryProtection, 1, nullptr};
    assert(noSafeReader.read(address, MutableBytes{result}) == -1);
    std::array<std::uint8_t, 1024> largeSource{};
    for (std::size_t index = 0; index < largeSource.size(); ++index) largeSource[index] = static_cast<std::uint8_t>(index);
    const auto largeAddress = reinterpret_cast<std::uintptr_t>(largeSource.data());
    regions = {{largeAddress, largeAddress + largeSource.size(), 1}};
    std::array<std::uint8_t, 1024> largeResult{};
    queryCount = 0;
    const auto beforeFirstLargeRead = allocations;
    assert(memory.read(largeAddress, MutableBytes{largeResult}) == 0);
    assert(allocations == beforeFirstLargeRead + 1 && queryCount == 1 && largeResult == largeSource);
    const auto afterFirstLargeRead = allocations;
    assert(memory.read(largeAddress, MutableBytes{largeResult.data(), 512}) == 0);
    assert(memory.read(largeAddress, MutableBytes{largeResult}) == 0);
    assert(allocations == afterFirstLargeRead && queryCount == 3 && largeResult == largeSource);
    regions[0].protection = 0;
    largeResult.fill(0xAA);
    const auto protectedReadsBeforeDenial = protectedReadCount;
    assert(memory.read(largeAddress, MutableBytes{largeResult}) == -1);
    assert(allocations == afterFirstLargeRead && queryCount == 4 && protectedReadCount == protectedReadsBeforeDenial);
    for (std::uint8_t byte : largeResult) assert(byte == 0xAA);
    regions[0].protection = 1;
    protectedReadFails = true;
    largeResult.fill(0xAA);
    assert(memory.read(largeAddress, MutableBytes{largeResult}) == -1);
    assert(allocations == afterFirstLargeRead && queryCount == 5);
    for (std::uint8_t byte : largeResult) assert(byte == 0xAA);
    protectedReadFails = false;
    std::vector<std::uint8_t> oversized(65537);
    assert(memory.read(address, MutableBytes{oversized}) == -1);

    std::array<std::uint8_t, 4096> playerState{};
    const std::uint64_t expectedPawn = 0x1234567890ABCDEFu;
    const std::uint8_t expectedTeam = 42u;
    const std::uint8_t expectedBotFlags = Offsets::PlayerStateBotMask;
    std::memcpy(playerState.data() + Offsets::PlayerStatePawnPrivate, &expectedPawn, sizeof(expectedPawn));
    playerState[Offsets::PlayerStateTeamIndex] = expectedTeam;
    playerState[Offsets::PlayerStateBotFlags] = expectedBotFlags;
    const auto playerAddress = reinterpret_cast<std::uintptr_t>(playerState.data());
    regions = {{playerAddress, playerAddress + playerState.size(), 1}};
    std::uint64_t pawn{};
    std::uint8_t team{};
    std::uint8_t botFlags{};
    std::array<ReadRequest, 3> playerReads{{{playerAddress + Offsets::PlayerStatePawnPrivate, MutableBytes{reinterpret_cast<std::uint8_t*>(&pawn), sizeof(pawn)}}, {playerAddress + Offsets::PlayerStateTeamIndex, MutableBytes{&team, sizeof(team)}}, {playerAddress + Offsets::PlayerStateBotFlags, MutableBytes{&botFlags, sizeof(botFlags)}}}};
    queryCount = 0;
    protectedReadCount = 0;
    assert(memory.readBatch(MutableReadRequests{playerReads}) == 0 && pawn == expectedPawn && team == expectedTeam && botFlags == expectedBotFlags);
    assert(queryCount == 1 && protectedReadCount == 1);
    const auto afterWarmBatch = allocations;
    pawn = 0;
    team = 0;
    botFlags = 0;
    std::swap(playerReads[0], playerReads[1]);
    queryCount = 0;
    protectedReadCount = 0;
    assert(memory.readBatch(MutableReadRequests{playerReads}) == 0 && pawn == expectedPawn && team == expectedTeam && botFlags == expectedBotFlags);
    assert(queryCount == 1 && protectedReadCount == 1 && allocations == afterWarmBatch);

    regions = {{playerAddress, playerAddress + 0x800u, 1}, {playerAddress + 0x900u, playerAddress + playerState.size(), 1}};
    queryCount = 0;
    protectedReadCount = 0;
    pawn = 0;
    team = 0;
    assert(memory.readBatch(MutableReadRequests{playerReads}) == 0 && pawn == expectedPawn && team == expectedTeam);
    assert(protectedReadCount == 3);

    regions[1].protection = 0;
    pawn = 0xAAAAAAAAAAAAAAAAu;
    team = 0xAAu;
    protectedReadCount = 0;
    assert(memory.readBatch(MutableReadRequests{playerReads}) == -1);
    assert(pawn == 0xAAAAAAAAAAAAAAAAu && team == 0xAAu && protectedReadCount == 2);
    std::array<ReadRequest, 2> invalidReads{{playerReads[0], {playerAddress + Offsets::PlayerStatePawnPrivate, MutableBytes{static_cast<std::uint8_t*>(nullptr), sizeof(pawn)}}}};
    protectedReadCount = 0;
    assert(memory.readBatch(MutableReadRequests{invalidReads}) == -1 && protectedReadCount == 0 && pawn == 0xAAAAAAAAAAAAAAAAu);
    std::vector<ReadRequest> tooManyReads(2049);
    tooManyReads[0] = playerReads[1];
    protectedReadCount = 0;
    assert(memory.readBatch(MutableReadRequests{tooManyReads}) == 0 && protectedReadCount == 1 && pawn == expectedPawn);
    std::vector<std::uint8_t> batchSource(65536u, 0x5Au);
    std::vector<std::uint8_t> batchOutputs(17u * batchSource.size());
    const auto batchAddress = reinterpret_cast<std::uintptr_t>(batchSource.data());
    regions = {{batchAddress, batchAddress + batchSource.size(), 1}};
    std::vector<ReadRequest> largeBatch;
    largeBatch.reserve(17u);
    for (std::size_t index = 0; index < 17u; ++index) largeBatch.push_back({batchAddress, MutableBytes{batchOutputs.data() + index * batchSource.size(), batchSource.size()}});
    protectedReadCount = 0;
    assert(memory.readBatch(MutableReadRequests{largeBatch}) == 0 && protectedReadCount == 17u);
    for (std::uint8_t byte : batchOutputs) assert(byte == 0x5Au);
    std::cout << "PS4 native memory tests passed\n";
}
