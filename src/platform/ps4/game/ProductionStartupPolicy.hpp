#pragma once

#include <cstdint>

namespace Winshipping::Ps4::Game {

enum class ProductionStartupStatus : std::uint32_t { NotStarted, WaitingForBuild, WaitingForImports, StagingFrame, ActivatingRenderer, WaitingForDisplay, StartingRuntime, Running, InvalidCallbacks, WrongTitle, BuildTimeout, ImportTimeout, StagingFailed, ActivationFailed, DisplayTimeout, BuildChanged, RuntimeFailed, Cancelled, WorkerStartFailed };

struct ProductionStartupLimits {
    std::uint32_t buildAttempts{};
    std::uint32_t importAttempts{};
    std::uint32_t displayAttempts{};
    std::uint32_t retryMicroseconds{};
};

struct ProductionStartupCallbacks {
    void* context{};
    bool (*quickTarget)(void*){};
    bool (*exactBuild)(void*){};
    bool (*importsReady)(void*){};
    bool (*stageFrame)(void*){};
    bool (*activateRenderer)(void*){};
    bool (*initialSubmissionReady)(void*){};
    bool (*startRuntime)(void*){};
    bool (*cancelled)(void*){};
    bool (*wait)(void*, std::uint32_t){};
    void (*report)(void*, ProductionStartupStatus){};
};

ProductionStartupStatus runProductionStartup(ProductionStartupCallbacks callbacks, ProductionStartupLimits limits);

}
