#pragma once

#include "Unreal.hpp"
#include "app/MenuSettings.hpp"

#include <vector>
#include <cstdint>
#include <unordered_set>

namespace Winshipping::Ps4::Game {

std::vector<Unreal::ItemMarker> filterRuntimeItems(const std::vector<Unreal::ItemMarker>& markers, const MenuSettings& settings, const std::unordered_set<std::uint64_t>& weaponActors = {});

}
