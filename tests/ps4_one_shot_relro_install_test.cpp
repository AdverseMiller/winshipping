#include "platform/ps4/display/ingame/OneShotRelroInstall.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>

namespace {

using Winshipping::Ps4::Ingame::ImportRegion;
using Winshipping::Ps4::Ingame::OneShotRelroError;
using Winshipping::Ps4::Ingame::OneShotRelroOps;
using Winshipping::Ps4::Ingame::PassiveImportSnapshot;

constexpr std::uint64_t Thunk = 0x100020u;
constexpr std::uint64_t Slot = 0x200008u;
constexpr std::uint64_t Original = 0x800690u;
constexpr std::uint64_t Callback = 0x900280u;
constexpr std::uint64_t PageSize = 0x4000u;

struct Fixture {
    std::array<std::uint8_t, 16> thunk{};
    std::uint64_t pointer{Original};
    std::uint32_t slotProtection{1u};
    std::uint32_t protectCalls{};
    std::uint32_t compareCalls{};
    bool denyFirstProtect{};
    bool pretendFirstProtect{};
    bool changeButDenyFirstProtect{};
    bool denyRestore{};
    bool rivalBeforeCompare{};
    bool rivalAfterCompare{};
    bool unreadableAfterCompare{};
    bool driftTargetOnWrite{};

    Fixture() {
        thunk.fill(0xCCu);
        thunk[0] = 0xFFu;
        thunk[1] = 0x25u;
        const std::int32_t displacement = static_cast<std::int32_t>(Slot - Thunk - 6u);
        std::memcpy(thunk.data() + 2u, &displacement, sizeof(displacement));
    }

    PassiveImportSnapshot snapshot() const {
        PassiveImportSnapshot result{};
        result.pid = 72;
        result.imageBase = 0x100000u;
        result.thunk = Thunk;
        result.slot = Slot;
        result.originalTarget = Original;
        result.callbackAddress = Callback;
        result.executable.handle = 1;
        result.library.handle = 2;
        result.callbackModule.handle = 3;
        result.thunkRegion = {0x100000u, 0x104000u, 5u};
        result.slotRegion = {0x200000u, 0x204000u, 1u};
        result.targetRegion = {0x800000u, 0x804000u, 5u};
        result.callbackRegion = {0x900000u, 0x904000u, 5u};
        return result;
    }

    OneShotRelroOps ops() { return {this, read, query, protect, compareExchange}; }

    static bool read(void* raw, std::uint64_t address, void* output, std::size_t bytes) {
        auto& self = *static_cast<Fixture*>(raw);
        if (address == Thunk && bytes == self.thunk.size()) { std::memcpy(output, self.thunk.data(), bytes); return true; }
        if (address == Slot && bytes == sizeof(self.pointer) && !(self.unreadableAfterCompare && self.compareCalls)) { std::memcpy(output, &self.pointer, bytes); return true; }
        return false;
    }

    static bool query(void* raw, std::uint64_t address, ImportRegion& output) {
        auto& self = *static_cast<Fixture*>(raw);
        if (Thunk <= address && address < 0x104000u) output = {0x100000u, 0x104000u, 5u};
        else if (0x200000u <= address && address < 0x204000u) output = {0x200000u, 0x204000u, self.slotProtection};
        else if (0x800000u <= address && address < 0x804000u) output = {0x800000u, 0x804000u, self.driftTargetOnWrite && self.slotProtection == 3u ? 1u : 5u};
        else if (0x900000u <= address && address < 0x904000u) output = {0x900000u, 0x904000u, 5u};
        else return false;
        return true;
    }

    static bool protect(void* raw, std::uint64_t page, std::size_t bytes, std::uint32_t protection) {
        auto& self = *static_cast<Fixture*>(raw);
        assert(page == 0x200000u && bytes == PageSize && (protection == 1u || protection == 3u));
        ++self.protectCalls;
        if (self.protectCalls == 1u && self.denyFirstProtect) return false;
        if (self.protectCalls == 1u && self.pretendFirstProtect) return true;
        if (self.protectCalls == 1u && self.changeButDenyFirstProtect) { self.slotProtection = protection; return false; }
        if (protection == 1u && self.denyRestore) return false;
        self.slotProtection = protection;
        if (self.rivalAfterCompare && self.compareCalls && protection == 1u) self.pointer = 0x800700u;
        return true;
    }

    static bool compareExchange(void* raw, std::uint64_t slot, std::uint64_t expected, std::uint64_t replacement) {
        auto& self = *static_cast<Fixture*>(raw);
        assert(slot == Slot && expected == Original && replacement == Callback && self.slotProtection == 3u);
        ++self.compareCalls;
        if (self.rivalBeforeCompare) self.pointer = 0x800700u;
        if (self.pointer != expected) return false;
        self.pointer = replacement;
        return true;
    }
};

}

int main() {
    Fixture success;
    const auto installed = Winshipping::Ps4::Ingame::installOneShotRelro(success.snapshot(), PageSize, success.ops());
    assert(installed && installed.callbackMayBeReferenced && !installed.pageMayBeWritable);
    assert(success.pointer == Callback && success.slotProtection == 1u && success.protectCalls == 2u && success.compareCalls == 1u);

    Fixture zeroHandle;
    auto zeroSnapshot = zeroHandle.snapshot();
    zeroSnapshot.executable.handle = 0u;
    assert(Winshipping::Ps4::Ingame::installOneShotRelro(zeroSnapshot, PageSize, zeroHandle.ops()));
    assert(zeroHandle.pointer == Callback && zeroHandle.slotProtection == 1u);

    Fixture alias;
    auto aliasSnapshot = alias.snapshot();
    aliasSnapshot.executable.handle = 0u;
    aliasSnapshot.library.handle = 0u;
    assert(Winshipping::Ps4::Ingame::installOneShotRelro(aliasSnapshot, PageSize, alias.ops()).error == OneShotRelroError::InvalidInput && alias.protectCalls == 0u);

    Fixture badPage;
    assert(Winshipping::Ps4::Ingame::installOneShotRelro(badPage.snapshot(), 0x3000u, badPage.ops()).error == OneShotRelroError::InvalidInput && badPage.protectCalls == 0u);

    Fixture changed;
    changed.pointer = 0x800700u;
    assert(Winshipping::Ps4::Ingame::installOneShotRelro(changed.snapshot(), PageSize, changed.ops()).error == OneShotRelroError::SnapshotChanged && changed.protectCalls == 0u);

    Fixture denied;
    denied.denyFirstProtect = true;
    const auto permissionDenied = Winshipping::Ps4::Ingame::installOneShotRelro(denied.snapshot(), PageSize, denied.ops());
    assert(permissionDenied.error == OneShotRelroError::PermissionDenied && !permissionDenied.callbackMayBeReferenced && !permissionDenied.pageMayBeWritable);
    assert(denied.pointer == Original && denied.slotProtection == 1u && denied.compareCalls == 0u);

    Fixture falseSuccess;
    falseSuccess.pretendFirstProtect = true;
    const auto unverifiedWrite = Winshipping::Ps4::Ingame::installOneShotRelro(falseSuccess.snapshot(), PageSize, falseSuccess.ops());
    assert(unverifiedWrite.error == OneShotRelroError::PermissionDenied && !unverifiedWrite.callbackMayBeReferenced && !unverifiedWrite.pageMayBeWritable);
    assert(falseSuccess.pointer == Original && falseSuccess.slotProtection == 1u && falseSuccess.compareCalls == 0u);

    Fixture partial;
    partial.changeButDenyFirstProtect = true;
    const auto partialRecovered = Winshipping::Ps4::Ingame::installOneShotRelro(partial.snapshot(), PageSize, partial.ops());
    assert(partialRecovered.error == OneShotRelroError::PermissionDenied && !partialRecovered.pageMayBeWritable && partial.slotProtection == 1u && partial.compareCalls == 0u);

    Fixture uncertain;
    uncertain.changeButDenyFirstProtect = true;
    uncertain.denyRestore = true;
    const auto permissionUncertain = Winshipping::Ps4::Ingame::installOneShotRelro(uncertain.snapshot(), PageSize, uncertain.ops());
    assert(permissionUncertain.error == OneShotRelroError::PermissionUnverified && !permissionUncertain.callbackMayBeReferenced && permissionUncertain.pageMayBeWritable);
    assert(uncertain.pointer == Original && uncertain.slotProtection == 3u && uncertain.compareCalls == 0u);

    Fixture rival;
    rival.rivalBeforeCompare = true;
    const auto rivalResult = Winshipping::Ps4::Ingame::installOneShotRelro(rival.snapshot(), PageSize, rival.ops());
    assert(rivalResult.error == OneShotRelroError::SlotChanged && !rivalResult.callbackMayBeReferenced && !rivalResult.pageMayBeWritable);
    assert(rival.pointer == 0x800700u && rival.slotProtection == 1u && rival.compareCalls == 1u);

    Fixture targetDrift;
    targetDrift.driftTargetOnWrite = true;
    const auto drifted = Winshipping::Ps4::Ingame::installOneShotRelro(targetDrift.snapshot(), PageSize, targetDrift.ops());
    assert(drifted.error == OneShotRelroError::SlotChanged && !drifted.callbackMayBeReferenced && !drifted.pageMayBeWritable);
    assert(targetDrift.pointer == Original && targetDrift.slotProtection == 1u && targetDrift.compareCalls == 0u);

    Fixture cannotRestore;
    cannotRestore.denyRestore = true;
    const auto installedUncertain = Winshipping::Ps4::Ingame::installOneShotRelro(cannotRestore.snapshot(), PageSize, cannotRestore.ops());
    assert(installedUncertain.error == OneShotRelroError::InstalledPermissionUnverified && installedUncertain.callbackMayBeReferenced && installedUncertain.pageMayBeWritable);
    assert(cannotRestore.pointer == Callback && cannotRestore.slotProtection == 3u && cannotRestore.compareCalls == 1u);

    Fixture replacedAfterInstall;
    replacedAfterInstall.rivalAfterCompare = true;
    const auto replaced = Winshipping::Ps4::Ingame::installOneShotRelro(replacedAfterInstall.snapshot(), PageSize, replacedAfterInstall.ops());
    assert(replaced.error == OneShotRelroError::InstalledSlotChanged && replaced.callbackMayBeReferenced && !replaced.pageMayBeWritable);
    assert(replacedAfterInstall.pointer == 0x800700u && replacedAfterInstall.slotProtection == 1u);

    Fixture unreadable;
    unreadable.unreadableAfterCompare = true;
    const auto unverifiedPointer = Winshipping::Ps4::Ingame::installOneShotRelro(unreadable.snapshot(), PageSize, unreadable.ops());
    assert(unverifiedPointer.error == OneShotRelroError::InstalledSlotChanged && unverifiedPointer.callbackMayBeReferenced && !unverifiedPointer.pageMayBeWritable);
    return 0;
}
