#!/usr/bin/env python3
"""
Convert a PNG/JPG logo into an RGB565 C header for Arduino_GFX.
Usage:
    python3 scripts/img2rgb565.py assets/fiat_logo.png include/fiat_logo.h 112 112
"""
import sys
from PIL import Image


def rgb_to_565(r: int, g: int, b: int) -> int:
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def main() -> None:
    if len(sys.argv) < 3:
        print("Usage: img2rgb565.py <input_img> <output_h> [width=112] [height=112]")
        sys.exit(1)

    in_path = sys.argv[1]
    out_path = sys.argv[2]
    w = int(sys.argv[3]) if len(sys.argv) > 3 else 112
    h = int(sys.argv[4]) if len(sys.argv) > 4 else 112

    img = Image.open(in_path).convert("RGBA")
    img = img.resize((w, h), Image.Resampling.LANCZOS)

    bg = Image.new("RGBA", (w, h), (0, 0, 0, 255))
    comp = Image.alpha_composite(bg, img).convert("RGB")

    pixels = list(comp.getdata())
    with open(out_path, "w", encoding="utf-8") as f:
        f.write("#pragma once\n#include <cstdint>\n\n")
        f.write(f"constexpr int FIAT_LOGO_W = {w};\n")
        f.write(f"constexpr int FIAT_LOGO_H = {h};\n\n")
        f.write("static const uint16_t FIAT_LOGO_BITMAP[FIAT_LOGO_W * FIAT_LOGO_H] = {\n")
        for idx, (r, g, b) in enumerate(pixels):
            val = rgb_to_565(r, g, b)
            sep = ",\n" if (idx + 1) % 12 == 0 else ", "
            if idx == len(pixels) - 1:
                sep = "\n"
            f.write(f"0x{val:04X}{sep}")
        f.write("};\n")

    print(f"Generated {out_path} ({w}x{h}, {len(pixels) * 2} bytes)")


if __name__ == "__main__":
    main()
