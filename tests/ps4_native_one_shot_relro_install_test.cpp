#include "platform/ps4/display/ingame/NativeOneShotRelroInstall.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>

namespace {

using Winshipping::Ps4::Ingame::ImportRegion;
using Winshipping::Ps4::Ingame::NativeRelroSystemOps;
using Winshipping::Ps4::Ingame::OneShotRelroError;
using Winshipping::Ps4::Ingame::PassiveImportSnapshot;

constexpr std::uint64_t Thunk = 0x100020u;
constexpr std::uint64_t Slot = 0x200008u;
constexpr std::uint64_t Original = 0x800690u;
constexpr std::uint64_t Callback = 0x900280u;
constexpr std::int32_t PageSize = 0x4000;

struct Fixture {
    std::array<std::uint8_t, 16> thunk{};
    std::uint64_t pointer{Original};
    std::int32_t protection{1};
    std::int32_t configuredPageSize{PageSize};
    std::int32_t readStatus{};
    std::int32_t queryStatus{};
    std::int32_t protectStatus{};
    bool denyRestore{};
    bool rival{};
    std::uint32_t rawProtectCalls{};
    std::uint64_t protectedPage{};
    std::size_t protectedBytes{};
    std::int32_t requestedProtection{};

    Fixture() {
        thunk.fill(0xCCu);
        thunk[0] = 0xFFu;
        thunk[1] = 0x25u;
        const std::int32_t displacement = static_cast<std::int32_t>(Slot - Thunk - 6u);
        std::memcpy(thunk.data() + 2u, &displacement, sizeof(displacement));
    }

    PassiveImportSnapshot snapshot() const {
        PassiveImportSnapshot value{};
        value.pid = 72;
        value.imageBase = 0x100000u;
        value.thunk = Thunk;
        value.slot = Slot;
        value.originalTarget = Original;
        value.callbackAddress = Callback;
        value.executable.handle = 1;
        value.library.handle = 2;
        value.callbackModule.handle = 3;
        value.thunkRegion = {0x100000u, 0x104000u, 5u};
        value.slotRegion = {0x200000u, 0x204000u, 1u};
        value.targetRegion = {0x800000u, 0x804000u, 5u};
        value.callbackRegion = {0x900000u, 0x904000u, 5u};
        return value;
    }

    NativeRelroSystemOps ops() { return {this, pageSize, read, query, protect, compareExchange}; }

    static std::int32_t pageSize(void* raw) { return static_cast<Fixture*>(raw)->configuredPageSize; }

    static std::int32_t read(void* raw, std::uint64_t address, void* output, std::size_t bytes) {
        auto& self = *static_cast<Fixture*>(raw);
        if (self.readStatus != 0) return self.readStatus;
        if (address == Thunk && bytes == self.thunk.size()) { std::memcpy(output, self.thunk.data(), bytes); return 0; }
        if (address == Slot && bytes == sizeof(self.pointer)) { std::memcpy(output, &self.pointer, bytes); return 0; }
        return -90;
    }

    static std::int32_t query(void* raw, void* address, void** begin, void** end, std::int32_t* protection) {
        auto& self = *static_cast<Fixture*>(raw);
        if (self.queryStatus != 0) return self.queryStatus;
        const std::uint64_t value = reinterpret_cast<std::uint64_t>(address);
        ImportRegion region{};
        if (0x100000u <= value && value < 0x104000u) region = {0x100000u, 0x104000u, 5u};
        else if (0x200000u <= value && value < 0x204000u) region = {0x200000u, 0x204000u, static_cast<std::uint32_t>(self.protection)};
        else if (0x800000u <= value && value < 0x804000u) region = {0x800000u, 0x804000u, 5u};
        else if (0x900000u <= value && value < 0x904000u) region = {0x900000u, 0x904000u, 5u};
        else return -91;
        *begin = reinterpret_cast<void*>(region.begin);
        *end = reinterpret_cast<void*>(region.end);
        *protection = static_cast<std::int32_t>(region.protection);
        return 0;
    }

    static std::int32_t protect(void* raw, const void* address, std::size_t bytes, std::int32_t protection) {
        auto& self = *static_cast<Fixture*>(raw);
        ++self.rawProtectCalls;
        self.protectedPage = reinterpret_cast<std::uint64_t>(address);
        self.protectedBytes = bytes;
        self.requestedProtection = protection;
        if (self.protectStatus != 0) return self.protectStatus;
        if (self.denyRestore && protection == 1) return -33;
        self.protection = protection;
        return 0;
    }

    static bool compareExchange(void* raw, std::uint64_t address, std::uint64_t expected, std::uint64_t replacement) {
        auto& self = *static_cast<Fixture*>(raw);
        assert(address == Slot && self.protection == 3);
        if (self.rival) self.pointer = 0x800700u;
        if (self.pointer != expected) return false;
        self.pointer = replacement;
        return true;
    }
};

}

namespace Winshipping::Ps4 {

std::int32_t readCurrentProcessSafely(std::uint64_t, void*, std::size_t) { return -1; }

}

extern "C" std::int32_t sceKernelQueryMemoryProtection(void*, void**, void**, std::int32_t*) { return -1; }
extern "C" std::int32_t sceKernelMprotect(const void*, std::size_t, std::int32_t) { return -1; }

int main() {
    Fixture success;
    const auto installed = Winshipping::Ps4::Ingame::installOneShotRelroThroughSystemOps(success.snapshot(), success.ops());
    assert(installed.transaction && installed.transaction.callbackMayBeReferenced && !installed.transaction.pageMayBeWritable);
    assert(installed.pageSize == PageSize && installed.readCalls >= 3u && installed.queryCalls >= 8u && installed.protectCalls == 2u && installed.compareExchangeCalls == 1u);
    assert(installed.lastReadStatus == 0 && installed.lastQueryStatus == 0 && installed.lastProtectStatus == 0);
    assert(success.pointer == Callback && success.protection == 1 && success.rawProtectCalls == 2u && success.protectedPage == 0x200000u && success.protectedBytes == PageSize && success.requestedProtection == 1);

    Fixture invalidSize;
    invalidSize.configuredPageSize = 0x3000;
    const auto rejectedSize = Winshipping::Ps4::Ingame::installOneShotRelroThroughSystemOps(invalidSize.snapshot(), invalidSize.ops());
    assert(rejectedSize.transaction.error == OneShotRelroError::InvalidInput && rejectedSize.pageSize == 0x3000 && !rejectedSize.protectCalls);

    Fixture denied;
    denied.protectStatus = -22;
    const auto deniedReport = Winshipping::Ps4::Ingame::installOneShotRelroThroughSystemOps(denied.snapshot(), denied.ops());
    assert(deniedReport.transaction.error == OneShotRelroError::PermissionDenied && deniedReport.lastProtectStatus == -22 && deniedReport.protectCalls == 1u && !deniedReport.compareExchangeCalls && denied.pointer == Original);

    Fixture unreadable;
    unreadable.readStatus = -3;
    const auto readFailure = Winshipping::Ps4::Ingame::installOneShotRelroThroughSystemOps(unreadable.snapshot(), unreadable.ops());
    assert(readFailure.transaction.error == OneShotRelroError::SnapshotChanged && readFailure.lastReadStatus == -3 && !readFailure.protectCalls);

    Fixture unqueryable;
    unqueryable.queryStatus = -5;
    const auto queryFailure = Winshipping::Ps4::Ingame::installOneShotRelroThroughSystemOps(unqueryable.snapshot(), unqueryable.ops());
    assert(queryFailure.transaction.error == OneShotRelroError::SnapshotChanged && queryFailure.lastQueryStatus == -5 && !queryFailure.protectCalls);

    Fixture rival;
    rival.rival = true;
    const auto rivalReport = Winshipping::Ps4::Ingame::installOneShotRelroThroughSystemOps(rival.snapshot(), rival.ops());
    assert(rivalReport.transaction.error == OneShotRelroError::SlotChanged && rivalReport.compareExchangeCalls == 1u && rival.pointer == 0x800700u && rival.protection == 1);

    Fixture cannotRestore;
    cannotRestore.denyRestore = true;
    const auto retained = Winshipping::Ps4::Ingame::installOneShotRelroThroughSystemOps(cannotRestore.snapshot(), cannotRestore.ops());
    assert(retained.transaction.error == OneShotRelroError::InstalledPermissionUnverified && retained.transaction.callbackMayBeReferenced && retained.transaction.pageMayBeWritable);
    assert(retained.lastProtectStatus == -33 && retained.protectCalls == 2u && retained.compareExchangeCalls == 1u && cannotRestore.pointer == Callback && cannotRestore.protection == 3);

    const auto missing = Winshipping::Ps4::Ingame::installOneShotRelroThroughSystemOps(success.snapshot(), {});
    assert(missing.transaction.error == OneShotRelroError::InvalidInput && !missing.protectCalls);
    const auto inactive = Winshipping::Ps4::Ingame::installNativeOneShotRelro({});
    assert(inactive.transaction.error == OneShotRelroError::InvalidInput && inactive.pageSize > 0 && !inactive.protectCalls);
    return 0;
}
