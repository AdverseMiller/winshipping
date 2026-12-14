#pragma once

#include "memory/ProcessMemory.hpp"
#include "overlay/Projection.hpp"
#include "platform/ps4/WorldProbe.hpp"
#include "world/VehicleTypes.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Winshipping::Ps4 {

enum class ActorKind : std::uint8_t { Chest, Llama, VendingMachine, Vehicle };

struct ActorProbeEntry {
    std::uint64_t actor{};
    std::uint64_t type{};
    std::uint64_t root{};
    ActorKind kind{};
    std::string className;
    World::VehicleType vehicleType{World::VehicleType::Other};
    std::optional<Overlay::Vector3> relativePosition;
    bool unattached{};
    bool searched{};
    bool buried{};
    bool occupied{};
    std::optional<bool> rareChest;
    std::optional<float> llamaSpawnOffset;
};

struct ActorProbeResult {
    std::size_t levels{};
    std::size_t scannedActors{};
    std::size_t unreadableActors{};
    std::size_t skippedState{};
    bool truncated{};
    bool arrayDrifted{};
    bool llamaClassValidated{};
    std::vector<ActorProbeEntry> actors;
};

std::optional<ActorProbeResult> probeActors(ProcessMemory& memory, std::uint64_t imageBase, const WorldProbe& world, std::string& error, std::size_t actorLimit = 256, bool includeOrdinaryChests = false, std::size_t sampleOffset = 0);

}
