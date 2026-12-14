#include "platform/ps4/display/Ps4OverlayBackend.hpp"

#include "overlay/BoxFrame.hpp"
#include "platform/ps4/transport/RasterFrame.hpp"

#include <algorithm>
#include <limits>

namespace Winshipping::Ps4 {

namespace {

bool validViewport(OverlayViewport viewport) { return viewport && viewport.width <= 8192 && viewport.height <= 8192 && static_cast<std::uint64_t>(viewport.width) * viewport.height * 4 <= 33554432; }

}

bool Ps4OverlayBackend::start(OverlayViewport viewport, PresentFrame present, void* context) {
    stop();
    if (!validViewport(viewport) || !present) return false;
    viewport_ = viewport;
    present_ = present;
    context_ = context;
    active_ = true;
    status_ = "PS4 in-game frame sink is ready";
    return true;
}

bool Ps4OverlayBackend::submit(const std::vector<Unreal::PlayerBox>& boxes, const Vancar::Ui::UiDrawList* ui, RgbColor visibleColor, RgbColor occludedColor, RgbColor downedColor, const Vancar::Ui::UiDrawList* menuUi) {
    if (!active_) return false;
    const bool staticContent = boxes.empty() && (!ui || ui->empty());
    const std::uint64_t menuRevision = menuUi ? menuUi->revision() : 0;
    if (staticContent && lastContentStatic_ && lastStaticMenu_ == menuUi && lastStaticMenuRevision_ == menuRevision) return true;
    std::vector<Overlay::ColoredBox> styled;
    const std::size_t count = std::min<std::size_t>(boxes.size(), 256);
    styled.reserve(count);
    for (std::size_t index = 0; index < count; ++index) styled.push_back(Overlay::stylePlayerBox(boxes[index], {visibleColor, occludedColor, downedColor}));
    if (!rasterWorkspace_.build(frame_, sequence_ + 1, viewport_, styled, ui, menuUi)) { status_ = "PS4 display frame composition failed"; active_ = false; return false; }
    if (!present_(context_, frame_.data(), frame_.size())) { status_ = "PS4 in-game frame submission failed"; active_ = false; return false; }
    ++sequence_;
    lastContentStatic_ = staticContent;
    lastStaticMenu_ = staticContent ? menuUi : nullptr;
    lastStaticMenuRevision_ = staticContent ? menuRevision : 0;
    return true;
}

bool Ps4OverlayBackend::clearFrame() {
    if (!present_ || !viewport_ || sequence_ == std::numeric_limits<std::uint64_t>::max()) return false;
    if (!rasterWorkspace_.build(frame_, sequence_ + 1, viewport_, {}, nullptr, nullptr)) return false;
    if (!present_(context_, frame_.data(), frame_.size())) return false;
    ++sequence_;
    lastContentStatic_ = true;
    lastStaticMenu_ = nullptr;
    lastStaticMenuRevision_ = 0;
    return true;
}

std::optional<OverlayViewport> Ps4OverlayBackend::viewport() { return active_ ? std::optional<OverlayViewport>{viewport_} : std::nullopt; }

bool Ps4OverlayBackend::running() const { return active_; }

void Ps4OverlayBackend::stop() {
    active_ = false;
    viewport_ = {};
    present_ = nullptr;
    context_ = nullptr;
    frame_.clear();
    sequence_ = 0;
    lastContentStatic_ = false;
    lastStaticMenu_ = nullptr;
    lastStaticMenuRevision_ = 0;
    status_ = "PS4 in-game presenter is not connected";
}

const char* Ps4OverlayBackend::status() const { return status_; }

}
