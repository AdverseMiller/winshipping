#pragma once

#include "chests/BuriedChestScanner.hpp"
#include "platform/linux/FlightDirection.hpp"
#include "platform/linux/call/CallBridge.hpp"
#include "platform/linux/memory/LinuxDirectMemory.hpp"
#include "platform/ps4/display/shell/runtime/VehicleFlightPlan.hpp"

#include <chrono>
#include <cstdint>
#include <memory>
#include <vector>

namespace Winshipping::Linux {

struct VehicleFlightInput {
    Call::CallContext context{};
    std::uint64_t controller{};
    std::uint64_t pawn{};
    std::uint64_t vehicle{};
    std::vector<Chests::LootChest> chests;
    double speedMetersPerSecond{};
    FlightAxes axes{};
    bool chestFlight{};
    bool directionalFlight{};
    std::chrono::steady_clock::time_point updated{};
};

class VehicleFlight {
  public:
    int tick(const VehicleFlightInput& input);
    void reset();

  private:
    std::unique_ptr<Platform::Linux::LinuxDirectMemory> memory_;
    Call::CallContext context_{};
    Ps4::Shell::CannonFlightState plan_{};
    std::uint64_t activeVehicle_{};
    std::uint64_t activeRoot_{};
    std::uint64_t skippedChest_{};
    std::chrono::steady_clock::time_point skipUntil_{};
    std::chrono::steady_clock::time_point nextCall_{};
    std::chrono::steady_clock::time_point nextErrorLog_{};
    bool moving_{};
    bool directional_{};
    int status_{-4};
};

}
