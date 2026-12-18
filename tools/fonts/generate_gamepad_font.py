#!/usr/bin/env python3
"""Generate assets/fonts/gamepad-icons.ttf and src/Modules/NextUI/IconsGamepad.hpp.

Creates a self-contained TrueType icon font (PUA U+EC00..U+ECFF, zero collision with
Font Awesome 6, Roboto, Cousine, or DroidSansFallback) providing both:
  - Standalone solid cutout glyphs (usable inline like Font Awesome via ImGui::Text)
  - Exact-registered multi-layer glyphs (_BG, _RING, _FG) for hardware-authentic
    colored gamepad prompts (charcoal grey button cap + metallic bevel rim + authentic
    button color legends/directions).

Usage:
    python tools/fonts/generate_gamepad_font.py
    python tools/fonts/generate_gamepad_font.py --preview out/gamepad_preview.png
"""

from __future__ import annotations

import argparse
import math
from pathlib import Path
from typing import Iterable, List, Sequence, Tuple

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.cu2quPen import Cu2QuPen
from fontTools.pens.ttGlyphPen import TTGlyphPen

Point = Tuple[float, float]
CubicSegment = Tuple[str, Tuple[Point, ...]]  # ('M', (p,)), ('L', (p,)), ('C', (p1, p2, p3)), ('Z', ())

UPM = 1000
ASCENT = 860
DESCENT = -140
CY = 360.0  # Optical vertical center matching Roboto cap-center and FontAwesome
KAPPA = 0.5522847498307936  # Cubic Bezier circle constant


# ---------------------------------------------------------------------------
# Path / contour primitives (all in Y-up font units)
# ---------------------------------------------------------------------------

def _sample_contour_area(commands: Sequence[CubicSegment]) -> float:
    """Approximate signed area (shoelace). Positive = CW in Y-up, negative = CCW."""
    pts: List[Point] = []
    cur: Point = (0.0, 0.0)
    for cmd, args in commands:
        if cmd == "M":
            cur = args[0]
            pts.append(cur)
        elif cmd == "L":
            cur = args[0]
            pts.append(cur)
        elif cmd == "C":
            p0 = cur
            p1, p2, p3 = args
            for step in range(1, 5):
                t = step / 4.0
                mt = 1.0 - t
                x = mt**3 * p0[0] + 3 * mt**2 * t * p1[0] + 3 * mt * t**2 * p2[0] + t**3 * p3[0]
                y = mt**3 * p0[1] + 3 * mt**2 * t * p1[1] + 3 * mt * t**2 * p2[1] + t**3 * p3[1]
                pts.append((x, y))
            cur = p3
    if len(pts) < 3:
        return 0.0
    area = 0.0
    for i in range(len(pts)):
        x0, y0 = pts[i]
        x1, y1 = pts[(i + 1) % len(pts)]
        area += (x1 - x0) * (y1 + y0)
    return area


def _reverse_contour(commands: Sequence[CubicSegment]) -> List[CubicSegment]:
    """Reverse a closed contour (flips CW <-> CCW)."""
    segs: List[Tuple[str, Point, Tuple[Point, ...]]] = []
    start: Point = (0.0, 0.0)
    cur: Point = (0.0, 0.0)
    for cmd, args in commands:
        if cmd == "M":
            start = args[0]
            cur = start
        elif cmd == "L":
            segs.append(("L", cur, (args[0],)))
            cur = args[0]
        elif cmd == "C":
            segs.append(("C", cur, args))
            cur = args[2]
        elif cmd == "Z":
            if math.hypot(cur[0] - start[0], cur[1] - start[1]) > 1e-4:
                segs.append(("L", cur, (start,)))
    if not segs:
        return list(commands)
    last_end = segs[-1][2][-1]
    out: List[CubicSegment] = [("M", (last_end,))]
    for cmd, p_start, args in reversed(segs):
        if cmd == "L":
            out.append(("L", (p_start,)))
        elif cmd == "C":
            p1, p2, _p3 = args
            out.append(("C", (p2, p1, p_start)))
    out.append(("Z", ()))
    return out


def orient(commands: Sequence[CubicSegment], cw: bool = True) -> List[CubicSegment]:
    """Ensure contour has desired winding (cw=True for solid fill, cw=False for hole)."""
    area = _sample_contour_area(commands)
    is_cw = area > 0.0
    if is_cw == cw:
        return list(commands)
    return _reverse_contour(commands)


def poly_contour(pts: Sequence[Point], cw: bool = True) -> List[CubicSegment]:
    cmds: List[CubicSegment] = [("M", (pts[0],))]
    for p in pts[1:]:
        cmds.append(("L", (p,)))
    cmds.append(("Z", ()))
    return orient(cmds, cw)


def circle_contour(cx: float, cy: float, r: float, cw: bool = True) -> List[CubicSegment]:
    k = r * KAPPA
    # CW in Y-up: top -> right -> bottom -> left -> top
    cmds: List[CubicSegment] = [
        ("M", ((cx, cy + r),)),
        ("C", ((cx + k, cy + r), (cx + r, cy + k), (cx + r, cy))),
        ("C", ((cx + r, cy - k), (cx + k, cy - r), (cx, cy - r))),
        ("C", ((cx - k, cy - r), (cx - r, cy - k), (cx - r, cy))),
        ("C", ((cx - r, cy + k), (cx - k, cy + r), (cx, cy + r))),
        ("Z", ()),
    ]
    return orient(cmds, cw)


def rounded_rect_contour(
    x0: float,
    y0: float,
    x1: float,
    y1: float,
    radii: float | Tuple[float, float, float, float],
    cw: bool = True,
) -> List[CubicSegment]:
    """Rounded rectangle. radii = r or (r_bl, r_br, r_tr, r_tl)."""
    if isinstance(radii, (int, float)):
        r_bl = r_br = r_tr = r_tl = float(radii)
    else:
        r_bl, r_br, r_tr, r_tl = (float(v) for v in radii)
    w = x1 - x0
    h = y1 - y0
    # Clamp radii so adjacent corners never overlap
    r_bl = min(r_bl, w * 0.49, h * 0.49)
    r_br = min(r_br, w * 0.49, h * 0.49)
    r_tr = min(r_tr, w * 0.49, h * 0.49)
    r_tl = min(r_tl, w * 0.49, h * 0.49)
    if r_tl + r_tr > w:
        s = w / (r_tl + r_tr)
        r_tl *= s
        r_tr *= s
    if r_bl + r_br > w:
        s = w / (r_bl + r_br)
        r_bl *= s
        r_br *= s
    if r_tl + r_bl > h:
        s = h / (r_tl + r_bl)
        r_tl *= s
        r_bl *= s
    if r_tr + r_br > h:
        s = h / (r_tr + r_br)
        r_tr *= s
        r_br *= s

    cmds: List[CubicSegment] = [("M", ((x0 + r_tl, y1),))]
    # Top edge -> TR corner
    cmds.append(("L", ((x1 - r_tr, y1),)))
    if r_tr > 0.5:
        k = r_tr * KAPPA
        cmds.append(("C", ((x1 - r_tr + k, y1), (x1, y1 - r_tr + k), (x1, y1 - r_tr))))
    # Right edge -> BR corner
    cmds.append(("L", ((x1, y0 + r_br),)))
    if r_br > 0.5:
        k = r_br * KAPPA
        cmds.append(("C", ((x1, y0 + r_br - k), (x1 - r_br + k, y0), (x1 - r_br, y0))))
    # Bottom edge -> BL corner
    cmds.append(("L", ((x0 + r_bl, y0),)))
    if r_bl > 0.5:
        k = r_bl * KAPPA
        cmds.append(("C", ((x0 + r_bl - k, y0), (x0, y0 + r_bl - k), (x0, y0 + r_bl))))
    # Left edge -> TL corner
    cmds.append(("L", ((x0, y1 - r_tl),)))
    if r_tl > 0.5:
        k = r_tl * KAPPA
        cmds.append(("C", ((x0, y1 - r_tl + k), (x0 + r_tl - k, y1), (x0 + r_tl, y1))))
    cmds.append(("Z", ()))
    return orient(cmds, cw)


def rounded_polygon_contour(pts: Sequence[Point], radii: Sequence[float] | float, cw: bool = True) -> List[CubicSegment]:
    """Polygon with per-vertex corner rounding using smooth cubic Beziers."""
    n = len(pts)
    if isinstance(radii, (int, float)):
        r_list = [float(radii)] * n
    else:
        r_list = [float(v) for v in radii]

    cmds: List[CubicSegment] = []
    for i in range(n):
        p_prev = pts[(i - 1) % n]
        p_curr = pts[i]
        p_next = pts[(i + 1) % n]
        r = r_list[i]

        v1 = (p_prev[0] - p_curr[0], p_prev[1] - p_curr[1])
        v2 = (p_next[0] - p_curr[0], p_next[1] - p_curr[1])
        l1 = math.hypot(*v1)
        l2 = math.hypot(*v2)
        if r <= 0.5 or l1 < 1e-3 or l2 < 1e-3:
            if i == 0:
                cmds.append(("M", (p_curr,)))
            else:
                cmds.append(("L", (p_curr,)))
            continue
        d = min(r, l1 * 0.45, l2 * 0.45)
        a = (p_curr[0] + v1[0] / l1 * d, p_curr[1] + v1[1] / l1 * d)
        b = (p_curr[0] + v2[0] / l2 * d, p_curr[1] + v2[1] / l2 * d)
        # Cubic control points pulling ~58% toward corner
        c1 = (a[0] + (p_curr[0] - a[0]) * 0.58, a[1] + (p_curr[1] - a[1]) * 0.58)
        c2 = (b[0] + (p_curr[0] - b[0]) * 0.58, b[1] + (p_curr[1] - b[1]) * 0.58)
        if i == 0:
            cmds.append(("M", (a,)))
        else:
            cmds.append(("L", (a,)))
        cmds.append(("C", (c1, c2, b)))
    cmds.append(("Z", ()))
    return orient(cmds, cw)


def mirror_contour_x(commands: Sequence[CubicSegment], axis_x: float, cw: bool = True) -> List[CubicSegment]:
    out: List[CubicSegment] = []
    for cmd, args in commands:
        if cmd in ("M", "L", "C"):
            out.append((cmd, tuple((2.0 * axis_x - p[0], p[1]) for p in args)))
        else:
            out.append((cmd, ()))
    return orient(out, cw)


def transform_contour(
    commands: Sequence[CubicSegment],
    sx: float = 1.0,
    sy: float = 1.0,
    tx: float = 0.0,
    ty: float = 0.0,
    cw: bool | None = None,
) -> List[CubicSegment]:
    out: List[CubicSegment] = []
    for cmd, args in commands:
        if cmd in ("M", "L", "C"):
            out.append((cmd, tuple((p[0] * sx + tx, p[1] * sy + ty) for p in args)))
        else:
            out.append((cmd, ()))
    if cw is not None:
        return orient(out, cw)
    return out


def flip_contours(contours: Sequence[List[CubicSegment]]) -> List[List[CubicSegment]]:
    """Invert winding of every contour (turns solid glyph into cutout hole)."""
    return [_reverse_contour(c) for c in contours]


# ---------------------------------------------------------------------------
# Hardware Silhouette Builders
# ---------------------------------------------------------------------------

def dpad_cross_contour(cx: float, cy: float, outer: float, arm_half: float, outer_r: float, inner_r: float, cw: bool = True) -> List[CubicSegment]:
    """12-vertex authentic D-pad cross with rounded tips and gentle inner fillets."""
    o = outer
    a = arm_half
    pts = [
        (cx - a, cy + o),  # 0: top-left tip
        (cx + a, cy + o),  # 1: top-right tip
        (cx + a, cy + a),  # 2: inner TR
        (cx + o, cy + a),  # 3: right-top tip
        (cx + o, cy - a),  # 4: right-bottom tip
        (cx + a, cy - a),  # 5: inner BR
        (cx + a, cy - o),  # 6: bottom-right tip
        (cx - a, cy - o),  # 7: bottom-left tip
        (cx - a, cy - a),  # 8: inner BL
        (cx - o, cy - a),  # 9: left-bottom tip
        (cx - o, cy + a),  # 10: left-top tip
        (cx - a, cy + a),  # 11: inner TL
    ]
    radii = [
        outer_r, outer_r, inner_r,
        outer_r, outer_r, inner_r,
        outer_r, outer_r, inner_r,
        outer_r, outer_r, inner_r,
    ]
    return rounded_polygon_contour(pts, radii, cw=cw)


def dpad_arm_highlight(cx: float, cy: float, direction: str, cw: bool = True) -> List[CubicSegment]:
    """Illuminated directional arm pad + inward bevel tip for D-pad directions."""
    # Hugs cleanly inside the cross border (outer=415, border=46 -> inner edge at 369, arm half=152-46=106)
    inner_reach = 362.0
    start = 104.0
    half_w = 100.0
    tip_r = 30.0
    base_r = 14.0
    if direction == "up":
        pts = [
            (cx - half_w, cy + inner_reach),
            (cx + half_w, cy + inner_reach),
            (cx + half_w, cy + start + 34.0),
            (cx, cy + start - 26.0),
            (cx - half_w, cy + start + 34.0),
        ]
        radii = [tip_r, tip_r, base_r, 12.0, base_r]
    elif direction == "down":
        pts = [
            (cx - half_w, cy - start - 34.0),
            (cx, cy - start + 26.0),
            (cx + half_w, cy - start - 34.0),
            (cx + half_w, cy - inner_reach),
            (cx - half_w, cy - inner_reach),
        ]
        radii = [base_r, 12.0, base_r, tip_r, tip_r]
    elif direction == "left":
        pts = [
            (cx - inner_reach, cy + half_w),
            (cx - start - 34.0, cy + half_w),
            (cx - start + 26.0, cy),
            (cx - start - 34.0, cy - half_w),
            (cx - inner_reach, cy - half_w),
        ]
        radii = [tip_r, base_r, 12.0, base_r, tip_r]
    elif direction == "right":
        pts = [
            (cx + start + 34.0, cy + half_w),
            (cx + inner_reach, cy + half_w),
            (cx + inner_reach, cy - half_w),
            (cx + start + 34.0, cy - half_w),
            (cx + start - 26.0, cy),
        ]
        radii = [base_r, tip_r, tip_r, base_r, 12.0]
    else:
        raise ValueError(direction)
    return rounded_polygon_contour(pts, radii, cw=cw)


def bumper_contour(cx: float, cy: float, is_left: bool, inset: float = 0.0, cw: bool = True) -> List[CubicSegment]:
    """Contoured Xbox-style shoulder bumper (LB curved on top-left, RB mirrored)."""
    x0 = cx - 580.0 + inset
    x1 = cx + 580.0 - inset
    y0 = cy - 275.0 + inset
    y1 = cy + 275.0 - inset
    outer_r = max(30.0, 260.0 - inset)
    inner_r = max(24.0, 88.0 - inset * 0.7)
    bot_outer_r = max(24.0, 110.0 - inset * 0.7)
    if is_left:
        radii = (bot_outer_r, inner_r, inner_r, outer_r)  # (bl, br, tr, tl)
    else:
        radii = (inner_r, bot_outer_r, outer_r, inner_r)
    return rounded_rect_contour(x0, y0, x1, y1, radii, cw=cw)


def trigger_contour(cx: float, cy: float, is_left: bool, inset: float = 0.0, cw: bool = True) -> List[CubicSegment]:
    """Contoured Xbox-style analog trigger (LT angled left, RT mirrored)."""
    # Asymmetric trapezoid with generous top shoulder curve and broad bottom curve
    pts = [
        (cx - 255.0 + inset * 0.85, cy + 390.0 - inset),  # top-left (sloped inward)
        (cx + 390.0 - inset, cy + 390.0 - inset),          # top-right (inner edge)
        (cx + 390.0 - inset, cy - 385.0 + inset),          # bottom-right
        (cx - 425.0 + inset, cy - 385.0 + inset),          # bottom-left (wider grip)
        (cx - 425.0 + inset, cy + 20.0),                   # mid-left shoulder knee
    ]
    radii = [
        max(30.0, 180.0 - inset),
        max(24.0, 95.0 - inset * 0.7),
        max(24.0, 105.0 - inset * 0.7),
        max(24.0, 115.0 - inset * 0.7),
        max(24.0, 160.0 - inset * 0.5),
    ]
    c = rounded_polygon_contour(pts, radii, cw=cw)
    if not is_left:
        c = mirror_contour_x(c, cx, cw=cw)
    return c


# ---------------------------------------------------------------------------
# Bold Geometric Hardware Letter Glyphs (normalized in [-1, 1] x [-1, 1])
# ---------------------------------------------------------------------------

def _letter_contours_norm(ch: str) -> List[List[CubicSegment]]:
    """Return contours for bold geometric sans-serif letters in box [-1..1] x [-1..1]."""
    if ch == "A":
        outer = poly_contour([
            (-0.18, 1.00),
            (0.18, 1.00),
            (0.92, -1.00),
            (0.50, -1.00),
            (0.35, -0.56),
            (-0.35, -0.56),
            (-0.50, -1.00),
            (-0.92, -1.00),
        ], cw=True)
        hole = poly_contour([
            (0.00, 0.44),
            (0.24, -0.24),
            (-0.24, -0.24),
        ], cw=False)
        return [outer, hole]

    if ch == "B":
        # Clean bold geometric B with rounded right bowls
        outer = [
            ("M", ((-0.74, 1.00),)),
            ("L", ((0.14, 1.00),)),
            ("C", ((0.64, 1.00), (0.86, 0.78), (0.86, 0.44))),
            ("C", ((0.86, 0.18), (0.72, 0.04), (0.48, 0.00))),
            ("C", ((0.76, -0.05), (0.92, -0.22), (0.92, -0.50))),
            ("C", ((0.92, -0.84), (0.64, -1.00), (0.16, -1.00))),
            ("L", ((-0.74, -1.00),)),
            ("Z", ()),
        ]
        hole_top = rounded_rect_contour(-0.36, 0.15, 0.44, 0.68, (0.0, 0.24, 0.24, 0.0), cw=False)
        hole_bot = rounded_rect_contour(-0.36, -0.68, 0.50, -0.14, (0.0, 0.26, 0.26, 0.0), cw=False)
        return [orient(outer, True), hole_top, hole_bot]

    if ch == "X":
        outer = poly_contour([
            (-0.86, 1.00),
            (-0.40, 1.00),
            (0.00, 0.34),
            (0.40, 1.00),
            (0.86, 1.00),
            (0.26, 0.02),
            (0.90, -1.00),
            (0.42, -1.00),
            (0.00, -0.30),
            (-0.42, -1.00),
            (-0.90, -1.00),
            (-0.26, 0.02),
        ], cw=True)
        return [outer]

    if ch == "Y":
        outer = poly_contour([
            (-0.90, 1.00),
            (-0.44, 1.00),
            (0.00, 0.20),
            (0.44, 1.00),
            (0.90, 1.00),
            (0.20, -0.16),
            (0.20, -1.00),
            (-0.20, -1.00),
            (-0.20, -0.16),
        ], cw=True)
        return [outer]

    if ch == "L":
        outer = poly_contour([
            (-0.72, 1.00),
            (-0.30, 1.00),
            (-0.30, -0.64),
            (0.74, -0.64),
            (0.74, -1.00),
            (-0.72, -1.00),
        ], cw=True)
        return [outer]

    if ch == "R":
        outer = [
            ("M", ((-0.78, 1.00),)),
            ("L", ((0.14, 1.00),)),
            ("C", ((0.64, 1.00), (0.86, 0.74), (0.86, 0.36))),
            ("C", ((0.86, 0.06), (0.70, -0.16), (0.42, -0.24))),
            ("L", ((0.90, -1.00),)),
            ("L", ((0.44, -1.00),)),
            ("L", ((0.02, -0.28),)),
            ("L", ((-0.38, -0.28),)),
            ("L", ((-0.38, -1.00),)),
            ("L", ((-0.78, -1.00),)),
            ("Z", ()),
        ]
        hole = rounded_rect_contour(-0.38, 0.04, 0.44, 0.66, (0.0, 0.28, 0.28, 0.0), cw=False)
        return [orient(outer, True), hole]

    if ch == "T":
        outer = poly_contour([
            (-0.84, 1.00),
            (0.84, 1.00),
            (0.84, 0.64),
            (0.22, 0.64),
            (0.22, -1.00),
            (-0.22, -1.00),
            (-0.22, 0.64),
            (-0.84, 0.64),
        ], cw=True)
        return [outer]

    if ch == "3":
        # Crisp bold geometric '3'
        outer = [
            ("M", ((-0.70, 0.56),)),
            ("C", ((-0.62, 0.88), (-0.32, 1.02), (0.08, 1.02))),
            ("C", ((0.54, 1.02), (0.82, 0.80), (0.82, 0.46))),
            ("C", ((0.82, 0.22), (0.66, 0.06), (0.40, 0.02))),
            ("C", ((0.70, -0.04), (0.88, -0.22), (0.88, -0.48))),
            ("C", ((0.88, -0.84), (0.56, -1.02), (0.06, -1.02))),
            ("C", ((-0.36, -1.02), (-0.68, -0.86), (-0.76, -0.52))),
            ("L", ((-0.38, -0.44),)),
            ("C", ((-0.32, -0.62), (-0.16, -0.70), (0.06, -0.70))),
            ("C", ((0.30, -0.70), (0.46, -0.60), (0.46, -0.44))),
            ("C", ((0.46, -0.26), (0.30, -0.16), (-0.02, -0.16))),
            ("L", ((-0.22, -0.16),)),
            ("L", ((-0.22, 0.16),)),
            ("L", ((-0.04, 0.16),)),
            ("C", ((0.24, 0.16), (0.40, 0.26), (0.40, 0.44))),
            ("C", ((0.40, 0.60), (0.26, 0.70), (0.06, 0.70))),
            ("C", ((-0.14, 0.70), (-0.28, 0.62), (-0.34, 0.46))),
            ("Z", ()),
        ]
        return [orient(outer, True)]

    raise ValueError(f"Unsupported letter: {ch}")


def letter_contours(ch: str, cx: float, cy: float, half_w: float, half_h: float) -> List[List[CubicSegment]]:
    return [transform_contour(c, half_w, half_h, cx, cy) for c in _letter_contours_norm(ch)]


def text_pair_contours(
    pair: str,
    cx: float,
    cy: float,
    half_h: float,
    char_half_w: float,
    gap: float,
) -> List[List[CubicSegment]]:
    c0, c1 = pair[0], pair[1]
    out: List[List[CubicSegment]] = []
    out.extend(letter_contours(c0, cx - char_half_w - gap * 0.5, cy, char_half_w, half_h))
    out.extend(letter_contours(c1, cx + char_half_w + gap * 0.5, cy, char_half_w, half_h))
    return out


# ---------------------------------------------------------------------------
# Symbol Foreground Builders (View, Menu, PlayStation shapes, Stick press)
# ---------------------------------------------------------------------------

def view_symbol_contours(cx: float, cy: float, scale: float = 1.0) -> List[List[CubicSegment]]:
    """Xbox View button icon: two overlapping rounded windows."""
    s = scale
    # Back (top-left) window frame: L-shaped open top-left bracket around front window
    # Front (bottom-right) hollow window
    t = 44.0 * s
    fw_x0, fw_y0, fw_x1, fw_y1 = cx - 44 * s, cy - 182 * s, cx + 202 * s, cy + 44 * s
    bw_x0, bw_y0, bw_x1, bw_y1 = cx - 202 * s, cy - 44 * s, cx + 44 * s, cy + 182 * s
    pad = 22.0 * s

    # Front hollow rectangle
    front_outer = rounded_rect_contour(fw_x0, fw_y0, fw_x1, fw_y1, 24 * s, cw=True)
    front_inner = rounded_rect_contour(fw_x0 + t, fw_y0 + t, fw_x1 - t, fw_y1 - t, 8 * s, cw=False)

    # Back window L-contour (leaves clean gap around front window)
    cut_x = fw_x0 - pad
    cut_y = fw_y1 + pad
    back = poly_contour([
        (bw_x0, bw_y1),
        (bw_x1, bw_y1),
        (bw_x1, cut_y),
        (bw_x1 - t, cut_y),
        (bw_x1 - t, bw_y1 - t),
        (bw_x0 + t, bw_y1 - t),
        (bw_x0 + t, bw_y0 + t),
        (cut_x, bw_y0 + t),
        (cut_x, bw_y0),
        (bw_x0, bw_y0),
    ], cw=True)
    return [front_outer, front_inner, back]


def menu_symbol_contours(cx: float, cy: float, scale: float = 1.0) -> List[List[CubicSegment]]:
    """Xbox Menu/Start button icon: three crisp horizontal bars."""
    s = scale
    hw = 178.0 * s
    bh = 48.0 * s
    dy = 122.0 * s
    r = 22.0 * s
    return [
        rounded_rect_contour(cx - hw, cy + dy - bh * 0.5, cx + hw, cy + dy + bh * 0.5, r, cw=True),
        rounded_rect_contour(cx - hw, cy - bh * 0.5, cx + hw, cy + bh * 0.5, r, cw=True),
        rounded_rect_contour(cx - hw, cy - dy - bh * 0.5, cx + hw, cy - dy + bh * 0.5, r, cw=True),
    ]


def dpad_all_arrows_contours(cx: float, cy: float) -> List[List[CubicSegment]]:
    """Four crisp directional chevrons/triangles inside the 4 arms of a neutral D-pad."""
    tip = 326.0
    base = 205.0
    hw = 78.0
    return [
        poly_contour([(cx, cy + tip), (cx + hw, cy + base), (cx - hw, cy + base)], cw=True),  # Up
        poly_contour([(cx, cy - tip), (cx - hw, cy - base), (cx + hw, cy - base)], cw=True),  # Down
        poly_contour([(cx - tip, cy), (cx - base, cy + hw), (cx - base, cy - hw)], cw=True),  # Left
        poly_contour([(cx + tip, cy), (cx + base, cy - hw), (cx + base, cy + hw)], cw=True),  # Right
        circle_contour(cx, cy, 46.0, cw=True),  # Center dimple
    ]


def stick_click_chevron(cx: float, cy: float) -> List[CubicSegment]:
    """Subtle downward press-in chevron below stick letter for L3/R3."""
    y_top = cy - 178.0
    y_mid = cy - 262.0
    w = 130.0
    t = 40.0
    return poly_contour([
        (cx - w, y_top),
        (cx - w + t * 0.85, y_top),
        (cx, y_mid + t * 0.9),
        (cx + w - t * 0.85, y_top),
        (cx + w, y_top),
        (cx, y_mid),
    ], cw=True)


def ps_symbol_contours(kind: str, cx: float, cy: float, r: float = 210.0) -> List[List[CubicSegment]]:
    """PlayStation Cross, Circle, Square, Triangle symbols."""
    t = 58.0
    if kind == "circle":
        return [circle_contour(cx, cy, r, cw=True), circle_contour(cx, cy, r - t, cw=False)]
    if kind == "square":
        s = r * 0.88
        return [
            rounded_rect_contour(cx - s, cy - s, cx + s, cy + s, 26.0, cw=True),
            rounded_rect_contour(cx - s + t, cy - s + t, cx + s - t, cy + s - t, 10.0, cw=False),
        ]
    if kind == "triangle":
        # Equilateral triangle optically centered
        top_y = cy + r * 1.02
        bot_y = cy - r * 0.78
        hw = r * 1.04
        outer = poly_contour([(cx, top_y), (cx + hw, bot_y), (cx - hw, bot_y)], cw=True)
        inner = poly_contour([(cx, top_y - t * 1.75), (cx + hw - t * 1.48, bot_y + t * 0.86), (cx - hw + t * 1.48, bot_y + t * 0.86)], cw=False)
        return [outer, inner]
    if kind == "cross":
        return letter_contours("X", cx, cy, r * 0.95, r * 0.95)
    raise ValueError(kind)


# ---------------------------------------------------------------------------
# Glyph Table Definition
# ---------------------------------------------------------------------------

def build_glyph_specs() -> List[Tuple[int, str, int, List[List[CubicSegment]]]]:
    """Return list of (codepoint, macro_suffix, advance_width, contours)."""
    specs: List[Tuple[int, str, int, List[List[CubicSegment]]]] = []
    next_cp = 0xEC00

    def add(name: str, adv: int, contours: List[List[CubicSegment]]) -> None:
        nonlocal next_cp
        specs.append((next_cp, name, adv, contours))
        next_cp += 1

    # --- 1. Face button layers (circle cap + metallic rim + A/B/X/Y + PS symbols) ---
    W_FACE = 960
    CX_F = W_FACE * 0.5
    R_FACE = 408.0
    RING_T = 50.0
    add("CIRCLE_BG", W_FACE, [circle_contour(CX_F, CY, R_FACE, cw=True)])
    add("CIRCLE_RING", W_FACE, [
        circle_contour(CX_F, CY, R_FACE, cw=True),
        circle_contour(CX_F, CY, R_FACE - RING_T, cw=False),
    ])
    for ch, dx, dy in [("A", 0.0, 12.0), ("B", 8.0, 0.0), ("X", 0.0, 0.0), ("Y", 0.0, -4.0)]:
        fg = letter_contours(ch, CX_F + dx, CY + dy, 200.0, 212.0)
        add(f"{ch}_FG", W_FACE, fg)
        # Standalone cutout icon (usable single-color like FontAwesome)
        add(ch, W_FACE, [circle_contour(CX_F, CY, R_FACE, cw=True), *flip_contours(fg)])

    # PlayStation symbols (engine-wide reuse)
    for kind, label in [("cross", "PS_CROSS"), ("circle", "PS_CIRCLE"), ("square", "PS_SQUARE"), ("triangle", "PS_TRIANGLE")]:
        fg = ps_symbol_contours(kind, CX_F, CY, 206.0)
        add(f"{label}_FG", W_FACE, fg)
        add(label, W_FACE, [circle_contour(CX_F, CY, R_FACE, cw=True), *flip_contours(fg)])

    # --- 2. D-Pad cross + directional highlights ---
    W_DPAD = 1000
    CX_D = W_DPAD * 0.5
    D_OUTER = 415.0
    D_ARM = 152.0
    D_OR = 52.0
    D_IR = 26.0
    D_BORDER = 46.0
    dpad_outer = dpad_cross_contour(CX_D, CY, D_OUTER, D_ARM, D_OR, D_IR, cw=True)
    dpad_inner = dpad_cross_contour(CX_D, CY, D_OUTER - D_BORDER, D_ARM - D_BORDER, max(16.0, D_OR - 24.0), D_IR + 10.0, cw=False)
    add("DPAD_BG", W_DPAD, [dpad_outer])
    add("DPAD_RING", W_DPAD, [dpad_outer, dpad_inner])

    dpad_all_fg = dpad_all_arrows_contours(CX_D, CY)
    add("DPAD_FG", W_DPAD, dpad_all_fg)
    add("DPAD", W_DPAD, [dpad_outer, *flip_contours(dpad_all_fg)])

    arm_up = dpad_arm_highlight(CX_D, CY, "up", cw=True)
    arm_dn = dpad_arm_highlight(CX_D, CY, "down", cw=True)
    arm_lt = dpad_arm_highlight(CX_D, CY, "left", cw=True)
    arm_rt = dpad_arm_highlight(CX_D, CY, "right", cw=True)
    for name, arms in [
        ("DPAD_UP", [arm_up]),
        ("DPAD_DOWN", [arm_dn]),
        ("DPAD_LEFT", [arm_lt]),
        ("DPAD_RIGHT", [arm_rt]),
        ("DPAD_UD", [arm_up, arm_dn]),
        ("DPAD_LR", [arm_lt, arm_rt]),
    ]:
        add(f"{name}_FG", W_DPAD, arms)
        add(name, W_DPAD, [dpad_outer, *flip_contours(arms)])

    # --- 3. Shoulder Bumpers (LB / RB) ---
    W_BUMP = 1320
    CX_B = W_BUMP * 0.5
    B_BORDER = 48.0
    for is_left, name in [(True, "LB"), (False, "RB")]:
        bg = bumper_contour(CX_B, CY, is_left, inset=0.0, cw=True)
        ring_in = bumper_contour(CX_B, CY, is_left, inset=B_BORDER, cw=False)
        shift_x = 18.0 if is_left else -18.0
        fg = text_pair_contours(name, CX_B + shift_x, CY - 6.0, 150.0, 134.0, 28.0)
        add(f"{name}_BG", W_BUMP, [bg])
        add(f"{name}_RING", W_BUMP, [bg, ring_in])
        add(f"{name}_FG", W_BUMP, fg)
        add(name, W_BUMP, [bg, *flip_contours(fg)])

    # --- 4. Analog Triggers (LT / RT) ---
    W_TRIG = 1040
    CX_T = W_TRIG * 0.5
    T_BORDER = 48.0
    for is_left, name in [(True, "LT"), (False, "RT")]:
        bg = trigger_contour(CX_T, CY, is_left, inset=0.0, cw=True)
        ring_in = trigger_contour(CX_T, CY, is_left, inset=T_BORDER, cw=False)
        shift_x = 10.0 if is_left else -10.0
        fg = text_pair_contours(name, CX_T + shift_x, CY - 32.0, 166.0, 134.0, 22.0)
        add(f"{name}_BG", W_TRIG, [bg])
        add(f"{name}_RING", W_TRIG, [bg, ring_in])
        add(f"{name}_FG", W_TRIG, fg)
        add(name, W_TRIG, [bg, *flip_contours(fg)])

    # --- 5. Analog Sticks (LS / RS / L3 / R3) ---
    W_STK = 1020
    CX_S = W_STK * 0.5
    R_STK_OUT = 414.0
    R_STK_MID_O = 294.0
    R_STK_MID_I = 252.0
    add("STICK_BG", W_STK, [circle_contour(CX_S, CY, R_STK_OUT, cw=True)])
    # Double-concentric ring: outer collar + inner thumb-cap rim
    add("STICK_RING", W_STK, [
        circle_contour(CX_S, CY, R_STK_OUT, cw=True),
        circle_contour(CX_S, CY, R_STK_OUT - 44.0, cw=False),
        circle_contour(CX_S, CY, R_STK_MID_O, cw=True),
        circle_contour(CX_S, CY, R_STK_MID_I, cw=False),
    ])
    for ch, name in [("L", "LS"), ("R", "RS")]:
        fg = letter_contours(ch, CX_S + (8.0 if ch == "L" else 6.0), CY, 138.0, 154.0)
        add(f"{name}_FG", W_STK, fg)
        add(name, W_STK, [
            circle_contour(CX_S, CY, R_STK_OUT, cw=True),
            circle_contour(CX_S, CY, R_STK_MID_O + 10.0, cw=False),
            circle_contour(CX_S, CY, R_STK_MID_I, cw=True),
            *flip_contours(fg),
        ])

    # L3 / R3: outer ring + L3/R3 legend + downward click chevron
    add("STICK_CLICK_RING", W_STK, [
        circle_contour(CX_S, CY, R_STK_OUT, cw=True),
        circle_contour(CX_S, CY, R_STK_OUT - 48.0, cw=False),
    ])
    for ch, name in [("L", "L3"), ("R", "R3")]:
        fg = text_pair_contours(name, CX_S, CY + 50.0, 148.0, 118.0, 22.0)
        fg.append(stick_click_chevron(CX_S, CY))
        add(f"{name}_FG", W_STK, fg)
        add(name, W_STK, [circle_contour(CX_S, CY, R_STK_OUT, cw=True), *flip_contours(fg)])

    # --- 6. Center Buttons (VIEW & MENU / START) ---
    W_SYS = 940
    CX_Y = W_SYS * 0.5
    R_SYS = 378.0
    add("SYS_BG", W_SYS, [circle_contour(CX_Y, CY, R_SYS, cw=True)])
    add("SYS_RING", W_SYS, [
        circle_contour(CX_Y, CY, R_SYS, cw=True),
        circle_contour(CX_Y, CY, R_SYS - 46.0, cw=False),
    ])
    view_fg = view_symbol_contours(CX_Y, CY, scale=0.96)
    add("VIEW_FG", W_SYS, view_fg)
    add("VIEW", W_SYS, [circle_contour(CX_Y, CY, R_SYS, cw=True), *flip_contours(view_fg)])

    menu_fg = menu_symbol_contours(CX_Y, CY, scale=0.96)
    add("MENU_FG", W_SYS, menu_fg)
    add("MENU", W_SYS, [circle_contour(CX_Y, CY, R_SYS, cw=True), *flip_contours(menu_fg)])

    return specs


# ---------------------------------------------------------------------------
# TTF & C++ Header Generation
# ---------------------------------------------------------------------------

def draw_to_tt_glyph(contours: Sequence[Sequence[CubicSegment]]):
    tt_pen = TTGlyphPen(None)
    q_pen = Cu2QuPen(tt_pen, max_err=1.0, reverse_direction=False)
    for contour in contours:
        started = False
        for cmd, args in contour:
            if cmd == "M":
                q_pen.moveTo(args[0])
                started = True
            elif cmd == "L":
                q_pen.lineTo(args[0])
            elif cmd == "C":
                q_pen.curveTo(args[0], args[1], args[2])
            elif cmd == "Z":
                if started:
                    q_pen.closePath()
                    started = False
        if started:
            q_pen.closePath()
    return tt_pen.glyph()


def generate_font(out_ttf: Path, out_hpp: Path) -> List[Tuple[int, str, int, List[List[CubicSegment]]]]:
    specs = build_glyph_specs()

    glyph_order = [".notdef"] + [f"gp_{name.lower()}" for _, name, _, _ in specs]
    cmap = {cp: f"gp_{name.lower()}" for cp, name, _, _ in specs}

    glyf_dict = {}
    hmtx_dict = {}

    # Empty .notdef box
    notdef_contours = [
        rounded_rect_contour(120, 0, 580, 720, 0, cw=True),
        rounded_rect_contour(180, 60, 520, 660, 0, cw=False),
    ]
    glyf_dict[".notdef"] = draw_to_tt_glyph(notdef_contours)
    hmtx_dict[".notdef"] = (700, 120)

    for _cp, name, adv, contours in specs:
        gname = f"gp_{name.lower()}"
        g = draw_to_tt_glyph(contours)
        g.recalcBounds(None)
        glyf_dict[gname] = g
        lsb = g.xMin if g.numberOfContours > 0 else 0
        hmtx_dict[gname] = (adv, lsb)

    fb = FontBuilder(UPM, isTTF=True)
    fb.setupGlyphOrder(glyph_order)
    fb.setupCharacterMap(cmap)
    fb.setupGlyf(glyf_dict)
    fb.setupHorizontalMetrics(hmtx_dict)
    fb.setupHorizontalHeader(ascent=ASCENT, descent=DESCENT)
    fb.setupNameTable({
        "familyName": "GkNext Gamepad Icons",
        "styleName": "Regular",
        "uniqueFontIdentifier": "GkNext-Gamepad-Icons-1.0",
        "fullName": "GkNext Gamepad Icons Regular",
        "version": "Version 1.0",
        "psName": "GkNextGamepadIcons-Regular",
    })
    fb.setupOS2(
        sTypoAscender=ASCENT,
        sTypoDescender=DESCENT,
        sTypoLineGap=0,
        usWinAscent=ASCENT,
        usWinDescent=abs(DESCENT),
        sxHeight=500,
        sCapHeight=720,
    )
    fb.setupPost()

    out_ttf.parent.mkdir(parents=True, exist_ok=True)
    fb.save(str(out_ttf))

    # Generate C++ header matching FontAwesome macro style
    min_cp = specs[0][0]
    max_cp = specs[-1][0]
    lines = [
        "// Generated by tools/fonts/generate_gamepad_font.py — DO NOT EDIT MANUALLY.",
        "// Custom gamepad hardware icon font: assets/fonts/gamepad-icons.ttf",
        "// Unicode PUA range U+EC00..U+ECFF (disjoint from Font Awesome 6 / Roboto / CJK).",
        "",
        "#pragma once",
        "",
        '#define FONT_ICON_FILE_NAME_GP "assets/fonts/gamepad-icons.ttf"',
        "",
        f"#define ICON_MIN_GP 0x{min_cp:04x}",
        f"#define ICON_MAX_GP 0x{max_cp:04x}",
        "",
    ]
    for cp, name, _adv, _contours in specs:
        utf8_bytes = chr(cp).encode("utf-8")
        escaped = "".join(f"\\x{b:02x}" for b in utf8_bytes)
        lines.append(f'#define ICON_GP_{name} "{escaped}" // U+{cp:04X}')
    lines.append("")

    out_hpp.parent.mkdir(parents=True, exist_ok=True)
    out_hpp.write_text("\n".join(lines), encoding="utf-8")
    print(f"Wrote {out_ttf} ({out_ttf.stat().st_size} bytes, {len(specs)} glyphs)")
    print(f"Wrote {out_hpp} (U+{min_cp:04X}..U+{max_cp:04X})")
    return specs


# ---------------------------------------------------------------------------
# Visual Contact Sheet Preview (using Pillow + FreeType)
# ---------------------------------------------------------------------------

def render_preview(ttf_path: Path, specs, out_png: Path) -> None:
    from PIL import Image, ImageDraw, ImageFont

    by_name = {name: chr(cp) for cp, name, _, _ in specs}

    W, H = 1400, 920
    img = Image.new("RGBA", (W, H), (16, 20, 26, 255))
    draw = ImageDraw.Draw(img)

    # Hardware color palette
    COL_BG = (44, 49, 57, 255)
    COL_RING = (138, 148, 162, 255)
    COL_WHITE = (234, 240, 246, 255)
    COL_A = (94, 214, 108, 255)
    COL_B = (242, 92, 84, 255)
    COL_X = (78, 168, 255, 255)
    COL_Y = (248, 198, 52, 255)

    layered_items = [
        ("A", "CIRCLE_BG", "CIRCLE_RING", "A_FG", COL_A),
        ("B", "CIRCLE_BG", "CIRCLE_RING", "B_FG", COL_B),
        ("X", "CIRCLE_BG", "CIRCLE_RING", "X_FG", COL_X),
        ("Y", "CIRCLE_BG", "CIRCLE_RING", "Y_FG", COL_Y),
        ("DPAD", "DPAD_BG", "DPAD_RING", "DPAD_FG", COL_WHITE),
        ("UP", "DPAD_BG", "DPAD_RING", "DPAD_UP_FG", COL_WHITE),
        ("DN", "DPAD_BG", "DPAD_RING", "DPAD_DOWN_FG", COL_WHITE),
        ("LT", "DPAD_BG", "DPAD_RING", "DPAD_LEFT_FG", COL_WHITE),
        ("RT", "DPAD_BG", "DPAD_RING", "DPAD_RIGHT_FG", COL_WHITE),
        ("U/D", "DPAD_BG", "DPAD_RING", "DPAD_UD_FG", COL_WHITE),
        ("L/R", "DPAD_BG", "DPAD_RING", "DPAD_LR_FG", COL_WHITE),
        ("LB", "LB_BG", "LB_RING", "LB_FG", COL_WHITE),
        ("RB", "RB_BG", "RB_RING", "RB_FG", COL_WHITE),
        ("LT", "LT_BG", "LT_RING", "LT_FG", COL_WHITE),
        ("RT", "RT_BG", "RT_RING", "RT_FG", COL_WHITE),
        ("LS", "STICK_BG", "STICK_RING", "LS_FG", COL_WHITE),
        ("RS", "STICK_BG", "STICK_RING", "RS_FG", COL_WHITE),
        ("L3", "STICK_BG", "STICK_CLICK_RING", "L3_FG", COL_WHITE),
        ("R3", "STICK_BG", "STICK_CLICK_RING", "R3_FG", COL_WHITE),
        ("VIEW", "SYS_BG", "SYS_RING", "VIEW_FG", COL_WHITE),
        ("MENU", "SYS_BG", "SYS_RING", "MENU_FG", COL_WHITE),
    ]

    def draw_layered_row(y_top: int, px_size: int, bg_rect_col, label_text: str):
        draw.rectangle([24, y_top, W - 24, y_top + int(px_size * 1.9 + 34)], fill=bg_rect_col)
        font_gp = ImageFont.truetype(str(ttf_path), px_size)
        font_lbl = ImageFont.truetype("assets/fonts/Roboto-Regular.ttf", 14)
        draw.text((38, y_top + 8), label_text, fill=(150, 160, 175, 255) if bg_rect_col[0] < 120 else (40, 46, 54, 255), font=font_lbl)
        x = 40
        y = y_top + 32
        for caption, bg_k, ring_k, fg_k, fg_col in layered_items:
            draw.text((x, y), by_name[bg_k], fill=COL_BG, font=font_gp)
            draw.text((x, y), by_name[ring_k], fill=COL_RING, font=font_gp)
            draw.text((x, y), by_name[fg_k], fill=fg_col, font=font_gp)
            adv = int(font_gp.getlength(by_name[bg_k]))
            if px_size >= 40:
                draw.text((x + 4, y + px_size + 4), caption, fill=(140, 150, 165, 255), font=font_lbl)
            x += adv + max(8, px_size // 5)

    # Row 1: Large 54px hardware inspection on dark plate
    draw_layered_row(20, 50, (14, 18, 24, 255), "50px Hardware Layered (Dark Plate)")
    # Row 2: Actual HUD 28px on dark plate
    draw_layered_row(170, 28, (14, 18, 24, 255), "28px HUD Size (Dark Plate)")
    # Row 3: Actual HUD 28px on bright snow background
    draw_layered_row(270, 28, (218, 226, 236, 255), "28px HUD Size (Bright Snow)")
    # Row 4: Actual HUD 28px on amber primary button background
    draw_layered_row(370, 28, (255, 156, 26, 255), "28px HUD Size (Amber Button)")
    # Row 5: Actual HUD 24px (smaller strip) on dark plate
    draw_layered_row(470, 24, (14, 18, 24, 255), "24px Compact Size (Dark Plate)")

    # Row 6: Standalone single-color glyphs (FontAwesome-style inline use)
    draw.rectangle([24, 570, W - 24, 690], fill=(14, 18, 24, 255))
    font_lbl = ImageFont.truetype("assets/fonts/Roboto-Regular.ttf", 14)
    draw.text((38, 578), "40px Standalone Monochrome Glyphs (FontAwesome-style single-color inline)", fill=(150, 160, 175, 255), font=font_lbl)
    font_mono = ImageFont.truetype(str(ttf_path), 40)
    mono_names = [
        "A", "B", "X", "Y", "PS_CROSS", "PS_CIRCLE", "PS_SQUARE", "PS_TRIANGLE",
        "DPAD", "DPAD_UP", "DPAD_DOWN", "DPAD_LEFT", "DPAD_RIGHT", "DPAD_UD", "DPAD_LR",
        "LB", "RB", "LT", "RT", "LS", "RS", "L3", "R3", "VIEW", "MENU",
    ]
    x = 40
    for name in mono_names:
        draw.text((x, 610), by_name[name], fill=(224, 232, 240, 255), font=font_mono)
        x += int(font_mono.getlength(by_name[name])) + 10

    # Row 7: Simulated NextWandering bottom key strip at 26px
    draw.rectangle([24, 710, W - 24, 880], fill=(13, 17, 22, 255))
    draw.text((38, 720), "Simulated KeyStrip & Controls Row (26px icons + Roboto text)", fill=(150, 160, 175, 255), font=font_lbl)
    font_icon = ImageFont.truetype(str(ttf_path), 26)
    font_txt = ImageFont.truetype("assets/fonts/DroidSansFallback.ttf", 18)

    def draw_token(x_pos: int, y_pos: int, bg_k: str, ring_k: str, fg_k: str, fg_col) -> int:
        draw.text((x_pos, y_pos), by_name[bg_k], fill=COL_BG, font=font_icon)
        draw.text((x_pos, y_pos), by_name[ring_k], fill=COL_RING, font=font_icon)
        draw.text((x_pos, y_pos), by_name[fg_k], fill=fg_col, font=font_icon)
        return int(font_icon.getlength(by_name[bg_k]))

    strip = [
        ([("STICK_BG", "STICK_RING", "LS_FG", COL_WHITE)], "平移"),
        ([("STICK_BG", "STICK_RING", "RS_FG", COL_WHITE)], "旋转"),
        ([("LT_BG", "LT_RING", "LT_FG", COL_WHITE), "/", ("RT_BG", "RT_RING", "RT_FG", COL_WHITE)], "缩放"),
        ([("LB_BG", "LB_RING", "LB_FG", COL_WHITE), "/", ("RB_BG", "RB_RING", "RB_FG", COL_WHITE)], "切页"),
        ([("DPAD_BG", "DPAD_RING", "DPAD_UD_FG", COL_WHITE)], "选项"),
        ([("CIRCLE_BG", "CIRCLE_RING", "A_FG", COL_A)], "确认"),
        ([("CIRCLE_BG", "CIRCLE_RING", "Y_FG", COL_Y)], "进度"),
        ([("STICK_BG", "STICK_CLICK_RING", "L3_FG", COL_WHITE)], "定位"),
        ([("STICK_BG", "STICK_CLICK_RING", "R3_FG", COL_WHITE)], "收起"),
        ([("CIRCLE_BG", "CIRCLE_RING", "B_FG", COL_B)], "返回"),
    ]
    x = 40
    y = 768
    for tokens, action in strip:
        for tok in tokens:
            if isinstance(tok, str):
                draw.text((x + 2, y + 3), tok, fill=(142, 154, 166, 255), font=font_txt)
                x += int(font_txt.getlength(tok)) + 4
            else:
                x += draw_token(x, y, *tok) + 2
        draw.text((x + 5, y + 3), action, fill=(210, 220, 230, 255), font=font_txt)
        x += int(font_txt.getlength(action)) + 26

    # Second simulated row: combos like LB+B, VIEW, START, LB+DPAD_RIGHT
    strip2 = [
        ([("SYS_BG", "SYS_RING", "VIEW_FG", COL_WHITE)], "全图"),
        ([("SYS_BG", "SYS_RING", "MENU_FG", COL_WHITE)], "暂停"),
        ([("LB_BG", "LB_RING", "LB_FG", COL_WHITE), "+", ("CIRCLE_BG", "CIRCLE_RING", "B_FG", COL_B)], "脱钩"),
        ([("LB_BG", "LB_RING", "LB_FG", COL_WHITE), "+", ("CIRCLE_BG", "CIRCLE_RING", "Y_FG", COL_Y)], "挂接"),
        ([("LB_BG", "LB_RING", "LB_FG", COL_WHITE), "+", ("DPAD_BG", "DPAD_RING", "DPAD_RIGHT_FG", COL_WHITE)], "改装"),
        ([("LB_BG", "LB_RING", "LB_FG", COL_WHITE), "+", ("STICK_BG", "STICK_CLICK_RING", "R3_FG", COL_WHITE)], "交班记录"),
        ([("DPAD_BG", "DPAD_RING", "DPAD_LR_FG", COL_WHITE)], "全驱 / 差速锁"),
    ]
    x = 40
    y = 824
    for tokens, action in strip2:
        for tok in tokens:
            if isinstance(tok, str):
                draw.text((x + 2, y + 3), tok, fill=(142, 154, 166, 255), font=font_txt)
                x += int(font_txt.getlength(tok)) + 4
            else:
                x += draw_token(x, y, *tok) + 2
        draw.text((x + 5, y + 3), action, fill=(210, 220, 230, 255), font=font_txt)
        x += int(font_txt.getlength(action)) + 28

    out_png.parent.mkdir(parents=True, exist_ok=True)
    img.save(str(out_png))
    print(f"Wrote preview {out_png}")


def main() -> None:
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out-ttf", type=Path, default=root / "assets/fonts/gamepad-icons.ttf")
    parser.add_argument("--out-hpp", type=Path, default=root / "src/Modules/NextUI/IconsGamepad.hpp")
    parser.add_argument("--preview", type=Path, default=None)
    args = parser.parse_args()

    specs = generate_font(args.out_ttf, args.out_hpp)
    if args.preview:
        render_preview(args.out_ttf, specs, args.preview)


if __name__ == "__main__":
    main()
