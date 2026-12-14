#pragma once

#include "platform/ps4/display/ingame/GnmFlipTailObservation.hpp"
#include "platform/ps4/display/ingame/GnmMemory.hpp"
#include "platform/ps4/display/ingame/GnmPostTailProbe.hpp"
#include "platform/ps4/display/ingame/NativeGnmTerminalFence.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace Winshipping::Ps4::Ingame {

struct NativeGnmTerminalTailReadOps {
    void* context{};
    // Both callbacks must cover the entire 64-dword tail. These checks do not
    // establish that the CPU mapping stayed valid between separate calls.
    bool (*readable)(void*, const void*, std::size_t){};
    bool (*read)(void*, const void*, void*, std::size_t){};
};

enum class NativeGnmTerminalObservationError { None, InvalidState, InvalidBinding, InvalidSource, BindingChanged, TailReadFailed, TailUnstable, TailMismatch, SubmitFailed, FencePending, FenceReadFailed };

struct NativeGnmTerminalObservationReport {
    GnmCompletionBinding binding{};
    std::array<std::uint32_t, 64> beforeDriver{};
    std::array<std::uint32_t, 64> afterDriver{};
    GnmFlipTailPatchObservation patch{};
    GnmPostTailProbeVerdict verdict{GnmPostTailProbeVerdict::RejectedTail};
    NativeGnmTerminalReadings fence{};
    NativeGnmTerminalObservationError error{NativeGnmTerminalObservationError::InvalidState};
    // This is only a structural and CPU-read candidate. It never authorizes
    // GPU lease retirement without independent hardware coherence and writer proof.
    bool freshCandidate() const { return error == NativeGnmTerminalObservationError::None && verdict == GnmPostTailProbeVerdict::FreshWriteCandidate; }
};

// Takes stable CPU copies of the overlay-owned terminal tail around one native
// submit and correlates them with the exact Direct Onion fence session. The
// caller must invoke begin after fence arm and before the original GNM call,
// then poll only after the original returns and the fence session records it.
// The observer is single-threaded and deliberately cannot manufacture
// GnmTerminalCompletionProof or retire any GPU resource.
class NativeGnmTerminalObservation {
public:
    NativeGnmTerminalObservationError begin(const GnmCompletionBinding& binding, GnmMemoryView commandView, NativeGnmTerminalTailReadOps tailReads, std::shared_ptr<NativeGnmTerminalFence> fence, NativeGnmTerminalReadOps fenceReads);
    NativeGnmTerminalObservationReport pollAfterOriginal(bool accepted);

private:
    enum class State { Empty, Begun, Candidate, Failed };
    NativeGnmTerminalObservationError copyStableTail(std::array<std::uint32_t, 64>& output) const;
    bool bindingCurrent() const;

    GnmCompletionBinding binding_{};
    GnmMemoryView commandView_{};
    NativeGnmTerminalTailReadOps tailReads_{};
    NativeGnmTerminalReadOps fenceReads_{};
    std::shared_ptr<NativeGnmTerminalFence> fence_{};
    NativeGnmTerminalObservationReport report_{};
    State state_{State::Empty};
};

// Uses the existing protected current-process reads and full-range mapping
// checks. This provider still cannot attest CPU/GPU cache coherence.
NativeGnmTerminalTailReadOps makeNativeGnmTerminalTailReadOps();

}
