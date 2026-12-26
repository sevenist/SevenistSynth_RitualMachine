"""Writes placeholder PNGs into assets/UI_Sprites/ for every sprite the UI looks for, so each one can be opened and painted over.

Run from apps/ritual_machine:   python tools/gen/make_placeholder_sprites.py            (only the files that do not exist yet)
                     python tools/gen/make_placeholder_sprites.py --force    (rewrites every placeholder: your own art with the same name is lost)
                     python tools/gen/make_placeholder_sprites.py --convert  (rewrites every PNG of assets/UI_Sprites/ in the 3-colour format
                                                                          below; a pixel keeps what the converter made of it)
Then build as usual (build.ps1 / PlatformIO convert them). The format: assets/UI_Sprites/README.md.

The placeholders follow the rules of the README: transparent outside the drawing, the module connectors marked by a 1 px stub at their
fixed points (x, y): mix in (0, 6), mod in (0, 18), the output (23, 18: mix out or mod out).
Files are indexed PNGs with a 3-colour palette (0 transparent, 1 black, 2 white), so a pixel editor offers only what the screen can show.
"""
import os
import sys

APP = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
sys.path.insert(0, os.path.join(APP, "..", "..", "framework", "tools"))
from gen_ui_sprites import SIZES, read_png, write_png_indexed   # noqa: E402  (the library's converter)
ASSETS = os.path.join(APP, "assets", "UI_Sprites")

# 5x7 glyphs, '#' = lit
GLYPHS = {
    "A": [".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
    "C": [".###.", "#...#", "#....", "#....", "#....", "#...#", ".###."],
    "D": ["####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####."],
    "E": ["#####", "#....", "#....", "####.", "#....", "#....", "#####"],
    "F": ["#####", "#....", "#....", "####.", "#....", "#....", "#...."],
    "G": [".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".###."],
    "J": ["..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##.."],
    "K": ["#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"],
    "L": ["#....", "#....", "#....", "#....", "#....", "#....", "#####"],
    "M": ["#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"],
    "N": ["#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#", "#...#"],
    "O": [".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
    "P": ["####.", "#...#", "#...#", "####.", "#....", "#....", "#...."],
    "R": ["####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"],
    "S": [".####", "#....", "#....", ".###.", "....#", "....#", "####."],
    "V": ["#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.."],
    "X": ["#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"],
    "Y": ["#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."],
    "T": ["#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."],
    "W": ["#...#", "#...#", "#...#", "#.#.#", "#.#.#", "##.##", "#...#"],
    "2": [".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####"],
    "3": ["####.", "....#", "....#", ".###.", "....#", "....#", "####."],
    "Q": [".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#"],
    "B": ["####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."],
    "H": ["#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
    "I": [".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."],
    "U": ["#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
    "Z": ["#####", "....#", "...#.", "..#..", ".#...", "#....", "#####"],
}

CLEAR, OFF, LIT = (0, 0), (0, 255), (255, 255)   # (luminance, alpha) per pixel

# module name -> (code, connectors): i = mix in, o = an output (mix out or mod out, the same point); every module gets a mod in (it can be a target)
MODULES = {
    "osc": ("OC", "io"), "filter": ("FL", "io"), "sat": ("SA", "io"), "lfo": ("LF", "o"), "mseq": ("MS", "o"),
    "env": ("EN", "o"), "sampler": ("SM", "io"), "eg": ("EG", "o"), "comb": ("RS", "io"),
    # ADR-040 / 041: the FX modules (codes as in rack.c: FG / RG / ES where the old FX rack's would clash)
    "trem": ("TR", "io"), "eq": ("EQ", "io"), "ring": ("RG", "io"), "phaser": ("PH", "io"), "flanger": ("FG", "io"),
    "comp": ("CP", "io"), "delay": ("DL", "io"), "reverb": ("RV", "io"), "chorus": ("CH", "io"), "spectral": ("SP", "io"), "cab": ("CB", "io"),
    "ensemble": ("ES", "io"),
    "vel": ("VL", "o"),      # the Velocity modulator (ADR-042)
    "follow": ("EF", "io"),  # the envelope follower: audio in, modulation out
    "gain": ("GN", "io"), "glitch": ("GL", "io"), "mixer": ("MX", "io"), "limit": ("LM", "io"),
    "notefol": ("NF", "o"), "random": ("RN", "o"), "slew": ("SL", "o"), "math": ("MA", "o"), "func": ("FU", "o"), "range": ("RA", "o"), "quant": ("QN", "o"), "transient": ("TS", "io"), "scope": ("SC", "io"), "looper": ("LP", "io"),   # (the last two are FX: audio in and out)
    # (the modulators above: a mod out, 2026-12-23)
}


def canvas(n):
    return [[CLEAR] * n for _ in range(n)]


def box(px, x0, y0, x1, y1, dashed=False):
    """A frame with cut corners from (x0, y0) to (x1, y1), filled OFF inside (opaque: links behind it do not show through)."""
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            corner = (x in (x0, x1)) and (y in (y0, y1))
            edge = x in (x0, x1) or y in (y0, y1)
            if corner: continue
            px[y][x] = (LIT if not dashed or (x + y) % 2 == 0 else OFF) if edge else OFF


def text(px, s, cx, cy, scale=1):
    space = 1 if scale == 1 else 0                    # scale 2: the letters touch (2 letters = 20 px, the inside of a 24 px icon)
    w = len(s) * 5 * scale + (len(s) - 1) * space
    x0, y0 = cx - w // 2, cy - 7 * scale // 2
    for k, ch in enumerate(s):
        for r, row in enumerate(GLYPHS[ch]):
            for c, v in enumerate(row):
                if v != "#": continue
                for dy in range(scale):
                    for dx in range(scale):
                        px[y0 + r * scale + dy][x0 + k * (5 * scale + space) + c * scale + dx] = LIT


def module(code, conn):
    px = canvas(24)
    box(px, 1, 1, 22, 22)
    text(px, code, 12, 12)
    px[18][0] = LIT                                   # mod in (0, 18)
    if "i" in conn: px[6][0] = LIT                    # mix in (0, 6)
    if "o" in conn: px[18][23] = LIT                  # the output (23, 18): mix out or mod out
    return px


def slot_empty():
    px = canvas(24)
    box(px, 1, 1, 22, 22, dashed=True)
    for i in range(8, 17):
        px[12][i] = LIT
        px[i][12] = LIT
    return px


def slot_out():
    px = canvas(24)
    box(px, 1, 1, 22, 22)
    px[6][0] = LIT                                    # mix in (0, 6)
    for x in range(2, 13):
        px[11][x] = px[12][x] = LIT
    for r in range(-6, 7):
        for x in range(12, 19 - abs(r)):
            px[12 + r][x] = LIT
    return px


PARA = ["########",              # the Para badge on a branch's shared start (ADR-041)
        "#o###oo#",
        "#o#oo#o#",
        "#o###oo#",
        "#o#oooo#",
        "#o#oooo#",
        "#oooooo#",
        "########"]


def slot_mix():
    """Row M's MIX cell: the sum of the two branches; its output at (23, 18)."""
    px = canvas(24)
    box(px, 1, 1, 22, 22)
    text(px, "MIX", 12, 12)
    px[18][23] = LIT
    return px


def sd_card():
    """The card reader's picture (64/ui_sdcard): a memory card, its cut corner and its contacts."""
    px = canvas(64)
    x0, y0, x1, y1, cut = 14, 5, 49, 58, 9
    for y in range(y0, y1 + 1):
        left = x0 + max(0, cut - (y - y0))
        for x in range(left, x1 + 1):
            edge = x <= left + 1 or x >= x1 - 1 or y <= y0 + 1 or y >= y1 - 1
            px[y][x] = LIT if edge else OFF
    for k in range(5):                                # the contacts
        for y in range(10, 20):
            for x in range(26 + 4 * k, 28 + 4 * k): px[y][x] = LIT
    text(px, "SD", 32, 40, scale=2)
    return px


def from_art(art):
    return [[LIT if c == "#" else OFF if c == "o" else CLEAR for c in row] for row in art]


def convert():
    n = 0
    for size in SIZES:
        folder = os.path.join(ASSETS, str(size))
        if not os.path.isdir(folder): continue
        for fn in sorted(os.listdir(folder)):
            if not fn.lower().endswith(".png"): continue
            path = os.path.join(folder, fn)
            _, _, px = read_png(path)
            write_png_indexed(path, px)
            n += 1
    print("make_placeholder_sprites: %d files converted to the 3-colour palette" % n)


def main():
    if "--convert" in sys.argv: convert(); return
    force = "--force" in sys.argv
    jobs = [("24/mod_%s" % n, module(c, k)) for n, (c, k) in MODULES.items()]
    jobs += [("24/slot_empty", slot_empty()), ("24/slot_out", slot_out()), ("24/slot_mix", slot_mix())]
    jobs += [("8/ui_para", from_art(PARA)), ("64/ui_sdcard", sd_card())]
    wrote = kept = 0
    for name, px in jobs:
        path = os.path.join(ASSETS, name + ".png")
        if os.path.exists(path) and not force:
            kept += 1; continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        write_png_indexed(path, px)
        wrote += 1
    print("make_placeholder_sprites: %d written, %d kept (already there)" % (wrote, kept))


if __name__ == "__main__":
    main()
