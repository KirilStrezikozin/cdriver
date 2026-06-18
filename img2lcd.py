#!/usr/bin/env python3
"""
Convert an image to the LCD's framebuffer format and upload it.

The strezlcd block device is a raw 160x128 RGB565 framebuffer, 40960 bytes,
row-major, big-endian per pixel (high byte first) ST7735R expects.

Usage:
    sudo ./img2lcd.py photo.jpg /dev/strezlcd
"""
import sys
from PIL import Image, ImageOps

WIDTH, HEIGHT = 160, 128


def to_buffer(img: Image.Image) -> bytes:
    # Fit the image to the panel, padding with black, then center it.
    img = ImageOps.pad(img.convert("RGB"), (WIDTH, HEIGHT), color=(0, 0, 0))
    out = bytearray(WIDTH * HEIGHT * 2)
    px = img.load()
    i = 0
    for y in range(HEIGHT):
        for x in range(WIDTH):
            r, g, b = px[x, y]
            v = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
            # big-endian: high byte first
            out[i] = (v >> 8) & 0xFF
            out[i + 1] = v & 0xFF
            i += 2
    return bytes(out)


def main() -> int:
    if len(sys.argv) != 3:
        print("Usage:\nsudo ./img2lcd.py photo.jpg /dev/strezlcd")
        return 2
    src, dst = sys.argv[1], sys.argv[2]
    data = to_buffer(Image.open(src))
    with open(dst, "wb") as f:
        f.write(data)
    print(f"wrote {len(data)} bytes ({WIDTH}x{HEIGHT} RGB565) to {dst}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
