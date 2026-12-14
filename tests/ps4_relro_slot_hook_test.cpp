#include "platform/ps4/display/ingame/RelroSlotHook.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>

using Winshipping::Ps4::Ingame::ImportSlotLease;
using Winshipping::Ps4::Ingame::ImportSlotSpec;
using Winshipping::Ps4::Ingame::SlotHookError;
using Winshipping::Ps4::Ingame::SlotMapping;
using Winshipping::Ps4::Ingame::SlotMemoryOps;

namespace {

constexpr std::uint64_t ThunkAddress = 0x0D7859A0;
constexpr std::uint64_t SlotAddress = 0x110AEAC8;
constexpr std::uint64_t OriginalTarget = 0x80045F620;
constexpr std::uint64_t RivalTarget = 0x80045F700;
constexpr std::uint64_t HookAddress = 0x900010080;

struct Region {
    std::uint64_t begin{};
    std::uint32_t protection{};
    std::vector<std::uint8_t> bytes;
    std::uint64_t generation{1};
};

struct Fixture {
    std::array<Region, 4> regions{{{0x0D785000, 5, std::vector<std::uint8_t>(4096)}, {0x110AE000, 1, std::vector<std::uint8_t>(4096)}, {0x80045F000, 5, std::vector<std::uint8_t>(4096)}, {0x900010000, 5, std::vector<std::uint8_t>(4096)}}};
    unsigned protectCalls{};
    unsigned compareCalls{};
    unsigned queryCalls{};
    unsigned failProtectCall{};
    unsigned partialProtectFailureCall{};
    unsigned failCompareCall{};
    unsigned rivalCompareCall{};
    unsigned failFirstQueryAfterProtectCall{};
    unsigned rotateSlotGenerationOnQueryCall{};
    unsigned driftSlotProtectionOnQueryCall{};
    std::uint32_t driftSlotProtectionValue{3};
    bool queryFailureUsed{};
    std::uint64_t rivalValue{RivalTarget};

    Fixture() {
        const std::array<std::uint8_t, 16> thunk{0xFF, 0x25, 0x22, 0x91, 0x92, 0x03, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC};
        put(ThunkAddress, thunk.data(), thunk.size());
        put(SlotAddress, &OriginalTarget, sizeof(OriginalTarget));
    }

    Region& region(std::uint64_t address, std::size_t length) {
        for (auto& item : regions) {
            if (address >= item.begin && address - item.begin <= item.bytes.size() && length <= item.bytes.size() - (address - item.begin)) return item;
        }
        assert(false);
        return regions.front();
    }

    void put(std::uint64_t address, const void* input, std::size_t length) {
        auto& item = region(address, length);
        std::memcpy(item.bytes.data() + (address - item.begin), input, length);
    }

    std::uint64_t slot() {
        std::uint64_t value{};
        const auto& item = region(SlotAddress, sizeof(value));
        std::memcpy(&value, item.bytes.data() + (SlotAddress - item.begin), sizeof(value));
        return value;
    }

    static bool read(void* context, std::uint64_t address, void* output, std::size_t length) {
        auto& fixture = *static_cast<Fixture*>(context);
        for (const auto& item : fixture.regions) {
            if (address >= item.begin && address - item.begin <= item.bytes.size() && length <= item.bytes.size() - (address - item.begin)) { std::memcpy(output, item.bytes.data() + (address - item.begin), length); return true; }
        }
        return false;
    }

    static bool query(void* context, std::uint64_t address, SlotMapping& output) {
        auto& fixture = *static_cast<Fixture*>(context);
        ++fixture.queryCalls;
        if (fixture.queryCalls == fixture.rotateSlotGenerationOnQueryCall) fixture.region(SlotAddress, 8).generation += 1;
        if (fixture.queryCalls == fixture.driftSlotProtectionOnQueryCall) fixture.region(SlotAddress, 8).protection = fixture.driftSlotProtectionValue;
        if (!fixture.queryFailureUsed && fixture.failFirstQueryAfterProtectCall && fixture.protectCalls == fixture.failFirstQueryAfterProtectCall) { fixture.queryFailureUsed = true; return false; }
        for (const auto& item : fixture.regions) {
            if (address >= item.begin && address - item.begin < item.bytes.size()) { output = {item.begin, item.begin + item.bytes.size(), item.protection, item.generation}; return true; }
        }
        return false;
    }

    static bool protect(void* context, std::uint64_t address, std::size_t length, std::uint32_t protection) {
        auto& fixture = *static_cast<Fixture*>(context);
        ++fixture.protectCalls;
        if (fixture.protectCalls == fixture.failProtectCall || address != 0x110AE000 || length != 4096) return false;
        fixture.region(SlotAddress, 8).protection = protection;
        if (fixture.protectCalls == fixture.partialProtectFailureCall) return false;
        return true;
    }

    static bool compareExchange(void* context, std::uint64_t address, std::uint64_t expected, std::uint64_t replacement) {
        auto& fixture = *static_cast<Fixture*>(context);
        ++fixture.compareCalls;
        if (address != SlotAddress || !(fixture.region(SlotAddress, 8).protection & 2u)) return false;
        if (fixture.compareCalls == fixture.rivalCompareCall) fixture.put(SlotAddress, &fixture.rivalValue, sizeof(fixture.rivalValue));
        if (fixture.compareCalls == fixture.failCompareCall || fixture.slot() != expected) return false;
        fixture.put(SlotAddress, &replacement, sizeof(replacement));
        return true;
    }

    SlotMemoryOps ops() { return {this, read, query, protect, compareExchange}; }
};

ImportSlotSpec spec() { return {0x00400000, ThunkAddress - 0x00400000, SlotAddress - 0x00400000, 0x80045F000, 0x800460000, 0x900010000, 0x900011000, HookAddress, 4096}; }

}

int main() {
    Fixture normal;
    const auto inspected = Winshipping::Ps4::Ingame::inspectImportSlot(spec(), normal.ops());
    assert(inspected && inspected.candidate.slotAddress == SlotAddress && inspected.candidate.originalTarget == OriginalTarget && normal.protectCalls == 0);
    ImportSlotLease normalLease(spec(), normal.ops());
    const auto installed = normalLease.install();
    assert(installed && normalLease.active() && installed.pointerMayBeHooked && !installed.pageMayBeWritable && normal.slot() == HookAddress && normal.region(SlotAddress, 8).protection == 1);
    assert(normalLease.install().error == SlotHookError::AlreadyInstalled && normal.slot() == HookAddress);
    const auto restored = normalLease.restore();
    assert(restored && !normalLease.active() && !restored.pointerMayBeHooked && normal.slot() == OriginalTarget && normal.region(SlotAddress, 8).protection == 1);

    Fixture badThunk;
    const std::uint8_t opcode = 0x90;
    badThunk.put(ThunkAddress, &opcode, 1);
    assert(Winshipping::Ps4::Ingame::inspectImportSlot(spec(), badThunk.ops()).error == SlotHookError::ThunkMismatch);
    Fixture wrongTarget;
    wrongTarget.put(SlotAddress, &HookAddress, sizeof(HookAddress));
    const auto alreadyHooked = Winshipping::Ps4::Ingame::inspectImportSlot(spec(), wrongTarget.ops());
    assert(alreadyHooked.error == SlotHookError::TargetMismatch && alreadyHooked.pointerMayBeHooked);

    Fixture cannotProtect;
    cannotProtect.failProtectCall = 1;
    ImportSlotLease cannotProtectLease(spec(), cannotProtect.ops());
    const auto protectedResult = cannotProtectLease.install();
    assert(protectedResult.error == SlotHookError::ProtectionChangeFailed && !protectedResult.pointerMayBeHooked && !protectedResult.pageMayBeWritable && cannotProtect.slot() == OriginalTarget);
    Fixture partialProtect;
    partialProtect.partialProtectFailureCall = 1;
    ImportSlotLease partialProtectLease(spec(), partialProtect.ops());
    const auto partialResult = partialProtectLease.install();
    assert(partialResult.error == SlotHookError::ProtectionChangeFailed && partialProtect.slot() == OriginalTarget && partialProtect.region(SlotAddress, 8).protection == 1);
    Fixture partialUnrecovered;
    partialUnrecovered.partialProtectFailureCall = 1;
    partialUnrecovered.failProtectCall = 2;
    ImportSlotLease partialUnrecoveredLease(spec(), partialUnrecovered.ops());
    const auto unrecoveredProtection = partialUnrecoveredLease.install();
    assert(unrecoveredProtection.error == SlotHookError::RecoveryIncomplete && partialUnrecoveredLease.active() && unrecoveredProtection.pageMayBeWritable && partialUnrecovered.region(SlotAddress, 8).protection == 3);
    const auto partialRestoreCalls = partialUnrecovered.protectCalls;
    assert(partialUnrecoveredLease.restore().error == SlotHookError::OwnershipUncertain && partialUnrecovered.protectCalls == partialRestoreCalls);
    Fixture queryFailure;
    queryFailure.failFirstQueryAfterProtectCall = 1;
    ImportSlotLease queryFailureLease(spec(), queryFailure.ops());
    const auto unverifiedProtection = queryFailureLease.install();
    assert(unverifiedProtection.error == SlotHookError::ProtectionChangeFailed && queryFailure.queryFailureUsed && queryFailure.region(SlotAddress, 8).protection == 1);

    Fixture race;
    race.rivalCompareCall = 1;
    ImportSlotLease raceLease(spec(), race.ops());
    const auto raced = raceLease.install();
    assert(raced.error == SlotHookError::SlotChanged && race.slot() == RivalTarget && race.region(SlotAddress, 8).protection == 1);
    Fixture sameHookRace;
    sameHookRace.rivalCompareCall = 1;
    sameHookRace.rivalValue = HookAddress;
    ImportSlotLease sameHookRaceLease(spec(), sameHookRace.ops());
    const auto hookRace = sameHookRaceLease.install();
    assert(hookRace.error == SlotHookError::SlotChanged && sameHookRaceLease.active() && hookRace.pointerMayBeHooked && sameHookRace.slot() == HookAddress);
    const auto raceCompareCalls = sameHookRace.compareCalls;
    assert(sameHookRaceLease.restore().error == SlotHookError::OwnershipUncertain && sameHookRace.compareCalls == raceCompareCalls && sameHookRace.slot() == HookAddress);

    Fixture restoreFailure;
    restoreFailure.failProtectCall = 4;
    ImportSlotLease restoreFailureLease(spec(), restoreFailure.ops());
    const auto rolledBack = restoreFailureLease.install();
    assert(rolledBack.error == SlotHookError::ProtectionVerificationFailed && !rolledBack.pointerMayBeHooked && !rolledBack.pageMayBeWritable && restoreFailure.slot() == OriginalTarget && restoreFailure.region(SlotAddress, 8).protection == 1);

    Fixture rollbackFailure;
    rollbackFailure.failProtectCall = 4;
    rollbackFailure.failCompareCall = 2;
    ImportSlotLease rollbackFailureLease(spec(), rollbackFailure.ops());
    const auto incomplete = rollbackFailureLease.install();
    assert(incomplete.error == SlotHookError::RecoveryIncomplete && incomplete.pointerMayBeHooked && rollbackFailure.slot() == HookAddress && rollbackFailure.region(SlotAddress, 8).protection == 1);

    Fixture stalePage;
    ImportSlotLease stalePageLease(spec(), stalePage.ops());
    const auto staleInstalled = stalePageLease.install();
    assert(staleInstalled);
    stalePage.region(SlotAddress, 8).protection = 3;
    const auto staleRestored = stalePageLease.restore();
    assert(staleRestored.error == SlotHookError::MappingMismatch && staleRestored.pointerMayBeHooked && stalePage.slot() == HookAddress && stalePage.region(SlotAddress, 8).protection == 3);
    Fixture staleTarget;
    ImportSlotLease staleTargetLease(spec(), staleTarget.ops());
    const auto targetInstalled = staleTargetLease.install();
    assert(targetInstalled);
    staleTarget.region(OriginalTarget, 1).protection = 0;
    const auto targetRestored = staleTargetLease.restore();
    assert(targetRestored.error == SlotHookError::MappingMismatch && targetRestored.pointerMayBeHooked && staleTarget.slot() == HookAddress);
    Fixture staleLeaseFixture;
    ImportSlotLease firstLease(spec(), staleLeaseFixture.ops());
    const auto firstInstalled = firstLease.install();
    assert(firstInstalled && firstLease.restore());
    staleLeaseFixture.put(SlotAddress, &RivalTarget, sizeof(RivalTarget));
    ImportSlotLease secondLease(spec(), staleLeaseFixture.ops());
    const auto secondInstalled = secondLease.install();
    assert(secondInstalled && secondInstalled.candidate.originalTarget == RivalTarget && staleLeaseFixture.slot() == HookAddress);
    const auto staleLeaseRestore = firstLease.restore();
    assert(staleLeaseRestore.error == SlotHookError::NotInstalled && staleLeaseRestore.pointerMayBeHooked && staleLeaseFixture.slot() == HookAddress);
    assert(secondLease.restore() && staleLeaseFixture.slot() == RivalTarget);

    Fixture remappedSlot;
    ImportSlotLease remappedSlotLease(spec(), remappedSlot.ops());
    assert(remappedSlotLease.install());
    remappedSlot.region(SlotAddress, 8).generation = 2;
    const auto remappedProtectCalls = remappedSlot.protectCalls;
    const auto remappedCompareCalls = remappedSlot.compareCalls;
    assert(remappedSlotLease.restore().error == SlotHookError::MappingMismatch && remappedSlotLease.active());
    assert(remappedSlotLease.restore().error == SlotHookError::OwnershipUncertain);
    assert(remappedSlot.protectCalls == remappedProtectCalls && remappedSlot.compareCalls == remappedCompareCalls && remappedSlot.slot() == HookAddress);
    Fixture remappedBeforeProtect;
    remappedBeforeProtect.rotateSlotGenerationOnQueryCall = 5;
    ImportSlotLease remappedBeforeProtectLease(spec(), remappedBeforeProtect.ops());
    const auto remappedInstall = remappedBeforeProtectLease.install();
    assert(remappedInstall.error == SlotHookError::MappingMismatch && remappedBeforeProtectLease.active() && remappedBeforeProtect.protectCalls == 0 && remappedBeforeProtect.compareCalls == 0);
    Fixture protectionDriftBeforeProtect;
    protectionDriftBeforeProtect.driftSlotProtectionOnQueryCall = 4;
    ImportSlotLease protectionDriftBeforeProtectLease(spec(), protectionDriftBeforeProtect.ops());
    const auto protectionDriftInstall = protectionDriftBeforeProtectLease.install();
    assert(protectionDriftInstall.error == SlotHookError::MappingMismatch && protectionDriftBeforeProtectLease.active() && protectionDriftBeforeProtect.protectCalls == 0 && protectionDriftBeforeProtect.compareCalls == 0 && protectionDriftBeforeProtect.region(SlotAddress, 8).protection == 3);
    Fixture protectionDriftBeforeFinalRestore;
    protectionDriftBeforeFinalRestore.driftSlotProtectionOnQueryCall = 11;
    protectionDriftBeforeFinalRestore.driftSlotProtectionValue = 5;
    ImportSlotLease protectionDriftBeforeFinalRestoreLease(spec(), protectionDriftBeforeFinalRestore.ops());
    const auto finalDriftInstall = protectionDriftBeforeFinalRestoreLease.install();
    assert(finalDriftInstall.error == SlotHookError::RecoveryIncomplete && protectionDriftBeforeFinalRestoreLease.active() && protectionDriftBeforeFinalRestore.protectCalls == 3 && protectionDriftBeforeFinalRestore.compareCalls == 1 && protectionDriftBeforeFinalRestore.region(SlotAddress, 8).protection == 5);
    Fixture protectionDriftBeforeRestore;
    ImportSlotLease protectionDriftBeforeRestoreLease(spec(), protectionDriftBeforeRestore.ops());
    assert(protectionDriftBeforeRestoreLease.install());
    protectionDriftBeforeRestore.driftSlotProtectionOnQueryCall = protectionDriftBeforeRestore.queryCalls + 5;
    const auto restoreProtectCalls = protectionDriftBeforeRestore.protectCalls;
    const auto restoreCompareCalls = protectionDriftBeforeRestore.compareCalls;
    const auto restoreProtectionDrift = protectionDriftBeforeRestoreLease.restore();
    assert(restoreProtectionDrift.error == SlotHookError::MappingMismatch && protectionDriftBeforeRestoreLease.active() && protectionDriftBeforeRestore.protectCalls == restoreProtectCalls && protectionDriftBeforeRestore.compareCalls == restoreCompareCalls && protectionDriftBeforeRestore.region(SlotAddress, 8).protection == 3);

    Fixture restoreProtectFailure;
    ImportSlotLease restoreProtectFailureLease(spec(), restoreProtectFailure.ops());
    const auto restoreProtectInstalled = restoreProtectFailureLease.install();
    assert(restoreProtectInstalled);
    restoreProtectFailure.failProtectCall = 5;
    const auto restoreProtectResult = restoreProtectFailureLease.restore();
    assert(restoreProtectResult.error == SlotHookError::ProtectionChangeFailed && restoreProtectResult.pointerMayBeHooked && restoreProtectFailure.slot() == HookAddress && restoreProtectFailure.region(SlotAddress, 8).protection == 1);
    Fixture restoreRival;
    ImportSlotLease restoreRivalLease(spec(), restoreRival.ops());
    const auto restoreRivalInstalled = restoreRivalLease.install();
    assert(restoreRivalInstalled);
    restoreRival.rivalCompareCall = 2;
    const auto restoreRivalResult = restoreRivalLease.restore();
    assert(restoreRivalResult.error == SlotHookError::SlotChanged && restoreRival.slot() == RivalTarget && restoreRival.region(SlotAddress, 8).protection == 1);
    restoreRival.put(SlotAddress, &HookAddress, sizeof(HookAddress));
    const auto restoreRivalCompareCalls = restoreRival.compareCalls;
    assert(restoreRivalLease.restore().error == SlotHookError::OwnershipUncertain && restoreRival.compareCalls == restoreRivalCompareCalls && restoreRival.slot() == HookAddress);
    Fixture restoreSameHookRace;
    ImportSlotLease restoreSameHookRaceLease(spec(), restoreSameHookRace.ops());
    assert(restoreSameHookRaceLease.install());
    restoreSameHookRace.rivalCompareCall = 2;
    restoreSameHookRace.rivalValue = HookAddress;
    restoreSameHookRace.failCompareCall = 2;
    assert(restoreSameHookRaceLease.restore().error == SlotHookError::SlotChanged && restoreSameHookRace.slot() == HookAddress);
    const auto sameHookRestoreCompareCalls = restoreSameHookRace.compareCalls;
    assert(restoreSameHookRaceLease.restore().error == SlotHookError::OwnershipUncertain && restoreSameHookRace.compareCalls == sameHookRestoreCompareCalls);
    Fixture restorePostCasFailure;
    ImportSlotLease restorePostCasFailureLease(spec(), restorePostCasFailure.ops());
    const auto restorePostCasInstalled = restorePostCasFailureLease.install();
    assert(restorePostCasInstalled);
    restorePostCasFailure.failProtectCall = 6;
    const auto restorePostCasResult = restorePostCasFailureLease.restore();
    assert(restorePostCasResult.error == SlotHookError::RecoveryIncomplete && restorePostCasResult.pageMayBeWritable && restorePostCasFailure.slot() == OriginalTarget && restorePostCasFailure.region(SlotAddress, 8).protection == 3);
    const auto postCasCompareCalls = restorePostCasFailure.compareCalls;
    assert(restorePostCasFailureLease.restore().error == SlotHookError::OwnershipUncertain && restorePostCasFailure.compareCalls == postCasCompareCalls && restorePostCasFailure.slot() == OriginalTarget);

    Fixture loopFixture;
    auto loopSpec = spec();
    loopSpec.hookBegin = 0x0D785000;
    loopSpec.hookEnd = 0x0D786000;
    loopSpec.hookAddress = ThunkAddress;
    assert(Winshipping::Ps4::Ingame::inspectImportSlot(loopSpec, loopFixture.ops()).error == SlotHookError::InvalidInput);
}
