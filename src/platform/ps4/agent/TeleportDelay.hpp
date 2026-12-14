#pragma once

#include <cstdint>

namespace Winshipping::Ps4::Agent {

inline constexpr std::uint32_t MaximumTeleportDelayMilliseconds = 10000;

inline std::uint64_t packTeleportDelay(std::uint32_t floor, std::uint32_t ceiling) { return (static_cast<std::uint64_t>(floor) << 32) | ceiling; }
inline std::uint32_t teleportDelayFloor(std::uint64_t packed) { return static_cast<std::uint32_t>(packed >> 32); }
inline std::uint32_t teleportDelayCeiling(std::uint64_t packed) { return static_cast<std::uint32_t>(packed); }
inline bool validTeleportDelay(std::uint64_t packed) { return teleportDelayFloor(packed) <= teleportDelayCeiling(packed) && teleportDelayCeiling(packed) <= MaximumTeleportDelayMilliseconds; }
inline std::uint32_t sampleTeleportDelay(std::uint64_t packed, std::uint64_t randomValue) { return teleportDelayFloor(packed) + static_cast<std::uint32_t>(randomValue % (static_cast<std::uint64_t>(teleportDelayCeiling(packed)) - teleportDelayFloor(packed) + 1)); }

}
