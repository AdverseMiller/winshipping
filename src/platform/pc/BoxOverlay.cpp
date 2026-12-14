#include "platform/pc/BoxOverlay.hpp"
#include "platform/pc/memory/NativeMemory.hpp"
#include "overlay/BoxFrame.hpp"

#include "box_stream_protocol.h"

#include <algorithm>
#include <iostream>
#include <utility>

namespace {
constexpr auto RetryDelay = std::chrono::seconds(2);
}

BoxOverlay::~BoxOverlay() { stop(); }

bool BoxOverlay::startForWindowsKernel(const std::string& domain, WindowsKernel& os, std::optional<unsigned> displayHead, bool noPause) {
    auto access = std::make_shared<Tu104KernelAccess>();
    access->nvidiaModule = [&os]() -> std::optional<Tu104KernelModule> {
        WindowsModuleInfo module{};
        if (os.module_by_name(ConstBytes("nvlddmkm.sys"), &module) != 0) return std::nullopt;
        return Tu104KernelModule{module.base, module.size};
    };
    access->read = [&os](std::uint64_t address, std::vector<std::uint8_t>& bytes) { return !bytes.empty() && os.read(address, MutableBytes(bytes)) == 0; };
    access->readList = [&os](const std::vector<Tu104KernelRead>& requests) {
        std::vector<ReadRequest> reads;
        reads.reserve(requests.size());
        for (const auto& request : requests) {
            if (!request.bytes || !request.size) return false;
            reads.push_back(ReadRequest{request.address, MutableBytes(request.bytes, request.size)});
        }
        return reads.empty() || os.readBatch(MutableReadRequests(reads)) == 0;
    };
    return start(domain, std::move(access), displayHead, noPause);
}

bool BoxOverlay::start(const std::string &domain, std::shared_ptr<const Tu104KernelAccess> kernelAccess, std::optional<unsigned> displayHead, bool noPause) {
    if (active_) return true;
    domain_ = domain;
    kernelAccess_ = std::move(kernelAccess);
    displayHead_ = displayHead;
    noPause_ = noPause;
    retryAt_ = {};
    sequence_ = 0;
    droppedFrames_ = 0;
    pendingError_.clear();
    active_ = true;
    if (ensurePlane()) return true;
    active_ = false;
    return false;
}

bool BoxOverlay::ensurePlane() {
    if (plane_) return true;
    bool temporarilyUnavailable = false;
    std::string error;
    plane_ = Tu104PersistentPlane::create(domain_, error, &temporarilyUnavailable, kernelAccess_, noPause_, displayHead_);
    if (plane_) {
        pendingError_.clear();
        return true;
    }
    if (!temporarilyUnavailable) {
        std::cerr << "could not start retained display plane: " << error << '\n';
        return false;
    }
    if (error != pendingError_) {
        std::cerr << "retained display plane waiting for usable display state: " << error << '\n';
        pendingError_ = error;
    }
    retryAt_ = std::chrono::steady_clock::now() + RetryDelay;
    return true;
}

std::optional<OverlayViewport> BoxOverlay::viewport() {
    if (!active_) return std::nullopt;
    if (!plane_ && std::chrono::steady_clock::now() >= retryAt_ && !ensurePlane()) {
        active_ = false;
        return std::nullopt;
    }
    if (!plane_) return std::nullopt;
    const OverlayViewport current = plane_->viewport();
    if (!current) return std::nullopt;
    return current;
}

bool BoxOverlay::submit(const std::vector<Unreal::PlayerBox>& boxes, const Vancar::Ui::UiDrawList* ui, RgbColor visibleColor, RgbColor occludedColor, RgbColor downedColor, const Vancar::Ui::UiDrawList* menuUi) {
    if (!active_) return false;
    const auto current = viewport();
    if (!active_) return false;
    if (!current) {
        ++droppedFrames_;
        return true;
    }
    tu104_box_frame frame{};
    frame.magic = TU104_BOX_STREAM_MAGIC;
    frame.version = TU104_BOX_STREAM_VERSION;
    frame.reference_width = static_cast<std::uint16_t>(current->width);
    frame.reference_height = static_cast<std::uint16_t>(current->height);
    frame.count = static_cast<std::uint16_t>(std::min<std::size_t>(boxes.size(), TU104_BOX_STREAM_MAX_BOXES));
    frame.sequence = ++sequence_;
    if (boxes.size() > frame.count) {
        static bool warned = false;
        if (!warned) {
            std::cerr << "retained box capacity exceeded: submitting " << frame.count << " of " << boxes.size() << " boxes\n";
            warned = true;
        }
    }
    for (std::size_t index = 0; index < frame.count; ++index) {
        const auto box = Winshipping::Overlay::stylePlayerBox(boxes[index], {visibleColor, occludedColor, downedColor});
        frame.boxes[index] = tu104_box{box.x, box.y, box.width, box.height, box.color};
    }
    std::string error;
    bool temporarilyUnavailable = false;
    if (plane_->render(frame, ui, error, &temporarilyUnavailable, menuUi)) return true;
    std::cerr << "retained display plane update failed: " << error << '\n';
    if (!temporarilyUnavailable) {
        active_ = false;
        return false;
    }
    std::string cleanupError;
    if (!plane_->close(cleanupError)) {
        std::cerr << "retained display plane transition cleanup deferred: " << cleanupError << '\n';
        active_ = false;
        return false;
    }
    plane_.reset();
    pendingError_ = error;
    retryAt_ = std::chrono::steady_clock::now() + RetryDelay;
    ++droppedFrames_;
    return true;
}

bool BoxOverlay::running() const { return active_; }

void BoxOverlay::stop() {
    if (plane_) {
        std::string error;
        if (!plane_->close(error)) std::cerr << "retained display plane cleanup deferred: " << error << '\n';
    }
    plane_.reset();
    kernelAccess_.reset();
    displayHead_.reset();
    noPause_ = false;
    domain_.clear();
    pendingError_.clear();
    retryAt_ = {};
    active_ = false;
}
