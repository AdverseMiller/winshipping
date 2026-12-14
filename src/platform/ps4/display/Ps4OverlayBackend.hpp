#pragma once

#include "platform/OverlayBackend.hpp"
#include "platform/ps4/transport/RasterFrame.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Winshipping::Ps4 {

class Ps4OverlayBackend final : public Platform::OverlayBackend {
  public:
    using PresentFrame = bool (*)(void*, const std::uint8_t*, std::size_t);

    bool start(OverlayViewport viewport, PresentFrame present, void* context);
    bool submit(const std::vector<Unreal::PlayerBox>& boxes, const Vancar::Ui::UiDrawList* ui, RgbColor visibleColor, RgbColor occludedColor, RgbColor downedColor, const Vancar::Ui::UiDrawList* menuUi) override;
    bool clearFrame();
    std::optional<OverlayViewport> viewport() override;
    bool running() const override;
    void stop() override;
    const char* status() const;

  private:
    OverlayViewport viewport_{};
    PresentFrame present_{};
    void* context_{};
    std::vector<std::uint8_t> frame_;
    Transport::RasterFrameWorkspace rasterWorkspace_;
    std::uint64_t sequence_{};
    const Vancar::Ui::UiDrawList* lastStaticMenu_{};
    std::uint64_t lastStaticMenuRevision_{};
    bool lastContentStatic_{};
    const char* status_{"PS4 in-game presenter is not connected"};
    bool active_{};
};

}
