#!/usr/bin/env python3
"""Cover image for the M5Burner listing (RELEASE-3): the real device, and screens of the firmware in several themes.

    make -C app/sim readme-images          # the screenshots (scenarios/readme_gallery_en.txt) in docs/images/
    python3 tools/m5burner_cover.py [-o docs/images/m5burner_cover.png]

1920x1080 (16:9). Left: the photo of a Cardputer ADV + Cap LoRa-1262 running the firmware (docs/images/
cardputer_adv_photo.jpg). Right: three screens in Cardputer-like frames (tools/readme_gallery.py), fanned out. The text
says what the firmware is - built on MeshCore - without MeshCore's logo: this is not an official MeshCore image.
"""
import argparse
import os
import sys

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import readme_gallery as rg  # noqa: E402  (the frames and fonts of the README images)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
IMAGES = os.path.join(ROOT, "docs", "images")
PHOTO = os.path.join(IMAGES, "cardputer_adv_photo.jpg")

W, H = 1920, 1080
BG_TOP, BG_BOTTOM = (9, 13, 22), (18, 30, 46)
ACCENT = (0, 190, 255)     # the cyan of the firmware's own UI (theme::ACCENT)
TEXT, DIM = (238, 243, 248), (150, 166, 186)

# Three screens, three themes: what the firmware does, and that it can look the way you like
FAN = ["readme_en_g2_chat_light.png", "readme_en_g3_flow_ocean.png", "readme_en_g4_compass_amber.png"]
POINTS = [
    "Messages on the keyboard, no phone needed",
    "GPS, compass, offline maps, message routes",
    "Live packet tracer and radio tools",
    "Themes, English and French",
    "Phone mode for the MeshCore app (dual boot)",
]


def gradient():
    img = Image.new("RGB", (W, H))
    d = ImageDraw.Draw(img)
    for y in range(H):
        t = y / (H - 1)
        d.line([(0, y), (W, y)], fill=tuple(int(a + (b - a) * t) for a, b in zip(BG_TOP, BG_BOTTOM)))
    return img.convert("RGBA")


def mesh_pattern(d, ox, oy):
    """Faint nodes and links: a mesh, not a logo."""
    nodes = [(0, 40), (140, 10), (260, 80), (190, 160), (60, 150), (340, 10), (360, 170)]
    links = [(0, 1), (1, 2), (2, 3), (3, 4), (4, 0), (1, 5), (2, 6), (3, 6), (0, 3)]
    nodes = [(x + ox, y + oy) for x, y in nodes]
    for a, b in links:
        d.line([nodes[a], nodes[b]], fill=(28, 66, 96, 255), width=3)
    for x, y in nodes:
        d.ellipse([x - 8, y - 8, x + 8, y + 8], fill=(18, 100, 150, 255), outline=ACCENT, width=2)


def photo(size, radius=34):
    if not os.path.exists(PHOTO):
        sys.exit(f"missing {PHOTO}")
    img = Image.open(PHOTO).convert("RGB").resize(size, Image.LANCZOS)
    margin = 40
    out = Image.new("RGBA", (size[0] + 2 * margin, size[1] + 2 * margin), (0, 0, 0, 0))
    shadow = Image.new("RGBA", out.size, (0, 0, 0, 0))
    shadow.paste((0, 0, 0, 160), (margin + 6, margin + 16), rg.rounded_mask(size, radius))
    out = Image.alpha_composite(out, shadow.filter(ImageFilter.GaussianBlur(22)))
    out.paste(img, (margin, margin), rg.rounded_mask(size, radius))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-o", "--output", default=os.path.join(IMAGES, "m5burner_cover.png"))
    args = ap.parse_args()

    img = gradient()
    d = ImageDraw.Draw(img)
    mesh_pattern(d, 1500, 40)

    # The device, on the left
    p = photo((960, 720))
    img.alpha_composite(p, (30, 300))

    # Title and what it does
    title, sub, item = rg.font("NotoSans-Bold.ttf", 86), rg.font("NotoSans-Regular.ttf", 36), rg.font("NotoSans-Regular.ttf", 30)
    d.text((80, 52), "Cardputer Mesh", font=title, fill=TEXT)
    d.text((84, 160), "Standalone LoRa mesh messenger for the M5Stack Cardputer ADV + Cap LoRa-1262",
           font=sub, fill=ACCENT)
    d.text((84, 214), "Built on MeshCore  ·  open source", font=rg.font("NotoSans-Regular.ttf", 28), fill=DIM)

    x, y = 1080, 322
    for text in POINTS:
        d.ellipse([x, y + 12, x + 14, y + 26], fill=ACCENT)
        d.text((x + 30, y), text, font=item, fill=TEXT)
        y += 50

    # Three screens in three themes, fanned out under the list
    cards = [rg.card(rg.load(os.path.join(IMAGES, n), 2)) for n in FAN]
    angles, centres = [-6, 2, 8], [(1290, 790), (1555, 745), (1795, 815)]   # the last one runs off the edge
    for i in (0, 2, 1):                        # the middle one on top
        r = cards[i].rotate(angles[i], resample=Image.BICUBIC, expand=True)
        x, y = centres[i][0] - r.width // 2, centres[i][1] - r.height // 2
        visible = r.crop((max(0, -x), max(0, -y), min(r.width, W - x), min(r.height, H - y)))
        img.alpha_composite(visible, (max(0, x), max(0, y)))

    os.makedirs(os.path.dirname(args.output), exist_ok=True)
    img.convert("RGB").save(args.output, optimize=True)
    print(f"written {args.output} ({W}x{H}, {os.path.getsize(args.output) // 1024} KB)")


if __name__ == "__main__":
    main()
