#pragma once

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <vector>

class ProcessMemory;

namespace Winshipping::Chests {

struct BuriedChest {
    std::uint64_t actor{};
    std::uint64_t actorClass{};
    double x{};
    double y{};
    double z{};
    bool raised{};
};

struct PossibleSite {
    std::uint64_t actor{};
    double x{};
    double y{};
    double z{};
};

struct LootChest {
    std::uint64_t actor{};
    std::uint64_t actorClass{};
    double x{};
    double y{};
    double z{};
    bool rare{};
};

struct ScanResult {
    bool classVerified{};
    std::size_t levels{};
    std::size_t actors{};
    std::size_t containers{};
    std::vector<BuriedChest> buried;
    std::vector<PossibleSite> possibleSites;
    std::vector<LootChest> lootChests;
};

enum class ScanScope { All, PossibleSites, LootChests };

ScanResult scan(ProcessMemory& memory, std::uint64_t imageBase, std::uint64_t world, std::ostream* probe = nullptr, ScanScope scope = ScanScope::All);
void refreshLootChests(ProcessMemory& memory, std::vector<LootChest>& chests);

}
