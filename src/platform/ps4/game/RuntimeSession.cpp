#include "platform/ps4/game/RuntimeSession.hpp"

#include "items/ItemBlacklist.hpp"
#include "platform/ps4/input/PadInput.hpp"

#include <algorithm>
#include <utility>

namespace Winshipping::Ps4::Game {

RuntimeSession::RuntimeSession(OverlayViewport viewport, MenuSettings settings, RuntimeFrameSink sink, bool initialMenuVisible) : viewport_(viewport), effective_(std::move(settings)), persistent_(effective_), sink_(sink) {
    effective_.overlayRefreshRateHz = std::clamp<std::uint16_t>(effective_.overlayRefreshRateHz, 1, MaximumPs4OverlayRefreshHz);
    persistent_.overlayRefreshRateHz = effective_.overlayRefreshRateHz;
    menu_.setMaximumOverlayRefreshRateHz(MaximumPs4OverlayRefreshHz);
    menu_.setPeriodicRefreshEnabled(false);
    if (initialMenuVisible) menu_.openInitially(viewport_, std::chrono::steady_clock::now(), effective_, persistent_);
}

RuntimeSession::~RuntimeSession() { disconnect(); }

bool RuntimeSession::updatePad(std::uint32_t buttons, std::chrono::steady_clock::time_point now, const Ui::ControlMenu::PersistCallback& persist) {
    constexpr std::uint32_t chord = Input::PadButton::TouchPad | Input::PadButton::L1 | Input::PadButton::Square;
    const bool chordDown = (buttons & chord) == chord;
    const bool pressed = chordDown && !blacklistChordDown_;
    blacklistChordDown_ = chordDown;
    menu_.update(buttons, viewport_, now, effective_, persistent_, persist);
    return pressed && !menu_.visible() && effective_.itemOverlayEnabled;
}

std::optional<std::string> RuntimeSession::blacklistAtCrosshair(const std::vector<Unreal::ItemMarker>& markers, const Ui::ControlMenu::PersistCallback& persist) {
    if (!effective_.itemOverlayEnabled || menu_.visible() || !viewport_ || viewport_.width > 0xFFFFu || viewport_.height > 0xFFFFu) return std::nullopt;
    const auto selected = Items::itemAtCrosshair(markers, static_cast<std::uint16_t>(viewport_.width), static_cast<std::uint16_t>(viewport_.height));
    if (!selected || !Items::addBlacklistItem(effective_.itemBlacklist, *selected)) return std::nullopt;
    if (!Items::addBlacklistItem(persistent_.itemBlacklist, *selected)) { Items::removeBlacklistItem(effective_.itemBlacklist, *selected); return std::nullopt; }
    if (persist) persist();
    return selected;
}

void RuntimeSession::setGameAttached(bool attached) { menu_.setGameAttached(attached); }

bool RuntimeSession::publish(const std::vector<Unreal::PlayerBox>& boxes, const Vancar::Ui::UiDrawList* overlayUi) {
    if (!sink_.open || !sink_.present || !sink_.close) return false;
    if (!sinkOpen_) {
        if (!sink_.open(sink_.context, viewport_)) return false;
        sinkOpen_ = true;
        if (!backend_.start(viewport_, sink_.present, sink_.context)) { sink_.close(sink_.context); sinkOpen_ = false; return false; }
    }
    const std::vector<Unreal::PlayerBox> empty;
    const MenuSettings& settings = effective_;
    const Overlay::BoxPalette palette{settings.visibleColor, settings.occludedColor, settings.downedColor};
    const auto* menuUi = settings.menuEnabled && menu_.visible() ? &menu_.frame() : nullptr;
    if (!backend_.submit(settings.boxes ? boxes : empty, overlayUi, palette.visible, palette.occluded, palette.downed, menuUi)) { disconnect(); return false; }
    return true;
}

void RuntimeSession::disconnect() {
    if (sinkOpen_) {
        backend_.clearFrame();
        backend_.stop();
        sink_.close(sink_.context);
        sinkOpen_ = false;
    }
}

}
