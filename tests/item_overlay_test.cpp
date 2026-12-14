#include "ui/ItemIconCatalog.hpp"
#include "ui/ItemOverlay.hpp"
#include "items/AmmoPickup.hpp"
#include "items/ItemRarityFilter.hpp"
#include "items/ItemKeywordWhitelist.hpp"
#include "items/ItemTracerProjection.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

int main() {
    Winshipping::Ui::ItemIconCatalog catalog;
    assert(catalog.catalogSize() >= 750);
    const auto shield = catalog.find("SMALL SHIELD POTION");
    const auto shotgun = catalog.find("Pump Shotgun");
    const auto tactical = catalog.find("Tactical Submachine Gun");
    const auto suppressed = catalog.find("Suppressed Submachine Gun");
    assert(shield && shotgun && tactical && suppressed && shield->width == 40 && shotgun->height == 40);
    assert(tactical->pixels != suppressed->pixels);
    assert(std::any_of(shield->pixels.begin(), shield->pixels.end(), [](std::uint32_t pixel) { return (pixel >> 30U) != 0; }));
    assert(!catalog.find("A missing item name"));
    assert(!Winshipping::Items::shouldDisplayPickup("Medium Bullets", false));
    assert(Winshipping::Items::shouldDisplayPickup("Medium Bullets", true));
    assert(Winshipping::Items::shouldDisplayPickup("Bottle Rockets", false));
    assert(Winshipping::Items::shouldDisplayPickup("Pump Shotgun", false));
    assert(Winshipping::Items::ammoPickupCatalogName("Ammo: Shells") == "Ammo: Shells");
    assert(catalog.find(Winshipping::Items::ammoPickupCatalogName("Medium Bullets")));
    std::optional<Unreal::ItemRarity> minimum;
    assert(Winshipping::Items::parseMinimumRarity("rare", minimum) && minimum == Unreal::ItemRarity::Rare);
    assert(Winshipping::Items::minimumRarityName(minimum) == "rare");
    assert(Winshipping::Items::meetsMinimumRarity(Unreal::ItemRarity::Epic, minimum));
    assert(!Winshipping::Items::meetsMinimumRarity(Unreal::ItemRarity::Uncommon, minimum));
    assert(!Winshipping::Items::meetsMinimumRarity(std::nullopt, minimum));
    assert(Winshipping::Items::parseMinimumRarity("all", minimum) && !minimum);
    assert(Winshipping::Items::meetsMinimumRarity(std::nullopt, minimum));
    minimum = Unreal::ItemRarity::Uncommon;
    assert(Winshipping::Items::meetsLootRarityFilter(Unreal::ItemRarity::Uncommon, minimum, false, true));
    assert(!Winshipping::Items::meetsLootRarityFilter(Unreal::ItemRarity::Uncommon, minimum, true, true));
    assert(Winshipping::Items::meetsLootRarityFilter(Unreal::ItemRarity::Uncommon, minimum, true, false));
    assert(Winshipping::Items::meetsLootRarityFilter(Unreal::ItemRarity::Rare, minimum, true, true));
    assert(!Winshipping::Items::meetsLootRarityFilter(Unreal::ItemRarity::Common, minimum, true, true));
    assert(!Winshipping::Items::meetsLootRarityFilter(std::nullopt, minimum, true, true));
    minimum.reset();
    assert(Winshipping::Items::meetsLootRarityFilter(Unreal::ItemRarity::Uncommon, minimum, true, true));
    assert(Winshipping::Items::nextMinimumRarity(Unreal::ItemRarity::Unattainable) == std::nullopt);
    assert(Winshipping::Items::previousMinimumRarity(std::nullopt) == Unreal::ItemRarity::Unattainable);
    assert(Winshipping::Items::previousMinimumRarity(Unreal::ItemRarity::Common) == std::nullopt);
    assert(!Winshipping::Items::parseMinimumRarity("invalid", minimum));
    Winshipping::Items::ItemKeywords keywords;
    assert(Winshipping::Items::addItemKeyword(keywords, "  Super  "));
    assert(!Winshipping::Items::addItemKeyword(keywords, "SUPER") && keywords.size() == 1 && keywords.front() == "super");
    assert(Winshipping::Items::itemMatchesKeyword(keywords, "Super Shield Potion"));
    assert(Winshipping::Items::itemMatchesKeyword(keywords, "SUPERSONIC RIFLE"));
    assert(!Winshipping::Items::itemMatchesKeyword(keywords, "Shield Potion"));
    assert(Winshipping::Items::itemVisibleAtDistance(600.0, 75.0, true));
    assert(Winshipping::Items::itemVisibleAtDistance(1200.0, 0.0, true));
    assert(!Winshipping::Items::itemVisibleAtDistance(600.0, 75.0, false));
    assert(Winshipping::Items::itemVisibleAtDistance(75.0, 75.0, false));
    assert(Winshipping::Items::decodeItemKeyword(Winshipping::Items::encodeItemKeyword("Super")) == "super");
    assert(!Winshipping::Items::decodeItemKeyword("00"));
    assert(Winshipping::Items::removeItemKeyword(keywords, "SUPER") && keywords.empty());

    Vancar::Ui::UiDrawList draw;
    const std::vector<Unreal::ItemMarker> markers{{"Small Shield Potion", Unreal::ItemRarity::Uncommon, 12.0, 70, 90, 1}, {"Pump Shotgun", Unreal::ItemRarity::Epic, 25.0, 160, 90, 2}, {"Pump Shotgun", Unreal::ItemRarity::Epic, 35.0, 72, 92, 3}};
    Winshipping::Ui::drawItemMarkers(draw, catalog, markers, 240, 120);
    assert(std::count_if(draw.commands().begin(), draw.commands().end(), [](const auto& command) { return command.type == Vancar::Ui::UiCommandType::Bitmap; }) == 3);
    assert(std::none_of(draw.commands().begin(), draw.commands().end(), [](const auto& command) { return command.type == Vancar::Ui::UiCommandType::Line; }));
    auto keywordMarkers = markers;
    keywordMarkers[1].keywordMatched = true;
    Vancar::Ui::UiDrawList tracers;
    Winshipping::Ui::drawItemMarkers(tracers, catalog, keywordMarkers, 240, 120, true);
    assert(std::count_if(tracers.commands().begin(), tracers.commands().end(), [](const auto& command) { return command.type == Vancar::Ui::UiCommandType::Line; }) == 1);
    const auto tracer = std::find_if(tracers.commands().begin(), tracers.commands().end(), [](const auto& command) { return command.type == Vancar::Ui::UiCommandType::Line; });
    assert(tracer->x == 120 && tracer->y == 60 && tracer->x2 == 160 && tracer->y2 == 63);
    assert(Winshipping::Items::itemTracerEdge(10.0, 0.0, 240, 120) == std::make_pair(222, 60));
    assert(Winshipping::Items::itemTracerEdge(-10.0, 0.0, 240, 120) == std::make_pair(18, 60));
    assert(Winshipping::Items::itemTracerEdge(0.0, 10.0, 240, 120) == std::make_pair(120, 18));
    assert(Winshipping::Items::itemTracerEdge(0.0, 0.0, 240, 120) == std::make_pair(120, 102));
    Unreal::ItemMarker offscreen{"Super Shield Potion", Unreal::ItemRarity::Rare, 900.0, 222, 60, 9, true, true};
    Vancar::Ui::UiDrawList offscreenFrame;
    Winshipping::Ui::drawItemMarkers(offscreenFrame, catalog, {offscreen}, 240, 120, true);
    assert(std::count_if(offscreenFrame.commands().begin(), offscreenFrame.commands().end(), [](const auto& command) { return command.type == Vancar::Ui::UiCommandType::Line; }) == 1);
    assert(std::none_of(offscreenFrame.commands().begin(), offscreenFrame.commands().end(), [](const auto& command) { return command.type == Vancar::Ui::UiCommandType::Bitmap; }));
    std::vector<std::pair<int, int>> iconPositions;
    for (const auto& command : draw.commands()) if (command.type == Vancar::Ui::UiCommandType::Bitmap) iconPositions.emplace_back(command.x, command.y);
    assert((iconPositions == std::vector<std::pair<int, int>>{{50, 44}, {140, 44}, {52, 46}}));
    std::vector<std::uint32_t> pixels(240 * 120);
    const auto store = [](void* context, int x, int y, std::uint32_t color) { static_cast<std::vector<std::uint32_t>*>(context)->at(static_cast<std::size_t>(y) * 240 + x) = color; };
    Vancar::Ui::rasterizeUi(draw, 240, 120, &pixels, store);
    assert(pixels[46 * 240 + 47] != 0 && pixels[46 * 240 + 137] != 0);
    auto shiftedMarkers = markers;
    for (auto& marker : shiftedMarkers) { ++marker.x; ++marker.y; }
    Vancar::Ui::UiDrawList shifted;
    Winshipping::Ui::drawItemMarkers(shifted, catalog, shiftedMarkers, 240, 120);
    std::size_t shiftedIndex = 0;
    for (const auto& command : shifted.commands()) {
        if (command.type != Vancar::Ui::UiCommandType::Bitmap) continue;
        assert(shiftedIndex < iconPositions.size() && command.x == iconPositions[shiftedIndex].first + 1 && command.y == iconPositions[shiftedIndex].second + 1);
        ++shiftedIndex;
    }
    assert(shiftedIndex == iconPositions.size());
    std::vector<Unreal::ItemMarker> denseMarkers(32, Unreal::ItemMarker{"Pump Shotgun", Unreal::ItemRarity::Epic, 15.0, 70, 90});
    Vancar::Ui::UiDrawList dense;
    Winshipping::Ui::drawItemMarkers(dense, catalog, denseMarkers, 240, 120);
    assert(static_cast<std::size_t>(std::count_if(dense.commands().begin(), dense.commands().end(), [](const auto& command) { return command.type == Vancar::Ui::UiCommandType::Bitmap; })) == denseMarkers.size());
    assert(std::none_of(dense.commands().begin(), dense.commands().end(), [](const auto& command) { return command.type == Vancar::Ui::UiCommandType::Line; }));
    assert(std::none_of(draw.commands().begin(), draw.commands().end(), [](const auto& command) { return command.type == Vancar::Ui::UiCommandType::Text; }));
    Vancar::Ui::UiDrawList fallback;
    Winshipping::Ui::drawItemMarkers(fallback, catalog, {{"Uncatalogued Widget", Unreal::ItemRarity::Rare, 10.0, 70, 90}});
    assert(std::any_of(fallback.commands().begin(), fallback.commands().end(), [](const auto& command) { return command.type == Vancar::Ui::UiCommandType::Text && std::string_view(command.text.data(), command.textLength) == "UW"; }));
    Vancar::Ui::UiDrawList ammo;
    Winshipping::Ui::drawItemMarkers(ammo, catalog, {{"Medium Bullets", Unreal::ItemRarity::Common, 10.0, 70, 90}});
    assert(std::any_of(ammo.commands().begin(), ammo.commands().end(), [](const auto& command) { return command.type == Vancar::Ui::UiCommandType::Bitmap; }));
    std::cout << "item overlay tests passed\n";
}
