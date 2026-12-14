#pragma once

#include "platform/ps4/game/TargetGuard.hpp"

#include <chrono>
#include <optional>
#include <string>

namespace Winshipping::Ps4::Game {

struct ExecutableGuardCallbacks {
    void* context{};
    std::optional<ExecutableIdentity> (*full)(void*, std::string&){};
    std::optional<ExecutableIdentity> (*quick)(void*, std::string&){};
};

class ExecutableGuardCadence {
  public:
    using Clock = std::chrono::steady_clock;
    static constexpr auto FullCheckInterval = std::chrono::seconds(1);

    explicit ExecutableGuardCadence(ExecutableGuardCallbacks callbacks);
    std::optional<ExecutableIdentity> check(Clock::time_point now, std::string& error);
    void reset();

  private:
    ExecutableGuardCallbacks callbacks_;
    std::optional<ExecutableIdentity> pinned_;
    Clock::time_point lastFull_{};
    Clock::time_point lastCheck_{};
};

}
