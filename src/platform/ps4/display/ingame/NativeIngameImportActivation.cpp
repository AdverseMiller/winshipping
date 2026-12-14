#include "platform/ps4/display/ingame/NativeIngameImportActivation.hpp"

#include "platform/ps4/display/ingame/ProcessLifetimeImportPin.hpp"

#include <array>
#include <cstring>
#include <utility>

namespace Winshipping::Ps4::Ingame {
namespace {

class MutationEpoch final {
public:
    explicit MutationEpoch(std::atomic<std::uint64_t>& epoch) : epoch_(epoch) { epoch_.fetch_add(1u, std::memory_order_acq_rel); }
    ~MutationEpoch() { epoch_.fetch_add(1u, std::memory_order_release); }
    MutationEpoch(const MutationEpoch&) = delete;
    MutationEpoch& operator=(const MutationEpoch&) = delete;

private:
    std::atomic<std::uint64_t>& epoch_;
};

std::atomic<bool> installationStarted{false};

bool sameRegion(const ImportRegion& first, const ImportRegion& second) { return first.begin == second.begin && first.end == second.end && first.protection == second.protection; }

bool sameModule(const ImportModule& first, const ImportModule& second) {
    if (first.handle != second.handle || first.name != second.name || first.segmentCount != second.segmentCount || first.fingerprint != second.fingerprint) return false;
    for (std::size_t index = 0; index < first.segments.size(); ++index) {
        if (!sameRegion(first.segments[index], second.segments[index])) return false;
    }
    return true;
}

bool exactName(const ImportModule& module, const char* name) {
    const std::size_t length = std::strlen(name);
    return length < module.name.size() && std::memcmp(module.name.data(), name, length) == 0 && module.name[length] == '\0';
}

bool validVideoOutLibrary(const ImportModule& module) { return exactImportLibraryName(module.name.data(), module.name.size(), "libSceVideoOut.sprx"); }
bool validGnmLibrary(const ImportModule& module) { return exactImportLibraryName(module.name.data(), module.name.size(), "libSceGnmDriverForNeoMode.sprx"); }

bool validSnapshot(const PassiveImportSnapshot& value) {
    return value.pid > 0 && value.imageBase >= 0x10000u && value.thunk >= 0x10000u && value.slot >= 0x10000u && !(value.slot & 7u) && value.originalTarget >= 0x10000u && value.callbackAddress >= 0x10000u && value.originalTarget != value.callbackAddress && exactName(value.executable, "eboot.bin") && value.executable.handle != value.library.handle && value.executable.handle != value.callbackModule.handle && value.library.handle != value.callbackModule.handle && value.slotRegion.protection == 1u && value.thunkRegion.protection == 5u && value.targetRegion.protection == 5u && value.callbackRegion.protection == 5u;
}

bool sameProcessAndCallback(const PassiveImportSnapshot& first, const PassiveImportSnapshot& second) { return first.pid == second.pid && first.imageBase == second.imageBase && sameModule(first.executable, second.executable) && sameModule(first.callbackModule, second.callbackModule); }

bool distinct(const PassiveImportSnapshot& first, const PassiveImportSnapshot& second) { return first.slot != second.slot && first.thunk != second.thunk && first.callbackAddress != second.callbackAddress; }

std::array<PassiveImportSnapshot, 3> videoOutArray(const NativePassiveVideoOutImports& imports) { return {{imports.registration, imports.unregistration, imports.closure}}; }

bool validVideoOut(const NativePassiveVideoOutImports& imports) {
    const auto values = videoOutArray(imports);
    if (values[0].callbackAddress != reinterpret_cast<std::uint64_t>(&winshipping_ps4_passive_videoout_register) || values[1].callbackAddress != reinterpret_cast<std::uint64_t>(&winshipping_ps4_passive_videoout_unregister) || values[2].callbackAddress != reinterpret_cast<std::uint64_t>(&winshipping_ps4_passive_videoout_close)) return false;
    for (const auto& value : values) {
        if (!validSnapshot(value) || !validVideoOutLibrary(value.library)) return false;
    }
    for (std::size_t first = 0; first < values.size(); ++first) {
        for (std::size_t second = first + 1u; second < values.size(); ++second) {
            if (!sameProcessAndCallback(values[first], values[second]) || !sameModule(values[first].library, values[second].library) || !distinct(values[first], values[second])) return false;
        }
    }
    return true;
}

}

NativeIngameImportActivation::NativeIngameImportActivation(const NativePassiveVideoOutImports& videoOut, std::shared_ptr<VideoOutRegistrationTracker> tracker, IngameImportInstallOps ops) : videoOut_(videoOut), tracker_(std::move(tracker)), ops_(ops) {}

std::shared_ptr<NativeIngameImportActivation> NativeIngameImportActivation::create(GpuMode verifiedGpuMode, std::shared_ptr<VideoOutRegistrationTracker> tracker, IngameImportInstallOps ops, NativePassiveVideoOutImports& output) {
    output = {};
    if (!tracker || !ops.sameProcess || !ops.install || !ops.installed || (verifiedGpuMode != GpuMode::Base && verifiedGpuMode != GpuMode::Neo)) return {};
    NativePassiveVideoOutImports prepared{};
    if (!prepareNativePassiveVideoOutCallbacks(verifiedGpuMode, tracker, prepared) || !validVideoOut(prepared)) return {};
    output = prepared;
    return std::shared_ptr<NativeIngameImportActivation>(new NativeIngameImportActivation(prepared, std::move(tracker), ops));
}

bool NativeIngameImportActivation::prepareAndBindGnm(NativeIntegratedGnmSetup setup, PassiveImportSnapshot& output) {
    std::lock_guard<std::mutex> lock(mutex_);
    output = {};
    if (state_.load(std::memory_order_acquire) != State::Prepared || !setup.registrations || setup.registrations.get() != tracker_.get()) return false;
    setup.videoOutGate = videoOutGate();
    PassiveImportSnapshot gnm{};
    if (!prepareNativeIntegratedGnmCallback(setup, gnm) || !validSnapshot(gnm) || gnm.callbackAddress != reinterpret_cast<std::uint64_t>(&winshipping_ps4_integrated_gnm_submit) || !validGnmLibrary(gnm.library) || !sameProcessAndCallback(videoOut_.registration, gnm) || gnm.library.handle == videoOut_.registration.library.handle) return false;
    for (const auto& videoOut : videoOutArray(videoOut_)) {
        if (!distinct(videoOut, gnm)) return false;
    }
    MutationEpoch mutation(sequence_);
    gnm_ = gnm;
    output = gnm;
    state_.store(State::Bound, std::memory_order_release);
    return true;
}

NativeVideoOutInstallationGate NativeIngameImportActivation::videoOutGate() { return {shared_from_this(), gateCallback, quickReadyCallback, gateSequenceCallback}; }

bool NativeIngameImportActivation::verifyVideoOut() const noexcept {
    for (const auto& snapshot : videoOutArray(videoOut_)) {
        if (!ops_.installed(ops_.context, snapshot)) return false;
    }
    return true;
}

bool NativeIngameImportActivation::videoOutSlotsInstalled() const noexcept {
    return state_.load(std::memory_order_acquire) == State::Installed && verifyVideoOut() && ops_.installed(ops_.context, gnm_);
}

bool NativeIngameImportActivation::compositorInstalled() const noexcept { return state_.load(std::memory_order_acquire) == State::Installed && verifyVideoOut() && ops_.installed(ops_.context, gnm_); }

std::uint64_t NativeIngameImportActivation::sequence() const noexcept { return sequence_.load(std::memory_order_acquire); }

bool NativeIngameImportActivation::gateCallback(void* context) noexcept { return context && static_cast<NativeIngameImportActivation*>(context)->videoOutSlotsInstalled(); }
bool NativeIngameImportActivation::quickReadyCallback(void* context) noexcept { return context && static_cast<NativeIngameImportActivation*>(context)->state_.load(std::memory_order_acquire) == State::Installed; }
std::uint64_t NativeIngameImportActivation::gateSequenceCallback(void* context) noexcept { return context ? static_cast<NativeIngameImportActivation*>(context)->sequence() : 0u; }

IngameImportInstallReport NativeIngameImportActivation::installOnce() {
    std::lock_guard<std::mutex> lock(mutex_);
    IngameImportInstallReport report{};
    if (state_.load(std::memory_order_acquire) != State::Bound) { report.error = gnm_.slot ? IngameImportInstallError::AlreadyAttempted : IngameImportInstallError::MissingGnm; return report; }
    if (!ops_.sameProcess(ops_.context, videoOut_.registration)) { report.error = IngameImportInstallError::ProcessChanged; return report; }
    bool expected{};
    if (!installationStarted.compare_exchange_strong(expected, true, std::memory_order_acq_rel, std::memory_order_acquire)) { report.error = IngameImportInstallError::AlreadyAttempted; return report; }
    if (!pinProcessLifetimeImportCallbacks()) { report.error = IngameImportInstallError::UnloadApproved; return report; }
    MutationEpoch mutation(sequence_);
    state_.store(State::Installing, std::memory_order_release);
    const auto fail = [&](IngameImportInstallError error) {
        state_.store(State::Incomplete, std::memory_order_release);
        report.error = error;
        if (error == IngameImportInstallError::VideoOutVerificationFailed || error == IngameImportInstallError::GnmVerificationFailed) report.pageMayBeWritable = true;
        report.callbackMayBeReferenced = processLifetimeImportCallbacksPinned();
        return report;
    };
    const auto videoOut = videoOutArray(videoOut_);
    for (std::size_t index = 0; index < videoOut.size(); ++index) {
        report.transactions[index] = ops_.install(ops_.context, videoOut[index]);
        ++report.attemptedSlots;
        report.pageMayBeWritable |= report.transactions[index].pageMayBeWritable;
        if (!report.transactions[index] || !ops_.installed(ops_.context, videoOut[index])) return fail(report.transactions[index] ? IngameImportInstallError::VideoOutVerificationFailed : IngameImportInstallError::VideoOutInstallFailed);
    }
    state_.store(State::VideoOutReady, std::memory_order_release);
    if (!verifyVideoOut()) return fail(IngameImportInstallError::VideoOutVerificationFailed);
    if (!ops_.sameProcess(ops_.context, gnm_)) return fail(IngameImportInstallError::ProcessChanged);
    report.transactions[3] = ops_.install(ops_.context, gnm_);
    ++report.attemptedSlots;
    report.pageMayBeWritable |= report.transactions[3].pageMayBeWritable;
    if (!report.transactions[3]) return fail(IngameImportInstallError::GnmInstallFailed);
    if (!verifyVideoOut() || !ops_.installed(ops_.context, gnm_)) return fail(IngameImportInstallError::GnmVerificationFailed);
    state_.store(State::Installed, std::memory_order_release);
    report.error = IngameImportInstallError::None;
    report.callbackMayBeReferenced = true;
    report.compositorInstalled = true;
    return report;
}

}
