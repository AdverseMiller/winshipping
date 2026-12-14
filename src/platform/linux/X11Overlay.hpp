#pragma once

#include "platform/OverlayBackend.hpp"

#include <memory>
#include <string>

namespace Winshipping::Linux {

class X11Overlay final : public Platform::OverlayBackend {
  public:
    X11Overlay();
    ~X11Overlay() override;
    X11Overlay(const X11Overlay&) = delete;
    X11Overlay& operator=(const X11Overlay&) = delete;

    bool start(const std::string& targetTitle, std::string& error);
    void setTargetWindow(unsigned long window);
    unsigned long targetWindow() const;
    bool submit(const std::vector<Unreal::PlayerBox>& boxes, const Vancar::Ui::UiDrawList* ui, RgbColor visibleColor, RgbColor occludedColor, RgbColor downedColor, const Vancar::Ui::UiDrawList* menuUi) override;
    std::optional<OverlayViewport> viewport() override;
    bool running() const override;
    void stop() override;

  private:
    struct State;
    std::unique_ptr<State> state_;
};

}
