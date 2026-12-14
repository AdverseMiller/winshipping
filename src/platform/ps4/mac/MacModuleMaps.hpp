#pragma once

#include "platform/ps4/mac/MacSlotResolver.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Mac {

struct ModuleMappings {
    std::uintptr_t imageBase{};
    std::uintptr_t rxBegin{};
    std::uintptr_t rxEnd{};
    std::array<WinshippingMacSlotRegion, WINSHIPPING_MAC_SLOT_MAX_REGIONS> readOnly{};
    std::size_t readOnlyCount{};
};

struct ModuleLayout {
    ModuleMappings eboot{};
    ModuleMappings eos{};
    std::uintptr_t getter{};
};

struct EbootHookWitness {
    std::uintptr_t imageBase{};
    std::uintptr_t rxEnd{};
    std::uintptr_t slotRegionBegin{};
    std::uintptr_t slotRegionEnd{};
    std::uintptr_t slotAddress{};
    std::uintptr_t getter{};
    std::uintptr_t callback{};
};

enum class MapDiscoveryStatus : std::uint8_t {
    Ready,
    EosAbsent,
    InvalidEboot,
    InvalidMapping,
    EnumerationLimit,
    ScanLimit,
    GetterMismatch
};

enum class PinnedHookValidation : std::uint8_t {
    Valid,
    Unavailable,
    Mismatch
};

enum class PinnedHookMismatchReason : std::uint32_t {
    None = 0,
    TitleBase = 1,
    RxWitness = 2,
    SlotWitness = 3,
    TargetWitness = 4,
    RxProtection = 5,
    RxName = 6,
    SlotRegion = 7,
    SlotProtection = 8,
    SlotName = 9,
    SlotValue = 10,
    GetterName = 11,
    GetterProtection = 12,
    GetterExtent = 13,
    GetterFingerprint = 14,
    CallbackProtection = 15,
    CallbackExtent = 16,
    CurrentLayout = 17,
    QueryMismatch = 18
};

struct PinnedHookValidationResult {
    PinnedHookValidation status{};
    PinnedHookMismatchReason mismatchReason{};
    bool writableSlotTransient{};
};

// The caller must obtain verifiedEbootBase from title-validated GoldHEN proc_info.
// EosAbsent still provides a verified eboot and getter for a retry after EOS loads.
MapDiscoveryStatus discoverModuleMappings(std::uintptr_t verifiedEbootBase, ModuleLayout& output);
MapDiscoveryStatus discoverEbootMappings(std::uintptr_t verifiedEbootBase, ModuleLayout& output);
bool validatePinnedEbootHook(std::uintptr_t verifiedCurrentTitleBase, const EbootHookWitness& witness);
PinnedHookValidation validatePinnedEbootHookStatus(std::uintptr_t verifiedCurrentTitleBase, const EbootHookWitness& witness);
PinnedHookValidationResult validatePinnedEbootHookDetailed(std::uintptr_t verifiedCurrentTitleBase, const EbootHookWitness& witness);
bool pinnedHookValidationWithinGrace(PinnedHookValidation validation, std::uint64_t now, std::uint64_t frequency, std::uint64_t& firstUnavailableTick);
bool eosMappingsStillCurrent(const ModuleMappings& eos);

}
