#include "platform/ps4/transport/RasterFrame.hpp"

#include "platform/ps4/transport/RasterWire.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

namespace Winshipping::Ps4::Transport {
namespace {

constexpr std::size_t MaximumCommands = 8192;
constexpr std::uint64_t MaximumRasterWork = 64ULL * 1024 * 1024;

struct PixelSurface {
    std::vector<std::uint32_t>* pixels;
    unsigned width;
    unsigned height;
    unsigned dirtyLeft;
    unsigned dirtyTop;
    unsigned dirtyRight;
    unsigned dirtyBottom;
    bool touched;
    std::uint32_t lastColor;
    std::uint32_t lastRgba;
    bool converted;
};

std::uint8_t channel(std::uint32_t value) { return static_cast<std::uint8_t>((value * 255U + 511U) / 1023U); }

std::uint32_t rgbaPixel(std::uint32_t color) { return static_cast<std::uint32_t>(channel((color >> 20U) & 1023U)) | (static_cast<std::uint32_t>(channel((color >> 10U) & 1023U)) << 8U) | (static_cast<std::uint32_t>(channel(color & 1023U)) << 16U) | (((color >> 30U) & 3U) * 85U << 24U); }

void emitPixel(void* context, int x, int y, std::uint32_t color) {
    auto& surface = *static_cast<PixelSurface*>(context);
    if (x < 0 || y < 0 || static_cast<unsigned>(x) >= surface.width || static_cast<unsigned>(y) >= surface.height) return;
    if (!surface.converted || surface.lastColor != color) {
        surface.lastColor = color;
        surface.lastRgba = rgbaPixel(color);
        surface.converted = true;
    }
    (*surface.pixels)[static_cast<std::size_t>(y) * surface.width + static_cast<unsigned>(x)] = surface.lastRgba;
    if (!surface.touched) {
        surface.dirtyLeft = surface.dirtyRight = static_cast<unsigned>(x);
        surface.dirtyTop = surface.dirtyBottom = static_cast<unsigned>(y);
        surface.touched = true;
    } else {
        surface.dirtyLeft = std::min(surface.dirtyLeft, static_cast<unsigned>(x));
        surface.dirtyTop = std::min(surface.dirtyTop, static_cast<unsigned>(y));
        surface.dirtyRight = std::max(surface.dirtyRight, static_cast<unsigned>(x));
        surface.dirtyBottom = std::max(surface.dirtyBottom, static_cast<unsigned>(y));
    }
}

bool validCoordinate(int coordinate) { return coordinate >= -32768 && coordinate <= 32768; }

bool validCommands(const Vancar::Ui::UiDrawList* list, std::uint64_t& work, std::size_t& count) {
    if (!list) return true;
    if (list->commands().size() > MaximumCommands - count) return false;
    count += list->commands().size();
    for (const auto& command : list->commands()) {
        if (command.type > Vancar::Ui::UiCommandType::Circle || !validCoordinate(command.x) || !validCoordinate(command.y) || !validCoordinate(command.x2) || !validCoordinate(command.y2) || command.width < 0 || command.height < 0 || command.width > 8192 || command.height > 8192 || command.thickness > 64 || command.textLength > command.text.size()) return false;
        if (command.type == Vancar::Ui::UiCommandType::Bitmap) {
            if (!command.bitmap || command.bitmap->width == 0 || command.bitmap->height == 0 || command.bitmap->width > 256 || command.bitmap->height > 256 || command.bitmap->pixels.size() != static_cast<std::size_t>(command.bitmap->width) * command.bitmap->height) return false;
            work += static_cast<std::uint64_t>(command.bitmap->width) * command.bitmap->height;
        } else if (command.type == Vancar::Ui::UiCommandType::Line) {
            const std::uint64_t dx = static_cast<std::uint64_t>(std::max(command.x, command.x2) - std::min(command.x, command.x2));
            const std::uint64_t dy = static_cast<std::uint64_t>(std::max(command.y, command.y2) - std::min(command.y, command.y2));
            work += (std::max(dx, dy) + 1) * std::max(command.thickness, 1U) * std::max(command.thickness, 1U);
        } else if (command.type == Vancar::Ui::UiCommandType::Circle) work += static_cast<std::uint64_t>(command.width + 1) * std::max(command.thickness, 1U) * 8;
        else if (command.type == Vancar::Ui::UiCommandType::Rectangle) work += static_cast<std::uint64_t>(command.width + command.height + 2) * std::max(command.thickness, 1U) * 4;
        else if (command.type == Vancar::Ui::UiCommandType::LlamaMarker) work += 4096;
        else work += static_cast<std::uint64_t>(command.width) * command.height + static_cast<std::uint64_t>(command.textLength) * 256;
        if (work > MaximumRasterWork) return false;
    }
    return true;
}

bool validBox(const Overlay::ColoredBox& box, OverlayViewport viewport) {
    return box.width > 0 && box.height > 0 && box.x < viewport.width && box.y < viewport.height && box.width <= viewport.width - box.x && box.height <= viewport.height - box.y && (box.color >> 30U) != 0;
}

}

bool RasterFrameWorkspace::build(std::vector<std::uint8_t>& output, std::uint64_t sequence, OverlayViewport viewport, const std::vector<Overlay::ColoredBox>& boxes, const Vancar::Ui::UiDrawList* overlayUi, const Vancar::Ui::UiDrawList* menuUi) {
    if (sequence == 0 || !viewport || viewport.width > WINSHIPPING_PS4_RASTER_MAX_DIMENSION || viewport.height > WINSHIPPING_PS4_RASTER_MAX_DIMENSION || static_cast<std::uint64_t>(viewport.width) * viewport.height * 4 > WINSHIPPING_PS4_RASTER_MAX_PIXEL_BYTES || boxes.size() > 256) return false;
    for (const auto& box : boxes) if (!validBox(box, viewport)) return false;
    std::uint64_t work = 0;
    std::size_t commands = boxes.size();
    if (!validCommands(overlayUi, work, commands) || !validCommands(menuUi, work, commands)) return false;
    const bool hasContent = !boxes.empty() || (overlayUi && !overlayUi->empty()) || (menuUi && !menuUi->empty());
    if (hasContent) {
        const std::size_t pixelCount = static_cast<std::size_t>(viewport.width) * viewport.height;
        if (surfaceViewport_.width != viewport.width || surfaceViewport_.height != viewport.height || pixels_.size() != pixelCount) {
            pixels_.assign(pixelCount, 0);
            surfaceViewport_ = viewport;
            dirty_ = false;
        } else if (dirty_) {
            for (unsigned y = dirtyTop_; y <= dirtyBottom_; ++y) std::fill_n(pixels_.data() + static_cast<std::size_t>(y) * viewport.width + dirtyLeft_, dirtyRight_ - dirtyLeft_ + 1, 0U);
        }
    }
    PixelSurface surface{&pixels_, viewport.width, viewport.height, 0, 0, 0, 0, false, 0, 0, false};
    Vancar::Ui::UiDrawList boxUi;
    for (const auto& box : boxes) boxUi.addRectangle(box.x, box.y, box.width, box.height, 2, box.color);
    Vancar::Ui::rasterizeUi(boxUi, viewport.width, viewport.height, &surface, emitPixel);
    if (overlayUi) Vancar::Ui::rasterizeUi(*overlayUi, viewport.width, viewport.height, &surface, emitPixel);
    if (menuUi) Vancar::Ui::rasterizeUi(*menuUi, viewport.width, viewport.height, &surface, emitPixel);
    if (hasContent) {
        dirty_ = surface.touched;
        if (dirty_) {
            dirtyLeft_ = surface.dirtyLeft;
            dirtyTop_ = surface.dirtyTop;
            dirtyRight_ = surface.dirtyRight;
            dirtyBottom_ = surface.dirtyBottom;
        }
    }
    // The UI pixel sink receives only nontransparent pixels, so its touched bounds already enclose every occupied pixel.
    const bool occupied = surface.touched;
    const unsigned left = occupied ? surface.dirtyLeft : viewport.width;
    const unsigned top = occupied ? surface.dirtyTop : viewport.height;
    const unsigned right = occupied ? surface.dirtyRight : 0;
    const unsigned bottom = occupied ? surface.dirtyBottom : 0;
    const unsigned contentWidth = occupied ? right - left + 1 : 0;
    const unsigned contentHeight = occupied ? bottom - top + 1 : 0;
    const std::uint32_t pixelBytes = contentWidth * contentHeight * 4;
    WinshippingPs4RasterHeader header{sequence, WINSHIPPING_PS4_RASTER_MAGIC, WINSHIPPING_PS4_RASTER_VERSION, static_cast<std::uint16_t>(sizeof(WinshippingPs4RasterHeader)), static_cast<std::uint16_t>(viewport.width), static_cast<std::uint16_t>(viewport.height), static_cast<std::uint16_t>(occupied ? left : 0), static_cast<std::uint16_t>(occupied ? top : 0), static_cast<std::uint16_t>(contentWidth), static_cast<std::uint16_t>(contentHeight), WINSHIPPING_PS4_RASTER_FORMAT_RGBA8, contentWidth * 4, pixelBytes, static_cast<std::uint32_t>(sizeof(WinshippingPs4RasterHeader) + pixelBytes), 0};
    candidate_.resize(header.totalBytes);
    std::memcpy(candidate_.data(), &header, sizeof(header));
    for (unsigned y = 0; y < contentHeight; ++y) std::memcpy(candidate_.data() + sizeof(header) + static_cast<std::size_t>(y) * contentWidth * 4, pixels_.data() + static_cast<std::size_t>(top + y) * viewport.width + left, static_cast<std::size_t>(contentWidth) * 4);
    if (winshipping_ps4_validate_raster_frame(candidate_.data(), candidate_.size(), 0, nullptr) != WINSHIPPING_PS4_RASTER_NONE) return false;
    output.swap(candidate_);
    return true;
}

bool buildRasterFrame(std::vector<std::uint8_t>& output, std::uint64_t sequence, OverlayViewport viewport, const std::vector<Overlay::ColoredBox>& boxes, const Vancar::Ui::UiDrawList* overlayUi, const Vancar::Ui::UiDrawList* menuUi) {
    RasterFrameWorkspace workspace;
    return workspace.build(output, sequence, viewport, boxes, overlayUi, menuUi);
}

}
