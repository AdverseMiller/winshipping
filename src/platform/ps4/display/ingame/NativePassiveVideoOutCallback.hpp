#pragma once

#include "platform/ps4/display/ingame/NativePassiveImportInspection.hpp"
#include "platform/ps4/display/ingame/VideoOutRegistrationTracker.hpp"

#include <atomic>
#include <cstdint>
#include <memory>

namespace Winshipping::Ps4::Ingame {

struct NativePassiveVideoOutImports {
    PassiveImportSnapshot registration{};
    PassiveImportSnapshot unregistration{};
    PassiveImportSnapshot closure{};
};

enum class NativeVideoOutPreparationStage : std::uint8_t { NotAttempted, InvalidSetup, Busy, RegisterInspection, UnregisterInspection, CloseInspection, RegisterUnregisterMismatch, RegisterCloseMismatch, UnregisterCloseMismatch, Prepared };

constexpr std::uint32_t encodeNativeVideoOutPreparationDiagnostic(NativeVideoOutPreparationStage stage, NativePassiveImportDiagnostic diagnostic = {}) { return static_cast<std::uint32_t>(stage) | (static_cast<std::uint32_t>(diagnostic.inspection) << 8u) | (static_cast<std::uint32_t>(diagnostic.native) << 16u); }

// Prepares three process-lifetime, read-only callback targets for the exact game
// imports. The GPU mode must have been verified independently by the caller.
// No import slot is changed here. A separate installer must never install only
// part of this callback set and then use the tracker to authorize a compositor.
bool prepareNativePassiveVideoOutCallbacks(GpuMode verifiedGpuMode, NativePassiveVideoOutImports& output);
// The supplied tracker is retained for the process lifetime and can be shared
// with the integrated GNM callback. Binding is immutable after preparation.
bool prepareNativePassiveVideoOutCallbacks(GpuMode verifiedGpuMode, std::shared_ptr<VideoOutRegistrationTracker> tracker, NativePassiveVideoOutImports& output);

// Diagnostic snapshot only: concurrent registration can invalidate it. This
// does not authorize a GPU write.
bool tryNativePassiveVideoOutDiagnosticSnapshot(std::uint32_t handle, std::uint32_t index, RegisteredSurface& output);

}

// Read-only diagnostic data for a loaded PRX. Low byte is the preparation
// stage; the next two bytes are PassiveImportFailure and NativePassiveImportFailure.
extern "C" std::atomic<std::uint32_t> winshipping_ps4_videoout_prep_diagnostic;

extern "C" std::int32_t winshipping_ps4_passive_videoout_register(std::int32_t handle, std::int32_t startIndex, void* const* addresses, std::int32_t count, const OrbisVideoOutBufferAttribute* attributes);
extern "C" std::int32_t winshipping_ps4_passive_videoout_unregister(std::int32_t handle, int group);
extern "C" std::int32_t winshipping_ps4_passive_videoout_close(std::int32_t handle);
