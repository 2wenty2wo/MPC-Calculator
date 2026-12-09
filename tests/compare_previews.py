# SPDX-License-Identifier: AGPL-3.0-only
"""Compare decoded calculator previews with the checked-in screen images."""

import os
from pathlib import Path
import shutil

from PIL import Image, ImageChops


ROOT = Path(__file__).resolve().parents[1]
SCREENS = ("", "-shift", "-history", "-error", "-settings", "-power", "-popup", "-grouped",
           "-negative", "-scientific", "-rounding", "-empty-history", "-calculator-shift",
           "-memory-empty", "-memory-set", "-error-root", "-error-overflow", "-splash",
           "-sci", "-sci-shift", "-sci-empty", "-graph", "-graph-help", "-graph-shift", "-graph-table", "-sci-2nd")
SIZE = (320, 240)


def difference(expected, actual):
    size = (max(expected.width, actual.width), max(expected.height, actual.height))
    left = Image.new("RGBA", size, "magenta")
    right = Image.new("RGBA", size, "cyan")
    left.paste(expected, (0, 0))
    right.paste(actual, (0, 0))
    delta = ImageChops.difference(left, right)
    red, green, blue, alpha = delta.split()
    colour = ImageChops.lighter(ImageChops.lighter(red, green), blue)
    changed = ImageChops.lighter(colour, alpha).point(lambda value: 255 if value else 0)
    return Image.composite(Image.new("RGB", size, "red"),
                           right.convert("RGB").point(lambda value: value // 3), changed)


def main():
    update = os.environ.get("UPDATE_GOLDEN") == "1"
    golden = ROOT / "tests/golden"
    build = ROOT / "build"
    failed = False
    if update:
        golden.mkdir(exist_ok=True)
    for suffix in SCREENS:
        name = f"preview-calc{suffix}.png"
        with Image.open(build / name) as source:
            actual = source.convert("RGBA")
        if update:
            if actual.size != SIZE:
                raise SystemExit(f"{name}: expected dimensions {SIZE}, got {actual.size}")
            shutil.copyfile(build / name, golden / name)
            continue
        with Image.open(golden / name) as source:
            expected = source.convert("RGBA")
        if actual.size == expected.size == SIZE and expected.tobytes() == actual.tobytes():
            continue
        failed = True
        diffs = build / "golden-diffs"
        diffs.mkdir(exist_ok=True)
        difference(expected, actual).save(diffs / name)
        print(f"{name} differs from its golden image. Diff saved to {diffs / name}")
    if not failed:
        print(f"Updated {len(SCREENS)} golden images" if update else f"All {len(SCREENS)} golden images match")
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
