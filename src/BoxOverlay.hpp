#pragma once

#include "Unreal.hpp"
#include "overlay/Color.hpp"
#include "overlay/OverlayPrimitives.hpp"
#include "overlay/native/Tu104PersistentPlane.hpp"

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Vancar::Ui { class UiDrawList; }

class BoxOverlay {
  public:
    BoxOverlay() = default;
    ~BoxOverlay();
    BoxOverlay(const BoxOverlay &) = delete;
    BoxOverlay &operator=(const BoxOverlay &) = delete;

    bool start(const std::string &domain, std::shared_ptr<const Tu104KernelAccess> kernelAccess, std::optional<unsigned> displayHead = std::nullopt, bool noPause = false);
    bool submit(const std::vector<Unreal::PlayerBox>& boxes, const Vancar::Ui::UiDrawList* ui = nullptr, RgbColor visibleColor = {0, 255, 0}, RgbColor occludedColor = {255, 0, 0});
    std::optional<OverlayViewport> viewport();
    bool running() const;
    void stop();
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
