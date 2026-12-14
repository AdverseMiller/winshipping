#include "platform/ps4/mac/MacModuleMaps.hpp"

#include <orbis/Net.h>
#include <orbis/libkernel.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>

using Winshipping::Ps4::Mac::MapDiscoveryStatus;
using Winshipping::Ps4::Mac::ModuleLayout;
using Winshipping::Ps4::Mac::EbootHookWitness;
using Winshipping::Ps4::Mac::PinnedHookValidation;
using Winshipping::Ps4::Mac::PinnedHookMismatchReason;

namespace {

alignas(16384) std::array<std::uint8_t, 16 * 4096> titlePages{};

struct FakeMap {
    std::uintptr_t begin{};
    std::uintptr_t end{};
    std::int32_t protection{};
    const char* name{};
    bool unstable{};
};

std::array<FakeMap, 7> maps{};
bool corruptUnrelatedMap{};
std::uintptr_t failNextAt{};
std::uintptr_t transientQueryAt{};
unsigned transientQueryFailures{};
std::uintptr_t transientProtectionAt{};
unsigned transientProtectionFailures{};
std::uintptr_t malformedMapAt{};

const FakeMap* containing(std::uintptr_t address) {
    for (const FakeMap& map : maps) {
        if (map.begin <= address && address < map.end) return &map;
    }
    return nullptr;
}

}

extern "C" __attribute__((naked)) std::int32_t sceNetGetMacAddress(OrbisNetEtherAddr*, std::int32_t) {
    __asm__ volatile(".byte 0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x53,0x50,0x83,0x3d,0xef,0x88,0x03,0x00,0x00,0x74,0x4d,0x41,0x89,0xf6,0x49,0x89,0xff,0xe8,0x62,0x6d,0x00,0x00,0x48,0x39,0xc3");
}

extern "C" std::int32_t sceKernelVirtualQuery(const void* address, std::int32_t flags, OrbisKernelVirtualQueryInfo* info, std::size_t size) {
    if (size != sizeof(*info)) return -1;
    const std::uintptr_t target = reinterpret_cast<std::uintptr_t>(address);
    if (flags == 1 && target == failNextAt) return -1;
    if (flags == 0 && target == transientQueryAt && transientQueryFailures) { --transientQueryFailures; return -1; }
    const FakeMap* found{};
    for (const FakeMap& map : maps) {
        if ((flags == 0 && map.begin <= target && target < map.end) || (flags == 1 && target < map.end)) { found = &map; break; }
    }
    if (!found) return -1;
    std::memset(info, 0, sizeof(*info));
    info->unk01 = reinterpret_cast<void*>(found->begin);
    info->unk02 = reinterpret_cast<void*>((corruptUnrelatedMap && found->unstable) || found->begin == malformedMapAt ? found->begin : found->end);
    std::strncpy(info->name, found->name, sizeof(info->name) - 1);
    return 0;
}

extern "C" std::int32_t sceKernelQueryMemoryProtection(void* address, void** begin, void** end, std::int32_t* protection) {
    if (reinterpret_cast<std::uintptr_t>(address) == transientProtectionAt && transientProtectionFailures) { --transientProtectionFailures; return -1; }
    const FakeMap* map = containing(reinterpret_cast<std::uintptr_t>(address));
    if (!map) return -1;
    *begin = reinterpret_cast<void*>(map->begin);
    *end = reinterpret_cast<void*>(map->end);
    *protection = map->protection;
    return 0;
}

int main() {
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(titlePages.data());
    const std::uintptr_t getter = reinterpret_cast<std::uintptr_t>(&sceNetGetMacAddress);
    const std::uintptr_t callback = getter + 1;
    const std::uintptr_t slotAddress = base + 4096 + 0x100;
    const std::uintptr_t netPage = getter & ~static_cast<std::uintptr_t>(4095);
    maps = {{{0x10000u, 0x11000u, 3, "unstable", true}, {base, base + 4096, 5, "executable", false}, {base + 4096, base + 8192, 1, "executable", false}, {base + 8192, base + 12288, 3, "executable", false}, {base + 12288, base + 16384, 3, "unrelated", false}, {base + 16384, base + 20480, 3, "unrelated", false}, {netPage, netPage + 4096, 5, "libSceNet.sprx", false}}};
    std::sort(maps.begin(), maps.end(), [](const FakeMap& left, const FakeMap& right) { return left.begin < right.begin; });
    std::memcpy(reinterpret_cast<void*>(slotAddress), &callback, sizeof(callback));
    const EbootHookWitness witness{base, base + 4096, base + 4096, base + 8192, slotAddress, getter, callback};

    ModuleLayout layout{};
    const auto baseline = Winshipping::Ps4::Mac::discoverModuleMappings(base, layout);
    if (baseline != MapDiscoveryStatus::EosAbsent) std::fprintf(stderr, "baseline discovery=%u\n", static_cast<unsigned>(baseline));
    assert(baseline == MapDiscoveryStatus::EosAbsent);
    assert(Winshipping::Ps4::Mac::discoverEbootMappings(base, layout) == MapDiscoveryStatus::EosAbsent);
    assert(layout.eboot.rxBegin == base && layout.eboot.rxEnd == base + 4096);
    assert(layout.eboot.readOnlyCount == 1 && layout.eboot.readOnly[0].begin == base + 4096);
    assert(layout.getter == getter);

    const auto originalMaps = maps;
    for (FakeMap& map : maps) {
        if (map.begin == base + 4096) map.end = base + 4096 + 0x80;
        if (map.begin == base + 8192) map = {base + 4096 + 0x80, base + 8192, 1, "executable", false};
    }
    std::sort(maps.begin(), maps.end(), [](const FakeMap& left, const FakeMap& right) { return left.begin < right.begin; });
    assert(Winshipping::Ps4::Mac::validatePinnedEbootHookDetailed(base, witness).status == PinnedHookValidation::Valid);
    for (FakeMap& map : maps) {
        if (map.begin == base + 4096 + 0x80) map.end = base + 8192 + 0x80;
    }
    assert(Winshipping::Ps4::Mac::validatePinnedEbootHookDetailed(base, witness).mismatchReason == PinnedHookMismatchReason::SlotRegion);
    maps = originalMaps;

    const std::uintptr_t splitSlotAddress = base + 0x4000 + 0x100;
    const EbootHookWitness splitWitness{base, base + 4096, base + 0x4000, base + 0xc000, splitSlotAddress, getter, callback};
    maps = {{{0x10000u, 0x11000u, 3, "unrelated", false}, {base, base + 4096, 5, "executable", false}, {base + 4096, base + 0x4000, 3, "unrelated", false}, {base + 0x4000, base + 0x8000, 3, "executable", false}, {base + 0x8000, base + 0xc000, 1, "executable", false}, {base + 0xc000, base + 0xd000, 3, "unrelated", false}, {netPage, netPage + 4096, 5, "libSceNet.sprx", false}}};
    std::sort(maps.begin(), maps.end(), [](const FakeMap& left, const FakeMap& right) { return left.begin < right.begin; });
    std::memcpy(reinterpret_cast<void*>(splitSlotAddress), &callback, sizeof(callback));
    const auto splitWritable = Winshipping::Ps4::Mac::validatePinnedEbootHookDetailed(base, splitWitness);
    assert(splitWritable.status == PinnedHookValidation::Unavailable && splitWritable.writableSlotTransient);
    std::memcpy(reinterpret_cast<void*>(splitSlotAddress), &getter, sizeof(getter));
    assert(Winshipping::Ps4::Mac::validatePinnedEbootHookDetailed(base, splitWitness).mismatchReason == PinnedHookMismatchReason::SlotValue);
    maps = originalMaps;

    std::uint64_t firstUnavailableTick{};
    transientQueryAt = base;
    transientQueryFailures = 2;
    assert(Winshipping::Ps4::Mac::validatePinnedEbootHookStatus(base, witness) == PinnedHookValidation::Unavailable);
    assert(Winshipping::Ps4::Mac::pinnedHookValidationWithinGrace(PinnedHookValidation::Unavailable, 1000000, 1000000, firstUnavailableTick));
    assert(Winshipping::Ps4::Mac::validatePinnedEbootHookStatus(base, witness) == PinnedHookValidation::Unavailable);
    assert(Winshipping::Ps4::Mac::pinnedHookValidationWithinGrace(PinnedHookValidation::Unavailable, 1100000, 1000000, firstUnavailableTick));
    assert(Winshipping::Ps4::Mac::validatePinnedEbootHookStatus(base, witness) == PinnedHookValidation::Valid);
    assert(Winshipping::Ps4::Mac::pinnedHookValidationWithinGrace(PinnedHookValidation::Valid, 1200000, 1000000, firstUnavailableTick));
    assert(firstUnavailableTick == 0);
    transientQueryFailures = 30;
    assert(Winshipping::Ps4::Mac::validatePinnedEbootHookStatus(base, witness) == PinnedHookValidation::Unavailable);
    assert(Winshipping::Ps4::Mac::pinnedHookValidationWithinGrace(PinnedHookValidation::Unavailable, 2000000, 1000000, firstUnavailableTick));
    assert(Winshipping::Ps4::Mac::validatePinnedEbootHookStatus(base, witness) == PinnedHookValidation::Unavailable);
    assert(Winshipping::Ps4::Mac::pinnedHookValidationWithinGrace(PinnedHookValidation::Unavailable, 21000000, 1000000, firstUnavailableTick));
    assert(Winshipping::Ps4::Mac::validatePinnedEbootHookStatus(base, witness) == PinnedHookValidation::Unavailable);
    assert(!Winshipping::Ps4::Mac::pinnedHookValidationWithinGrace(PinnedHookValidation::Unavailable, 22000000, 1000000, firstUnavailableTick));
    transientQueryFailures = 0;
    transientProtectionAt = base + 4096;
    transientProtectionFailures = 1;
    assert(Winshipping::Ps4::Mac::validatePinnedEbootHookStatus(base, witness) == PinnedHookValidation::Unavailable);
    assert(Winshipping::Ps4::Mac::validatePinnedEbootHookStatus(base, witness) == PinnedHookValidation::Valid);
    malformedMapAt = base;
    assert(Winshipping::Ps4::Mac::validatePinnedEbootHookStatus(base, witness) == PinnedHookValidation::Unavailable);
    std::memcpy(reinterpret_cast<void*>(slotAddress), &getter, sizeof(getter));
    assert(Winshipping::Ps4::Mac::validatePinnedEbootHookDetailed(base, witness).mismatchReason == PinnedHookMismatchReason::SlotValue);
    std::memcpy(reinterpret_cast<void*>(slotAddress), &callback, sizeof(callback));
    for (FakeMap& map : maps) {
        if (map.begin == netPage) map.name = "wrong-getter";
    }
    assert(Winshipping::Ps4::Mac::validatePinnedEbootHookDetailed(base, witness).mismatchReason == PinnedHookMismatchReason::GetterName);
    for (FakeMap& map : maps) {
        if (map.begin == netPage) map.name = "libSceNet.sprx";
    }
    malformedMapAt = 0;
    std::memcpy(reinterpret_cast<void*>(slotAddress), &getter, sizeof(getter));
    assert(Winshipping::Ps4::Mac::validatePinnedEbootHookStatus(base, witness) == PinnedHookValidation::Mismatch);
    assert(!Winshipping::Ps4::Mac::pinnedHookValidationWithinGrace(PinnedHookValidation::Mismatch, 23000000, 1000000, firstUnavailableTick));
    assert(firstUnavailableTick == 0);
    std::memcpy(reinterpret_cast<void*>(slotAddress), &callback, sizeof(callback));

    corruptUnrelatedMap = true;
    assert(Winshipping::Ps4::Mac::discoverModuleMappings(base, layout) == MapDiscoveryStatus::InvalidMapping);
    assert(Winshipping::Ps4::Mac::discoverEbootMappings(base, layout) == MapDiscoveryStatus::EosAbsent);
    assert(layout.eboot.readOnlyCount == 1 && layout.getter == getter);
    assert(Winshipping::Ps4::Mac::discoverEbootMappings(base + 1, layout) == MapDiscoveryStatus::InvalidEboot);

    failNextAt = base + 8192;
    assert(Winshipping::Ps4::Mac::discoverModuleMappings(base, layout) == MapDiscoveryStatus::InvalidMapping);
    assert(Winshipping::Ps4::Mac::discoverEbootMappings(base, layout) == MapDiscoveryStatus::EnumerationLimit);
    assert(Winshipping::Ps4::Mac::validatePinnedEbootHook(base, witness));
    assert(!Winshipping::Ps4::Mac::validatePinnedEbootHook(base + 4096, witness));
    std::memcpy(reinterpret_cast<void*>(slotAddress), &getter, sizeof(getter));
    assert(!Winshipping::Ps4::Mac::validatePinnedEbootHook(base, witness));
    assert(Winshipping::Ps4::Mac::validatePinnedEbootHookDetailed(base, witness).mismatchReason == PinnedHookMismatchReason::SlotValue);
    std::memcpy(reinterpret_cast<void*>(slotAddress), &callback, sizeof(callback));
    for (FakeMap& map : maps) {
        if (map.begin == base + 4096) map.protection = 3;
    }
    const auto writableSlot = Winshipping::Ps4::Mac::validatePinnedEbootHookDetailed(base, witness);
    assert(writableSlot.status == PinnedHookValidation::Unavailable && writableSlot.writableSlotTransient);
    firstUnavailableTick = 0;
    assert(Winshipping::Ps4::Mac::pinnedHookValidationWithinGrace(writableSlot.status, 1000000, 1000000, firstUnavailableTick));
    assert(!Winshipping::Ps4::Mac::pinnedHookValidationWithinGrace(writableSlot.status, 21000000, 1000000, firstUnavailableTick));
    std::memcpy(reinterpret_cast<void*>(slotAddress), &getter, sizeof(getter));
    assert(Winshipping::Ps4::Mac::validatePinnedEbootHookDetailed(base, witness).mismatchReason == PinnedHookMismatchReason::SlotValue);
    std::memcpy(reinterpret_cast<void*>(slotAddress), &callback, sizeof(callback));
    for (FakeMap& map : maps) {
        if (map.begin == base + 4096) map.protection = 7;
    }
    assert(Winshipping::Ps4::Mac::validatePinnedEbootHookDetailed(base, witness).mismatchReason == PinnedHookMismatchReason::SlotProtection);
    for (FakeMap& map : maps) {
        if (map.begin == base + 4096) map.protection = 1;
    }
    EbootHookWitness wrongGetter = witness;
    wrongGetter.getter = getter + 1;
    assert(!Winshipping::Ps4::Mac::validatePinnedEbootHook(base, wrongGetter));
    EbootHookWitness wrongCallback = witness;
    wrongCallback.callback = getter + 2;
    assert(!Winshipping::Ps4::Mac::validatePinnedEbootHook(base, wrongCallback));
    for (FakeMap& map : maps) {
        if (map.begin == base) map.protection = 1;
    }
    assert(!Winshipping::Ps4::Mac::validatePinnedEbootHook(base, witness));
    assert(Winshipping::Ps4::Mac::validatePinnedEbootHookDetailed(base, witness).mismatchReason == PinnedHookMismatchReason::RxProtection);
    for (FakeMap& map : maps) {
        if (map.begin == base) map.protection = 5;
    }
    failNextAt = 0;
    for (FakeMap& map : maps) {
        if (map.begin == base + 4096) map.name = "unrelated";
    }
    assert(!Winshipping::Ps4::Mac::validatePinnedEbootHook(base, witness));
    assert(Winshipping::Ps4::Mac::discoverEbootMappings(base, layout) == MapDiscoveryStatus::InvalidMapping);
    for (FakeMap& map : maps) {
        if (map.begin == base + 4096) map.name = "executable";
        if (map.begin == netPage) map.name = "wrong-getter";
    }
    assert(!Winshipping::Ps4::Mac::validatePinnedEbootHook(base, witness));
    assert(Winshipping::Ps4::Mac::discoverEbootMappings(base, layout) == MapDiscoveryStatus::GetterMismatch);
}
