#pragma once

#include "Unreal.hpp"
#include "overlay/Color.hpp"
#include "overlay/OverlayPrimitives.hpp"
#include "platform/OverlayBackend.hpp"
#include "platform/pc/display/Tu104PersistentPlane.hpp"

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Vancar::Ui { class UiDrawList; }
class WindowsKernel;

class BoxOverlay : public Winshipping::Platform::OverlayBackend {
  public:
    BoxOverlay() = default;
    ~BoxOverlay() override;
    BoxOverlay(const BoxOverlay &) = delete;
    BoxOverlay &operator=(const BoxOverlay &) = delete;

    bool start(const std::string &domain, std::shared_ptr<const Tu104KernelAccess> kernelAccess, std::optional<unsigned> displayHead = std::nullopt, bool noPause = false);
    bool startForWindowsKernel(const std::string& domain, WindowsKernel& os, std::optional<unsigned> displayHead = std::nullopt, bool noPause = false);
    bool submit(const std::vector<Unreal::PlayerBox>& boxes, const Vancar::Ui::UiDrawList* ui = nullptr, RgbColor visibleColor = {0, 255, 0}, RgbColor occludedColor = {255, 0, 0}, RgbColor downedColor = {255, 165, 0}, const Vancar::Ui::UiDrawList* menuUi = nullptr) override;
    std::optional<OverlayViewport> viewport() override;
    bool running() const override;
    void stop() override;
    std::uint64_t droppedFrames() const { return droppedFrames_; }
    std::uint64_t submittedFrames() const { return sequence_; }

  private:
    bool ensurePlane();

    std::unique_ptr<Tu104PersistentPlane> plane_;
    std::shared_ptr<const Tu104KernelAccess> kernelAccess_;
    std::optional<unsigned> displayHead_;
    bool noPause_{};
    std::string domain_;
    std::string pendingError_;
    std::chrono::steady_clock::time_point retryAt_{};
    std::uint64_t sequence_{};
    std::uint64_t droppedFrames_{};
    bool active_{};
};
