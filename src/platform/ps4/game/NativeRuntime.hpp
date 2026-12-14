#pragma once

#include "platform/ps4/display/ingame/FramePlanHandoff.hpp"
#include "platform/ps4/display/ingame/GnmFramePresenter.hpp"
#include "platform/ps4/game/NativeIngameConsumerEvidence.hpp"
#include "platform/ps4/game/NativeIngamePresenterLifetime.hpp"
#include "platform/ps4/game/RuntimeSession.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>

namespace Winshipping::Ps4::Game {

bool setNativeFrameSink(RuntimeFrameSink sink, OverlayViewport verifiedViewport);
bool configureNativeLoopbackFrameSink(OverlayViewport verifiedViewport);
bool configureNativeIngameFrameSink(OverlayViewport verifiedViewport);
// Publishes one guarded diagnostic raster into the configured in-game mailbox.
// It does not start scanning, submit GPU work, or authorize resource reuse.
bool stageNativeIngameDiagnosticFrame(const std::uint8_t* bytes, std::size_t length, OverlayViewport viewport);
void closeNativeIngameFrame();
bool trySnapshotNativeIngameFrame(Ingame::FrameSnapshot& output);
Ingame::FramePlanHandoffResult prepareNativeIngameFramePlan(const Ingame::RegisteredSurface& surface, const Ingame::FlipSubmission& submission, const Ingame::UploadedFrame& uploaded);
bool nativeIngameFramePlanStillCurrent(const Ingame::FramePlanHandoffResult& result);
bool configureNativeIngamePresenter(std::uint32_t slotCount, std::uint32_t generation);
// Pins the matching mailbox and presenter for the title process lifetime.
// Call before preparing any callback that can be reached from a game import.
NativeIngamePresenterOwnership retainNativeIngamePresenterForProcessLifetime();
// Accepts one process-lifetime source after the matching presenter is pinned.
// No source is installed by the default PRX or by frame-sink configuration.
bool bindNativeIngameConsumerEvidence(std::shared_ptr<const NativeIngameConsumerSource> source);
bool nativeIngameInitialDisplayReady();
Ingame::GnmFramePresentResult prepareNativeIntegratedFrame(const Ingame::GnmPresentRequest& request);
bool nativeIntegratedFrameStillCurrent(const Ingame::GnmPreparedPresent& prepared);
bool markNativeIntegratedSubmissionAttempted(const Ingame::GnmPreparedPresent& prepared);
bool cancelNativeIntegratedFrame(const Ingame::GnmPreparedPresent& prepared);
bool retireNativeIntegratedFrame(const Ingame::GnmPreparedPresent& prepared, std::uint64_t coherentCompletionLabel);
bool nativeIngamePresenterCanUnload();
Ingame::GnmPresenterMetrics nativeIngamePresenterMetrics();
enum class NativeRuntimeStartMode { Manual, Production, ShellUi };
int startNativeRuntime(NativeRuntimeStartMode mode = NativeRuntimeStartMode::Manual);
int stopNativeRuntime();
bool nativeRuntimeActive();

}
