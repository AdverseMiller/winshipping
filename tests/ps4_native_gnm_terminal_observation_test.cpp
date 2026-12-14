#include "platform/ps4/display/ingame/NativeGnmTerminalObservation.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>

using namespace Winshipping::Ps4::Ingame;

namespace {

struct Fixture {
    alignas(GnmMemoryPageBytes) std::array<std::uint32_t, GnmMemoryPageBytes / sizeof(std::uint32_t)> fencePage{};
    alignas(GnmMemoryPageBytes) std::array<std::uint32_t, 64> commandTail{};
    std::uint32_t tailReads{};
    bool unstableTail{};
    bool readable{true};
    bool mapped{};

    static std::int32_t allocate(void*, std::size_t bytes, std::size_t alignment, GnmDirectMemoryType type, std::uint64_t& offset) {
        if (bytes != GnmMemoryPageBytes || alignment != GnmMemoryPageBytes || type != GnmDirectMemoryType::Onion) return -1;
        offset = 0x200000u;
        return 0;
    }

    static std::int32_t map(void* raw, void** output, std::size_t bytes, std::uint32_t protection, std::uint64_t offset, std::size_t alignment) {
        auto& fixture = *static_cast<Fixture*>(raw);
        if (!output || bytes != GnmMemoryPageBytes || protection != GnmCpuGpuReadWrite || offset != 0x200000u || alignment != GnmMemoryPageBytes) return -1;
        fixture.mapped = true;
        *output = fixture.fencePage.data();
        return 0;
    }

    static bool verify(void* raw, void* address, std::size_t bytes, std::uint32_t protection) {
        auto& fixture = *static_cast<Fixture*>(raw);
        return fixture.mapped && address == fixture.fencePage.data() && bytes == GnmMemoryPageBytes && protection == GnmCpuGpuReadWrite;
    }

    static std::int32_t unmap(void* raw, void* address, std::size_t bytes) {
        auto& fixture = *static_cast<Fixture*>(raw);
        if (!fixture.mapped || address != fixture.fencePage.data() || bytes != GnmMemoryPageBytes) return -1;
        fixture.mapped = false;
        return 0;
    }

    static std::int32_t release(void*, std::uint64_t offset, std::size_t bytes) { return offset == 0x200000u && bytes == GnmMemoryPageBytes ? 0 : -1; }

    static bool tailReadable(void* raw, const void* source, std::size_t bytes) {
        auto& fixture = *static_cast<Fixture*>(raw);
        return fixture.readable && source == fixture.commandTail.data() && bytes == fixture.commandTail.size() * sizeof(std::uint32_t);
    }

    static bool tailRead(void* raw, const void* source, void* destination, std::size_t bytes) {
        auto& fixture = *static_cast<Fixture*>(raw);
        if (!tailReadable(raw, source, bytes) || !destination) return false;
        std::memcpy(destination, source, bytes);
        if (fixture.unstableTail && (++fixture.tailReads & 1u) == 0u) static_cast<std::uint32_t*>(destination)[7] ^= 1u;
        return true;
    }

    static bool fenceReadable(void* raw, const std::uint32_t* address, std::size_t bytes) {
        auto& fixture = *static_cast<Fixture*>(raw);
        return fixture.mapped && address == fixture.fencePage.data() && bytes == sizeof(std::uint32_t);
    }

    static bool fenceRead(void* raw, const std::uint32_t* address, std::uint32_t& output) {
        if (!fenceReadable(raw, address, sizeof(std::uint32_t))) return false;
        output = __atomic_load_n(address, __ATOMIC_ACQUIRE);
        return true;
    }

    GnmMemoryOps memoryOps() { return {this, nullptr, allocate, map, verify, unmap, release}; }
    NativeGnmTerminalTailReadOps tailOps() { return {this, tailReadable, tailRead}; }
    NativeGnmTerminalReadOps fenceOps() { return {this, fenceReadable, fenceRead}; }
    GnmMemoryView commandView() { return {commandTail.data(), static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(commandTail.data())), commandTail.size() * sizeof(std::uint32_t), commandTail.size() * sizeof(std::uint32_t)}; }

    void makeBefore(std::uint64_t address, std::uint32_t token) {
        commandTail = {};
        commandTail[0] = 0xC03E1000u;
        commandTail[1] = 0x68750781u;
        commandTail[2] = static_cast<std::uint32_t>(address);
        commandTail[3] = static_cast<std::uint32_t>(address >> 32);
        commandTail[4] = token;
        commandTail[5] = 0x28u;
        commandTail[58] = 0xC0044700u;
    }

    void patchAfter() {
        const auto before = commandTail;
        commandTail[0] = 0xC0033700u;
        commandTail[1] = 0x500u;
        commandTail[2] = 0x120000u;
        commandTail[3] = 0u;
        commandTail[4] = 1u;
        commandTail[5] = 0xC0331000u;
        commandTail[6] = 0x68750776u;
        commandTail[59] = 0x500u | (before[5] & 0x3fu) | ((before[6] & 0x3fu) << 12);
        commandTail[60] = before[2] & ~3u;
        commandTail[61] = 0x22000000u | (before[3] & 0xffffu);
        commandTail[62] = before[4];
        commandTail[63] = 0u;
    }
};

struct ArmedFixture {
    Fixture fixture{};
    std::shared_ptr<NativeGnmTerminalFence> session{};
    GnmCompletionBinding binding{};

    ArmedFixture() {
        session = std::make_shared<NativeGnmTerminalFence>(fixture.memoryOps());
        assert(session->acquire() == GnmMemoryError::None);
        binding.identity.ticket = {0u, 7u, 2u};
        binding.identity.surface = {0x400000u, 0x100000u, 1u, 1u, 3u, 3u, 2u, 1920u, 1080u, 1920u, ReferenceVideoOutFormat, 0u, GpuMode::Neo, 0};
        binding.identity.packet.count = 1u;
        binding.identity.packet.overlayIndex = 0u;
        binding.identity.packet.overlayWordCount = 64u;
        binding.identity.packet.directAddresses[0] = fixture.commandView().gpuAddress;
        binding.identity.packet.directBytes[0] = fixture.commandView().requestedBytes;
        binding.identity.frameSequence = 9u;
        binding.identity.flipArg = 42u;
        binding.terminalFenceAddress = session->view().gpuAddress;
        binding.terminalToken = 0x12345678u;
        fixture.makeBefore(binding.terminalFenceAddress, binding.terminalToken);
        assert(session->arm(binding, fixture.fenceOps()));
    }
};

}

int main() {
    ArmedFixture complete;
    NativeGnmTerminalObservation observer;
    assert(observer.begin(complete.binding, complete.fixture.commandView(), complete.fixture.tailOps(), complete.session, complete.fixture.fenceOps()) == NativeGnmTerminalObservationError::None);
    assert(complete.session->markSubmissionAttempted(complete.fixture.fenceOps()) && complete.session->markOriginalReturned(true));
    complete.fixture.patchAfter();
    const auto pending = observer.pollAfterOriginal(true);
    assert(pending.error == NativeGnmTerminalObservationError::FencePending && !pending.freshCandidate());
    __atomic_store_n(complete.fixture.fencePage.data(), complete.binding.terminalToken, __ATOMIC_RELEASE);
    const auto candidate = observer.pollAfterOriginal(true);
    assert(candidate.freshCandidate() && candidate.binding.terminalFenceAddress == complete.binding.terminalFenceAddress && candidate.binding.preSubmitFenceValue == 0u);
    assert(candidate.patch.endPacket == GnmTailEndPacketKind::WriteConfirmedEop32 && candidate.fence.first == complete.binding.terminalToken);
    assert(observer.pollAfterOriginal(true).freshCandidate() && complete.session->releaseBeforeArm() == GnmMemoryError::GpuWorkPending);

    ArmedFixture wrongBinding;
    NativeGnmTerminalObservation mismatch;
    GnmCompletionBinding changed = wrongBinding.binding;
    ++changed.terminalToken;
    assert(mismatch.begin(changed, wrongBinding.fixture.commandView(), wrongBinding.fixture.tailOps(), wrongBinding.session, wrongBinding.fixture.fenceOps()) == NativeGnmTerminalObservationError::BindingChanged);
    GnmMemoryView wrongView = wrongBinding.fixture.commandView();
    ++wrongView.gpuAddress;
    assert(mismatch.begin(wrongBinding.binding, wrongView, wrongBinding.fixture.tailOps(), wrongBinding.session, wrongBinding.fixture.fenceOps()) == NativeGnmTerminalObservationError::InvalidSource);

    ArmedFixture wrongTail;
    ++wrongTail.fixture.commandTail[4];
    NativeGnmTerminalObservation copiedMismatch;
    assert(copiedMismatch.begin(wrongTail.binding, wrongTail.fixture.commandView(), wrongTail.fixture.tailOps(), wrongTail.session, wrongTail.fixture.fenceOps()) == NativeGnmTerminalObservationError::TailMismatch);

    ArmedFixture unstable;
    unstable.fixture.unstableTail = true;
    NativeGnmTerminalObservation torn;
    assert(torn.begin(unstable.binding, unstable.fixture.commandView(), unstable.fixture.tailOps(), unstable.session, unstable.fixture.fenceOps()) == NativeGnmTerminalObservationError::TailUnstable);

    ArmedFixture badPatch;
    NativeGnmTerminalObservation invalidAfter;
    assert(invalidAfter.begin(badPatch.binding, badPatch.fixture.commandView(), badPatch.fixture.tailOps(), badPatch.session, badPatch.fixture.fenceOps()) == NativeGnmTerminalObservationError::None);
    assert(badPatch.session->markSubmissionAttempted(badPatch.fixture.fenceOps()) && badPatch.session->markOriginalReturned(true));
    badPatch.fixture.patchAfter();
    badPatch.fixture.commandTail[59] ^= 1u;
    assert(invalidAfter.pollAfterOriginal(true).error == NativeGnmTerminalObservationError::TailMismatch);

    ArmedFixture rejected;
    NativeGnmTerminalObservation rejectedSubmit;
    assert(rejectedSubmit.begin(rejected.binding, rejected.fixture.commandView(), rejected.fixture.tailOps(), rejected.session, rejected.fixture.fenceOps()) == NativeGnmTerminalObservationError::None);
    assert(rejectedSubmit.pollAfterOriginal(false).error == NativeGnmTerminalObservationError::SubmitFailed);
    return 0;
}
