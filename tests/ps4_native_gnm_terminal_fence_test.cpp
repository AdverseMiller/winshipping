#include "platform/ps4/display/ingame/NativeGnmTerminalFence.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <sys/types.h>

using namespace Winshipping::Ps4::Ingame;

namespace {

constexpr std::uint32_t Token = 0x12345678u;

struct Fixture {
    alignas(GnmMemoryPageBytes) std::array<std::uint32_t, GnmMemoryPageBytes / sizeof(std::uint32_t)> page{};
    std::uint64_t offset{0x200000u};
    std::uint32_t initial{7u};
    std::int32_t protection{static_cast<std::int32_t>(GnmCpuGpuReadWrite)};
    std::size_t queries{};
    std::size_t denyQuery{};
    std::size_t reads{};
    std::size_t failRead{};
    std::array<std::uint32_t, 2> scripted{};
    bool useScript{};
    bool mapped{};
    bool allocationTypeWasOnion{};
    bool released{};
};

Fixture* current{};

std::int32_t allocateDirect(void* context, std::size_t bytes, std::size_t alignment, GnmDirectMemoryType type, std::uint64_t& offset) {
    auto& item = *static_cast<Fixture*>(context);
    item.allocationTypeWasOnion = type == GnmDirectMemoryType::Onion;
    if (bytes != GnmMemoryPageBytes || alignment != GnmMemoryPageBytes || !item.allocationTypeWasOnion) return -1;
    offset = item.offset;
    return 0;
}

std::int32_t mapDirect(void* context, void** output, std::size_t bytes, std::uint32_t protection, std::uint64_t offset, std::size_t alignment) {
    auto& item = *static_cast<Fixture*>(context);
    if (!output || bytes != GnmMemoryPageBytes || protection != GnmCpuGpuReadWrite || offset != item.offset || alignment != GnmMemoryPageBytes) return -1;
    item.mapped = true;
    item.page[0] = item.initial;
    *output = item.page.data();
    return 0;
}

bool verifyMapping(void* context, void* address, std::size_t bytes, std::uint32_t protection) {
    auto& item = *static_cast<Fixture*>(context);
    return item.mapped && address == item.page.data() && bytes == GnmMemoryPageBytes && protection == GnmCpuGpuReadWrite;
}

std::int32_t unmap(void* context, void* address, std::size_t bytes) {
    auto& item = *static_cast<Fixture*>(context);
    if (!item.mapped || address != item.page.data() || bytes != GnmMemoryPageBytes) return -1;
    item.mapped = false;
    return 0;
}

std::int32_t releaseDirect(void* context, std::uint64_t offset, std::size_t bytes) {
    auto& item = *static_cast<Fixture*>(context);
    if (offset != item.offset || bytes != GnmMemoryPageBytes) return -1;
    item.released = true;
    return 0;
}

GnmMemoryOps memoryOps(Fixture& fixture) { return {&fixture, nullptr, allocateDirect, mapDirect, verifyMapping, unmap, releaseDirect}; }

GnmCompletionBinding binding(std::uint64_t fenceAddress) {
    GnmCompletionBinding result{};
    result.identity.ticket = {0u, 7u, 2u};
    result.identity.surface = {0x400000u, 0x100000u, 1u, 1u, 3u, 3u, 2u, 1920u, 1080u, 1920u, ReferenceVideoOutFormat, 0u, GpuMode::Neo, 0};
    result.identity.packet.count = 2u;
    result.identity.packet.overlayIndex = 1u;
    result.identity.packet.overlayWordCount = 80u;
    result.identity.packet.directAddresses[0] = 0x100000u;
    result.identity.packet.directBytes[0] = 256u;
    result.identity.packet.directAddresses[1] = 0x200000u;
    result.identity.packet.directBytes[1] = 320u;
    result.identity.frameSequence = 9u;
    result.identity.flipArg = 42u;
    result.terminalFenceAddress = fenceAddress;
    result.terminalToken = Token;
    return result;
}

using Tail = std::array<std::uint32_t, 64>;

Tail beforeTail(const GnmCompletionBinding& target) {
    Tail words{};
    words[0] = 0xC03E1000u;
    words[1] = 0x68750781u;
    words[2] = static_cast<std::uint32_t>(target.terminalFenceAddress);
    words[3] = static_cast<std::uint32_t>(target.terminalFenceAddress >> 32);
    words[4] = target.terminalToken;
    words[5] = 0x28u;
    words[58] = 0xC0044700u;
    return words;
}

Tail afterTail(const Tail& before) {
    Tail words = before;
    words[0] = 0xC0033700u;
    words[1] = 0x500u;
    words[2] = 0x120000u;
    words[3] = 0u;
    words[4] = 1u;
    words[5] = 0xC0331000u;
    words[6] = 0x68750776u;
    words[58] = 0xC0044700u;
    words[59] = 0x500u | (before[5] & 0x3fu) | ((before[6] & 0x3fu) << 12);
    words[60] = before[2] & ~3u;
    words[61] = 0x22000000u | (before[3] & 0xffffu);
    words[62] = before[4];
    words[63] = 0u;
    return words;
}

std::optional<GnmTerminalCompletionProof> completedProof(const GnmCompletionBinding& target) {
    GnmCompletionProtocol protocol;
    if (!protocol.arm(target) || protocol.markSubmissionAttempted(target.identity) != GnmCompletionError::None || protocol.markOriginalReturned(target.identity, true) != GnmCompletionError::None) return std::nullopt;
    const Tail before = beforeTail(target);
    const Tail after = afterTail(before);
    const GnmTerminalCompletionObservation observation{target.identity, before.data(), after.data(), before.size(), target.terminalToken, target.terminalToken, true, true, true, true};
    if (protocol.observeTerminal(observation) != GnmCompletionError::None) return std::nullopt;
    return protocol.overlayLeaseProof(target.identity);
}

bool fakeReadable(void* context, const std::uint32_t* address, std::size_t bytes) {
    auto& item = *static_cast<Fixture*>(context);
    ++item.queries;
    return item.mapped && address == item.page.data() && bytes == sizeof(std::uint32_t) && item.queries != item.denyQuery;
}

bool fakeRead(void* context, const std::uint32_t* address, std::uint32_t& output) {
    auto& item = *static_cast<Fixture*>(context);
    ++item.reads;
    if (!item.mapped || address != item.page.data() || item.reads == item.failRead) return false;
    output = item.useScript && item.reads <= item.scripted.size() ? item.scripted[item.reads - 1u] : __atomic_load_n(address, __ATOMIC_ACQUIRE);
    return true;
}

NativeGnmTerminalReadOps fakeReads(Fixture& fixture) { return {&fixture, fakeReadable, fakeRead}; }

}

extern "C" std::int32_t sceKernelQueryMemoryProtection(void* address, void** begin, void** end, std::int32_t* protection) {
    if (!current || !current->mapped || !begin || !end || !protection || address != current->page.data()) return -1;
    *begin = current->page.data();
    *end = current->page.data() + current->page.size();
    *protection = current->protection;
    return 0;
}

int main() {
    Fixture complete;
    current = &complete;
    NativeGnmTerminalFence session(memoryOps(complete));
    assert(!session.snapshotBinding());
    assert(session.acquire() == GnmMemoryError::None && complete.allocationTypeWasOnion);
    assert(!session.snapshotBinding());
    const GnmMemoryView mapped = session.view();
    assert(mapped.cpuAddress == complete.page.data() && mapped.gpuAddress == reinterpret_cast<std::uintptr_t>(complete.page.data()) && mapped.gpuAddress < (1ull << 48));
    GnmCompletionBinding target = binding(mapped.gpuAddress);
    assert(session.arm(target, makeNativeGnmTerminalReadOps()) && target.preSubmitFenceValue == complete.initial);
    const auto armedSnapshot = session.snapshotBinding();
    assert(armedSnapshot && sameGnmCompletionIdentity(armedSnapshot->identity, target.identity) && armedSnapshot->terminalFenceAddress == target.terminalFenceAddress && armedSnapshot->terminalToken == target.terminalToken && armedSnapshot->preSubmitFenceValue == target.preSubmitFenceValue);
    assert(session.releaseBeforeArm() == GnmMemoryError::GpuWorkPending);
    assert(session.markSubmissionAttempted(makeNativeGnmTerminalReadOps()));
    assert(!session.cancelBeforeAttempt() && session.snapshotBinding());
    assert(session.markOriginalReturned(true));
    assert(session.snapshotBinding());
    assert(session.sampleAfterReturn(makeNativeGnmTerminalReadOps()).error == NativeGnmTerminalReadError::Pending);
    __atomic_store_n(complete.page.data(), Token, __ATOMIC_RELEASE);
    const NativeGnmTerminalReadings observed = session.sampleAfterReturn(makeNativeGnmTerminalReadOps());
    assert(observed.tokenObserved() && observed.first == Token && observed.second == Token);
    assert(session.snapshotBinding());
    assert(session.sampleAfterReturn(makeNativeGnmTerminalReadOps()).error == NativeGnmTerminalReadError::InvalidState && complete.mapped && !complete.released);
    GnmCompletionProtocol protocol;
    assert(protocol.arm(target));
    assert(protocol.markSubmissionAttempted(target.identity) == GnmCompletionError::None);
    assert(protocol.markOriginalReturned(target.identity, true) == GnmCompletionError::None);
    GnmTerminalCompletionObservation unsupported{};
    unsupported.identity = target.identity;
    unsupported.fenceAfterFirst = observed.first;
    unsupported.fenceAfterSecond = observed.second;
    assert(protocol.observeTerminal(unsupported) == GnmCompletionError::SourceUnverified && !protocol.overlayLeasesComplete(target.identity));
    GnmCompletionBinding incorrectProofBinding = target;
    ++incorrectProofBinding.terminalToken;
    const auto incorrectProof = completedProof(incorrectProofBinding);
    assert(incorrectProof && !session.resetAfterVerifiedTerminal(*incorrectProof));
    const auto firstProof = completedProof(target);
    assert(firstProof && session.resetAfterVerifiedTerminal(*firstProof));
    assert(!session.snapshotBinding());
    assert(session.view().gpuAddress == mapped.gpuAddress && complete.mapped && !complete.released);
    __atomic_store_n(complete.page.data(), 0u, __ATOMIC_RELEASE);
    GnmCompletionBinding repeatedToken = binding(mapped.gpuAddress);
    assert(!session.arm(repeatedToken, makeNativeGnmTerminalReadOps()));
    GnmCompletionBinding second = binding(mapped.gpuAddress);
    ++second.terminalToken;
    assert(session.arm(second, makeNativeGnmTerminalReadOps()) && second.preSubmitFenceValue == 0u);
    assert(session.markSubmissionAttempted(makeNativeGnmTerminalReadOps()) && session.markOriginalReturned(true));
    __atomic_store_n(complete.page.data(), second.terminalToken, __ATOMIC_RELEASE);
    assert(session.sampleAfterReturn(makeNativeGnmTerminalReadOps()).tokenObserved());
    assert(!session.resetAfterVerifiedTerminal(*firstProof));
    const auto secondProof = completedProof(second);
    assert(secondProof && session.resetAfterVerifiedTerminal(*secondProof));
    assert(session.releaseBeforeArm() == GnmMemoryError::None && complete.released && !complete.mapped);

    Fixture cancelled;
    current = &cancelled;
    NativeGnmTerminalFence cancelledSession(memoryOps(cancelled));
    assert(cancelledSession.acquire() == GnmMemoryError::None);
    GnmCompletionBinding cancelledBinding = binding(cancelledSession.view().gpuAddress);
    assert(cancelledSession.arm(cancelledBinding, fakeReads(cancelled)));
    assert(cancelledSession.snapshotBinding() && cancelledSession.cancelBeforeAttempt());
    assert(!cancelledSession.snapshotBinding() && !cancelledSession.cancelBeforeAttempt() && cancelled.mapped);
    GnmCompletionBinding cancelledToken = binding(cancelledSession.view().gpuAddress);
    assert(!cancelledSession.arm(cancelledToken, fakeReads(cancelled)));
    GnmCompletionBinding fresh = binding(cancelledSession.view().gpuAddress);
    ++fresh.terminalToken;
    assert(cancelledSession.arm(fresh, fakeReads(cancelled)));
    assert(cancelledSession.markSubmissionAttempted(fakeReads(cancelled)));
    assert(!cancelledSession.cancelBeforeAttempt() && cancelledSession.snapshotBinding());
    assert(!cancelledSession.markOriginalReturned(false) && cancelledSession.snapshotBinding());
    assert(!cancelledSession.cancelBeforeAttempt() && cancelledSession.releaseBeforeArm() == GnmMemoryError::GpuWorkPending);

    Fixture wrongAddress;
    current = &wrongAddress;
    NativeGnmTerminalFence wrongSession(memoryOps(wrongAddress));
    assert(wrongSession.acquire() == GnmMemoryError::None);
    GnmCompletionBinding wrong = binding(wrongSession.view().gpuAddress + 4u);
    assert(!wrongSession.arm(wrong, makeNativeGnmTerminalReadOps()));
    assert(wrongSession.releaseBeforeArm() == GnmMemoryError::None && wrongAddress.released);

    Fixture overlapping;
    current = &overlapping;
    NativeGnmTerminalFence overlappingSession(memoryOps(overlapping));
    assert(overlappingSession.acquire() == GnmMemoryError::None);
    GnmCompletionBinding overlappingBinding = binding(overlappingSession.view().gpuAddress);
    overlappingBinding.identity.packet.directAddresses[0] = overlappingBinding.terminalFenceAddress;
    assert(!overlappingSession.arm(overlappingBinding, makeNativeGnmTerminalReadOps()));
    assert(overlappingSession.releaseBeforeArm() == GnmMemoryError::None);

    Fixture stale;
    stale.initial = Token;
    current = &stale;
    NativeGnmTerminalFence staleSession(memoryOps(stale));
    assert(staleSession.acquire() == GnmMemoryError::None);
    GnmCompletionBinding staleBinding = binding(staleSession.view().gpuAddress);
    assert(!staleSession.arm(staleBinding, makeNativeGnmTerminalReadOps()));
    assert(staleSession.releaseBeforeArm() == GnmMemoryError::None);

    Fixture changed;
    current = &changed;
    NativeGnmTerminalFence changedSession(memoryOps(changed));
    assert(changedSession.acquire() == GnmMemoryError::None);
    GnmCompletionBinding changedBinding = binding(changedSession.view().gpuAddress);
    assert(changedSession.arm(changedBinding, fakeReads(changed)));
    __atomic_store_n(changed.page.data(), 8u, __ATOMIC_RELEASE);
    assert(!changedSession.markSubmissionAttempted(fakeReads(changed)));
    assert(changedSession.releaseBeforeArm() == GnmMemoryError::GpuWorkPending);
    assert(changedSession.sampleAfterReturn(fakeReads(changed)).error == NativeGnmTerminalReadError::InvalidState);

    Fixture rejected;
    current = &rejected;
    NativeGnmTerminalFence rejectedSession(memoryOps(rejected));
    assert(rejectedSession.acquire() == GnmMemoryError::None);
    GnmCompletionBinding rejectedBinding = binding(rejectedSession.view().gpuAddress);
    assert(rejectedSession.arm(rejectedBinding, fakeReads(rejected)));
    assert(rejectedSession.markSubmissionAttempted(fakeReads(rejected)));
    assert(!rejectedSession.markOriginalReturned(false));
    assert(rejectedSession.sampleAfterReturn(fakeReads(rejected)).error == NativeGnmTerminalReadError::InvalidState);

    Fixture unmapped;
    current = &unmapped;
    NativeGnmTerminalFence unmappedSession(memoryOps(unmapped));
    assert(unmappedSession.acquire() == GnmMemoryError::None);
    GnmCompletionBinding unmappedBinding = binding(unmappedSession.view().gpuAddress);
    assert(unmappedSession.arm(unmappedBinding, fakeReads(unmapped)));
    assert(unmappedSession.markSubmissionAttempted(fakeReads(unmapped)));
    assert(unmappedSession.markOriginalReturned(true));
    unmapped.mapped = false;
    assert(unmappedSession.sampleAfterReturn(fakeReads(unmapped)).error == NativeGnmTerminalReadError::Unreadable);

    Fixture failedRead;
    current = &failedRead;
    NativeGnmTerminalFence failedSession(memoryOps(failedRead));
    assert(failedSession.acquire() == GnmMemoryError::None);
    GnmCompletionBinding failedBinding = binding(failedSession.view().gpuAddress);
    assert(failedSession.arm(failedBinding, fakeReads(failedRead)));
    assert(failedSession.markSubmissionAttempted(fakeReads(failedRead)));
    assert(failedSession.markOriginalReturned(true));
    failedRead.failRead = failedRead.reads + 2u;
    assert(failedSession.sampleAfterReturn(fakeReads(failedRead)).error == NativeGnmTerminalReadError::ReadFailed);

    Fixture drift;
    current = &drift;
    NativeGnmTerminalFence driftSession(memoryOps(drift));
    assert(driftSession.acquire() == GnmMemoryError::None);
    GnmCompletionBinding driftBinding = binding(driftSession.view().gpuAddress);
    assert(driftSession.arm(driftBinding, fakeReads(drift)));
    assert(driftSession.markSubmissionAttempted(fakeReads(drift)));
    assert(driftSession.markOriginalReturned(true));
    drift.denyQuery = drift.queries + 2u;
    assert(driftSession.sampleAfterReturn(fakeReads(drift)).error == NativeGnmTerminalReadError::MappingChanged);

    Fixture torn;
    current = &torn;
    NativeGnmTerminalFence tornSession(memoryOps(torn));
    assert(tornSession.acquire() == GnmMemoryError::None);
    GnmCompletionBinding tornBinding = binding(tornSession.view().gpuAddress);
    assert(tornSession.arm(tornBinding, fakeReads(torn)));
    assert(tornSession.markSubmissionAttempted(fakeReads(torn)));
    assert(tornSession.markOriginalReturned(true));
    torn.useScript = true;
    torn.scripted = {Token, 0u};
    torn.reads = 0u;
    const NativeGnmTerminalReadings unstable = tornSession.sampleAfterReturn(fakeReads(torn));
    assert(unstable.error == NativeGnmTerminalReadError::Unstable && unstable.first == Token && unstable.second == 0u);

    Fixture protection;
    current = &protection;
    NativeGnmTerminalFence protectionSession(memoryOps(protection));
    assert(protectionSession.acquire() == GnmMemoryError::None);
    GnmCompletionBinding protectionBinding = binding(protectionSession.view().gpuAddress);
    protection.protection = 0x03;
    assert(!protectionSession.arm(protectionBinding, makeNativeGnmTerminalReadOps()));
    assert(protectionSession.releaseBeforeArm() == GnmMemoryError::None);
}
