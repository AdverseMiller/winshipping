#pragma once

#include "memory/ProcessMemory.hpp"
#include "platform/ps4/ActorProbe.hpp"
#include "platform/ps4/WorldProbe.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Shell {

class VehicleInteractDebug {
  public:
    enum class Mode : std::uint8_t { Cycle, Enter, Exit };
    void tick(ProcessMemory& memory, std::uint64_t imageBase, const WorldProbe& world, const ActorProbeResult* actors, bool enabled, std::chrono::steady_clock::time_point now, Mode mode = Mode::Cycle, std::uint64_t expectedVehicle = 0);
    void reset();
    bool completed() const { return outcome_ == Outcome::Completed; }
    bool failed() const { return outcome_ == Outcome::Failed; }

  private:
    enum class Phase : std::uint8_t { Search, Start, Hold, Enter, End, WaitEnter, Exit, WaitExit, Cancel };
    enum class Outcome : std::uint8_t { Pending, Completed, Failed };
    bool localContext(ProcessMemory& memory, const WorldProbe& world, std::uint64_t& currentVehicle);
    bool selectContextVehicle(ProcessMemory& memory, std::uint64_t expectedVehicle);
    bool selectCachedVehicle(ProcessMemory& memory, const ActorProbeResult* actors, std::uint64_t expectedVehicle);
    bool vehicleReachable(ProcessMemory& memory) const;
    bool queue(ProcessMemory& memory, std::uint32_t index, const char* owner, const char* name, std::uint32_t span, const void* parameters, std::size_t size, bool exiting, std::chrono::steady_clock::time_point now);

    Phase phase_{Phase::Search};
    std::uint64_t imageBase_{};
    std::uint64_t world_{};
    std::uint64_t controller_{};
    std::uint64_t pawn_{};
    std::uint64_t interaction_{};
    std::uint64_t vehicle_{};
    std::uint64_t vehicleClass_{};
    std::uint64_t vehicleRoot_{};
    std::uint64_t interactComponent_{};
    std::uint64_t optionalData_{};
    std::uint32_t holdMilliseconds_{};
    std::uint32_t requestId_{};
    std::uint8_t interactionAttempt_{};
    bool awaiting_{};
    bool cancelRequested_{};
    Outcome outcome_{Outcome::Pending};
    std::chrono::steady_clock::time_point nextAction_{};
    std::chrono::steady_clock::time_point holdUntil_{};
    std::chrono::steady_clock::time_point requestDeadline_{};
    std::chrono::steady_clock::time_point transitionDeadline_{};
};

}
