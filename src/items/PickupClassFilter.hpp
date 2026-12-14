#pragma once

#include <cstdint>
#include <unordered_map>

class ProcessMemory;

namespace Winshipping::Items {

enum class PickupActorKind { Unknown, Other, Pickup, Effect };

class PickupClassFilter {
  public:
    bool initialize(ProcessMemory& memory, std::uint64_t imageBase);
    PickupActorKind classify(ProcessMemory& memory, std::uint64_t actorClass);
    void reset();

  private:
    std::uint64_t imageBase_{};
    std::uint64_t pickupClass_{};
    std::uint64_t effectClass_{};
    std::unordered_map<std::uint64_t, PickupActorKind> cache_;
};

}
