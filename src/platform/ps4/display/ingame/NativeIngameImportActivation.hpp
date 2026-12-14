#pragma once

#include "platform/ps4/display/ingame/NativeIntegratedGnmCallback.hpp"
#include "platform/ps4/display/ingame/NativePassiveVideoOutCallback.hpp"
#include "platform/ps4/display/ingame/OneShotRelroInstall.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>

namespace Winshipping::Ps4::Ingame {

struct IngameImportInstallOps {
    void* context{};
    bool (*sameProcess)(void*, const PassiveImportSnapshot&){};
    OneShotRelroResult (*install)(void*, const PassiveImportSnapshot&){};
    bool (*installed)(void*, const PassiveImportSnapshot&) noexcept{};
};

enum class IngameImportInstallError { None, InvalidSetup, MissingGnm, AlreadyAttempted, UnloadApproved, ProcessChanged, VideoOutInstallFailed, VideoOutVerificationFailed, GnmInstallFailed, GnmVerificationFailed };

struct IngameImportInstallReport {
    IngameImportInstallError error{IngameImportInstallError::InvalidSetup};
    std::array<OneShotRelroResult, 4> transactions{};
    std::uint32_t attemptedSlots{};
    bool callbackMayBeReferenced{};
    bool pageMayBeWritable{};
    bool compositorInstalled{};
    explicit operator bool() const { return error == IngameImportInstallError::None; }
};

// Coordinates one process-lifetime installation. Failure after the first slot
// is not rolled back: an in-flight callback may still refer to this PRX. The
// GNM slot is installed last, only after every VideoOut observer verifies.
// No default caller creates or installs this candidate.
class NativeIngameImportActivation final : public std::enable_shared_from_this<NativeIngameImportActivation> {
public:
    static std::shared_ptr<NativeIngameImportActivation> create(GpuMode verifiedGpuMode, std::shared_ptr<VideoOutRegistrationTracker> tracker, IngameImportInstallOps ops, NativePassiveVideoOutImports& output);
    bool prepareAndBindGnm(NativeIntegratedGnmSetup setup, PassiveImportSnapshot& output);
    NativeVideoOutInstallationGate videoOutGate();
    IngameImportInstallReport installOnce();
    bool videoOutSlotsInstalled() const noexcept;
    bool compositorInstalled() const noexcept;
    std::uint64_t sequence() const noexcept;

private:
    enum class State : std::uint8_t { Prepared, Bound, Installing, VideoOutReady, Installed, Incomplete };
    NativeIngameImportActivation(const NativePassiveVideoOutImports& videoOut, std::shared_ptr<VideoOutRegistrationTracker> tracker, IngameImportInstallOps ops);
    static bool gateCallback(void* context) noexcept;
    static bool quickReadyCallback(void* context) noexcept;
    static std::uint64_t gateSequenceCallback(void* context) noexcept;
    bool verifyVideoOut() const noexcept;

    const NativePassiveVideoOutImports videoOut_;
    const std::shared_ptr<VideoOutRegistrationTracker> tracker_;
    const IngameImportInstallOps ops_;
    PassiveImportSnapshot gnm_{};
    mutable std::mutex mutex_;
    std::atomic<State> state_{State::Prepared};
    std::atomic<std::uint64_t> sequence_{2u};
};

// Native OpenOrbis adapter for the coordinator. It uses the existing one-shot
// RELRO transaction and protected slot/map reads. This does not establish an
// external mapping-generation lock or a trustworthy GPU completion source.
IngameImportInstallOps makeNativeIngameImportInstallOps();

}
