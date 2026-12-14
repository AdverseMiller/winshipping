#include "platform/ps4/game/ExecutableGuardCadence.hpp"

#include <cassert>
#include <chrono>
#include <optional>
#include <string>

namespace {

using Winshipping::Ps4::Game::ExecutableIdentity;

struct Fixture {
    unsigned fullCalls{};
    unsigned quickCalls{};
    std::optional<ExecutableIdentity> fullIdentity{ExecutableIdentity{17, 0x400000}};
    std::optional<ExecutableIdentity> quickIdentity{ExecutableIdentity{17, 0x400000}};

    static std::optional<ExecutableIdentity> full(void* context, std::string& error) {
        auto& fixture = *static_cast<Fixture*>(context);
        ++fixture.fullCalls;
        if (!fixture.fullIdentity) error = "full guard failed";
        return fixture.fullIdentity;
    }

    static std::optional<ExecutableIdentity> quick(void* context, std::string& error) {
        auto& fixture = *static_cast<Fixture*>(context);
        ++fixture.quickCalls;
        if (!fixture.quickIdentity) error = "quick guard failed";
        return fixture.quickIdentity;
    }
};

}

int main() {
    using Winshipping::Ps4::Game::ExecutableGuardCadence;
    using Winshipping::Ps4::Game::ExecutableGuardCallbacks;
    using Clock = ExecutableGuardCadence::Clock;
    Fixture fixture;
    ExecutableGuardCadence guard(ExecutableGuardCallbacks{&fixture, Fixture::full, Fixture::quick});
    const auto start = Clock::time_point{} + std::chrono::seconds(100);
    std::string error;
    assert(guard.check(start, error) && fixture.fullCalls == 1 && fixture.quickCalls == 0);
    assert(guard.check(start + std::chrono::milliseconds(999), error) && fixture.fullCalls == 1 && fixture.quickCalls == 1);
    assert(guard.check(start + std::chrono::seconds(1), error) && fixture.fullCalls == 2 && fixture.quickCalls == 1);
    fixture.quickIdentity = ExecutableIdentity{18, 0x500000};
    error.clear();
    assert(!guard.check(start + std::chrono::milliseconds(1100), error) && error == "executable identity changed during revalidation" && fixture.fullCalls == 3 && fixture.quickCalls == 2);
    fixture.quickIdentity = ExecutableIdentity{17, 0x400000};
    assert(guard.check(start + std::chrono::milliseconds(1200), error) && fixture.fullCalls == 4);
    fixture.quickIdentity.reset();
    error.clear();
    assert(!guard.check(start + std::chrono::milliseconds(1300), error) && error == "quick guard failed" && fixture.fullCalls == 5 && fixture.quickCalls == 3);
    fixture.fullIdentity.reset();
    error.clear();
    assert(!guard.check(start + std::chrono::milliseconds(1400), error) && error == "full guard failed" && fixture.fullCalls == 6);
    fixture.fullIdentity = ExecutableIdentity{17, 0x400000};
    fixture.quickIdentity = fixture.fullIdentity;
    assert(guard.check(start + std::chrono::milliseconds(1500), error) && fixture.fullCalls == 7);
    assert(guard.check(start + std::chrono::milliseconds(1490), error) && fixture.fullCalls == 8);
    fixture.fullIdentity = ExecutableIdentity{19, 0x600000};
    error.clear();
    assert(!guard.check(start + std::chrono::milliseconds(2490), error) && error == "executable identity changed during revalidation" && fixture.fullCalls == 9);
    assert(guard.check(start + std::chrono::milliseconds(2500), error) && fixture.fullCalls == 10);
    guard.reset();
    assert(guard.check(start + std::chrono::milliseconds(2501), error) && fixture.fullCalls == 11);
}
