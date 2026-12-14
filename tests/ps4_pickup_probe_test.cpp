#include "Offsets.hpp"
#include "platform/ps4/PickupProbe.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

class FixtureMemory final : public ProcessMemory {
  public:
    int read(std::uint64_t address, MutableBytes output) override {
        ++readCounts_[address];
        ++readSizedCounts_[address][output.size()];
        if (rejectRead_ && address == rejectedAddress_ && output.size() == rejectedLength_) return -1;
        for (std::size_t index = 0; index < output.size(); ++index) {
            const auto byte = bytes_.find(address + index);
            if (byte == bytes_.end()) return -1;
            output.data()[index] = byte->second;
        }
        return 0;
    }

    int write(std::uint64_t, ConstBytes) override { return -1; }

    int readBatch(MutableReadRequests reads) override {
        largestBatch_ = std::max(largestBatch_, reads.size());
        return ProcessMemory::readBatch(reads);
    }

    std::size_t largestBatch() const { return largestBatch_; }
    std::size_t readCount(std::uint64_t address) const { const auto found = readCounts_.find(address); return found == readCounts_.end() ? 0u : found->second; }
    std::size_t readCount(std::uint64_t address, std::size_t length) const {
        const auto found = readSizedCounts_.find(address);
        if (found == readSizedCounts_.end()) return 0;
        const auto sized = found->second.find(length);
        return sized == found->second.end() ? 0u : sized->second;
    }

    void rejectRead(std::uint64_t address, std::size_t length) { rejectedAddress_ = address; rejectedLength_ = length; rejectRead_ = true; }
    void clearRejectedRead() { rejectRead_ = false; }

    void erase(std::uint64_t address, std::size_t size) {
        for (std::size_t index = 0; index < size; ++index) bytes_.erase(address + index);
    }

    template <typename T> void put(std::uint64_t address, const T& value) {
        const auto* source = reinterpret_cast<const std::uint8_t*>(&value);
        for (std::size_t index = 0; index < sizeof(value); ++index) bytes_[address + index] = source[index];
    }

    void fill(std::uint64_t address, std::size_t size) {
        for (std::size_t index = 0; index < size; ++index) bytes_[address + index] = 0;
    }

    void putName(std::uint64_t address, const std::string& name) {
        fill(address, std::max<std::size_t>(66, name.size() + 2));
        put(address, static_cast<std::uint16_t>(name.size() << 6));
        for (std::size_t index = 0; index < name.size(); ++index) put(address + 2 + index, static_cast<std::uint8_t>(name[index]));
    }

  private:
    std::unordered_map<std::uint64_t, std::uint8_t> bytes_;
    std::unordered_map<std::uint64_t, std::size_t> readCounts_;
    std::unordered_map<std::uint64_t, std::unordered_map<std::size_t, std::size_t>> readSizedCounts_;
    std::size_t largestBatch_{};
    std::uint64_t rejectedAddress_{};
    std::size_t rejectedLength_{};
    bool rejectRead_{};
};

struct RemoteArray {
    std::uint64_t data;
    std::int32_t count;
    std::int32_t capacity;
};

struct RemoteInstancedStruct {
    std::uint64_t type;
    std::uint64_t data;
};

}

int main() {
    constexpr std::uint64_t imageBase = 0x400000;
    constexpr std::uint64_t worldAddress = 0x10000000;
    constexpr std::uint64_t level = 0x10010000;
    constexpr std::uint64_t levelsData = 0x10020000;
    constexpr std::uint64_t actorsData = 0x10030000;
    constexpr std::uint64_t actor = 0x11000000;
    constexpr std::uint64_t fallbackActor = 0x11010000;
    constexpr std::uint64_t pickedActor = 0x11020000;
    constexpr std::uint64_t unrelatedActor = 0x11030000;
    constexpr std::uint64_t pickupClass = 0x12000000;
    constexpr std::uint64_t derivedClass = 0x12010000;
    constexpr std::uint64_t unrelatedClass = 0x12020000;
    constexpr std::uint64_t definition = 0x13000000;
    constexpr std::uint64_t fallbackDefinition = 0x13010000;
    constexpr std::uint64_t root = 0x14000000;
    constexpr std::uint64_t fallbackRoot = 0x14010000;
    constexpr std::uint64_t text = 0x15000000;
    constexpr std::uint64_t textChars = 0x15010000;
    constexpr std::uint64_t componentArray = 0x16000000;
    constexpr std::uint64_t rarityType = 0x17000000;
    constexpr std::uint64_t rarityData = 0x18000000;
    constexpr std::uint64_t nameBlock = 0x19000000;
    constexpr std::uint64_t weaponClass = 0x1A000000;
    constexpr std::uint64_t worldItemClass = 0x1A010000;
    constexpr std::uint64_t namePool = imageBase + Offsets::GNames;
    const Winshipping::Ps4::WorldProbe world{0, 0, worldAddress, 0, 0};
    FixtureMemory memory;
    memory.put(namePool, std::uint32_t{0});
    memory.put(namePool + 4, std::uint32_t{4096});
    memory.put(namePool + 8, nameBlock);
    memory.putName(nameBlock, "None");
    memory.putName(nameBlock + 0x200, "FortItemComponentData_Rarity");
    memory.putName(nameBlock + 0x400, "WID_InternalFallback");
    memory.putName(nameBlock + 0x600, "FortWeaponItemDefinition");
    memory.putName(nameBlock + 0x800, "FortWorldItemDefinition");
    memory.putName(nameBlock + 0xA00, "FortPickup");
    memory.put(worldAddress + Offsets::WorldLevels, RemoteArray{levelsData, 1, 1});
    memory.put(levelsData, level);
    memory.put(level + Offsets::LevelActors, RemoteArray{actorsData, 4, 4});
    memory.put(actorsData, actor);
    memory.put(actorsData + 8, fallbackActor);
    memory.put(actorsData + 16, pickedActor);
    memory.put(actorsData + 24, unrelatedActor);
    memory.put(actor + Offsets::ObjectClass, derivedClass);
    memory.put(fallbackActor + Offsets::ObjectClass, derivedClass);
    memory.put(pickedActor + Offsets::ObjectClass, derivedClass);
    memory.put(unrelatedActor + Offsets::ObjectClass, unrelatedClass);
    memory.put(derivedClass + Offsets::ObjectName, std::uint32_t{0x7788});
    memory.put(derivedClass + Offsets::StructSuper, pickupClass);
    memory.put(pickupClass + Offsets::ObjectName, std::uint32_t{0x500});
    memory.put(unrelatedClass + Offsets::ObjectName, std::uint32_t{0x5566});
    memory.put(unrelatedClass + Offsets::StructSuper, std::uint64_t{0});
    memory.put(actor + Offsets::PickupFlags, std::uint8_t{0});
    memory.put(actor + Offsets::PickupPrimaryItemEntry + Offsets::ItemEntryItemDefinition, definition);
    memory.put(actor + Offsets::ActorRootComponent, root);
    memory.put(fallbackActor + Offsets::PickupFlags, std::uint8_t{0});
    memory.put(fallbackActor + Offsets::PickupPrimaryItemEntry + Offsets::ItemEntryItemDefinition, fallbackDefinition);
    memory.put(fallbackActor + Offsets::ActorRootComponent, fallbackRoot);
    memory.put(pickedActor + Offsets::PickupFlags, Offsets::PickupPickedUpMask);
    memory.put(pickedActor + Offsets::PickupPrimaryItemEntry + Offsets::ItemEntryItemDefinition, definition);
    memory.put(pickedActor + Offsets::ActorRootComponent, root);
    memory.put(root + Offsets::SceneComponentAttachParent, std::uint64_t{0});
    memory.put(root + Offsets::SceneComponentRelativeLocation, Winshipping::Overlay::Vector3{1000.0, 0.0, 50.0});
    memory.put(fallbackRoot + Offsets::SceneComponentAttachParent, std::uint64_t{0});
    memory.put(fallbackRoot + Offsets::SceneComponentRelativeLocation, Winshipping::Overlay::Vector3{2000.0, 0.0, 50.0});
    memory.put(definition + Offsets::ItemDefinitionItemName, text);
    memory.put(definition + Offsets::ObjectClass, weaponClass);
    memory.put(weaponClass + Offsets::ObjectName, std::uint32_t{0x300});
    memory.put(weaponClass + Offsets::StructSuper, worldItemClass);
    memory.put(worldItemClass + Offsets::ObjectName, std::uint32_t{0x400});
    constexpr std::array<char16_t, 15> label{u'S',u'h',u'i',u'e',u'l',u'd',u' ',u'P',u'o',u't',u'i',u'o',u'n',u'\0',u'\0'};
    memory.put(text + 0x20, RemoteArray{textChars, 15, 15});
    memory.put(textChars, label);
    memory.put(definition + Offsets::ItemDefinitionDataList, RemoteArray{componentArray, 1, 1});
    memory.put(componentArray, RemoteInstancedStruct{rarityType, rarityData});
    memory.put(rarityType + Offsets::ObjectName, std::uint32_t{0x100});
    memory.put(rarityData, std::uint8_t{3});
    memory.put(fallbackDefinition + Offsets::ObjectName, std::uint32_t{0x200});
    std::string error;
    const auto result = Winshipping::Ps4::probePickups(memory, imageBase, world, error);
    assert(result && result->levels == 1 && result->scannedActors == 4 && result->pickupActors == 3 && result->pickups.size() == 2 && !result->truncated);
    assert(memory.readCount(namePool, 8) == 1 && memory.readCount(namePool, 4) == 0 && memory.readCount(namePool + 4, 4) == 0);
    assert(memory.readCount(nameBlock, 66) == 1 && memory.readCount(nameBlock, sizeof(std::uint16_t)) == 0);
    assert(memory.readCount(nameBlock + 0x200, 66) == 1 && memory.readCount(nameBlock + 0x200, sizeof(std::uint16_t)) == 0);
    assert(memory.largestBatch() >= 9);
    assert(result->pickups[0].name == "Shield Potion" && result->pickups[0].rarity == Unreal::ItemRarity::Epic && result->pickups[0].unattached && result->pickups[0].relativePosition && result->pickups[0].isWeapon);
    assert(result->pickups[1].name == "WID_InternalFallback" && !result->pickups[1].rarity && !result->pickups[1].isWeapon && result->unknownRarities == 1);
    const std::size_t metadataReads = memory.readCount(namePool, 8);
    const std::size_t blockReads = memory.readCount(namePool, 4);
    const std::size_t cursorReads = memory.readCount(namePool + 4, 4);
    memory.rejectRead(namePool, 8);
    const auto metadataFallback = Winshipping::Ps4::probePickups(memory, imageBase, world, error);
    assert(metadataFallback && metadataFallback->pickups.size() == result->pickups.size() && metadataFallback->pickups[0].name == result->pickups[0].name);
    assert(memory.readCount(namePool, 8) == metadataReads + 1 && memory.readCount(namePool, 4) == blockReads + 1 && memory.readCount(namePool + 4, 4) == cursorReads + 1);
    memory.clearRejectedRead();
    Winshipping::Ps4::PickupMetadataCache metadata;
    const auto firstCached = Winshipping::Ps4::probePickups(memory, imageBase, world, error, 128, 0, &metadata);
    assert(firstCached && firstCached->pickups.size() == 2);
    const std::size_t confirmedNameReads = memory.readCount(definition + Offsets::ItemDefinitionItemName);
    const std::size_t confirmedClassReads = memory.readCount(derivedClass + Offsets::ObjectName);
    const std::size_t unresolvedReads = memory.readCount(fallbackDefinition + Offsets::ItemDefinitionDataList);
    const std::size_t rejectedClassReads = memory.readCount(unrelatedClass + Offsets::ObjectName);
    const auto repeatedCached = Winshipping::Ps4::probePickups(memory, imageBase, world, error, 128, 0, &metadata);
    assert(repeatedCached && repeatedCached->pickups.size() == firstCached->pickups.size());
    assert(memory.readCount(definition + Offsets::ItemDefinitionItemName) == confirmedNameReads && memory.readCount(derivedClass + Offsets::ObjectName) == confirmedClassReads);
    assert(memory.readCount(fallbackDefinition + Offsets::ItemDefinitionDataList) > unresolvedReads && memory.readCount(unrelatedClass + Offsets::ObjectName) > rejectedClassReads);
    constexpr std::uint64_t otherWorldAddress = 0x10040000;
    memory.put(otherWorldAddress + Offsets::WorldLevels, RemoteArray{levelsData, 1, 1});
    const Winshipping::Ps4::WorldProbe otherWorld{0, 0, otherWorldAddress, 0, 0};
    const auto changedWorld = Winshipping::Ps4::probePickups(memory, imageBase, otherWorld, error, 128, 0, &metadata);
    assert(changedWorld && changedWorld->pickups.size() == 2 && memory.readCount(definition + Offsets::ItemDefinitionItemName) > confirmedNameReads);
    memory.put(weaponClass + Offsets::StructSuper, std::uint64_t{0});
    const auto spoofed = Winshipping::Ps4::probePickups(memory, imageBase, world, error);
    assert(spoofed && !spoofed->pickups[0].isWeapon);
    memory.put(weaponClass + Offsets::StructSuper, worldItemClass);
    memory.put(text + Offsets::TextDataString, RemoteArray{textChars, 15, 15});
    const auto sdkText = Winshipping::Ps4::probePickups(memory, imageBase, world, error);
    assert(sdkText && sdkText->pickups[0].name == "Shield Potion");
    const auto limited = Winshipping::Ps4::probePickups(memory, imageBase, world, error, 2);
    assert(limited && limited->truncated && limited->scannedActors == 2 && limited->pickups.size() == 1);
    const auto rotated = Winshipping::Ps4::probePickups(memory, imageBase, world, error, 2, 1);
    assert(rotated && rotated->truncated && rotated->scannedActors == 2 && rotated->pickups.size() == 1 && rotated->pickups[0].actor == fallbackActor);
    memory.erase(pickedActor + Offsets::ActorRootComponent, sizeof(std::uint64_t));
    const auto unreadable = Winshipping::Ps4::probePickups(memory, imageBase, world, error);
    assert(unreadable && unreadable->pickupActors == 3 && unreadable->unreadableActors == 1 && unreadable->pickups.size() == 2);
    const std::size_t inlineBefore = memory.readCount(nameBlock, 66);
    const std::size_t headerBefore = memory.readCount(nameBlock, sizeof(std::uint16_t));
    memory.erase(nameBlock + 65, 1);
    const auto shortTail = Winshipping::Ps4::probePickups(memory, imageBase, world, error);
    assert(shortTail && shortTail->pickups.size() == 2 && shortTail->pickups[0].name == "Shield Potion");
    assert(memory.readCount(nameBlock, 66) == inlineBefore + 1 && memory.readCount(nameBlock, sizeof(std::uint16_t)) == headerBefore + 1);
    memory.put(worldAddress + Offsets::WorldLevels, RemoteArray{levelsData, 65, 65});
    error.clear();
    assert(!Winshipping::Ps4::probePickups(memory, imageBase, world, error) && error.find("invalid bounds") != std::string::npos);
    std::cout << "PS4 pickup probe tests passed\n";
}
