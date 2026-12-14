#pragma once

#include "platform/ps4/PlayerPreview.hpp"

#include <cstdint>
#include <vector>

namespace Winshipping::Ps4::Game {

std::vector<Unreal::PlayerBox> selectRuntimePlayerBoxes(const PlayerProbeResult& players, const PlayerPreviewResult& preview, std::uint64_t localPawn, bool ignoreTeams, bool includeBots);

}
