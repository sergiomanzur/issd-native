#!/usr/bin/env python3
"""Draw what a pack's kits will look like, so you do not have to guess.

    python tools/preview_kit.py mods/my_pack.json
    python tools/preview_kit.py mods/my_pack.json --out previews --scale 10

For every team in the pack that sets a kit colour or a shirt pattern it writes
one picture, `<out>/<team>.png`: the home kit on the left, the away kit on the
right. It also says which `pattern_colour_*` keys the chosen pattern uses, which
are the ones worth writing.

It is a simplified front view, not a screenshot. Where a pack leaves a colour
out, the game uses the team's own, which this tool cannot know, so those spots
are drawn mid grey. No game data is needed or read.
"""
import argparse
import json
import os
import re
import struct
import sys
import zlib

# Pattern for each team number 0-41: 8 rows of 8 dots, joined. '.' is nothing;
# a hex digit is the detail-colour number the dot is drawn in (A = 10, the
# fixed dark brown; C, D, E, F = 12, 13, 14, 15). An empty string is a plain
# shirt.
PATTERNS = (
    '.................C....C....CC......CC...........................',
    '.................C....C....CC......CC...........................',
    '',
    '.........CC..CC.CCC..CCCCC....CC.E....E.E......E..E..E...E....E.',
    '.........A....A.CA.CC.AC.A.CC.A.CA....AC.AC..CA.CAC..CAC.AC..CA.',
    '.........F..F.F..F.F..F..F.CC.F..F.CC.F..F..F.F..F.F..F.....F...',
    '..........C..C..C.D..D.CD......D................................',
    '.........DD..DD.DDD..DDDD......D...DD......DD...................',
    '.DD..DD.FEEDDEEF.FFEEFF....FF..............FF...................',
    '.........EC..CE.CE....EC.EC..CE.CEC..CEC.EC..CE.CE....EC.EC..CE.',
    '.........CC..CC.C......C...CC......CC...........................',
    '.................F.EE.F.FF.EE.FFF......F..C..C...CC..CC..C....C.',
    '...................CC....C.CC.C.CC....CCC.F..F.C.FF..FF..F....F.',
    '..........E..E..E.E..E.EEF.FF.FEF..FF..F.........F....F.F......F',
    '..........C..C..C.C..C.CC......C...DD......DD...................',
    '...........................FF......FF...........................',
    '...........................DD......DD...........................',
    '........E.E..E.EE.E..E.E.E.EE.E..E.EE.E.E.E..E.EE.E..E.E.E.EE.E.',
    '',
    '.........F..F.F..F.F..F..F..F.F..F.F..F..F..F.F..F.F..F.....F...',
    '.........F..F.F..F.F..F..F.CC.F..F.CC.F..F..F.F..F.F..F.....F...',
    '.........C..C.C..C.C..C..C..C.C..C.C..C..C..C.C..C.C..C.....C...',
    '',
    '.........EE..EE.E......E...EE......EE...........................',
    '.........E....E..FC..CF.E.F..F.ECFC..CFCFCFCCFCF.F.FF.F....CC...',
    '........CE....EC.CE..EC.CF....FCECE..ECE.EFCCFE....DD......FF...',
    '........................CCCDDCCC.CCDDCC.........................',
    '...........................FF......FF...........................',
    '...........................AA......AA...........................',
    '...........A.......AA.....AAAA..FFAAAAFFEFEAAEFE.EEEAEE.........',
    '...........................CC......CC...........................',
    '.........F..F.F..F.F..F..F..F.F..F.F..F..F..F.F..F.F..F.....F...',
    '...........................CC......CC...........................',
    '...........................DD......DD...........................',
    '.........C..C.C..C.C..C..C..C.C..C.C..C..C..C.C..C.C..C.....C...',
    '',
    '.................D.DD.D.DD.DD.DDD......D..D..D...DD..DD..D....D.',
    '..........C..C..C.C..C.CC......C................................',
    '.........C..C.C..C.C..C..C..C.C..C.C..C..C..C.C..C.C..C.....C...',
    '..E..E..E.A..A.EA.A..A.AA..EE..A...AA......AA...................',
    '........................CCCDDCCC.CCDDCC.........................',
    '.........C....C.C.C..C.CCC.CC.CC.CC..CC..CCCCCC...CCCC..........',
)

NUMBER = {"A": 10, "C": 12, "D": 13, "E": 14, "F": 15}
BROWN = (48, 30, 20)
UNSET = (150, 150, 150)
SKIN = (222, 170, 130)
HAIR = (60, 40, 24)
BOOT = (30, 30, 30)
OUTLINE = (20, 20, 20)
STRIPES_AS = 31   # "stripes" is the thin stripes team 31 wears


def hexcolour(text):
    m = re.fullmatch(r"#?([0-9a-fA-F]{6})", str(text or ""))
    if not m:
        return None
    v = int(m.group(1), 16)
    return (v >> 16 & 255, v >> 8 & 255, v & 255)


def pattern_rows(value):
    """The 8x8 grid for a shirt_pattern value, or None for plain."""
    if value in (None, "none", ""):
        return None
    if value == "stripes":
        value = STRIPES_AS
    if isinstance(value, bool) or not isinstance(value, int) or not 0 <= value < len(PATTERNS):
        return None
    flat = PATTERNS[value]
    return [flat[i * 8:(i + 1) * 8] for i in range(8)] if flat else None


def pattern_numbers(rows):
    return sorted({NUMBER[c] for r in rows for c in r if c in NUMBER}) if rows else []


def figure(shirt, shorts, socks, rows, detail):
    """16x26 grid of (r, g, b) or None."""
    W, H = 16, 26
    g = [[None] * W for _ in range(H)]

    def rect(x, y, w, h, c):
        for yy in range(y, y + h):
            for xx in range(x, x + w):
                g[yy][xx] = c

    rect(6, 0, 4, 1, HAIR)
    rect(5, 1, 6, 3, SKIN)
    rect(5, 1, 6, 1, HAIR)
    rect(4, 4, 8, 9, shirt)           # body
    rect(2, 4, 2, 4, shirt)           # sleeves
    rect(12, 4, 2, 4, shirt)
    rect(2, 8, 2, 3, SKIN)            # arms
    rect(12, 8, 2, 3, SKIN)
    rect(4, 13, 8, 5, shorts)
    rect(4, 18, 3, 6, socks)
    rect(9, 18, 3, 6, socks)
    rect(4, 24, 3, 2, BOOT)
    rect(9, 24, 3, 2, BOOT)
    rect(5, 4, 6, 1, shorts)          # collar follows the shorts
    rect(2, 7, 2, 1, shorts)          # cuffs too
    rect(12, 7, 2, 1, shorts)
    if rows:
        for y, r in enumerate(rows):
            for x, ch in enumerate(r):
                if ch == ".":
                    continue
                n = NUMBER[ch]
                g[5 + y][4 + x] = BROWN if n == 10 else detail.get(n, UNSET)
    return g


def write_png(path, pixels, w, h):
    raw = b"".join(b"\x00" + bytes(c for px in row for c in px) for row in pixels)

    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))
    with open(path, "wb") as f:
        f.write(png)


def render(home, away, scale):
    bg = (118, 196, 96)
    cols, rows_ = 16 * 2 + 4, 26
    img = [[bg] * (cols * scale) for _ in range(rows_ * scale)]
    for k, fig in enumerate((home, away)):
        ox = (2 + k * 18) * scale
        for y in range(26):
            for x in range(16):
                c = fig[y][x]
                if c is None:
                    continue
                for yy in range(scale):
                    for xx in range(scale):
                        img[y * scale + yy][ox + x * scale + xx] = c
    return img, cols * scale, rows_ * scale


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("pack")
    ap.add_argument("--out", default="kit_previews")
    ap.add_argument("--scale", type=int, default=8)
    a = ap.parse_args(argv)
    with open(a.pack, encoding="utf-8") as f:
        pack = json.load(f)
    os.makedirs(a.out, exist_ok=True)
    made = 0
    for team in pack.get("teams", []):
        keys = ("shirt", "shorts", "socks", "away_shirt", "away_shorts", "away_socks", "shirt_pattern")
        if not any(k in team for k in keys):
            continue
        rows = pattern_rows(team.get("shirt_pattern"))
        detail = {}
        for n in (12, 13, 14, 15):
            c = hexcolour(team.get("pattern_colour_%d" % n))
            if c:
                detail[n] = c
        home_c = [hexcolour(team.get(k)) or UNSET for k in ("shirt", "shorts", "socks")]
        away_c = [hexcolour(team.get("away_" + k)) or h for k, h in zip(("shirt", "shorts", "socks"), home_c)]
        img, w, h = render(figure(*home_c, rows, detail), figure(*away_c, rows, detail), a.scale)
        name = re.sub(r"[^A-Za-z0-9]+", "_", str(team.get("name") or "team_%s" % team.get("team_id"))).strip("_")
        path = os.path.join(a.out, name + ".png")
        write_png(path, img, w, h)
        made += 1
        used = pattern_numbers(rows)
        missing = [n for n in used if n in (12, 13, 14, 15) and n not in detail]
        print("%s: wrote %s" % (name, path))
        if rows is None and detail and team.get("shirt_pattern") in (None, ""):
            print("  this team keeps its own pattern, which this tool cannot draw: "
                  "add a shirt_pattern to see the colours on a shape")
        if rows:
            print("  pattern uses colours %s%s" % (
                ", ".join(str(n) for n in used if n != 10),
                ("; not set (grey in the picture): " + ", ".join("pattern_colour_%d" % n for n in missing)) if missing else ""))
    if not made:
        print("no team in the pack sets a kit colour or a shirt pattern")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
