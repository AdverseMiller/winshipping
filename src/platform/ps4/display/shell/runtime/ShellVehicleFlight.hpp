#pragma once

#include "app/MenuSettings.hpp"
#include "memory/ProcessMemory.hpp"
#include "platform/ps4/display/shell/runtime/VehicleFlightPlan.hpp"
#include "platform/ps4/agent/CannonScanner.hpp"

#include <orbis/libkernel.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <mutex>
#include <vector>

namespace Winshipping::Ps4::Shell {

struct ShellVehicleFlightStats {
    std::uint64_t magic{0x5753464c49474854ULL};
    std::uint64_t scanLoops{};
    std::uint64_t scanLastMicroseconds{};
    std::uint64_t flightLoops{};
    std::uint64_t flightLastMicroseconds{};
    std::uint64_t flightPeakMicroseconds{};
    std::uint64_t pendingWaits{};
    std::uint64_t noTarget{};
    std::uint64_t cooldownWaits{};
    std::uint64_t submitted{};
    std::uint64_t queueBusy{};
    std::int32_t mode{};
    std::int32_t pid{};
    std::int32_t scanStatus{};
    std::int32_t scanFailure{};
    std::uint64_t retiredQueued{};
    std::uint64_t retiredApplied{};
    std::uint64_t retiredEntries{};
    std::uint64_t nearTimeouts{};
    std::uint64_t consumedRetires{};
};

class ShellVehicleFlight {
  public:
    ShellVehicleFlight();
    ~ShellVehicleFlight();
    void configure(std::int32_t pid, std::uint64_t imageBase, const MenuSettings& settings);
    void reset();

  private:
    static void* scanEntry(void* context);
    static void* flightEntry(void* context);
    void scanLoop();
    void flightLoop();
    void tick(ProcessMemory& memory, std::uint64_t imageBase, const MenuSettings& settings, std::chrono::steady_clock::time_point now);
    void resetState();
    bool restoreDamping(ProcessMemory& memory);
    bool restoreCollision(ProcessMemory& memory);
    void recoverAbandonedCollision(ProcessMemory& memory, std::uint64_t imageBase);
    bool ensureCollisionIgnored(ProcessMemory& memory, std::uint64_t vehicle, std::uint64_t component, std::uint64_t function, const Agent::ReflectedCall& velocityCall);
    void publishCollisionChange(ProcessMemory& memory, std::uint8_t response);
    void releaseLeases(ProcessMemory& memory);
    void retireChest(ProcessMemory& memory);
    bool prepareDamping(ProcessMemory& memory, std::uint64_t component, std::uint64_t function, Agent::ReflectedBatch& batch);
    bool publishIterativeTeleport(ProcessMemory& memory, std::uint64_t imageBase, const Agent::ReflectedCall& stop, Overlay::Vector3 position, std::uint32_t speed, std::chrono::steady_clock::time_point now);

    std::atomic<bool> running_{};
    OrbisPthread scanThread_{};
    OrbisPthread flightThread_{};
    bool scanStarted_{};
    bool flightStarted_{};
    std::mutex configMutex_;
    MenuSettings settings_{};
    std::int32_t pid_{};
    std::uint64_t imageBase_{};
    std::mutex targetMutex_;
    std::optional<Agent::CannonTarget> scannedChest_;
    std::optional<Agent::VehicleFlightContext> scannedVehicle_;
    std::vector<Agent::RetiredChestCandidate> pendingRetiredChests_;
    Agent::CallStatus scanStatus_{Agent::CallStatus::NoWorld};
    std::optional<Agent::CannonTarget> chest_;
    std::optional<Agent::VehicleFlightContext> vehicle_;
    CannonFlightState state_{};
    std::chrono::steady_clock::time_point nextCall_{};
    std::chrono::steady_clock::time_point nextChest_{};
    std::chrono::steady_clock::time_point nextCollisionRecovery_{};
    std::chrono::steady_clock::time_point skipUntil_{};
    std::uint64_t skipChest_{};
    std::uint64_t randomState_{0x9e3779b97f4a7c15ULL};
    std::atomic<std::uint64_t> scannedSkipChest_{};
    std::atomic<std::uint64_t> scannedPreferredChest_{};
    std::atomic<std::uint64_t> scannedSkipUntilMicroseconds_{};
    std::uint64_t activeVehicle_{};
    std::uint64_t iterativeLocationFunction_{};
    std::uint32_t iterativeLocationFunctionIndex_{};
    std::chrono::steady_clock::time_point nextStopPublish_{};
    std::int32_t activePid_{};
    int mode_{};
    struct DampingLease {
        Agent::ReflectedCall restoreCall{};
        std::uint64_t component{};
        float original{};
        unsigned invalidChecks{};
    };
    std::optional<DampingLease> dampingLease_;
    struct CollisionLease {
        Agent::ReflectedCall collisionCall{};
        Agent::ReflectedCall pauseCall{};
        std::uint64_t vehicle{};
        std::uint64_t component{};
        std::uint8_t original{};
        unsigned invalidChecks{};
    };
    std::optional<CollisionLease> collisionLease_;
};

}

extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Shell::ShellVehicleFlightStats g_shellVehicleFlightStats;
