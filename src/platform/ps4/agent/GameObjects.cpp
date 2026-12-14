#include "platform/ps4/agent/GameObjects.hpp"

#include "platform/ps4/Offsets.hpp"

#include <algorithm>
#include <array>
#include <cstring>

namespace Winshipping::Ps4::Agent {
namespace {

template <typename T> bool read(ProcessMemory& memory, std::uint64_t address, T& value) { return memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&value), sizeof(value)}) == 0; }

bool pointer(std::uint64_t value) { return value >= 0x10000 && value <= 0x00007FFFFFFFFFFFULL && (value & 7) == 0; }

struct ObjectItem {
    std::uint64_t packed{};
    std::uint32_t low{};
    std::int32_t serial{};
    std::uint8_t tail[8]{};
};

struct ObjectArray {
    std::uint64_t chunks{};
    std::int32_t count{};
    std::int32_t capacity{};
    std::int32_t chunkCount{};
    std::int32_t chunkCapacity{};
};

static_assert(sizeof(ObjectItem) == 24);
static_assert(sizeof(ObjectArray) == 24);

std::uint64_t unpack(const ObjectItem& item) {
    if (item.packed & 0x1020000000000000ULL) return 0;
    const std::uint64_t address = ((item.packed & 0x3FFF00000000ULL) | item.low) << 3;
    return pointer(address) ? address : 0;
}

}

bool GameObjects::valid() {
    if (initialized_) return true;
    std::array<std::uint32_t, 2> metadata{};
    if (memory_.read(imageBase_ + Offsets::GNames, MutableBytes{reinterpret_cast<std::uint8_t*>(metadata.data()), sizeof(metadata)}) != 0 || metadata[0] > 0x4000 || metadata[1] > 0x20000) return false;
    currentBlock_ = metadata[0];
    initialized_ = name(0, "None");
    return initialized_;
}

bool GameObjects::name(std::uint32_t index, std::string_view expected) {
    if ((index >> 16) > currentBlock_ || expected.empty() || expected.size() > 255) return false;
    std::uint64_t block{};
    if (!read(memory_, imageBase_ + Offsets::GNames + 8 + (static_cast<std::uint64_t>(index >> 16) * 8), block) || !pointer(block)) return false;
    const std::uint64_t entry = block + (static_cast<std::uint64_t>(index & 0xffff) * 2);
    std::array<std::uint8_t, 258> bytes{};
    if (memory_.read(entry, MutableBytes{bytes.data(), expected.size() + 2}) != 0) return false;
    std::uint16_t header{};
    std::memcpy(&header, bytes.data(), sizeof(header));
    return !(header & 1) && (header >> 6) == expected.size() && std::memcmp(bytes.data() + 2, expected.data(), expected.size()) == 0;
}

std::uint64_t GameObjects::findFunction(std::string_view owner, std::string_view functionName) {
    if (!valid()) return 0;
    std::int32_t index = -1;
    std::uint32_t expectedParameterSpan{};
    if (owner == "Actor" && functionName == "K2_SetActorLocationAndRotation") { index = 0x6cc; expectedParameterSpan = 0x132; }
    if (owner == "FortAthenaVehicle" && functionName == "FindSeatIndex") { index = 0x8018; expectedParameterSpan = 0x10; }
    if (index < 0) return 0;
    return findFunction(static_cast<std::uint32_t>(index), owner, functionName, expectedParameterSpan);
}

std::uint64_t GameObjects::findFunction(std::uint32_t index, std::string_view owner, std::string_view functionName, std::uint32_t expectedParameterSpan) {
    if (!valid() || owner.empty() || functionName.empty() || expectedParameterSpan > 1024) return 0;
    ObjectArray objects{};
    if (!read(memory_, imageBase_ + Offsets::GObjects, objects) || !pointer(objects.chunks) || objects.count <= 0 || static_cast<std::uint32_t>(objects.count) <= index || objects.count > 20000000 || objects.chunkCount <= 0 || static_cast<std::uint32_t>(objects.chunkCount) <= index / 65536 || objects.chunkCount > 512) return 0;
    std::uint64_t chunk{};
    ObjectItem item{};
    if (!read(memory_, objects.chunks + static_cast<std::uint64_t>(index / 65536) * 8, chunk) || !pointer(chunk) || !read(memory_, chunk + static_cast<std::uint64_t>(index % 65536) * sizeof(ObjectItem), item)) return 0;
    const std::uint64_t object = unpack(item);
    std::uint64_t outer{};
    std::uint32_t objectName{};
    std::uint32_t outerName{};
    std::uint32_t parameterSpan{};
    if (!object || !read(memory_, object + Offsets::ObjectName, objectName) || !name(objectName, functionName) || !read(memory_, object + Offsets::ObjectOuter, outer) || !pointer(outer) || !read(memory_, outer + Offsets::ObjectName, outerName) || !name(outerName, owner) || !read(memory_, object + Offsets::FunctionParameterSpan, parameterSpan) || parameterSpan != expectedParameterSpan || !isA(object, "Function")) return 0;
    return object;
}

std::uint64_t GameObjects::findFunctionByName(std::string_view owner, std::string_view functionName, std::uint32_t expectedParameterSpan) {
    if (!valid() || owner.empty() || functionName.empty() || expectedParameterSpan > 1024) return 0;
    ObjectArray objects{};
    if (!read(memory_, imageBase_ + Offsets::GObjects, objects) || !pointer(objects.chunks) || objects.count <= 0 || objects.count > 2000000 || objects.chunkCount <= 0 || objects.chunkCount > 32) return 0;
    constexpr std::size_t BatchItems = 512;
    std::array<ObjectItem, BatchItems> batch{};
    for (std::int32_t base = 0; base < objects.count; base += BatchItems) {
        std::uint64_t chunk{};
        if (!read(memory_, objects.chunks + static_cast<std::uint64_t>(base / 65536) * 8, chunk) || !pointer(chunk)) return 0;
        const std::size_t count = std::min<std::size_t>(BatchItems, static_cast<std::size_t>(objects.count - base));
        if (memory_.read(chunk + static_cast<std::uint64_t>(base % 65536) * sizeof(ObjectItem), MutableBytes{reinterpret_cast<std::uint8_t*>(batch.data()), count * sizeof(ObjectItem)}) != 0) return 0;
        for (std::size_t itemIndex = 0; itemIndex < count; ++itemIndex) {
            const std::uint64_t object = unpack(batch[itemIndex]);
            std::uint32_t span{};
            std::uint32_t objectName{};
            std::uint64_t outer{};
            std::uint32_t outerName{};
            if (!object || !read(memory_, object + Offsets::FunctionParameterSpan, span) || span != expectedParameterSpan || !read(memory_, object + Offsets::ObjectName, objectName) || !name(objectName, functionName) || !read(memory_, object + Offsets::ObjectOuter, outer) || !pointer(outer) || !read(memory_, outer + Offsets::ObjectName, outerName) || !name(outerName, owner) || !isA(object, "Function")) continue;
            return object;
        }
    }
    return 0;
}

std::uint64_t GameObjects::resolveWeakObject(std::int32_t index, std::int32_t serial) {
    if (index < 0 || serial <= 0) return 0;
    ObjectArray objects{};
    if (!read(memory_, imageBase_ + Offsets::GObjects, objects) || !pointer(objects.chunks) || objects.count <= index || objects.chunkCount <= index / 65536) return 0;
    std::uint64_t chunk{};
    ObjectItem item{};
    if (!read(memory_, objects.chunks + static_cast<std::uint64_t>(index / 65536) * 8, chunk) || !pointer(chunk) || !read(memory_, chunk + static_cast<std::uint64_t>(index % 65536) * sizeof(ObjectItem), item) || item.serial != serial) return 0;
    const std::uint64_t object = unpack(item);
    std::int32_t internalIndex{};
    return object && read(memory_, object + Offsets::ObjectInternalIndex, internalIndex) && internalIndex == index ? object : 0;
}

bool GameObjects::isA(std::uint64_t object, std::string_view className) {
    std::uint64_t klass{};
    if (!valid() || !pointer(object) || !read(memory_, object + Offsets::ObjectClass, klass)) return false;
    for (unsigned depth = 0; depth < 32 && pointer(klass); ++depth) {
        std::uint32_t nameIndex{};
        if (!read(memory_, klass + Offsets::ObjectName, nameIndex)) return false;
        if (name(nameIndex, className)) return true;
        if (!read(memory_, klass + Offsets::StructSuper, klass)) return false;
    }
    return false;
}

bool GameObjects::sameClass(std::uint64_t object, std::uint64_t expectedClass) {
    std::uint64_t klass{};
    return pointer(object) && pointer(expectedClass) && read(memory_, object + Offsets::ObjectClass, klass) && klass == expectedClass;
}

}
