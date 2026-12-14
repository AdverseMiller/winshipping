#pragma once

#include "app/MenuSettings.hpp"
#include "platform/OverlayBackend.hpp"
#include "platform/ps4/display/shell/runtime/RemoteTarget.hpp"
#include "platform/ps4/display/shell/runtime/ChestInteractDebug.hpp"
#include "platform/ps4/display/shell/runtime/VehicleInteractDebug.hpp"
#include "platform/ps4/display/shell/runtime/ManualChestTeleport.hpp"
#include "platform/ps4/display/shell/runtime/ShellVehicleFlight.hpp"
#include "platform/ps4/display/shell/runtime/BoatChestProjectile.hpp"
#include "platform/ps4/display/shell/runtime/CannonNoSweepTravel.hpp"
#include "platform/ps4/game/RuntimeActorCache.hpp"
#include "platform/ps4/game/RuntimeCapture.hpp"
#include "platform/ps4/game/RuntimePickupCache.hpp"
#include "ui/ItemIconCatalog.hpp"
#include "ui/UiDrawList.hpp"

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace Winshipping::Ps4::Shell {

struct RemoteGameReadStats {
    std::uint64_t magic{0x575347414d455231ULL};
    std::uint64_t completedCaptures{};
    std::uint64_t failedCaptures{};
    std::uint64_t lastCaptureMicroseconds{};
    std::uint64_t peakCaptureMicroseconds{};
    std::uint64_t lastReadCalls{};
    std::uint64_t lastReadBytes{};
    std::uint64_t lastFailedReadCalls{};
    std::uint64_t medianRead96Nanoseconds{};
    std::uint64_t medianRead4096Nanoseconds{};
    std::int32_t pid{};
    std::int32_t state{};
};

class RemoteGame {
  public:
    explicit RemoteGame(RemoteTargetOps ops);
    bool tick(const MenuSettings& settings, OverlayViewport viewport, std::chrono::steady_clock::time_point now);
    bool attached() const { return attached_; }
    WinshippingManualTeleportStatus manualTeleportStatus() const { return attached_ ? manualTeleport_.status() : WINSHIPPING_MANUAL_WAIT_MATCH; }
    BoatProjectileStatus boatProjectileStatus() const { return attached_ ? boatProjectile_.status() : BoatProjectileStatus::WaitMatch; }
    CannonNoSweepStatus cannonNoSweepStatus() const { return attached_ ? noSweep_.status() : CannonNoSweepStatus::WaitMatch; }
    const Vancar::Ui::UiDrawList& drawList() const { return draw_; }
    void reset();

  private:
    bool verifyCapture(ProcessMemory& memory, const Game::TargetIdentity& target, std::string& error);
    static bool verifyCallback(void* context, ProcessMemory& memory, const Game::TargetIdentity& target, std::string& error);
    bool clearScene();

    RemoteTargetOps ops_;
    std::optional<RemoteTarget> target_;
    std::unique_ptr<Ps4debugProcessMemory> memory_;
    Game::RuntimePickupCache pickups_;
    Game::RuntimeActorCache actors_;
    ChestInteractDebug chestInteract_;
    VehicleInteractDebug vehicleInteract_;
    ManualChestTeleport manualTeleport_;
    ShellVehicleFlight flight_;
    BoatChestProjectile boatProjectile_;
    CannonNoSweepTravel noSweep_;
    PickupProjectionCache projection_;
    Ui::ItemIconCatalog icons_;
    Vancar::Ui::UiDrawList draw_;
    std::chrono::steady_clock::time_point nextDiscovery_{};
    std::chrono::steady_clock::time_point nextIdentityCheck_{};
    bool attached_{};
};

}

extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Shell::RemoteGameReadStats g_shellGameReadStats;
