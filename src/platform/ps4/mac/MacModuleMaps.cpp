#include "platform/ps4/mac/MacModuleMaps.hpp"

#include <orbis/Net.h>
#include <orbis/libkernel.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <limits>

namespace Winshipping::Ps4::Mac {
namespace {

constexpr std::uintptr_t FirstUserAddress = 0x10000u;
constexpr std::uintptr_t LastUserAddress = 0x0000800000000000ull;
constexpr std::size_t MaximumMappings = 8192u;
constexpr std::size_t MaximumEbootMappings = 64u;
constexpr std::size_t MaximumRxSegments = 32u;
constexpr std::size_t MaximumScanBytes = WINSHIPPING_MAC_SLOT_MAX_SCAN_BYTES;
constexpr char EbootName[] = "executable";
constexpr char EosName[] = "eossdk-ps4-shipping.prx";
constexpr char NetName[] = "libSceNet.sprx";

// Fingerprint observed from libSceNet on the current PS4 firmware; fail closed after a firmware update.
constexpr std::array<std::uint8_t, 32> GetterFingerprint{{0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53, 0x50, 0x83, 0x3d, 0xef, 0x88, 0x03, 0x00, 0x00, 0x74, 0x4d, 0x41, 0x89, 0xf6, 0x49, 0x89, 0xff, 0xe8, 0x62, 0x6d, 0x00, 0x00, 0x48, 0x39}};

struct Mapping {
    std::uintptr_t begin{};
    std::uintptr_t end{};
    std::uint32_t cpuProtection{};
    char name[33]{};
};

bool exactName(const char* actual, const char* expected) { return std::strcmp(actual, expected) == 0; }

PinnedHookValidation queryMappingStatus(std::uintptr_t address, Mapping& mapping) {
    OrbisKernelVirtualQueryInfo query{};
    if (sceKernelVirtualQuery(reinterpret_cast<const void*>(address), 0, &query, sizeof(query)) < 0) return PinnedHookValidation::Unavailable;
    const auto begin = reinterpret_cast<std::uintptr_t>(query.unk01);
    const auto end = reinterpret_cast<std::uintptr_t>(query.unk02);
    if (begin < FirstUserAddress || begin >= end || end > LastUserAddress || address < begin || address >= end) return PinnedHookValidation::Unavailable;
    void* protectionBegin{};
    void* protectionEnd{};
    std::int32_t protection{};
    if (sceKernelQueryMemoryProtection(reinterpret_cast<void*>(begin), &protectionBegin, &protectionEnd, &protection) != 0) return PinnedHookValidation::Unavailable;
    if (reinterpret_cast<std::uintptr_t>(protectionBegin) > begin || reinterpret_cast<std::uintptr_t>(protectionEnd) < end) return PinnedHookValidation::Unavailable;
    mapping.begin = begin;
    mapping.end = end;
    mapping.cpuProtection = static_cast<std::uint32_t>(protection) & (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_WRITE | ORBIS_KERNEL_PROT_CPU_EXEC);
    std::memcpy(mapping.name, query.name, sizeof(query.name));
    mapping.name[sizeof(query.name)] = '\0';
    return PinnedHookValidation::Valid;
}

bool queryMapping(std::uintptr_t address, Mapping& mapping) { return queryMappingStatus(address, mapping) == PinnedHookValidation::Valid; }

bool readableRange(std::uintptr_t address, std::size_t length, bool executable, const char* expectedName = nullptr) {
    if (address < FirstUserAddress || length == 0 || address > std::numeric_limits<std::uintptr_t>::max() - length) return false;
    Mapping mapping{};
    if (!queryMapping(address, mapping) || address + length > mapping.end) return false;
    if (expectedName && !exactName(mapping.name, expectedName)) return false;
    if ((mapping.cpuProtection & ORBIS_KERNEL_PROT_CPU_READ) == 0) return false;
    return !executable || (mapping.cpuProtection & ORBIS_KERNEL_PROT_CPU_EXEC) != 0;
}

bool getterFingerprintMatches(std::uintptr_t getter) {
    Mapping mapping{};
    return queryMapping(getter, mapping) && exactName(mapping.name, NetName) && mapping.cpuProtection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC) && mapping.end - getter >= GetterFingerprint.size() && std::memcmp(reinterpret_cast<const void*>(getter), GetterFingerprint.data(), GetterFingerprint.size()) == 0;
}

bool addMapping(ModuleMappings& module, const Mapping& mapping, std::size_t& totalReadOnlyBytes, bool& rxGap) {
    if (mapping.cpuProtection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)) {
        if (module.rxEnd && module.rxEnd != mapping.begin) rxGap = true;
        if (!module.rxBegin || mapping.begin < module.rxBegin) module.rxBegin = mapping.begin;
        if (mapping.end > module.rxEnd) module.rxEnd = mapping.end;
        if (!module.imageBase || mapping.begin < module.imageBase) module.imageBase = mapping.begin;
    }
    if (mapping.cpuProtection != ORBIS_KERNEL_PROT_CPU_READ) return true;
    const std::size_t size = mapping.end - mapping.begin;
    if (size > MaximumScanBytes - totalReadOnlyBytes || module.readOnlyCount >= module.readOnly.size()) return false;
    module.readOnly[module.readOnlyCount++] = WinshippingMacSlotRegion{mapping.begin, size};
    totalReadOnlyBytes += size;
    return true;
}

bool moduleStillMapped(const ModuleMappings& module, const char* expectedName) {
    if (!module.imageBase || module.imageBase != module.rxBegin || module.rxBegin >= module.rxEnd || !module.readOnlyCount || module.readOnlyCount > module.readOnly.size()) return false;
    std::uintptr_t cursor = module.rxBegin;
    for (std::size_t index = 0; cursor < module.rxEnd && index < MaximumRxSegments; ++index) {
        Mapping mapping{};
        if (!queryMapping(cursor, mapping) || mapping.begin != cursor || mapping.end > module.rxEnd || mapping.cpuProtection != (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC) || !exactName(mapping.name, expectedName)) return false;
        cursor = mapping.end;
    }
    if (cursor != module.rxEnd) return false;
    for (std::size_t index = 0; index < module.readOnlyCount; ++index) {
        const WinshippingMacSlotRegion& region = module.readOnly[index];
        Mapping mapping{};
        if (!region.begin || !region.size || !queryMapping(region.begin, mapping) || mapping.begin != region.begin || mapping.end - mapping.begin != region.size || mapping.cpuProtection != ORBIS_KERNEL_PROT_CPU_READ || !exactName(mapping.name, expectedName)) return false;
    }
    return true;
}

bool decodeImportJump(std::uintptr_t address, std::uintptr_t& target) {
    if (!readableRange(address, 10, true)) return false;
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(address);
    std::size_t prefix = 0;
    if (std::memcmp(bytes, "\xf3\x0f\x1e\xfa", 4) == 0) prefix = 4;
    std::int32_t displacement{};
    if (bytes[prefix] == 0xff && bytes[prefix + 1] == 0x25) {
        std::memcpy(&displacement, bytes + prefix + 2, sizeof(displacement));
        const std::uintptr_t slot = address + prefix + 6 + static_cast<std::intptr_t>(displacement);
        if (!readableRange(slot, sizeof(target), false)) return false;
        std::memcpy(&target, reinterpret_cast<const void*>(slot), sizeof(target));
        return target != 0;
    }
    if (bytes[prefix] == 0xe9) {
        std::memcpy(&displacement, bytes + prefix + 1, sizeof(displacement));
        target = address + prefix + 5 + static_cast<std::intptr_t>(displacement);
        return target != 0;
    }
    return false;
}

std::uintptr_t validatedGetter() {
    std::uintptr_t candidate = reinterpret_cast<std::uintptr_t>(&sceNetGetMacAddress);
    for (unsigned depth = 0; depth < 3; ++depth) {
        Mapping mapping{};
        if (!queryMapping(candidate, mapping) || (mapping.cpuProtection & (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)) != (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)) return 0;
        if (exactName(mapping.name, NetName)) {
            return getterFingerprintMatches(candidate) ? candidate : 0;
        }
        std::uintptr_t next{};
        if (!decodeImportJump(candidate, next) || next == candidate) return 0;
        candidate = next;
    }
    return 0;
}

}

static MapDiscoveryStatus discoverMappings(std::uintptr_t verifiedEbootBase, ModuleLayout& output, bool includeEos) {
    output = {};
    if (verifiedEbootBase < FirstUserAddress || (verifiedEbootBase & 0xfffu) != 0) return MapDiscoveryStatus::InvalidEboot;
    Mapping ebootStart{};
    if (!queryMapping(verifiedEbootBase, ebootStart) || ebootStart.begin != verifiedEbootBase || !exactName(ebootStart.name, EbootName) || ebootStart.cpuProtection != (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)) return MapDiscoveryStatus::InvalidEboot;

    std::size_t totalReadOnlyBytes{};
    std::uintptr_t cursor = FirstUserAddress;
    bool completed = false;
    bool eosSeen = false;
    bool ebootRxGap = false;
    bool eosRxGap = false;
    for (std::size_t count = 0; count < MaximumMappings; ++count) {
        OrbisKernelVirtualQueryInfo query{};
        if (sceKernelVirtualQuery(reinterpret_cast<const void*>(cursor), 1, &query, sizeof(query)) < 0) { completed = true; break; }
        const auto begin = reinterpret_cast<std::uintptr_t>(query.unk01);
        const auto end = reinterpret_cast<std::uintptr_t>(query.unk02);
        if (begin < FirstUserAddress || begin >= end || end > LastUserAddress || end <= cursor) return MapDiscoveryStatus::InvalidMapping;
        cursor = end;
        const bool eboot = std::strncmp(query.name, EbootName, sizeof(query.name)) == 0;
        const bool eos = includeEos && std::strncmp(query.name, EosName, sizeof(query.name)) == 0;
        if (!eboot && !eos) continue;
        Mapping mapping{};
        if (!queryMapping(begin, mapping) || mapping.begin != begin || mapping.end != end) return MapDiscoveryStatus::InvalidMapping;
        if (eos) eosSeen = true;
        if (!addMapping(eboot ? output.eboot : output.eos, mapping, totalReadOnlyBytes, eboot ? ebootRxGap : eosRxGap)) return MapDiscoveryStatus::ScanLimit;
    }
    if (!completed) return MapDiscoveryStatus::EnumerationLimit;
    if (ebootRxGap || eosRxGap) return MapDiscoveryStatus::InvalidMapping;
    if (output.eboot.imageBase != verifiedEbootBase || !moduleStillMapped(output.eboot, EbootName)) return MapDiscoveryStatus::InvalidEboot;
    output.getter = validatedGetter();
    if (!output.getter) return MapDiscoveryStatus::GetterMismatch;
    if (!eosSeen) return MapDiscoveryStatus::EosAbsent;
    if (!output.eos.imageBase || !output.eos.rxEnd || !output.eos.readOnlyCount) return MapDiscoveryStatus::EosAbsent;
    if (!eosMappingsStillCurrent(output.eos)) return MapDiscoveryStatus::InvalidMapping;
    return MapDiscoveryStatus::Ready;
}

MapDiscoveryStatus discoverModuleMappings(std::uintptr_t verifiedEbootBase, ModuleLayout& output) { return discoverMappings(verifiedEbootBase, output, true); }

MapDiscoveryStatus discoverEbootMappings(std::uintptr_t verifiedEbootBase, ModuleLayout& output) {
    output = {};
    if (verifiedEbootBase < FirstUserAddress || (verifiedEbootBase & 0xfffu) != 0) return MapDiscoveryStatus::InvalidEboot;
    Mapping start{};
    if (!queryMapping(verifiedEbootBase, start) || start.begin != verifiedEbootBase || !exactName(start.name, EbootName) || start.cpuProtection != (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)) return MapDiscoveryStatus::InvalidEboot;
    std::size_t totalReadOnlyBytes{};
    bool rxGap{};
    bool writableSeen{};
    std::uintptr_t cursor = verifiedEbootBase;
    bool completed{};
    for (std::size_t count = 0; count < MaximumEbootMappings; ++count) {
        OrbisKernelVirtualQueryInfo query{};
        if (sceKernelVirtualQuery(reinterpret_cast<const void*>(cursor), count == 0 ? 0 : 1, &query, sizeof(query)) < 0) return MapDiscoveryStatus::EnumerationLimit;
        const auto begin = reinterpret_cast<std::uintptr_t>(query.unk01);
        const auto end = reinterpret_cast<std::uintptr_t>(query.unk02);
        if (begin < cursor || begin >= end || end > LastUserAddress) return MapDiscoveryStatus::InvalidMapping;
        if (std::strncmp(query.name, EbootName, sizeof(query.name)) != 0) { completed = true; break; }
        Mapping mapping{};
        if (!queryMapping(begin, mapping) || mapping.begin != begin || mapping.end != end) return MapDiscoveryStatus::InvalidMapping;
        if (!addMapping(output.eboot, mapping, totalReadOnlyBytes, rxGap)) return MapDiscoveryStatus::ScanLimit;
        if (mapping.cpuProtection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_WRITE)) writableSeen = true;
        cursor = end;
    }
    if (!completed) return MapDiscoveryStatus::EnumerationLimit;
    if (rxGap || !writableSeen) return MapDiscoveryStatus::InvalidMapping;
    if (output.eboot.imageBase != verifiedEbootBase || !moduleStillMapped(output.eboot, EbootName)) return MapDiscoveryStatus::InvalidEboot;
    output.getter = validatedGetter();
    return output.getter ? MapDiscoveryStatus::EosAbsent : MapDiscoveryStatus::GetterMismatch;
}

PinnedHookValidationResult validatePinnedEbootHookDetailed(std::uintptr_t verifiedCurrentTitleBase, const EbootHookWitness& witness) {
    using Reason = PinnedHookMismatchReason;
    if (verifiedCurrentTitleBase != witness.imageBase || witness.imageBase < FirstUserAddress || (witness.imageBase & 0xfffu) != 0) return {PinnedHookValidation::Mismatch, Reason::TitleBase};
    if (witness.rxEnd <= witness.imageBase || witness.rxEnd > LastUserAddress) return {PinnedHookValidation::Mismatch, Reason::RxWitness};
    if (witness.slotRegionEnd <= witness.slotRegionBegin || witness.slotRegionEnd > LastUserAddress || witness.slotRegionEnd - witness.slotRegionBegin < sizeof(std::uintptr_t) || witness.slotAddress < witness.slotRegionBegin || witness.slotAddress > witness.slotRegionEnd - sizeof(std::uintptr_t) || (witness.slotAddress & (sizeof(std::uintptr_t) - 1u))) return {PinnedHookValidation::Mismatch, Reason::SlotWitness};
    if (!witness.getter || !witness.callback || witness.getter == witness.callback) return {PinnedHookValidation::Mismatch, Reason::TargetWitness};
    bool unavailable{};
    bool writableSlotTransient{};
    std::uintptr_t cursor = witness.imageBase;
    for (std::size_t count = 0; cursor < witness.rxEnd && count < MaximumRxSegments; ++count) {
        Mapping mapping{};
        const PinnedHookValidation result = queryMappingStatus(cursor, mapping);
        if (result == PinnedHookValidation::Mismatch) return {result, Reason::QueryMismatch};
        if (result == PinnedHookValidation::Unavailable) { unavailable = true; break; }
        if (mapping.begin != cursor || mapping.end > witness.rxEnd) { unavailable = true; break; }
        if (mapping.cpuProtection != (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)) return {PinnedHookValidation::Mismatch, Reason::RxProtection};
        if (!exactName(mapping.name, EbootName)) return {PinnedHookValidation::Mismatch, Reason::RxName};
        cursor = mapping.end;
    }
    if (cursor != witness.rxEnd) unavailable = true;
    Mapping slot{};
    const PinnedHookValidation slotResult = queryMappingStatus(witness.slotAddress, slot);
    if (slotResult == PinnedHookValidation::Mismatch) return {slotResult, Reason::QueryMismatch};
    if (slotResult == PinnedHookValidation::Unavailable) unavailable = true;
    else {
        if (slot.begin < witness.slotRegionBegin || slot.end > witness.slotRegionEnd || slot.end - witness.slotAddress < sizeof(std::uintptr_t)) return {PinnedHookValidation::Mismatch, Reason::SlotRegion};
        if (!exactName(slot.name, EbootName)) return {PinnedHookValidation::Mismatch, Reason::SlotName};
        if (slot.cpuProtection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_WRITE)) { unavailable = true; writableSlotTransient = true; }
        else if (slot.cpuProtection != ORBIS_KERNEL_PROT_CPU_READ) return {PinnedHookValidation::Mismatch, Reason::SlotProtection};
        if (__atomic_load_n(reinterpret_cast<const std::uintptr_t*>(witness.slotAddress), __ATOMIC_ACQUIRE) != witness.callback) return {PinnedHookValidation::Mismatch, Reason::SlotValue};
    }
    Mapping getter{};
    const PinnedHookValidation getterResult = queryMappingStatus(witness.getter, getter);
    if (getterResult == PinnedHookValidation::Mismatch) return {getterResult, Reason::QueryMismatch};
    if (getterResult == PinnedHookValidation::Unavailable) unavailable = true;
    else {
        if (!exactName(getter.name, NetName)) return {PinnedHookValidation::Mismatch, Reason::GetterName};
        if (getter.cpuProtection != (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)) return {PinnedHookValidation::Mismatch, Reason::GetterProtection};
        if (getter.end - witness.getter < GetterFingerprint.size()) return {PinnedHookValidation::Mismatch, Reason::GetterExtent};
        if (std::memcmp(reinterpret_cast<const void*>(witness.getter), GetterFingerprint.data(), GetterFingerprint.size()) != 0) return {PinnedHookValidation::Mismatch, Reason::GetterFingerprint};
    }
    Mapping callback{};
    const PinnedHookValidation callbackResult = queryMappingStatus(witness.callback, callback);
    if (callbackResult == PinnedHookValidation::Mismatch) return {callbackResult, Reason::QueryMismatch};
    if (callbackResult == PinnedHookValidation::Unavailable) unavailable = true;
    else {
        if (callback.end - witness.callback < 1) return {PinnedHookValidation::Mismatch, Reason::CallbackExtent};
        if ((callback.cpuProtection & (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)) != (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)) return {PinnedHookValidation::Mismatch, Reason::CallbackProtection};
    }
    return {unavailable ? PinnedHookValidation::Unavailable : PinnedHookValidation::Valid, Reason::None, writableSlotTransient};
}

PinnedHookValidation validatePinnedEbootHookStatus(std::uintptr_t verifiedCurrentTitleBase, const EbootHookWitness& witness) { return validatePinnedEbootHookDetailed(verifiedCurrentTitleBase, witness).status; }

bool validatePinnedEbootHook(std::uintptr_t verifiedCurrentTitleBase, const EbootHookWitness& witness) { return validatePinnedEbootHookStatus(verifiedCurrentTitleBase, witness) == PinnedHookValidation::Valid; }

bool pinnedHookValidationWithinGrace(PinnedHookValidation validation, std::uint64_t now, std::uint64_t frequency, std::uint64_t& firstUnavailableTick) {
    if (validation == PinnedHookValidation::Valid) { firstUnavailableTick = 0; return true; }
    if (validation == PinnedHookValidation::Mismatch) { firstUnavailableTick = 0; return false; }
    if (frequency < 1000000 || frequency > 100000000000ULL || !now) return false;
    if (!firstUnavailableTick) firstUnavailableTick = now;
    return now >= firstUnavailableTick && now - firstUnavailableTick < frequency * 20u;
}

bool eosMappingsStillCurrent(const ModuleMappings& eos) { return moduleStillMapped(eos, EosName); }

}
