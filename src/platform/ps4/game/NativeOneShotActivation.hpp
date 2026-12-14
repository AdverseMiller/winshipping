#pragma once

#include "platform/ps4/display/ingame/NativeIngameImportActivation.hpp"
#include "platform/ps4/game/NativeIngamePresenterLifetime.hpp"

#include <cstdint>

namespace Winshipping::Ps4::Game {

enum class NativeOneShotActivationMode : std::uint8_t { Diagnostic, ProductionRing };

// The caller must obtain ownership from retainNativeIngamePresenterForProcessLifetime()
// after configuring the in-game sink and presenter, then publish a nonempty
// raster frame before calling this opt-in entry. The GPU mode is independently
// verified by the caller; a guessed mode is not sufficient.
struct NativeOneShotActivationRequest {
    NativeIngamePresenterOwnership ownership{};
    Ingame::GpuMode verifiedGpuMode{Ingame::GpuMode::Unknown};
    Ingame::ShaderBundle shader{};
    std::uint32_t slot{};
    Ingame::GnmDescriptorPolicy descriptorPolicy{Ingame::GnmDescriptorPolicy::Conservative};
    // Opt-in Neo diagnostic only. Each frame has dedicated pinned GPU memory.
    std::uint32_t burstFrameCount{1u};
    std::uint32_t burstDelaySeconds{};
    // Opt-in production path: six full-viewport lease sets by default.
    // The renderer may recycle a set only after correlated flip completion.
    NativeOneShotActivationMode mode{NativeOneShotActivationMode::Diagnostic};
    std::uint32_t productionRingSlots{6u};
};

// The native entry supplies the OpenOrbis memory, publication, and import
// adapters. This form allows the same ordering and failure policy to be tested
// with inert host adapters.
struct NativeOneShotActivationOps {
    Ingame::GnmMemoryOps memory{};
    Ingame::GnmPublishOps publish{};
    Ingame::IngameImportInstallOps imports{};
    Ingame::NativeFlipEventOps flipEvents{};
};

enum class NativeOneShotActivationError : std::uint8_t { NotAttempted, None, AlreadyAttempted, InvalidOwnership, MissingStagedFrame, InvalidRequest, ResourceAcquireFailed, VideoOutPreparationFailed, GnmPreparationFailed, StagedFrameChanged, ImportInstallationFailed, CompletionThreadFailed };

struct NativeOneShotActivationReport {
    NativeOneShotActivationError error{NativeOneShotActivationError::NotAttempted};
    Ingame::GnmMemoryError resourceError{Ingame::GnmMemoryError::None};
    Ingame::IngameImportInstallReport imports{};
    std::uint64_t stagedFrameSequence{};
    bool ownerPinned{};
    bool gnmPrepared{};
    explicit operator bool() const { return error == NativeOneShotActivationError::None; }
};

// Both calls are process-wide one shot attempts. No callback is installed by
// normal PRX startup. After preparation, all ownership and the final report
// remain retained until process exit, including partial import installations.
NativeOneShotActivationReport activateNativeIngameOneShot(const NativeOneShotActivationRequest& request, NativeOneShotActivationOps ops);
NativeOneShotActivationReport activateNativeIngameOneShotNative(const NativeOneShotActivationRequest& request);
NativeOneShotActivationReport snapshotNativeIngameOneShotActivation();

}
