#include "aim/AimBonePolicy.hpp"
#include "aim/AimFov.hpp"
#include "math/Finite.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>

int main() {
    using Winshipping::Aim::Target;
    const std::optional<Unreal::WeaponSnapshot> shotgun = Unreal::WeaponSnapshot{0x1000, 0x2000, "Pump Shotgun", Unreal::WeaponCategory::Shotgun};
    const std::optional<Unreal::WeaponSnapshot> rifle = Unreal::WeaponSnapshot{0x3000, 0x4000, "Assault Rifle", Unreal::WeaponCategory::Rifle};
    const std::optional<Unreal::WeaponSnapshot> missingShotgun = Unreal::WeaponSnapshot{0, 0x2000, "Pump Shotgun", Unreal::WeaponCategory::Shotgun};
    assert(!Winshipping::Aim::shotgunHeadOverride(false, shotgun));
    assert(Winshipping::Aim::shotgunHeadOverride(true, shotgun));
    assert(!Winshipping::Aim::shotgunHeadOverride(true, rifle));
    assert(!Winshipping::Aim::shotgunHeadOverride(true, std::nullopt));
    assert(!Winshipping::Aim::shotgunHeadOverride(true, missingShotgun));
    assert(Winshipping::Aim::requestedTarget(6000.0, 50.0, false) == Target::Torso);
    assert(Winshipping::Aim::requestedTarget(4000.0, 50.0, false) == Target::Head);
    assert(Winshipping::Aim::requestedTarget(5000.0, 50.0, false) == Target::Head);
    assert(Winshipping::Aim::requestedTarget(5000.1, 50.0, false) == Target::Torso);
    assert(Winshipping::Aim::requestedTarget(4000.0, 0.0, false) == Target::Torso);
    assert(Winshipping::Aim::requestedTarget(4000.0, -1.0, false) == Target::Torso);
    assert(Winshipping::Aim::requestedTarget(6000.0, 0.0, Winshipping::Aim::shotgunHeadOverride(true, shotgun)) == Target::Head);
    assert(Winshipping::Aim::requestedTarget(6000.0, 0.0, Winshipping::Aim::shotgunHeadOverride(true, rifle)) == Target::Torso);
    assert(Winshipping::Aim::requestedTarget(6000.0, -1.0, true) == Target::Head);
    assert(Winshipping::Aim::parseFovDegrees("1") == 1 && Winshipping::Aim::parseFovDegrees("360") == 360);
    assert(!Winshipping::Aim::parseFovDegrees("0") && !Winshipping::Aim::parseFovDegrees("361") && !Winshipping::Aim::parseFovDegrees("30.5"));
    assert(std::abs(Winshipping::Aim::angularDistanceDegrees(0.0, 0.0, 0.0, 30.0) - 30.0) < 1e-6);
    assert(std::abs(Winshipping::Aim::angularDistanceDegrees(0.0, 0.0, 90.0, 0.0) - 90.0) < 1e-6);
    assert(std::abs(Winshipping::Aim::angularDistanceDegrees(0.0, 0.0, 0.0, 180.0) - 180.0) < 1e-6);
    assert(Winshipping::Aim::withinFov(30.0, 60) && !Winshipping::Aim::withinFov(30.0, 59) && Winshipping::Aim::withinFov(180.0, 360));
    assert(Winshipping::Aim::projectedFovCircleRadius(60, 90.0, 1920, 1080) == 554);
    assert(Winshipping::Aim::projectedFovCircleRadius(180, 90.0, 1920, 1080) == Winshipping::Aim::projectedFovCircleRadius(360, 90.0, 1920, 1080));
    assert(!Winshipping::Aim::projectedFovCircleRadius(60, 0.0, 1920, 1080));
    volatile std::uint64_t nanBits = UINT64_C(0x7ff8000000000001);
    std::uint64_t nanRaw = nanBits;
    double nanValue;
    std::memcpy(&nanValue, &nanRaw, sizeof(nanValue));
    assert(!Winshipping::Aim::withinFov(nanValue, 60));
    assert(!Winshipping::Aim::projectedFovCircleRadius(60, nanValue, 1920, 1080));
    assert(Winshipping::Aim::angularDistanceDegrees(nanValue, 0.0, 0.0, 0.0) < 0.0);
    assert(!Winshipping::Aim::withinFov(-1.0, 60));
    std::cout << "aim bone policy tests passed\n";
}
