#include "platform/ps4/display/ingame/OneShotRelroInstall.hpp"

#include <array>
#include <cstring>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uint32_t Read = 1u;
constexpr std::uint32_t Write = 2u;
constexpr std::uint32_t Execute = 4u;
constexpr std::uint64_t MaximumUserAddress = 1ull << 48;

bool contains(const ImportRegion& region, std::uint64_t address, std::uint64_t bytes) { return region.begin <= address && address < region.end && bytes <= region.end - address; }
bool sameRegion(const ImportRegion& first, const ImportRegion& second) { return first.begin == second.begin && first.end == second.end && first.protection == second.protection; }

bool thunkMatches(const PassiveImportSnapshot& snapshot, OneShotRelroOps ops) {
    std::array<std::uint8_t, 16> bytes{};
    if (!ops.read(ops.context, snapshot.thunk, bytes.data(), bytes.size()) || bytes[0] != 0xFFu || bytes[1] != 0x25u) return false;
    for (std::size_t index = 6; index < bytes.size(); ++index) {
        if (bytes[index] != 0xCCu) return false;
    }
    std::int32_t displacement{};
    std::memcpy(&displacement, bytes.data() + 2u, sizeof(displacement));
    const std::int64_t resolved = static_cast<std::int64_t>(snapshot.thunk) + 6 + static_cast<std::int64_t>(displacement);
    return resolved >= 0 && static_cast<std::uint64_t>(resolved) == snapshot.slot;
}

bool queryPage(OneShotRelroOps ops, std::uint64_t slot, std::uint64_t page, std::uint64_t pageSize, std::uint32_t protection) {
    ImportRegion region{};
    return ops.query(ops.context, slot, region) && contains(region, page, pageSize) && region.protection == protection;
}

bool restorePage(OneShotRelroOps ops, std::uint64_t slot, std::uint64_t page, std::uint64_t pageSize, std::uint32_t originalProtection) {
    if (queryPage(ops, slot, page, pageSize, originalProtection)) return true;
    if (!queryPage(ops, slot, page, pageSize, originalProtection | Write)) return false;
    if (!ops.protect(ops.context, page, pageSize, originalProtection)) return queryPage(ops, slot, page, pageSize, originalProtection);
    return queryPage(ops, slot, page, pageSize, originalProtection);
}

bool callbackMayBeReferenced(const PassiveImportSnapshot& snapshot, OneShotRelroOps ops) {
    std::uint64_t pointer{};
    return !ops.read(ops.context, snapshot.slot, &pointer, sizeof(pointer)) || pointer == snapshot.callbackAddress;
}

OneShotRelroResult rejectedAfterPermissionChange(const PassiveImportSnapshot& snapshot, OneShotRelroOps ops, std::uint64_t page, std::uint64_t pageSize, OneShotRelroError error) {
    const bool restored = restorePage(ops, snapshot.slot, page, pageSize, snapshot.slotRegion.protection);
    return {restored ? error : OneShotRelroError::PermissionUnverified, callbackMayBeReferenced(snapshot, ops), !restored};
}

bool validSnapshot(const PassiveImportSnapshot& snapshot, std::uint64_t pageSize, OneShotRelroOps ops, std::uint64_t& page) {
    if (!ops.read || !ops.query || !ops.protect || !ops.compareExchange || snapshot.pid <= 0 || snapshot.executable.handle == snapshot.library.handle || snapshot.executable.handle == snapshot.callbackModule.handle || snapshot.library.handle == snapshot.callbackModule.handle) return false;
    if (pageSize < 4096u || pageSize > 0x200000u || (pageSize & (pageSize - 1u))) return false;
    if (snapshot.thunk < 0x10000u || snapshot.slot < 0x10000u || snapshot.originalTarget < 0x10000u || snapshot.callbackAddress < 0x10000u || snapshot.thunk >= MaximumUserAddress - 16u || snapshot.slot >= MaximumUserAddress - 8u || snapshot.originalTarget >= MaximumUserAddress || snapshot.callbackAddress >= MaximumUserAddress || (snapshot.slot & 7u) || snapshot.originalTarget == snapshot.callbackAddress) return false;
    if (snapshot.slotRegion.protection != Read || snapshot.thunkRegion.protection != (Read | Execute) || snapshot.targetRegion.protection != (Read | Execute) || snapshot.callbackRegion.protection != (Read | Execute)) return false;
    page = snapshot.slot & ~(pageSize - 1u);
    return contains(snapshot.slotRegion, page, pageSize) && contains(snapshot.thunkRegion, snapshot.thunk, 16u) && contains(snapshot.targetRegion, snapshot.originalTarget, 1u) && contains(snapshot.callbackRegion, snapshot.callbackAddress, 1u);
}

bool snapshotStillMatches(const PassiveImportSnapshot& snapshot, OneShotRelroOps ops) {
    ImportRegion thunk{};
    ImportRegion slot{};
    ImportRegion target{};
    ImportRegion callback{};
    if (!ops.query(ops.context, snapshot.thunk, thunk) || !ops.query(ops.context, snapshot.slot, slot) || !ops.query(ops.context, snapshot.originalTarget, target) || !ops.query(ops.context, snapshot.callbackAddress, callback)) return false;
    if (!sameRegion(thunk, snapshot.thunkRegion) || !sameRegion(slot, snapshot.slotRegion) || !sameRegion(target, snapshot.targetRegion) || !sameRegion(callback, snapshot.callbackRegion) || !thunkMatches(snapshot, ops)) return false;
    std::uint64_t pointer{};
    return ops.read(ops.context, snapshot.slot, &pointer, sizeof(pointer)) && pointer == snapshot.originalTarget;
}

bool codeMappingsStillMatch(const PassiveImportSnapshot& snapshot, OneShotRelroOps ops) {
    ImportRegion thunk{};
    ImportRegion target{};
    ImportRegion callback{};
    return ops.query(ops.context, snapshot.thunk, thunk) && ops.query(ops.context, snapshot.originalTarget, target) && ops.query(ops.context, snapshot.callbackAddress, callback) && sameRegion(thunk, snapshot.thunkRegion) && sameRegion(target, snapshot.targetRegion) && sameRegion(callback, snapshot.callbackRegion);
}

}

OneShotRelroResult installOneShotRelro(const PassiveImportSnapshot& snapshot, std::uint64_t pageSize, OneShotRelroOps ops) {
    std::uint64_t page{};
    if (!validSnapshot(snapshot, pageSize, ops, page)) return {OneShotRelroError::InvalidInput, false, false};
    if (!snapshotStillMatches(snapshot, ops)) return {OneShotRelroError::SnapshotChanged, callbackMayBeReferenced(snapshot, ops), false};
    const std::uint32_t originalProtection = snapshot.slotRegion.protection;
    const std::uint32_t writableProtection = originalProtection | Write;
    const bool permissionCallSucceeded = ops.protect(ops.context, page, pageSize, writableProtection);
    if (!permissionCallSucceeded || !queryPage(ops, snapshot.slot, page, pageSize, writableProtection)) return rejectedAfterPermissionChange(snapshot, ops, page, pageSize, OneShotRelroError::PermissionDenied);
    std::uint64_t current{};
    if (!codeMappingsStillMatch(snapshot, ops) || !thunkMatches(snapshot, ops) || !ops.read(ops.context, snapshot.slot, &current, sizeof(current)) || current != snapshot.originalTarget) return rejectedAfterPermissionChange(snapshot, ops, page, pageSize, OneShotRelroError::SlotChanged);
    if (!ops.compareExchange(ops.context, snapshot.slot, snapshot.originalTarget, snapshot.callbackAddress)) return rejectedAfterPermissionChange(snapshot, ops, page, pageSize, OneShotRelroError::SlotChanged);
    const bool restored = restorePage(ops, snapshot.slot, page, pageSize, originalProtection);
    if (!restored) return {OneShotRelroError::InstalledPermissionUnverified, true, true};
    if (!ops.read(ops.context, snapshot.slot, &current, sizeof(current)) || current != snapshot.callbackAddress) return {OneShotRelroError::InstalledSlotChanged, true, false};
    return {OneShotRelroError::None, true, false};
}

}
