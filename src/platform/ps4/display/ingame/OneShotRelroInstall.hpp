#pragma once

#include "platform/ps4/display/ingame/PassiveImportInspection.hpp"

#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {

struct OneShotRelroOps {
    void* context{};
    bool (*read)(void*, std::uint64_t, void*, std::size_t){};
    bool (*query)(void*, std::uint64_t, ImportRegion&){};
    bool (*protect)(void*, std::uint64_t, std::size_t, std::uint32_t){};
    // True means exactly one expected-to-callback swap occurred. False means no swap occurred.
    bool (*compareExchange)(void*, std::uint64_t, std::uint64_t, std::uint64_t){};
};

enum class OneShotRelroError {
    None,
    InvalidInput,
    SnapshotChanged,
    PermissionDenied,
    PermissionUnverified,
    SlotChanged,
    InstalledPermissionUnverified,
    InstalledSlotChanged,
};

struct OneShotRelroResult {
    OneShotRelroError error{OneShotRelroError::InvalidInput};
    // Once true, the caller must retain the callback PRX until process exit,
    // including when a later protection or pointer verification fails.
    bool callbackMayBeReferenced{};
    // Conservative when the final page protection cannot be verified.
    bool pageMayBeWritable{};
    explicit operator bool() const { return error == OneShotRelroError::None; }
};

// Offline candidate for one process-lifetime installation. The snapshot must come from
// inspectPassiveImport immediately before this call. A successful swap permanently pins
// the callback PRX until process exit; this API deliberately has no restore or unload path.
// Queries do not serialize against concurrent map/protection changes or prove that the
// eboot mapping was not replaced between samples. Do not activate from offline tests alone.
OneShotRelroResult installOneShotRelro(const PassiveImportSnapshot& snapshot, std::uint64_t pageSize, OneShotRelroOps ops);

}
