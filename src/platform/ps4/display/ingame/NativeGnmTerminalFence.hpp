#pragma once

#include "platform/ps4/display/ingame/GnmCompletionProtocol.hpp"
#include "platform/ps4/display/ingame/GnmMemory.hpp"

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>

namespace Winshipping::Ps4::Ingame {

struct NativeGnmTerminalReadOps {
    void* context{};
    bool (*cpuReadable)(void*, const std::uint32_t*, std::size_t){};
    bool (*readAcquire32)(void*, const std::uint32_t*, std::uint32_t&){};
};

enum class NativeGnmTerminalReadError { None, InvalidState, InvalidSource, MappingChanged, Unreadable, ReadFailed, Unstable, Pending };

struct NativeGnmTerminalReadings {
    NativeGnmTerminalReadError error{NativeGnmTerminalReadError::InvalidState};
    std::uint32_t first{};
    std::uint32_t second{};
    bool tokenObserved() const { return error == NativeGnmTerminalReadError::None; }
};

// Owns one dedicated Direct Onion page. An armed lease cannot be released by
// this object, including after an ambiguous native submit. The caller must
// retain the session and mark an attempt before calling the native driver.
// CPU acquire reads and mapping checks do not establish CPU/GPU coherence or
// an exclusive GPU writer; they cannot authorize GnmCompletionProtocol alone.
// After a protocol-produced proof confirms the exact binding, the same page
// may be armed again with a strictly increasing token. Cancelled arms also
// consume their token. Failed and ambiguous submissions stay pinned until
// process exit.
class NativeGnmTerminalFence {
public:
    explicit NativeGnmTerminalFence(GnmMemoryOps memoryOps);
    NativeGnmTerminalFence(const NativeGnmTerminalFence&) = delete;
    NativeGnmTerminalFence& operator=(const NativeGnmTerminalFence&) = delete;

    GnmMemoryError acquire();
    GnmMemoryError releaseBeforeArm();
    GnmMemoryView view() const;
    bool arm(GnmCompletionBinding& binding, NativeGnmTerminalReadOps reads);
    // Only a setup that has not crossed markSubmissionAttempted may be cancelled.
    bool cancelBeforeAttempt();
    // Returns the exact bound submission while armed or later, including failure.
    std::optional<GnmCompletionBinding> snapshotBinding() const;
    bool markSubmissionAttempted(NativeGnmTerminalReadOps reads);
    bool markOriginalReturned(bool accepted);
    NativeGnmTerminalReadings sampleAfterReturn(NativeGnmTerminalReadOps reads);
    // The proof must match identity, address, token, and pre-submit value.
    bool resetAfterVerifiedTerminal(const GnmTerminalCompletionProof& proof);

private:
    enum class State { Empty, Ready, Armed, Attempted, Returned, Observed, Failed };
    bool validLease(const GnmCompletionBinding& binding) const;
    NativeGnmTerminalReadings readTwice(NativeGnmTerminalReadOps reads) const;

    mutable std::mutex mutex_;
    GnmMemoryLease lease_;
    GnmCompletionBinding binding_{};
    std::uint32_t lastArmedToken_{};
    State state_{State::Empty};
};

// Native PS4 memory protection and acquire-load callbacks. The native adapter
// checks only CPU mapping and atomicity. Hardware coherence remains unproven.
NativeGnmTerminalReadOps makeNativeGnmTerminalReadOps();

}
