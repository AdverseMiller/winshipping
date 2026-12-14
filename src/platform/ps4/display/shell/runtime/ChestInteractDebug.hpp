#pragma once

#include "memory/ProcessMemory.hpp"
#include "platform/ps4/WorldProbe.hpp"
#include "platform/ps4/ActorProbe.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Shell {

class ChestInteractDebug {
  public:
    void tick(ProcessMemory& memory, std::uint64_t imageBase, const WorldProbe& world, const ActorProbeResult* actors, bool enabled, std::chrono::steady_clock::time_point now, std::uint64_t expectedChest = 0);
    void reset();
    bool opened() const { return outcome_ == Outcome::Opened; }
    bool failed() const { return outcome_ == Outcome::Failed; }
    bool busy() const { return awaiting_ || phase_ != Phase::Search; }

  private:
    enum class Phase : std::uint8_t { Search, Start, Hold, Simple, Attempt, End, Cancel };
    enum class Outcome : std::uint8_t { Pending, Opened, Failed };
    bool localContext(ProcessMemory& memory, const WorldProbe& world);
    bool selectInteractionChest(ProcessMemory& memory, std::uint64_t expectedChest);
    bool chestReachable(ProcessMemory& memory) const;
    bool queue(std::uint32_t index, const char* name, std::uint32_t span, const void* parameters, std::size_t size, std::chrono::steady_clock::time_point now);

    Phase phase_{Phase::Search};
    std::uint64_t imageBase_{};
    std::uint64_t world_{};
    std::uint64_t controller_{};
    std::uint64_t pawn_{};
    std::uint64_t interaction_{};
    std::uint64_t chest_{};
    std::uint64_t chestClass_{};
    std::uint64_t chestRoot_{};
    std::uint64_t interactComponent_{};
    std::uint64_t optionalData_{};
    std::uint32_t holdMilliseconds_{750};
    std::uint8_t interactionAttempt_{};
    bool simpleMode_{};
    std::uint32_t requestId_{};
    bool awaiting_{};
    bool cancelRequested_{};
    Outcome outcome_{Outcome::Pending};
    std::chrono::steady_clock::time_point nextSearch_{};
    std::chrono::steady_clock::time_point holdUntil_{};
    std::chrono::steady_clock::time_point requestDeadline_{};
};

}
