#include "items/WeaponDefinitionClassifier.hpp"
#include "memory/NativeMemory.hpp"
#include "Offsets.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>

int main() {
    constexpr std::uint64_t imageBase = 0x00007ff700000000;
    constexpr std::uint64_t weaponClass = imageBase + 0x1990FB40;
    constexpr std::uint64_t worldClass = imageBase + 0x194B6760;
    constexpr std::uint64_t weaponCdo = 0x0000600000000100;
    constexpr std::uint64_t worldCdo = 0x0000600000000200;
    constexpr std::uint64_t weaponSubclass = 0x0000600000000300;
    constexpr std::uint64_t consumableClass = 0x0000600000000400;
    constexpr std::uint64_t weaponDefinition = 0x0000600000000500;
    constexpr std::uint64_t consumableDefinition = 0x0000600000000600;
    constexpr std::uint64_t unknownDefinition = 0x0000600000000700;
    constexpr std::uint64_t shieldPotionDefinition = 0x0000600000000a00;
    constexpr std::uint64_t unreadableTypeDefinition = 0x0000600000000b00;
    GuestProcess memory;
    memory.pointers[weaponClass + 0x50] = worldClass;
    memory.pointers[weaponClass + Offsets::ClassDefaultObject] = weaponCdo;
    memory.pointers[weaponCdo + Offsets::ObjectClass] = weaponClass;
    memory.pointers[worldClass + Offsets::ClassDefaultObject] = worldCdo;
    memory.pointers[worldCdo + Offsets::ObjectClass] = worldClass;
    memory.pointers[weaponSubclass + 0x50] = weaponClass;
    memory.pointers[consumableClass + 0x50] = worldClass;
    memory.pointers[weaponDefinition + Offsets::ObjectClass] = weaponSubclass;
    memory.pointers[consumableDefinition + Offsets::ObjectClass] = consumableClass;
    memory.pointers[unknownDefinition + Offsets::ObjectClass] = 0x0000600000000800;
    memory.pointers[shieldPotionDefinition + Offsets::ObjectClass] = weaponSubclass;
    memory.pointers[unreadableTypeDefinition + Offsets::ObjectClass] = weaponSubclass;
    memory.bytes[weaponDefinition + Offsets::ItemDefinitionItemType] = 22;
    memory.bytes[consumableDefinition + Offsets::ItemDefinitionItemType] = 6;
    memory.bytes[shieldPotionDefinition + Offsets::ItemDefinitionItemType] = 6;
    Winshipping::Items::WeaponDefinitionClassifier classifier;
    assert(classifier.initialize(memory, imageBase));
    assert(classifier.classify(memory, weaponDefinition) == true);
    assert(classifier.classify(memory, consumableDefinition) == false);
    assert(classifier.classify(memory, shieldPotionDefinition) == false);
    assert(!classifier.classify(memory, unreadableTypeDefinition).has_value());
    assert(!classifier.classify(memory, unknownDefinition).has_value());
    assert(!classifier.classify(memory, 0x0000600000000900).has_value());
    classifier.reset();
    assert(!classifier.classify(memory, weaponDefinition).has_value());
    memory.pointers[weaponClass + 0x50] = 0x0000600000000800;
    assert(!classifier.initialize(memory, imageBase));
    memory.pointers[weaponClass + 0x50] = worldClass;
    memory.pointers[weaponCdo + Offsets::ObjectClass] = worldClass;
    assert(!classifier.initialize(memory, imageBase));
    std::cout << "weapon definition classifier tests passed\n";
}
