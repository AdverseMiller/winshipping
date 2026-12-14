#include "platform/ps4/display/ingame/NativeGnmTerminalObservation.hpp"

#include "platform/ps4/display/ingame/GnmCompletionProtocol.hpp"
#include "platform/ps4/display/ingame/GnmFlipTail.hpp"

#include <cstring>
#include <limits>
#include <utility>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::size_t TailWords = 64u;
constexpr std::size_t TailBytes = TailWords * sizeof(std::uint32_t);
constexpr std::uintptr_t MaximumGpuAddress = 1ull << 48;

bool sameBinding(const GnmCompletionBinding& first, const GnmCompletionBinding& second) {
    return sameGnmCompletionIdentity(first.identity, second.identity) && first.terminalFenceAddress == second.terminalFenceAddress && first.terminalToken == second.terminalToken && first.preSubmitFenceValue == second.preSubmitFenceValue;
}

bool validCommandView(const GnmCompletionBinding& binding, GnmMemoryView view) {
    const GnmIntegratedPacket& packet = binding.identity.packet;
    if (!packet.count || packet.overlayIndex >= packet.count || packet.overlayWordCount < TailWords || packet.overlayWordCount > MaximumIntegratedCommandBytes / sizeof(std::uint32_t)) return false;
    const std::size_t bytes = static_cast<std::size_t>(packet.overlayWordCount) * sizeof(std::uint32_t);
    const std::uintptr_t cpu = reinterpret_cast<std::uintptr_t>(view.cpuAddress);
    if (!view.cpuAddress || cpu < 0x10000u || cpu >= MaximumGpuAddress || (cpu & 3u) || bytes > MaximumGpuAddress - cpu || bytes > std::numeric_limits<std::uintptr_t>::max() - cpu) return false;
    if (view.gpuAddress != packet.directAddresses[packet.overlayIndex] || view.requestedBytes < bytes || view.usableBytes < view.requestedBytes || packet.directBytes[packet.overlayIndex] != bytes) return false;
    return true;
}

bool matchesRequestedTail(const std::array<std::uint32_t, TailWords>& tail, const GnmCompletionBinding& binding) {
    const std::uint64_t address = static_cast<std::uint64_t>(tail[3] & 0xffffu) << 32 | (tail[2] & ~3u);
    return locateGnmFlipTail(tail.data(), tail.size()) && tail[1] == 0x68750781u && tail[4] == binding.terminalToken && tail[5] == 0x28u && address == binding.terminalFenceAddress;
}

}

NativeGnmTerminalObservationError NativeGnmTerminalObservation::copyStableTail(std::array<std::uint32_t, TailWords>& output) const {
    if (!tailReads_.readable || !tailReads_.read) return NativeGnmTerminalObservationError::InvalidSource;
    const std::size_t offset = static_cast<std::size_t>(binding_.identity.packet.overlayWordCount - TailWords) * sizeof(std::uint32_t);
    const auto* source = static_cast<const std::uint8_t*>(commandView_.cpuAddress) + offset;
    if (!tailReads_.readable(tailReads_.context, source, TailBytes)) return NativeGnmTerminalObservationError::TailReadFailed;
    std::array<std::uint32_t, TailWords> second{};
    if (!tailReads_.read(tailReads_.context, source, output.data(), TailBytes) || !tailReads_.read(tailReads_.context, source, second.data(), TailBytes) || !tailReads_.readable(tailReads_.context, source, TailBytes)) return NativeGnmTerminalObservationError::TailReadFailed;
    if (output != second) return NativeGnmTerminalObservationError::TailUnstable;
    return NativeGnmTerminalObservationError::None;
}

bool NativeGnmTerminalObservation::bindingCurrent() const {
    const auto current = fence_ ? fence_->snapshotBinding() : std::nullopt;
    return current && sameBinding(binding_, *current);
}

NativeGnmTerminalObservationError NativeGnmTerminalObservation::begin(const GnmCompletionBinding& binding, GnmMemoryView commandView, NativeGnmTerminalTailReadOps tailReads, std::shared_ptr<NativeGnmTerminalFence> fence, NativeGnmTerminalReadOps fenceReads) {
    if (state_ != State::Empty) return NativeGnmTerminalObservationError::InvalidState;
    GnmCompletionProtocol validator;
    if (!validator.arm(binding)) return NativeGnmTerminalObservationError::InvalidBinding;
    if (!fence || !fenceReads.cpuReadable || !fenceReads.readAcquire32 || !tailReads.readable || !tailReads.read || !validCommandView(binding, commandView)) return NativeGnmTerminalObservationError::InvalidSource;
    const auto current = fence->snapshotBinding();
    if (!current || !sameBinding(binding, *current)) return NativeGnmTerminalObservationError::BindingChanged;
    binding_ = binding;
    commandView_ = commandView;
    tailReads_ = tailReads;
    fenceReads_ = fenceReads;
    fence_ = std::move(fence);
    const NativeGnmTerminalObservationError copied = copyStableTail(report_.beforeDriver);
    if (copied != NativeGnmTerminalObservationError::None || !bindingCurrent() || !matchesRequestedTail(report_.beforeDriver, binding_)) {
        const NativeGnmTerminalObservationError result = copied != NativeGnmTerminalObservationError::None ? copied : !bindingCurrent() ? NativeGnmTerminalObservationError::BindingChanged : NativeGnmTerminalObservationError::TailMismatch;
        state_ = State::Failed;
        return result;
    }
    report_.binding = binding_;
    state_ = State::Begun;
    return NativeGnmTerminalObservationError::None;
}

NativeGnmTerminalObservationReport NativeGnmTerminalObservation::pollAfterOriginal(bool accepted) {
    if (state_ == State::Candidate) return report_;
    if (state_ != State::Begun) return report_;
    if (!accepted) {
        report_.error = NativeGnmTerminalObservationError::SubmitFailed;
        state_ = State::Failed;
        return report_;
    }
    if (!bindingCurrent()) {
        report_.error = NativeGnmTerminalObservationError::BindingChanged;
        state_ = State::Failed;
        return report_;
    }
    report_.error = copyStableTail(report_.afterDriver);
    if (report_.error != NativeGnmTerminalObservationError::None) { state_ = State::Failed; return report_; }
    report_.patch = observeGnmFlipTailPatch(report_.beforeDriver.data(), report_.afterDriver.data(), TailWords);
    if (!report_.patch) {
        report_.error = NativeGnmTerminalObservationError::TailMismatch;
        state_ = State::Failed;
        return report_;
    }
    report_.fence = fence_->sampleAfterReturn(fenceReads_);
    if (report_.fence.error == NativeGnmTerminalReadError::Pending) {
        report_.error = NativeGnmTerminalObservationError::FencePending;
        return report_;
    }
    if (!report_.fence.tokenObserved()) {
        report_.error = NativeGnmTerminalObservationError::FenceReadFailed;
        state_ = State::Failed;
        return report_;
    }
    const GnmPostTailLabelSamples samples{binding_.terminalFenceAddress, binding_.terminalToken, binding_.preSubmitFenceValue, report_.fence.first, report_.fence.second};
    report_.verdict = assessGnmPostTailLabel(report_.patch, samples);
    report_.error = report_.verdict == GnmPostTailProbeVerdict::FreshWriteCandidate ? NativeGnmTerminalObservationError::None : NativeGnmTerminalObservationError::TailMismatch;
    state_ = report_.error == NativeGnmTerminalObservationError::None ? State::Candidate : State::Failed;
    return report_;
}

}
