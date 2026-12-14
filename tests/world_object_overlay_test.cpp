#include "ui/WorldObjectOverlay.hpp"

#include <cassert>
#include <iostream>

namespace {

void checkMarker(const Unreal::WorldObjectMarker& marker) {
    Vancar::Ui::UiDrawList draw;
    Winshipping::Ui::drawWorldObjectMarkers(draw, {marker}, 1920, 1080);
    const auto& commands = draw.commands();
    assert(!commands.empty() && commands.front().type == Vancar::Ui::UiCommandType::RoundedRectangle);
    const auto& card = commands.front();
    assert(card.x >= 2 && card.y >= 2 && card.x + card.width <= 1918 && card.y + card.height <= 1078);
    unsigned labels = 0;
    for (const auto& command : commands) {
        if (command.type != Vancar::Ui::UiCommandType::Bitmap) continue;
        assert(command.bitmap);
        assert(command.x >= card.x + 40 && command.x + static_cast<int>(command.bitmap->width) <= card.x + card.width - 3);
        assert(command.y >= card.y + 4 && command.y + static_cast<int>(command.bitmap->height) <= card.y + card.height - 4);
        ++labels;
    }
    assert(labels == 2);
}

}

int main() {
    checkMarker({1, Unreal::WorldObjectKind::Vehicle, {}, 345.0, 100, 112});
    checkMarker({6, Unreal::WorldObjectKind::Vehicle, {}, 20.0, 960, 540, Winshipping::World::VehicleType::CabbageIgloo});
    checkMarker({2, Unreal::WorldObjectKind::Vehicle, {}, 999.0, 10, 10});
    checkMarker({3, Unreal::WorldObjectKind::Vehicle, {}, 1250000.0, 1910, 1060});
    checkMarker({4, Unreal::WorldObjectKind::VendingMachine, Unreal::ItemRarity::Unattainable, 75.0, 1910, 50});
    checkMarker({5, Unreal::WorldObjectKind::VendingMachine, {}, 75.0, 960, 540});
    std::cout << "world object overlay tests passed\n";
}
