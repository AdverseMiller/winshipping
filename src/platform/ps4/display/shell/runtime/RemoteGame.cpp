#include "platform/ps4/display/shell/runtime/RemoteGame.hpp"
#include "platform/ps4/display/shell/runtime/WallClock.hpp"

#include "overlay/BoxFrame.hpp"
#include "platform/ps4/Offsets.hpp"
#include "platform/ps4/assets/EmbeddedItemIcons.hpp"
#include "platform/ps4/game/RuntimeFovCircle.hpp"
#include "platform/ps4/WorldProbe.hpp"
#include "ui/ItemOverlay.hpp"

#include <algorithm>
#include <array>
#include <new>
#include <string>
#include <utility>

extern "C" {
__attribute__((visibility("default"))) Winshipping::Ps4::Shell::RemoteGameReadStats g_shellGameReadStats{};
}

namespace Winshipping::Ps4::Shell {
namespace {

constexpr auto DiscoveryDelay = std::chrono::seconds(1);
constexpr auto IdentityPeriod = std::chrono::seconds(2);

std::uint64_t benchmarkRead(Ps4debugProcessMemory& memory, std::uint64_t address, std::size_t length) {
    std::array<std::uint8_t, 4096> scratch{};
    std::array<std::uint64_t, 3> rounds{};
    for (auto& round : rounds) {
        const auto started = std::chrono::steady_clock::now();
        for (unsigned iteration = 0; iteration < 64; ++iteration) {
            if (memory.read(address, MutableBytes{scratch.data(), length}) != 0) return 0;
        }
        const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - started).count();
        round = static_cast<std::uint64_t>(std::max<std::int64_t>(elapsed, 0)) / 64u;
    }
    std::sort(rounds.begin(), rounds.end());
    return rounds[1];
}

void publishReadStats(std::int32_t pid, const Ps4debugReadStatistics& reads, std::uint64_t elapsedMicroseconds, bool captured) {
    __atomic_store_n(&g_shellGameReadStats.lastReadCalls, reads.calls, __ATOMIC_RELEASE);
    __atomic_store_n(&g_shellGameReadStats.lastReadBytes, reads.requestedBytes, __ATOMIC_RELEASE);
    __atomic_store_n(&g_shellGameReadStats.lastFailedReadCalls, reads.failedCalls, __ATOMIC_RELEASE);
    __atomic_store_n(&g_shellGameReadStats.lastCaptureMicroseconds, elapsedMicroseconds, __ATOMIC_RELEASE);
    std::uint64_t previous = __atomic_load_n(&g_shellGameReadStats.peakCaptureMicroseconds, __ATOMIC_RELAXED);
    while (elapsedMicroseconds > previous && !__atomic_compare_exchange_n(&g_shellGameReadStats.peakCaptureMicroseconds, &previous, elapsedMicroseconds, false, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
    if (captured) __atomic_add_fetch(&g_shellGameReadStats.completedCaptures, 1, __ATOMIC_RELAXED);
    else __atomic_add_fetch(&g_shellGameReadStats.failedCaptures, 1, __ATOMIC_RELAXED);
    __atomic_store_n(&g_shellGameReadStats.pid, pid, __ATOMIC_RELEASE);
    __atomic_store_n(&g_shellGameReadStats.state, captured ? 2 : 1, __ATOMIC_RELEASE);
}

}

RemoteGame::RemoteGame(RemoteTargetOps ops) : ops_(ops), icons_(Assets::embeddedItemIconCatalog()) {}

bool RemoteGame::clearScene() {
    const bool changed = attached_ || !draw_.empty();
    attached_ = false;
    draw_ = {};
    return changed;
}

void RemoteGame::reset() {
    clearScene();
    chestInteract_.reset();
    vehicleInteract_.reset();
    manualTeleport_.reset();
    flight_.reset();
    boatProjectile_.reset();
    noSweep_.reset();
    target_.reset();
    memory_.reset();
    pickups_.clear();
    actors_.clear();
    projection_.clear();
    nextDiscovery_ = {};
    nextIdentityCheck_ = {};
    __atomic_store_n(&g_shellGameReadStats.pid, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&g_shellGameReadStats.state, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&g_shellGameReadStats.medianRead96Nanoseconds, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&g_shellGameReadStats.medianRead4096Nanoseconds, 0, __ATOMIC_RELEASE);
}

bool RemoteGame::verifyCapture(ProcessMemory& memory, const Game::TargetIdentity& target, std::string& error) {
    if (!target_ || target_->pid != target.pid || target_->imageBase != target.imageBase) { error = "target changed"; return false; }
    const auto now = std::chrono::steady_clock::now();
    if (now >= nextIdentityCheck_) {
        if (!remoteTargetStillCurrent(ops_, *target_, error)) return false;
        nextIdentityCheck_ = now + IdentityPeriod;
    }
    const auto world = probeWorld(memory, target.imageBase, error);
    if (!world || world->world != target.world.world || world->gameState != target.world.gameState) { error = "target world changed during capture"; return false; }
    return true;
}

bool RemoteGame::verifyCallback(void* context, ProcessMemory& memory, const Game::TargetIdentity& target, std::string& error) {
    return static_cast<RemoteGame*>(context)->verifyCapture(memory, target, error);
}

bool RemoteGame::tick(const MenuSettings& settings, OverlayViewport viewport, std::chrono::steady_clock::time_point now) {
    if (!viewport || viewport.width != 1920 || viewport.height != 1080) return clearScene();
    std::string error;
    if (!target_) {
        if (now < nextDiscovery_) return false;
        RemoteDiscoveryStage stage{};
        target_ = discoverRemoteTarget(ops_, error, &stage);
        nextDiscovery_ = now + DiscoveryDelay;
        if (!target_) {
            __atomic_store_n(&g_shellGameReadStats.state, -static_cast<std::int32_t>(stage), __ATOMIC_RELEASE);
            return clearScene();
        }
        memory_.reset(new(std::nothrow) Ps4debugProcessMemory(target_->pid, ops_.read));
        if (!memory_) { reset(); return false; }
        const auto benchmarkAddress = target_->imageBase + Offsets::BuildStringRva;
        __atomic_store_n(&g_shellGameReadStats.medianRead96Nanoseconds, benchmarkRead(*memory_, benchmarkAddress, 96), __ATOMIC_RELEASE);
        __atomic_store_n(&g_shellGameReadStats.medianRead4096Nanoseconds, benchmarkRead(*memory_, benchmarkAddress, 4096), __ATOMIC_RELEASE);
        nextIdentityCheck_ = now + IdentityPeriod;
        __atomic_store_n(&g_shellGameReadStats.pid, target_->pid, __ATOMIC_RELEASE);
        __atomic_store_n(&g_shellGameReadStats.state, 1, __ATOMIC_RELEASE);
    }
    if (!memory_) { reset(); return false; }
    flight_.configure(target_->pid, target_->imageBase, settings);
    boatProjectile_.configure(target_->pid, target_->imageBase, settings.boatChestProjectile && !settings.cannonChestTeleport && !settings.vehicleFlyDebug && !settings.nearbyChestInteractDebug && !settings.vehicleInteractDebug);
    noSweep_.configure(target_->pid, target_->imageBase, settings.cannonNoSweepTest && !settings.cannonChestTeleport && !settings.vehicleFlyDebug && !settings.boatChestProjectile && !settings.nearbyChestInteractDebug && !settings.vehicleInteractDebug);
    memory_->beginReadStatistics();
    const auto started = std::chrono::steady_clock::now();
    const auto world = probeWorld(*memory_, target_->imageBase, error);
    if (!world) {
        const auto reads = memory_->endReadStatistics();
        const bool changed = clearScene();
        const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - started).count();
        publishReadStats(target_->pid, reads, static_cast<std::uint64_t>(std::max<std::int64_t>(elapsed, 0)), false);
        if (!remoteTargetStillCurrent(ops_, *target_, error)) { reset(); nextDiscovery_ = now + DiscoveryDelay; }
        return changed;
    }
    const Game::TargetIdentity identity{target_->pid, target_->imageBase, *world};
    const Game::CaptureTargetVerifier verifier{this, verifyCallback};
    Game::RuntimeScene scene;
    const bool captured = Game::captureRuntimeScene(*memory_, identity, viewport, settings, pickups_, actors_, scene, error, Game::ActorMarkerReadiness{false, false, false, true}, nullptr, &projection_, nullptr, &verifier);
    const auto reads = memory_->endReadStatistics();
    const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - started).count();
    publishReadStats(target_->pid, reads, static_cast<std::uint64_t>(std::max<std::int64_t>(elapsed, 0)), captured);
    if (!captured) {
        const bool changed = clearScene();
        if (!remoteTargetStillCurrent(ops_, *target_, error)) { reset(); nextDiscovery_ = now + DiscoveryDelay; }
        return changed;
    }
    const auto interactionNow = wallClockNow();
    const ActorProbeResult* nearbyActors = actors_.snapshot(std::chrono::steady_clock::now());
    const bool flightActive = settings.boatChestProjectile || settings.cannonNoSweepTest || (!settings.nearbyChestInteractDebug && !settings.vehicleInteractDebug && (settings.vehicleFlyDebug || settings.cannonChestTeleport));
    chestInteract_.tick(*memory_, target_->imageBase, *world, nearbyActors, !flightActive && settings.nearbyChestInteractDebug && !settings.vehicleInteractDebug, interactionNow);
    vehicleInteract_.tick(*memory_, target_->imageBase, *world, nearbyActors, !flightActive && settings.vehicleInteractDebug, interactionNow);
    static const MenuSettings manualDisabled{};
    manualTeleport_.tick(*memory_, target_->imageBase, *world, manualDisabled, interactionNow);
    Vancar::Ui::UiDrawList next;
    if (settings.boxes) {
        const Overlay::BoxPalette palette{settings.visibleColor, settings.occludedColor, settings.downedColor};
        for (const auto& player : scene.boxes) {
            const auto box = Overlay::stylePlayerBox(player, palette);
            next.addRectangle(box.x, box.y, box.width, box.height, 2, box.color);
        }
    }
    Game::drawRuntimeFovCircle(next, settings, scene.cameraFovDegrees, viewport);
    if (settings.itemOverlayEnabled && !scene.items.empty()) Ui::drawItemMarkers(next, icons_, scene.items, viewport.width, viewport.height, settings.itemKeywordTracers);
    if (scene.actors) next.appendFrom(*scene.actors);
    const bool changed = !attached_ || !draw_.empty() || !next.empty();
    draw_ = std::move(next);
    attached_ = true;
    return changed;
}

}
