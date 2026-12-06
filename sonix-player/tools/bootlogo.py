#!/usr/bin/env python3
"""
Draws the boot logos: one JPEG per theme and accent, 480x800, into the
packer's assets (etc/boot-logo/<dark|light>-theme-<colour>.jpeg), the files
S11jpeg_display_shell shows while the player boots.

    python3 tools/bootlogo.py --out ../sonix-packer/assets/RS2II/etc/boot-logo
    python3 tools/bootlogo.py --preview "HiFi Oasis" out.png   # one picture to look at

The name comes from src/system/core/brand.h unless --name says otherwise. The
wordmark is set in the interface's own bold face (assets/fonts/bold.otf), so
the logo and the pages match. Needs Pillow only: pip install pillow.

The mark is an oasis at sunset: a sun sitting on the water, three waves
under it, all in the accent colour. Everything is drawn at four times the
size and scaled down, which is what gives the edges their anti-aliasing.
"""
import argparse
import os
import re
import sys

try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:
    sys.exit("needs pillow: pip install pillow")

HERE = os.path.dirname(os.path.abspath(__file__))
PLAYER = os.path.dirname(HERE)

W, H = 480, 800
S = 4  # supersampling

# ACCENT_COLORS in theme.c, in order, then the Oasis pack's own accent, which
# differs between the themes.
ACCENTS = {
    "blue": ("#3584e4", "#3584e4"),
    "orange": ("#ff7800", "#ff7800"),
    "yellow": ("#e5a50a", "#e5a50a"),
    "green": ("#2ec27e", "#2ec27e"),
    "purple": ("#9141ac", "#9141ac"),
    "pink": ("#d56199", "#d56199"),
    "oasis": ("#4f9cf0", "#2f7fd6"),
}

# Backgrounds and text, per theme: the dark logo on black, the way the stock
# logo is, the light one on the Oasis day page.
THEMES = {
    "dark": {"bg": "#000000", "text": "#eef2f7", "dim": "#7f8c9a"},
    "light": {"bg": "#eef3f8", "text": "#1f2a36", "dim": "#8795a5"},
}


def brand_name():
    path = os.path.join(PLAYER, "src", "system", "core", "brand.h")
    with open(path, encoding="utf-8") as f:
        m = re.search(r'#define BRAND_NAME "([^"]+)"', f.read())
    return m.group(1) if m else "HiFi Oasis"


def font(size, bold=True):
    for name in (["bold.otf", "default.otf"] if bold else ["default.otf"]):
        path = os.path.join(PLAYER, "assets", "fonts", name)
        if os.path.exists(path):
            return ImageFont.truetype(path, size)
    return ImageFont.load_default()


def draw_logo(name, theme, accent):
    t = THEMES[theme]
    img = Image.new("RGB", (W * S, H * S), t["bg"])
    d = ImageDraw.Draw(img)

    cx = W * S // 2
    # The mark: a sun on the horizon, the waves under it.
    horizon = 330 * S
    r = 52 * S
    d.pieslice([cx - r, horizon - r, cx + r, horizon + r], 180, 360, fill=accent)
    # A thin gap between the sun and the water, so the sun reads as sitting
    # on it rather than melting into it.
    d.rectangle([cx - r - 2 * S, horizon - 7 * S, cx + r + 2 * S, horizon + 1 * S], fill=t["bg"])
    stroke = 9 * S
    for i, half in enumerate((96, 70, 44)):
        # Three bars of water under the sun, each shorter than the one above:
        # pills, so the ends are round and the lines crisp.
        y = horizon + (10 + i * 26) * S
        d.rounded_rectangle([cx - half * S, y, cx + half * S, y + stroke], radius=stroke // 2, fill=accent)

    # The wordmark.
    f = font(50 * S)
    tw = d.textlength(name, font=f)
    d.text((cx - tw / 2, 462 * S), name, font=f, fill=t["text"])

    # The attribution, quiet and small.
    f2 = font(17 * S, bold=False)
    line = "built on Sonix Player"
    tw2 = d.textlength(line, font=f2)
    d.text((cx - tw2 / 2, 742 * S), line, font=f2, fill=t["dim"])

    return img.resize((W, H), Image.LANCZOS)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", help="folder for the fourteen JPEGs")
    ap.add_argument("--name", help="the wordmark, instead of brand.h's")
    ap.add_argument("--preview", nargs=2, metavar=("NAME", "PNG"), help="one dark Oasis picture with NAME")
    args = ap.parse_args()

    if args.preview:
        name, png = args.preview
        draw_logo(name, "dark", ACCENTS["oasis"][0]).save(png)
        print("wrote", png)
        return

    name = args.name or brand_name()
    out = args.out or os.path.join(PLAYER, "..", "sonix-packer", "assets", "RS2II", "etc", "boot-logo")
    os.makedirs(out, exist_ok=True)
    for theme, idx in (("dark", 0), ("light", 1)):
        for colour, pair in ACCENTS.items():
            path = os.path.join(out, f"{theme}-theme-{colour}.jpeg")
            draw_logo(name, theme, pair[idx]).save(path, "JPEG", quality=92, subsampling=0)
            print("wrote", path)


if __name__ == "__main__":
    main()
