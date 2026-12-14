#pragma once

#include "app/MenuSettings.hpp"
#include "memory/ProcessMemory.hpp"
#include "platform/ps4/WorldProbe.hpp"
#include "platform/ps4/agent/CannonTarget.hpp"
#include "platform/ps4/agent/CommandWire.hpp"
#include "platform/ps4/display/shell/runtime/ChestInteractDebug.hpp"
#include "platform/ps4/display/shell/runtime/ManualChestGeometry.hpp"
#include "platform/ps4/display/shell/runtime/ManualTeleportStatus.h"
#include "platform/ps4/display/shell/runtime/VehicleInteractDebug.hpp"

#include <chrono>
#include <cstdint>
#include <unordered_set>

namespace Winshipping::Ps4::Shell {

struct ManualChestFailureRecord {
    std::uint64_t sequence{};
    std::uint32_t phase{};
    std::uint32_t detail{};
    std::int32_t status{};
    std::int32_t reserved{};
    Overlay::Vector3 plannedVehicle{};
    Overlay::Vector3 observedVehicle{};
    Overlay::Vector3 chest{};
    double plannedYaw{};
};

struct ManualChestTimingStats {
    std::uint64_t magic{};
    std::uint64_t cycles{};
    std::uint64_t completions{};
    std::uint64_t failures{};
    std::uint64_t lastCycleMicroseconds{};
    std::uint64_t phaseMicroseconds[12]{};
    std::uint64_t failureCount{};
    ManualChestFailureRecord failureRecords[8]{};
    std::uint64_t scanCalls{};
    std::uint64_t lastScanMicroseconds{};
    std::uint64_t maximumScanMicroseconds{};
    std::uint64_t lastCompletionToTargetMicroseconds{};
    std::uint64_t blacklistedChestCount{};
    std::uint64_t configuredDelayMilliseconds{};
};

class ManualChestTeleport {
  public:
    void tick(ProcessMemory& memory, std::uint64_t imageBase, const WorldProbe& world, const MenuSettings& settings, std::chrono::steady_clock::time_point now);
    void reset();
    WinshippingManualTeleportStatus status() const { return status_; }

  private:
    enum class Phase : std::uint8_t { Search, VehicleBounds, ChestBounds, Park, ParkSettle, ParkBounds, Exit, PawnBounds, Approach, Interact, Return, Enter };
    void tickImpl(ProcessMemory& memory, std::uint64_t imageBase, const WorldProbe& world, const MenuSettings& settings, std::chrono::steady_clock::time_point now);
    bool contextValid(ProcessMemory& memory, const WorldProbe& world) const;
    bool rootState(ProcessMemory& memory, std::uint64_t actor, std::uint64_t& root, Overlay::Vector3& location, Agent::Rotator* rotation = nullptr) const;
    bool submit(std::uint64_t actor, std::uint64_t actorClass, std::uint32_t index, const char* function, std::uint32_t span, const void* arguments, std::size_t size, std::chrono::steady_clock::time_point now);
    int result(Agent::ReflectedCall& call, std::chrono::steady_clock::time_point now);
    bool requestBounds(std::uint64_t actor, std::uint64_t actorClass, Phase next, std::chrono::steady_clock::time_point now);
    bool requestTeleport(std::uint64_t actor, std::uint64_t actorClass, const Overlay::Vector3& destination, const Agent::Rotator& rotation, Phase next, std::chrono::steady_clock::time_point now);
    bool parseBounds(const Agent::ReflectedCall& call, ActorBounds& bounds) const;
    bool chestValid(ProcessMemory& memory, std::uint32_t* detail = nullptr) const;
    bool parkedVehicleState(ProcessMemory& memory, Overlay::Vector3& location, std::uint32_t* detail = nullptr) const;
    bool playersClear(ProcessMemory& memory, const WorldProbe& world, const MenuSettings& settings, WinshippingManualTeleportStatus* failureStatus = nullptr) const;
    void fail(std::chrono::steady_clock::time_point now, WinshippingManualTeleportStatus status = WINSHIPPING_MANUAL_RETRY, std::uint32_t detail = 0);
    void complete(const MenuSettings& settings, std::chrono::steady_clock::time_point now);

    Phase phase_{Phase::Search};
    Agent::CannonTarget target_{};
    ActorBounds vehicleBounds_{};
    ActorBounds chestBounds_{};
    ActorBounds parkedBounds_{};
    ActorBounds pawnBounds_{};
    Overlay::Vector3 vehicleRootLocation_{};
    Overlay::Vector3 plannedParkLocation_{};
    Overlay::Vector3 parkedRootLocation_{};
    Overlay::Vector3 exitLocation_{};
    Overlay::Vector3 approachLocation_{};
    Agent::Rotator vehicleRotation_{};
    Agent::Rotator plannedParkRotation_{};
    Agent::Rotator pawnRotation_{};
    std::uint64_t vehicleRoot_{};
    ChestInteractDebug chestInteraction_;
    VehicleInteractDebug vehicleInteraction_;
    std::uint64_t skipChest_{};
    std::uint64_t scanOffset_{};
    std::uint64_t blacklistWorld_{};
    std::uint64_t blacklistGameState_{};
    std::unordered_set<std::uint64_t> blacklistedChests_;
    std::chrono::steady_clock::time_point skipUntil_{};
    std::chrono::steady_clock::time_point lastCompletedAt_{};
    std::chrono::steady_clock::time_point nextSearch_{};
    std::chrono::steady_clock::time_point phaseDeadline_{};
    std::chrono::steady_clock::time_point settleStableSince_{};
    std::chrono::steady_clock::time_point settleDeadline_{};
    Overlay::Vector3 settleReferenceLocation_{};
    bool awaiting_{};
    bool cannonVehicle_{};
    WinshippingManualTeleportStatus status_{WINSHIPPING_MANUAL_WAIT_MATCH};
    std::chrono::steady_clock::time_point cycleStartedAt_{};
    std::chrono::steady_clock::time_point phaseEnteredAt_{};
};

}

extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Shell::ManualChestTimingStats g_shellManualChestTimingStats;
