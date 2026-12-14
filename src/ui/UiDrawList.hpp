#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

namespace Vancar::Ui {

enum class UiCommandType : std::uint8_t {
    Scissor,
    Rectangle,
    FilledRectangle,
    Line,
    Text,
    LlamaMarker,
    Bitmap,
    RoundedRectangle,
    Circle,
};

struct UiBitmap {
    unsigned width{};
    unsigned height{};
    std::vector<std::uint32_t> pixels;
};

struct UiCommand {
    UiCommandType type{};
    int x{}, y{}, width{}, height{};
    int x2{}, y2{};
    unsigned thickness{1};
    std::uint32_t color{};
    std::uint32_t background{};
    // Opaque surface color for full-coverage text antialiasing without filling the text rectangle.
    std::uint32_t textBackdrop{};
    std::array<char, 192> text{};
    std::uint16_t textLength{};
    std::shared_ptr<const UiBitmap> bitmap;
};

class UiDrawList {
  public:
    UiDrawList();

    void clear();
    void appendFrom(const UiDrawList& other);
    void addScissor(int x, int y, int width, int height);
    void addRectangle(int x, int y, int width, int height, unsigned thickness,
                      std::uint32_t color);
    void addFilledRectangle(int x, int y, int width, int height, std::uint32_t color);
    void addRoundedRectangle(int x, int y, int width, int height, unsigned radius, std::uint32_t color);
    void addLine(int x1, int y1, int x2, int y2, unsigned thickness, std::uint32_t color);
    void addCircle(int centerX, int centerY, unsigned radius, unsigned thickness, std::uint32_t color);
    void addText(int x, int y, int width, int height, std::string_view text, std::uint32_t foreground, std::uint32_t background = 0, std::uint32_t textBackdrop = 0);
    void addLlamaMarker(int tipX, int tipY);
    void addBitmap(int x, int y, std::shared_ptr<const UiBitmap> bitmap);

    bool empty() const;
    const std::vector<UiCommand> &commands() const;
    std::uint64_t revision() const;

  private:
    void append(UiCommand command);

    std::vector<UiCommand> commands_;
    std::uint64_t revision_{1};
};

using UiPixelSink = void (*)(void *context, int x, int y, std::uint32_t color);
using UiSpanSink = void (*)(void *context, int x, int y, unsigned length, std::uint32_t color);

// All geometry is clipped first to the most recent scissor and then to the
// destination dimensions. Colors use the same A2R10G10B10 representation as
// the retained game-overlay raster sink.
void rasterizeUi(const UiDrawList &drawList, unsigned width, unsigned height, void *context,
                 UiPixelSink sink);
void rasterizeUiWithSpans(const UiDrawList &drawList, unsigned width, unsigned height, void *context, UiPixelSink pixelSink, UiSpanSink spanSink);

} // namespace Vancar::Ui
