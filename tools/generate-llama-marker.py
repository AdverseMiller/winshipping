#!/usr/bin/env python3

"""Render the original SVG marker into a small embedded A2R10G10B10 palette."""

from io import BytesIO
from pathlib import Path
import subprocess

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "assets" / "llama-marker.svg"
DESTINATION = ROOT / "src" / "ui" / "LlamaMarkerData.hpp"
WIDTH = 36
HEIGHT = 42


def packed_color(red: int, green: int, blue: int) -> int:
    expand = lambda channel: (channel * 1023 + 127) // 255
    return (expand(red) << 20) | (expand(green) << 10) | expand(blue)


def main() -> None:
    png = subprocess.run(["rsvg-convert", "-w", str(WIDTH), "-h", str(HEIGHT), str(SOURCE)], check=True, stdout=subprocess.PIPE).stdout
    image = Image.open(BytesIO(png)).convert("RGBA")
    rgba_pixels = list(image.get_flattened_data())
    rgb = Image.new("RGB", image.size)
    rgb.putdata([(red, green, blue) if alpha else (0, 0, 0) for red, green, blue, alpha in rgba_pixels])
    quantized = rgb.quantize(colors=64, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    palette_bytes = quantized.getpalette()
    palette = [packed_color(*palette_bytes[index * 3:index * 3 + 3]) for index in range(64)]
    pixels = [((alpha * 3 + 127) // 255) << 6 | color for (*_, alpha), color in zip(rgba_pixels, quantized.get_flattened_data())]
    lines = ["#pragma once", "", "#include <array>", "#include <cstdint>", "", "namespace Vancar::Ui::LlamaMarkerData {", f"inline constexpr int Width = {WIDTH};", f"inline constexpr int Height = {HEIGHT};", "inline constexpr std::array<std::uint32_t, 64> Palette{" ]
    lines.extend("    " + ", ".join(f"0x{value:08X}U" for value in palette[start:start + 8]) + "," for start in range(0, 64, 8))
    lines.extend(["};", f"inline constexpr std::array<std::uint8_t, {len(pixels)}> Pixels{{"])
    lines.extend("    " + ", ".join(f"0x{value:02X}U" for value in pixels[start:start + WIDTH]) + "," for start in range(0, len(pixels), WIDTH))
    lines.extend(["};", "}", ""])
    DESTINATION.write_text("\n".join(lines))


if __name__ == "__main__":
    main()
