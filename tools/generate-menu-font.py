#!/usr/bin/env python3

"""Bake Inter's printable ASCII glyphs for the retained display plane."""

from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


ROOT = Path(__file__).resolve().parents[1]
FONT = ROOT / "assets" / "fonts" / "Inter.ttf"
DESTINATION = ROOT / "src" / "ui" / "MenuFontData.hpp"
FIRST = 32
LAST = 126
WIDTH = 18
HEIGHT = 20


def main() -> None:
    font = ImageFont.truetype(FONT, 16)
    font.set_variation_by_axes([16, 500])
    pixels: list[int] = []
    advances: list[int] = []
    for code in range(FIRST, LAST + 1):
        cell = Image.new("L", (WIDTH, HEIGHT))
        ImageDraw.Draw(cell).text((1, -1), chr(code), font=font, fill=255)
        pixels.extend(cell.get_flattened_data())
        advances.append(min(WIDTH, max(3, round(font.getlength(chr(code))) + 1)))
    lines = ["#pragma once", "", "#include <array>", "#include <cstdint>", "", "namespace Vancar::Ui::MenuFontData {", f"inline constexpr int First = {FIRST};", f"inline constexpr int Last = {LAST};", f"inline constexpr int Width = {WIDTH};", f"inline constexpr int Height = {HEIGHT};", f"inline constexpr std::array<std::uint8_t, {len(advances)}> Advances{{"]
    lines.extend("    " + ", ".join(str(value) for value in advances[index:index + 16]) + "," for index in range(0, len(advances), 16))
    lines.extend(["};", f"inline constexpr std::array<std::uint8_t, {len(pixels)}> Pixels{{"])
    lines.extend("    " + ", ".join(str(value) for value in pixels[index:index + 40]) + "," for index in range(0, len(pixels), 40))
    lines.extend(["};", "}", ""])
    DESTINATION.write_text("\n".join(lines))


if __name__ == "__main__":
    main()
