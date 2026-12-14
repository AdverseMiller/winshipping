#include "items/PickupClassFilter.hpp"

#include "Offsets.hpp"
#include "memory/ProcessMemory.hpp"
#include "names/UnrealNamePool.hpp"

#include <optional>
#include <unordered_set>
#include <vector>

namespace Winshipping::Items {
namespace {

bool plausible(std::uint64_t pointer) { return pointer >= 0x10000 && pointer < 0x0000800000000000ULL && (pointer & 7) == 0; }

template <typename T>
std::optional<T> read(ProcessMemory& memory, std::uint64_t address) {
    T value{};
    if (memory.read(address, MutableBytes(reinterpret_cast<char*>(&value), sizeof(value))) != 0) return std::nullopt;
    return value;
}

bool verifyNativeClass(ProcessMemory& memory, Winshipping::Names::UnrealNamePool& names, std::uint64_t address, std::string_view expectedName) {
    const auto name = read<std::uint32_t>(memory, address + Offsets::ObjectName);
    const auto defaultObject = read<std::uint64_t>(memory, address + Offsets::ClassDefaultObject);
    const auto defaultClass = defaultObject && plausible(*defaultObject) ? read<std::uint64_t>(memory, *defaultObject + Offsets::ObjectClass) : std::nullopt;
    return name && names.resolve(*name) == expectedName && defaultClass && *defaultClass == address;
}

}

bool PickupClassFilter::initialize(ProcessMemory& memory, std::uint64_t imageBase) {
    if (imageBase_ == imageBase && pickupClass_ && effectClass_) return true;
    reset();
    if (!plausible(imageBase)) return false;
    const auto pickupClass = imageBase + Offsets::PickupClassRva;
    const auto effectClass = imageBase + Offsets::PickupEffectClassRva;
    Winshipping::Names::UnrealNamePool names(memory, imageBase);
    if (!names.valid() || !verifyNativeClass(memory, names, pickupClass, "FortPickup") || !verifyNativeClass(memory, names, effectClass, "FortPickupEffect")) return false;
    imageBase_ = imageBase;
    pickupClass_ = pickupClass;
    effectClass_ = effectClass;
    return true;
}

PickupActorKind PickupClassFilter::classify(ProcessMemory& memory, std::uint64_t actorClass) {
    if (!pickupClass_ || !effectClass_ || !plausible(actorClass)) return PickupActorKind::Unknown;
    if (const auto found = cache_.find(actorClass); found != cache_.end()) return found->second;
    std::vector<std::uint64_t> ancestry;
    std::unordered_set<std::uint64_t> visited;
    std::uint64_t current = actorClass;
    PickupActorKind kind = PickupActorKind::Other;
    for (unsigned depth = 0; depth < 48 && plausible(current) && visited.insert(current).second; ++depth) {
        if (current == pickupClass_) { kind = PickupActorKind::Pickup; break; }
        if (current == effectClass_) { kind = PickupActorKind::Effect; break; }
        if (const auto found = cache_.find(current); found != cache_.end()) { kind = found->second; break; }
        ancestry.push_back(current);
        const auto parent = read<std::uint64_t>(memory, current + Offsets::StructSuper);
        if (!parent) { kind = PickupActorKind::Unknown; break; }
        current = *parent;
    }
    if (kind != PickupActorKind::Unknown) {
        for (const auto ancestor : ancestry) cache_[ancestor] = kind;
        cache_[actorClass] = kind;
    }
    return kind;
}

void PickupClassFilter::reset() {
    imageBase_ = 0;
    pickupClass_ = 0;
    effectClass_ = 0;
    cache_.clear();
}

}
