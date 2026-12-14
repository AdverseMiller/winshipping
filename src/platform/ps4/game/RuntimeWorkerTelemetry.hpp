#pragma once

#include <cstdint>

namespace Winshipping::Ps4::Game {

struct RuntimeWorkerTelemetry {
    std::uint64_t completedFrames{};
    std::uint64_t failedSceneCaptures{};
    std::uint64_t failedPickupProbes{};
    std::uint64_t captureNsLast{};
    std::uint64_t captureNsPeak{};
    std::uint64_t pickupProbeNsLast{};
    std::uint64_t pickupProbeNsPeak{};
    std::uint64_t publishNsLast{};
    std::uint64_t publishNsPeak{};
    std::uint64_t frameIntervalNsLast{};
};

}

extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Game::RuntimeWorkerTelemetry winshipping_ps4_runtime_worker_telemetry;
