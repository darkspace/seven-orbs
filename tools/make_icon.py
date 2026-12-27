#!/usr/bin/env python3
"""Draws the icon: seven glowing orbs on a dark tile. Needs Pillow.

Writes assets/icon.png (large), assets/icon.ico (Windows program), assets/icon.rgba (64x64 pixels for the
game's window) and the tab icon inside web/shell.html, which is an SVG of the same drawing.
"""
import math
import re
import urllib.parse
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
TILE = ((58, 42, 84), (20, 14, 30))                       # top, bottom
ORB = ((225, 255, 250), (64, 236, 212), (10, 104, 112))   # highlight, body, edge
R, RING = 0.133, 0.295                                    # orb radius, distance from the middle orb (tile = 1)
CENTRES = [(0.5, 0.5)] + [(0.5 + RING * math.sin(k * math.pi / 3), 0.5 - RING * math.cos(k * math.pi / 3)) for k in range(6)]


def mix(a, b, t):
    return tuple(p + (q - p) * t for p, q in zip(a, b))


def draw(n=1024):
    px = bytearray()
    for j in range(n):
        y = (j + 0.5) / n
        tile = mix(TILE[0], TILE[1], y)
        for i in range(n):
            x = (i + 0.5) / n
            if math.hypot(max(abs(x - 0.5) - 0.30, 0), max(abs(y - 0.5) - 0.30, 0)) > 0.20:  # outside the rounded tile
                px += bytes((*map(int, tile), 0))
                continue
            c = tile
            for cx, cy in CENTRES:
                d = math.hypot(x - cx, y - cy)
                if d < R:
                    t = min(1, math.hypot(x - cx + R * 0.32, y - cy + R * 0.36) / (R * 1.42))
                    c = mix(ORB[0], ORB[1], t / 0.45) if t < 0.45 else mix(ORB[1], ORB[2], (t - 0.45) / 0.55)
                    break
                if d < R + 0.09:
                    c = mix(c, ORB[1], 0.35 * (1 - (d - R) / 0.09) ** 2)
            px += bytes((*(int(v + 0.5) for v in c), 255))
    return Image.frombytes("RGBA", (n, n), bytes(px))


def svg():
    h = lambda c: "#%02x%02x%02x" % c
    orbs = "".join(f"<circle cx='{x * 100:.1f}' cy='{y * 100:.1f}' r='{R * 100:.1f}'/>" for x, y in CENTRES)
    return (f"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 100 100'><radialGradient id='o' cx='.34' cy='.32' r='.71'>"
            f"<stop stop-color='{h(ORB[0])}'/><stop offset='.45' stop-color='{h(ORB[1])}'/><stop offset='1' stop-color='{h(ORB[2])}'/></radialGradient>"
            f"<linearGradient id='t' x2='0' y2='1'><stop stop-color='{h(TILE[0])}'/><stop offset='1' stop-color='{h(TILE[1])}'/></linearGradient>"
            f"<rect width='100' height='100' rx='20' fill='url(#t)'/><g fill='url(#o)'>{orbs}</g></svg>")


big = draw()
scaled = lambda n: big.resize((n, n), Image.BOX if n < 1024 and 1024 % n == 0 else Image.LANCZOS)
scaled(512).save(ROOT / "assets/icon.png", optimize=True)
sizes = [16, 24, 32, 48, 64, 256]
scaled(256).save(ROOT / "assets/icon.ico", sizes=[(s, s) for s in sizes], append_images=[scaled(s) for s in sizes[:-1]])
(ROOT / "assets/icon.rgba").write_bytes(scaled(64).tobytes())
page = ROOT / "web/shell.html"
link = '<link rel="icon" type="image/svg+xml" href="data:image/svg+xml,' + urllib.parse.quote(svg(), safe=" =:/'(),.") + '">'
page.write_text(re.sub(r'<link rel="icon".*?>\n', "", page.read_text(encoding="utf-8")).replace("<style>", link + "\n<style>", 1), encoding="utf-8", newline="\n")
