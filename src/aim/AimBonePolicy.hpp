#pragma once

#include "Unreal.hpp"

#include <optional>

namespace Winshipping::Aim {

enum class Target { Head, Torso };

bool shotgunHeadOverride(bool enabled, const std::optional<Unreal::WeaponSnapshot>& weapon);
Target requestedTarget(double targetDistanceCentimeters, double headRangeMeters, bool forceHead);

}
