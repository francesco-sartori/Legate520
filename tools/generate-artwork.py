#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generates Legate 520's low-poly artwork.

    tools/generate-artwork.py

Writes:
  src/gui/pattern-light.svg   seamless window background tile, light style
  src/gui/pattern-dark.svg    the same tile, dark style
  data/icons/io.github.francesco_sartori.Legate520.svg   app icon
  data/icons/io.github.francesco_sartori.Legate520-symbolic.svg
      top bar icon (the fan of the Cooling tab)
  data/icons/io.github.francesco_sartori.Legate520-cooling-symbolic.svg
      top bar icon while Extreme Cooling is on (solid disc, fan cut out)

The output is deterministic (fixed random seed). Change the palettes below
and run the script again to restyle the app.
"""
import math
import random
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
APP_ID = "io.github.francesco_sartori.Legate520"

# Window background: greys a few steps apart, visible but quiet behind the
# boxed lists. (lightest, darkest) per style.
PALETTES = {
    "light": ((0xF2, 0xF2, 0xF4), (0xD9, 0xDA, 0xDE)),
    "dark": ((0x34, 0x35, 0x3A), (0x22, 0x23, 0x27)),
}


def mix(a, b, t):
    return "#" + "".join(f"{round(x + (y - x) * t):02x}" for x, y in zip(a, b))


def lattice(n, size, jitter, rng):
    """Periodic jittered lattice: point (i, j) equals point (i mod n, j mod n)
    shifted by whole tiles, so the pattern repeats without seams."""
    step = size / n
    off = {(i, j): (rng.uniform(-jitter, jitter) * step, rng.uniform(-jitter, jitter) * step)
           for i in range(n) for j in range(n)}

    def point(i, j):
        dx, dy = off[i % n, j % n]
        return (i * step + dx, j * step + dy)

    return point


def triangles(n, point, lo=-1, hi=None):
    """Two triangles per cell; the diagonal alternates for a less regular look.
    Yields (key, triangle) where key identifies the cell modulo n."""
    hi = n + 1 if hi is None else hi
    for i in range(lo, hi):
        for j in range(lo, hi):
            a, b, c, d = point(i, j), point(i + 1, j), point(i + 1, j + 1), point(i, j + 1)
            if (i + j) % 2:
                yield (i % n, j % n, 0), (a, b, c)
                yield (i % n, j % n, 1), (a, c, d)
            else:
                yield (i % n, j % n, 0), (a, b, d)
                yield (i % n, j % n, 1), (b, c, d)


def polygon(tri, fill):
    pts = " ".join(f"{x:.1f},{y:.1f}" for x, y in tri)
    # A hairline stroke in the same color hides antialiasing gaps.
    return f'<polygon points="{pts}" fill="{fill}" stroke="{fill}" stroke-width="0.8"/>'


def pattern_svg(style, size=480, n=8):
    light, dark = PALETTES[style]
    rng = random.Random(520)
    point = lattice(n, size, 0.32, rng)
    shade = {}
    out = []
    for key, tri in triangles(n, point):
        if key not in shade:
            # Light from the top left: faces get a base value plus noise.
            shade[key] = min(1.0, max(0.0, rng.betavariate(2.2, 2.2)))
        out.append(polygon(tri, mix(light, dark, shade[key])))
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}" '
            f'viewBox="0 0 {size} {size}">\n' + "\n".join(out) + "\n</svg>\n")


def icon_svg():
    rng = random.Random(7)
    size, n, x0, r = 448, 6, 32, 80
    point = lattice(n, size, 0.28, rng)
    tris = []
    for _, tri in triangles(n, point):
        cy = sum(p[1] for p in tri) / 3 / size
        cx = sum(p[0] for p in tri) / 3 / size
        # Mid greys: lighter at the top left, with noise so facets show.
        t = min(1.0, max(0.0, 0.25 + 0.45 * cy + 0.15 * cx + rng.uniform(-0.14, 0.14)))
        fill = mix((0xB8, 0xBA, 0xC0), (0x6A, 0x6C, 0x73), t)
        tris.append(polygon([(x + x0, y + x0) for x, y in tri], fill))
    blade = ("M-6,-36 C30,-52 92,-78 118,-128 C126,-144 112,-158 92,-154 "
             "C52,-148 4,-112 -14,-60 C-18,-50 -14,-40 -6,-36Z")
    blades = "".join(f'<path transform="rotate({k * 72})" d="{blade}"/>' for k in range(5))
    return f'''<svg xmlns="http://www.w3.org/2000/svg" width="128" height="128" viewBox="0 0 512 512">
  <defs>
    <clipPath id="shape"><rect x="32" y="32" width="448" height="448" rx="{r}"/></clipPath>
    <linearGradient id="blade" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#ff6b4a"/><stop offset="1" stop-color="#d6201a"/>
    </linearGradient>
  </defs>
  <g clip-path="url(#shape)">
{chr(10).join("    " + t for t in tris)}
  </g>
  <rect x="34" y="34" width="444" height="444" rx="{r - 2}" fill="none" stroke="#585a61" stroke-width="4"/>
  <g transform="translate(256,256)">
    <circle r="172" fill="#2b2d33"/>
    <g fill="url(#blade)" transform="scale(0.86)">{blades}</g>
    <circle r="40" fill="#2b2d33"/>
    <circle r="22" fill="#e9eaee"/>
  </g>
</svg>
'''


# One blade of the 16 px symbolic fan (src/gui/icons/y520-fan-symbolic.svg),
# as cubic Bezier points: start, then three points per segment.
FAN_BLADE = [(8, 6.6), (6.4, 5.6), (5.6, 3.4), (6.4, 1.9), (7.2, 0.6), (9.4, 0.6),
             (10.2, 1.6), (10.9, 2.6), (10.2, 4.4), (9.2, 5.4), (8.8, 5.9), (8.5, 6.3),
             (8, 6.6)]


def blade_path(degrees, scale):
    """The blade rotated and scaled around the icon centre, as path data.
    Transforms are applied to the points: symbolic icons are recoloured by
    overriding fills, so the cut-out variant can't use masks or <use>."""
    a = math.radians(degrees)
    c, s = math.cos(a), math.sin(a)

    def tr(p):
        x, y = (p[0] - 8) * scale, (p[1] - 8) * scale
        return f"{8 + x * c - y * s:.2f} {8 + x * s + y * c:.2f}"

    pts = [tr(p) for p in FAN_BLADE]
    segs = " ".join("C " + " ".join(pts[i:i + 3]) for i in range(1, len(pts), 3))
    return f"M {pts[0]} {segs} Z"


def tray_icon_svg(cooling):
    blades = [blade_path(k * 120, 0.82 if cooling else 1.0) for k in range(3)]
    if cooling:
        disc = "M 0 8 A 8 8 0 1 0 16 8 A 8 8 0 1 0 0 8 Z"
        body = f'<path fill-rule="evenodd" d="{disc} {" ".join(blades)}"/>'
    else:
        body = "".join(f'<path d="{b}"/>' for b in blades) + '<circle cx="8" cy="8" r="1.6"/>'
    return f'''<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16" viewBox="0 0 16 16">
  <g fill="#222222">{body}</g>
</svg>
'''


def main():
    for style in PALETTES:
        (ROOT / "src/gui" / f"pattern-{style}.svg").write_text(pattern_svg(style))
    (ROOT / "data/icons" / f"{APP_ID}.svg").write_text(icon_svg())
    (ROOT / "data/icons" / f"{APP_ID}-symbolic.svg").write_text(tray_icon_svg(False))
    (ROOT / "data/icons" / f"{APP_ID}-cooling-symbolic.svg").write_text(tray_icon_svg(True))


if __name__ == "__main__":
    main()
