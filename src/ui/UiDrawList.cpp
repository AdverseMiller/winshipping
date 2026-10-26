#include "ui/UiDrawList.hpp"

#include "ui/BitmapFont.hpp"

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

void filled(const Clip &clip, void *context, UiPixelSink sink, int x, int y, int width,
            int height, std::uint32_t color) {
    const Clip area = intersect(clip, {x, y, saturatedAdd(x, width), saturatedAdd(y, height)});
    for (int row = area.top; row < area.bottom; ++row)
        for (int column = area.left; column < area.right; ++column)
            pixel(area, context, sink, column, row, color);
}

void line(const Clip &clip, void *context, UiPixelSink sink, int x1, int y1, int x2, int y2,
          unsigned thickness, std::uint32_t color) {
    if (!clipLine(clip, x1, y1, x2, y2))
        return;
    const long long dx = std::llabs(static_cast<long long>(x2) - x1);
    const int sx = x1 < x2 ? 1 : -1;
    const long long dy = -std::llabs(static_cast<long long>(y2) - y1);
    const int sy = y1 < y2 ? 1 : -1;
    long long error = dx + dy;
    const int radius = static_cast<int>(std::clamp(thickness, 1U, 64U)) / 2;
    for (;;) {
        filled(clip, context, sink, x1 - radius, y1 - radius, radius * 2 + 1, radius * 2 + 1,
               color);
        if (x1 == x2 && y1 == y2)
            break;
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

void UiDrawList::addText(int x, int y, int width, int height, std::string_view text,
                         std::uint32_t foreground, std::uint32_t background) {
    UiCommand command;
    command.type = UiCommandType::Text;
    command.x = x;
    command.y = y;
    command.width = width;
    command.height = height;
    command.color = foreground;
    command.background = background;
    command.textLength = static_cast<std::uint16_t>(std::min(text.size(), command.text.size()));
    std::memcpy(command.text.data(), text.data(), command.textLength);
    append(command);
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

void rasterizeUi(const UiDrawList &drawList, unsigned width, unsigned height, void *context,
                 UiPixelSink sink) {
    if (!sink || !width || !height || width > static_cast<unsigned>(std::numeric_limits<int>::max()) ||
        height > static_cast<unsigned>(std::numeric_limits<int>::max()))
        return;
    const Clip surface{0, 0, static_cast<int>(width), static_cast<int>(height)};
    Clip clip = surface;
    for (const auto &command : drawList.commands()) {
        switch (command.type) {
        case UiCommandType::Scissor:
            clip = intersect(surface, {command.x, command.y,
                                       saturatedAdd(command.x, command.width),
                                       saturatedAdd(command.y, command.height)});
            break;
        case UiCommandType::FilledRectangle:
            filled(clip, context, sink, command.x, command.y, command.width, command.height,
                   command.color);
            break;
        case UiCommandType::Rectangle:
            if (command.width <= 0 || command.height <= 0)
                break;
            for (unsigned inset = 0; inset < command.thickness; ++inset) {
                const int offset = static_cast<int>(inset);
                if (offset * 2 >= command.width || offset * 2 >= command.height)
                    break;
                const int left = saturatedAdd(command.x, offset);
                const int top = saturatedAdd(command.y, offset);
                const int right = saturatedAdd(command.x, command.width - offset) - 1;
                const int bottom = saturatedAdd(command.y, command.height - offset) - 1;
                line(clip, context, sink, left, top, right, top, 1, command.color);
                line(clip, context, sink, left, bottom, right, bottom, 1, command.color);
                line(clip, context, sink, left, top, left, bottom, 1, command.color);
                line(clip, context, sink, right, top, right, bottom, 1, command.color);
            }
            break;
        case UiCommandType::Line:
            line(clip, context, sink, command.x, command.y, command.x2, command.y2,
                 command.thickness, command.color);
            break;
        case UiCommandType::Text: {
            const Clip textClip = intersect(clip, {command.x, command.y,
                                                   saturatedAdd(command.x, command.width),
                                                   saturatedAdd(command.y, command.height)});
            if ((command.background >> 30U) != 0)
                filled(textClip, context, sink, command.x, command.y, command.width,
                       command.height, command.background);
            if (textClip.left >= textClip.right || textClip.top >= textClip.bottom)
                break;
            int cursor = command.x;
            const int baseline = saturatedAdd(
                command.y, std::max(0, (command.height - BitmapGlyphHeight) / 2));
            constexpr std::uint32_t Shadow = 0xC0000000U;
            for (std::size_t index = 0; index < command.textLength; ++index) {
                if (saturatedAdd(cursor, BitmapGlyphWidth) > textClip.right)
                    break;
                const char character = command.text[index];
                // A one-pixel shadow preserves legibility over saturated color
                // swatches without requiring alpha blending or a textured font.
                for (unsigned row = 0; row < BitmapGlyphHeight; ++row) {
                    const auto bits = bitmapGlyphRow(character, row);
                    for (unsigned column = 0; column < BitmapGlyphWidth; ++column) {
                        if ((bits & (1U << column)) != 0)
                            pixel(textClip, context, sink,
                                  saturatedAdd(cursor + static_cast<int>(column), 1),
                                  saturatedAdd(baseline + static_cast<int>(row), 1), Shadow);
                    }
                }
                for (unsigned row = 0; row < BitmapGlyphHeight; ++row) {
                    const auto bits = bitmapGlyphRow(character, row);
                    for (unsigned column = 0; column < BitmapGlyphWidth; ++column) {
                        if ((bits & (1U << column)) != 0)
                            pixel(textClip, context, sink, cursor + static_cast<int>(column),
                                  saturatedAdd(baseline, static_cast<int>(row)), command.color);
                    }
                }
                cursor = saturatedAdd(cursor, BitmapGlyphAdvance);
            }
            break;
        }
        }
    }
}

} // namespace Vancar::Ui
