#pragma once

#include "Unreal.hpp"
#include "memory/ProcessMemory.hpp"
#include "overlay/Projection.hpp"
#include "platform/ps4/WorldProbe.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Winshipping::Ps4 {

struct PickupProbeEntry {
    std::uint64_t actor{};
    std::uint64_t root{};
    std::uint64_t definition{};
    std::string name;
    std::optional<Unreal::ItemRarity> rarity;
    std::optional<Overlay::Vector3> relativePosition;
    bool unattached{};
    bool isWeapon{};
};

struct PickupProbeResult {
    std::size_t levels{};
    std::size_t scannedActors{};
    std::size_t pickupActors{};
    std::size_t unreadableActors{};
    std::size_t unknownNames{};
    std::size_t unknownRarities{};
    bool truncated{};
    bool arrayDrifted{};
    std::vector<PickupProbeEntry> pickups;
};

struct PickupDefinitionMetadata {
    std::string name;
    std::optional<Unreal::ItemRarity> rarity;
    bool isWeapon{};
    bool complete{};
};

class PickupMetadataCache {
public:
    void resetForWorld(std::uint64_t world, std::uint64_t gameState, std::uint64_t imageBase) {
        if (world_ == world && gameState_ == gameState && imageBase_ == imageBase) return;
        clear();
        world_ = world;
        gameState_ = gameState;
        imageBase_ = imageBase;
    }

    void clear() {
        world_ = 0;
        gameState_ = 0;
        imageBase_ = 0;
        confirmedClasses_.clear();
        confirmedDefinitions_.clear();
    }

private:
    std::uint64_t world_{};
    std::uint64_t gameState_{};
    std::uint64_t imageBase_{};
    std::unordered_set<std::uint64_t> confirmedClasses_;
    std::unordered_map<std::uint64_t, PickupDefinitionMetadata> confirmedDefinitions_;
    friend std::optional<PickupProbeResult> probePickups(ProcessMemory& memory, std::uint64_t imageBase, const WorldProbe& world, std::string& error, std::size_t actorLimit, std::size_t samplePhase, PickupMetadataCache* metadata);
};

std::optional<PickupProbeResult> probePickups(ProcessMemory& memory, std::uint64_t imageBase, const WorldProbe& world, std::string& error, std::size_t actorLimit = 128, std::size_t samplePhase = 0, PickupMetadataCache* metadata = nullptr);

}
