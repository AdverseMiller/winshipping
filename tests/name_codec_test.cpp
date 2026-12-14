#include "names/NameCodec.hpp"

#include <cassert>
#include <iostream>
#include <string_view>

int main() {
    using Winshipping::Names::decodeBytes;
    using Winshipping::Names::decodeIndex;
#if defined(WINSHIPPING_LINUX)
    assert(decodeIndex(0xD6811848U) == 0x253U);
    assert(decodeIndex(0x4AF1CD80U) == 0x25BU);
    assert(decodeIndex(0x8B27BFDAU) == 0x271U);
    assert(decodeIndex(0x52861B3CU) == 0xBFA3FU);
    constexpr char none[] = "\xF5\x47\xE6\x7E";
    constexpr char actor[] = "\x6C\x7E\xF1\xF5\x93";
    constexpr char className[] = "\xA9\x72\x6A\x1A\x0D";
    constexpr char functionClass[] = "\x8A\x37\x3E\x5F\x1E\xCD\xD0\x76";
    constexpr char getActorScale[] = "\x78\x1E\x01\x63\xC8\x72\x0D\x8B\x8C\xEA\xAD\xF5\xF3\x60\xC9";
    constexpr char getDotProduct[] = "\xB7\xFB\x94\x3E\x8C\xAF\xB9\x8B\x29\xEA\x89\xAC\xF3\x60\xC9";
    constexpr char setActorScale[] = "\x78\x1E\x01\x63\xC8\x72\x0D\x8B\x8C\xEA\xAD\xF5\xF3\x60\xA5";
    constexpr char container[] = "\xB5\xBA\xBE\xB1\x96\x7C\x4C\xDB\x48\x82\xA1\x24\x8E\x7A\xD8\x48\xE5";
    constexpr char tiered[] = "\x89\x22\x0E\x09\x8B\x5C\x05\x8B\x72\x93\xD1\xA5\x26\x32\x3C\x4B\x7D\x3C\xEB\xA4\xC7";
    constexpr char normal[] = "\x57\x7B\x9B\xE2\xAA\x9C\x22\xD0\x2E\x90\x2E\x64\x8D\x42\x40\xB4\x17\xA2\x44\x96\xF0\xA7\xDD\x2F\xAA";
    constexpr char rare[] = "\x76\xD2\x91\x82\xEA\xFF\x9A\xBA\xCD\xE5\x22\x11\x6C\xF9\x05\x9E\x18\x7C\x98\xDD\x39\x2C\x82";
    constexpr char rareGroup[] = "\x6D\x0C\xE4\xE5\xE1\x47\x42\x71\x6D\xC8\x29\x8B\x54\xC9\x6E\x5F\x75\xA2\x72\x69\x8C\x04\x2A\x82";
    constexpr char ammoDefinition[] = "\xE4\x5C\xF5\x01\x19\x99\x00\xF9\xD2\x22\xBD\x8A\x23\xEF\x2B\x56\x67\xE5\x43\xFD\x92\x2F";
    constexpr char rareChild[] = "\xA5\x8C\xC4\x19\x19\x2B\xF2\x4E\x62\x91\x68\xE0\x90\x52\xAF\x00\x42\x79\xC9\xE4\x24\x85";
    constexpr char rarityComponent[] = "\xE8\x73\xE2\x93\xCB\xB2\x8A\x6E\x11\x01\x7E\xD3\xC5\x60\xDB\x20\x19\x2E\xC6\x27\x67\x0D\x67\x69\x34\x2D\x18\xC3";
    constexpr char pickupComponent[] = "\xC3\xB0\x5C\x00\xB3\x38\x8A\x6E\x11\x01\x7E\xD3\xC5\x60\xDB\x20\x19\x2E\xC6\x27\x67\x0D\x67\x69\x34\x2D\x18\xC3";
    // Independent entries from the current live name pool, including lengths absent from the former key table.
    constexpr char singleLetter[] = "\xEC";
    constexpr char ui[] = "\x69\xFB";
    constexpr char box[] = "\x18\xE6\x80";
    constexpr char engine[] = "\x51\x84\xED\x3C\xE8\xFD";
    constexpr char transform[] = "\x9F\xC4\x0D\xF6\xF6\x5D\x1F\x00\x95";
    constexpr char intProperty[] = "\x7D\x1D\x5E\xBE\xF9\x25\x58\x64\xF6\x82\xB6";
    constexpr char byteProperty[] = "\x00\x41\xD3\xC5\xC9\x42\x82\xFE\x0D\x37\x97\xE8";
    constexpr char objectProperty[] = "\x01\x62\xE4\x03\xD5\x7F\x91\xC6\x1C\x81\x68\x98\x6B\x8E";
    constexpr char delegateProperty[] = "\x9E\x66\x00\x1A\x30\x41\x14\xCC\x5E\x3D\x02\x79\x0D\x01\xD3\xB2";
    constexpr char lazyObjectProperty[] = "\x40\x10\x45\x35\xE4\x1A\xD6\x8A\x9C\xFB\x19\xF9\x20\xF8\x79\x15\xD5\xCC";
    constexpr char frameBytesUncompressed[] = "\x7B\xA8\x22\x76\xEB\xB1\x76\x8A\x76\x38\x65\xE6\x6D\xB7\x4C\x71\xF0\x2C\xA3\xBF\x9D\xED\x6E\xD7\x3D\x20";
    constexpr char sparseDelegateProperty[] = "\x68\x02\x0F\xC9\x26\xAA\x78\x1D\xD7\x7F\xA6\x71\xB4\xFD\x81\xBC\x23\x54\xE9\x36\x9C\xCE\x4D\x16\xF1\x7D\xC0\xE2\xB6\xE2\x02";
    constexpr char vehicleAudioGroup[] = "\x00\x50\xFB\x35\x97\xF8\x80\xF6\xA8\x51\x60\xB1\xF0\xF9\xCF\x3E\x71\xC9\x6A\xD7\xB6\xFB\x34\xFD\x6E\xE7\xCD\x4D\xBF\xA3\xE7\xBC\x00\x19\xB5\xB4\x8D\x95\xF0\x6B\x80\x1A\xEE\x19\xF0\xD2\xAC\xCE\x58\x57\x33";
    assert(decodeBytes(std::string_view(none, sizeof(none) - 1)) == "None");
    assert(decodeBytes(std::string_view(actor, sizeof(actor) - 1)) == "Actor");
    assert(decodeBytes(std::string_view(className, sizeof(className) - 1)) == "Class");
    assert(decodeBytes(std::string_view(functionClass, sizeof(functionClass) - 1)) == "Function");
    assert(decodeBytes(std::string_view(getActorScale, sizeof(getActorScale) - 1)) == "GetActorScale3D");
    assert(decodeBytes(std::string_view(getDotProduct, sizeof(getDotProduct) - 1)) == "GetDotProductTo");
    assert(decodeBytes(std::string_view(setActorScale, sizeof(setActorScale) - 1)) == "SetActorScale3D");
    assert(decodeBytes(std::string_view(container, sizeof(container) - 1)) == "BuildingContainer");
    assert(decodeBytes(std::string_view(tiered, sizeof(tiered) - 1)) == "Tiered_Chest_Athena_C");
    assert(decodeBytes(std::string_view(normal, sizeof(normal) - 1)) == "AlwaysSpawn_NormalChest_C");
    assert(decodeBytes(std::string_view(rare, sizeof(rare) - 1)) == "AlwaysSpawn_RareChest_C");
    assert(decodeBytes(std::string_view(rareGroup, sizeof(rareGroup) - 1)) == "Loot_ApolloTreasure_Rare");
    assert(decodeBytes(std::string_view(ammoDefinition, sizeof(ammoDefinition) - 1)) == "FortAmmoItemDefinition");
    assert(decodeBytes(std::string_view(rareChild, sizeof(rareChild) - 1)) == "Tiered_Chest_5_Child_C");
    assert(decodeBytes(std::string_view(rarityComponent, sizeof(rarityComponent) - 1)) == "FortItemComponentData_Rarity");
    assert(decodeBytes(std::string_view(pickupComponent, sizeof(pickupComponent) - 1)) == "FortItemComponentData_Pickup");
    assert(decodeBytes(std::string_view(singleLetter, sizeof(singleLetter) - 1)) == "A");
    assert(decodeBytes(std::string_view(ui, sizeof(ui) - 1)) == "UI");
    assert(decodeBytes(std::string_view(box, sizeof(box) - 1)) == "Box");
    assert(decodeBytes(std::string_view(engine, sizeof(engine) - 1)) == "Engine");
    assert(decodeBytes(std::string_view(transform, sizeof(transform) - 1)) == "Transform");
    assert(decodeBytes(std::string_view(intProperty, sizeof(intProperty) - 1)) == "IntProperty");
    assert(decodeBytes(std::string_view(byteProperty, sizeof(byteProperty) - 1)) == "ByteProperty");
    assert(decodeBytes(std::string_view(objectProperty, sizeof(objectProperty) - 1)) == "ObjectProperty");
    assert(decodeBytes(std::string_view(delegateProperty, sizeof(delegateProperty) - 1)) == "DelegateProperty");
    assert(decodeBytes(std::string_view(lazyObjectProperty, sizeof(lazyObjectProperty) - 1)) == "LazyObjectProperty");
    assert(decodeBytes(std::string_view(frameBytesUncompressed, sizeof(frameBytesUncompressed) - 1)) == "FrameBytesUncompressedInKB");
    assert(decodeBytes(std::string_view(sparseDelegateProperty, sizeof(sparseDelegateProperty) - 1)) == "MulticastSparseDelegateProperty");
    assert(decodeBytes(std::string_view(vehicleAudioGroup, sizeof(vehicleAudioGroup) - 1)) == "FortVehicleAudio.ControllerSubsystem.Groups.Default");
#else
    assert(decodeIndex(0x8D762104U) == 0x271U);
    assert(decodeIndex(0x066F349AU) == 0x253U);
    assert(decodeIndex(0x053CEF29U) == 0x25ED47U);
    constexpr char none[] = "\x68\xAC\xBB\x84";
    constexpr char engine[] = "\x34\x81\x02\xC5\x64\x59";
    constexpr char className[] = "\x0F\x93\x36\xA9\x60";
    assert(decodeBytes(std::string_view(none, sizeof(none) - 1)) == "None");
    assert(decodeBytes(std::string_view(engine, sizeof(engine) - 1)) == "Engine");
    assert(decodeBytes(std::string_view(className, sizeof(className) - 1)) == "Class");
#endif
    std::cout << "name codec tests passed\n";
}
