#include "ui/UiDrawList.hpp"

#include "ui/BitmapFont.hpp"
#include "ui/LlamaMarkerData.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace Vancar::Ui {
namespace {

struct Clip {
    int left{}, top{}, right{}, bottom{};
};

Clip intersect(Clip left, Clip right) {
    return {std::max(left.left, right.left), std::max(left.top, right.top),
            std::min(left.right, right.right), std::min(left.bottom, right.bottom)};
}

bool contains(const Clip &clip, int x, int y) {
    return x >= clip.left && y >= clip.top && x < clip.right && y < clip.bottom;
}

int saturatedAdd(int value, int positive) {
    const auto result = static_cast<long long>(value) + std::max(positive, 0);
    return static_cast<int>(std::clamp(result, static_cast<long long>(std::numeric_limits<int>::min()),
                                       static_cast<long long>(std::numeric_limits<int>::max())));
}

bool clipLine(const Clip &clip, int &x1, int &y1, int &x2, int &y2) {
    if (clip.left >= clip.right || clip.top >= clip.bottom)
        return false;
    double start = 0.0;
    double finish = 1.0;
    const double dx = static_cast<double>(x2) - x1;
    const double dy = static_cast<double>(y2) - y1;
    const auto boundary = [&](double p, double q) {
        if (p == 0.0)
            return q >= 0.0;
        const double ratio = q / p;
        if (p < 0.0) {
            if (ratio > finish) return false;
            start = std::max(start, ratio);
        } else {
            if (ratio < start) return false;
            finish = std::min(finish, ratio);
        }
        return true;
    };
    if (!boundary(-dx, static_cast<double>(x1) - clip.left) ||
        !boundary(dx, static_cast<double>(clip.right - 1) - x1) ||
        !boundary(-dy, static_cast<double>(y1) - clip.top) ||
        !boundary(dy, static_cast<double>(clip.bottom - 1) - y1))
        return false;
    const double originalX = x1;
    const double originalY = y1;
    x2 = static_cast<int>(std::lround(originalX + finish * dx));
    y2 = static_cast<int>(std::lround(originalY + finish * dy));
    x1 = static_cast<int>(std::lround(originalX + start * dx));
    y1 = static_cast<int>(std::lround(originalY + start * dy));
    return true;
}

void pixel(const Clip &clip, void *context, UiPixelSink sink, int x, int y,
           std::uint32_t color) {
    if ((color >> 30U) != 0 && contains(clip, x, y))
        sink(context, x, y, color);
}

std::uint32_t blendText(std::uint32_t foreground, std::uint32_t background, std::uint8_t alpha) {
    const auto channel = [alpha](std::uint32_t front, std::uint32_t back) { return (front * alpha + back * (255U - alpha) + 127U) / 255U; };
    const std::uint32_t red = channel((foreground >> 20U) & 1023U, (background >> 20U) & 1023U);
    const std::uint32_t green = channel((foreground >> 10U) & 1023U, (background >> 10U) & 1023U);
    const std::uint32_t blue = channel(foreground & 1023U, background & 1023U);
    return 0xC0000000U | (red << 20U) | (green << 10U) | blue;
}

void filled(const Clip &clip, void *context, UiPixelSink sink, UiSpanSink spanSink, int x, int y, int width, int height, std::uint32_t color) {
    const Clip area = intersect(clip, {x, y, saturatedAdd(x, width), saturatedAdd(y, height)});
    if (area.left >= area.right || area.top >= area.bottom) return;
    if (spanSink) {
        if ((color >> 30U) == 0) return;
        for (int row = area.top; row < area.bottom; ++row) spanSink(context, area.left, row, static_cast<unsigned>(area.right - area.left), color);
        return;
    }
    for (int row = area.top; row < area.bottom; ++row) {
        for (int column = area.left; column < area.right; ++column) pixel(area, context, sink, column, row, color);
    }
}

void line(const Clip &clip, void *context, UiPixelSink sink, UiSpanSink spanSink, int x1, int y1, int x2, int y2, unsigned thickness, std::uint32_t color) {
    if (!clipLine(clip, x1, y1, x2, y2)) return;
    const long long dx = std::llabs(static_cast<long long>(x2) - x1);
    const int sx = x1 < x2 ? 1 : -1;
    const long long dy = -std::llabs(static_cast<long long>(y2) - y1);
    const int sy = y1 < y2 ? 1 : -1;
    long long error = dx + dy;
    const int radius = static_cast<int>(std::clamp(thickness, 1U, 64U)) / 2;
    for (;;) {
        filled(clip, context, sink, spanSink, x1 - radius, y1 - radius, radius * 2 + 1, radius * 2 + 1, color);
        if (x1 == x2 && y1 == y2) break;
        const long long twice = error * 2;
        if (twice >= dy) {
            error += dy;
            x1 += sx;
        }
        if (twice <= dx) {
            error += dx;
            y1 += sy;
        }
    }
}

} // namespace

UiDrawList::UiDrawList() {
    commands_.reserve(256);
}

void UiDrawList::clear() {
    commands_.clear();
    ++revision_;
}

void UiDrawList::appendFrom(const UiDrawList& other) {
    if (&other == this || other.commands_.empty()) return;
    commands_.insert(commands_.end(), other.commands_.begin(), other.commands_.end());
    ++revision_;
}

void UiDrawList::append(UiCommand command) {
    commands_.push_back(command);
    ++revision_;
}

void UiDrawList::addScissor(int x, int y, int width, int height) {
    UiCommand command;
    command.type = UiCommandType::Scissor;
    command.x = x;
    command.y = y;
    command.width = width;
    command.height = height;
    append(command);
}

void UiDrawList::addRectangle(int x, int y, int width, int height, unsigned thickness,
                              std::uint32_t color) {
    UiCommand command;
    command.type = UiCommandType::Rectangle;
    command.x = x;
    command.y = y;
    command.width = width;
    command.height = height;
    command.thickness = std::clamp(thickness, 1U, 64U);
    command.color = color;
    append(command);
}

void UiDrawList::addFilledRectangle(int x, int y, int width, int height, std::uint32_t color) {
    UiCommand command;
    command.type = UiCommandType::FilledRectangle;
    command.x = x;
    command.y = y;
    command.width = width;
    command.height = height;
    command.color = color;
    append(command);
}

void UiDrawList::addRoundedRectangle(int x, int y, int width, int height, unsigned radius, std::uint32_t color) {
    UiCommand command;
    command.type = UiCommandType::RoundedRectangle;
    command.x = x;
    command.y = y;
    command.width = width;
    command.height = height;
    command.thickness = std::min(radius, 64U);
    command.color = color;
    append(command);
}

void UiDrawList::addLine(int x1, int y1, int x2, int y2, unsigned thickness,
                         std::uint32_t color) {
    UiCommand command;
    command.type = UiCommandType::Line;
    command.x = x1;
    command.y = y1;
    command.x2 = x2;
    command.y2 = y2;
    command.thickness = std::clamp(thickness, 1U, 64U);
    command.color = color;
    append(command);
}

void UiDrawList::addCircle(int centerX, int centerY, unsigned radius, unsigned thickness, std::uint32_t color) {
    UiCommand command;
    command.type = UiCommandType::Circle;
    command.x = centerX;
    command.y = centerY;
    command.width = static_cast<int>(std::min(radius, static_cast<unsigned>(std::numeric_limits<int>::max() / 4)));
    command.thickness = std::clamp(thickness, 1U, 8U);
    command.color = color;
    append(command);
}

void UiDrawList::addText(int x, int y, int width, int height, std::string_view text, std::uint32_t foreground, std::uint32_t background, std::uint32_t textBackdrop) {
    UiCommand command;
    command.type = UiCommandType::Text;
    command.x = x;
    command.y = y;
    command.width = width;
    command.height = height;
    command.color = foreground;
    command.background = background;
    command.textBackdrop = textBackdrop;
    command.textLength = static_cast<std::uint16_t>(std::min(text.size(), command.text.size()));
    std::memcpy(command.text.data(), text.data(), command.textLength);
    append(command);
}

void UiDrawList::addLlamaMarker(int tipX, int tipY) {
    UiCommand command;
    command.type = UiCommandType::LlamaMarker;
    command.x = tipX - LlamaMarkerData::Width / 2;
    command.y = tipY - LlamaMarkerData::Height + 1;
    append(command);
}

void UiDrawList::addBitmap(int x, int y, std::shared_ptr<const UiBitmap> bitmap) {
    if (!bitmap || bitmap->pixels.size() != static_cast<std::size_t>(bitmap->width) * bitmap->height) return;
    UiCommand command;
    command.type = UiCommandType::Bitmap;
    command.x = x;
    command.y = y;
    command.bitmap = std::move(bitmap);
    append(std::move(command));
}

bool UiDrawList::empty() const {
    return commands_.empty();
}

const std::vector<UiCommand> &UiDrawList::commands() const {
    return commands_;
}

std::uint64_t UiDrawList::revision() const {
    return revision_;
}

void rasterizeUiWithSpans(const UiDrawList &drawList, unsigned width, unsigned height, void *context, UiPixelSink sink, UiSpanSink spanSink) {
    if (!sink || !width || !height || width > static_cast<unsigned>(std::numeric_limits<int>::max()) || height > static_cast<unsigned>(std::numeric_limits<int>::max())) return;
    const Clip surface{0, 0, static_cast<int>(width), static_cast<int>(height)};
    Clip clip = surface;
    for (const auto &command : drawList.commands()) {
        switch (command.type) {
        case UiCommandType::Scissor:
            clip = intersect(surface, {command.x, command.y, saturatedAdd(command.x, command.width), saturatedAdd(command.y, command.height)});
            break;
        case UiCommandType::FilledRectangle:
            filled(clip, context, sink, spanSink, command.x, command.y, command.width, command.height, command.color);
            break;
        case UiCommandType::RoundedRectangle: {
            const Clip area = intersect(clip, {command.x, command.y, saturatedAdd(command.x, command.width), saturatedAdd(command.y, command.height)});
            const int radius = static_cast<int>(std::min<unsigned>(command.thickness, static_cast<unsigned>(std::max(0, std::min(command.width, command.height) / 2))));
            for (int y = area.top; y < area.bottom; ++y) {
                if (spanSink && (command.color >> 30U) != 0) {
                    const auto containsRounded = [&](int x) {
                        const int cornerX = x < command.x + radius ? command.x + radius : x >= command.x + command.width - radius ? command.x + command.width - radius - 1 : x;
                        const int cornerY = y < command.y + radius ? command.y + radius : y >= command.y + command.height - radius ? command.y + command.height - radius - 1 : y;
                        const int dx = x - cornerX;
                        const int dy = y - cornerY;
                        return dx * dx + dy * dy <= radius * radius;
                    };
                    int left = area.left;
                    int right = area.right;
                    while (left < right && !containsRounded(left)) ++left;
                    while (right > left && !containsRounded(right - 1)) --right;
                    if (left < right) spanSink(context, left, y, static_cast<unsigned>(right - left), command.color);
                } else if (!spanSink) {
                    for (int x = area.left; x < area.right; ++x) {
                        const int cornerX = x < command.x + radius ? command.x + radius : x >= command.x + command.width - radius ? command.x + command.width - radius - 1 : x;
                        const int cornerY = y < command.y + radius ? command.y + radius : y >= command.y + command.height - radius ? command.y + command.height - radius - 1 : y;
                        const int dx = x - cornerX;
                        const int dy = y - cornerY;
                        if (dx * dx + dy * dy <= radius * radius) pixel(area, context, sink, x, y, command.color);
                    }
                }
            }
            break;
        }
        case UiCommandType::Rectangle:
            if (command.width <= 0 || command.height <= 0) break;
            for (unsigned inset = 0; inset < command.thickness; ++inset) {
                const int offset = static_cast<int>(inset);
                if (offset * 2 >= command.width || offset * 2 >= command.height) break;
                const int left = saturatedAdd(command.x, offset);
                const int top = saturatedAdd(command.y, offset);
                const int right = saturatedAdd(command.x, command.width - offset) - 1;
                const int bottom = saturatedAdd(command.y, command.height - offset) - 1;
                line(clip, context, sink, spanSink, left, top, right, top, 1, command.color);
                line(clip, context, sink, spanSink, left, bottom, right, bottom, 1, command.color);
                line(clip, context, sink, spanSink, left, top, left, bottom, 1, command.color);
                line(clip, context, sink, spanSink, right, top, right, bottom, 1, command.color);
            }
            break;
        case UiCommandType::Line:
            line(clip, context, sink, spanSink, command.x, command.y, command.x2, command.y2, command.thickness, command.color);
            break;
        case UiCommandType::Circle: {
            for (unsigned inset = 0; inset < command.thickness && static_cast<int>(inset) < command.width; ++inset) {
                int x = command.width - static_cast<int>(inset);
                int y = 0;
                int decision = 1 - x;
                while (x >= y) {
                    pixel(clip, context, sink, command.x + x, command.y + y, command.color);
                    pixel(clip, context, sink, command.x + y, command.y + x, command.color);
                    pixel(clip, context, sink, command.x - y, command.y + x, command.color);
                    pixel(clip, context, sink, command.x - x, command.y + y, command.color);
                    pixel(clip, context, sink, command.x - x, command.y - y, command.color);
                    pixel(clip, context, sink, command.x - y, command.y - x, command.color);
                    pixel(clip, context, sink, command.x + y, command.y - x, command.color);
                    pixel(clip, context, sink, command.x + x, command.y - y, command.color);
                    ++y;
                    if (decision < 0) decision += 2 * y + 1;
                    else {
                        --x;
                        decision += 2 * (y - x) + 1;
                    }
                }
            }
            break;
        }
        case UiCommandType::Text: {
            const Clip textClip = intersect(clip, {command.x, command.y, saturatedAdd(command.x, command.width), saturatedAdd(command.y, command.height)});
            if ((command.background >> 30U) != 0) filled(textClip, context, sink, spanSink, command.x, command.y, command.width, command.height, command.background);
            if (textClip.left >= textClip.right || textClip.top >= textClip.bottom) break;
            const std::uint32_t backdrop = command.textBackdrop ? command.textBackdrop : command.background;
            const bool blendBackdrop = (backdrop >> 30U) == 3U;
            int cursor = command.x;
            const int baseline = saturatedAdd(command.y, std::max(0, (command.height - BitmapGlyphHeight) / 2));
            for (std::size_t index = 0; index < command.textLength; ++index) {
                const char character = command.text[index];
                const int advance = bitmapGlyphAdvance(character);
                if (saturatedAdd(cursor, advance) > textClip.right) break;
                for (unsigned row = 0; row < BitmapGlyphHeight; ++row) {
                    for (int column = 0; column < advance; ++column) {
                        const std::uint8_t alpha = bitmapGlyphAlpha(character, row, static_cast<unsigned>(column));
                        if (alpha == 0) continue;
                        const std::uint32_t opacity = (static_cast<std::uint32_t>(alpha) * 3U + 127U) / 255U;
                        const std::uint32_t ink = blendBackdrop ? blendText(command.color, backdrop, alpha) : (command.color & 0x3FFFFFFFU) | (opacity << 30U);
                        if ((ink >> 30U) != 0) pixel(textClip, context, sink, cursor + column, saturatedAdd(baseline, static_cast<int>(row)), ink);
                    }
                }
                cursor = saturatedAdd(cursor, advance);
            }
            break;
        }
        case UiCommandType::LlamaMarker: {
            const Clip markerClip = intersect(clip, {command.x, command.y, saturatedAdd(command.x, LlamaMarkerData::Width), saturatedAdd(command.y, LlamaMarkerData::Height)});
            for (int y = markerClip.top; y < markerClip.bottom; ++y) {
                for (int x = markerClip.left; x < markerClip.right; ++x) {
                    const std::uint8_t encoded = LlamaMarkerData::Pixels[static_cast<std::size_t>(y - command.y) * LlamaMarkerData::Width + static_cast<std::size_t>(x - command.x)];
                    if ((encoded >> 6U) == 0) continue;
                    sink(context, x, y, (static_cast<std::uint32_t>(encoded >> 6U) << 30U) | LlamaMarkerData::Palette[encoded & 63U]);
                }
            }
            break;
        }
        case UiCommandType::Bitmap: {
            if (!command.bitmap) break;
            const Clip bitmapClip = intersect(clip, {command.x, command.y, saturatedAdd(command.x, static_cast<int>(command.bitmap->width)), saturatedAdd(command.y, static_cast<int>(command.bitmap->height))});
            for (int y = bitmapClip.top; y < bitmapClip.bottom; ++y) {
                for (int x = bitmapClip.left; x < bitmapClip.right; ++x) {
                    const std::uint32_t value = command.bitmap->pixels[static_cast<std::size_t>(y - command.y) * command.bitmap->width + static_cast<std::size_t>(x - command.x)];
                    if ((value >> 30U) != 0) sink(context, x, y, value);
                }
            }
            break;
        }
        }
    }
}

void rasterizeUi(const UiDrawList &drawList, unsigned width, unsigned height, void *context, UiPixelSink sink) {
    rasterizeUiWithSpans(drawList, width, height, context, sink, nullptr);
}

} // namespace Vancar::Ui
