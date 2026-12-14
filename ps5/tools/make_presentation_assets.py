#!/usr/bin/env python3
"""Generate the original ISSD Native PS5 presentation backgrounds.

The artwork is drawn from code (no game pixels, no third-party images) so the
PS5 home-screen art can be regenerated offline with Pillow. The output is a
3840x2160 PNG; ps5/sce_sys/pic0.dds and pic1.dds are BC7 conversions of it.
"""
from __future__ import annotations

from pathlib import Path
import math
import random
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

W, H = 3840, 2160
ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "sce_sys"

NAVY_TOP = (5, 13, 26)
NAVY_BOTTOM = (13, 36, 62)
NAVY_DEEP = (7, 20, 36)
GOLD = (255, 188, 84)
GOLD_LIGHT = (255, 214, 130)
CREAM = (243, 232, 204)
RED = (198, 40, 40)
MUTED = (146, 170, 181)
GREEN_DARK = (17, 83, 58)
GREEN_LIGHT = (27, 105, 72)
GREEN_DEEP = (11, 60, 45)


def font(name: str, size: int) -> ImageFont.FreeTypeFont:
    candidates = [
        Path("C:/Windows/Fonts") / name,
        Path("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"),
        Path("/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf"),
    ]
    for path in candidates:
        if path.is_file():
            return ImageFont.truetype(str(path), size)
    return ImageFont.load_default()


def vertical_gradient(size, top, bottom):
    width, height = size
    image = Image.new("RGB", size)
    draw = ImageDraw.Draw(image)
    for y in range(height):
        t = y / max(1, height - 1)
        color = tuple(round(top[i] + (bottom[i] - top[i]) * t) for i in range(3))
        draw.line([(0, y), (width, y)], fill=color)
    return image


def star_points(cx, cy, outer, inner, points=5):
    result = []
    for i in range(points * 2):
        angle = -math.pi / 2 + i * math.pi / points
        radius = outer if i % 2 == 0 else inner
        result.append((cx + math.cos(angle) * radius, cy + math.sin(angle) * radius))
    return result


def draw_spaced_text(draw, text, x, y, face, fill, spacing, stroke=0, stroke_fill=None):
    cursor = x
    for ch in text:
        draw.text((cursor, y), ch, font=face, fill=fill,
                  stroke_width=stroke, stroke_fill=stroke_fill)
        cursor += draw.textlength(ch, font=face) + spacing
    return cursor - spacing


def text_width(draw, text, face, spacing):
    return sum(draw.textlength(ch, font=face) for ch in text) + spacing * max(0, len(text) - 1)


def build_background() -> Image.Image:
    rng = random.Random(1995)
    image = vertical_gradient((W, H), NAVY_TOP, NAVY_BOTTOM).convert("RGBA")

    # Deep vignette behind the content.
    glow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    gd.ellipse((-500, 600, 2300, 2500), fill=(22, 83, 73, 180))
    gd.ellipse((2200, -300, 5200, 1900), fill=(36, 69, 105, 150))
    gd.ellipse((2400, 1150, 4300, 2750), fill=(255, 188, 84, 45))
    image.alpha_composite(glow.filter(ImageFilter.GaussianBlur(190)))

    draw = ImageDraw.Draw(image, "RGBA")

    # Floodlight towers and soft beams from the upper corners.
    beams = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    bd = ImageDraw.Draw(beams)
    bd.polygon([(0, 0), (720, 90), (2320, 1320), (1180, 1600)], fill=(255, 224, 170, 24))
    bd.polygon([(W, 0), (W - 720, 90), (W - 2320, 1320), (W - 1180, 1600)], fill=(255, 224, 170, 24))
    bd.polygon([(420, 70), (520, 50), (3760, 1500), (3480, 1700)], fill=(190, 225, 255, 10))
    image.alpha_composite(beams.filter(ImageFilter.GaussianBlur(70)))
    draw = ImageDraw.Draw(image, "RGBA")
    for x, mirror in ((500, False), (W - 500, True)):
        draw.rectangle((x - 18, 110, x + 18, 980), fill=(8, 17, 28, 255))
        panel = (x - 160, 30, x + 160, 150)
        draw.rounded_rectangle(panel, radius=12, fill=(17, 28, 43, 255), outline=(62, 78, 96, 255), width=5)
        cols, rows = 5, 2
        for r in range(rows):
            for c in range(cols):
                lx = panel[0] + 28 + c * 57
                ly = panel[1] + 24 + r * 48
                draw.rounded_rectangle((lx, ly, lx + 40, ly + 32), radius=6, fill=(255, 246, 214, 255))
        halo = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        hd = ImageDraw.Draw(halo)
        hd.ellipse((x - 330, -60, x + 330, 280), fill=(255, 238, 190, 100))
        image.alpha_composite(halo.filter(ImageFilter.GaussianBlur(80)))
        draw = ImageDraw.Draw(image, "RGBA")

    horizon = 880
    # Stadium bowl / stands.
    draw.polygon([(0, 470), (W, 470), (W, 1040), (0, 1040)], fill=(8, 19, 33, 255))
    draw.rectangle((0, 470, W, 560), fill=(6, 14, 25, 255))
    draw.line((0, 560, W, 560), fill=(45, 62, 82, 255), width=8)
    for x in range(0, W + 1, 240):
        draw.line((x, 470, x + (x - W // 2) * 0.06, 560), fill=(24, 37, 54, 255), width=5)
    crowd_colors = [
        (224, 189, 129, 170), (190, 202, 212, 130), (188, 72, 72, 150),
        (64, 124, 112, 150), (247, 232, 204, 130), (93, 112, 137, 130),
    ]
    for row in range(22):
        y = 590 + row * 18
        step = 16 + row
        for x in range(-20, W + 20, step):
            if rng.random() < 0.72:
                color = rng.choice(crowd_colors)
                r = 5 + row // 8 + rng.randint(0, 2)
                jitter = rng.randint(-4, 4)
                draw.ellipse((x + jitter - r, y - r, x + jitter + r, y + r), fill=color)
    draw.rectangle((0, 985, W, 1045), fill=(6, 19, 28, 255))
    draw.rectangle((0, 1010, W, 1024), fill=(20, 53, 48, 255))
    draw.rectangle((0, 1024, W, 1045), fill=(9, 27, 35, 255))

    # Pitch in perspective.
    top_y, bottom_y = 1045, H
    top_left, top_right = 1090, W - 1090
    bottom_left, bottom_right = -400, W + 400
    def edge_x(x_bottom: float, y: float) -> float:
        t = (y - top_y) / (bottom_y - top_y)
        left_x = top_left + (bottom_left - top_left) * t
        right_x = top_right + (bottom_right - top_right) * t
        return left_x + (right_x - left_x) * x_bottom
    def quad(x0, x1, y0, y1, fill):
        draw.polygon([
            (edge_x(x0, y0), y0), (edge_x(x1, y0), y0),
            (edge_x(x1, y1), y1), (edge_x(x0, y1), y1),
        ], fill=fill)
    draw.polygon([
        (top_left, top_y), (top_right, top_y),
        (bottom_right, bottom_y), (bottom_left, bottom_y),
    ], fill=GREEN_DEEP)
    stripes = 12
    for i in range(stripes):
        x0, x1 = i / stripes, (i + 1) / stripes
        quad(x0, x1, top_y, bottom_y, GREEN_DARK if i % 2 == 0 else GREEN_LIGHT)
    # Subtle pitch grain and highlight.
    for _ in range(2200):
        y = rng.randint(top_y + 10, H - 10)
        x = rng.uniform(edge_x(0.0, y), edge_x(1.0, y))
        a = rng.randint(8, 22)
        c = (200, 240, 180, a) if rng.random() < 0.5 else (0, 25, 15, a)
        draw.point((int(x), int(y)), fill=c)
    # Distance shading over the pitch.
    shade = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    sd = ImageDraw.Draw(shade)
    for y in range(top_y, H): 
        t = (y - top_y) / (H - top_y)
        if y < top_y + 260:
            alpha = int(95 * (1 - (y - top_y) / 260))
            sd.line([(0, y), (W, y)], fill=(3, 12, 18, alpha))
    image.alpha_composite(shade)
    draw = ImageDraw.Draw(image, "RGBA")

    # Pitch markings.
    line_color = (243, 232, 204, 225)
    def pitch_line(a0, a1, y0, y1, width):
        x0, x1 = edge_x(a0, y0), edge_x(a1, y0)
        x2, x3 = edge_x(a1, y1), edge_x(a0, y1)
        draw.line((x0, y0, x1, y0), fill=line_color, width=width)
        draw.line((x0, y0, x3, y1), fill=line_color, width=width)
        draw.line((x1, y0, x2, y1), fill=line_color, width=width)
        draw.line((x3, y1, x2, y1), fill=line_color, width=width)
    pitch_line(0.0, 1.0, top_y + 6, H - 2, 16)
    pitch_line(0.36, 0.64, top_y + 6, top_y + 1500, 12)
    # Center circle arc in perspective (broad ellipse near lower left).
    cx, cy = edge_x(0.39, 1660), 1660
    draw.ellipse((cx - 640, cy - 150, cx + 640, cy + 150), outline=line_color, width=14)
    draw.line((cx, cy - 150, cx, cy + 150), fill=line_color, width=10)
    # Penalty box on the right side.
    pitch_line(0.74, 1.05, top_y + 230, top_y + 780, 12)
    draw.ellipse((edge_x(0.77, 1430) - 70, 1390, edge_x(0.77, 1430) + 70, 1470), fill=line_color)

    # Stylized soccer ball, lower right.
    bx, by, br = 3110, 1650, 335
    shadow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    shd = ImageDraw.Draw(shadow)
    shd.ellipse((bx - br * 1.18, by + br * 0.72, bx + br * 1.18, by + br * 1.10), fill=(0, 0, 0, 150))
    image.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(40)))
    draw = ImageDraw.Draw(image, "RGBA")
    ball = Image.new("RGBA", (br * 2 + 40, br * 2 + 40), (0, 0, 0, 0))
    bdr = ImageDraw.Draw(ball)
    c = br + 20
    bdr.ellipse((20, 20, br * 2 + 20, br * 2 + 20), fill=(244, 242, 234, 255),
                outline=(16, 24, 34, 255), width=14)
    # Soft shading crescent on the ball.
    bdr.ellipse((c - br * 0.25, c - br * 0.35, c + br * 0.95, c + br * 0.95),
                fill=None, outline=None)
    bdr.pieslice((20, 20, br * 2 + 20, br * 2 + 20), 20, 165, fill=(204, 205, 196, 70))
    # Central pentagon and five surrounding dark patches.
    def rotate(px, py, angle, ox, oy):
        ca, sa = math.cos(angle), math.sin(angle)
        return (ox + px * ca - py * sa, oy + px * sa + py * ca)
    def pentagon(cx, cy, radius, angle):
        return [rotate(radius * math.cos(angle + i * 2 * math.pi / 5),
                       radius * math.sin(angle + i * 2 * math.pi / 5), 0, cx, cy)
                for i in range(5)]
    bdr.polygon(pentagon(c, c, 118, -math.pi / 2), fill=(15, 22, 30, 255))
    for i in range(5):
        angle = -math.pi / 2 + i * 2 * math.pi / 5
        px, py = c + math.cos(angle) * br * 0.62, c + math.sin(angle) * br * 0.62
        poly = pentagon(px, py, 92, angle + math.pi / 5)
        # Clamp the patches inside the ball with a mask.
        layer = Image.new("RGBA", ball.size, (0, 0, 0, 0))
        ld = ImageDraw.Draw(layer)
        ld.polygon(poly, fill=(15, 22, 30, 255))
        mask = Image.new("L", ball.size, 0)
        ImageDraw.Draw(mask).ellipse((30, 30, br * 2 + 10, br * 2 + 10), fill=255)
        ball.paste(layer, (0, 0), Image.composite(layer.getchannel("A"), Image.new("L", ball.size, 0), mask))
        # Seam from pentagon toward the rim.
        ex, ey = c + math.cos(angle) * br * 0.97, c + math.sin(angle) * br * 0.97
        sx, sy = c + math.cos(angle) * br * 0.58, c + math.sin(angle) * br * 0.58
        bdr.line((sx, sy, ex, ey), fill=(20, 27, 35, 230), width=12)
    # Highlight arc.
    bdr.arc((100, 75, br * 1.55, br * 1.35), 205, 275, fill=(255, 255, 255, 120), width=20)
    ball = ball.rotate(-12, resample=Image.BICUBIC, expand=False)
    image.alpha_composite(ball, (bx - c, by - c))
    draw = ImageDraw.Draw(image, "RGBA")

    # Vignette / left text backdrop.
    overlay = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    od = ImageDraw.Draw(overlay)
    for x in range(0, 1900, 4):
        alpha = int(150 * (1 - x / 1900) ** 1.5)
        od.rectangle((x, 0, x + 4, H), fill=(4, 12, 23, alpha))
    # Bottom fade.
    for y in range(1700, H, 4):
        alpha = int(130 * (y - 1700) / (H - 1700))
        od.rectangle((0, y, W, y + 4), fill=(3, 10, 18, alpha))
    image.alpha_composite(overlay)
    draw = ImageDraw.Draw(image, "RGBA")

    # Accent bar.
    draw.rectangle((0, 0, W, 34), fill=(*GOLD, 255))
    draw.rectangle((0, H - 26, W, H), fill=(*GOLD, 255))

    # Stars.
    for i in range(5):
        cx = 330 + i * 130
        cy = 610
        draw.polygon(star_points(cx + 6, cy + 8, 50, 21), fill=(80, 44, 11, 170))
        draw.polygon(star_points(cx, cy, 50, 21), fill=(*GOLD, 255), outline=(255, 228, 170, 255))

    # Title lockup.
    title_face = font("seguibl.ttf", 292)
    sub_face = font("bahnschrift.ttf", 62)
    badge_face = font("bahnschrift.ttf", 46)
    title = "ISSD NATIVE"
    title_y = 720
    draw.text((292, title_y + 18), title, font=title_face, fill=(2, 8, 16, 210))
    draw.text((276, title_y), title, font=title_face, fill=(*CREAM, 255),
              stroke_width=5, stroke_fill=(6, 17, 31, 255))
    # Gold underline.
    line_y = title_y + 372
    draw.rounded_rectangle((286, line_y, 2140, line_y + 14), radius=7, fill=(*GOLD, 255))
    draw.polygon([(2160, line_y - 16), (2200, line_y + 7), (2160, line_y + 30)], fill=(*GOLD, 255))

    subtitle = "INTERNATIONAL SUPERSTAR SOCCER DELUXE"
    sub_y = line_y + 62
    draw.text((296, sub_y + 5), subtitle, font=sub_face, fill=(0, 0, 0, 180))
    draw.text((290, sub_y), subtitle, font=sub_face, fill=(*CREAM, 240))

    # Native PS5 badge.
    badge_text = "NATIVE PS5 EDITION"
    bw = text_width(draw, badge_text, badge_face, 7)
    box = (286, sub_y + 128, 286 + bw + 86, sub_y + 128 + 92)
    draw.rounded_rectangle(box, radius=16, fill=(162, 28, 28, 235), outline=(*GOLD, 255), width=6)
    draw.text((286 + 43, sub_y + 128 + 18), badge_text, font=badge_face, fill=(*CREAM, 255))

    # Small tagline lower-left.
    small_face = font("bahnschrift.ttf", 42)
    tagline = "16-BIT FOOTBALL  /  REBUILT NATIVE  /  MATCHDAY"
    draw.text((300, 1870), tagline, font=small_face, fill=(200, 214, 220, 220))

    # Subtle CRT line texture.
    crt = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    cd = ImageDraw.Draw(crt)
    for y in range(0, H, 6):
        cd.line((0, y, W, y), fill=(0, 0, 0, 16))
    image.alpha_composite(crt)

    return image.convert("RGB")


def main() -> int:
    OUT.mkdir(parents=True, exist_ok=True)
    image = build_background()
    target = OUT / "background-source.png"
    image.save(target, compress_level=6)
    # The same key art serves as the selection and launch background.
    image.save(OUT / "launch-background-source.png", compress_level=6)
    preview = Path(sys.argv[1]) if len(sys.argv) > 1 else None
    if preview:
        image.resize((1280, 720), Image.LANCZOS).save(preview)
    print(f"wrote {target} ({image.width}x{image.height})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
