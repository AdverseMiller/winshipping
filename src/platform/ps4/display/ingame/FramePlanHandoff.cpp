#include "platform/ps4/display/ingame/FramePlanHandoff.hpp"

namespace Winshipping::Ps4::Ingame {
namespace {

FramePlanHandoffResult failure(FramePlanHandoffError error, PlanResult plan = {}) { return {plan, error, 0, 0}; }

}

FramePlanHandoffResult prepareLatestFramePlan(const FrameMailbox& mailbox, const RegisteredSurface& surface, const FlipSubmission& submission, const UploadedFrame& uploaded, GnmDescriptorPolicy policy) {
    FrameSnapshot snapshot;
    if (!mailbox.trySnapshot(snapshot)) return failure(FramePlanHandoffError::Busy);
    if (!snapshot.active) return failure(FramePlanHandoffError::Inactive);
    if (!snapshot.frame) return failure(FramePlanHandoffError::NoFrame);
    if (snapshot.generation != uploaded.mailboxGeneration || snapshot.revision != uploaded.mailboxRevision) return failure(FramePlanHandoffError::StaleUpload);
    const PlanResult plan = prepareCompositorPlan(surface, submission, snapshot.frame->data(), snapshot.frame->size(), uploaded.plane, policy);
    if (!plan) return failure(FramePlanHandoffError::PlanRejected, plan);
    FrameSnapshot after;
    if (!mailbox.trySnapshot(after) || !after.active || after.generation != snapshot.generation || after.revision != snapshot.revision) return failure(FramePlanHandoffError::ChangedDuringPlan);
    return {plan, FramePlanHandoffError::None, snapshot.generation, snapshot.revision};
}

bool framePlanStillCurrent(const FrameMailbox& mailbox, const FramePlanHandoffResult& result) {
    if (!result) return false;
    FrameSnapshot snapshot;
    return mailbox.trySnapshot(snapshot) && snapshot.active && snapshot.generation == result.mailboxGeneration && snapshot.revision == result.mailboxRevision;
}

FramePlanHandoffResult preparePinnedFramePlan(const FrameMailbox& mailbox, const FrameSnapshot& snapshot, const RegisteredSurface& surface, const FlipSubmission& submission, const UploadedFrame& uploaded, GnmDescriptorPolicy policy) {
    if (!snapshot.active) return failure(FramePlanHandoffError::Inactive);
    if (!snapshot.frame) return failure(FramePlanHandoffError::NoFrame);
    if (snapshot.generation != uploaded.mailboxGeneration || snapshot.revision != uploaded.mailboxRevision) return failure(FramePlanHandoffError::StaleUpload);
    const PlanResult plan = prepareCompositorPlan(surface, submission, snapshot.frame->data(), snapshot.frame->size(), uploaded.plane, policy);
    if (!plan) return failure(FramePlanHandoffError::PlanRejected, plan);
    const FramePlanHandoffResult result{plan, FramePlanHandoffError::None, snapshot.generation, snapshot.revision};
    return framePlanGenerationStillActive(mailbox, result) ? result : failure(FramePlanHandoffError::ChangedDuringPlan);
}

bool framePlanGenerationStillActive(const FrameMailbox& mailbox, const FramePlanHandoffResult& result) {
    if (!result) return false;
    FrameSnapshot snapshot;
    return mailbox.trySnapshot(snapshot) && snapshot.active && snapshot.generation == result.mailboxGeneration;
}

}
