#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>

namespace Config {


inline constexpr std::chrono::milliseconds DisplayInterval{200};
inline constexpr std::chrono::milliseconds ActorRefreshInterval{16};
inline constexpr std::chrono::milliseconds BoxAnchorRefreshInterval{4};
inline constexpr std::uint16_t DefaultOverlayRefreshRateHz = 360;
inline constexpr std::uint8_t BoxTargetGraceRebuilds = 8;
inline constexpr std::chrono::milliseconds ActorSnapshotExpiry{100};
inline constexpr std::chrono::milliseconds VehicleStateRefreshInterval{100};
inline constexpr std::chrono::milliseconds WeaponStateRefreshInterval{100};
inline constexpr std::chrono::milliseconds ActiveLoopInterval{4};
inline constexpr std::chrono::milliseconds IdleLoopInterval{8};
inline constexpr std::chrono::seconds GroundItemRefreshInterval{2};
inline constexpr std::chrono::seconds GroundItemStaleGraceInterval{4};
inline constexpr std::chrono::seconds NegativePickupCacheLifetime{30};
inline constexpr std::chrono::seconds LlamaDiscoveryRefreshInterval{10};
inline constexpr std::chrono::seconds LlamaDiscoveryRetryInterval{1};
inline constexpr std::chrono::seconds LlamaStaleGrace{30};
inline constexpr std::chrono::milliseconds LlamaMarkerRefreshInterval{100};
inline constexpr std::chrono::seconds PossibleChestSiteRefreshInterval{8};
inline constexpr std::chrono::seconds LootChestDiscoveryRefreshInterval{8};
inline constexpr std::chrono::milliseconds LootChestStateRefreshInterval{500};
inline constexpr std::size_t GroundItemProbeBudget = 32;
inline constexpr std::size_t GroundItemClassProbeBudget = 2048;
inline constexpr double DefaultSmoothing = 34.0;
inline constexpr double DefaultHeadAimRangeMeters = 50.0;
inline constexpr double MaximumHeadAimRangeMeters = 1000.0;
inline constexpr double LlamaMarkerHeight = 75.0;
inline constexpr double LlamaMinimumSpawnOffset = 1.0;
inline constexpr double LlamaMaximumSpawnOffset = 1000.0;
inline constexpr std::size_t MaximumActorCount = 100000;

}
