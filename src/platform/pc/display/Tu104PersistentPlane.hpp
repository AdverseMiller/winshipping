#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "overlay/OverlayPrimitives.hpp"

struct tu104_box_frame;
namespace Vancar::Ui {
class UiDrawList;
}

struct Tu104KernelModule {
    std::uint64_t base{};
    std::uint64_t size{};
};

struct Tu104KernelRead {
    std::uint64_t address{};
    std::uint8_t *bytes{};
    std::size_t size{};
};

// Read-only access supplied by the native Windows attachment. The
// retained-plane backend uses it only when the explicitly experimental
// unallocated-VRAM mode is selected.
struct Tu104KernelAccess {
    std::function<std::optional<Tu104KernelModule>()> nvidiaModule;
    std::function<bool(std::uint64_t, std::vector<std::uint8_t> &)> read;
    std::function<bool(const std::vector<Tu104KernelRead> &)> readList;
};

struct Tu104PersistentPlaneMetrics {
    std::uint64_t frames{};
    std::uint64_t builds{};
    std::uint64_t memoHits{};
    std::uint64_t paintPasses{};
    double effectiveHz{};
    double buildAverageUs{};
    double buildMaximumUs{};
    double drawAverageUs{};
    double drawMaximumUs{};
};

// In-process retained NVIDIA display plane. render() updates a selected
// GPU-local range through sparse BAR1 mappings, and close() performs guarded
// teardown.
class Tu104PersistentPlane {
  public:
    static std::unique_ptr<Tu104PersistentPlane> create(const std::string &domain, std::string &error, bool *temporarilyUnavailable = nullptr, std::shared_ptr<const Tu104KernelAccess> kernelAccess = {}, bool noPause = false, std::optional<unsigned> requestedHead = std::nullopt) noexcept;
    static bool recover(const std::string &domain, std::string &error,
                        bool noPause = false) noexcept;
    ~Tu104PersistentPlane();

    Tu104PersistentPlane(const Tu104PersistentPlane &) = delete;
    Tu104PersistentPlane &operator=(const Tu104PersistentPlane &) = delete;

    bool render(const tu104_box_frame &frame, const Vancar::Ui::UiDrawList *ui, std::string &error, bool *temporarilyUnavailable = nullptr, const Vancar::Ui::UiDrawList *menuUi = nullptr) noexcept;
    bool render(const tu104_box_frame &frame, std::string &error,
                bool *temporarilyUnavailable = nullptr) noexcept {
        return render(frame, nullptr, error, temporarilyUnavailable);
    }
    Tu104PersistentPlaneMetrics metrics() const noexcept;
    OverlayViewport viewport() const noexcept;
    bool close(std::string &error) noexcept;

  private:
    struct Impl;
    explicit Tu104PersistentPlane(std::unique_ptr<Impl> implementation);
    std::unique_ptr<Impl> implementation_;
};
