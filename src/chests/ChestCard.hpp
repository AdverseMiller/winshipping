#pragma once

#include "ui/UiDrawList.hpp"

#include <cstdint>
#include <vector>

namespace Winshipping::Chests {

struct LootChestMarker {
    std::uint64_t actor{};
    int x{};
    int y{};
    bool rare{};
    double distanceMeters{};
};

void drawChestCards(Vancar::Ui::UiDrawList& draw, const std::vector<LootChestMarker>& markers);

}
