#include "aim/AimBonePolicy.hpp"

namespace Winshipping::Aim {

bool shotgunHeadOverride(bool enabled, const std::optional<Unreal::WeaponSnapshot>& weapon) { return enabled && weapon && weapon->actor != 0 && weapon->category == Unreal::WeaponCategory::Shotgun; }

Target requestedTarget(double targetDistanceCentimeters, double headRangeMeters, bool forceHead) { return forceHead || (headRangeMeters > 0.0 && targetDistanceCentimeters <= headRangeMeters * 100.0) ? Target::Head : Target::Torso; }

}
