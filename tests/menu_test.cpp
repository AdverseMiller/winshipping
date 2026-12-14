#include "app/MenuSettings.hpp"
#include "app/RefreshRate.hpp"
#include "input/AimKey.hpp"
#include "items/ItemBlacklist.hpp"
#include "overlay/PlayerColor.hpp"
#include "ui/ColorPicker.hpp"
#include "ui/ControlMenu.hpp"
#include "ui/BitmapFont.hpp"
#include "ui/LlamaMarkerData.hpp"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>
#include <unistd.h>

namespace {

void setKey(Winshipping::Ui::MenuInputState& input, unsigned key, bool down) { input.down[key] = down ? 1 : 0; }

void testDefaultsAndMenu() {
    using Winshipping::Ui::hsvToRgb;
    using Winshipping::Ui::rgbToHsv;
    assert((hsvToRgb({0.0, 1.0, 1.0}) == RgbColor{255, 0, 0}));
    assert((hsvToRgb({120.0, 1.0, 1.0}) == RgbColor{0, 255, 0}));
    assert((hsvToRgb(rgbToHsv({59, 226, 229})) == RgbColor{59, 226, 229}));
    MenuSettings effective;
    MenuSettings persistent = effective;
    assert(effective.smoothing == 34.0);
    assert(effective.overlayRefreshRateHz == 360);
    assert(Winshipping::App::overlayRefreshInterval(effective.overlayRefreshRateHz) == std::chrono::microseconds{2778});
    assert(Winshipping::App::parseOverlayRefreshRateHz("240") == 240 && Winshipping::App::parseOverlayRefreshRateHz("1000") == 1000);
    assert(!Winshipping::App::parseOverlayRefreshRateHz("0") && !Winshipping::App::parseOverlayRefreshRateHz("1001") && !Winshipping::App::parseOverlayRefreshRateHz("60.5"));
    assert(effective.headAimRangeMeters == 50.0);
    assert(effective.aimKey == 0x02);
    assert(effective.aimFovDegrees == 60 && !effective.aimFovCircle);
    assert(effective.ignoreIsABot && effective.boxes && effective.menuEnabled && !effective.skeletons && !effective.llamaMarkers && !effective.chestIndicators && !effective.chestRareOnly && effective.chestMaxDistanceMeters == 100.0 && !effective.debugPossibleChestSites);
    assert(std::all_of(effective.vehicleTypesEnabled.begin(), effective.vehicleTypesEnabled.end(), [](bool enabled) { return enabled; }));
    assert(effective.weaponSmoothing[static_cast<std::size_t>(Unreal::WeaponCategory::Sniper)] == 1.0);
    assert(effective.weaponSmoothing[static_cast<std::size_t>(Unreal::WeaponCategory::Shotgun)] == 9.0);
    assert(!effective.shotgunHeadAim);
    assert(!effective.ignoreDowned && (effective.downedColor == RgbColor{255, 165, 0}));
    assert((Winshipping::Overlay::playerColor(true, true, effective.visibleColor, effective.occludedColor, effective.downedColor) == effective.downedColor));
    assert((Winshipping::Overlay::playerColor(true, false, effective.visibleColor, effective.occludedColor, effective.downedColor) == effective.downedColor));
    assert((Winshipping::Overlay::playerColor(false, true, effective.visibleColor, effective.occludedColor, effective.downedColor) == effective.visibleColor));
    assert((Winshipping::Overlay::playerColor(false, false, effective.visibleColor, effective.occludedColor, effective.downedColor) == effective.occludedColor));
    assert(Winshipping::Input::parseAimKey("0x04") == 0x04);
    assert(!Winshipping::Input::parseAimKey("0x1B") && !Winshipping::Input::parseAimKey("0xA1") && !Winshipping::Input::parseAimKey("256"));

    Winshipping::Ui::ControlMenu menu;
    Winshipping::Ui::MenuInputState input;
    const OverlayViewport viewport{1280, 720};
    auto now = std::chrono::steady_clock::now();
    unsigned saves{};
    const auto update = [&]() {
        const bool changed = menu.update(input, viewport, now, effective, persistent, [&]() { ++saves; });
        now += std::chrono::milliseconds(20);
        return changed;
    };

    setKey(input, 0xA1, true);
    assert(update() && menu.visible() && !menu.frame().empty());
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(viewport.width) * viewport.height);
    const auto store = [](void* context, int x, int y, std::uint32_t color) { static_cast<std::vector<std::uint32_t>*>(context)->at(static_cast<std::size_t>(y) * 1280 + x) = color; };
    Vancar::Ui::rasterizeUi(menu.frame(), viewport.width, viewport.height, &pixels, store);
    assert(pixels[90 * 1280 + 320] != 0);
    Vancar::Ui::UiDrawList textFrame;
    textFrame.addText(0, 0, 18, 20, "A", 0xFFFFFFFFU, 0, 0xC0000000U);
    std::vector<std::uint32_t> textPixels(18 * 20);
    const auto storeText = [](void* context, int x, int y, std::uint32_t color) { static_cast<std::vector<std::uint32_t>*>(context)->at(static_cast<std::size_t>(y) * 18 + x) = color; };
    Vancar::Ui::rasterizeUi(textFrame, 18, 20, &textPixels, storeText);
    bool foundSmoothEdge = false;
    for (unsigned y = 0; y < Vancar::Ui::BitmapGlyphHeight; ++y) {
        for (unsigned x = 0; x < Vancar::Ui::BitmapGlyphWidth; ++x) {
            const auto coverage = Vancar::Ui::bitmapGlyphAlpha('A', y, x);
            if (coverage < 16 || coverage > 239) continue;
            const std::uint32_t rendered = textPixels[static_cast<std::size_t>(y) * 18 + x];
            assert((rendered >> 30U) == 3U);
            assert(((rendered >> 20U) & 1023U) == (1023U * coverage + 127U) / 255U);
            foundSmoothEdge = true;
        }
    }
    assert(foundSmoothEdge);
    Vancar::Ui::UiDrawList combined;
    combined.addLine(1, 2, 3, 4, 2, 0xffffffffU);
    const auto originalRevision = combined.revision();
    combined.appendFrom(menu.frame());
    assert(combined.revision() > originalRevision && combined.commands().size() == menu.frame().commands().size() + 1);
    assert(combined.commands().front().type == Vancar::Ui::UiCommandType::Line);
    Vancar::Ui::UiDrawList markerFrame;
    assert(Vancar::Ui::LlamaMarkerData::Width == 36 && Vancar::Ui::LlamaMarkerData::Height == 42);
    markerFrame.addLlamaMarker(48, 80);
    std::vector<std::uint32_t> markerPixels(96 * 96);
    const auto storeMarker = [](void* context, int x, int y, std::uint32_t color) { static_cast<std::vector<std::uint32_t>*>(context)->at(static_cast<std::size_t>(y) * 96 + x) = color; };
    Vancar::Ui::rasterizeUi(markerFrame, 96, 96, &markerPixels, storeMarker);
    assert(std::count_if(markerPixels.begin(), markerPixels.end(), [](std::uint32_t color) { return (color >> 30U) != 0; }) > 200);
    Vancar::Ui::UiDrawList circleFrame;
    circleFrame.addCircle(48, 48, 20, 2, 0xFFFFFFFFU);
    std::fill(markerPixels.begin(), markerPixels.end(), 0);
    Vancar::Ui::rasterizeUi(circleFrame, 96, 96, &markerPixels, storeMarker);
    assert(markerPixels[28 * 96 + 48] == 0xFFFFFFFFU && markerPixels[48 * 96 + 48] == 0 && markerPixels[48 * 96 + 68] == 0xFFFFFFFFU);
    setKey(input, 0xA1, false);
    update();
    const auto press = [&](unsigned key) {
        setKey(input, key, true);
        const bool changed = update();
        setKey(input, key, false);
        update();
        return changed;
    };
    const auto displays = [&](std::string_view title) {
        return std::any_of(menu.frame().commands().begin(), menu.frame().commands().end(), [&](const auto& command) { return command.type == Vancar::Ui::UiCommandType::Text && std::string_view(command.text.data(), command.textLength) == title; });
    };
    const auto textCommand = [&](std::string_view title) { return std::find_if(menu.frame().commands().begin(), menu.frame().commands().end(), [&](const auto& command) { return command.type == Vancar::Ui::UiCommandType::Text && std::string_view(command.text.data(), command.textLength) == title; }); };
    {
        Winshipping::Ui::ControlMenu tallMenu;
        Winshipping::Ui::MenuInputState tallInput;
        setKey(tallInput, 0xA1, true);
        assert(tallMenu.update(tallInput, OverlayViewport{1920, 1080}, now, effective, persistent, {}));
        const auto title = std::find_if(tallMenu.frame().commands().begin(), tallMenu.frame().commands().end(), [](const auto& command) { return command.type == Vancar::Ui::UiCommandType::Text && std::string_view(command.text.data(), command.textLength) == "Aim assist"; });
        assert(title != tallMenu.frame().commands().end() && title->y == 163);
    }
    assert(!press(0x27) && !press(0x0D) && effective.aimEnabled && saves == 0);
    assert(press(0x09));
    assert(press(0x25) && !effective.aimEnabled && !persistent.aimEnabled && saves == 1);
    assert(!displays("Aim output") && !displays("Smoothing") && !displays("Head aim range"));
    assert(press(0x27) && effective.aimEnabled && persistent.aimEnabled && saves == 2);
    assert(displays("Aim output") && displays("Smoothing") && !displays("Mouse deg/count") && !displays("Vehicle smoothing"));
    assert(press(0x0D) && !effective.aimEnabled);
    assert(press(0x20) && effective.aimEnabled);
    assert(press(0x28));
    assert(displays("Aim key") && displays("Right Mouse"));
    assert(press(0x0D) && displays("Press an aim key or mouse button") && displays("Esc cancels  /  Right Shift reserved"));
    assert(press(0x1B) && !displays("Press an aim key or mouse button") && effective.aimKey == 0x02 && persistent.aimKey == 0x02);
    assert(press(0x0D) && displays("Press an aim key or mouse button"));
    assert(!press(0xA1) && menu.visible() && displays("Press an aim key or mouse button"));
    assert(press(0x46) && effective.aimKey == 0x46 && persistent.aimKey == 0x46 && displays("F"));
    assert(press(0x28));
    assert(displays("Aim FOV") && displays("60 deg"));
    assert(press(0x27) && effective.aimFovDegrees == 61 && persistent.aimFovDegrees == 61);
    assert(press(0x25) && effective.aimFovDegrees == 60);
    assert(press(0x28));
    assert(press(0x27) && effective.aimFovCircle && persistent.aimFovCircle);
    assert(press(0x25) && !effective.aimFovCircle);
    assert(press(0x20) && effective.aimFovCircle);
    assert(press(0x28));
    assert(press(0x27) && effective.aimOutputMode == AimOutputMode::Mouse && persistent.aimOutputMode == AimOutputMode::Mouse);
    assert(displays("Mouse deg/count"));
    assert(textCommand("Mouse deg/count")->x > textCommand("Aim output")->x);
    assert(press(0x25) && effective.aimOutputMode == AimOutputMode::Memory && !displays("Mouse deg/count"));
    assert(press(0x20) && effective.aimOutputMode == AimOutputMode::Mouse && displays("Mouse deg/count"));
    assert(press(0x28));
    assert(press(0x27) && effective.smoothing == 34.5);
    assert(press(0x25) && effective.smoothing == 34.0);
    assert(press(0x20) && effective.smoothing > 34.0);
    setKey(input, 0xA0, true);
    assert(press(0x20) && effective.smoothing == 34.0);
    setKey(input, 0xA0, false);
    update();
    assert(press(0x28));
    assert(press(0x27) && effective.mouseDegreesPerCount == 0.055);
    assert(press(0x25) && effective.mouseDegreesPerCount == 0.05);
    assert(press(0x28));
    assert(press(0x27) && effective.vehicleSmoothing.has_value() && displays("Vehicle smoothing"));
    assert(textCommand("Vehicle smoothing")->x > textCommand("Vehicle override")->x);
    assert(press(0x28));
    assert(press(0x27) && effective.vehicleSmoothing > 34.0);
    assert(press(0x25) && effective.vehicleSmoothing == 34.0);
    assert(press(0x26));
    assert(press(0x25) && !effective.vehicleSmoothing.has_value() && !displays("Vehicle smoothing"));
    assert(press(0x09) && effective.smoothing == 34.0);
    assert(press(0x28) && displays("Weapon tuning"));
    assert(displays("Sniper smoothing"));
    assert(textCommand("Sniper smoothing")->x > textCommand("Aim assist")->x);
    assert(press(0x09));
    assert(press(0x25) && !effective.aimEnabled && !displays("Sniper smoothing"));
    assert(press(0x27) && effective.aimEnabled && displays("Sniper smoothing"));
    assert(press(0x28));
    assert(press(0x27) && effective.weaponSmoothing[0] == 34.5);
    assert(press(0x0D) && !effective.weaponSmoothing[0]);
    assert(press(0x28));
    assert(press(0x28));
    assert(press(0x28) && displays("Shotgun head aim"));
    assert(press(0x27) && effective.shotgunHeadAim && persistent.shotgunHeadAim);
    assert(press(0x25) && !effective.shotgunHeadAim);
    assert(press(0x20) && effective.shotgunHeadAim);
    assert(press(0x09));
    assert(press(0x28) && displays("Player visuals"));
    assert(press(0x09));
    assert(press(0x25) && !effective.boxes);
    assert(press(0x27) && effective.boxes);
    assert(press(0x09));
    assert(press(0x26) && displays("Weapon tuning"));
    assert(press(0x26) && displays("Aim assist"));
    assert(press(0x09));
    assert(press(0x24));

    input.pointerAvailable = true;
    const auto click = [&](int x, int y) {
        input.pointerX = x;
        input.pointerY = y;
        setKey(input, 0x01, true);
        const bool changed = update();
        setKey(input, 0x01, false);
        update();
        return changed;
    };
    const auto clickControl = [&](std::string_view title, int x) { const auto command = textCommand(title); assert(command != menu.frame().commands().end()); return click(x, command->y + 14); };
    assert(click(330, 235));
    assert(clickControl("Player boxes", 942) && !effective.boxes && !persistent.boxes);
    assert(clickControl("Player boxes", 942) && effective.boxes && persistent.boxes);
    assert(clickControl("Player skeletons", 942) && effective.skeletons && persistent.skeletons);
    assert(clickControl("Llama indicators", 942) && effective.llamaMarkers && persistent.llamaMarkers);
    assert(!displays("Include ammo") && !displays("Minimum rarity") && !displays("Hide weapons at this rarity") && !displays("Loot max distance"));
    assert(clickControl("Ground loot", 942) && effective.itemOverlayEnabled && persistent.itemOverlayEnabled);
    assert(displays("Include ammo") && displays("Minimum rarity") && !displays("Hide weapons at this rarity") && displays("Loot max distance") && !effective.itemIncludeAmmo && !effective.itemMinimumRarity && !effective.itemExcludeSelectedRarityWeapons);
    assert(textCommand("Include ammo")->x > textCommand("Ground loot")->x && textCommand("Minimum rarity")->x > textCommand("Ground loot")->x && textCommand("Loot max distance")->x > textCommand("Ground loot")->x);
    assert(clickControl("Include ammo", 942) && effective.itemIncludeAmmo && persistent.itemIncludeAmmo);
    assert(clickControl("Minimum rarity", 930) && effective.itemMinimumRarity == Unreal::ItemRarity::Common);
    assert(clickControl("Minimum rarity", 930) && effective.itemMinimumRarity == Unreal::ItemRarity::Uncommon);
    assert(clickControl("Minimum rarity", 930) && effective.itemMinimumRarity == Unreal::ItemRarity::Rare && persistent.itemMinimumRarity == Unreal::ItemRarity::Rare && displays("RARE"));
    assert(press(0x25) && effective.itemMinimumRarity == Unreal::ItemRarity::Uncommon);
    assert(press(0x27) && effective.itemMinimumRarity == Unreal::ItemRarity::Rare);
    assert(press(0x25) && effective.itemMinimumRarity == Unreal::ItemRarity::Uncommon);
    assert(press(0x25) && effective.itemMinimumRarity == Unreal::ItemRarity::Common);
    assert(press(0x25) && !effective.itemMinimumRarity && !displays("Hide weapons at this rarity"));
    assert(press(0x27) && effective.itemMinimumRarity == Unreal::ItemRarity::Common);
    assert(press(0x27) && effective.itemMinimumRarity == Unreal::ItemRarity::Uncommon);
    assert(press(0x27) && effective.itemMinimumRarity == Unreal::ItemRarity::Rare);
    assert(press(0x20) && effective.itemMinimumRarity == Unreal::ItemRarity::Epic);
    assert(press(0x25) && effective.itemMinimumRarity == Unreal::ItemRarity::Rare);
    assert(press(0x09) && press(0x09));
    assert(press(0x25) && effective.itemMinimumRarity == Unreal::ItemRarity::Uncommon);
    assert(press(0x27) && effective.itemMinimumRarity == Unreal::ItemRarity::Rare);
    assert(displays("Hide weapons at this rarity"));
    assert(textCommand("Hide weapons at this rarity")->x > textCommand("Minimum rarity")->x);
    assert(clickControl("Hide weapons at this rarity", 942) && effective.itemExcludeSelectedRarityWeapons && persistent.itemExcludeSelectedRarityWeapons);
    const auto distanceLabel = textCommand("Loot max distance");
    const auto distanceValue = textCommand("75.0 m");
    assert(distanceLabel != menu.frame().commands().end() && distanceValue != menu.frame().commands().end());
    assert(distanceLabel->y == distanceValue->y && distanceLabel->height == distanceValue->height);
    assert(clickControl("Loot max distance", 930) && effective.itemMaxDistanceMeters > 75.0 && effective.itemMaxDistanceMeters == persistent.itemMaxDistanceMeters);
    assert(Winshipping::Items::addBlacklistItem(effective.itemBlacklist, "Tactical Submachine Gun"));
    assert(Winshipping::Items::addBlacklistItem(persistent.itemBlacklist, "Tactical Submachine Gun"));
    assert(click(330, 287) && displays("Vehicle indicators") && displays("Cars") && displays("Motorcycles") && displays("Ballers") && displays("Hoverboards") && displays("Planes & spacecraft"));
    assert(clickControl("Cars", 942) && !effective.vehicleTypesEnabled[static_cast<std::size_t>(Winshipping::World::VehicleType::Dagwood)] && !effective.vehicleTypesEnabled[static_cast<std::size_t>(Winshipping::World::VehicleType::SimpleCar)] && !effective.vehicleTypesEnabled[static_cast<std::size_t>(Winshipping::World::VehicleType::RacingCar)] && !persistent.vehicleTypesEnabled[static_cast<std::size_t>(Winshipping::World::VehicleType::Dagwood)]);
    assert(clickControl("Motorboats", 942) && !effective.vehicleTypesEnabled[static_cast<std::size_t>(Winshipping::World::VehicleType::Motorboat)]);
    assert(clickControl("Ballers", 942) && !effective.vehicleTypesEnabled[static_cast<std::size_t>(Winshipping::World::VehicleType::Baller)] && !effective.vehicleTypesEnabled[static_cast<std::size_t>(Winshipping::World::VehicleType::Octopus)]);
    assert(clickControl("Other vehicles", 942) && !effective.vehicleTypesEnabled[static_cast<std::size_t>(Winshipping::World::VehicleType::Other)]);
    assert(click(330, 337) && displays("Tactical Submachine Gun") && displays("REMOVE"));
    assert(clickControl("Tactical Submachine Gun", 942) && effective.itemBlacklist.empty() && persistent.itemBlacklist.empty());
    assert(displays("No items blacklisted"));
    for (int index = 0; index < 12; ++index) {
        const std::string name = std::string("Item ") + (index < 10 ? "0" : "") + std::to_string(index);
        assert(Winshipping::Items::addBlacklistItem(effective.itemBlacklist, name));
        assert(Winshipping::Items::addBlacklistItem(persistent.itemBlacklist, name));
    }
    now += std::chrono::milliseconds(200);
    update();
    assert(displays("Item 00") && !displays("Item 10"));
    assert(clickControl("Page", 942) && displays("Item 10") && !displays("Item 00"));
    assert(press(0x25) && displays("Item 00"));
    assert(press(0x27) && displays("Item 10"));
    assert(press(0x28) && press(0x0D) && !displays("Item 10") && displays("Item 11"));
    assert(click(330, 235) && displays("Ground loot"));
    assert(!displays("Chest max distance"));
    assert(clickControl("Chest indicators", 942) && effective.chestIndicators && persistent.chestIndicators && displays("Chest max distance"));
    assert(displays("Rare chests only"));
    assert(textCommand("Chest max distance")->x > textCommand("Chest indicators")->x);
    assert(clickControl("Chest max distance", 930) && effective.chestMaxDistanceMeters > 100.0 && effective.chestMaxDistanceMeters == persistent.chestMaxDistanceMeters);
    assert(clickControl("Rare chests only", 942) && effective.chestRareOnly && persistent.chestRareOnly);
    assert(clickControl("Vending machines", 942) && effective.vendingMachines && persistent.vendingMachines);
    assert(displays("Vending max distance") && displays("Closest vehicle"));
    assert(press(0x28));
    assert(press(0x27) && effective.vendingMinimumRarity == Unreal::ItemRarity::Common);
    assert(press(0x28));
    assert(press(0x27) && effective.vendingMaxDistanceMeters > 150.0);
    assert(press(0x28));
    assert(press(0x27) && effective.closestVehicle && persistent.closestVehicle);
    assert(clickControl("Visible color", 930) && menu.frame().commands().size() > 800);
    assert((click(540, 398) && effective.visibleColor != RgbColor{0, 255, 0} && persistent.visibleColor == effective.visibleColor));
    assert((click(710, 404) && effective.visibleColor == RgbColor{59, 226, 229}));
    assert(displays("VISIBLE COLOR  /  PICK A SHADE"));
    assert((press(0x27) && displays("VISIBLE COLOR  /  PICK A SHADE") && effective.visibleColor == RgbColor{0, 255, 0}));
    assert((press(0x25) && displays("VISIBLE COLOR  /  PICK A SHADE") && effective.visibleColor == RgbColor{59, 226, 229}));
    assert(press(0x09) && !displays("VISIBLE COLOR  /  PICK A SHADE"));
    assert(clickControl("Visible color", 930) && displays("VISIBLE COLOR  /  PICK A SHADE"));
    assert(press(0x1B) && !displays("VISIBLE COLOR  /  PICK A SHADE"));
    assert(press(0x1B));
    assert(clickControl("Downed color", 930) && displays("DOWNED COLOR  /  PICK A SHADE"));
    assert((click(710, 404) && effective.downedColor == RgbColor{59, 226, 229} && persistent.downedColor == effective.downedColor));
    assert(press(0x1B) && !displays("DOWNED COLOR  /  PICK A SHADE"));
    assert(clickControl("Ground loot", 942) && !effective.itemOverlayEnabled && !displays("Include ammo") && !displays("Hide weapons at this rarity") && !displays("Loot max distance") && effective.itemIncludeAmmo && effective.itemMinimumRarity == Unreal::ItemRarity::Rare);
    assert(clickControl("Ground loot", 942) && effective.itemOverlayEnabled && displays("Include ammo") && displays("Minimum rarity") && displays("Hide weapons at this rarity") && effective.itemIncludeAmmo && effective.itemMinimumRarity == Unreal::ItemRarity::Rare && effective.itemExcludeSelectedRarityWeapons);
    assert(click(330, 132));
    assert(clickControl("Head aim range", 930) && effective.headAimRangeMeters > 50.0 && effective.headAimRangeMeters == persistent.headAimRangeMeters);
    assert(clickControl("Ignore downed", 942) && effective.ignoreDowned && persistent.ignoreDowned);
    assert(clickControl("Aim FOV", 930) && effective.aimFovDegrees > 60 && effective.aimFovDegrees == persistent.aimFovDegrees);
    assert(clickControl("Aim key", 930) && displays("Press an aim key or mouse button"));
    assert(press(0x04) && effective.aimKey == 0x04 && persistent.aimKey == 0x04 && displays("Middle Mouse"));
    assert(click(330, 387) && displays("Possible chest sites (debug)"));
    assert(clickControl("Possible chest sites (debug)", 942) && effective.debugPossibleChestSites && persistent.debugPossibleChestSites);
    assert(clickControl("Overlay refresh rate", 942) && displays("Overlay refresh rate (Hz)") && displays("360|"));
    assert(press(0x32) && displays("2|"));
    assert(press(0x34) && displays("24|"));
    assert(press(0x30) && displays("240|") && effective.overlayRefreshRateHz == 360);
    assert(press(0x0D) && effective.overlayRefreshRateHz == 240 && persistent.overlayRefreshRateHz == 240 && displays("240 Hz"));
    assert(clickControl("Overlay refresh rate", 942) && displays("240|"));
    assert(press(0x60) && displays("0|"));
    assert(press(0x0D) && displays("Enter a value from 1 to 1000 Hz") && effective.overlayRefreshRateHz == 240);
    assert(press(0x1B) && !displays("Overlay refresh rate (Hz)") && effective.overlayRefreshRateHz == 240);
    assert(click(330, 439) && displays("Loot keywords") && displays("Keyword tracer lines") && displays("Add keyword"));
    assert(clickControl("Keyword tracer lines", 942) && effective.itemKeywordTracers && persistent.itemKeywordTracers);
    assert(clickControl("Add keyword", 942) && displays("Ground item keyword"));
    assert(press('S') && press('U') && press('P') && press('E') && press('R'));
    assert(press(0x0D) && effective.itemKeywords.size() == 1 && effective.itemKeywords.front() == "super" && persistent.itemKeywords == effective.itemKeywords);
    assert(displays("super") && !displays("No keywords added"));
    assert(clickControl("super", 942) && effective.itemKeywords.empty() && persistent.itemKeywords.empty());
    assert(clickControl("Add keyword", 942) && press('S') && press('U') && press('P') && press('E') && press('R') && press(0x0D));
    std::fill(pixels.begin(), pixels.end(), 0);
    Vancar::Ui::rasterizeUi(menu.frame(), viewport.width, viewport.height, &pixels, store);
    const std::uint32_t waitingBadge = pixels[577 * 1280 + 285];
    menu.setGameAttached(true);
    update();
    std::fill(pixels.begin(), pixels.end(), 0);
    Vancar::Ui::rasterizeUi(menu.frame(), viewport.width, viewport.height, &pixels, store);
    assert(pixels[577 * 1280 + 285] != waitingBadge);
    setKey(input, 0xA1, true);
    assert(update() && !menu.visible() && menu.frame().empty());

    const std::filesystem::path path = std::filesystem::path("/tmp") / ("winshipping-menu-test-" + std::to_string(getpid()) + ".ini");
    std::string error;
    persistent.itemHideOwnedOrBetter = true;
    assert(saveMenuSettingsAtomic(path, persistent, error));
    MenuSettings loaded;
    std::vector<std::string> warnings;
    assert(loadMenuSettings(path, loaded, warnings, error) && warnings.empty());
    assert(loaded.aimEnabled && loaded.boxes && loaded.skeletons && loaded.llamaMarkers && loaded.itemOverlayEnabled && loaded.itemIncludeAmmo);
    assert(loaded.aimKey == 0x04);
    assert(loaded.overlayRefreshRateHz == 240);
    assert(loaded.aimFovDegrees == effective.aimFovDegrees && loaded.aimFovCircle);
    assert(loaded.itemMaxDistanceMeters == persistent.itemMaxDistanceMeters);
    assert(loaded.itemMinimumRarity == Unreal::ItemRarity::Rare);
    assert(loaded.itemExcludeSelectedRarityWeapons);
    assert(loaded.itemHideOwnedOrBetter);
    assert(loaded.itemBlacklist.size() == 11 && Winshipping::Items::blacklisted(loaded.itemBlacklist, "item 11") && !Winshipping::Items::blacklisted(loaded.itemBlacklist, "item 10"));
    assert(loaded.itemKeywords.size() == 1 && loaded.itemKeywords.front() == "super" && loaded.itemKeywordTracers);
    assert(loaded.chestIndicators && loaded.chestRareOnly && loaded.chestMaxDistanceMeters == effective.chestMaxDistanceMeters);
    assert(loaded.vendingMachines && loaded.vendingMinimumRarity == Unreal::ItemRarity::Common && loaded.vendingMaxDistanceMeters == effective.vendingMaxDistanceMeters && loaded.closestVehicle);
    assert(!loaded.vehicleTypesEnabled[static_cast<std::size_t>(Winshipping::World::VehicleType::Dagwood)] && !loaded.vehicleTypesEnabled[static_cast<std::size_t>(Winshipping::World::VehicleType::SimpleCar)] && !loaded.vehicleTypesEnabled[static_cast<std::size_t>(Winshipping::World::VehicleType::Motorboat)] && !loaded.vehicleTypesEnabled[static_cast<std::size_t>(Winshipping::World::VehicleType::Baller)] && !loaded.vehicleTypesEnabled[static_cast<std::size_t>(Winshipping::World::VehicleType::Octopus)] && !loaded.vehicleTypesEnabled[static_cast<std::size_t>(Winshipping::World::VehicleType::Other)]);
    assert(loaded.vehicleTypesEnabled[static_cast<std::size_t>(Winshipping::World::VehicleType::Tank)]);
    assert(loaded.smoothing == 34.0 && loaded.ignoreIsABot);
    assert(loaded.headAimRangeMeters == persistent.headAimRangeMeters);
    assert(loaded.visibleColor == persistent.visibleColor);
    assert(loaded.downedColor == persistent.downedColor && loaded.ignoreDowned);
    assert(loaded.aimOutputMode == AimOutputMode::Mouse && loaded.mouseDegreesPerCount == 0.05);
    assert(loaded.weaponSmoothing[static_cast<std::size_t>(Unreal::WeaponCategory::Sniper)] == 1.0);
    assert(loaded.weaponSmoothing[static_cast<std::size_t>(Unreal::WeaponCategory::Shotgun)] == 9.0);
    assert(loaded.shotgunHeadAim);
    assert(loaded.debugPossibleChestSites);
    {
        std::ofstream oldConfig(path, std::ios::trunc);
        oldConfig << "aim.llama=true\naim.llama_smoothing=1.0\naim.ground_item=true\nitems.rarity=rare\nvisuals.boxes=false\nvisuals.chams=true\n";
    }
    MenuSettings migrated;
    warnings.clear();
    assert(loadMenuSettings(path, migrated, warnings, error) && warnings.size() == 1 && warnings.front() == "legacy player highlighting was removed; enabled player boxes" && migrated.boxes && !migrated.llamaMarkers && migrated.itemOverlayEnabled && !migrated.itemIncludeAmmo && !migrated.itemMinimumRarity && !migrated.itemExcludeSelectedRarityWeapons && !migrated.shotgunHeadAim);
    assert(saveMenuSettingsAtomic(path, migrated, error));
    {
        std::ifstream saved(path);
        const std::string contents(std::istreambuf_iterator<char>{saved}, std::istreambuf_iterator<char>{});
        assert(contents.find("visuals.chams") == std::string::npos);
    }
    {
        std::ofstream explicitConfig(path, std::ios::trunc);
        explicitConfig << "aim.ground_item=true\nvisuals.items=false\n";
    }
    MenuSettings explicitlyDisabled;
    warnings.clear();
    assert(loadMenuSettings(path, explicitlyDisabled, warnings, error) && warnings.empty() && !explicitlyDisabled.itemOverlayEnabled);
    {
        std::ofstream oldVehicleConfig(path, std::ios::trunc);
        oldVehicleConfig << "visuals.vehicle_type.dagwood=false\nvisuals.vehicle_type.octopus=false\n";
    }
    MenuSettings groupedVehicles;
    warnings.clear();
    assert(loadMenuSettings(path, groupedVehicles, warnings, error) && warnings.empty());
    assert(!Winshipping::World::vehicleCategoryEnabled(groupedVehicles.vehicleTypesEnabled, Winshipping::World::VehicleCategory::Cars));
    assert(!Winshipping::World::vehicleCategoryEnabled(groupedVehicles.vehicleTypesEnabled, Winshipping::World::VehicleCategory::Ballers));
    assert(!groupedVehicles.vehicleTypesEnabled[static_cast<std::size_t>(Winshipping::World::VehicleType::SimpleCar)] && !groupedVehicles.vehicleTypesEnabled[static_cast<std::size_t>(Winshipping::World::VehicleType::Baller)]);
    assert(Winshipping::World::vehicleCategoryEnabled(groupedVehicles.vehicleTypesEnabled, Winshipping::World::VehicleCategory::Motorboats));
    std::filesystem::remove(path);
}

}

int main() {
    testDefaultsAndMenu();
    std::cout << "winshipping menu tests passed\n";
}
