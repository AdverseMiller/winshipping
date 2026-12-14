#pragma once

#include "app/MenuSettings.hpp"
#include "memory/ProcessMemory.hpp"
#include "platform/ps4/agent/CannonTarget.hpp"
#include "platform/ps4/display/shell/runtime/RemoteTarget.hpp"

#include <orbis/libkernel.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <unordered_set>

namespace Winshipping::Ps4::Shell {

enum class BoatProjectileStatus : int { Off, WaitMatch, EnterBoat, NoChest, NoMissile, Firing, Moving, ChestChanged, Unconfirmed, WrongBuild, AgentOffline };

class BoatChestProjectile {
  public:
    BoatChestProjectile();
    ~BoatChestProjectile();
    void configure(std::int32_t pid, std::uint64_t imageBase, bool enabled);
    void reset();
    BoatProjectileStatus status() const { return status_.load(); }

  private:
    enum class Phase { Idle, FireStart, FireStop, WaitProjectile, MoveNear, MoveSweep, Verify };
    static void* threadEntry(void* context);
    void run();
    void tick(ProcessMemory& memory, std::uint64_t imageBase, std::chrono::steady_clock::time_point now);
    void clearCycle();
    bool finishFireWhenDisabled(ProcessMemory& memory, std::chrono::steady_clock::time_point now);
    bool refreshTarget(ProcessMemory& memory, std::uint64_t imageBase, std::chrono::steady_clock::time_point now);
    bool resolveFunctions(ProcessMemory& memory, std::uint64_t imageBase);
    bool collectProjectiles(ProcessMemory& memory, std::uint64_t imageBase, std::uint64_t gameState, std::unordered_set<std::uint64_t>& output);
    std::uint64_t newOwnedProjectile(ProcessMemory& memory, const Agent::CannonTarget& target);
    bool submit(ProcessMemory& memory, const Agent::CannonTarget& target, std::uint64_t object, const char* owner, const char* function, std::uint64_t functionObject, std::uint32_t span, const void* arguments, std::size_t argumentBytes, Phase next, std::chrono::steady_clock::time_point now);
    bool submitLocation(ProcessMemory& memory, const Agent::CannonTarget& target, bool sweep, std::chrono::steady_clock::time_point now);

    std::atomic<bool> running_{true};
    OrbisPthread thread_{};
    bool threadStarted_{};
    std::mutex configMutex_;
    std::int32_t pid_{};
    std::uint64_t imageBase_{};
    bool enabled_{};
    std::atomic<BoatProjectileStatus> status_{BoatProjectileStatus::Off};
    std::optional<Agent::CannonTarget> target_;
    std::uint64_t weapon_{};
    std::uint64_t projectile_{};
    std::uint64_t projectileClass_{};
    std::uint64_t startFunction_{};
    std::uint64_t stopFunction_{};
    std::uint64_t locationFunction_{};
    std::uint32_t locationSpan_{};
    std::uint64_t resolvedBase_{};
    std::unordered_set<std::uint64_t> baselineProjectiles_;
    std::unordered_set<std::uint64_t> baselineActors_;
    Phase phase_{Phase::Idle};
    bool awaiting_{};
    std::chrono::steady_clock::time_point deadline_{};
    std::chrono::steady_clock::time_point nextScan_{};
    std::chrono::steady_clock::time_point nextFire_{};
    std::chrono::steady_clock::time_point nextActorSearch_{};
    std::chrono::steady_clock::time_point phaseSince_{};
    Overlay::Vector3 nearPoint_{};
    Overlay::Vector3 endPoint_{};
    std::size_t scanOffset_{};
};

}
