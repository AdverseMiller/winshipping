#pragma once

#include "platform/ps4/display/ingame/CompositorPlan.hpp"
#include "platform/ps4/display/ingame/FrameMailbox.hpp"

#include <cstdint>

namespace Winshipping::Ps4::Ingame {

struct UploadedFrame {
    RgbaPlane plane{};
    std::uint64_t mailboxGeneration{};
    std::uint64_t mailboxRevision{};
};

enum class FramePlanHandoffError {
    None,
    Busy,
    Inactive,
    NoFrame,
    StaleUpload,
    ChangedDuringPlan,
    PlanRejected,
};

struct FramePlanHandoffResult {
    PlanResult plan{};
    FramePlanHandoffError error{FramePlanHandoffError::NoFrame};
    std::uint64_t mailboxGeneration{};
    std::uint64_t mailboxRevision{};
    explicit operator bool() const { return error == FramePlanHandoffError::None; }
};

// The caller must recheck the returned mailbox generation and revision immediately before GPU submission.
FramePlanHandoffResult prepareLatestFramePlan(const FrameMailbox& mailbox, const RegisteredSurface& surface, const FlipSubmission& submission, const UploadedFrame& uploaded, GnmDescriptorPolicy policy = GnmDescriptorPolicy::Conservative);
bool framePlanStillCurrent(const FrameMailbox& mailbox, const FramePlanHandoffResult& result);

// A pinned upload owns an immutable snapshot. Newer revisions may coexist with it,
// but closing or reopening the mailbox invalidates the pending submission.
FramePlanHandoffResult preparePinnedFramePlan(const FrameMailbox& mailbox, const FrameSnapshot& snapshot, const RegisteredSurface& surface, const FlipSubmission& submission, const UploadedFrame& uploaded, GnmDescriptorPolicy policy = GnmDescriptorPolicy::Conservative);
bool framePlanGenerationStillActive(const FrameMailbox& mailbox, const FramePlanHandoffResult& result);

}
