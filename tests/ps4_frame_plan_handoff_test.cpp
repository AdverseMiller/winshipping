#include "platform/ps4/display/Ps4OverlayBackend.hpp"
#include "platform/ps4/display/ingame/FramePlanHandoff.hpp"
#include "platform/ps4/game/FrameMailboxSink.hpp"
#include "platform/ps4/game/RuntimePresenterRegistration.hpp"
#include "platform/ps4/transport/RasterWire.h"
#include "ui/UiDrawList.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

using namespace Winshipping::Ps4::Ingame;

namespace {

RegisteredSurface surface() {
    RegisteredSurface result{};
    result.address = 0x200000;
    result.allocationBytes = 1920ull * 1088u * 4u;
    result.handle = 3;
    result.index = 1;
    result.generation = 7;
    result.registeredMask = 0b111;
    result.bufferCount = 3;
    result.width = 1920;
    result.height = 1080;
    result.pixelPitch = 1920;
    result.pixelFormat = ReferenceVideoOutFormat;
    result.tilingMode = 1;
    result.gpuMode = GpuMode::Base;
    return result;
}

FrameSnapshot snapshotOf(const FrameMailbox& mailbox) {
    FrameSnapshot result;
    assert(mailbox.trySnapshot(result));
    return result;
}

UploadedFrame uploadedFrom(const FrameSnapshot& snapshot, std::vector<std::uint8_t>& gpuCopy) {
    assert(snapshot.active && snapshot.frame);
    WinshippingPs4RasterHeader header{};
    assert(winshipping_ps4_validate_raster_frame(snapshot.frame->data(), snapshot.frame->size(), 0, &header) == WINSHIPPING_PS4_RASTER_NONE);
    gpuCopy.assign(snapshot.frame->begin() + sizeof(header), snapshot.frame->end());
    assert(gpuCopy.size() == header.pixelBytes);
    return {{0x2100000, gpuCopy.empty() ? 256u : static_cast<std::uint64_t>(gpuCopy.size()), 0, header.sequence}, snapshot.generation, snapshot.revision};
}

}

int main() {
    constexpr OverlayViewport viewport{1920, 1080};
    FrameMailbox mailbox;
    Winshipping::Ps4::Game::RuntimePresenterRegistration presenter;
    assert(presenter.configure(Winshipping::Ps4::Game::makeFrameMailboxSink(mailbox), viewport, false));
    assert(presenter.ready() && presenter.viewport().width == viewport.width);
    const auto sink = presenter.sink();
    assert(sink.open(sink.context, viewport));
    Winshipping::Ps4::Ps4OverlayBackend producer;
    assert(producer.start(viewport, sink.present, sink.context));
    const RegisteredSurface target = surface();
    FlipSubmission flip{3, 1, 7, 5, true};
    const std::vector<Unreal::PlayerBox> noPlayers;

    assert(prepareLatestFramePlan(mailbox, target, flip, {}).error == FramePlanHandoffError::NoFrame);
    Vancar::Ui::UiDrawList firstUi;
    firstUi.addFilledRectangle(100, 200, 17, 9, 0xFFFFFFFFu);
    assert(producer.submit(noPlayers, &firstUi, {}, {}, {}, nullptr));
    const FrameSnapshot first = snapshotOf(mailbox);
    std::vector<std::uint8_t> firstGpuCopy;
    const UploadedFrame firstUpload = uploadedFrom(first, firstGpuCopy);
    const FramePlanHandoffResult firstPlan = prepareLatestFramePlan(mailbox, target, flip, firstUpload);
    assert(firstPlan && framePlanStillCurrent(mailbox, firstPlan));
    assert(firstPlan.plan.plan.frameSequence == 1 && firstPlan.plan.plan.pixelBytes == firstGpuCopy.size());
    assert(firstPlan.plan.plan.osdXY == (100u | (200u << 16)) && firstPlan.plan.plan.osdWH == (17u | (9u << 16)));
    flip.completedGpuSerial = 6;
    assert(prepareLatestFramePlan(mailbox, target, flip, firstUpload));

    Vancar::Ui::UiDrawList secondUi;
    secondUi.addFilledRectangle(300, 400, 5, 7, 0xFF00FFFFu);
    assert(producer.submit(noPlayers, &secondUi, {}, {}, {}, nullptr));
    const FrameSnapshot second = snapshotOf(mailbox);
    assert(second.generation == first.generation && second.revision > first.revision);
    assert(prepareLatestFramePlan(mailbox, target, flip, firstUpload).error == FramePlanHandoffError::StaleUpload);
    assert(!framePlanStillCurrent(mailbox, firstPlan));
    const FramePlanHandoffResult pinnedFirst = preparePinnedFramePlan(mailbox, first, target, flip, firstUpload);
    assert(pinnedFirst && pinnedFirst.plan.plan.frameSequence == firstPlan.plan.plan.frameSequence);
    assert(framePlanGenerationStillActive(mailbox, pinnedFirst));
    std::vector<std::uint8_t> secondGpuCopy;
    const UploadedFrame secondUpload = uploadedFrom(second, secondGpuCopy);
    const FramePlanHandoffResult secondPlan = prepareLatestFramePlan(mailbox, target, flip, secondUpload);
    assert(secondPlan && secondPlan.plan.plan.frameSequence == 2 && secondPlan.plan.plan.pixelBytes == secondGpuCopy.size());
    flip.gnmFlip = false;
    const FramePlanHandoffResult wrongFlip = prepareLatestFramePlan(mailbox, target, flip, secondUpload);
    assert(wrongFlip.error == FramePlanHandoffError::PlanRejected && wrongFlip.plan.error == PlanError::WrongSubmission);
    flip.gnmFlip = true;

    producer.stop();
    sink.close(sink.context);
    assert(prepareLatestFramePlan(mailbox, target, flip, secondUpload).error == FramePlanHandoffError::Inactive);
    assert(!framePlanStillCurrent(mailbox, secondPlan));
    assert(!framePlanGenerationStillActive(mailbox, pinnedFirst));
    assert(preparePinnedFramePlan(mailbox, first, target, flip, firstUpload).error == FramePlanHandoffError::ChangedDuringPlan);
    assert(sink.open(sink.context, viewport));
    assert(producer.start(viewport, sink.present, sink.context));
    assert(producer.submit(noPlayers, &firstUi, {}, {}, {}, nullptr));
    const FrameSnapshot reopened = snapshotOf(mailbox);
    assert(reopened.generation > second.generation);
    assert(!framePlanGenerationStillActive(mailbox, pinnedFirst));
    assert(prepareLatestFramePlan(mailbox, target, flip, firstUpload).error == FramePlanHandoffError::StaleUpload);
    std::vector<std::uint8_t> reopenedGpuCopy;
    const UploadedFrame reopenedUpload = uploadedFrom(reopened, reopenedGpuCopy);
    assert(reopenedUpload.plane.frameSequence == firstUpload.plane.frameSequence);
    assert(prepareLatestFramePlan(mailbox, target, flip, reopenedUpload));

    assert(producer.clearFrame());
    const FrameSnapshot clear = snapshotOf(mailbox);
    std::vector<std::uint8_t> clearGpuCopy;
    const UploadedFrame clearUpload = uploadedFrom(clear, clearGpuCopy);
    const FramePlanHandoffResult clearPlan = prepareLatestFramePlan(mailbox, target, flip, clearUpload);
    assert(clearPlan.error == FramePlanHandoffError::PlanRejected && clearPlan.plan.error == PlanError::EmptyFrame);
    producer.stop();
    sink.close(sink.context);
}
