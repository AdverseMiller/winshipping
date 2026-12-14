#include "platform/ps4/display/ingame/NativePassiveImportInspection.hpp"
#include "platform/ps4/display/ingame/KernelModuleInfoExAbi.hpp"

#include "platform/ps4/Offsets.hpp"
#include "platform/ps4/game/TargetGuard.hpp"
#include "platform/ps4/memory/NativeProcessMemory.hpp"

#include <GoldHEN.h>
#include <orbis/libkernel.h>

#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace {

using Winshipping::Ps4::Ingame::PassiveImportSnapshot;

constexpr std::uint64_t Eboot = 0x32000000u;
constexpr std::uint64_t Gnm = 0x800474000u;
constexpr std::uint64_t VideoOut = 0x800454000u;
bool videoOutClose{};
std::uint64_t thunkAddress() { return Eboot + (videoOutClose ? 0x0D384E60u : 0x0D38D620u); }
std::uint64_t slotAddress() { return Eboot + (videoOutClose ? 0x10CAE528u : 0x10CB2908u); }

std::map<std::uint64_t, std::vector<std::uint8_t>> memory;
std::uint64_t callbackRegionBegin{};
std::size_t moduleListCalls{};
std::size_t addressLookupCalls{};
bool wrongPackage{};
bool oversizedModuleList{};
bool omittedLibrary{};
bool omittedCallback{};
bool addressLookupRejected{};
bool invalidAddressModuleId{};
bool mismatchedAddressSegment{};
bool mismatchedCallbackAddressSegment{};
bool clearExtendedSize{};
bool trailingStandardReadOnlySegment{};
bool addressOutsideExecutableSegment{};
bool zeroLibraryFingerprint{};
bool unrelatedInfoFailure{};
bool unrelatedMalformedModule{};
bool zeroCallbackFingerprint{};
bool zeroExecutableHandle{};
const char* libraryNameOverride{};
const char* addressNameOverride{};
const char* callbackNameOverride{};
const char* callbackAddressNameOverride{};

void reset() {
    memory.clear();
    moduleListCalls = 0;
    addressLookupCalls = 0;
    wrongPackage = false;
    oversizedModuleList = false;
    omittedLibrary = false;
    omittedCallback = false;
    addressLookupRejected = false;
    invalidAddressModuleId = false;
    mismatchedAddressSegment = false;
    mismatchedCallbackAddressSegment = false;
    clearExtendedSize = false;
    trailingStandardReadOnlySegment = false;
    addressOutsideExecutableSegment = false;
    zeroLibraryFingerprint = false;
    unrelatedInfoFailure = false;
    unrelatedMalformedModule = false;
    zeroCallbackFingerprint = false;
    zeroExecutableHandle = false;
    libraryNameOverride = nullptr;
    addressNameOverride = nullptr;
    callbackNameOverride = nullptr;
    callbackAddressNameOverride = nullptr;
    const auto expected = Offsets::BuildString;
    auto& build = memory[Eboot + Offsets::BuildStringRva];
    build.resize(96u);
    for (std::size_t index = 0; index < expected.size(); ++index) build[index * 2u] = static_cast<std::uint8_t>(expected[index]);
    auto& thunk = memory[thunkAddress()];
    thunk.resize(16u, 0xCCu);
    thunk[0] = 0xFFu;
    thunk[1] = 0x25u;
    const std::int32_t displacement = videoOutClose ? static_cast<std::int32_t>(0x10CAE528u - 0x0D384E60u - 6u) : static_cast<std::int32_t>(0x10CB2908u - 0x0D38D620u - 6u);
    std::memcpy(thunk.data() + 2u, &displacement, sizeof(displacement));
    auto& slot = memory[slotAddress()];
    slot.resize(8u);
    const std::uint64_t target = videoOutClose ? VideoOut + 0xC0E0u : Gnm + 0x1690u;
    std::memcpy(slot.data(), &target, sizeof(target));
}

void fill(OrbisKernelModuleInfo* info, const char* name, std::uint64_t first, std::uint32_t size, std::int32_t protection, std::uint32_t fingerprint) {
    std::strcpy(info->name, name);
    info->segmentCount = 1;
    info->segmentInfo[0] = {reinterpret_cast<void*>(first), size, protection};
    info->fingerprint[0] = static_cast<std::uint8_t>(fingerprint);
}

void addTrailingSegments(OrbisKernelModuleInfo* info, std::uint64_t base) {
    info->segmentInfo[1] = {reinterpret_cast<void*>(base + 0x20000u), 0x1000u, 3};
    info->segmentInfo[2] = {reinterpret_cast<void*>(base + 0x22000u), 0x1000u, 1};
    info->segmentCount = 3u;
}

}

extern "C" int sys_sdk_proc_info(proc_info* info) {
    std::memset(info, 0, sizeof(*info));
    info->pid = 72;
    std::strcpy(info->name, "eboot.bin");
    std::strcpy(info->titleid, "CUSA07022");
    std::strcpy(info->version, wrongPackage ? "05.29" : "05.28");
    info->base_address = Eboot;
    return 0;
}

extern "C" int sys_sdk_proc_rw(proc_rw* request) {
    if (request->write_flags) return -1;
    const auto found = memory.find(request->address);
    if (found == memory.end() || request->length > found->second.size()) return -1;
    std::memcpy(request->data, found->second.data(), static_cast<std::size_t>(request->length));
    return 0;
}

extern "C" std::int32_t sceKernelGetModuleList(OrbisKernelModule* output, std::size_t bytes, std::size_t* available) {
    ++moduleListCalls;
    assert(bytes == 256u * sizeof(OrbisKernelModule));
    if (oversizedModuleList) { *available = 1025u; return 0; }
    std::size_t count{};
    output[count++] = zeroExecutableHandle ? 0 : 1;
    if (!omittedLibrary) output[count++] = 2;
    if (!omittedCallback) output[count++] = 3;
    if (unrelatedInfoFailure || unrelatedMalformedModule) output[count++] = 4;
    *available = count;
    return 0;
}

extern "C" std::int32_t sceKernelGetModuleInfo(OrbisKernelModule handle, OrbisKernelModuleInfo* info) {
    assert(info->size == sizeof(*info));
    if (handle == (zeroExecutableHandle ? 0 : 1)) {
        fill(info, "eboot.bin", Eboot, 0xEA30000u, 5, 1);
        info->segmentInfo[1] = {reinterpret_cast<void*>(Eboot + 0xEC00000u), 0x2200000u, 1};
        info->segmentCount = 2;
    } else if (handle == 2) {
        const std::uint64_t base = videoOutClose ? VideoOut : Gnm;
        const std::uint64_t target = base + (videoOutClose ? 0xC0E0u : 0x1690u);
        fill(info, libraryNameOverride ? libraryNameOverride : videoOutClose ? "libSceVideoOut.sprx" : "libSceGnmDriverForNeoMode.sprx", addressOutsideExecutableSegment ? target + 1u : base, videoOutClose ? 0x18000u : 0xC000u, 5, zeroLibraryFingerprint ? 0u : 2u);
        if (trailingStandardReadOnlySegment) addTrailingSegments(info, base);
    } else if (handle == 3) {
        const std::uint64_t callback = videoOutClose ? reinterpret_cast<std::uint64_t>(&sceVideoOutClose) : reinterpret_cast<std::uint64_t>(&sceGnmSubmitAndFlipCommandBuffers);
        fill(info, callbackNameOverride ? callbackNameOverride : "NativeSnapshotProbe.prx", addressOutsideExecutableSegment ? callback + 1u : callbackRegionBegin, 0x1000u, 5, zeroCallbackFingerprint ? 0u : 3u);
        if (trailingStandardReadOnlySegment) addTrailingSegments(info, callbackRegionBegin);
    }
    else if (handle == 4 && unrelatedInfoFailure) return -1;
    else if (handle == 4 && unrelatedMalformedModule) { fill(info, "unrelated.prx", 0xA0000000u, 0x1000u, 5, 4); info->segmentCount = 5; }
    else return -1;
    return 0;
}

extern "C" std::int32_t winshippingKernelGetModuleInfoFromAddr(void* address, std::uint32_t flags, Winshipping::Ps4::Ingame::KernelModuleInfoExAbi* info) {
    ++addressLookupCalls;
    assert(flags == 1u && info->size == sizeof(*info));
    if (addressLookupRejected) return -1;
    const std::uint64_t callback = videoOutClose ? reinterpret_cast<std::uint64_t>(&sceVideoOutClose) : reinterpret_cast<std::uint64_t>(&sceGnmSubmitAndFlipCommandBuffers);
    if (reinterpret_cast<std::uint64_t>(address) == callback) {
        std::strcpy(info->name, callbackAddressNameOverride ? callbackAddressNameOverride : callbackNameOverride ? callbackNameOverride : "NativeSnapshotProbe.prx");
        info->id = invalidAddressModuleId ? -1 : 3;
        info->segmentCount = trailingStandardReadOnlySegment ? 2u : 1u;
        info->segmentInfo[0] = {reinterpret_cast<void*>(addressOutsideExecutableSegment ? callback + 1u : callbackRegionBegin), mismatchedCallbackAddressSegment ? 0x2000u : 0x1000u, 5};
        if (trailingStandardReadOnlySegment) info->segmentInfo[1] = {reinterpret_cast<void*>(callbackRegionBegin + 0x20000u), 0x1000u, 3};
        if (clearExtendedSize) info->size = 0u;
        return 0;
    }
    const std::uint64_t expected = videoOutClose ? VideoOut + 0xC0E0u : Gnm + 0x1690u;
    if (reinterpret_cast<std::uint64_t>(address) != expected && reinterpret_cast<std::uint64_t>(address) != expected + 8u) return -1;
    std::strcpy(info->name, addressNameOverride ? addressNameOverride : libraryNameOverride ? libraryNameOverride : videoOutClose ? "libSceVideoOut.sprx" : "libSceGnmDriverForNeoMode.sprx");
    info->id = invalidAddressModuleId ? -1 : 2;
    info->segmentCount = trailingStandardReadOnlySegment ? 2u : 1u;
    info->segmentInfo[0] = {reinterpret_cast<void*>(addressOutsideExecutableSegment ? expected + 1u : videoOutClose ? VideoOut : Gnm), videoOutClose ? 0x18000u : 0xC000u, 5};
    if (mismatchedAddressSegment) info->segmentInfo[0].size += 0x1000u;
    if (trailingStandardReadOnlySegment) info->segmentInfo[1] = {reinterpret_cast<void*>((videoOutClose ? VideoOut : Gnm) + 0x20000u), 0x1000u, 3};
    if (clearExtendedSize) info->size = 0u;
    return 0;
}

extern "C" std::int32_t sceKernelQueryMemoryProtection(void* address, void** begin, void** end, std::int32_t* protection) {
    const auto value = reinterpret_cast<std::uint64_t>(address);
    const std::array<Winshipping::Ps4::Ingame::ImportRegion, 4> regions{{{Eboot, Eboot + 0xEA30000u, 5}, {Eboot + 0xEC00000u, Eboot + 0x10E00000u, 1}, {videoOutClose ? VideoOut : Gnm, videoOutClose ? VideoOut + 0x18000u : Gnm + 0xC000u, 5}, {callbackRegionBegin, callbackRegionBegin + 0x1000u, 5}}};
    for (const auto& region : regions) {
        if (region.begin <= value && value < region.end) {
            *begin = reinterpret_cast<void*>(region.begin);
            *end = reinterpret_cast<void*>(region.end);
            *protection = static_cast<std::int32_t>(region.protection);
            return 0;
        }
    }
    return -1;
}

extern "C" std::int32_t sceGnmSubmitAndFlipCommandBuffers(std::uint32_t, void*[], std::uint32_t*, void*[], std::uint32_t*, std::uint32_t, std::uint32_t, std::uint32_t, std::uint64_t) { return 0; }
extern "C" std::int32_t sceVideoOutClose(std::int32_t) { return 0; }

int main() {
    callbackRegionBegin = reinterpret_cast<std::uint64_t>(&sceGnmSubmitAndFlipCommandBuffers) & ~0xFFFULL;
    reset();
    Winshipping::Ps4::NativeProcessMemory nativeMemory{sceKernelQueryMemoryProtection, ORBIS_KERNEL_PROT_CPU_READ, [](std::uint64_t address, void* destination, std::size_t bytes) { proc_rw request{address, destination, bytes, 0}; return sys_sdk_proc_rw(&request); }};
    std::string error;
    const auto executable = Winshipping::Ps4::Game::guardedExecutable(nativeMemory, error);
    assert(executable && executable->pid == 72 && executable->imageBase == Eboot && moduleListCalls == 1);
    PassiveImportSnapshot snapshot{};
    assert(Winshipping::Ps4::Ingame::inspectNativeGnmSubmitAndFlipImport(&sceGnmSubmitAndFlipCommandBuffers, snapshot));
    assert(snapshot.originalTarget == Gnm + 0x1690u && snapshot.callbackModule.handle == 3 && moduleListCalls == 6);
    assert(addressLookupCalls == 0);
    reset();
    omittedLibrary = true;
    assert(Winshipping::Ps4::Ingame::inspectNativeGnmSubmitAndFlipImport(&sceGnmSubmitAndFlipCommandBuffers, snapshot));
    assert(snapshot.originalTarget == Gnm + 0x1690u && snapshot.library.handle == 2 && addressLookupCalls == 2);
    reset();
    omittedCallback = true;
    assert(Winshipping::Ps4::Ingame::inspectNativeGnmSubmitAndFlipImport(&sceGnmSubmitAndFlipCommandBuffers, snapshot));
    assert(snapshot.callbackModule.handle == 3 && addressLookupCalls == 2);
    reset();
    omittedLibrary = true;
    omittedCallback = true;
    assert(Winshipping::Ps4::Ingame::inspectNativeGnmSubmitAndFlipImport(&sceGnmSubmitAndFlipCommandBuffers, snapshot));
    assert(snapshot.library.handle == 2 && snapshot.callbackModule.handle == 3 && addressLookupCalls == 4);
    reset();
    omittedLibrary = true;
    omittedCallback = true;
    clearExtendedSize = true;
    trailingStandardReadOnlySegment = true;
    assert(Winshipping::Ps4::Ingame::inspectNativeGnmSubmitAndFlipImport(&sceGnmSubmitAndFlipCommandBuffers, snapshot));
    assert(snapshot.library.segmentCount == 3u && snapshot.callbackModule.segmentCount == 3u && addressLookupCalls == 4);
    reset();
    omittedLibrary = true;
    addressOutsideExecutableSegment = true;
    Winshipping::Ps4::Ingame::NativePassiveImportDiagnostic containmentDiagnostic{};
    assert(!Winshipping::Ps4::Ingame::inspectNativePassiveImport(Winshipping::Ps4::Ingame::PassiveImport::GnmSubmitAndFlip, reinterpret_cast<std::uint64_t>(&sceGnmSubmitAndFlipCommandBuffers), snapshot, &containmentDiagnostic));
    assert(containmentDiagnostic.native == Winshipping::Ps4::Ingame::NativePassiveImportFailure::AddressTargetInvalid);
    reset();
    omittedCallback = true;
    addressOutsideExecutableSegment = true;
    containmentDiagnostic = {};
    assert(!Winshipping::Ps4::Ingame::inspectNativePassiveImport(Winshipping::Ps4::Ingame::PassiveImport::GnmSubmitAndFlip, reinterpret_cast<std::uint64_t>(&sceGnmSubmitAndFlipCommandBuffers), snapshot, &containmentDiagnostic));
    assert(containmentDiagnostic.native == Winshipping::Ps4::Ingame::NativePassiveImportFailure::AddressTargetInvalid);
    reset();
    omittedCallback = true;
    callbackAddressNameOverride = "unrelated.prx";
    Winshipping::Ps4::Ingame::NativePassiveImportDiagnostic callbackDiagnostic{};
    assert(!Winshipping::Ps4::Ingame::inspectNativePassiveImport(Winshipping::Ps4::Ingame::PassiveImport::GnmSubmitAndFlip, reinterpret_cast<std::uint64_t>(&sceGnmSubmitAndFlipCommandBuffers), snapshot, &callbackDiagnostic));
    assert(callbackDiagnostic.native == Winshipping::Ps4::Ingame::NativePassiveImportFailure::AddressModuleInvalid);
    reset();
    omittedCallback = true;
    callbackAddressNameOverride = "EarlyPixelDiagnostic.prx";
    callbackDiagnostic = {};
    assert(!Winshipping::Ps4::Ingame::inspectNativePassiveImport(Winshipping::Ps4::Ingame::PassiveImport::GnmSubmitAndFlip, reinterpret_cast<std::uint64_t>(&sceGnmSubmitAndFlipCommandBuffers), snapshot, &callbackDiagnostic));
    assert(callbackDiagnostic.native == Winshipping::Ps4::Ingame::NativePassiveImportFailure::AddressMetadataMismatch);
    reset();
    omittedCallback = true;
    mismatchedCallbackAddressSegment = true;
    callbackDiagnostic = {};
    assert(!Winshipping::Ps4::Ingame::inspectNativePassiveImport(Winshipping::Ps4::Ingame::PassiveImport::GnmSubmitAndFlip, reinterpret_cast<std::uint64_t>(&sceGnmSubmitAndFlipCommandBuffers), snapshot, &callbackDiagnostic));
    assert(callbackDiagnostic.native == Winshipping::Ps4::Ingame::NativePassiveImportFailure::AddressMetadataMismatch);
    reset();
    omittedCallback = true;
    zeroCallbackFingerprint = true;
    callbackDiagnostic = {};
    assert(!Winshipping::Ps4::Ingame::inspectNativePassiveImport(Winshipping::Ps4::Ingame::PassiveImport::GnmSubmitAndFlip, reinterpret_cast<std::uint64_t>(&sceGnmSubmitAndFlipCommandBuffers), snapshot, &callbackDiagnostic));
    assert(callbackDiagnostic.native == Winshipping::Ps4::Ingame::NativePassiveImportFailure::AddressFingerprintMissing);
    reset();
    omittedLibrary = true;
    addressLookupRejected = true;
    Winshipping::Ps4::Ingame::NativePassiveImportDiagnostic aliasDiagnostic{};
    assert(!Winshipping::Ps4::Ingame::inspectNativePassiveImport(Winshipping::Ps4::Ingame::PassiveImport::GnmSubmitAndFlip, reinterpret_cast<std::uint64_t>(&sceGnmSubmitAndFlipCommandBuffers), snapshot, &aliasDiagnostic));
    assert(aliasDiagnostic.inspection == Winshipping::Ps4::Ingame::PassiveImportFailure::LibraryModuleMissing && aliasDiagnostic.native == Winshipping::Ps4::Ingame::NativePassiveImportFailure::None);
    reset();
    omittedLibrary = true;
    invalidAddressModuleId = true;
    aliasDiagnostic = {};
    assert(!Winshipping::Ps4::Ingame::inspectNativePassiveImport(Winshipping::Ps4::Ingame::PassiveImport::GnmSubmitAndFlip, reinterpret_cast<std::uint64_t>(&sceGnmSubmitAndFlipCommandBuffers), snapshot, &aliasDiagnostic));
    assert(aliasDiagnostic.native == Winshipping::Ps4::Ingame::NativePassiveImportFailure::AddressModuleInvalid);
    reset();
    omittedLibrary = true;
    mismatchedAddressSegment = true;
    aliasDiagnostic = {};
    assert(!Winshipping::Ps4::Ingame::inspectNativePassiveImport(Winshipping::Ps4::Ingame::PassiveImport::GnmSubmitAndFlip, reinterpret_cast<std::uint64_t>(&sceGnmSubmitAndFlipCommandBuffers), snapshot, &aliasDiagnostic));
    assert(aliasDiagnostic.native == Winshipping::Ps4::Ingame::NativePassiveImportFailure::AddressMetadataMismatch);
    reset();
    omittedLibrary = true;
    addressNameOverride = "libSceVideoOut.sprx";
    aliasDiagnostic = {};
    assert(!Winshipping::Ps4::Ingame::inspectNativePassiveImport(Winshipping::Ps4::Ingame::PassiveImport::GnmSubmitAndFlip, reinterpret_cast<std::uint64_t>(&sceGnmSubmitAndFlipCommandBuffers), snapshot, &aliasDiagnostic));
    assert(aliasDiagnostic.native == Winshipping::Ps4::Ingame::NativePassiveImportFailure::AddressModuleInvalid);
    reset();
    omittedLibrary = true;
    zeroLibraryFingerprint = true;
    aliasDiagnostic = {};
    assert(!Winshipping::Ps4::Ingame::inspectNativePassiveImport(Winshipping::Ps4::Ingame::PassiveImport::GnmSubmitAndFlip, reinterpret_cast<std::uint64_t>(&sceGnmSubmitAndFlipCommandBuffers), snapshot, &aliasDiagnostic));
    assert(aliasDiagnostic.native == Winshipping::Ps4::Ingame::NativePassiveImportFailure::AddressFingerprintMissing);
    for (const char* name : {"libSceGnmDriverForNeoMode.prx", "libSceGnmDriver.sprx", "libSceGnmDriver.prx"}) {
        reset();
        libraryNameOverride = name;
        assert(Winshipping::Ps4::Ingame::inspectNativeGnmSubmitAndFlipImport(&sceGnmSubmitAndFlipCommandBuffers, snapshot));
        assert(std::strcmp(snapshot.library.name.data(), name) == 0 && snapshot.originalTarget == Gnm + 0x1690u);
    }
    reset();
    libraryNameOverride = "libSceGnmDriver.prx.extra";
    aliasDiagnostic = {};
    assert(!Winshipping::Ps4::Ingame::inspectNativePassiveImport(Winshipping::Ps4::Ingame::PassiveImport::GnmSubmitAndFlip, reinterpret_cast<std::uint64_t>(&sceGnmSubmitAndFlipCommandBuffers), snapshot, &aliasDiagnostic));
    assert(aliasDiagnostic.native == Winshipping::Ps4::Ingame::NativePassiveImportFailure::AddressModuleInvalid);
    reset();
    zeroExecutableHandle = true;
    assert(Winshipping::Ps4::Ingame::inspectNativeGnmSubmitAndFlipImport(&sceGnmSubmitAndFlipCommandBuffers, snapshot));
    assert(snapshot.executable.handle == 0 && snapshot.library.handle == 2 && snapshot.callbackModule.handle == 3);
    reset();
    unrelatedInfoFailure = true;
    assert(Winshipping::Ps4::Ingame::inspectNativeGnmSubmitAndFlipImport(&sceGnmSubmitAndFlipCommandBuffers, snapshot));
    reset();
    unrelatedMalformedModule = true;
    assert(Winshipping::Ps4::Ingame::inspectNativeGnmSubmitAndFlipImport(&sceGnmSubmitAndFlipCommandBuffers, snapshot));
    reset();
    wrongPackage = true;
    assert(!Winshipping::Ps4::Ingame::inspectNativeGnmSubmitAndFlipImport(&sceGnmSubmitAndFlipCommandBuffers, snapshot) && snapshot.pid == 0);
    reset();
    oversizedModuleList = true;
    assert(!Winshipping::Ps4::Game::guardedExecutable(nativeMemory, error));
    assert(!Winshipping::Ps4::Ingame::inspectNativeGnmSubmitAndFlipImport(&sceGnmSubmitAndFlipCommandBuffers, snapshot));
    videoOutClose = true;
    callbackRegionBegin = reinterpret_cast<std::uint64_t>(&sceVideoOutClose) & ~0xFFFULL;
    reset();
    assert(Winshipping::Ps4::Ingame::inspectNativeVideoOutCloseImport(&sceVideoOutClose, snapshot));
    assert(snapshot.thunk == thunkAddress() && snapshot.slot == slotAddress() && snapshot.originalTarget == VideoOut + 0xC0E0u && snapshot.library.handle == 2);
    reset();
    omittedLibrary = true;
    assert(Winshipping::Ps4::Ingame::inspectNativeVideoOutCloseImport(&sceVideoOutClose, snapshot));
    assert(snapshot.originalTarget == VideoOut + 0xC0E0u && snapshot.library.handle == 2 && addressLookupCalls == 2);
    reset();
    omittedLibrary = true;
    omittedCallback = true;
    callbackNameOverride = "winshipping-game.prx";
    assert(Winshipping::Ps4::Ingame::inspectNativeVideoOutCloseImport(&sceVideoOutClose, snapshot));
    assert(snapshot.library.handle == 2 && snapshot.callbackModule.handle == 3 && std::strcmp(snapshot.callbackModule.name.data(), "winshipping-game.prx") == 0 && addressLookupCalls == 4);
    for (const char* name : {"winshipping-production-06bd7dfdaec4.prx", "winshipping-production-06bd7dfd"}) {
        reset();
        omittedLibrary = true;
        omittedCallback = true;
        callbackNameOverride = name;
        assert(Winshipping::Ps4::Ingame::inspectNativeVideoOutCloseImport(&sceVideoOutClose, snapshot));
        assert(snapshot.library.handle == 2 && snapshot.callbackModule.handle == 3 && std::strcmp(snapshot.callbackModule.name.data(), name) == 0 && addressLookupCalls == 4);
    }
    for (const char* name : {"winshipping-production-06bd7df", "winshipping-production-06bd7dfg", "winshipping-production-06bd7dfdaec4.prx.old", "winshipping-production-06bd7dfdaec4", "winshipping-production-06BD7DFD"}) {
        reset();
        omittedCallback = true;
        callbackNameOverride = name;
        Winshipping::Ps4::Ingame::NativePassiveImportDiagnostic callbackDiagnostic{};
        assert(!Winshipping::Ps4::Ingame::inspectNativePassiveImport(Winshipping::Ps4::Ingame::PassiveImport::VideoOutClose, reinterpret_cast<std::uint64_t>(&sceVideoOutClose), snapshot, &callbackDiagnostic));
        assert(callbackDiagnostic.native == Winshipping::Ps4::Ingame::NativePassiveImportFailure::AddressModuleInvalid);
    }
    reset();
    libraryNameOverride = "libSceVideoOut.prx";
    assert(Winshipping::Ps4::Ingame::inspectNativeVideoOutCloseImport(&sceVideoOutClose, snapshot));
    assert(std::strcmp(snapshot.library.name.data(), "libSceVideoOut.prx") == 0 && snapshot.originalTarget == VideoOut + 0xC0E0u);
    reset();
    libraryNameOverride = "libSceVideoOutX.prx";
    aliasDiagnostic = {};
    assert(!Winshipping::Ps4::Ingame::inspectNativePassiveImport(Winshipping::Ps4::Ingame::PassiveImport::VideoOutClose, reinterpret_cast<std::uint64_t>(&sceVideoOutClose), snapshot, &aliasDiagnostic));
    assert(aliasDiagnostic.native == Winshipping::Ps4::Ingame::NativePassiveImportFailure::AddressModuleInvalid);
    reset();
    zeroCallbackFingerprint = true;
    Winshipping::Ps4::Ingame::NativePassiveImportDiagnostic diagnostic{};
    assert(!Winshipping::Ps4::Ingame::inspectNativeVideoOutCloseImport(&sceVideoOutClose, snapshot, diagnostic));
    assert(diagnostic.inspection == Winshipping::Ps4::Ingame::PassiveImportFailure::CallbackFingerprintMissing && diagnostic.native == Winshipping::Ps4::Ingame::NativePassiveImportFailure::None);
    return 0;
}
