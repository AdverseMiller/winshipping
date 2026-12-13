#pragma once

#include <cstdint>
#include <string>

namespace Winshipping::Linux::Call {

struct CallDeviceSnapshot {
    std::int32_t tid{};
    std::int32_t status{};
    std::uint32_t stage{};
    std::uint32_t captureChecks{};
    std::uint32_t restoreChecks{};
    std::uint32_t sampleCount{};
    std::uint64_t entryHitNs{};
    std::uint64_t completedNs{};
    std::uint64_t lastRip{};
    std::uint64_t lastSp{};
};

const char* callStageName(std::uint32_t stage);
bool readCallDeviceStatus(CallDeviceSnapshot& snapshot, std::string& error);
bool retryStalledCall(CallDeviceSnapshot& snapshot, std::string& error);

}
