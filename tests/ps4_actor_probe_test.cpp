#include "Offsets.hpp"
#include "platform/ps4/ActorProbe.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>
#include <unordered_map>

namespace {

class FixtureMemory final : public ProcessMemory {
  public:
    int read(std::uint64_t address, MutableBytes output) override {
        ++readCounts_[address][output.size()];
        const auto denied = deniedSizes_.find(address);
        if (denied != deniedSizes_.end() && denied->second == output.size()) return -1;
        for (std::size_t index = 0; index < output.size(); ++index) {
            const auto byte = bytes_.find(address + index);
            if (byte == bytes_.end()) return -1;
            output.data()[index] = byte->second;
        }
        return 0;
    }

    int write(std::uint64_t, ConstBytes) override { return -1; }

    std::size_t readCount(std::uint64_t address, std::size_t size) const {
        const auto addressCounts = readCounts_.find(address);
        if (addressCounts == readCounts_.end()) return 0;
        const auto sizeCount = addressCounts->second.find(size);
        return sizeCount == addressCounts->second.end() ? 0 : sizeCount->second;
    }

    void resetReadCounts() { readCounts_.clear(); }
    void denyRead(std::uint64_t address, std::size_t size) { deniedSizes_[address] = size; }
    void clearDeniedReads() { deniedSizes_.clear(); }

    void fill(std::uint64_t address, std::size_t size) {
        for (std::size_t index = 0; index < size; ++index) bytes_[address + index] = 0;
    }

    template <typename T> void put(std::uint64_t address, const T& value) {
        const auto* source = reinterpret_cast<const std::uint8_t*>(&value);
        for (std::size_t index = 0; index < sizeof(value); ++index) bytes_[address + index] = source[index];
    }

    void putName(std::uint64_t table, std::uint32_t index, const std::string& name) {
        const std::uint64_t block = 0x30000000 + static_cast<std::uint64_t>(index >> 16) * 0x30000;
        put(table + 8 + static_cast<std::uint64_t>(index >> 16) * 8, block);
        const std::uint64_t address = block + static_cast<std::uint64_t>(index & 0xFFFFU) * 2;
        fill(address, std::max<std::size_t>(66, name.size() + 2));
        put(address, static_cast<std::uint16_t>(name.size() << 6));
        for (std::size_t offset = 0; offset < name.size(); ++offset) put(address + 2 + offset, static_cast<std::uint8_t>(name[offset]));
    }

  private:
    std::unordered_map<std::uint64_t, std::uint8_t> bytes_;
    std::unordered_map<std::uint64_t, std::unordered_map<std::size_t, std::size_t>> readCounts_;
    std::unordered_map<std::uint64_t, std::size_t> deniedSizes_;
};

struct RemoteArray {
    std::uint64_t data;
    std::int32_t count;
    std::int32_t capacity;
};

}

int main() {
    constexpr std::uint64_t imageBase = 0x400000;
    constexpr std::uint64_t worldAddress = 0x10000000;
    constexpr std::uint64_t gameState = 0x10001000;
    constexpr std::uint64_t level = 0x10010000;
    constexpr std::uint64_t levelsData = 0x10020000;
    constexpr std::uint64_t actorsData = 0x10030000;
    constexpr std::uint64_t chest = 0x11000000;
    constexpr std::uint64_t searchedChest = 0x11010000;
    constexpr std::uint64_t vehicle = 0x11020000;
    constexpr std::uint64_t occupiedVehicle = 0x11030000;
    constexpr std::uint64_t vending = 0x11040000;
    constexpr std::uint64_t llama = 0x11050000;
    constexpr std::uint64_t unrelated = 0x11060000;
    constexpr std::uint64_t chestClass = 0x12000000;
    constexpr std::uint64_t containerClass = 0x12010000;
    constexpr std::uint64_t vehicleClass = 0x12020000;
    constexpr std::uint64_t vehicleBase = 0x12030000;
    constexpr std::uint64_t vehicleFamily = 0x12090000;
    constexpr std::uint64_t vendingClass = 0x12040000;
    constexpr std::uint64_t vendingBase = 0x12050000;
    constexpr std::uint64_t llamaClass = 0x12060000;
    constexpr std::uint64_t supplyDropBase = 0x12070000;
    constexpr std::uint64_t unrelatedClass = 0x12080000;
    constexpr std::uint64_t mapInfo = 0x13000000;
    constexpr std::uint64_t mapInfoClass = 0x13010000;
    constexpr std::uint64_t llamaDefault = 0x13020000;
    constexpr std::uint64_t nameTable = imageBase + Offsets::GNames;
    const Winshipping::Ps4::WorldProbe world{0, 0, worldAddress, gameState, 0};
    FixtureMemory memory;
    memory.put(nameTable, std::uint32_t{0x13});
    memory.put(nameTable + 4, std::uint32_t{0x8000});
    memory.putName(nameTable, 0, "None");
    memory.putName(nameTable, 0x100, "AlwaysSpawn_RareChest_C");
    memory.putName(nameTable, 0x200, "Car_C");
    memory.putName(nameTable, 0x300, "Vending_C");
    memory.putName(nameTable, 0x400, "Llama_C");
    memory.putName(nameTable, 0x500, "FortAthenaSupplyDrop");
    memory.putName(nameTable, 0x600, "FortAthenaMapInfo");
    memory.putName(nameTable, 0x700, "Other_C");
    memory.putName(nameTable, 0x120, "BuildingContainer");
    memory.putName(nameTable, 0x130, "FortAthenaVehicle");
    memory.putName(nameTable, 0x180, "FortDagwoodVehicle");
    memory.putName(nameTable, 0x140, "BuildingProp_VendingMachine");
    memory.put(worldAddress + Offsets::WorldLevels, RemoteArray{levelsData, 1, 1});
    memory.put(levelsData, level);
    const std::array<std::uint64_t, 7> actors{chest, searchedChest, vehicle, occupiedVehicle, vending, llama, unrelated};
    memory.put(level + Offsets::LevelActors, RemoteArray{actorsData, static_cast<std::int32_t>(actors.size()), static_cast<std::int32_t>(actors.size())});
    memory.put(actorsData, actors);
    memory.put(gameState + Offsets::GameStateMapInfo, mapInfo);
    memory.put(mapInfo + Offsets::ObjectClass, mapInfoClass);
    memory.put(mapInfoClass + Offsets::ObjectName, std::uint32_t{0x600});
    memory.put(mapInfo + Offsets::MapInfoLlamaClass, llamaClass);
    memory.put(llamaClass + Offsets::ClassDefaultObject, llamaDefault);
    memory.put(llamaDefault + Offsets::ObjectClass, llamaClass);
    const auto putClass = [&](std::uint64_t type, std::uint32_t name, std::uint64_t parent) {
        memory.put(type + Offsets::ObjectName, name);
        memory.put(type + Offsets::StructSuper, parent);
    };
    putClass(chestClass, 0x100, containerClass);
    putClass(containerClass, 0x120, 0);
    putClass(vehicleClass, 0x200, vehicleFamily);
    putClass(vehicleFamily, 0x180, vehicleBase);
    putClass(vehicleBase, 0x130, 0);
    putClass(vendingClass, 0x300, vendingBase);
    putClass(vendingBase, 0x140, 0);
    putClass(llamaClass, 0x400, supplyDropBase);
    putClass(supplyDropBase, 0x500, 0);
    putClass(unrelatedClass, 0x700, 0);
    const std::array<std::uint64_t, 7> types{chestClass, chestClass, vehicleClass, vehicleClass, vendingClass, llamaClass, unrelatedClass};
    for (std::size_t index = 0; index < actors.size(); ++index) {
        memory.put(actors[index] + Offsets::ObjectClass, types[index]);
        const std::uint64_t root = 0x14000000 + static_cast<std::uint64_t>(index) * 0x10000;
        memory.put(actors[index] + Offsets::ActorRootComponent, root);
        memory.put(root + Offsets::SceneComponentAttachParent, std::uint64_t{0});
        memory.put(root + Offsets::SceneComponentRelativeLocation, Winshipping::Overlay::Vector3{1000.0 + static_cast<double>(index) * 100.0, 0.0, 100.0});
    }
    memory.put(chest + Offsets::BuildingContainerSearchedFlags, std::uint8_t{0});
    memory.put(chest + Offsets::BuildingContainerBuriedFlags, std::uint8_t{0});
    memory.put(searchedChest + Offsets::BuildingContainerSearchedFlags, Offsets::BuildingContainerSearchedMask);
    memory.put(searchedChest + Offsets::BuildingContainerBuriedFlags, std::uint8_t{0});
    memory.put(vehicle + Offsets::AthenaVehicleOccupancyFlags, std::uint8_t{0});
    memory.put(occupiedVehicle + Offsets::AthenaVehicleOccupancyFlags, Offsets::AthenaVehicleHasPassengersMask);
    memory.put(llama + Offsets::AthenaSupplyDropSpawnOffsetZ, 80.0f);
    std::string error;
    const auto result = Winshipping::Ps4::probeActors(memory, imageBase, world, error);
    assert(result && result->llamaClassValidated && result->scannedActors == 7 && result->actors.size() == 6 && !result->truncated);
    constexpr std::uint64_t nameBlock = 0x30000000;
    assert(memory.readCount(nameTable, 8) == 1 && memory.readCount(nameTable, 4) == 0);
    assert(memory.readCount(nameBlock, 66) == 1 && memory.readCount(nameBlock, 2) == 0);
    assert(result->actors[0].kind == Winshipping::Ps4::ActorKind::Chest && result->actors[0].rareChest == true && !result->actors[0].searched);
    assert(result->actors[1].searched && result->actors[3].occupied);
    assert(result->actors[2].vehicleType == Winshipping::World::VehicleType::Dagwood && result->actors[3].vehicleType == Winshipping::World::VehicleType::Dagwood);
    assert(result->actors[4].kind == Winshipping::Ps4::ActorKind::VendingMachine && result->actors[5].kind == Winshipping::Ps4::ActorKind::Llama && result->actors[5].llamaSpawnOffset == 80.0f);
    memory.resetReadCounts();
    memory.denyRead(nameTable, 8);
    memory.denyRead(nameBlock, 66);
    const auto fallback = Winshipping::Ps4::probeActors(memory, imageBase, world, error);
    assert(fallback && fallback->actors.size() == result->actors.size() && fallback->llamaClassValidated == result->llamaClassValidated);
    assert(memory.readCount(nameTable, 8) == 1 && memory.readCount(nameTable, 4) == 1 && memory.readCount(nameTable + 4, 4) == 1);
    assert(memory.readCount(nameBlock, 66) == 1 && memory.readCount(nameBlock, 2) == 1 && memory.readCount(nameBlock + 2, 4) == 1);
    memory.clearDeniedReads();
    const auto limited = Winshipping::Ps4::probeActors(memory, imageBase, world, error, 3);
    assert(limited && limited->truncated && limited->scannedActors == 3);
    constexpr std::uint64_t secondLevel = 0x10040000;
    constexpr std::uint64_t secondActorsData = 0x10050000;
    std::array<std::uint64_t, 64> secondActors{};
    for (std::size_t index = 0; index < secondActors.size(); ++index) secondActors[index] = 0x15000000 + index * 0x1000;
    memory.put(levelsData + 8, secondLevel);
    memory.put(secondLevel + Offsets::LevelActors, RemoteArray{secondActorsData, static_cast<std::int32_t>(secondActors.size()), static_cast<std::int32_t>(secondActors.size())});
    memory.put(secondActorsData, secondActors);
    memory.put(worldAddress + Offsets::WorldLevels, RemoteArray{levelsData, 2, 2});
    memory.resetReadCounts();
    const auto proportional = Winshipping::Ps4::probeActors(memory, imageBase, world, error, 3);
    assert(proportional && proportional->scannedActors == 3 && memory.readCount(actorsData, sizeof(actors)) == 0 && memory.readCount(secondActorsData, sizeof(secondActors)) == 1);
    memory.put(worldAddress + Offsets::WorldLevels, RemoteArray{levelsData, 1025, 1025});
    error.clear();
    assert(!Winshipping::Ps4::probeActors(memory, imageBase, world, error) && error.find("invalid bounds") != std::string::npos);
    std::cout << "PS4 actor probe tests passed\n";
}
