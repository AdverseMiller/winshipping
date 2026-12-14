#pragma once

#include "platform/ps4/input/PadRead.hpp"

#include <chrono>
#include <cstdint>

namespace Winshipping::Ps4::Input {

class PadSampleContinuity {
  public:
    static constexpr auto MaximumReadFailureHold = std::chrono::milliseconds(75);

    std::uint32_t update(const PadReadResult& sample, std::chrono::steady_clock::time_point now);
    void clear();

  private:
    std::int32_t user_{-1};
    std::int32_t handle_{-1};
    std::uint32_t buttons_{};
    std::uint32_t blockedButtons_{};
    std::chrono::steady_clock::time_point lastSuccess_{};
    bool haveSample_{};
};

}
