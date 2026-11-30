# Needs Michroma OFL at build/fonts/Michroma-Regular.ttf (github.com/google/fonts ofl/michroma); not part of the build.
"""Compose splash, SampleBoot and MP Selector art from the device PNG + Michroma lockup."""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
SPLASH = ROOT / "assets/splash"
RED = (0xE6, 0x24, 0x3C)
FONT = ROOT / "build/fonts/Michroma-Regular.ttf"
SCALE = 5  # sources are 5x the 320x240 screen; stroke widths are given in screen px

device = Image.open(SPLASH / "device.png").convert("RGBA")
device = device.crop(device.getchannel("A").getbbox())


def tracked_width(text, font, track):
    return sum(font.getlength(c) for c in text) + track * (len(text) - 1)


def draw_tracked(draw, x, y, text, font, track, stroke):
    for c in text:
        draw.text((x, y), c, font=font, fill=RED, stroke_width=stroke, stroke_fill=RED)
        x += font.getlength(c) + track + 2 * stroke


def lockup(width):
    """'MPC' over 'CALCULATOR', both spanning `width` px, MPC thicker."""
    def fit(text, stroke):
        size = 10
        while True:
            f = ImageFont.truetype(FONT, size + 1)
            if tracked_width(text, f, 0.05 * (size + 1) + 2 * stroke) + 2 * stroke > width:
                return ImageFont.truetype(FONT, size), 0.05 * size
            size += 1
    mpc_stroke, calc_stroke = round(2.4 * SCALE), round(0.6 * SCALE)
    mpc, mpc_track = fit("MPC", mpc_stroke)
    calc, calc_track = fit("CALCULATOR", calc_stroke)
    gap = int(mpc.size * 0.18)
    mpc_box = mpc.getbbox("MPC")
    calc_box = calc.getbbox("CALCULATOR")
    h = (mpc_box[3] - mpc_box[1]) + gap + (calc_box[3] - calc_box[1]) + 2 * (mpc_stroke + calc_stroke)
    img = Image.new("RGBA", (width, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    y = mpc_stroke - mpc_box[1]
    draw_tracked(d, mpc_stroke, y, "MPC", mpc, mpc_track, mpc_stroke)
    y = mpc_stroke + (mpc_box[3] - mpc_box[1]) + mpc_stroke + gap + calc_stroke - calc_box[1]
    draw_tracked(d, calc_stroke, y, "CALCULATOR", calc, calc_track, calc_stroke)
    return img.crop(img.getchannel("A").getbbox())


def scaled(img, height):
    return img.resize((round(img.width * height / img.height), height), Image.Resampling.LANCZOS)


def banner(canvas, top, bottom, margin):
    """Device left, lockup right, vertically centred in [top, bottom)."""
    band = bottom - top
    dev = scaled(device, band)
    text = lockup(canvas.width - dev.width - 3 * margin)
    x_text = dev.width + 2 * margin
    group_w = x_text + text.width - margin
    x0 = (canvas.width - group_w) // 2
    canvas.alpha_composite(dev, (x0, top))
    canvas.alpha_composite(text, (x0 + x_text - margin, top + (band - text.height) // 2))
    return canvas


W, H = 320 * SCALE, 240 * SCALE
splash = banner(Image.new("RGBA", (W, H), "black"), int(H * 0.17), int(H * 0.83), int(W * 0.035))
sampleboot = banner(Image.new("RGBA", (W, H), "black"), int(H * 0.25), int(H * 0.75), int(W * 0.035))
side = int(max(device.size) * 1.08)
icon = Image.new("RGBA", (side, side), "black")
icon.alpha_composite(device, ((side - device.width) // 2, (side - device.height) // 2))

splash.convert("RGB").save(SPLASH / "splash4-3.png")
sampleboot.convert("RGB").save(SPLASH / "sampleboot4-3.png")
icon.convert("RGB").save(SPLASH / "splash1-1.png")
