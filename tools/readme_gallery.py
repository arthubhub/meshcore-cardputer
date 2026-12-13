#!/usr/bin/env python3
"""README visuals from the simulator's screenshots: each screen in a Cardputer-like frame, with its theme.

    make -C app/sim readme-images        # runs scenarios/readme_*.txt, copies the PNGs to docs/images/
    python3 tools/readme_gallery.py      # writes the composed images next to them

Written for each language (en, fr), with a transparent background (GitHub light and dark modes):
    gallery_<lang>.png      nine screens, three by three, each in another theme
    themes_<lang>.png       the home screen in every theme, fanned out
    firststart_<lang>.png   the first-start setup and the tour of the keys
    tracer_<lang>.png       the live packet tracer
    chat_<lang>.png         a conversation (reactions, meeting point)
    route_<lang>.png        the route of a message on the map

The screenshots stay pixel-exact: scaled back to the 240x135 screen, then up by whole pixels (nearest neighbour).
"""
import argparse
import math
import os
import re
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
IMAGES = os.path.join(ROOT, "docs", "images")
FONTS = "/usr/share/fonts/truetype/noto"
SCREEN = (240, 135)

BODY = (238, 236, 230)        # the Cardputer's light plastic around its screen
BODY_EDGE = (200, 197, 190)
GLASS = (22, 24, 28)
PILL = (26, 30, 38)
PILL_TEXT = (240, 244, 248)

# The accent of each theme (its chip next to the caption)
THEME_COLOUR = {
    "dark": (0, 190, 255), "light": (0, 82, 152), "highcontrast": (255, 255, 0), "night": (255, 0, 0),
    "amber": (255, 175, 0), "forest": (60, 140, 60), "ocean": (0, 200, 170), "contrast": (255, 255, 0),
}
THEME_NAME = {
    "en": {"dark": "Dark", "light": "Light", "highcontrast": "High contrast", "contrast": "High contrast", "night": "Night",
           "amber": "Amber", "forest": "Forest (SD)", "ocean": "Ocean (SD)"},
    "fr": {"dark": "Sombre", "light": "Clair", "highcontrast": "Contrasté", "contrast": "Contrasté", "night": "Nuit",
           "amber": "Ambre", "forest": "Forest (SD)", "ocean": "Ocean (SD)"},
}
SCREEN_NAME = {
    "en": {"home": "Home", "chat": "Channel chat", "flow": "Packet tracer", "compass": "Compass", "route": "Message route",
           "nearby": "Repeaters in range", "settings": "Settings", "setup": "First start", "tour": "Tour of the keys"},
    "fr": {"home": "Accueil", "chat": "Discussion", "flow": "Traceur radio", "compass": "Boussole", "route": "Trajet d'un message",
           "nearby": "Routeurs à portée", "settings": "Réglages", "setup": "Premier démarrage", "tour": "Visite des touches"},
}


def font(name, size):
    path = os.path.join(FONTS, name)
    if not os.path.exists(path):
        sys.exit(f"missing font {path} (fonts-noto)")
    return ImageFont.truetype(path, size)


def load(path, scale):
    if not os.path.exists(path):
        sys.exit(f"missing screenshot {path}: run `make -C app/sim readme-images` first")
    img = Image.open(path).convert("RGB").resize(SCREEN, Image.NEAREST)   # one pixel per screen pixel
    return img.resize((SCREEN[0] * scale, SCREEN[1] * scale), Image.NEAREST)


def rounded_mask(size, radius, ss=4):
    """An anti-aliased rounded rectangle (drawn bigger, then reduced)."""
    big = Image.new("L", (size[0] * ss, size[1] * ss), 0)
    ImageDraw.Draw(big).rounded_rectangle([0, 0, big.width - 1, big.height - 1], radius=radius * ss, fill=255)
    return big.resize(size, Image.LANCZOS)


def card(shot, pad=16, radius=26):
    """The screenshot set in a light bezel, with a soft shadow, on transparency."""
    w, h = shot.width + 2 * pad, shot.height + 2 * pad
    margin = 28                                   # room for the shadow
    out = Image.new("RGBA", (w + 2 * margin, h + 2 * margin), (0, 0, 0, 0))
    shadow = Image.new("RGBA", out.size, (0, 0, 0, 0))
    shadow.paste((0, 0, 0, 110), (margin + 4, margin + 10), rounded_mask((w, h), radius))
    out = Image.alpha_composite(out, shadow.filter(ImageFilter.GaussianBlur(14)))
    body = Image.new("RGBA", (w, h), BODY + (255,))
    edge = ImageDraw.Draw(body)
    edge.rounded_rectangle([0, 0, w - 1, h - 1], radius=radius, outline=BODY_EDGE, width=2)
    glass = Image.new("RGBA", (shot.width + 8, shot.height + 8), GLASS + (255,))
    body.paste(glass, (pad - 4, pad - 4), rounded_mask(glass.size, 6))
    body.paste(shot, (pad, pad))
    out.paste(body, (margin, margin), rounded_mask((w, h), radius))
    return out


def pill(text, colour, f):
    """A dark caption with the theme's colour dot."""
    d = ImageDraw.Draw(Image.new("RGB", (1, 1)))
    tw = int(d.textlength(text, font=f))
    h = f.size + 18
    w = tw + h + 22
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    img.paste(PILL + (235,), (0, 0), rounded_mask((w, h), h // 2))
    dd = ImageDraw.Draw(img)
    r = f.size // 3
    cx, cy = h // 2 + 2, h // 2
    dd.ellipse([cx - r, cy - r, cx + r, cy + r], fill=colour, outline=(255, 255, 255), width=2)
    dd.text((h + 4, (h - f.size) // 2 - 3), text, font=f, fill=PILL_TEXT)
    return img


def parts(filename):
    """readme_en_g3_flow_ocean.png -> ("flow", "ocean")"""
    stem = os.path.splitext(filename)[0].split("_")
    return stem[3], stem[-1]                     # theme shots (readme_en_t3_highcontrast) have no screen name


def captioned(lang, path, scale, f):
    screen, theme = parts(os.path.basename(path))
    c = card(load(path, scale))
    label = f"{SCREEN_NAME[lang][screen]}  ·  {THEME_NAME[lang][theme]}"
    p = pill(label, THEME_COLOUR[theme], f)
    out = Image.new("RGBA", (max(c.width, p.width), c.height + p.height - 6), (0, 0, 0, 0))
    out.alpha_composite(c, ((out.width - c.width) // 2, 0))
    out.alpha_composite(p, ((out.width - p.width) // 2, c.height - 12))
    return out


def shots(lang, prefix):
    pattern = re.compile(rf"^readme_{lang}_{prefix}(\d+)_.+\.png$")
    found = [(int(m.group(1)), n) for n in os.listdir(IMAGES) for m in [pattern.match(n)] if m]
    return [os.path.join(IMAGES, n) for _, n in sorted(found)]


def save(img, name):
    path = os.path.join(IMAGES, name)
    img.save(path, optimize=True)
    print(f"written {path} ({img.width}x{img.height}, {os.path.getsize(path) // 1024} KB)")


def gallery(lang, f):
    cells = [captioned(lang, p, 2, f) for p in shots(lang, "g")]
    cols = 3
    cw = max(c.width for c in cells)
    ch = max(c.height for c in cells)
    rows = math.ceil(len(cells) / cols)
    out = Image.new("RGBA", (cols * cw, rows * ch), (0, 0, 0, 0))
    for i, c in enumerate(cells):
        out.alpha_composite(c, ((i % cols) * cw + (cw - c.width) // 2, (i // cols) * ch))
    save(out, f"gallery_{lang}.png")


def single(lang, key, name, f):
    paths = [p for p in shots(lang, "g") if parts(os.path.basename(p))[0] in key]
    cells = [captioned(lang, p, 2, f) for p in paths]
    out = Image.new("RGBA", (sum(c.width for c in cells), max(c.height for c in cells)), (0, 0, 0, 0))
    x = 0
    for c in cells:
        out.alpha_composite(c, (x, 0))
        x += c.width
    save(out, name)


def themes_fan(lang, f):
    """The home screen in every theme, fanned out like cards; the middle one on top."""
    paths = shots(lang, "t")
    n = len(paths)
    cards = [card(load(p, 2)) for p in paths]
    step, lift, turn = 205, 26, 4.0
    cw, ch = cards[0].size
    width = step * (n - 1) + cw + 60
    height = ch + lift * 3 + 120
    out = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    mid = (n - 1) / 2
    order = sorted(range(n), key=lambda i: -abs(i - mid))   # the outer cards first
    for i in order:
        k = i - mid
        rotated = cards[i].rotate(-k * turn, resample=Image.BICUBIC, expand=True)
        x = 30 + int(i * step) - (rotated.width - cw) // 2
        y = 20 + int(lift * (k * k) / (mid * mid) * 3) - (rotated.height - ch) // 2
        out.alpha_composite(rotated, (max(0, x), max(0, y)))
    # The names, in order, under the fan
    chips = [pill(THEME_NAME[lang][theme_key(p)], THEME_COLOUR[theme_key(p)], f) for p in paths]
    total = sum(c.width for c in chips) + 14 * (n - 1)
    x = (width - total) // 2
    for c in chips:
        out.alpha_composite(c, (x, height - c.height - 8))
        x += c.width + 14
    save(out, f"themes_{lang}.png")


def theme_key(path):
    return parts(os.path.basename(path))[1]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--lang", nargs="*", default=["en", "fr"])
    a = ap.parse_args()
    f = font("NotoSans-Bold.ttf", 22)
    for lang in a.lang:
        gallery(lang, f)
        themes_fan(lang, f)
        single(lang, ("setup", "tour"), f"firststart_{lang}.png", f)
        single(lang, ("flow",), f"tracer_{lang}.png", f)
        single(lang, ("chat",), f"chat_{lang}.png", f)
        single(lang, ("route",), f"route_{lang}.png", f)


if __name__ == "__main__":
    main()
