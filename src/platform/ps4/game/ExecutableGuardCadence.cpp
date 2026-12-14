#include "platform/ps4/game/ExecutableGuardCadence.hpp"

namespace Winshipping::Ps4::Game {

ExecutableGuardCadence::ExecutableGuardCadence(ExecutableGuardCallbacks callbacks) : callbacks_(callbacks) {}

void ExecutableGuardCadence::reset() {
    pinned_.reset();
    lastFull_ = {};
    lastCheck_ = {};
}

std::optional<ExecutableIdentity> ExecutableGuardCadence::check(Clock::time_point now, std::string& error) {
    if (!callbacks_.full || !callbacks_.quick) { error = "executable guard callbacks are unavailable"; reset(); return std::nullopt; }
    const bool fullDue = !pinned_ || now < lastCheck_ || now - lastFull_ >= FullCheckInterval;
    const auto observed = fullDue ? callbacks_.full(callbacks_.context, error) : callbacks_.quick(callbacks_.context, error);
    if (!observed || (pinned_ && (observed->pid != pinned_->pid || observed->imageBase != pinned_->imageBase))) {
        if (!fullDue) {
            std::string fullError;
            callbacks_.full(callbacks_.context, fullError);
        }
        if (observed) error = "executable identity changed during revalidation";
        reset();
        return std::nullopt;
    }
    pinned_ = observed;
    lastCheck_ = now;
    if (fullDue) lastFull_ = now;
    return observed;
}

}
