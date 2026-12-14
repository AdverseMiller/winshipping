#include "platform/ps4/display/ingame/NativePassiveImportInspection.hpp"
#include "platform/ps4/display/ingame/KernelModuleInfoExAbi.hpp"

#include "platform/ps4/game/TargetGuard.hpp"
#include "platform/ps4/memory/NativeKernelRead.hpp"
#include "platform/ps4/memory/NativeProcessMemory.hpp"

#include <orbis/libkernel.h>

#include <array>
#include <cstring>
#include <string>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uint64_t MaximumUserAddress = 1ull << 48;
constexpr std::size_t ModuleListArgument = 1024u;
static_assert(sizeof(decltype(&sceGnmSubmitAndFlipCommandBuffers)) == sizeof(std::uint64_t));
static_assert(sizeof(decltype(&sceVideoOutRegisterBuffers)) == sizeof(std::uint64_t));
static_assert(sizeof(decltype(&sceVideoOutUnregisterBuffers)) == sizeof(std::uint64_t));
static_assert(sizeof(decltype(&sceVideoOutClose)) == sizeof(std::uint64_t));

struct Context {
    NativeProcessMemory memory{sceKernelQueryMemoryProtection, ORBIS_KERNEL_PROT_CPU_READ, readCurrentProcessSafely};
    std::uint64_t callbackAddress{};
    std::uint64_t imageBase{};
    PassiveImport which{};
    const char* library{};
    NativePassiveImportFailure failure{NativePassiveImportFailure::None};
};

bool exactName(const char* observed, const char* expected) {
    const std::size_t length = std::strlen(expected);
    return length < 256u && std::memcmp(observed, expected, length) == 0 && observed[length] == '\0';
}

const char* expectedLibrary(PassiveImport which) {
    switch (which) {
        case PassiveImport::GnmSubmitAndFlip: return "libSceGnmDriverForNeoMode.sprx";
        case PassiveImport::VideoOutRegister: return "libSceVideoOut.sprx";
        case PassiveImport::VideoOutUnregister: return "libSceVideoOut.sprx";
        case PassiveImport::VideoOutClose: return "libSceVideoOut.sprx";
    }
    return nullptr;
}

bool nativeIdentity(void* raw, std::int32_t& pid, std::uint64_t& base) {
    auto& context = *static_cast<Context*>(raw);
    std::string error;
    const auto identity = Game::guardedExecutable(context.memory, error);
    if (!identity) { context.failure = NativePassiveImportFailure::ExecutableGuardRejected; return false; }
    pid = identity->pid;
    base = identity->imageBase;
    context.imageBase = base;
    return true;
}

bool convertModule(Context& context, OrbisKernelModule handle, const OrbisKernelModuleInfo& info, ImportModule& converted) {
    if (info.segmentCount == 0 || info.segmentCount > 4) { context.failure = NativePassiveImportFailure::RequiredModuleInvalid; return false; }
    converted = {};
    converted.handle = handle;
    std::memcpy(converted.name.data(), info.name, converted.name.size());
    converted.segmentCount = info.segmentCount;
    std::memcpy(converted.fingerprint.data(), info.fingerprint, converted.fingerprint.size());
    for (std::uint32_t segment = 0; segment < info.segmentCount; ++segment) {
        const std::uint64_t begin = reinterpret_cast<std::uint64_t>(info.segmentInfo[segment].address);
        const std::uint64_t size = info.segmentInfo[segment].size;
        if (begin < 0x10000u || begin >= MaximumUserAddress || !size || size > MaximumUserAddress - begin || info.segmentInfo[segment].prot < 0) { context.failure = NativePassiveImportFailure::RequiredSegmentInvalid; return false; }
        converted.segments[segment] = {begin, begin + size, static_cast<std::uint32_t>(info.segmentInfo[segment].prot)};
    }
    return true;
}

bool nonemptyFingerprint(const OrbisKernelModuleInfo& info) {
    for (const std::uint8_t byte : info.fingerprint) {
        if (byte) return true;
    }
    return false;
}

bool productionCallbackModuleName(const char* observed) {
    constexpr char prefix[] = "winshipping-production-";
    constexpr std::size_t prefixLength = sizeof(prefix) - 1u;
    constexpr std::size_t truncatedLength = 31u;
    constexpr std::size_t digestLength = 12u;
    if (std::memcmp(observed, prefix, prefixLength) != 0) return false;
    for (std::size_t index = prefixLength; index < truncatedLength; ++index) {
        if (!((observed[index] >= '0' && observed[index] <= '9') || (observed[index] >= 'a' && observed[index] <= 'f'))) return false;
    }
    if (observed[truncatedLength] == '\0') return true;
    for (std::size_t index = truncatedLength; index < prefixLength + digestLength; ++index) {
        if (!((observed[index] >= '0' && observed[index] <= '9') || (observed[index] >= 'a' && observed[index] <= 'f'))) return false;
    }
    return std::memcmp(observed + prefixLength + digestLength, ".prx", 4u) == 0 && observed[prefixLength + digestLength + 4u] == '\0';
}

bool exactCallbackModuleName(const char* observed) {
    return exactName(observed, "winshipping-game.prx") || productionCallbackModuleName(observed) || exactName(observed, "EarlyPixelDiagnostic.prx") || exactName(observed, "NativeSnapshotProbe.prx") || exactName(observed, "winshipping_game_probe.prx");
}

bool acceptedAddressModuleName(const Context& context, const char* observed, bool callback) { return callback ? exactCallbackModuleName(observed) : exactImportLibraryName(observed, 256u, context.library); }

bool appendAddressResolvedModule(Context& context, std::uint64_t address, bool callback, ImportModule* output, std::size_t capacity, std::size_t& count) {
    if (address < 0x10000u || address >= MaximumUserAddress) { context.failure = NativePassiveImportFailure::AddressTargetInvalid; return false; }
    void* regionBegin{};
    void* regionEnd{};
    std::int32_t protection{};
    if (sceKernelQueryMemoryProtection(reinterpret_cast<void*>(address), &regionBegin, &regionEnd, &protection) != 0) return true;
    if (reinterpret_cast<std::uint64_t>(regionBegin) > address || reinterpret_cast<std::uint64_t>(regionEnd) <= address || protection != 5) { context.failure = NativePassiveImportFailure::AddressTargetInvalid; return false; }
    KernelModuleInfoExAbi extended{};
    extended.size = sizeof(extended);
    if (winshippingKernelGetModuleInfoFromAddr(reinterpret_cast<void*>(address), 1u, &extended) != 0) return true;
    if (extended.id < 0 || extended.segmentCount == 0 || extended.segmentCount > 4 || !acceptedAddressModuleName(context, extended.name, callback)) { context.failure = NativePassiveImportFailure::AddressModuleInvalid; return false; }
    OrbisKernelModuleInfo info{};
    info.size = sizeof(info);
    const auto handle = static_cast<OrbisKernelModule>(extended.id);
    if (sceKernelGetModuleInfo(handle, &info) != 0) { context.failure = NativePassiveImportFailure::AddressModuleInfoRejected; return false; }
    if (info.segmentCount < extended.segmentCount || info.segmentCount > 4 || !acceptedAddressModuleName(context, info.name, callback) || std::strcmp(info.name, extended.name) != 0) { context.failure = NativePassiveImportFailure::AddressMetadataMismatch; return false; }
    bool addressInExecutableSegment{};
    for (std::uint32_t segment = 0; segment < extended.segmentCount; ++segment) {
        if (info.segmentInfo[segment].address != extended.segmentInfo[segment].address || info.segmentInfo[segment].size != extended.segmentInfo[segment].size || info.segmentInfo[segment].prot != extended.segmentInfo[segment].prot) { context.failure = NativePassiveImportFailure::AddressMetadataMismatch; return false; }
        const std::uint64_t begin = reinterpret_cast<std::uint64_t>(info.segmentInfo[segment].address);
        if (info.segmentInfo[segment].prot == 5 && begin <= address && address - begin < info.segmentInfo[segment].size) addressInExecutableSegment = true;
    }
    if (!addressInExecutableSegment) { context.failure = NativePassiveImportFailure::AddressTargetInvalid; return false; }
    if (!nonemptyFingerprint(info)) { context.failure = NativePassiveImportFailure::AddressFingerprintMissing; return false; }
    if (count >= capacity) { context.failure = NativePassiveImportFailure::RequiredModuleInvalid; return false; }
    ImportModule converted{};
    if (!convertModule(context, handle, info, converted)) return false;
    output[count++] = converted;
    return true;
}

bool appendAddressResolvedLibrary(Context& context, ImportModule* output, std::size_t capacity, std::size_t& count) {
    const std::uint64_t slotRva = passiveImportSlotRva(context.which);
    if (!slotRva || context.imageBase >= MaximumUserAddress - slotRva) { context.failure = NativePassiveImportFailure::AddressTargetInvalid; return false; }
    std::uint64_t target{};
    if (readCurrentProcessSafely(context.imageBase + slotRva, &target, sizeof(target)) != 0) { context.failure = NativePassiveImportFailure::ProtectedReadRejected; return false; }
    if (!target) return true;
    return appendAddressResolvedModule(context, target, false, output, capacity, count);
}

bool nativeModules(void* raw, ImportModule* output, std::size_t capacity, std::size_t& count) {
    auto& context = *static_cast<Context*>(raw);
    if (!output || capacity < 3u || !context.library) { context.failure = NativePassiveImportFailure::InvalidModuleRequest; return false; }
    std::array<OrbisKernelModule, ModuleListArgument> handles{};
    std::size_t available{};
    if (sceKernelGetModuleList(handles.data(), ModuleListArgument, &available) != 0) { context.failure = NativePassiveImportFailure::ModuleListRejected; return false; }
    if (available > handles.size()) { context.failure = NativePassiveImportFailure::ModuleListTooLarge; return false; }
    count = 0;
    bool foundLibrary{};
    bool foundCallback{};
    for (std::size_t index = 0; index < available; ++index) {
        OrbisKernelModuleInfo info{};
        info.size = sizeof(info);
        if (sceKernelGetModuleInfo(handles[index], &info) != 0) continue;
        const bool expected = exactName(info.name, "eboot.bin") || exactImportLibraryName(info.name, sizeof(info.name), context.library);
        if (info.segmentCount == 0 || info.segmentCount > 4) {
            if (expected) { context.failure = NativePassiveImportFailure::RequiredModuleInvalid; return false; }
            continue;
        }
        bool containsCallback{};
        for (std::uint32_t segment = 0; segment < info.segmentCount; ++segment) {
            const std::uint64_t begin = reinterpret_cast<std::uint64_t>(info.segmentInfo[segment].address);
            const std::uint64_t size = info.segmentInfo[segment].size;
            if (begin <= context.callbackAddress && context.callbackAddress - begin < size) containsCallback = true;
        }
        if (!expected && !containsCallback) continue;
        if (count >= capacity) { context.failure = NativePassiveImportFailure::RequiredModuleInvalid; return false; }
        ImportModule converted{};
        if (!convertModule(context, handles[index], info, converted)) return false;
        if (exactImportLibraryName(info.name, sizeof(info.name), context.library)) foundLibrary = true;
        if (containsCallback) foundCallback = true;
        output[count++] = converted;
    }
    if (!foundLibrary && !appendAddressResolvedLibrary(context, output, capacity, count)) return false;
    if (!foundCallback && !appendAddressResolvedModule(context, context.callbackAddress, true, output, capacity, count)) return false;
    return true;
}

bool nativeRead(void* raw, std::uint64_t address, void* output, std::size_t bytes) {
    if (readCurrentProcessSafely(address, output, bytes) == 0) return true;
    static_cast<Context*>(raw)->failure = NativePassiveImportFailure::ProtectedReadRejected;
    return false;
}

bool nativeQuery(void* raw, std::uint64_t address, ImportRegion& output) {
    auto& context = *static_cast<Context*>(raw);
    void* begin{};
    void* end{};
    std::int32_t protection{};
    if (sceKernelQueryMemoryProtection(reinterpret_cast<void*>(address), &begin, &end, &protection) != 0 || protection < 0) { context.failure = NativePassiveImportFailure::QueryRejected; return false; }
    output = {reinterpret_cast<std::uint64_t>(begin), reinterpret_cast<std::uint64_t>(end), static_cast<std::uint32_t>(protection)};
    if (output.begin >= 0x10000u && output.begin <= address && address < output.end && output.end <= MaximumUserAddress) return true;
    context.failure = NativePassiveImportFailure::QueryInvalid;
    return false;
}

}

bool inspectNativePassiveImport(PassiveImport which, std::uint64_t callbackAddress, PassiveImportSnapshot& output, NativePassiveImportDiagnostic* diagnostic) {
    Context context{};
    context.callbackAddress = callbackAddress;
    context.which = which;
    context.library = expectedLibrary(which);
    PassiveImportFailure failure{};
    const bool result = inspectPassiveImport(which, callbackAddress, {&context, nativeIdentity, nativeModules, nativeRead, nativeQuery}, output, &failure);
    if (diagnostic) *diagnostic = {failure, context.failure};
    return result;
}

bool inspectNativeGnmSubmitAndFlipImport(decltype(&sceGnmSubmitAndFlipCommandBuffers) callback, PassiveImportSnapshot& output) { return inspectNativePassiveImport(PassiveImport::GnmSubmitAndFlip, reinterpret_cast<std::uint64_t>(callback), output); }
bool inspectNativeVideoOutRegisterImport(decltype(&sceVideoOutRegisterBuffers) callback, PassiveImportSnapshot& output) { return inspectNativePassiveImport(PassiveImport::VideoOutRegister, reinterpret_cast<std::uint64_t>(callback), output); }
bool inspectNativeVideoOutUnregisterImport(decltype(&sceVideoOutUnregisterBuffers) callback, PassiveImportSnapshot& output) { return inspectNativePassiveImport(PassiveImport::VideoOutUnregister, reinterpret_cast<std::uint64_t>(callback), output); }
bool inspectNativeVideoOutCloseImport(decltype(&sceVideoOutClose) callback, PassiveImportSnapshot& output) { return inspectNativePassiveImport(PassiveImport::VideoOutClose, reinterpret_cast<std::uint64_t>(callback), output); }
bool inspectNativeVideoOutRegisterImport(decltype(&sceVideoOutRegisterBuffers) callback, PassiveImportSnapshot& output, NativePassiveImportDiagnostic& diagnostic) { return inspectNativePassiveImport(PassiveImport::VideoOutRegister, reinterpret_cast<std::uint64_t>(callback), output, &diagnostic); }
bool inspectNativeVideoOutUnregisterImport(decltype(&sceVideoOutUnregisterBuffers) callback, PassiveImportSnapshot& output, NativePassiveImportDiagnostic& diagnostic) { return inspectNativePassiveImport(PassiveImport::VideoOutUnregister, reinterpret_cast<std::uint64_t>(callback), output, &diagnostic); }
bool inspectNativeVideoOutCloseImport(decltype(&sceVideoOutClose) callback, PassiveImportSnapshot& output, NativePassiveImportDiagnostic& diagnostic) { return inspectNativePassiveImport(PassiveImport::VideoOutClose, reinterpret_cast<std::uint64_t>(callback), output, &diagnostic); }

}
