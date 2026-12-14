#pragma once

#include "memory/ProcessMemory.hpp"
#include "platform/ps4/agent/CannonTarget.hpp"
#include "platform/ps4/agent/ChestCandidateCache.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <unordered_set>

namespace Winshipping::Ps4::Agent {

enum class CannonScanFailure : std::int32_t { None = 0, WorldProbe = 1, ActorProbe = 2, ActorArrayDrift = 3 };

struct CannonScan {
    std::optional<CannonTarget> target;
    CallStatus status{CallStatus::NoWorld};
    CannonScanFailure failure{CannonScanFailure::None};
};

struct VehicleFlightContext {
    std::uint64_t imageBase{};
    std::uint64_t world{};
    std::uint64_t gameState{};
    std::uint64_t viewport{};
    std::uint64_t controller{};
    std::uint64_t pawn{};
    std::uint64_t vehicle{};
    std::uint64_t vehicleClass{};
    std::uint64_t physicsComponent{};
    std::uint64_t setVelocityFunction{};
    std::uint64_t setAngularDampingFunction{};
    std::uint64_t setCollisionResponseFunction{};
    bool cannonVehicle{};
};

struct VehicleFlightScan {
    std::optional<VehicleFlightContext> context;
    CallStatus status{CallStatus::NoWorld};
};

CannonScan scanCannonTarget(ProcessMemory& memory, std::uint64_t imageBase, std::uint64_t skipChest = 0, std::size_t sampleOffset = 0, std::uint32_t playerAvoidanceMeters = 0, bool avoidRareChests = false, bool testMode = false, const std::unordered_set<std::uint64_t>* blacklistedChests = nullptr, std::uint64_t preferredChest = 0, bool requireFlight = false, bool requireCollisionResponse = false, ChestCandidateCache* candidateCache = nullptr);
VehicleFlightScan scanVehicleFlightContext(ProcessMemory& memory, std::uint64_t imageBase, bool requireCollisionResponse = false);

}
