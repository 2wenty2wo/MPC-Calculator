# SPDX-License-Identifier: AGPL-3.0-only
"""Build the embedded splash and launcher artwork from the original PNGs."""

from io import BytesIO
from pathlib import Path
import struct
import sys

from PIL import Image


def resized(root, name, size):
    with Image.open(root / "assets/splash" / name) as source:
        return source.convert("RGB").resize(size, Image.Resampling.LANCZOS)


def png_bytes(image):
    with BytesIO() as output:
        image.save(output, format="PNG")
        return output.getvalue()


def splash_png(root):
    return png_bytes(resized(root, "splash4-3.png", (320, 240)))


def sampleboot_png(root):
    return png_bytes(resized(root, "sampleboot4-3.png", (320, 240)))


def selector_art(root):
    image = resized(root, "splash1-1.png", (96, 96))
    rgb = image.tobytes()
    words = [(red >> 3) << 11 | (green >> 2) << 5 | (blue >> 3)
             for red, green, blue in zip(rgb[0::3], rgb[1::3], rgb[2::3])]
    return png_bytes(image), struct.pack(f"<{len(words)}H", *words)


if __name__ == "__main__":
    destination = Path(sys.argv[1])
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_bytes(splash_png(Path(__file__).resolve().parents[1]))
