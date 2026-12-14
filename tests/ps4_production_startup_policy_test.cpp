#include "platform/ps4/game/ProductionStartupPolicy.hpp"

#include <cassert>
#include <cstdint>
#include <vector>

using Winshipping::Ps4::Game::ProductionStartupCallbacks;
using Winshipping::Ps4::Game::ProductionStartupLimits;
using Winshipping::Ps4::Game::ProductionStartupStatus;
using Winshipping::Ps4::Game::runProductionStartup;

namespace {

struct Fixture {
    bool title{true};
    bool stageSucceeds{true};
    bool activationSucceeds{true};
    bool runtimeSucceeds{true};
    bool buildChanges{};
    bool stopped{};
    std::uint32_t stopAfterWait{};
    std::uint32_t buildReadyAt{1u};
    std::uint32_t importsReadyAt{1u};
    std::uint32_t displayReadyAt{1u};
    std::uint32_t buildCalls{};
    std::uint32_t importCalls{};
    std::uint32_t displayCalls{};
    std::uint32_t stages{};
    std::uint32_t activations{};
    std::uint32_t starts{};
    std::uint32_t waits{};
    std::vector<ProductionStartupStatus> reports;

    static bool quick(void* raw) { return static_cast<Fixture*>(raw)->title; }
    static bool build(void* raw) {
        auto& self = *static_cast<Fixture*>(raw);
        return ++self.buildCalls >= self.buildReadyAt && (!self.buildChanges || self.buildCalls == 1u);
    }
    static bool imports(void* raw) {
        auto& self = *static_cast<Fixture*>(raw);
        return ++self.importCalls >= self.importsReadyAt;
    }
    static bool stage(void* raw) {
        auto& self = *static_cast<Fixture*>(raw);
        ++self.stages;
        return self.stageSucceeds;
    }
    static bool activate(void* raw) {
        auto& self = *static_cast<Fixture*>(raw);
        ++self.activations;
        return self.activationSucceeds;
    }
    static bool display(void* raw) {
        auto& self = *static_cast<Fixture*>(raw);
        return ++self.displayCalls >= self.displayReadyAt;
    }
    static bool start(void* raw) {
        auto& self = *static_cast<Fixture*>(raw);
        ++self.starts;
        return self.runtimeSucceeds;
    }
    static bool cancelled(void* raw) { return static_cast<Fixture*>(raw)->stopped; }
    static bool wait(void* raw, std::uint32_t delay) {
        auto& self = *static_cast<Fixture*>(raw);
        assert(delay == 1000u);
        ++self.waits;
        if (self.stopAfterWait && self.waits == self.stopAfterWait) self.stopped = true;
        return true;
    }
    static void report(void* raw, ProductionStartupStatus status) { static_cast<Fixture*>(raw)->reports.push_back(status); }
    ProductionStartupCallbacks callbacks() { return {this, quick, build, imports, stage, activate, display, start, cancelled, wait, report}; }
};

constexpr ProductionStartupLimits Limits{3u, 3u, 3u, 1000u};

}

int main() {
    Fixture success;
    success.buildReadyAt = 2u;
    success.importsReadyAt = 2u;
    success.displayReadyAt = 2u;
    assert(runProductionStartup(success.callbacks(), Limits) == ProductionStartupStatus::Running);
    assert(success.stages == 1u && success.activations == 1u && success.starts == 1u && success.waits == 3u && success.reports.back() == ProductionStartupStatus::Running);

    Fixture wrongTitle;
    wrongTitle.title = false;
    assert(runProductionStartup(wrongTitle.callbacks(), Limits) == ProductionStartupStatus::WrongTitle);
    assert(wrongTitle.buildCalls == 0u && wrongTitle.stages == 0u && wrongTitle.activations == 0u);

    Fixture buildTimeout;
    buildTimeout.buildReadyAt = 4u;
    assert(runProductionStartup(buildTimeout.callbacks(), Limits) == ProductionStartupStatus::BuildTimeout);
    assert(buildTimeout.buildCalls == 3u && buildTimeout.importCalls == 0u && buildTimeout.stages == 0u);

    Fixture importTimeout;
    importTimeout.importsReadyAt = 4u;
    assert(runProductionStartup(importTimeout.callbacks(), Limits) == ProductionStartupStatus::ImportTimeout);
    assert(importTimeout.importCalls == 3u && importTimeout.stages == 0u);

    Fixture stageFailed;
    stageFailed.stageSucceeds = false;
    assert(runProductionStartup(stageFailed.callbacks(), Limits) == ProductionStartupStatus::StagingFailed);
    assert(stageFailed.stages == 1u && stageFailed.activations == 0u);

    Fixture activationFailed;
    activationFailed.activationSucceeds = false;
    assert(runProductionStartup(activationFailed.callbacks(), Limits) == ProductionStartupStatus::ActivationFailed);
    assert(activationFailed.stages == 1u && activationFailed.activations == 1u && activationFailed.starts == 0u);

    Fixture displayTimeout;
    displayTimeout.displayReadyAt = 4u;
    assert(runProductionStartup(displayTimeout.callbacks(), Limits) == ProductionStartupStatus::DisplayTimeout);
    assert(displayTimeout.stages == 1u && displayTimeout.activations == 1u && displayTimeout.starts == 0u);

    Fixture changed;
    changed.buildChanges = true;
    assert(runProductionStartup(changed.callbacks(), Limits) == ProductionStartupStatus::BuildChanged);
    assert(changed.activations == 1u && changed.starts == 0u);

    Fixture runtimeFailed;
    runtimeFailed.runtimeSucceeds = false;
    assert(runProductionStartup(runtimeFailed.callbacks(), Limits) == ProductionStartupStatus::RuntimeFailed);
    assert(runtimeFailed.activations == 1u && runtimeFailed.starts == 1u);

    Fixture stopped;
    stopped.stopAfterWait = 1u;
    stopped.buildReadyAt = 3u;
    assert(runProductionStartup(stopped.callbacks(), Limits) == ProductionStartupStatus::Cancelled);
    assert(stopped.stages == 0u && stopped.activations == 0u);

    Fixture invalid;
    assert(runProductionStartup(invalid.callbacks(), {0u, 3u, 3u, 1000u}) == ProductionStartupStatus::InvalidCallbacks);
}
