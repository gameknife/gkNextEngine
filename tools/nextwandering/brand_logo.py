#!/usr/bin/env python3
"""Regenerate src/Application/Game/NextWandering/UI/Kit/UiBrandLogo.inl.

Bakes the gkNextEngine horizontal lockup (assets/brand/gknext_logo_horizontal.svg) into flat
polygons so the startup card draws the real engine mark at any resolution: the three icon paths,
and the Oxanium wordmark taken from the font subset embedded in the SVG and laid out exactly as
the SVG's <text> asks (textLength, word-spacing). Coordinates are in the SVG's 920 x 240 space.

Needs fontTools with brotli (woff2). Run after changing the brand SVG.
"""
import base64
import io
import pathlib
import re

from fontTools.pens.basePen import BasePen
from fontTools.ttLib import TTFont

root = pathlib.Path(__file__).resolve().parents[2]
svg = (root / "assets/brand/gknext_logo_horizontal.svg").read_text(encoding="utf-8")
out = root / "src/Application/Game/NextWandering/UI/Kit/UiBrandLogo.inl"


class FlattenPen(BasePen):
    """Collects contours, flattening quadratic / cubic segments."""

    def __init__(self, glyphSet, steps=6):
        super().__init__(glyphSet)
        self.steps = steps
        self.contours = []
        self.current = []

    def _moveTo(self, p):
        self.current = [p]

    def _lineTo(self, p):
        self.current.append(p)

    def _qCurveToOne(self, p1, p2):
        p0 = self.current[-1]
        for i in range(1, self.steps + 1):
            t = i / self.steps
            a = (1 - t) ** 2
            b = 2 * (1 - t) * t
            c = t * t
            self.current.append((a * p0[0] + b * p1[0] + c * p2[0], a * p0[1] + b * p1[1] + c * p2[1]))

    def _curveToOne(self, p1, p2, p3):
        p0 = self.current[-1]
        for i in range(1, self.steps + 1):
            t = i / self.steps
            a = (1 - t) ** 3
            b = 3 * (1 - t) ** 2 * t
            c = 3 * (1 - t) * t * t
            d = t ** 3
            self.current.append((a * p0[0] + b * p1[0] + c * p2[0] + d * p3[0],
                                 a * p0[1] + b * p1[1] + c * p2[1] + d * p3[1]))

    def _closePath(self):
        if len(self.current) > 1 and self.current[0] == self.current[-1]:
            self.current.pop()
        if len(self.current) >= 3:
            self.contours.append(self.current)
        self.current = []

    _endPath = _closePath


def signed_area(points):
    return 0.5 * sum(points[i][0] * points[(i + 1) % len(points)][1] - points[(i + 1) % len(points)][0] * points[i][1]
                     for i in range(len(points)))


def parse_path(d):
    """Absolute / relative M, h, v, l, L, z only: what the brand icon uses."""
    tokens = re.findall(r"[MmLlHhVvZz]|-?\d*\.?\d+", d)
    contours, current = [], []
    x = y = 0.0
    cmd = None
    i = 0
    while i < len(tokens):
        t = tokens[i]
        if re.match(r"[A-Za-z]", t):
            cmd = t
            i += 1
            if cmd in "Zz":
                contours.append(current)
                x, y = current[0]
                current = []
            continue
        if cmd in "Mm":
            nx, ny = float(tokens[i]), float(tokens[i + 1])
            i += 2
            if cmd == "m":
                nx, ny = x + nx, y + ny
            x, y = nx, ny
            current = [(x, y)]
            cmd = "l" if cmd == "m" else "L"
        elif cmd in "Ll":
            nx, ny = float(tokens[i]), float(tokens[i + 1])
            i += 2
            x, y = (x + nx, y + ny) if cmd == "l" else (nx, ny)
            current.append((x, y))
        elif cmd in "Hh":
            nx = float(tokens[i])
            i += 1
            x = x + nx if cmd == "h" else nx
            current.append((x, y))
        elif cmd in "Vv":
            ny = float(tokens[i])
            i += 1
            y = y + ny if cmd == "v" else ny
            current.append((x, y))
    return contours


# --- icon: <g transform="translate(tx ty) scale(s)"><path d=.../> ---
group = re.search(r'<g class="logo-fill" transform="translate\(([-\d.]+) ([-\d.]+)\) scale\(([\d.]+)\)">(.*?)</g>', svg)
tx, ty, s = float(group.group(1)), float(group.group(2)), float(group.group(3))
icon = []  # list of (outer, hole or None)
for d in re.findall(r'd="([^"]+)"', group.group(4)):
    contours = [[(tx + px * s, ty + py * s) for px, py in c] for c in parse_path(d)]
    icon.append((contours[0], contours[1] if len(contours) > 1 else None))

# --- wordmark: embedded woff2 subset, laid out per the <text> element ---
woff = base64.b64decode(re.search(r"base64,([A-Za-z0-9+/=]+)\)", svg).group(1))
font = TTFont(io.BytesIO(woff))
text = re.search(r'<text[^>]*>([^<]+)</text>', svg)
attrs = text.group(0)
x0 = float(re.search(r' x="([\d.]+)"', attrs).group(1))
y0 = float(re.search(r' y="([\d.]+)"', attrs).group(1))
size = float(re.search(r'font-size="([\d.]+)"', attrs).group(1))
length = float(re.search(r'textLength="([\d.]+)"', attrs).group(1))
word_spacing = float(re.search(r"word-spacing:(-?[\d.]+)px", attrs).group(1))
upm = font["head"].unitsPerEm
cmap = font.getBestCmap()
glyphs = font.getGlyphSet()
hmtx = font["hmtx"]
word = text.group(1)

advances = []
for ch in word:
    name = cmap[ord(ch)]
    adv = hmtx[name][0] * size / upm
    if ch == " ":
        adv += word_spacing
    advances.append(adv)
# lengthAdjust="spacingAndGlyphs": the whole run, glyphs included, is scaled to textLength.
stretch = length / sum(advances)

letters = []
pen_x = x0
for ch, adv in zip(word, advances):
    name = cmap[ord(ch)]
    pen = FlattenPen(glyphs)
    glyphs[name].draw(pen)
    for contour in pen.contours:
        pts = [(pen_x + gx * size / upm * stretch, y0 - gy * size / upm) for gx, gy in contour]
        letters.append((ch, pts, signed_area(contour)))
    pen_x += adv * stretch

# TrueType outers wind one way and counters the other; with no counters every sign agrees.
holes = [(ch, a) for ch, _, a in letters if (a < 0) != (letters[0][2] < 0)]
if holes:
    # Every wordmark letter (G K N E X T I) is a single solid contour; a counter would need a
    # different fill path in UiDraw.
    raise SystemExit(f"unexpected glyph holes: {holes}")


def fmt(points):
    return ", ".join(f"{{{px:.2f}f, {py:.2f}f}}" for px, py in points)


lines = [
    "// Generated by tools/nextwandering/brand_logo.py from assets/brand/gknext_logo_horizontal.svg.",
    "// The gkNextEngine horizontal lockup as flat polygons in the SVG's 920 x 240 space.",
    "// Do not edit by hand.",
    "static constexpr float kBrandWidth = 920.0f;",
    "static constexpr float kBrandHeight = 240.0f;",
]
icon_min_x = min(p[0] for outer, _ in icon for p in outer)
icon_max_x = max(p[0] for outer, _ in icon for p in outer)
icon_min_y = min(p[1] for outer, _ in icon for p in outer)
icon_max_y = max(p[1] for outer, _ in icon for p in outer)
word_min_x = min(p[0] for _, pts, _ in letters for p in pts)
word_max_x = max(p[0] for _, pts, _ in letters for p in pts)
word_min_y = min(p[1] for _, pts, _ in letters for p in pts)
word_max_y = max(p[1] for _, pts, _ in letters for p in pts)
lines.append(f"static constexpr ImVec4 kBrandIconBounds = {{{icon_min_x:.2f}f, {icon_min_y:.2f}f, {icon_max_x:.2f}f, {icon_max_y:.2f}f}};")
lines.append(f"static constexpr ImVec4 kBrandWordBounds = {{{word_min_x:.2f}f, {word_min_y:.2f}f, {word_max_x:.2f}f, {word_max_y:.2f}f}};")

for i, (outer, hole) in enumerate(icon):
    lines.append(f"static constexpr ImVec2 kBrandIcon{i}[] = {{{fmt(outer)}}};")
    if hole:
        lines.append(f"static constexpr ImVec2 kBrandIcon{i}Hole[] = {{{fmt(hole)}}};")
for i, (ch, pts, _) in enumerate(letters):
    lines.append(f"static constexpr ImVec2 kBrandLetter{i}[] = {{{fmt(pts)}}}; // {ch}")

lines.append("struct FBrandPolygon { const ImVec2* Points; int Count; };")
lines.append("static constexpr FBrandPolygon kBrandLetters[] = {" +
             ", ".join(f"{{kBrandLetter{i}, {len(pts)}}}" for i, (_, pts, _) in enumerate(letters)) + "};")
solid = [i for i, (_, hole) in enumerate(icon) if hole is None]
ring = [i for i, (_, hole) in enumerate(icon) if hole is not None]
lines.append("static constexpr FBrandPolygon kBrandIconSolid[] = {" +
             ", ".join(f"{{kBrandIcon{i}, {len(icon[i][0])}}}" for i in solid) + "};")
lines.append("// Outlined icon shapes: outer and hole share a vertex count and winding, so the band between")
lines.append("// them fills as one quad per edge.")
lines.append("struct FBrandRing { const ImVec2* Outer; const ImVec2* Hole; int Count; };")
for i in ring:
    if len(icon[i][0]) != len(icon[i][1]):
        raise SystemExit("ring outer and hole differ in vertex count")
lines.append("static constexpr FBrandRing kBrandIconRings[] = {" +
             ", ".join(f"{{kBrandIcon{i}, kBrandIcon{i}Hole, {len(icon[i][0])}}}" for i in ring) + "};")

out.write_text("\n".join(lines) + "\n", encoding="utf-8")
print(f"{len(icon)} icon paths, {len(letters)} letter contours -> {out.relative_to(root)}")
