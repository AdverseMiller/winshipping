#include "platform/ps4/display/ingame/PassiveImportInspection.hpp"

#include "platform/ps4/Offsets.hpp"

#include <array>
#include <cstring>
#include <limits>
#include <string_view>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uint64_t MaximumUserAddress = 1ull << 48;
constexpr std::uint32_t Read = 1u;
constexpr std::uint32_t Execute = 4u;
constexpr std::size_t MaximumModules = 4u;

struct ImportSpec {
    std::uint64_t thunkRva;
    std::uint64_t slotRva;
    std::uint64_t targetOffset;
    const char* library;
};

ImportSpec specification(PassiveImport which) {
    switch (which) {
        case PassiveImport::GnmSubmitAndFlip: return {0x0D38D620u, 0x10CB2908u, 0x1690u, "libSceGnmDriverForNeoMode.sprx"};
        case PassiveImport::VideoOutRegister: return {0x0D3859A0u, 0x10CAEAC8u, 0xB620u, "libSceVideoOut.sprx"};
        case PassiveImport::VideoOutUnregister: return {0x0D3858E0u, 0x10CAEA68u, 0xB5A0u, "libSceVideoOut.sprx"};
        case PassiveImport::VideoOutClose: return {0x0D384E60u, 0x10CAE528u, 0xC0E0u, "libSceVideoOut.sprx"};
    }
    return {};
}

bool address(std::uint64_t value) { return value >= 0x10000u && value < MaximumUserAddress; }
bool contains(const ImportRegion& region, std::uint64_t value, std::uint64_t bytes) { return region.begin <= value && value < region.end && bytes <= region.end - value; }
bool sameRegion(const ImportRegion& first, const ImportRegion& second) { return first.begin == second.begin && first.end == second.end && first.protection == second.protection; }
bool sameModule(const ImportModule& first, const ImportModule& second) {
    if (first.handle != second.handle || first.name != second.name || first.segmentCount != second.segmentCount || first.fingerprint != second.fingerprint) return false;
    for (std::size_t index = 0; index < first.segments.size(); ++index) {
        if (!sameRegion(first.segments[index], second.segments[index])) return false;
    }
    return true;
}

bool exactName(const ImportModule& module, const char* expected) {
    const std::size_t length = std::strlen(expected);
    return length < module.name.size() && std::memcmp(module.name.data(), expected, length) == 0 && module.name[length] == '\0';
}

bool nonemptyFingerprint(const ImportModule& module) {
    for (const auto byte : module.fingerprint) {
        if (byte) return true;
    }
    return false;
}

bool fail(PassiveImportFailure* failure, PassiveImportFailure reason) {
    if (failure) *failure = reason;
    return false;
}

bool moduleContains(const ImportModule& module, const ImportRegion& region, std::uint64_t value, std::uint64_t bytes, std::uint32_t protection) {
    if (!contains(region, value, bytes) || region.protection != protection) return false;
    for (std::uint32_t index = 0; index < module.segmentCount; ++index) {
        const auto& segment = module.segments[index];
        if (contains(segment, value, bytes) && segment.protection == protection) return true;
    }
    return false;
}

bool findModules(PassiveImportInspectionOps ops, const char* libraryName, std::uint64_t callbackAddress, ImportModule& executable, ImportModule& library, ImportModule& callbackModule, PassiveImportFailure* failure) {
    std::array<ImportModule, MaximumModules> modules{};
    std::size_t count{};
    if (!ops.modules(ops.context, modules.data(), modules.size(), count) || count > modules.size()) return fail(failure, PassiveImportFailure::ModuleEnumerationRejected);
    bool foundExecutable{};
    bool foundLibrary{};
    bool foundCallback{};
    for (std::size_t index = 0; index < count; ++index) {
        const auto& module = modules[index];
        if (module.segmentCount == 0 || module.segmentCount > module.segments.size()) return fail(failure, PassiveImportFailure::InvalidModule);
        if (exactName(module, "eboot.bin")) {
            if (foundExecutable) return fail(failure, PassiveImportFailure::DuplicateModule);
            if (!nonemptyFingerprint(module)) return fail(failure, PassiveImportFailure::ExecutableFingerprintMissing);
            executable = module;
            foundExecutable = true;
        } else if (exactImportLibraryName(module.name.data(), module.name.size(), libraryName)) {
            if (foundLibrary) return fail(failure, PassiveImportFailure::DuplicateModule);
            if (!nonemptyFingerprint(module)) return fail(failure, PassiveImportFailure::LibraryFingerprintMissing);
            library = module;
            foundLibrary = true;
        }
        for (std::uint32_t segment = 0; segment < module.segmentCount; ++segment) {
            if (module.segments[segment].protection != (Read | Execute) || !contains(module.segments[segment], callbackAddress, 1u)) continue;
            if (foundCallback) return fail(failure, PassiveImportFailure::DuplicateModule);
            if (!nonemptyFingerprint(module)) return fail(failure, PassiveImportFailure::CallbackFingerprintMissing);
            callbackModule = module;
            foundCallback = true;
        }
    }
    if (!foundExecutable) return fail(failure, PassiveImportFailure::ExecutableModuleMissing);
    if (!foundLibrary) return fail(failure, PassiveImportFailure::LibraryModuleMissing);
    if (!foundCallback) return fail(failure, PassiveImportFailure::CallbackModuleMissing);
    if (executable.handle == library.handle || callbackModule.handle == executable.handle || callbackModule.handle == library.handle) return fail(failure, PassiveImportFailure::ModuleAlias);
    return true;
}

bool buildMatches(PassiveImportInspectionOps ops, std::uint64_t base) {
    constexpr std::string_view expected = Offsets::BuildString;
    if (expected.empty() || expected.size() > 63u || Offsets::BuildStringRva >= MaximumUserAddress - base || (expected.size() + 1u) * 2u > MaximumUserAddress - base - Offsets::BuildStringRva) return false;
    std::array<std::uint8_t, 128> bytes{};
    if (!ops.read(ops.context, base + Offsets::BuildStringRva, bytes.data(), (expected.size() + 1u) * 2u)) return false;
    for (std::size_t index = 0; index < expected.size(); ++index) {
        if (bytes[index * 2u] != static_cast<std::uint8_t>(expected[index]) || bytes[index * 2u + 1u] != 0) return false;
    }
    return bytes[expected.size() * 2u] == 0 && bytes[expected.size() * 2u + 1u] == 0;
}

bool thunkMatches(PassiveImportInspectionOps ops, std::uint64_t thunk, std::uint64_t slot) {
    std::array<std::uint8_t, 16> bytes{};
    if (!ops.read(ops.context, thunk, bytes.data(), bytes.size()) || bytes[0] != 0xFF || bytes[1] != 0x25) return false;
    for (std::size_t index = 6; index < bytes.size(); ++index) {
        if (bytes[index] != 0xCC) return false;
    }
    std::int32_t displacement{};
    std::memcpy(&displacement, bytes.data() + 2, sizeof(displacement));
    const std::int64_t resolved = static_cast<std::int64_t>(thunk) + 6 + static_cast<std::int64_t>(displacement);
    return resolved >= 0 && static_cast<std::uint64_t>(resolved) == slot;
}

bool sample(PassiveImport which, std::uint64_t callbackAddress, PassiveImportInspectionOps ops, PassiveImportSnapshot& output, PassiveImportFailure* failure) {
    const auto spec = specification(which);
    if (!spec.library) return fail(failure, PassiveImportFailure::InvalidSpecification);
    if (!address(callbackAddress)) return fail(failure, PassiveImportFailure::InvalidCallback);
    if (!ops.identity(ops.context, output.pid, output.imageBase) || output.pid <= 0 || !address(output.imageBase) || (output.imageBase & 0xFFFu)) return fail(failure, PassiveImportFailure::IdentityRejected);
    if (!findModules(ops, spec.library, callbackAddress, output.executable, output.library, output.callbackModule, failure)) return false;
    output.callbackAddress = callbackAddress;
    if (output.executable.segments[0].begin != output.imageBase) return fail(failure, PassiveImportFailure::ExecutableMappingMismatch);
    if (!buildMatches(ops, output.imageBase)) return fail(failure, PassiveImportFailure::BuildMismatch);
    if (spec.thunkRva >= MaximumUserAddress - output.imageBase || spec.slotRva >= MaximumUserAddress - output.imageBase) return fail(failure, PassiveImportFailure::ImportAddressInvalid);
    output.thunk = output.imageBase + spec.thunkRva;
    output.slot = output.imageBase + spec.slotRva;
    if (!address(output.thunk) || !address(output.slot) || (output.slot & 7u)) return fail(failure, PassiveImportFailure::ImportAddressInvalid);
    if (!ops.query(ops.context, output.thunk, output.thunkRegion) || !ops.query(ops.context, output.slot, output.slotRegion) || !ops.query(ops.context, callbackAddress, output.callbackRegion)) return fail(failure, PassiveImportFailure::RegionQueryRejected);
    if (!moduleContains(output.executable, output.thunkRegion, output.thunk, 16u, Read | Execute) || !moduleContains(output.executable, output.slotRegion, output.slot, 8u, Read) || !moduleContains(output.callbackModule, output.callbackRegion, callbackAddress, 1u, Read | Execute)) return fail(failure, PassiveImportFailure::RegionMismatch);
    if (!thunkMatches(ops, output.thunk, output.slot)) return fail(failure, PassiveImportFailure::ThunkMismatch);
    if (!ops.read(ops.context, output.slot, &output.originalTarget, sizeof(output.originalTarget))) return fail(failure, PassiveImportFailure::SlotReadRejected);
    if (!address(output.originalTarget)) return fail(failure, PassiveImportFailure::TargetAddressInvalid);
    if (!ops.query(ops.context, output.originalTarget, output.targetRegion)) return fail(failure, PassiveImportFailure::TargetRegionQueryRejected);
    if (!moduleContains(output.library, output.targetRegion, output.originalTarget, 1u, Read | Execute)) return fail(failure, PassiveImportFailure::TargetMappingMismatch);
    const auto& code = output.library.segments[0];
    if (code.protection != (Read | Execute) || code.begin > MaximumUserAddress - spec.targetOffset || output.originalTarget != code.begin + spec.targetOffset) return fail(failure, PassiveImportFailure::TargetOffsetMismatch);
    return true;
}

bool sameSnapshot(const PassiveImportSnapshot& first, const PassiveImportSnapshot& second) {
    return first.pid == second.pid && first.imageBase == second.imageBase && first.thunk == second.thunk && first.slot == second.slot && first.originalTarget == second.originalTarget && first.callbackAddress == second.callbackAddress && sameModule(first.executable, second.executable) && sameModule(first.library, second.library) && sameModule(first.callbackModule, second.callbackModule) && sameRegion(first.thunkRegion, second.thunkRegion) && sameRegion(first.slotRegion, second.slotRegion) && sameRegion(first.targetRegion, second.targetRegion) && sameRegion(first.callbackRegion, second.callbackRegion);
}

}

bool exactImportLibraryName(const char* observed, std::size_t capacity, const char* expected) noexcept {
    if (!observed || !expected) return false;
    const auto matchesSpelling = [&](const char* name) {
        const std::size_t length = std::strlen(name);
        if (length >= capacity) return false;
        if (std::memcmp(observed, name, length) == 0 && observed[length] == '\0') return true;
        if (length < 5u || std::memcmp(name + length - 5u, ".sprx", 6u) != 0) return false;
        const std::size_t stemLength = length - 5u;
        return std::memcmp(observed, name, stemLength) == 0 && std::memcmp(observed + stemLength, ".prx", 5u) == 0;
    };
    if (matchesSpelling(expected)) return true;
    // The NeoMode GNM binary exports the shorter libSceGnmDriver module name.
    return std::strcmp(expected, "libSceGnmDriverForNeoMode.sprx") == 0 && matchesSpelling("libSceGnmDriver.sprx");
}

std::uint64_t passiveImportSlotRva(PassiveImport which) noexcept { return specification(which).slotRva; }

bool inspectPassiveImport(PassiveImport which, std::uint64_t callbackAddress, PassiveImportInspectionOps ops, PassiveImportSnapshot& output, PassiveImportFailure* failure) {
    output = {};
    if (failure) *failure = PassiveImportFailure::None;
    if (!ops.identity || !ops.modules || !ops.read || !ops.query) return fail(failure, PassiveImportFailure::InvalidOperations);
    PassiveImportSnapshot first{};
    PassiveImportSnapshot second{};
    if (!sample(which, callbackAddress, ops, first, failure) || !sample(which, callbackAddress, ops, second, failure)) return false;
    if (!sameSnapshot(first, second)) return fail(failure, PassiveImportFailure::SnapshotChanged);
    std::int32_t finalPid{};
    std::uint64_t finalBase{};
    if (!ops.identity(ops.context, finalPid, finalBase) || finalPid != second.pid || finalBase != second.imageBase) return fail(failure, PassiveImportFailure::FinalIdentityChanged);
    output = second;
    return true;
}

}
