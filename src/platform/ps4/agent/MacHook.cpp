#include "platform/ps4/agent/MacHook.hpp"
#include "platform/ps4/agent/MacCaller.hpp"
#include "platform/ps4/agent/MacInstallPlan.hpp"
#include "platform/ps4/agent/MacNoReplaceReason.hpp"

#include "platform/ps4/identity_trace/SlotPatch.h"
#include "platform/ps4/mac/MacConfig.h"
#include "platform/ps4/mac/MacModuleMaps.hpp"
#include "platform/ps4/mac/MacPltVerifier.h"
#include "platform/ps4/mac/MacSlotResolver.h"

#include <GoldHEN.h>
#include <orbis/Net.h>
#include <orbis/libkernel.h>

#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>

namespace Winshipping::Ps4::Agent {
namespace {

using GetMacAddress = std::int32_t (*)(OrbisNetEtherAddr*, std::int32_t);

std::atomic<MacHookState> hookState{MacHookState::Unavailable};
std::atomic<std::int32_t> lastError{};
std::atomic<std::uint32_t> installedMask{};
std::atomic<std::uintptr_t> getterAddress{};
std::atomic<std::uintptr_t> ebootRxBegin{};
std::atomic<std::uintptr_t> ebootRxEnd{};
std::atomic<std::uintptr_t> ebootSlotRegionBegin{};
std::atomic<std::uintptr_t> ebootSlotRegionEnd{};
std::atomic<std::uintptr_t> eosRxBegin{};
std::atomic<std::uintptr_t> eosRxEnd{};
std::atomic<std::uint64_t> realPacked{};
std::atomic<std::uint64_t> replacementPacked{};
std::atomic<bool> realValid{};
std::atomic<bool> replacementValid{};
std::atomic<bool> allowReplacement{};
std::atomic<std::uint64_t> calls{};
std::atomic<std::uint64_t> replacements{};
std::atomic<std::uint64_t> ebootCalls{};
std::atomic<std::uint64_t> ebootReplacements{};
std::atomic<std::uint64_t> eosCalls{};
std::atomic<std::uint64_t> eosReplacements{};
std::atomic<std::uint64_t> originalFailures{};
std::atomic<std::uint64_t> nullOutputs{};
std::atomic<std::uint64_t> nonzeroInterfaces{};
std::atomic<std::uint64_t> replacementDisabled{};
std::atomic<std::uint64_t> callerOther{};
std::atomic<std::uint64_t> postInstallDisables{};
__attribute__((used)) std::atomic<std::uint32_t> lastDisableReason{};
std::atomic<bool> everInstalled{};
SlotPatch ebootPatch{};
SlotPatch eosPatch{};
std::uintptr_t titleBase{};
std::uint64_t nextDiscoveryTick{};
std::uint64_t firstPinnedUnavailableTick{};
__attribute__((used)) std::atomic<std::uint32_t> pinnedUnavailableCount{};
__attribute__((used)) std::atomic<std::uint32_t> pinnedMismatchCount{};
__attribute__((used)) std::atomic<std::uint32_t> pinnedGraceExpiredCount{};
__attribute__((used)) std::atomic<std::uint32_t> pinnedWritableSlotTransientCount{};
__attribute__((used)) std::atomic<std::uint32_t> firstPinnedMismatchReason{};
__attribute__((used)) std::atomic<std::uint32_t> lastPinnedMismatchReason{};
bool started{};

enum class MacDisableReason : std::uint32_t { None, TitleMismatch, DiscoveryFailure, IdentityCollision, EbootVerification, InstallFailure };

void countNoReplacement(MacNoReplaceReason reason) {
    switch (reason) {
    case MacNoReplaceReason::OriginalFailure: originalFailures.fetch_add(1, std::memory_order_relaxed); break;
    case MacNoReplaceReason::NullOutput: nullOutputs.fetch_add(1, std::memory_order_relaxed); break;
    case MacNoReplaceReason::NonzeroInterface: nonzeroInterfaces.fetch_add(1, std::memory_order_relaxed); break;
    case MacNoReplaceReason::ReplacementDisabled: replacementDisabled.fetch_add(1, std::memory_order_relaxed); break;
    case MacNoReplaceReason::CallerOther: callerOther.fetch_add(1, std::memory_order_relaxed); break;
    case MacNoReplaceReason::None: break;
    }
}

void disableReplacement(MacDisableReason reason) {
    const bool wasAllowed = allowReplacement.exchange(false, std::memory_order_acq_rel);
    if (wasAllowed && everInstalled.load(std::memory_order_acquire)) {
        lastDisableReason.store(static_cast<std::uint32_t>(reason), std::memory_order_release);
        postInstallDisables.fetch_add(1, std::memory_order_acq_rel);
    }
}

std::uint64_t packAddress(const std::uint8_t* bytes) {
    std::uint64_t packed{};
    for (unsigned index = 0; index < 6; ++index) packed |= static_cast<std::uint64_t>(bytes[index]) << (index * 8);
    return packed;
}

void unpackAddress(std::uint64_t packed, std::uint8_t* bytes) {
    for (unsigned index = 0; index < 6; ++index) bytes[index] = static_cast<std::uint8_t>(packed >> (index * 8));
}

bool titleInfo(proc_info& info) {
    static constexpr char ExpectedContentId[] = "UP1477-CUSA07022_00-FORTNITETESTING1";
    if (sys_sdk_proc_info(&info) != 0 || info.pid <= 0) return false;
    if (std::memcmp(info.name, "eboot.bin", sizeof("eboot.bin")) != 0 || std::memcmp(info.titleid, "CUSA07022", sizeof("CUSA07022")) != 0 || std::memcmp(info.contentid, ExpectedContentId, sizeof(ExpectedContentId)) != 0) return false;
    return info.base_address >= 0x10000 && (info.base_address & 0xfff) == 0;
}

int secureRandom(void*, std::uint8_t* buffer, std::size_t length) {
    if (!buffer || !length) return -1;
    const int descriptor = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (descriptor < 0) return -1;
    std::size_t used{};
    while (used < length) {
        const ssize_t count = read(descriptor, buffer + used, length - used);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) { close(descriptor); return -1; }
        used += static_cast<std::size_t>(count);
    }
    return close(descriptor);
}

MacCaller callerModule(std::uintptr_t address) {
    const std::uintptr_t ebootBegin = ebootRxBegin.load(std::memory_order_acquire);
    const std::uintptr_t ebootEnd = ebootRxEnd.load(std::memory_order_acquire);
    const std::uintptr_t eosBegin = eosRxBegin.load(std::memory_order_acquire);
    const std::uintptr_t eosEnd = eosRxEnd.load(std::memory_order_acquire);
    return classifyMacCaller(address, ebootBegin, ebootEnd, eosBegin, eosEnd);
}

__attribute__((noinline, force_align_arg_pointer)) std::int32_t macGetterHook(OrbisNetEtherAddr* output, std::int32_t interfaceIndex) {
    calls.fetch_add(1, std::memory_order_relaxed);
    const std::uintptr_t returnAddress = reinterpret_cast<std::uintptr_t>(__builtin_return_address(0));
    const MacCaller caller = callerModule(returnAddress);
    if (caller == MacCaller::Eboot) ebootCalls.fetch_add(1, std::memory_order_relaxed);
    if (caller == MacCaller::Eos) eosCalls.fetch_add(1, std::memory_order_relaxed);
    const auto original = reinterpret_cast<GetMacAddress>(getterAddress.load(std::memory_order_acquire));
    if (!original) {
        countNoReplacement(MacNoReplaceReason::OriginalFailure);
        return static_cast<std::int32_t>(0x80020016u);
    }
    const std::int32_t result = original(output, interfaceIndex);
    if (result == 0 && output && interfaceIndex == 0) {
        realPacked.store(packAddress(output->data), std::memory_order_release);
        realValid.store(true, std::memory_order_release);
    }
    const MacNoReplaceReason reason = classifyMacNoReplaceReason(true, result, output != nullptr, interfaceIndex, allowReplacement.load(std::memory_order_acquire), caller);
    if (reason != MacNoReplaceReason::None) {
        countNoReplacement(reason);
        const bool failClosed = macNoReplaceMustFailClosed(reason, caller);
        if (output && failClosed) std::memset(output->data, 0, sizeof(output->data));
        if (failClosed) return static_cast<std::int32_t>(0x80020016u);
        return result;
    }
    unpackAddress(replacementPacked.load(std::memory_order_acquire), output->data);
    replacements.fetch_add(1, std::memory_order_relaxed);
    if (caller == MacCaller::Eboot) ebootReplacements.fetch_add(1, std::memory_order_relaxed);
    if (caller == MacCaller::Eos) eosReplacements.fetch_add(1, std::memory_order_relaxed);
    return result;
}

void sampleRealAddress() {
    if (realValid.load(std::memory_order_acquire)) return;
    const auto original = reinterpret_cast<GetMacAddress>(getterAddress.load(std::memory_order_acquire));
    if (!original) return;
    OrbisNetEtherAddr address{};
    if (original(&address, 0) != 0) return;
    realPacked.store(packAddress(address.data), std::memory_order_release);
    realValid.store(true, std::memory_order_release);
}

bool installModuleSlot(const Mac::ModuleMappings& module, std::uintptr_t getter, SlotPatch& patch, std::uint32_t bit) {
    if (!module.rxBegin || module.rxEnd <= module.rxBegin || !module.readOnlyCount) { lastError.store(-31); return false; }
    if (bit == 2u && !Mac::eosMappingsStillCurrent(module)) { lastError.store(-32); return false; }
    std::uintptr_t slot{};
    const int resolved = winshipping_mac_slot_resolve(module.readOnly.data(), module.readOnlyCount, getter, &slot);
    if (resolved != WINSHIPPING_MAC_SLOT_FOUND) { lastError.store(-40 + resolved); return false; }
    std::uintptr_t stub{};
    const int verified = winshipping_mac_plt_verify(module.rxBegin, module.rxEnd - module.rxBegin, slot, &stub);
    if (verified != 0) { lastError.store(-45 + verified); return false; }
    if (bit == 2u && !Mac::eosMappingsStillCurrent(module)) { lastError.store(-33); return false; }
    if (bit == 1u) {
        bool foundRegion{};
        for (std::size_t index = 0; index < module.readOnlyCount; ++index) {
            const WinshippingMacSlotRegion& region = module.readOnly[index];
            if (region.size >= sizeof(std::uintptr_t) && slot >= region.begin && slot - region.begin <= region.size - sizeof(std::uintptr_t)) {
                ebootSlotRegionBegin.store(region.begin, std::memory_order_release);
                ebootSlotRegionEnd.store(region.begin + region.size, std::memory_order_release);
                foundRegion = true;
                break;
            }
        }
        if (!foundRegion) { lastError.store(-35); return false; }
    }
    const int prepared = slot_patch_prepare(&patch, slot, static_cast<std::uint64_t>(getter), reinterpret_cast<std::uint64_t>(&macGetterHook));
    if (prepared != 0) { lastError.store(-50 + prepared); return false; }
    const int installed = slot_patch_install(&patch);
    if (patch.installed) everInstalled.store(true, std::memory_order_release);
    if (installed != 0) {
        if (patch.installed && slot_patch_restore(&patch) != 0) installedMask.fetch_or(bit, std::memory_order_release);
        lastError.store(-60 + installed);
        return false;
    }
    installedMask.fetch_or(bit, std::memory_order_release);
    return true;
}

bool ebootSlotStillVerified(const Mac::ModuleLayout& layout) {
    if (!(installedMask.load(std::memory_order_acquire) & 1u) || !ebootPatch.installed || layout.getter != getterAddress.load(std::memory_order_acquire) || ebootPatch.original != layout.getter || ebootPatch.replacement != reinterpret_cast<std::uint64_t>(&macGetterHook)) return false;
    if (layout.eboot.rxBegin != ebootRxBegin.load(std::memory_order_acquire) || layout.eboot.rxEnd != ebootRxEnd.load(std::memory_order_acquire)) return false;
    bool slotInReadOnly{};
    for (std::size_t index = 0; index < layout.eboot.readOnlyCount; ++index) {
        const WinshippingMacSlotRegion& region = layout.eboot.readOnly[index];
        if (region.size >= sizeof(std::uint64_t) && ebootPatch.address >= region.begin && ebootPatch.address - region.begin <= region.size - sizeof(std::uint64_t)) slotInReadOnly = true;
    }
    if (!slotInReadOnly) return false;
    return __atomic_load_n(reinterpret_cast<const std::uint64_t*>(ebootPatch.address), __ATOMIC_ACQUIRE) == ebootPatch.replacement;
}

bool retainVerifiedEboot(MacInstallPhase phase, MacInstallResult failure, const Mac::ModuleLayout* verifiedLayout) {
    if (phase != MacInstallPhase::Background || !(installedMask.load(std::memory_order_acquire) & 1u)) return false;
    proc_info info{};
    if (!titleInfo(info) || static_cast<std::uintptr_t>(info.base_address) != titleBase || !ebootPatch.installed || ebootPatch.original != getterAddress.load(std::memory_order_acquire) || ebootPatch.replacement != reinterpret_cast<std::uint64_t>(&macGetterHook)) return false;
    if (realValid.load(std::memory_order_acquire) && realPacked.load(std::memory_order_acquire) == replacementPacked.load(std::memory_order_acquire)) return false;
    const Mac::EbootHookWitness witness{titleBase, ebootRxEnd.load(std::memory_order_acquire), ebootSlotRegionBegin.load(std::memory_order_acquire), ebootSlotRegionEnd.load(std::memory_order_acquire), ebootPatch.address, ebootPatch.original, ebootPatch.replacement};
    const Mac::PinnedHookValidationResult detail = verifiedLayout ? (ebootSlotStillVerified(*verifiedLayout) ? Mac::PinnedHookValidationResult{Mac::PinnedHookValidation::Valid, Mac::PinnedHookMismatchReason::None} : Mac::PinnedHookValidationResult{Mac::PinnedHookValidation::Mismatch, Mac::PinnedHookMismatchReason::CurrentLayout}) : Mac::validatePinnedEbootHookDetailed(static_cast<std::uintptr_t>(info.base_address), witness);
    const Mac::PinnedHookValidation validation = detail.status;
    if (validation == Mac::PinnedHookValidation::Unavailable) pinnedUnavailableCount.fetch_add(1, std::memory_order_relaxed);
    if (validation == Mac::PinnedHookValidation::Unavailable && detail.writableSlotTransient) pinnedWritableSlotTransientCount.fetch_add(1, std::memory_order_relaxed);
    if (validation == Mac::PinnedHookValidation::Mismatch) {
        const std::uint32_t reason = static_cast<std::uint32_t>(detail.mismatchReason);
        std::uint32_t expected{};
        firstPinnedMismatchReason.compare_exchange_strong(expected, reason, std::memory_order_acq_rel);
        lastPinnedMismatchReason.store(reason, std::memory_order_release);
        pinnedMismatchCount.fetch_add(1, std::memory_order_release);
    }
    const bool withinGrace = Mac::pinnedHookValidationWithinGrace(validation, sceKernelReadTsc(), sceKernelGetTscFrequency(), firstPinnedUnavailableTick);
    if (validation == Mac::PinnedHookValidation::Unavailable && withinGrace && failure == MacInstallResult::DiscoveryFailed && allowReplacement.load(std::memory_order_acquire)) {
        lastError.store(-120, std::memory_order_release);
        hookState.store(MacHookState::Partial, std::memory_order_release);
        return true;
    }
    if (validation == Mac::PinnedHookValidation::Unavailable && !withinGrace && allowReplacement.load(std::memory_order_acquire)) pinnedGraceExpiredCount.fetch_add(1, std::memory_order_relaxed);
    if (!withinGrace) lastError.store(validation == Mac::PinnedHookValidation::Unavailable ? -130 : -131, std::memory_order_release);
    if (!preserveEbootOnInstallFailure(phase, failure, validation == Mac::PinnedHookValidation::Valid)) return false;
    allowReplacement.store(true, std::memory_order_release);
    hookState.store(MacHookState::Partial, std::memory_order_release);
    return true;
}

bool attemptMacInstall(MacInstallPhase phase) {
    proc_info info{};
    if (!titleInfo(info) || static_cast<std::uintptr_t>(info.base_address) != titleBase) { disableReplacement(MacDisableReason::TitleMismatch); lastError.store(-2); hookState.store(MacHookState::Failed, std::memory_order_release); return false; }
    Mac::ModuleLayout layout{};
    const Mac::MapDiscoveryStatus discovery = phase == MacInstallPhase::SynchronousEboot ? Mac::discoverEbootMappings(titleBase, layout) : Mac::discoverModuleMappings(titleBase, layout);
    const MacInstallPlan plan = planMacInstall(phase, discovery, installedMask.load(std::memory_order_acquire));
    if (!plan.discoveryReady) {
        lastError.store(-100 - static_cast<std::int32_t>(discovery));
        if (retainVerifiedEboot(phase, MacInstallResult::DiscoveryFailed, nullptr)) return true;
        disableReplacement(MacDisableReason::DiscoveryFailure);
        hookState.store(MacHookState::Failed, std::memory_order_release);
        return false;
    }
    firstPinnedUnavailableTick = 0;
    getterAddress.store(layout.getter, std::memory_order_release);
    sampleRealAddress();
    if (realValid.load(std::memory_order_acquire) && realPacked.load(std::memory_order_acquire) == replacementPacked.load(std::memory_order_acquire)) { disableReplacement(MacDisableReason::IdentityCollision); lastError.store(-21); hookState.store(MacHookState::Failed, std::memory_order_release); return false; }
    if ((installedMask.load(std::memory_order_acquire) & 1u) && !ebootSlotStillVerified(layout)) { disableReplacement(MacDisableReason::EbootVerification); lastError.store(-34); hookState.store(MacHookState::Failed, std::memory_order_release); return false; }
    const MacInstallResult result = executeMacInstallPlan(plan, [&](std::uint32_t bit) {
        const Mac::ModuleMappings& module = bit == 1u ? layout.eboot : layout.eos;
        if (bit == 1u) { ebootRxBegin.store(module.rxBegin, std::memory_order_release); ebootRxEnd.store(module.rxEnd, std::memory_order_release); }
        else { eosRxBegin.store(module.rxBegin, std::memory_order_release); eosRxEnd.store(module.rxEnd, std::memory_order_release); }
        return installModuleSlot(module, layout.getter, bit == 1u ? ebootPatch : eosPatch, bit);
    });
    if (result != MacInstallResult::Complete) {
        if (retainVerifiedEboot(phase, result, &layout)) return true;
        disableReplacement(MacDisableReason::InstallFailure);
        hookState.store(MacHookState::Failed, std::memory_order_release);
        return false;
    }
    sampleRealAddress();
    lastError.store(0, std::memory_order_release);
    allowReplacement.store(true, std::memory_order_release);
    hookState.store(installedMask.load(std::memory_order_acquire) == 3 ? MacHookState::Active : MacHookState::Partial, std::memory_order_release);
    return (installedMask.load(std::memory_order_acquire) & 1u) != 0;
}

}

bool macHookTitleAllowed() {
    proc_info info{};
    return titleInfo(info);
}

bool macHookCanUnload() { return !everInstalled.load(std::memory_order_acquire); }

bool macHookEbootActive() { return (installedMask.load(std::memory_order_acquire) & 1u) && allowReplacement.load(std::memory_order_acquire); }

void startMacHook() {
    if (started) return;
    hookState.store(MacHookState::Discovering, std::memory_order_release);
    proc_info info{};
    if (!titleInfo(info)) { lastError.store(-1); hookState.store(MacHookState::Failed); return; }
    titleBase = static_cast<std::uintptr_t>(info.base_address);
    WinshippingMacAddress address{};
    if (winshipping_mac_config_load_or_create(WINSHIPPING_PS4_MAC_CONFIG_PATH, &address, secureRandom, nullptr) != 0) { lastError.store(-20); hookState.store(MacHookState::Failed); return; }
    replacementPacked.store(packAddress(address.bytes), std::memory_order_release);
    replacementValid.store(true, std::memory_order_release);
    allowReplacement.store(true, std::memory_order_release);
    started = true;
}

std::int32_t installEbootMacHookSynchronously(MacInstallOrigin origin) {
    const char* stage = origin == MacInstallOrigin::ModuleStart ? "module_start" : "plugin_load";
    if (!started || !replacementValid.load(std::memory_order_acquire)) {
        const std::int32_t error = lastError.load(std::memory_order_acquire) ? lastError.load(std::memory_order_acquire) : -20;
        char message[112]{};
        std::snprintf(message, sizeof(message), "winshipping MAC: %s eboot failed code=%d\n", stage, error);
        sceKernelDebugOutText(0, message);
        return error;
    }
    if (attemptMacInstall(MacInstallPhase::SynchronousEboot)) {
        char message[112]{};
        std::snprintf(message, sizeof(message), "winshipping MAC: %s eboot slot installed\n", stage);
        sceKernelDebugOutText(0, message);
        return 0;
    }
    const std::int32_t error = lastError.load(std::memory_order_acquire) ? lastError.load(std::memory_order_acquire) : -90;
    char message[112]{};
    std::snprintf(message, sizeof(message), "winshipping MAC: %s eboot failed code=%d\n", stage, error);
    sceKernelDebugOutText(0, message);
    return error;
}

void tickMacHook() {
    if (!started || !replacementValid.load(std::memory_order_acquire)) return;
    const std::uint64_t frequency = sceKernelGetTscFrequency();
    const std::uint64_t now = sceKernelReadTsc();
    if (frequency < 1000000 || frequency > 100000000000ULL) { lastError.store(-22); hookState.store(MacHookState::Failed, std::memory_order_release); return; }
    if (now < nextDiscoveryTick) return;
    nextDiscoveryTick = now + frequency;
    sampleRealAddress();
    if (installedMask.load(std::memory_order_acquire) == 3) { hookState.store(allowReplacement.load(std::memory_order_acquire) ? MacHookState::Active : MacHookState::Failed, std::memory_order_release); return; }
    (void)attemptMacInstall(MacInstallPhase::Background);
}

MacStatus macHookStatus() {
    MacStatus status{};
    status.state = hookState.load(std::memory_order_acquire);
    status.installedMask = installedMask.load(std::memory_order_acquire);
    status.lastError = lastError.load(std::memory_order_acquire);
    status.realValid = realValid.load(std::memory_order_acquire) ? 1 : 0;
    status.replacementValid = replacementValid.load(std::memory_order_acquire) ? 1 : 0;
    status.observed = replacements.load(std::memory_order_relaxed) ? 1 : 0;
    if (status.realValid) unpackAddress(realPacked.load(std::memory_order_acquire), status.realAddress);
    if (status.replacementValid) unpackAddress(replacementPacked.load(std::memory_order_acquire), status.replacementAddress);
    status.calls = calls.load(std::memory_order_relaxed);
    status.replacements = replacements.load(std::memory_order_relaxed);
    status.ebootCalls = ebootCalls.load(std::memory_order_relaxed);
    status.ebootReplacements = ebootReplacements.load(std::memory_order_relaxed);
    status.eosCalls = eosCalls.load(std::memory_order_relaxed);
    status.eosReplacements = eosReplacements.load(std::memory_order_relaxed);
    return status;
}

int stopMacHook() {
    if (!started) return 0;
    if (!macHookCanUnload()) return -1;
    allowReplacement.store(false, std::memory_order_release);
    hookState.store(MacHookState::Unavailable, std::memory_order_release);
    started = false;
    return 0;
}

}
