#include "platform/ps4/game/RuntimeFovCircle.hpp"
#include "platform/ps4/game/FrameMailboxSink.hpp"
#include "platform/ps4/game/RuntimeSession.hpp"
#include "platform/ps4/input/PadInput.hpp"
#include "platform/ps4/transport/RasterWire.h"
#include "ui/UiDrawList.hpp"

#include <cassert>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <memory>
#include <string>
#include <vector>

namespace {

struct FrameFixture {
    int opens{};
    int closes{};
    bool fail{};
    OverlayViewport viewport{};
    std::vector<std::vector<std::uint8_t>> frames;
};

bool openFrameSink(void* context, OverlayViewport viewport) {
    auto& fixture = *static_cast<FrameFixture*>(context);
    ++fixture.opens;
    fixture.viewport = viewport;
    return true;
}

bool presentFrame(void* context, const std::uint8_t* bytes, std::size_t count) {
    auto& fixture = *static_cast<FrameFixture*>(context);
    if (fixture.fail) return false;
    fixture.frames.emplace_back(bytes, bytes + count);
    return true;
}

void closeFrameSink(void* context) { ++static_cast<FrameFixture*>(context)->closes; }

WinshippingPs4RasterHeader headerAt(const std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint64_t previousSequence) {
    WinshippingPs4RasterHeader header{};
    assert(offset + sizeof(header) <= bytes.size());
    const auto* frame = bytes.data() + offset;
    WinshippingPs4RasterHeader candidate{};
    std::memcpy(&candidate, frame, sizeof(candidate));
    assert(offset + candidate.totalBytes <= bytes.size());
    assert(winshipping_ps4_validate_raster_frame(frame, candidate.totalBytes, previousSequence, &header) == WINSHIPPING_PS4_RASTER_NONE);
    return header;
}

std::array<std::uint8_t, 4> pixelAt(const std::vector<std::uint8_t>& bytes, const WinshippingPs4RasterHeader& header, unsigned x, unsigned y) {
    if (x < header.contentX || y < header.contentY || x >= header.contentX + header.contentWidth || y >= header.contentY + header.contentHeight) return {};
    const std::size_t offset = sizeof(header) + (static_cast<std::size_t>(y - header.contentY) * header.contentWidth + x - header.contentX) * 4;
    return {bytes[offset], bytes[offset + 1], bytes[offset + 2], bytes[offset + 3]};
}

std::array<std::uint8_t, 4> renderedBoxColor(const MenuSettings& settings, bool visible, bool downed) {
    FrameFixture fixture;
    Winshipping::Ps4::Game::RuntimeSession session({128, 80}, settings, Winshipping::Ps4::Game::RuntimeFrameSink{&fixture, openFrameSink, presentFrame, closeFrameSink});
    const Unreal::PlayerBox box{1, 40, 20, 20, 30, visible, downed};
    assert(session.publish({box}, nullptr) && fixture.frames.size() == 1);
    const auto header = headerAt(fixture.frames[0], 0, 0);
    return pixelAt(fixture.frames[0], header, 40, 20);
}

}

int main() {
    MenuSettings paletteSettings;
    paletteSettings.menuEnabled = false;
    paletteSettings.visibleColor = {0, 255, 255};
    paletteSettings.occludedColor = {255, 0, 255};
    paletteSettings.downedColor = {255, 255, 0};
    assert((renderedBoxColor(paletteSettings, true, false) == std::array<std::uint8_t, 4>{0, 255, 255, 255}));
    assert((renderedBoxColor(paletteSettings, false, false) == std::array<std::uint8_t, 4>{255, 0, 255, 255}));
    assert((renderedBoxColor(paletteSettings, true, true) == std::array<std::uint8_t, 4>{255, 255, 0, 255}));
    assert((renderedBoxColor(paletteSettings, false, true) == std::array<std::uint8_t, 4>{255, 255, 0, 255}));
    MenuSettings settings;
    settings.itemOverlayEnabled = true;
    settings.overlayRefreshRateHz = 60;
    const auto now = std::chrono::steady_clock::now();
    const Unreal::PlayerBox box{1, 40, 50, 20, 80, false, false};
    Vancar::Ui::UiDrawList items;
    items.addFilledRectangle(30, 30, 4, 4, 0xFFFFFFFF);
    FrameFixture direct;
    Winshipping::Ps4::Game::RuntimeSession localSession({1920, 1080}, settings, Winshipping::Ps4::Game::RuntimeFrameSink{&direct, openFrameSink, presentFrame, closeFrameSink});
    assert(Winshipping::Ps4::Game::MaximumPs4OverlayRefreshHz == 60);
    assert(localSession.settings().overlayRefreshRateHz == 60 && localSession.savedSettings().overlayRefreshRateHz == 60);
    MenuSettings excessiveRefreshSettings = settings;
    excessiveRefreshSettings.overlayRefreshRateHz = 120;
    Winshipping::Ps4::Game::RuntimeSession cappedSession({128, 80}, excessiveRefreshSettings, Winshipping::Ps4::Game::RuntimeFrameSink{&direct, openFrameSink, presentFrame, closeFrameSink});
    assert(cappedSession.settings().overlayRefreshRateHz == 60 && cappedSession.savedSettings().overlayRefreshRateHz == 60);
    localSession.setGameAttached(true);
    localSession.updatePad(Winshipping::Ps4::Input::PadButton::TouchPad | Winshipping::Ps4::Input::PadButton::Options, now, {});
    assert(localSession.menuVisible());
    assert(localSession.publish({box}, &items));
    assert(localSession.connected() && direct.opens == 1 && direct.closes == 0 && direct.viewport.width == 1920 && direct.frames.size() == 1);
    const auto directHeader = headerAt(direct.frames[0], 0, 0);
    assert(directHeader.sequence == 1 && directHeader.contentWidth > 0);
    localSession.disconnect();
    assert(!localSession.connected() && direct.closes == 1 && direct.frames.size() == 2);
    const auto directClear = headerAt(direct.frames[1], 0, directHeader.sequence);
    assert(directClear.sequence == 2 && directClear.contentWidth == 0);
    assert(localSession.publish({box}, nullptr) && direct.opens == 2);
    direct.fail = true;
    assert(!localSession.publish({box}, nullptr) && direct.closes == 2 && !localSession.connected());
    direct.fail = false;
    assert(localSession.publish({box}, nullptr) && direct.opens == 3);
    localSession.disconnect();
    assert(direct.closes == 3);

    FrameFixture invalidFrame;
    Winshipping::Ps4::Game::RuntimeSession invalidSession({128, 80}, settings, Winshipping::Ps4::Game::RuntimeFrameSink{&invalidFrame, openFrameSink, presentFrame, closeFrameSink});
    assert(invalidSession.publish({}, nullptr));
    auto invalidBitmap = std::make_shared<Vancar::Ui::UiBitmap>();
    invalidBitmap->width = 257;
    invalidBitmap->height = 1;
    invalidBitmap->pixels.assign(257, 0xFFFFFFFF);
    Vancar::Ui::UiDrawList invalidUi;
    invalidUi.addBitmap(0, 0, invalidBitmap);
    assert(!invalidSession.publish({}, &invalidUi));
    assert(invalidFrame.opens == 1 && invalidFrame.closes == 1 && invalidFrame.frames.size() == 2);
    assert(headerAt(invalidFrame.frames[1], 0, 1).pixelBytes == 0);

    FrameFixture blacklistFrame;
    Winshipping::Ps4::Game::RuntimeSession blacklistSession({1920, 1080}, settings, Winshipping::Ps4::Game::RuntimeFrameSink{&blacklistFrame, openFrameSink, presentFrame, closeFrameSink});
    constexpr std::uint32_t blacklistChord = Winshipping::Ps4::Input::PadButton::TouchPad | Winshipping::Ps4::Input::PadButton::L1 | Winshipping::Ps4::Input::PadButton::Square;
    int blacklistSaves{};
    const auto persistBlacklist = [&blacklistSaves]() { ++blacklistSaves; };
    const std::vector<Unreal::ItemMarker> blacklistItems{{"Suppressed Submachine Gun", {}, 4.0, 960, 567, 7, false, false}, {"Shield Potion", {}, 2.0, 800, 600, 8, false, false}};
    assert(blacklistSession.updatePad(blacklistChord, now, persistBlacklist));
    const auto selectedBlacklistItem = blacklistSession.blacklistAtCrosshair(blacklistItems, persistBlacklist);
    assert(selectedBlacklistItem == std::optional<std::string>{"Suppressed Submachine Gun"} && blacklistSaves == 1 && blacklistSession.settings().itemBlacklist.size() == 1 && blacklistSession.savedSettings().itemBlacklist.size() == 1);
    assert(!blacklistSession.updatePad(blacklistChord, now, persistBlacklist));
    assert(!blacklistSession.blacklistAtCrosshair(blacklistItems, persistBlacklist) && blacklistSaves == 1);
    assert(!blacklistSession.updatePad(0, now, persistBlacklist));
    assert(blacklistSession.updatePad(blacklistChord, now, persistBlacklist));
    assert(!blacklistSession.blacklistAtCrosshair(blacklistItems, persistBlacklist) && blacklistSaves == 1);
    assert(!blacklistSession.updatePad(0, now, persistBlacklist));
    blacklistSession.updatePad(Winshipping::Ps4::Input::PadButton::TouchPad | Winshipping::Ps4::Input::PadButton::Options, now, persistBlacklist);
    assert(blacklistSession.menuVisible());
    assert(!blacklistSession.updatePad(blacklistChord, now, persistBlacklist));
    assert(!blacklistSession.blacklistAtCrosshair(blacklistItems, persistBlacklist) && blacklistSaves == 1);

    MenuSettings disabledBlacklistSettings;
    disabledBlacklistSettings.itemOverlayEnabled = false;
    FrameFixture disabledBlacklistFrame;
    Winshipping::Ps4::Game::RuntimeSession disabledBlacklistSession({1920, 1080}, disabledBlacklistSettings, Winshipping::Ps4::Game::RuntimeFrameSink{&disabledBlacklistFrame, openFrameSink, presentFrame, closeFrameSink});
    assert(!disabledBlacklistSession.updatePad(blacklistChord, now, {}));
    assert(!disabledBlacklistSession.blacklistAtCrosshair(blacklistItems, {}));

    FrameFixture hd;
    Winshipping::Ps4::Game::RuntimeSession hdSession({1280, 720}, settings, Winshipping::Ps4::Game::RuntimeFrameSink{&hd, openFrameSink, presentFrame, closeFrameSink});
    assert(hdSession.publish({box}, nullptr));
    assert(hd.viewport.width == 1280 && hd.viewport.height == 720 && hd.frames.size() == 1);
    const auto hdHeader = headerAt(hd.frames[0], 0, 0);
    assert(hdHeader.viewportWidth == 1280 && hdHeader.viewportHeight == 720);
    hdSession.disconnect();

    MenuSettings circleSettings;
    circleSettings.boxes = false;
    circleSettings.itemOverlayEnabled = false;
    circleSettings.menuEnabled = false;
    circleSettings.aimEnabled = true;
    circleSettings.aimFovCircle = true;
    circleSettings.aimFovDegrees = 60;
    Vancar::Ui::UiDrawList circle;
    const OverlayViewport circleViewport{80, 60};
    Winshipping::Ps4::Game::drawRuntimeFovCircle(circle, circleSettings, 80.0, circleViewport);
    assert(circle.commands().size() == 1);
    const auto& ringCommand = circle.commands().front();
    assert(ringCommand.type == Vancar::Ui::UiCommandType::Circle && ringCommand.x == 40 && ringCommand.y == 30 && ringCommand.width == 28 && ringCommand.thickness == 2);
    FrameFixture circleFixture;
    Winshipping::Ps4::Game::RuntimeSession circleSession(circleViewport, circleSettings, Winshipping::Ps4::Game::RuntimeFrameSink{&circleFixture, openFrameSink, presentFrame, closeFrameSink});
    assert(circleSession.publish({}, &circle));
    const auto circleHeader = headerAt(circleFixture.frames[0], 0, 0);
    const auto ringPixel = pixelAt(circleFixture.frames[0], circleHeader, 68, 30);
    assert(ringPixel[0] >= 90 && ringPixel[0] <= 92 && ringPixel[1] >= 213 && ringPixel[1] <= 215 && ringPixel[2] >= 220 && ringPixel[2] <= 222 && ringPixel[3] == 170);
    circle.clear();
    circleSettings.aimEnabled = false;
    Winshipping::Ps4::Game::drawRuntimeFovCircle(circle, circleSettings, 80.0, circleViewport);
    assert(circle.empty());
    circleSettings.aimEnabled = true;
    circleSettings.aimFovCircle = false;
    Winshipping::Ps4::Game::drawRuntimeFovCircle(circle, circleSettings, 80.0, circleViewport);
    assert(circle.empty());
    circleSettings.aimFovCircle = true;
    Winshipping::Ps4::Game::drawRuntimeFovCircle(circle, circleSettings, 0.0, circleViewport);
    assert(circle.empty());
    circleSettings.aimFovDegrees = 361;
    Winshipping::Ps4::Game::drawRuntimeFovCircle(circle, circleSettings, 80.0, circleViewport);
    assert(circle.empty());
    circleSession.disconnect();

    Winshipping::Ps4::Ingame::FrameMailbox handoffMailbox;
    assert(handoffMailbox.open({1920, 1080}));
    assert(handoffMailbox.publish(direct.frames[0].data(), direct.frames[0].size()));
    Winshipping::Ps4::Ingame::FrameSnapshot handoffFrame;
    assert(handoffMailbox.trySnapshot(handoffFrame) && handoffFrame.active && handoffFrame.frame && handoffFrame.generation == 1);
    handoffMailbox.close();
    Winshipping::Ps4::Game::RuntimeSession handoffSession({1920, 1080}, settings, Winshipping::Ps4::Game::makeFrameMailboxSink(handoffMailbox));
    assert(handoffSession.publish({}, nullptr));
    assert(handoffMailbox.trySnapshot(handoffFrame) && handoffFrame.active && handoffFrame.frame && handoffFrame.generation == 3);
    assert(headerAt(*handoffFrame.frame, 0, 0).sequence == 1);
    handoffSession.disconnect();

    FrameFixture initialMenuFrame;
    Winshipping::Ps4::Game::RuntimeSession initialMenuSession({1920, 1080}, settings, Winshipping::Ps4::Game::RuntimeFrameSink{&initialMenuFrame, openFrameSink, presentFrame, closeFrameSink}, true);
    const std::uint32_t menuChord = Winshipping::Ps4::Input::PadButton::TouchPad | Winshipping::Ps4::Input::PadButton::Options;
    MenuSettings directMenuSettings;
    MenuSettings directMenuPersistent = directMenuSettings;
    Winshipping::Ps4::Input::PadMenuSession directMenu;
    assert(directMenu.openInitially({1920, 1080}, now, directMenuSettings, directMenuPersistent));
    const auto heldChord = directMenu.update(menuChord, {1920, 1080}, now, directMenuSettings, directMenuPersistent, {});
    assert(heldChord.visible && (heldChord.consumedButtons & menuChord) == menuChord);
    directMenu.update(0u, {1920, 1080}, now + std::chrono::milliseconds(25), directMenuSettings, directMenuPersistent, {});
    assert(!directMenu.update(menuChord, {1920, 1080}, now + std::chrono::milliseconds(50), directMenuSettings, directMenuPersistent, {}).visible);
    assert(initialMenuSession.menuVisible());
    assert(initialMenuSession.publish({}, nullptr) && initialMenuFrame.frames.size() == 1);
    assert(headerAt(initialMenuFrame.frames[0], 0, 0).contentWidth > 0);
    initialMenuSession.updatePad(menuChord, now, {});
    assert(initialMenuSession.menuVisible());
    initialMenuSession.updatePad(0u, now + std::chrono::milliseconds(25), {});
    initialMenuSession.updatePad(menuChord, now + std::chrono::milliseconds(50), {});
    assert(!initialMenuSession.menuVisible());
    initialMenuSession.updatePad(0u, now + std::chrono::milliseconds(75), {});
    initialMenuSession.updatePad(menuChord, now + std::chrono::milliseconds(100), {});
    assert(initialMenuSession.menuVisible());
    initialMenuSession.disconnect();

    Winshipping::Ps4::Ingame::FrameMailbox mailbox;
    MenuSettings mailboxSettings;
    Winshipping::Ps4::Game::RuntimeSession mailboxSession({320, 180}, mailboxSettings, Winshipping::Ps4::Game::makeFrameMailboxSink(mailbox));
    mailboxSession.setGameAttached(true);
    mailboxSession.updatePad(Winshipping::Ps4::Input::PadButton::TouchPad | Winshipping::Ps4::Input::PadButton::Options, now, {});
    assert(mailboxSession.publish({}, nullptr));
    Winshipping::Ps4::Ingame::FrameSnapshot mailboxFrame;
    assert(mailbox.trySnapshot(mailboxFrame) && mailboxFrame.active && mailboxFrame.frame);
    const auto mailboxHeader = headerAt(*mailboxFrame.frame, 0, 0);
    assert(mailboxHeader.viewportWidth == 320 && mailboxHeader.viewportHeight == 180 && mailboxHeader.contentWidth > 0);
    mailboxSession.disconnect();
    assert(mailbox.trySnapshot(mailboxFrame) && !mailboxFrame.active && !mailboxFrame.frame);
}
