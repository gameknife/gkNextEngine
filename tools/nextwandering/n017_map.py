#!/usr/bin/env python3
"""Generate the N-017 haul map: a 1.6 km glacial basin around the long-take mine.

The long take only ever crosses the middle of the map (the yard, the pit and the north
industrial zone). Everything around it is the playable region: mountain ranges with spurs on
the east and west, massifs in the corners, a frozen river down the west side into a frozen lake,
a glacier in the south-east, moraine hills and an open ice plain to the south. Roads are splines
graded into that terrain (cut and fill, grade limits, hairpins), not straight lines.

This script is the single source of truth for that layout. It writes:

  assets/scad/source/wandering/n017_terrain.hmap  heightfield (GKHM v1) the scene's TERR reads
  assets/scad/source/wandering/n017_outer.hmap    the 4.8 km backdrop range, sunk under the play
                                                  square and stitched to its edge (see outer_grid)
  assets/scad/source/wandering/n017_far.hmap      the 12.8 km alpine skyline, stitched to the backdrop
  assets/scad/source/wandering/n017_layout.scad   generated include: roads, pads, surface paints,
                                                  site positions and prop scatter for the scene
  out/nextwandering/n017_preview.png              shaded relief with roads, surfaces and sites

The middle of the map (yard, pit, industry) keeps the heights of the original 1 km terrain: the
engine's base noise is reproduced bit for bit below, so the long-take camera keeps its clearance.

Run after editing the layout:  python3 tools/nextwandering/n017_map.py
Then rebuild NextWandering (the game reads the build copy of assets/).
"""

from __future__ import annotations

import argparse
import math
import struct
from pathlib import Path

import numpy as np

from polar_terrain import _h2, alpine, fbm, ridged, sink_under, smax, smoothstep, stitch_ring, vnoise

ROOT = Path(__file__).resolve().parents[2]
OUT_HMAP = ROOT / "assets/scad/source/wandering/n017_terrain.hmap"
OUT_SCAD = ROOT / "assets/scad/source/wandering/n017_layout.scad"
OUT_PREVIEW = ROOT / "out/nextwandering/n017_preview.png"
HMAP_ASSET = "assets/scad/source/wandering/n017_terrain.hmap"

OUT_HMAP_OUTER = ROOT / "assets/scad/source/wandering/n017_outer.hmap"
OUT_PREVIEW_OUTER = ROOT / "out/nextwandering/n017_outer_preview.png"
HMAP_OUTER_ASSET = "assets/scad/source/wandering/n017_outer.hmap"

# Play terrain: 1.6 km at 6.25 m, so a 6.8 m road always covers a cell centre
HALF = 800.0          # terrain spans [-HALF, HALF] on both axes (SCAD x east, y north)
CELLS = 256
CELL = 2 * HALF / CELLS
N = CELLS + 1         # hmap samples sit on the terrain vertices
# Backdrop terrain: 4.8 km at 25 m. The base relief feeds the play area before build_ranges adds
# the alpine ridges and stitches the 50 m skyline grid. Backdrop vertices on
# the play terrain's border take the play terrain's heights; inside it sinks out of sight.
OUT_HALF = 2400.0
FAR_HALF = 6400.0
FAR_CELL = 50.0
OCELLS = 192
OCELL = 2 * OUT_HALF / OCELLS
ON = OCELLS + 1
SUB = int(round(OCELL / CELL))            # 4 play cells per backdrop cell
OFF = int(round((OUT_HALF - HALF) / OCELL))  # backdrop index of the play terrain's west / south edge

# Play area: what the orbital map frames and the minimap covers. Bounds keep the trucks inside
# the rectangle and out of the base city (a disc around the engine).
AREA_MIN = (-800.0, -800.0)
AREA_MAX = (800.0, 640.0)
BOUNDS_MIN = (-770.0, -770.0)
BOUNDS_MAX = (770.0, 620.0)
CITY_C = (0.0, 1120.0)
CITY_BLOCK_R = 735.0   # trucks stay outside this radius of the engine
CITY_KEEP_R = 770.0    # no relief inside this radius: the base city ring reaches 700 m

# ---------------------------------------------------------------------------------------------
# Engine noise, ported from FScadTerrain.cpp (HashMix / Hash2 / ValueNoise / Fbm), so the core
# zone gets exactly the heights the old 1 km TERR ["gkterr1", 1000, 176, 2075, [0, 2.4, 0.45]] had.
# ---------------------------------------------------------------------------------------------
U64 = np.uint64


def _hashmix(h):
    h = (h ^ (h >> U64(30))) * U64(0xBF58476D1CE4E5B9)
    h = (h ^ (h >> U64(27))) * U64(0x94D049BB133111EB)
    return h ^ (h >> U64(31))


def _rand01(seed: int, ix, iy):
    h = U64(seed) ^ U64(0x8E44C7A1D3F29B6D)
    h = _hashmix(h ^ (ix.astype(np.int64).view(np.uint64) * U64(0x9E3779B97F4A7C15)))
    h = _hashmix(h ^ (iy.astype(np.int64).view(np.uint64) * U64(0xC2B2AE3D27D4EB4F)))
    return (h >> U64(11)).astype(np.float64) * (1.0 / 9007199254740992.0)


def _fade(t):
    return t * t * (3.0 - 2.0 * t)


def engine_value_noise(seed: int, x, y):
    fx = np.floor(x)
    fy = np.floor(y)
    ix = fx.astype(np.int64)
    iy = fy.astype(np.int64)
    tx = _fade(x - fx)
    ty = _fade(y - fy)
    v00 = _rand01(seed, ix, iy)
    v10 = _rand01(seed, ix + 1, iy)
    v01 = _rand01(seed, ix, iy + 1)
    v11 = _rand01(seed, ix + 1, iy + 1)
    a = v00 + (v10 - v00) * tx
    b = v01 + (v11 - v01) * tx
    return (a + (b - a) * ty) * 2.0 - 1.0


def engine_fbm(seed: int, x, y, octaves: int):
    total = 0.0
    acc = np.zeros_like(x)
    amp = 1.0
    with np.errstate(over="ignore"):
        for i in range(octaves):
            s = (seed + i * 0xA24BAED4963EE407) & 0xFFFFFFFFFFFFFFFF
            acc = acc + amp * engine_value_noise(s, x * (2.0 ** i), y * (2.0 ** i))
            total += amp
            amp *= 0.5
    return acc / total


def old_core_height(x, y):
    """Height of the original 1 km terrain (base noise + the pit cone)."""
    freq = 1.0 / max(1.0, 1000.0 / (3.0 + 5.0 * 0.45))
    with np.errstate(over="ignore"):
        base = 2.4 * engine_fbm(2075, x * freq, y * freq, 3)
    r = np.hypot(x, y)
    pit = -52.0 * np.clip((200.0 - r) / 120.0, 0.0, 1.0)
    return base + pit


def smin(a, b, k):
    return -smax(-a, -b, k)


# ---------------------------------------------------------------------------------------------
# Polylines
# ---------------------------------------------------------------------------------------------
def catmull_rom(ctrl, step=3.0):
    """Centripetal Catmull-Rom through the control points, resampled every ~step metres."""
    p = np.asarray(ctrl, dtype=np.float64)
    if len(p) < 3:
        seg = np.linalg.norm(p[1] - p[0])
        n = max(2, int(math.ceil(seg / step)) + 1)
        t = np.linspace(0, 1, n)[:, None]
        return p[0] * (1 - t) + p[1] * t
    ext = np.vstack([2 * p[0] - p[1], p, 2 * p[-1] - p[-2]])
    dense = []
    for i in range(1, len(ext) - 2):
        p0, p1, p2, p3 = ext[i - 1], ext[i], ext[i + 1], ext[i + 2]

        def tj(ti, a, b):
            return ti + max(1e-6, np.linalg.norm(b - a)) ** 0.5

        t0 = 0.0
        t1 = tj(t0, p0, p1)
        t2 = tj(t1, p1, p2)
        t3 = tj(t2, p2, p3)
        n = max(4, int(math.ceil(np.linalg.norm(p2 - p1) / (step * 0.5))))
        for t in np.linspace(t1, t2, n, endpoint=False):
            a1 = (t1 - t) / (t1 - t0) * p0 + (t - t0) / (t1 - t0) * p1
            a2 = (t2 - t) / (t2 - t1) * p1 + (t - t1) / (t2 - t1) * p2
            a3 = (t3 - t) / (t3 - t2) * p2 + (t - t2) / (t3 - t2) * p3
            b1 = (t2 - t) / (t2 - t0) * a1 + (t - t0) / (t2 - t0) * a2
            b2 = (t3 - t) / (t3 - t1) * a2 + (t - t1) / (t3 - t1) * a3
            dense.append((t2 - t) / (t2 - t1) * b1 + (t - t1) / (t2 - t1) * b2)
    dense.append(p[-1])
    return resample(np.array(dense), step)


def resample(poly, step):
    poly = np.asarray(poly, dtype=np.float64)
    d = np.r_[0.0, np.cumsum(np.linalg.norm(np.diff(poly, axis=0), axis=1))]
    n = max(2, int(round(d[-1] / step)) + 1)
    s = np.linspace(0.0, d[-1], n)
    return np.c_[np.interp(s, d, poly[:, 0]), np.interp(s, d, poly[:, 1])]


def arclen(poly):
    return np.r_[0.0, np.cumsum(np.linalg.norm(np.diff(poly, axis=0), axis=1))]


def poly_dist(px, py, poly):
    """Distance from points to a polyline and the arc length of the closest point."""
    best = np.full(px.shape, 1e18)
    best_s = np.zeros(px.shape)
    s0 = arclen(poly)
    for i in range(len(poly) - 1):
        ax, ay = poly[i]
        dx, dy = poly[i + 1] - poly[i]
        l2 = dx * dx + dy * dy
        if l2 < 1e-12:
            continue
        t = np.clip(((px - ax) * dx + (py - ay) * dy) / l2, 0.0, 1.0)
        qx = ax + dx * t
        qy = ay + dy * t
        d2 = (px - qx) ** 2 + (py - qy) ** 2
        m = d2 < best
        best[m] = d2[m]
        best_s[m] = s0[i] + t[m] * math.sqrt(l2)
    return np.sqrt(best), best_s


def offset_poly(poly, off):
    poly = np.asarray(poly)
    t = np.gradient(poly, axis=0)
    t /= np.maximum(1e-9, np.linalg.norm(t, axis=1))[:, None]
    n = np.c_[-t[:, 1], t[:, 0]]
    return poly + n * np.asarray(off)[..., None] if np.ndim(off) else poly + n * off


def band_polygon(poly, half_w, step=12.0, wobble=0.0, seed=0):
    """Closed outline of a band of half width half_w (scalar or per-point) around a polyline."""
    p = resample(poly, step)
    hw = np.interp(arclen(p) / max(1e-6, arclen(p)[-1]), np.linspace(0, 1, len(np.atleast_1d(half_w))),
                   np.atleast_1d(half_w).astype(float))
    if wobble > 0:
        k = np.arange(len(p))
        hl = hw * (1 + wobble * np.sin(k * 0.9 + seed) * np.cos(k * 0.37 + seed * 1.7))
        hr = hw * (1 + wobble * np.cos(k * 0.7 + seed * 0.5) * np.sin(k * 0.29 + seed))
    else:
        hl = hr = hw
    left = offset_poly(p, hl)
    right = offset_poly(p, -hr)
    return np.vstack([left, right[::-1]])


def blob_polygon(c, rx, ry, rot=0.0, n=18, wobble=0.18, seed=0):
    a = np.linspace(0, 2 * math.pi, n, endpoint=False)
    k = 1 + wobble * (np.sin(a * 3 + seed) * 0.6 + np.sin(a * 5 + seed * 2.3) * 0.4)
    x = np.cos(a) * rx * k
    y = np.sin(a) * ry * k
    cr, sr = math.cos(math.radians(rot)), math.sin(math.radians(rot))
    return np.c_[c[0] + x * cr - y * sr, c[1] + x * sr + y * cr]


def point_in_poly(px, py, poly):
    inside = np.zeros(px.shape, dtype=bool)
    n = len(poly)
    j = n - 1
    for i in range(n):
        xi, yi = poly[i]
        xj, yj = poly[j]
        cond = (yi > py) != (yj > py)
        with np.errstate(divide="ignore", invalid="ignore"):
            xint = (xj - xi) * (py - yi) / (yj - yi + 1e-30) + xi
        inside ^= cond & (px < xint)
        j = i
    return inside


# ---------------------------------------------------------------------------------------------
# Layout (SCAD coordinates: x east, y north, metres)
# ---------------------------------------------------------------------------------------------
# Sites: id -> (site marker xy, pad centre xy, pad size, pad rotation deg). The long-take sites
# (garage, loader, warehouse, relay3) keep their places.
SITES = {
    "garage": ((-182, -334), (-182, -334), (72, 46), 0),
    "loader": ((168, -300), (168, -300), (52, 36), 0),
    "warehouse": ((-212, 349), (-212, 356), (56, 34), 0),
    "relay3": ((200, 336), (200, 336), (48, 48), 0),
    "pylon_e2": ((414, 12), None, (24, 14), 0),  # moved beside the fallen E2 tower once the road is in
    "tanker": ((448, 150), (452, 146), (30, 18), 64),
    "stranded": ((452, -146), None, None, 0),
    "bridge_w": ((-300, 52), None, None, 0),
    "ridge_obs": ((-598, 196), (-598, 196), (30, 24), 12),
    "oldtown": ((-128, -598), (-128, -598), (46, 30), -8),
    "lake_camp": ((-396, -452), (-396, -452), (46, 30), 34),
    "glacier_st": ((470, -398), (470, -398), (38, 26), -28),
    "ne_tower": ((574, 402), (574, 402), (40, 32), 8),
}

# The fallen E2 tower is the east-line tower nearest this point (see east_pylons)
E2_NEAR = (414, 12)

# Sites set beside a road once it is routed: id -> (road, near point, offset from the centre line)
PULLOUTS = {
    "tanker": ("east_line", (444, 140), 19.0),
}

# Site furniture in the site's frame (local +x along the pad's rotation): (kind, lx, ly, yaw, seed).
# Kinds map to scene modules (nw_prop in longtake_surface.scad); radius = road clearance check.
PROP_RADIUS = dict(hut=4, container=4, barrels=2, fence=9, mast=2, dome=9, drill=8, block=11, bell=5, lamp=1,
                   radio=3, ne_tower=7, boulder=3, stranded=7, fuel_tanker=7, fuel_station=6,
                   glacier_lit=8, tower_lit=7, shelter=4, crates=3)
SITE_PROPS = {
    # buried old town: blocks snowed in to the second or third floor, a bell tower, street lamps
    "oldtown": [("block", 36, 52, 8, 1), ("block", 74, 72, -4, 2), ("block", -72, 42, 2, 3), ("block", -106, 70, 12, 4),
                ("bell", 34, -38, 0, 5), ("block", -42, -42, -6, 6), ("lamp", 18, -19, 0, 1), ("lamp", -18, -19, 0, 2),
                ("lamp", 28, 26, 0, 3), ("shelter", -10, -27, 0, 7), ("hut", 10, -31, 0, 8), ("crates", -30, -12, 0, 9)],
    # ice drilling camp on the lake shore: rig out on the ice, dome and huts on the bank
    "lake_camp": [("hut", -32, 16, 0, 11), ("hut", -32, -4, 0, 12), ("dome", 42, 8, 0, 13), ("mast", 26, -24, 0, 14),
                  ("barrels", -26, -24, 0, 15), ("fence", 52, 40, 30, 16),
                  ("fuel_station", -44, 6, 90, 18)],
    # glacier survey station on the moraine: dome, radio mast, containers
    "glacier_st": [("dome", 0, 32, 0, 21), ("radio", 30, 22, 0, 22), ("container", -28, 27, 90, 23),
                   ("container", -24.6, 27, 90, 24), ("mast", 28, -14, 0, 25), ("glacier_lit", 0, 0, 0, 26),
                   ("fuel_station", 32, 2, 90, 27)],
    # NE relay tower on the bench, north of the pad
    "ne_tower": [("ne_tower", 0, 36, 0, 31), ("hut", -32, 8, 0, 32), ("tower_lit", 0, 36, 0, 33),
                 ("barrels", 30, 10, 0, 34)],
    # the stranded CN171 in the east valley's drift, a work light and a rock to winch on
    "stranded": [("stranded", 0, 0, 150, 41), ("mast", -16, 20, 0, 42), ("boulder", 20, -14, 0, 27)],
    "tanker": [("fuel_tanker", 0, 0, 0, 51)],
}
# Cargo waiting at the new sites: (type, idx, lx, ly, yaw)
SITE_CARGO = {
    "oldtown": [("supply", 0, -12, -6, 0), ("supply", 1, -7, -6, 0), ("drill_pipe", 0, 0, -6, 0),
                ("drill_pipe", 1, 6, -6, 0)],
    # the flint core the stranded CN171 was carrying, set down beside the truck
    "stranded": [("flint_core", 0, -11, 9, 30)],
}

# Pads that are not sites (the long-take yard)
EXTRA_PADS = [
    ((0, -292), (250, 60), 0),
]

# Frozen river down the west side (source cirque in the north-west -> the lake)
WEST_RIVER = [(-560, 600), (-532, 524), (-546, 452), (-506, 384), (-472, 324), (-490, 254), (-460, 192),
              (-470, 122), (-498, 62), (-478, 0), (-492, -70), (-524, -130), (-502, -200), (-520, -268),
              (-548, -330), (-528, -400), (-532, -452)]
# The ice-cut ravine the west line crosses on the broken bridge, draining west into the river
RAVINE = [(-215, 46), (-250, 40), (-282, 26), (-320, 22), (-356, 10), (-392, 14), (-430, 2), (-478, 0)]
# Melt-water channel from the glacier snout along the south plain into the lake
SOUTH_STREAM = [(486, -478), (440, -506), (392, -538), (330, -550), (270, -572), (214, -562), (150, -590),
                (80, -620), (10, -628), (-60, -658), (-130, -668), (-200, -652), (-262, -662), (-320, -636),
                (-380, -602), (-440, -574)]
# Broad snow-choked side valley the east line has to ford, from a pass in the east range
EAST_VALLEY = [(800, -95), (740, -120), (680, -112), (620, -140), (560, -156), (500, -150), (440, -160),
               (380, -140), (320, -130), (276, -112)]
# A sinuous esker (gravel ridge left by a sub-glacial river) on the south-west plain, broken in places
ESKER = [(-236, -388), (-262, -430), (-300, -462), (-318, -506), (-300, -548), (-262, -572)]
ESKER_BREAKS = [0.42, 0.78]  # fractions of its length where it is breached
RIVERS = dict(river=(WEST_RIVER, 13.0, 0.36, -5.0, -20.6),
              ravine=(RAVINE, 9.0, 0.45, -6.4, -13.0),
              stream=(SOUTH_STREAM, 8.0, 0.30, 12.0, -20.6))
LAKE = dict(c=(-540, -578), rx=150, ry=100, rot=-22, level=-21.0,
            lobes=[((-540, -578), 150, 100, -22), ((-648, -512), 78, 56, 14), ((-462, -646), 76, 46, -38),
                   ((-602, -650), 60, 50, 0)])

# Glacier tongue from the SE massif to its snout above the south plain (curves round a spur)
GLACIER = [(735, -745), (712, -690), (668, -640), (640, -590), (598, -548), (548, -518), (506, -486)]
GLACIER_HALF = [78, 72, 64, 56, 48, 40, 32]

# Mountain crests (they run on past the play area): points, crest heights, half widths.
RANGES = [
    # west ridge: the observatory spur juts east from it above the river
    dict(pts=[(-900, 1250), (-830, 960), (-760, 720), (-720, 540), (-706, 360), (-716, 190), (-698, 20),
              (-720, -160), (-704, -320), (-742, -470), (-830, -620), (-980, -780), (-1150, -930)],
         h=[200, 225, 235, 225, 200, 185, 205, 180, 165, 140, 160, 200, 230],
         w=[230, 220, 205, 190, 185, 180, 185, 175, 165, 165, 190, 230, 260]),
    # east ridge north of the valley pass
    dict(pts=[(900, 1250), (830, 950), (770, 700), (748, 520), (735, 330), (722, 170), (742, 20)],
         h=[200, 215, 215, 195, 200, 185, 125], w=[230, 220, 200, 175, 165, 160, 140]),
    # east ridge south of the pass, rising to the glacier massif
    dict(pts=[(770, -215), (738, -320), (728, -440), (726, -580), (770, -720), (880, -860), (1050, -1000)],
         h=[120, 170, 205, 245, 290, 270, 240], w=[140, 155, 170, 205, 235, 250, 260]),
    # far ranges, the skyline round the play area
    dict(pts=[(-1450, 1600), (-1300, 900), (-1420, 200), (-1320, -500), (-1180, -1150), (-800, -1500)],
         h=[380, 340, 410, 360, 330, 300], w=[420, 380, 420, 380, 360, 340]),
    dict(pts=[(1450, 1600), (1320, 850), (1450, 150), (1350, -550), (1200, -1150), (820, -1500)],
         h=[360, 400, 380, 420, 350, 300], w=[420, 380, 420, 380, 360, 340]),
    # the long take looks south: two ranges with the ice plain running out through the gap
    dict(pts=[(-1000, -1200), (-640, -1330), (-330, -1520)], h=[250, 290, 220], w=[280, 300, 260]),
    dict(pts=[(330, -1560), (680, -1320), (980, -1120)], h=[230, 300, 280], w=[260, 300, 280]),
]
# Landmark ridges laid unwarped onto the play terrain (their sites must sit exactly on them):
# the observatory spur, jutting east from the west ridge above the river
LANDMARK_RIDGES = [
    dict(pts=[(-800, 222), (-735, 210), (-672, 200), (-628, 196), (-596, 194)], h=[105, 78, 60, 50, 46],
         w=[115, 95, 78, 62, 52]),
]
MASSIFS = [
    dict(c=(705, -700), r=240, h=300),   # glacier massif
]
# Knolls and moraine hills in the basin: centre, radius, height
# Knolls and moraine hills in the basin: centre, radii, rotation, height (streamlined by the ice)
KNOLLS = [
    (172, -458, 110, 60, 28, 16), (348, 132, 90, 55, 20, 14), (-388, 300, 110, 60, 35, 22),
    (-40, -492, 100, 46, 18, 10), (292, -622, 130, 70, 30, 18), (-252, -700, 130, 60, 10, 14),
    (560, 236, 90, 55, 40, 18), (-612, -172, 80, 50, 70, 14), (40, -712, 150, 70, 22, 16),
    (392, 470, 100, 55, 15, 18), (-150, -790, 160, 70, 5, 20), (250, -760, 140, 60, -10, 22),
]
# Drumlin field: streamlined hills, long axes along the old ice flow (from the north-north-east)
DRUMLIN_ANGLE = 70.0
NE_PLATEAU = dict(c=(604, 404), rx=158, ry=96, rot=8, h=46.0)  # a bench on the east ridge's flank
# Basin floor anchors (x, y, height) over a -3 m ice plain: a gentle tilt to the south-west lake
FLOOR_ANCHORS = [
    (0, 0, 0.0), (0, -300, 0.0), (0, 420, 0.0), (-260, 0, -2.0), (260, 0, 2.0), (-200, -320, 0.0),
    (170, -300, 0.0), (-470, 60, -8.0), (-480, 300, -2.0), (-450, -330, -14.0), (-300, -560, -12.0),
    (-120, -620, -8.0), (120, -600, -4.0), (330, -520, 4.0), (440, -380, 9.0), (420, 0, 7.0),
    (420, 220, 6.0), (330, 360, 3.0), (-380, 420, 0.0), (0, -780, -5.0), (-500, -760, -10.0),
    (500, -780, 2.0), (0, 700, -1.0), (-420, 640, -1.0), (420, 640, -1.0), (-620, -600, -16.0),
]

# Roads. "route" legs are found over the terrain (A*, grade-limited) between the waypoints and then
# smoothed, so mountain roads take natural lines; the others are splines through the points.
# "attach" snaps the first point onto an earlier road; "fords" leaves the crossing of a channel
# unpaved; "gaps" are spans left unbuilt (the broken bridge).
ROADS = [
    dict(name="ind_line", width=6.8, grade=0.08,
         pts=[(-215, 290), (-178, 322), (-140, 340), (-20, 352), (110, 350), (178, 340)]),
    dict(name="east_line", width=7.8, grade=0.09, fords=True, ford_grade=0.15, ford_reach=55.0,
         pts=[(125, -292), (170, -290), (222, -284), (264, -268), (296, -240), (312, -206), (336, -182),
              (372, -178), (398, -166), (410, -138), (404, -106), (392, -72), (398, -34), (414, 6),
              (430, 46), (440, 90), (444, 128), (430, 168), (402, 196), (372, 214), (336, 222), (300, 240),
              (272, 268), (246, 300), (226, 326)]),
    dict(name="west_line", width=6.8, grade=0.09,
         pts=[(-110, -292), (-150, -293), (-186, -292), (-222, -282), (-252, -262), (-270, -232),
              (-282, -196), (-296, -160), (-300, -118), (-290, -80), (-292, -40), (-300, -6), (-302, 22),
              (-300, 52), (-292, 96), (-276, 140), (-268, 184), (-258, 226), (-240, 262), (-215, 290)],
         gaps=[("bridge", (-301, 1), (-301, 45))]),
    dict(name="garage_spur", width=6.8, grade=0.10, pts=[(-170, -293), (-176, -306), (-181, -318)]),
    dict(name="warehouse_spur", width=6.8, grade=0.10, pts=[(-201, 301), (-208, 322), (-212, 338)]),
    # north bridgehead: a packed track along the ravine's north lip through the two winch posts
    dict(name="bridgehead", width=6.0, grade=0.10, pts=[(-326, 52), (-301, 50), (-276, 52)]),
    # south: garage -> old town through the moraine hills
    dict(name="south_road", width=6.0, grade=0.10, route=True,
         pts=[(-176, -360), (-205, -470), (-150, -560), (-128, -590)]),
    # old town -> lake camp along the north bank of the stream
    dict(name="lake_road", width=5.6, grade=0.11, route=True,
         pts=[(-150, -600), (-270, -600), (-396, -452)]),
    # lake camp -> up the river terrace back to the west line
    dict(name="lake_north", width=5.6, grade=0.11, route=True, attach_end="west_line",
         pts=[(-396, -452), (-430, -360), (-300, -250)]),
    # glacier track off the east line, round the moraines to the station
    dict(name="glacier_track", width=5.6, grade=0.12, route=True, attach="east_line",
         pts=[(270, -266), (330, -380), (470, -398)]),
    # south plain trail: old town -> across the stream -> glacier station
    dict(name="south_trail", width=4.6, grade=0.12, route=True, fords=True,
         pts=[(-104, -600), (60, -590), (250, -500), (452, -402)]),
    # NE climb from the tanker to the plateau relay tower
    dict(name="ne_climb", width=5.6, grade=0.12, route=True, attach="east_line",
         pts=[(440, 160), (500, 300), (574, 384)]),
    # tower link: back down the north foothills to relay 3
    dict(name="tower_link", width=4.6, grade=0.12, route=True, attach_end="ind_line",
         pts=[(556, 416), (420, 430), (300, 390), (196, 346)]),
    # west ridge trail: off the west line, ford the river, up the spur to the observatory
    dict(name="ridge_trail", width=5.0, grade=0.14, route=True, fords=True, attach="west_line",
         pts=[(-292, 100), (-400, 150), (-520, 160), (-598, 184)]),
]

# Wind fills the cut before the ford and the rescue approach. Keep the graded bed
# and its shoulders continuous; remove only buried pavement, never the heightfield.
EAST_DRIFTS = [((352, -179), 27, 13, 4), ((434, -152), 29, 21, 20)]

# Deep-snow drift fields (polar palette "grass_dark" -> DeepSnow) besides river beds and the valley
DRIFTS = [
    dict(c=(-360, -170), rx=60, ry=34, rot=20), dict(c=(-215, -440), rx=48, ry=30, rot=-30),
    dict(c=(250, -400), rx=70, ry=40, rot=10), dict(c=(-30, -540), rx=58, ry=30, rot=5),
    dict(c=(530, 40), rx=60, ry=40, rot=60), dict(c=(-400, 380), rx=60, ry=40, rot=-40),
    dict(c=(330, 430), rx=46, ry=30, rot=15), dict(c=(-575, -60), rx=40, ry=60, rot=0),
    dict(c=(160, -520), rx=50, ry=26, rot=-15), dict(c=(580, -270), rx=56, ry=34, rot=-50),
]


def rect_sd(x, y, x0, y0, x1, y1):
    dx = np.maximum(x0 - x, x - x1)
    dy = np.maximum(y0 - y, y - y1)
    out = np.hypot(np.maximum(dx, 0), np.maximum(dy, 0))
    return out + np.minimum(np.maximum(dx, dy), 0)


def core_mask(x, y):
    """The long-take ground (yard, pit, industry): keeps the original heights."""
    d = np.minimum(np.hypot(x, y) - 235.0, rect_sd(x, y, -190, -440, 200, -200))
    d = np.minimum(d, rect_sd(x, y, -245, 175, 245, 700))
    return 1.0 - smoothstep(0.0, 70.0, d)


def city_dist(x, y):
    return np.hypot(x - CITY_C[0], y - CITY_C[1])


# ---------------------------------------------------------------------------------------------
# Erosion, sampling and routing
# ---------------------------------------------------------------------------------------------
_OFFS = [(-1, -1), (-1, 0), (-1, 1), (0, -1), (0, 1), (1, -1), (1, 0), (1, 1)]


def erode(h, fixed, cell, iters=30, kf=0.02, talus=0.80, thermal=3, weight=None):
    """Stream-power fluvial erosion (implicit Braun-Willett step) plus thermal slumping.

    Gives the mountains dendritic gullies and spurs and leaves aprons at their feet. `fixed`
    cells are base level; `weight` (0..1) scales the erosion per cell.
    """
    n0, n1 = h.shape
    h = h.astype(np.float64).copy()
    idx = np.arange(n0 * n1).reshape(n0, n1)
    idxp = np.pad(idx, 1, mode="edge")
    dist = [cell * math.hypot(dy, dx) for (dy, dx) in _OFFS]
    fixed_l = fixed.ravel().tolist()
    wgt = np.ones(h.size) if weight is None else weight.ravel()
    for _ in range(iters):
        hp = np.pad(h, 1, mode="edge")
        best = np.zeros_like(h)
        rcv = idx.copy()
        rdist = np.full_like(h, cell)
        for (dy, dx), dd in zip(_OFFS, dist):
            nb = hp[1 + dy:1 + dy + n0, 1 + dx:1 + dx + n1]
            drop = (h - nb) / dd
            better = drop > best
            best = np.where(better, drop, best)
            rcv = np.where(better, idxp[1 + dy:1 + dy + n0, 1 + dx:1 + dx + n1], rcv)
            rdist = np.where(better, dd, rdist)
        order = np.argsort(h, axis=None)[::-1].tolist()
        rl = rcv.ravel().tolist()
        area = [1.0] * (n0 * n1)
        for c in order:
            r = rl[c]
            if r != c:
                area[r] += area[c]
        F = (kf * wgt * np.sqrt(np.array(area)) * cell / rdist.ravel()).tolist()
        hf = h.ravel().tolist()
        for c in reversed(order):
            r = rl[c]
            if r != c and not fixed_l[c]:
                hf[c] = (hf[c] + F[c] * hf[r]) / (1.0 + F[c])
        h = np.array(hf).reshape(n0, n1)
        lim = talus * cell
        for _ in range(thermal):
            for (dy, dx) in ((0, 1), (1, 0)):
                diff = h[: n0 - dy, : n1 - dx] - h[dy:, dx:]
                move = np.sign(diff) * np.maximum(0.0, np.abs(diff) - lim) * 0.25
                h[: n0 - dy, : n1 - dx] -= move
                h[dy:, dx:] += move
    return h


def gully_filter(h, X, Y, cell, spacing, octaves, depth, mask, seed=1, base=None, cap=0.3):
    """Procedural erosion: gullies that run straight down the local slope and branch octave by octave.

    Each octave lays cosine stripes across the contour direction around jittered cell points and
    blends them with Gaussian weights, so the stripes bend with the ground. Only lowers: crests
    stay, gullies are cut, and flat ground is left alone.
    """
    h = h.copy()
    base = np.full_like(h, -1e9) if base is None else base
    for o in range(octaves):
        gy, gx = np.gradient(h, cell)
        slope = np.hypot(gx, gy)
        inv = 1.0 / np.maximum(slope, 1e-6)
        cx, cy = -gy * inv, gx * inv  # along the contour
        f = 1.0 / spacing
        px, py = X * f, Y * f
        ix, iy = np.floor(px), np.floor(py)
        va = np.zeros_like(h)
        wt = np.zeros_like(h)
        for i in (-1, 0, 1, 2):
            for j in (-1, 0, 1, 2):
                qx, qy = ix + i, iy + j
                jx = _h2(seed + 17 * o, qx, qy) - 0.5
                jy = _h2(seed + 17 * o + 9, qx, qy) - 0.5
                ppx = px - (qx + 0.5 + 0.8 * jx)
                ppy = py - (qy + 0.5 + 0.8 * jy)
                w = np.exp(-2.0 * (ppx * ppx + ppy * ppy))
                va += np.cos(2.0 * math.pi * (ppx * cx + ppy * cy)) * w
                wt += w
        e = va / np.maximum(wt, 1e-9)
        steep = smoothstep(0.05, 0.45, slope)
        cut = np.minimum(depth * spacing * 0.5 * (1.0 - e), cap * np.maximum(0.0, h - base))
        h -= cut * steep * mask
        spacing *= 0.5
        depth *= 0.9
    return h


def thermal(h, cell, talus=0.8, iters=8):
    n0, n1 = h.shape
    h = h.copy()
    lim = talus * cell
    for _ in range(iters):
        for (dy, dx) in ((0, 1), (1, 0), (1, 1)):
            a = h[: n0 - dy, : n1 - dx]
            b = h[dy:, dx:]
            l = lim * (1.4142 if dx and dy else 1.0)
            diff = a - b
            move = np.sign(diff) * np.maximum(0.0, np.abs(diff) - l) * 0.25
            h[: n0 - dy, : n1 - dx] -= move
            h[dy:, dx:] += move
    return h


def _cr_weights(t):
    t2, t3 = t * t, t * t * t
    return (-0.5 * t3 + t2 - 0.5 * t, 1.5 * t3 - 2.5 * t2 + 1.0, -1.5 * t3 + 2.0 * t2 + 0.5 * t, 0.5 * t3 - 0.5 * t2)


def sample_cubic(G, half, cell, x, y):
    """Catmull-Rom sample of grid G (row = +y) spanning [-half, half]: passes through the nodes."""
    n = G.shape[0]
    fx = (np.asarray(x, float) + half) / cell
    fy = (np.asarray(y, float) + half) / cell
    ix = np.floor(fx).astype(int)
    iy = np.floor(fy).astype(int)
    wx = _cr_weights(fx - ix)
    wy = _cr_weights(fy - iy)
    out = np.zeros(np.shape(fx))
    for b in range(4):
        jj = np.clip(iy - 1 + b, 0, n - 1)
        row = np.zeros(np.shape(fx))
        for a in range(4):
            ii = np.clip(ix - 1 + a, 0, n - 1)
            row += wx[a] * G[jj, ii]
        out += wy[b] * row
    return out


def bilinear(h, x, y, half=HALF, cell=CELL):
    n = h.shape[0]
    fx = (np.asarray(x) + half) / cell
    fy = (np.asarray(y) + half) / cell
    i = np.clip(np.floor(fx).astype(int), 0, n - 2)
    j = np.clip(np.floor(fy).astype(int), 0, n - 2)
    tx = np.clip(fx - i, 0, 1)
    ty = np.clip(fy - j, 0, 1)
    return (h[j, i] * (1 - tx) + h[j, i + 1] * tx) * (1 - ty) + (h[j + 1, i] * (1 - tx) + h[j + 1, i + 1] * tx) * ty


def astar(h, a, b, gmax, extra, margin=200.0):
    """Cheapest grid path from a to b: length, penalised by grade (hard beyond gmax) and by extra."""
    import heapq

    def cell(p):
        return (int(round((p[1] + HALF) / CELL)), int(round((p[0] + HALF) / CELL)))

    sa, sb = cell(a), cell(b)
    m = int(margin / CELL)
    j0, j1 = max(1, min(sa[0], sb[0]) - m), min(N - 2, max(sa[0], sb[0]) + m)
    i0, i1 = max(1, min(sa[1], sb[1]) - m), min(N - 2, max(sa[1], sb[1]) + m)
    moves = []
    for dy in (-2, -1, 0, 1, 2):
        for dx in (-2, -1, 0, 1, 2):
            if (dy, dx) != (0, 0) and math.gcd(abs(dy), abs(dx)) == 1:
                moves.append((dy, dx, CELL * math.hypot(dy, dx)))
    H = h.tolist()
    E = extra.tolist()
    gs = {sa: 0.0}
    came = {}
    heap = [(0.0, sa)]
    while heap:
        f, cur = heapq.heappop(heap)
        if cur == sb:
            break
        gc = gs[cur]
        if f - CELL * math.hypot(cur[0] - sb[0], cur[1] - sb[1]) > gc + 1e-6:
            continue
        cj, ci = cur
        hc = H[cj][ci]
        for dy, dx, dd in moves:
            nj, ni = cj + dy, ci + dx
            if nj < j0 or nj > j1 or ni < i0 or ni > i1:
                continue
            gr = abs(H[nj][ni] - hc) / dd
            q = gr / gmax
            pen = 0.5 * q * q + (60.0 * (q - 1.0) if q > 1.0 else 0.0)
            ng = gc + dd * (1.0 + pen + E[nj][ni])
            nxt = (nj, ni)
            if ng < gs.get(nxt, 1e30):
                gs[nxt] = ng
                came[nxt] = cur
                heapq.heappush(heap, (ng + CELL * math.hypot(nj - sb[0], ni - sb[1]), nxt))
    path = [sb]
    while path[-1] != sa:
        path.append(came[path[-1]])
    path.reverse()
    pts = [(-HALF + ci * CELL, -HALF + cj * CELL) for (cj, ci) in path]
    pts[0] = tuple(a)
    pts[-1] = tuple(b)
    return pts


def smooth_path(pts, step=6.0, passes=5, win=3):
    p = resample(np.asarray(pts, float), step)
    for _ in range(passes):
        q = p.copy()
        for k in range(win, len(p) - win):
            q[k] = p[k - win:k + win + 1].mean(axis=0)
        p = q
    return p


def nearest_on(poly, p):
    d = np.hypot(poly[:, 0] - p[0], poly[:, 1] - p[1])
    return tuple(poly[int(np.argmin(d))])


# ---------------------------------------------------------------------------------------------
# Terrain build
# ---------------------------------------------------------------------------------------------
def floor_field(X, Y):
    A = np.array(FLOOR_ANCHORS, dtype=float)
    sig = 260.0
    D2 = (A[:, None, 0] - A[None, :, 0]) ** 2 + (A[:, None, 1] - A[None, :, 1]) ** 2
    K = np.exp(-D2 / (2 * sig * sig)) + np.eye(len(A)) * 1e-3
    w = np.linalg.solve(K, A[:, 2] + 3.0)
    f = np.full_like(X, -3.0)
    for (ax, ay, _), wk in zip(A, w):
        f += wk * np.exp(-((X - ax) ** 2 + (Y - ay) ** 2) / (2 * sig * sig))
    return f


def warp(X, Y):
    wx = X + 80 * fbm(5, X / 420, Y / 420, 3)
    wy = Y + 80 * fbm(6, X / 420 + 7.3, Y / 420 - 2.1, 3)
    return wx, wy


def regional(X, Y):
    """Relief before erosion, on any grid: floor, knolls and the mountain uplift. Returns (h, mmask)."""
    wx, wy = warp(X, Y)
    mh = np.zeros_like(X)
    for rg in RANGES:
        crest = catmull_rom(rg["pts"], 10.0)
        d, s = poly_dist(wx, wy, crest)
        cs = arclen(np.array(rg["pts"], float))
        cs = cs / cs[-1] * arclen(crest)[-1]
        Hh = np.interp(s, cs, rg["h"])
        W = np.interp(s, cs, rg["w"])
        saddle = 0.72 + 0.28 * vnoise(int(rg["h"][0]), s / 260.0, 0.5 * len(rg["pts"]))
        W = W * (0.85 + 0.3 * fbm(int(rg["w"][0]) + 3, wx / 160, wy / 160, 2) + 0.15)
        t = np.clip(1.0 - d / W, 0.0, 1.0)
        mh = np.maximum(mh, Hh * saddle * t ** 1.6)
    for m in MASSIFS:
        t = np.clip(1.0 - np.hypot(wx - m["c"][0], wy - m["c"][1]) / m["r"], 0.0, 1.0)
        mh = np.maximum(mh, m["h"] * t ** 1.6)
    keep = smoothstep(CITY_KEEP_R, CITY_KEEP_R + 120.0, city_dist(X, Y)) * (1.0 - core_mask(X, Y))
    mh *= keep
    rn = ridged(11, wx / 340, wy / 340, 5)
    mount = mh * (0.55 + 0.45 * rn) + 40.0 * smoothstep(0.0, 60.0, mh) * (ridged(12, wx / 140, wy / 140, 3) - 0.4)

    # rolling moraine country between the core and the ranges
    r_mid = np.hypot(X, (Y + 60) / 1.15)
    amp = (0.2 + 0.8 * smoothstep(240, 560, r_mid)) * keep
    hills = (14.0 * fbm(7, wx / 260, wy / 260, 4) + 4.0 * fbm(8, wx / 90, wy / 90, 3)) * amp
    ca, sa = math.cos(math.radians(DRUMLIN_ANGLE)), math.sin(math.radians(DRUMLIN_ANGLE))
    du = (wx * ca + wy * sa) / 230.0
    dv = (-wx * sa + wy * ca) / 75.0
    hills += 11.0 * smoothstep(0.05, 0.55, fbm(13, du, dv, 3)) * amp
    for (cx, cy, rx, ry, rot, hh) in KNOLLS:
        c, s_ = math.cos(math.radians(rot)), math.sin(math.radians(rot))
        lx = ((wx - cx) * c + (wy - cy) * s_) / rx
        ly = (-(wx - cx) * s_ + (wy - cy) * c) / ry
        d = np.hypot(lx, ly) * (1 + 0.15 * fbm(int(cx) & 1023, X / 60, Y / 60, 2))
        hills += hh * smoothstep(1.0, 0.0, d) ** 1.3 * keep
    es = catmull_rom(ESKER, 6.0)
    d, s_ = poly_dist(X, Y, es)
    L = arclen(es)[-1]
    breach = np.ones_like(X)
    for b in ESKER_BREAKS:
        breach *= smoothstep(12.0, 30.0, np.abs(s_ - b * L))
    crest = 9.0 * (0.75 + 0.25 * fbm(14, X / 40, Y / 40, 2)) * breach * smoothstep(0, 40, s_) * smoothstep(L, L - 40, s_)
    hills += crest * smoothstep(17.0, 0.0, d) ** 1.4
    h = floor_field(X, Y) + hills + mount

    # NE bench: a flat shoulder on the east ridge's flank, its rim broken by gullies
    pc = NE_PLATEAU["c"]
    c, s_ = math.cos(math.radians(NE_PLATEAU["rot"])), math.sin(math.radians(NE_PLATEAU["rot"]))
    lx = ((X - pc[0]) * c + (Y - pc[1]) * s_) / NE_PLATEAU["rx"]
    ly = (-(X - pc[0]) * s_ + (Y - pc[1]) * c) / NE_PLATEAU["ry"]
    q = np.hypot(np.minimum(lx, 0.0) * 1.0 + np.maximum(lx, 0.0) * 0.6, ly) * (1 + 0.16 * fbm(52, X / 60, Y / 60, 2))
    bench = NE_PLATEAU["h"] * smoothstep(1.0, 0.62, q)
    h = np.maximum(h, floor_field(X, Y) + bench + 1.5 * fbm(53, X / 30, Y / 30, 2))
    return h, np.clip(mh / 120.0, 0.0, 1.0)


def build_outer(verbose=True):
    g = np.linspace(-OUT_HALF, OUT_HALF, ON)
    X, Y = np.meshgrid(g, g)
    h, mm = regional(X, Y)
    # far out everything settles onto the ice plain
    far = smoothstep(1700.0, 2300.0, np.maximum(np.abs(X), np.abs(Y)))
    h = h * (1 - far) + (-3.0) * far
    fixed = np.zeros(h.shape, dtype=bool)
    fixed[0, :] = fixed[-1, :] = fixed[:, 0] = fixed[:, -1] = True
    h = gully_filter(h, X, Y, OCELL, 260.0, 3, 0.10, mm, seed=3, base=floor_field(X, Y), cap=0.22)
    h = erode(h, fixed, OCELL, iters=6, kf=0.004, weight=mm)
    h = thermal(h, OCELL, 0.85, 6)
    if verbose:
        print(f"backdrop range {h.min():.1f} .. {h.max():.1f} m")
    return X, Y, h


def carve(h, X, Y, ctrl, half_bed, bank_slope, z0, z1):
    """Cut a frozen channel: a flat bed, then banks rising at bank_slope until they meet the ground."""
    poly = catmull_rom(ctrl, 5.0)
    dd, ss = poly_dist(X, Y, poly)
    L = arclen(poly)[-1]
    bed = z0 + (z1 - z0) * (ss / L)
    wob = 1.0 + 0.25 * fbm(71, X / 50, Y / 50, 2)
    hb = half_bed * wob
    target = bed + np.where(dd < hb, 0.25 * (dd / hb) ** 2, 0.25 + (dd - hb) * bank_slope)
    return np.minimum(h, smin(h, target, 1.2)), poly


def lake_q(X, Y):
    """Normalised distance into the lake: < 1 is ice. The union of a few lobes, with ragged bays."""
    q = np.full(np.shape(X), 1e9)
    for (c, rx, ry, rot) in LAKE["lobes"]:
        cr, sr = math.cos(math.radians(-rot)), math.sin(math.radians(-rot))
        lx = (X - c[0]) * cr - (Y - c[1]) * sr
        ly = (X - c[0]) * sr + (Y - c[1]) * cr
        q = np.minimum(q, np.hypot(lx / rx, ly / ry))
    return q * (1 + 0.10 * fbm(81, X / 70, Y / 70, 3))


def lake_outline(level, n=96):
    """The lake's shore as a polygon: march out from the main lobe's centre to the first crossing."""
    c = np.array(LAKE["c"], float)
    pts = []
    rr = np.arange(0.0, 420.0, 1.5)
    for a in np.linspace(0, 2 * math.pi, n, endpoint=False):
        px = c[0] + rr * math.cos(a)
        py = c[1] + rr * math.sin(a)
        q = lake_q(px, py)
        out = np.nonzero(q > level)[0]
        k = out[0] if len(out) else len(rr) - 1
        pts.append((px[max(0, k - 1)], py[max(0, k - 1)]))
    return np.array(pts)


def build(outer, verbose=True):
    OX, OY, ho = outer
    g = np.linspace(-HALF, HALF, N)
    X, Y = np.meshgrid(g, g)  # row j = y, column i = x
    wx, wy = warp(X, Y)

    # 1. The backdrop's eroded relief, resampled to the play grid, plus fine detail and erosion.
    #    The border keeps the backdrop heights exactly (the two terrains meet there).
    h = sample_cubic(ho, OUT_HALF, OCELL, X, Y)
    _, mm = regional(X, Y)
    edge = np.minimum(HALF - np.abs(X), HALF - np.abs(Y))
    fade = smoothstep(0.0, 60.0, edge)
    keep = smoothstep(CITY_KEEP_R, CITY_KEEP_R + 120.0, city_dist(X, Y)) * (1.0 - core_mask(X, Y))
    detail = mm * 10.0 * (ridged(3, wx / 75, wy / 75, 4) - 0.45) + keep * 1.4 * fbm(9, X / 38, Y / 38, 3)
    h += detail * fade
    for lr in LANDMARK_RIDGES:
        crest = catmull_rom(lr["pts"], 6.0)
        d, s_ = poly_dist(X, Y, crest)
        cs = arclen(np.array(lr["pts"], float))
        cs = cs / cs[-1] * arclen(crest)[-1]
        t = np.clip(1.0 - d / np.interp(s_, cs, lr["w"]), 0.0, 1.0)
        ridge = floor_field(X, Y) + np.interp(s_, cs, lr["h"]) * t ** 1.25 * (0.9 + 0.1 * fbm(91, X / 40, Y / 40, 2))
        h = np.maximum(h, ridge)
    h = gully_filter(h, X, Y, CELL, 64.0, 3, 0.12, (0.3 + 0.7 * mm) * fade, seed=5, base=floor_field(X, Y), cap=0.15)
    fixed = edge < CELL * 0.5
    h = erode(h, fixed, CELL, iters=6, kf=0.003, weight=mm * fade)
    h = thermal(h, CELL, 0.85, 4)
    h[fixed] = sample_cubic(ho, OUT_HALF, OCELL, X, Y)[fixed]

    # 2. Glacier: a smooth convex tongue that fills its valley, between lateral moraines
    gl = catmull_rom(GLACIER, 6.0)
    zc = bilinear(h, gl[:, 0], gl[:, 1])
    zc = gauss_smooth_1d(np.minimum.accumulate(zc), 8.0)
    d, s = poly_dist(X, Y, gl)
    gs = arclen(np.array(GLACIER, float))
    gs = gs / gs[-1] * arclen(gl)[-1]
    GW = np.interp(s, gs, GLACIER_HALF) * (1 + 0.08 * fbm(62, X / 40, Y / 40, 2))
    GZ = np.interp(s, arclen(gl), zc)
    u = d / GW
    surf = GZ + 5.0 * np.clip(1 - u * u, 0, 1) + 0.8 * fbm(61, X / 25, Y / 25, 2)
    inside = smoothstep(1.15, 0.85, u)
    h = h * (1 - inside) + surf * inside
    h += 6.0 * np.exp(-((u - 1.25) / 0.16) ** 2) * smoothstep(0, 60, s) * (1 + 0.3 * fbm(63, X / 30, Y / 30, 2))
    snout = np.array(GLACIER[-1], float)
    dirv = snout - np.array(GLACIER[-2], float)
    dirv /= np.linalg.norm(dirv)
    along = (X - snout[0]) * dirv[0] + (Y - snout[1]) * dirv[1]
    ds = np.hypot(X - snout[0], Y - snout[1])
    h += 7.0 * np.exp(-((ds - 52) / 12) ** 2) * smoothstep(-25, 15, along) * (1 + 0.3 * fbm(64, X / 20, Y / 20, 2))

    # 3. The east snow valley (a broad trough), then the river, ravine and stream beds
    ev = catmull_rom(EAST_VALLEY, 8.0)
    d, s = poly_dist(X, Y, ev)
    h += (-6.0 * np.exp(-(d / 26.0) ** 2) - 3.0 * np.exp(-(d / 70.0) ** 2)) * smoothstep(0, 40, s)
    polys = dict(glacier=gl, east_valley=ev)
    for name, (ctrl, hb, bank, z0, z1) in RIVERS.items():
        h, polys[name] = carve(h, X, Y, ctrl, hb, bank, z0, z1)

    # 4. Frozen lake: flat ice in an irregular, gently shelving shore
    q = lake_q(X, Y)
    shore = LAKE["level"] + 0.4 + np.maximum(0.0, q - 0.92) * LAKE["rx"] * 0.09
    h = np.minimum(h, smin(h, shore, 2.0))
    lake_in = smoothstep(0.97, 0.9, q)
    h = h * (1 - lake_in) + LAKE["level"] * lake_in

    # 5. The core keeps the original terrain; under the base city the ground stays as it was
    old = old_core_height(X, Y)
    cm = np.maximum(core_mask(X, Y), smoothstep(CITY_KEEP_R + 40.0, CITY_KEEP_R - 40.0, city_dist(X, Y)))
    h = h * (1 - cm) + old * cm

    # 6. Roads: routed over the finished ground, then graded with cut / fill shoulders
    avoid = np.zeros_like(h)
    avoid += 8.0 * smoothstep(1.4, 0.95, q)                                # off the lake ice
    avoid += 6.0 * smoothstep(1.5, 0.9, u)                                 # and off the glacier
    avoid += 4.0 * (np.hypot(X, Y) < 240)                                  # and out of the pit
    for name in RIVERS:
        dr, _ = poly_dist(X, Y, polys[name])
        avoid += 1.5 * smoothstep(30.0, 10.0, dr)                          # cross channels square on
    avoid += 3.0 * smoothstep(CITY_BLOCK_R + 30, CITY_BLOCK_R - 10, city_dist(X, Y))
    roads_out = {}
    for rd in ROADS:
        rd = dict(rd)
        pts = [tuple(p) for p in rd["pts"]]
        if rd.get("attach"):
            pts[0] = nearest_on(roads_out[rd["attach"]]["poly"], pts[0])
        if rd.get("attach_end"):
            pts[-1] = nearest_on(roads_out[rd["attach_end"]]["poly"], pts[-1])
        if rd.get("route"):
            raw = [pts[0]]
            for a, b in zip(pts[:-1], pts[1:]):
                raw += astar(h, a, b, rd["grade"], avoid)[1:]
            sm = smooth_path(raw, 6.0, 5, 3)
            sm[0], sm[-1] = pts[0], pts[-1]
            poly = catmull_rom(resample(sm, 16.0), 3.0)
        else:
            poly = catmull_rom(pts, 3.0)
        prof, keep_r, ford = grade_road(h, poly, rd, polys)
        h = apply_road(h, X, Y, poly, prof, keep_r, rd["width"])
        paved = keep_r & ~ford
        if rd["name"] == "east_line":
            (x, y), rx, _, _ = EAST_DRIFTS[0]
            paved &= np.hypot(poly[:, 0] - x, poly[:, 1] - y) > rx
        rd.update(poly=poly, prof=prof, keep=paved, bridge_gap=~keep_r, ford=ford)
        roads_out[rd["name"]] = rd

    pad_levels = {}
    for sid, (road, near, off) in PULLOUTS.items():
        poly = roads_out[road]["poly"]
        k = int(np.argmin(np.hypot(poly[:, 0] - near[0], poly[:, 1] - near[1])))
        t = poly[min(k + 1, len(poly) - 1)] - poly[max(k - 1, 0)]
        t /= np.linalg.norm(t)
        n = np.array([-t[1], t[0]])
        if np.dot(n, poly[k]) < 0:
            n = -n
        c = poly[k] + n * off
        rot = math.degrees(math.atan2(t[1], t[0]))
        _, _, size, _ = SITES[sid]
        SITES[sid] = ((round(c[0], 1), round(c[1], 1)), (round(c[0], 1), round(c[1], 1)), size, round(rot, 1))
        # The tanker sits on the uphill side of a bend. Sampling the hillside
        # as its pad level raised the outside lane 7 m above the graded road.
        if sid == "tanker":
            pad_levels[SITES[sid][1]] = float(roads_out[road]["prof"][k])
    # E2 repair site: a work pad between the east line and the fallen tower, along the road, so a truck
    # parked in the ring stands level instead of rolling off down the hillside
    _, _, m, rot = east_pylons(roads_out["east_line"]["poly"])
    c = (round(float(m[0]), 1), round(float(m[1]), 1))
    SITES["pylon_e2"] = (c, c, SITES["pylon_e2"][2], round(rot, 1))
    pads = [(v[1], v[2], v[3]) for v in SITES.values() if v[1] is not None] + EXTRA_PADS
    for (pc, size, rot) in pads:
        h = apply_pad(h, X, Y, pc, size, rot, pad_levels.get(pc))

    # Blend the northern apron into the downhill shoulder. Keep the parking
    # rectangle flat and leave distant terrain and the inside of the bend alone.
    tx, ty = SITES["tanker"][1]
    blend = smoothstep(45., 24., np.abs(X - (tx - 12.))) * smoothstep(44., 19., np.abs(Y - (ty + 25.)))
    blend *= smoothstep(12., 23., Y - ty)
    for _ in range(8):
        local = (np.roll(h, 1, 0) + np.roll(h, -1, 0) + np.roll(h, 1, 1) + np.roll(h, -1, 1)) * 0.25
        h += (local - h) * blend

    # Cut the west channel after grading so the bridgeheads stay level. The broken
    # spans follow the deeper bed. Keep the steep banks well past both shoulders.
    channel, _ = poly_dist(X, Y, polys["ravine"])
    west_cut = 9.0 * smoothstep(16.0, 6.0, channel) * smoothstep(-225.0, -260.0, X) * smoothstep(-470.0, -420.0, X)

    h -= west_cut
    if verbose:
        print(f"play terrain range {h.min():.1f} .. {h.max():.1f} m")
    return X, Y, h, list(roads_out.values()), dict(polys, west_cut=west_cut, core=cm, lake_q=q, glacier_u=u,
                                                   lake_outline=lake_outline(0.92))


def gauss_smooth_1d(v, sigma_samples):
    if sigma_samples <= 0:
        return v
    r = int(3 * sigma_samples)
    k = np.exp(-0.5 * (np.arange(-r, r + 1) / sigma_samples) ** 2)
    k /= k.sum()
    pad = np.r_[np.full(r, v[0]), v, np.full(r, v[-1])]
    return np.convolve(pad, k, mode="valid")


def grade_road(h, poly, rd, polys):
    """Road profile: smoothed ground within the grade limit, ends pinned to the ground.

    Fords dip into the channel bed (steeper ramps allowed there) and are left unpaved; bridge
    gaps keep their ground and are left unbuilt.
    """
    s = arclen(poly)
    ds = max(1e-6, np.diff(s).mean())
    t = bilinear(h, poly[:, 0], poly[:, 1])
    keep = np.ones(len(poly), dtype=bool)
    for (_, a, b) in rd.get("gaps", []):
        da = np.hypot(poly[:, 0] - a[0], poly[:, 1] - a[1])
        db = np.hypot(poly[:, 0] - b[0], poly[:, 1] - b[1])
        ia, ib = sorted((int(np.argmin(da)), int(np.argmin(db))))
        keep[ia:ib + 1] = False
    ford = np.zeros(len(poly), dtype=bool)
    near = np.full(len(poly), 1e9)
    if rd.get("fords"):
        for name in ("river", "ravine", "stream", "east_valley"):
            dd, _ = poly_dist(poly[:, 0], poly[:, 1], polys[name])
            hb = {"river": 13.0, "ravine": 9.0, "stream": 8.0, "east_valley": 18.0}[name]
            ford |= dd < hb + 4.0
            near = np.minimum(near, dd - hb)
    want = gauss_smooth_1d(t, 18.0 / ds)
    tight = np.clip(near / rd.get("ford_reach", 30.0), 0.0, 1.0)  # follow the ground into a ford
    want = want * tight + t * (1 - tight)
    reach = rd.get("ford_reach", 30.0)
    g = np.where(near < reach, max(rd["grade"], rd.get("ford_grade", 0.20)), rd["grade"]) * ds
    G = np.r_[0.0, np.cumsum(g[1:])]
    lo = np.maximum(t[0] - G, t[-1] - (G[-1] - G))
    hi = np.minimum(t[0] + G, t[-1] + (G[-1] - G))
    prof = np.clip(want, lo, hi)
    for _ in range(4):
        for k in range(1, len(prof)):
            prof[k] = np.clip(prof[k], prof[k - 1] - g[k], prof[k - 1] + g[k])
        for k in range(len(prof) - 2, -1, -1):
            prof[k] = np.clip(prof[k], prof[k + 1] - g[k + 1], prof[k + 1] + g[k + 1])
        prof = np.clip(gauss_smooth_1d(prof, 3.0 / ds) * tight + prof * (1 - tight), lo, hi)
    prof[0], prof[-1] = t[0], t[-1]
    prof[~keep] = t[~keep]
    return prof, keep, ford


def apply_road(h, X, Y, poly, prof, keep, width):
    half = width * 0.5
    reach = half + 30.0
    lo = poly.min(axis=0) - reach
    hi = poly.max(axis=0) + reach
    sel = (X >= lo[0]) & (X <= hi[0]) & (Y >= lo[1]) & (Y <= hi[1])
    px, py = X[sel], Y[sel]
    d, s = poly_dist(px, py, poly)
    sl = arclen(poly)
    L = np.interp(s, sl, prof)
    kp = np.interp(s, sl, keep.astype(float)) > 0.5
    cur = h[sel]
    flat = half + 1.5
    allow = np.maximum(0.0, d - flat) * 0.75  # cut and fill shoulders about 37 degrees
    new = L + np.clip(cur - L, -allow, allow)
    new = np.where(d <= flat, L, new)
    cur = np.where(kp & (d < reach), new, cur)
    h = h.copy()
    h[sel] = cur
    return h


def apply_pad(h, X, Y, c, size, rot, level=None):
    cr, sr = math.cos(math.radians(rot)), math.sin(math.radians(rot))
    samples = [(0.0, 0.0)] + [(sx * size[0] * 0.35, sy * size[1] * 0.35) for sx in (-1, 1) for sy in (-1, 1)]
    vals = [bilinear(h, c[0] + a * cr - b * sr, c[1] + a * sr + b * cr) for (a, b) in samples]
    target = float(np.mean(vals)) if level is None else level
    dx = X - c[0]
    dy = Y - c[1]
    lx = dx * cr + dy * sr
    ly = -dx * sr + dy * cr
    out = np.maximum(np.abs(lx) - size[0] * 0.5, np.abs(ly) - size[1] * 0.5)
    apron = max(10.0, 0.4 * min(size))
    k = smoothstep(CELL * 1.5, CELL * 1.5 + apron, out)
    return target + (h - target) * k


# ---------------------------------------------------------------------------------------------
# Surfaces (paint polygons for the polar palette)
# ---------------------------------------------------------------------------------------------
def surface_paints(feat):
    """Ordered [(biome, polygon)]: later entries win. Base is "snow" (shallow, packed crust)."""
    paints = []
    gl = feat["glacier"]
    glr = resample(gl, 12.0)
    for side in (1, -1):
        hw = np.interp(np.linspace(0, 1, len(glr)), np.linspace(0, 1, len(GLACIER_HALF)), np.array(GLACIER_HALF) * 1.25)
        paints.append(("sand", band_polygon(offset_poly(glr, side * hw), 10.0, 18.0, 0.3, 3 + side)))
    paints.append(("grass_dark", band_polygon(feat["river"], 17.0, 20.0, 0.25, 1)))
    paints.append(("grass_dark", band_polygon(feat["ravine"], 9.0, 14.0, 0.2, 2)))
    paints.append(("grass_dark", band_polygon(feat["stream"], 11.0, 20.0, 0.25, 3)))
    paints.append(("grass_dark", band_polygon(feat["east_valley"], np.linspace(28, 20, 8), 20.0, 0.3, 4)))
    for i, b in enumerate(DRIFTS):
        paints.append(("grass_dark", blob_polygon(b["c"], b["rx"], b["ry"], b["rot"], 16, 0.22, i)))
    for center, rx, ry, angle in EAST_DRIFTS:
        paints.append(("grass_dark", blob_polygon(center, rx, ry, angle, 18, 0.10, 17)))
    paints.append(("dry_grass", feat["lake_outline"]))
    paints.append(("dry_grass", band_polygon(gl, np.array(GLACIER_HALF) * 0.9, 16.0, 0.08, 5)))
    return paints


# ---------------------------------------------------------------------------------------------
# Preview
# ---------------------------------------------------------------------------------------------
def shade_image(h, cell):
    gy, gx = np.gradient(h, cell)
    light = np.array([-0.6, 0.55, 0.58])
    light /= np.linalg.norm(light)
    nz = 1.0 / np.sqrt(gx * gx + gy * gy + 1)
    shade = np.clip((-gx * light[0] - gy * light[1] + light[2]) * nz, 0, 1)
    slope = np.degrees(np.arctan(np.hypot(gx, gy)))
    base = np.stack([0.86 * np.ones_like(h), 0.88 * np.ones_like(h), 0.92 * np.ones_like(h)], -1)
    rockc = np.where((h > 60)[..., None], np.array([0.46, 0.47, 0.5]), np.array([0.55, 0.6, 0.68]))
    base = np.where((slope > 37)[..., None], rockc, base)
    img = base * (0.35 + 0.75 * shade[..., None])
    step = 20.0 if cell > 10 else 10.0
    contour = (np.floor(h / step) != np.floor(np.roll(h, 1, 0) / step)) | (np.floor(h / step) != np.floor(np.roll(h, 1, 1) / step))
    img[contour] *= 0.85
    return (np.clip(img, 0, 1) * 255).astype(np.uint8)[::-1]  # north up


def preview(h, roads, paints, path, scale=1.0):
    from PIL import Image, ImageDraw

    im = Image.fromarray(shade_image(h, CELL)).resize((int(1600 * scale), int(1600 * scale)), Image.BILINEAR)
    dr = ImageDraw.Draw(im, "RGBA")

    def P(x, y):
        return ((x + HALF) * scale, (HALF - y) * scale)

    cols = {"grass_dark": (120, 170, 255, 60), "dry_grass": (40, 220, 230, 80), "sand": (150, 110, 60, 80)}
    for biome, poly in paints:
        dr.polygon([P(*p) for p in poly], fill=cols.get(biome, (255, 0, 255, 60)))
    for rd in roads:
        pts, keep, ford = rd["poly"], rd["keep"], rd["ford"]
        w = max(2, int(rd["width"] * scale * 0.7))
        for mask, col in ((keep, (200, 110, 40, 255)), (ford, (40, 90, 220, 255))):
            seg = []
            for k in range(len(pts)):
                if mask[k]:
                    seg.append(P(*pts[k]))
                else:
                    if len(seg) > 1:
                        dr.line(seg, fill=col, width=w)
                    seg = []
            if len(seg) > 1:
                dr.line(seg, fill=col, width=w)
    for sid, (m, pc, size, rot) in SITES.items():
        x, y = P(*m)
        dr.ellipse([x - 6, y - 6, x + 6, y + 6], outline=(255, 40, 40, 255), width=2)
        dr.text((x + 8, y - 6), sid, fill=(20, 20, 30, 255))
    dr.rectangle([P(BOUNDS_MIN[0], BOUNDS_MAX[1]), P(BOUNDS_MAX[0], BOUNDS_MIN[1])], outline=(40, 120, 255, 200))
    cx, cy = P(*CITY_C)
    r = CITY_BLOCK_R * scale
    dr.ellipse([cx - r, cy - r, cx + r, cy + r], outline=(255, 60, 160, 200), width=2)
    path.parent.mkdir(parents=True, exist_ok=True)
    im.save(path)
    print(f"preview -> {path.relative_to(ROOT)}")


def ranges(X, Y, base):
    """Blend foothills into the shaft's alpine relief, leaving the basin and engine city intact."""
    radius = np.hypot(X, Y)
    warp = 245 * fbm(311, X / 940, Y / 940, 3)
    rise = smoothstep(1120, 2300, radius + warp)
    rise *= smoothstep(HALF + 50, HALF + 350, np.maximum(abs(X), abs(Y)))
    rise *= smoothstep(CITY_KEEP_R, CITY_KEEP_R + 610, city_dist(X, Y))
    # Short spurs near the passes, longer ridges on the skyline.
    high = smoothstep(1750, 4400, radius + warp)
    spurs = 0.44 * (alpine(X * 2.4, Y * 2.4) - 560)
    peaks = alpine(X, Y) - 270
    return base + rise * (np.maximum(0, spurs) * (1 - high) + peaks * high)


def build_ranges(outer, h):
    X, Y, ho = outer
    sub = int(FAR_CELL / OCELL)
    offset = int((FAR_HALF - OUT_HALF) / FAR_CELL)
    mid = stitch_ring(ranges(X, Y, outer_grid(ho, h)), sub)
    axis = np.arange(-FAR_HALF, FAR_HALF + FAR_CELL, FAR_CELL)
    x, y = np.meshgrid(axis, axis)
    far = sink_under(ranges(x, y, -3.0), mid, offset, offset, sub)
    return mid, far


def preview_outer(ho, path):
    from PIL import Image, ImageDraw

    im = Image.fromarray(shade_image(ho, OCELL)).resize((960, 960), Image.BILINEAR)
    dr = ImageDraw.Draw(im, "RGBA")
    k = 960 / (2 * OUT_HALF)
    dr.rectangle([(OUT_HALF - HALF) * k, (OUT_HALF - HALF) * k, (OUT_HALF + HALF) * k, (OUT_HALF + HALF) * k],
                 outline=(255, 60, 60, 255), width=2)
    for a0, a1 in ((-178, -94), (-86, -2), (2, 62), (118, 178)):
        for rr in (480, 700):
            pts = [((OUT_HALF + CITY_C[0] + rr * math.cos(math.radians(a))) * k,
                    (OUT_HALF - CITY_C[1] - rr * math.sin(math.radians(a))) * k) for a in range(a0, a1 + 1, 4)]
            dr.line(pts, fill=(255, 60, 160, 255), width=1)
    im.save(path)
    print(f"preview -> {path.relative_to(ROOT)}")


def road_report(roads, h):
    for rd in roads:
        poly, prof, keep = rd["poly"], rd["prof"], rd["keep"] | rd["ford"]
        s = arclen(poly)
        gr = np.abs(np.diff(prof)) / np.maximum(1e-6, np.diff(s))
        paved = rd["keep"][1:] & rd["keep"][:-1]
        t = bilinear(h, poly[:, 0], poly[:, 1])
        print(f"  {rd['name']:<15} {s[-1]:6.0f} m  z {prof.min():6.1f}..{prof.max():6.1f}  "
              f"max grade {100 * gr[paved].max():4.1f}%  fords {int(rd['ford'].sum())}  "
              f"dev {np.abs(t - prof)[keep].max():.2f} m")


# ---------------------------------------------------------------------------------------------
# Scatter: traces of nature (dead spruce stands, crags, brush, ice) and the roadside furniture
# ---------------------------------------------------------------------------------------------
def _rng(seed):
    return np.random.default_rng(seed)


def _grid_sample(h, x, y):
    return bilinear(h, x, y)


def _slope_deg(h):
    gy, gx = np.gradient(h, CELL)
    return np.degrees(np.arctan(np.hypot(gx, gy)))


def road_distance(X, Y, roads, pad=0.0):
    """Distance to the nearest road edge (centre line minus half width)."""
    d = np.full(X.shape, 1e9)
    for rd in roads:
        poly = rd["poly"]
        lo = poly.min(axis=0) - 80
        hi = poly.max(axis=0) + 80
        sel = (X >= lo[0]) & (X <= hi[0]) & (Y >= lo[1]) & (Y <= hi[1])
        dd, _ = poly_dist(X[sel], Y[sel], poly)
        cur = d[sel]
        d[sel] = np.minimum(cur, dd - rd["width"] * 0.5)
    return d


def pad_distance(X, Y):
    d = np.full(X.shape, 1e9)
    pads = [(v[1], v[2], v[3]) for v in SITES.values() if v[1] is not None] + EXTRA_PADS
    for (c, size, rot) in pads:
        cr, sr = math.cos(math.radians(rot)), math.sin(math.radians(rot))
        lx = (X - c[0]) * cr + (Y - c[1]) * sr
        ly = -(X - c[0]) * sr + (Y - c[1]) * cr
        d = np.minimum(d, rect_sd(lx, ly, -size[0] / 2, -size[1] / 2, size[0] / 2, size[1] / 2))
    for (m, _, _, _) in SITES.values():
        d = np.minimum(d, np.hypot(X - m[0], Y - m[1]) - 24.0)
    return d


def scatter(X, Y, h, roads, feat):
    out = {}
    # Keep seeded scatter on the natural slopes. The excavated ice faces stay clear.
    slope = _slope_deg(h + feat["west_cut"])
    mm = np.clip(regional(X, Y)[1], 0, 1)
    d_road = road_distance(X, Y, roads)
    d_pad = pad_distance(X, Y)
    d_riv = np.full(X.shape, 1e9)
    for name, (_, hb, _, _, _) in RIVERS.items():
        dd, _ = poly_dist(X, Y, feat[name])
        d_riv = np.minimum(d_riv, dd - hb)
    lake_q_ = feat["lake_q"]
    gl_u = feat["glacier_u"]
    wild = ((feat["core"] < 0.02) & (city_dist(X, Y) > CITY_KEEP_R + 30.0) & (np.abs(X) < 790) & (np.abs(Y) < 790)
            & (d_pad > 14.0) & (lake_q_ > 1.06) & (gl_u > 1.25))

    def pick(mask_density, spacing, seed, cap):
        """Jittered-grid sampling: one candidate per spacing cell, kept with probability density."""
        r = _rng(seed)
        g = np.arange(-HALF + spacing * 0.5, HALF, spacing)
        cx, cy = np.meshgrid(g, g)
        cx = cx + r.uniform(-0.45, 0.45, cx.shape) * spacing
        cy = cy + r.uniform(-0.45, 0.45, cy.shape) * spacing
        dens = bilinear(mask_density, cx, cy)
        keep = r.uniform(0, 1, cx.shape) < dens
        px, py = cx[keep], cy[keep]
        if len(px) > cap:
            idx = r.choice(len(px), cap, replace=False)
            px, py = px[idx], py[idx]
        return px, py

    # Dead spruce stands: patchy, thicker along the river terraces, the lake shore and the foothills
    patch = smoothstep(0.02, 0.32, fbm(21, X / 170, Y / 170, 3))
    near_water = smoothstep(150.0, 25.0, d_riv) * 0.7 + smoothstep(2.4, 1.2, lake_q_) * 0.6
    foothill = smoothstep(0.02, 0.15, mm) * smoothstep(0.6, 0.3, mm)
    dens = np.clip(patch * (0.35 + near_water + 0.6 * foothill), 0, 1)
    dens *= wild & (d_road > 8.0) & (d_riv > 4.0) & (slope < 24.0) & (h < 75.0)
    dens *= 0.55
    tx, ty = pick(dens, 7.0, 31, 1400)
    tz = _grid_sample(h, tx, ty) - 0.4
    r = _rng(32)
    out["forest"] = np.c_[tx, ty, tz, r.uniform(0, 360, len(tx)), r.integers(0, 5, len(tx)),
                          r.uniform(-4, 4, len(tx)), r.uniform(-4, 4, len(tx))]

    # Brush: dead willow / birch sticks on the stream and river banks and round the drifts
    dens = (smoothstep(60.0, 8.0, d_riv) * 0.6 + smoothstep(1.8, 1.1, lake_q_) * 0.5) * patch
    dens *= wild & (d_road > 4.0) & (d_riv > 1.5) & (slope < 20.0)
    sx, sy = pick(dens * 0.5, 9.0, 41, 420)
    r = _rng(42)
    out["brush"] = np.c_[sx, sy, _grid_sample(h, sx, sy) - 0.2, r.uniform(0, 360, len(sx)), r.integers(0, 9999, len(sx))]

    # Crags: frost-shattered rock on the steep mountain faces and knoll crests
    dens = smoothstep(30.0, 42.0, slope) * smoothstep(0.02, 0.2, mm) + 0.25 * smoothstep(20.0, 30.0, slope)
    dens *= (d_road > 6.0) & (d_pad > 10.0) & (feat["core"] < 0.02) & (city_dist(X, Y) > CITY_KEEP_R + 20) & (gl_u > 1.2)
    cx, cy = pick(np.clip(dens, 0, 1) * 0.7, 10.0, 51, 1600)
    r = _rng(52)
    out["crags"] = np.c_[cx, cy, _grid_sample(h, cx, cy) - 0.6, 1.6 + 5.5 * r.uniform(0, 1, len(cx)) ** 2,
                         r.integers(0, 99999, len(cx))]

    # Erratic boulders: on the open plain, many within winch reach of a road (natural anchors)
    dens = (smoothstep(45.0, 14.0, d_road) * 0.08 + 0.012) * wild * (slope < 18.0) * (d_road > 9.0) * (d_riv > 6.0)
    bx, by = pick(dens, 12.0, 61, 90)
    r = _rng(62)
    out["boulders"] = np.c_[bx, by, _grid_sample(h, bx, by) - 0.2, r.uniform(0, 360, len(bx)), r.integers(1, 60, len(bx))]

    # Wind drifts on the open plain (long axis across the wind from the north-north-east)
    dens = 0.05 * wild * (slope < 12.0) * (d_road > 10.0) * (d_riv > 10.0) * smoothstep(0.1, 0.4, fbm(71, X / 120, Y / 120, 2) + 0.3)
    dx_, dy_ = pick(dens, 14.0, 71, 160)
    r = _rng(72)
    out["drifts"] = np.c_[dx_, dy_, _grid_sample(h, dx_, dy_) - 0.3, 160 + r.uniform(-15, 15, len(dx_)),
                          r.integers(1, 999, len(dx_))]

    # Lake pressure ridges: tilted ice plates along a few cracks across the ice
    plates = []
    r = _rng(81)
    drill = drill_point()[0]
    camp = np.array(SITES["lake_camp"][0], float)
    c = np.array(LAKE["c"], float)
    for k, ang in enumerate((-10.0, 38.0, 82.0, 140.0)):
        a = math.radians(ang + r.uniform(-8, 8))
        dvec = np.array([math.cos(a), math.sin(a)])
        nvec = np.array([-dvec[1], dvec[0]])
        off = r.uniform(-40, 40)
        for t in np.arange(-180, 180, 4.5):
            pnt = c + dvec * t + nvec * (off + 9 * math.sin(t / 23.0 + k))
            # keep the drill rig and the drive out to it clear of the ridges
            clear = min(np.linalg.norm(pnt - drill), seg_dist(pnt, camp, drill))
            if lake_q(pnt[0], pnt[1]) < 0.86 and r.uniform() < 0.8 and clear > 18.0:
                plates.append([pnt[0], pnt[1], LAKE["level"], math.degrees(a) + r.uniform(-30, 30),
                               r.uniform(1.2, 3.6), r.uniform(12, 38) * (1 if r.uniform() < 0.5 else -1),
                               int(r.integers(0, 9999))])
    out["ice"] = np.array(plates)

    # Seracs: broken ice blocks on the glacier's lower tongue and snout
    gl = feat["glacier"]
    L = arclen(gl)
    blocks = []
    for k in range(70):
        t = r.uniform(0.55, 1.0) * L[-1]
        pnt = np.array([np.interp(t, L, gl[:, 0]), np.interp(t, L, gl[:, 1])])
        j = min(len(gl) - 2, int(np.searchsorted(L, t)))
        tan = gl[j + 1] - gl[j]
        tan /= np.linalg.norm(tan)
        hw = np.interp(t / L[-1], np.linspace(0, 1, len(GLACIER_HALF)), GLACIER_HALF)
        pnt = pnt + np.array([-tan[1], tan[0]]) * r.uniform(-0.8, 0.8) * hw
        blocks.append([pnt[0], pnt[1], float(_grid_sample(h, pnt[0], pnt[1])) - 0.8, r.uniform(0, 360),
                       r.uniform(2.0, 6.0), int(r.integers(0, 9999))])
    out["seracs"] = np.array(blocks)
    for k, v in out.items():
        print(f"  scatter {k:<9} {len(v)}")
    return out


def east_pylons(poly):
    """East power line tower positions (xy), the index of E2 and its repair site: centre and road heading.

    Towers stand every 112 m on the outside of the east line, 26 m off the centre line. E2 is the one
    nearest the site table's rough point; its repair site sits between the road and the fallen tower,
    45 % of the way from the tower.
    """
    s = arclen(poly)
    tan = np.gradient(poly, axis=0)
    tan /= np.linalg.norm(tan, axis=1)[:, None]
    nrm = np.c_[-tan[:, 1], tan[:, 0]]
    xy = []
    for t in np.arange(110.0, s[-1] - 20, 112.0):
        k = int(np.searchsorted(s, t))
        n = nrm[k] if np.dot(nrm[k], poly[k]) > 0 else -nrm[k]
        xy.append(poly[k] + n * 26.0)
    xy = np.array(xy)
    e2 = int(np.argmin(np.hypot(xy[:, 0] - E2_NEAR[0], xy[:, 1] - E2_NEAR[1])))
    k = int(np.argmin(np.hypot(poly[:, 0] - xy[e2, 0], poly[:, 1] - xy[e2, 1])))
    m = xy[e2] + (poly[k] - xy[e2]) * 0.45
    rot = math.degrees(math.atan2(tan[k, 1], tan[k, 0]))
    return xy, e2, m, rot


def roadside(roads, h):
    """Light masts on the main lines' bends, and the east power line."""
    out = {}
    lights = []
    main = {"east_line", "west_line", "ind_line"}
    for rd in roads:
        if rd["name"] in ("garage_spur", "warehouse_spur", "bridgehead"):
            continue
        poly = rd["poly"]
        s = arclen(poly)
        tan = np.gradient(poly, axis=0)
        tan /= np.linalg.norm(tan, axis=1)[:, None]
        nrm = np.c_[-tan[:, 1], tan[:, 0]]
        if rd["name"] in main:
            # light masts on the outside of the sharper bends: local maxima of the turning angle
            turn = np.zeros(len(poly))
            for k in range(6, len(poly) - 6):
                u = poly[k] - poly[k - 6]
                v = poly[k + 6] - poly[k]
                turn[k] = math.degrees(math.atan2(u[0] * v[1] - u[1] * v[0], u[0] * v[0] + u[1] * v[1]))
            chosen = []
            for k in np.argsort(-np.abs(turn)):
                if abs(turn[k]) < 9.0 or len(chosen) >= 7:
                    break
                if any(abs(s[k] - s[c]) < 90 for c in chosen) or not rd["keep"][k]:
                    continue
                q = poly[k] - nrm[k] * np.sign(turn[k]) * (rd["width"] * 0.5 + 6.0)
                if abs(q[0]) < 140 and -330 < q[1] < -255:
                    continue
                chosen.append(k)
                lights.append([q[0], q[1], float(bilinear(h, q[0], q[1]))])
    out["lights"] = np.array(lights)

    # East power line: towers every ~112 m on the outside of the east line, 26 m off the road (the E2
    # repair site and its work pad were set while the terrain was built, see east_pylons)
    rd = next(r for r in roads if r["name"] == "east_line")
    xy, e2, _, _ = east_pylons(rd["poly"])
    pyl = np.array([[q[0], q[1], float(bilinear(h, q[0], q[1]))] for q in xy])
    out["pylons"] = pyl
    out["e2"] = e2
    return out


# ---------------------------------------------------------------------------------------------
# Writers
# ---------------------------------------------------------------------------------------------
def write_hmap(path, grid, half, cell, scale):
    raw = np.clip(np.round(grid / scale), -32767, 32767).astype("<i2")
    rows, cols = grid.shape
    with open(path, "wb") as f:
        f.write(b"GKHM")
        f.write(struct.pack("<III", 1, cols, rows))
        f.write(struct.pack("<ffffff", -half, -half, cell, cell, scale, 0.0))
        f.write(raw.tobytes())
    print(f"hmap -> {path.relative_to(ROOT)}  ({cols}x{rows}, {grid.min():.1f}..{grid.max():.1f} m)")


def stitch_border(h):
    """Lay the play terrain's outermost backdrop cell ring on the backdrop's own coarse cells.

    The engine jitters every grid vertex off its lattice point by up to 35 % of a cell, except on a
    terrain's own outer edge, so the backdrop's vertices around the play square wander +-9 m across it.
    The backdrop therefore stays level with the play terrain for one cell inside the square (see
    outer_grid) and only sinks behind that; here the play terrain's last 25 m become the bilinear surface
    of those backdrop cells, so the two meshes there are the same surface 0.2 m apart and the seam (a
    dashed dark line of skirt on the map before) has nothing left to show.
    """
    g = h.copy()
    n = g.shape[0]
    last = n - 1
    for j in range(n):
        for i in range(n):
            if min(j, i, last - j, last - i) > SUB:
                continue
            j0 = min(j // SUB * SUB, last - SUB)
            i0 = min(i // SUB * SUB, last - SUB)
            ty, tx = (j - j0) / SUB, (i - i0) / SUB
            g[j, i] = ((h[j0, i0] * (1 - tx) + h[j0, i0 + SUB] * tx) * (1 - ty)
                       + (h[j0 + SUB, i0] * (1 - tx) + h[j0 + SUB, i0 + SUB] * tx) * ty)
    return g


def outer_grid(ho, h, fade_cells=8):
    """The backdrop's heights: its own relief outside, the play terrain's on the shared border, sunk inside.

    The play terrain's river, ridges and glacier reshape its edge after it was cut from the backdrop, so
    the backdrop right outside can be tens of metres off (87 m where the river leaves on the west). That
    step is a cliff of rock faces tracing the square on the map. The difference is carried outward and
    faded over `fade_cells` backdrop cells: valleys open out of the play area and close again, ridges
    taper into the backdrop's own relief.
    """
    g = ho.copy()
    n = ho.shape[0]
    lo, hi = OFF, OFF + CELLS // SUB

    def edge_value(jj, ii):
        return h[(jj - OFF) * SUB, (ii - OFF) * SUB]

    for jj in range(n):
        for ii in range(n):
            cj, ci = min(max(jj, lo), hi), min(max(ii, lo), hi)
            k = max(abs(jj - cj), abs(ii - ci))
            if k == 0:
                # The border ring and the ring inside it sit 0.2 m proud of the play terrain (so its dark
                # skirt stays covered however far the engine's vertex jitter moves them); further in, the
                # backdrop is sunk out of sight under the play terrain.
                ring = min(jj - lo, hi - jj, ii - lo, hi - ii)
                g[jj, ii] = edge_value(jj, ii) + (0.2 if ring <= 1 else -30.0)
            elif k < fade_cells:
                t = k / fade_cells
                w = 1.0 - t * t * (3.0 - 2.0 * t)
                g[jj, ii] = ho[jj, ii] + (edge_value(cj, ci) + 0.2 - ho[cj, ci]) * w
    return g


def _f(v, nd=1):
    return f"{float(v):.{nd}f}".rstrip("0").rstrip(".") if nd > 0 else str(int(round(v)))


def _pts2(poly, nd=1):
    return "[" + ", ".join(f"[{_f(x, nd)}, {_f(y, nd)}]" for x, y in poly) + "]"


def _rows(arr, fmt):
    lines = []
    row = []
    for a in arr:
        row.append("[" + ", ".join(_f(v, n) for v, n in zip(a, fmt)) + "]")
        if len(row) == 6:
            lines.append(", ".join(row))
            row = []
    if row:
        lines.append(", ".join(row))
    return "[\n    " + ",\n    ".join(lines) + "\n]" if lines else "[]"


def _chunks(arr, cols, cell=200.0):
    """Split scatter rows into spatial chunks (one Model each)."""
    if len(arr) == 0:
        return []
    key = (np.floor((arr[:, 0] + HALF) / cell) * 100 + np.floor((arr[:, 1] + HALF) / cell)).astype(int)
    return [arr[key == k] for k in np.unique(key)]


def road_runs(rd, step=12.0):
    """Paved runs of a road (fords and gaps cut out), resampled for TERR road features."""
    poly, keep = rd["poly"], rd["keep"]
    runs, cur = [], []
    for k in range(len(poly)):
        if keep[k]:
            cur.append(poly[k])
        elif cur:
            runs.append(np.array(cur))
            cur = []
    if cur:
        runs.append(np.array(cur))
    out = []
    for run in runs:
        if len(run) < 2 or arclen(run)[-1] < 4.0:
            continue
        rs = resample(run, step)
        for a in range(0, len(rs) - 1, 31):
            out.append(rs[a:a + 32])
    return out


def seg_dist(p, a, b):
    d = b - a
    t = max(0.0, min(1.0, float(np.dot(p - a, d) / max(1e-6, np.dot(d, d)))))
    return float(np.linalg.norm(p - (a + d * t)))


def drill_point():
    """The drill rig stands out on the lake ice, 20 m in from the shore towards the lake's centre."""
    m = np.array(SITES["lake_camp"][0], float)
    c = np.array(LAKE["c"], float)
    d = (c - m) / np.linalg.norm(c - m)
    q = m
    for t in np.arange(0, 300, 2.0):
        q = m + d * t
        if lake_q(q[0], q[1]) < 0.80:
            break
    return q, math.degrees(math.atan2(d[1], d[0]))


def site_props(h, roads):
    """Site furniture in world space, checked against the roads."""
    prow, crow = [], []
    polys = [(rd["poly"], rd["width"]) for rd in roads]

    def place(sid, lx, ly, yaw):
        m, pc, size, rot = SITES[sid]
        c = pc if pc is not None else m
        cr, sr = math.cos(math.radians(rot)), math.sin(math.radians(rot))
        x = c[0] + lx * cr - ly * sr
        y = c[1] + lx * sr + ly * cr
        return x, y, (yaw + rot) % 360

    for sid, items in SITE_PROPS.items():
        for (kind, lx, ly, yaw, seed) in items:
            x, y, a = place(sid, lx, ly, yaw)
            clear = min(float(poly_dist(np.array([x]), np.array([y]), poly)[0][0]) - w * 0.5 for poly, w in polys)
            if clear < PROP_RADIUS[kind] and kind not in ("glacier_lit", "tower_lit", "fuel_tanker"):
                print(f"  warning: {sid}/{kind} sits {clear:.1f} m from a road (needs {PROP_RADIUS[kind]})")
            z = float(bilinear(h, x, y))
            if kind == "drill":
                z = LAKE["level"]
            prow.append(f'    ["{kind}", {_f(x)}, {_f(y)}, {_f(z, 2)}, {_f(a)}, {seed}, "{sid}"]')
    q, yaw = drill_point()
    prow.append(f'    ["drill", {_f(q[0])}, {_f(q[1])}, {_f(LAKE["level"], 2)}, {_f(yaw)}, 19, "lake_camp"]')
    for sid, items in SITE_CARGO.items():
        for (typ, idx, lx, ly, yaw) in items:
            x, y, a = place(sid, lx, ly, yaw)
            crow.append(f'    ["{typ}", "{sid}", {idx}, {_f(x)}, {_f(y)}, {_f(bilinear(h, x, y), 2)}, {_f(a)}]')
    return prow, crow


def write_layout(path, h, roads, paints, sc, rs):
    L = []
    w = L.append
    w("// Generated by tools/nextwandering/n017_map.py: the N-017 haul map layout. Do not edit by hand;")
    w("// edit the generator and run it again (python3 tools/nextwandering/n017_map.py).")
    w("")
    w(f'N017_HMAP = "{HMAP_ASSET}";')
    w(f'N017_OUTER_HMAP = "{HMAP_OUTER_ASSET}";')
    w(f"N017_SIZE = {_f(2 * HALF)};")
    w(f"N017_CELLS = {CELLS};")
    w(f"N017_OUTER_SIZE = {_f(2 * OUT_HALF)};")
    w(f"N017_OUTER_CELLS = {OCELLS};")
    w(f"N017_FAR_SIZE = {_f(2 * FAR_HALF)};")
    w(f"N017_FAR_CELLS = {int(2 * FAR_HALF / FAR_CELL)};")
    w("")
    w("// TERR features: paved road runs (fords and the broken bridge left out), pads, land cover")
    feats = []
    for rd in roads:
        # Approach bars on the main lines before the depot, garage and glacier forks.
        alerts = {"ind_line": [36], "west_line": [36, 84], "east_line": [120, 168],
                  "warehouse_spur": [12], "south_road": [24, -24], "lake_road": [24, -24]}
        for i, run in enumerate(road_runs(rd)):
            extra = f', {alerts[rd["name"]]}' if i == 0 and rd["name"] in alerts else ""
            feats.append(f'    ["road", {_pts2(run)}, {_f(rd["width"])}{extra}]')
    w("N017_ROAD_FEATURES = [\n" + ",\n".join(feats) + "\n];")
    pads = []
    for sid, (m, pc, size, rot) in SITES.items():
        if pc is not None:
            apron = 14 if sid == "relay3" else 12 if sid == "garage" else 10
            pads.append(f'    ["pad", [{_f(pc[0])}, {_f(pc[1])}], [{_f(size[0])}, {_f(size[1])}], {_f(rot)}, {apron}, "snow"]')
    for (pc, size, rot) in EXTRA_PADS:
        pads.append(f'    ["pad", [{_f(pc[0])}, {_f(pc[1])}], [{_f(size[0])}, {_f(size[1])}], {_f(rot)}, 14, "snow", "loose_snow"]')
    w("N017_PAD_FEATURES = [\n" + ",\n".join(pads) + "\n];")
    pf = [f'    ["paint", [[{-HALF:.0f}, {-HALF:.0f}], [{HALF:.0f}, {-HALF:.0f}], [{HALF:.0f}, {HALF:.0f}], [{-HALF:.0f}, {HALF:.0f}]], "grass"]']
    for biome, poly in paints:
        pf.append(f'    ["paint", {_pts2(poly, 0)}, "{biome}"]')
    w("N017_PAINT_FEATURES = [\n" + ",\n".join(pf) + "\n];")
    w("")
    w("// Sites: [id, x, y, ground z, rotation]")
    srows = []
    for sid, (m, pc, size, rot) in SITES.items():
        srows.append(f'    ["{sid}", {_f(m[0])}, {_f(m[1])}, {_f(bilinear(h, m[0], m[1]), 2)}, {_f(rot)}]')
    w("N017_SITES = [\n" + ",\n".join(srows) + "\n];")
    w("function n017_site(id) = [for (s = N017_SITES) if (s[0] == id) s][0];")
    w("")
    w("// Road centre lines with ground heights, every ~10 m: [[x, y, z], ...]")
    for rd in roads:
        poly = resample(rd["poly"], 10.0)
        z = bilinear(h, poly[:, 0], poly[:, 1])
        w(f'N017_ROAD_{rd["name"].upper()} = {_rows(np.c_[poly, z], (1, 1, 2))};')
    w("")
    # the broken bridge: the west line's gap
    wl = next(r for r in roads if r["name"] == "west_line")
    idx = np.nonzero(wl["bridge_gap"])[0]
    a, b = wl["poly"][idx[0] - 1], wl["poly"][idx[-1] + 1]
    za, zb = bilinear(h, a[0], a[1]), bilinear(h, b[0], b[1])
    w("// Broken bridge over the ravine: south and north ends of the west line's gap, [x, y, road z]")
    w(f"N017_BRIDGE = [[{_f(a[0])}, {_f(a[1])}, {_f(za, 2)}], [{_f(b[0])}, {_f(b[1])}, {_f(zb, 2)}]];")
    w("")
    w("// Site furniture: [kind, x, y, z, yaw, seed, site]; cargo waiting at the sites: [type, home, idx, x, y, z, yaw]")
    prow, crow = site_props(h, roads)
    w("N017_PROPS = [\n" + ",\n".join(prow) + "\n];")
    w("N017_CARGO = [\n" + ",\n".join(crow) + "\n];")
    w("")
    w("// East power line towers [x, y, z]; N017_PYLON_E2 is the tower the east_power contract rebuilds")
    w(f"N017_PYLONS = {_rows(rs['pylons'], (1, 1, 2))};")
    w(f"N017_PYLON_E2 = {rs['e2']};")
    w("// Light masts on the main lines' bends: [x, y, z]")
    w(f"N017_LIGHTS = {_rows(rs['lights'], (1, 1, 2))};")
    w("")
    w("// Scatter, ground heights baked in. Chunked: one Model per chunk.")
    w("// forest: [x, y, z, yaw, variant, lean x, lean y]")
    w("N017_FOREST = [\n" + ",\n".join(_rows(c, (1, 1, 2, 0, 0, 0, 0)) for c in _chunks(sc["forest"], 7)) + "\n];")
    w("N017_GROVES = [\n" + ",\n".join(_rows(c, (1, 1, 2, 0, 0, 0, 0)) for c in _chunks(sc["groves"], 7)) + "\n];")
    w("// brush: [x, y, z, yaw, seed]")
    w("N017_BRUSH = [\n" + ",\n".join(_rows(c, (1, 1, 2, 0, 0)) for c in _chunks(sc["brush"], 5, 400.0)) + "\n];")
    w("// crags: [x, y, z, size, seed]")
    w("N017_CRAGS = [\n" + ",\n".join(_rows(c, (1, 1, 2, 2, 0)) for c in _chunks(sc["crags"], 5, 400.0)) + "\n];")
    w("// boulders (winch anchors): [x, y, z, yaw, seed]")
    w(f"N017_BOULDERS = {_rows(sc['boulders'], (1, 1, 2, 0, 0))};")
    w("// wind drifts: [x, y, z, yaw, seed]")
    w(f"N017_DRIFTS = {_rows(sc['drifts'], (1, 1, 2, 0, 0))};")
    w("// lake pressure-ridge plates: [x, y, z, yaw, size, tilt, seed]; glacier seracs: [x, y, z, yaw, size, seed]")
    w(f"N017_ICE = {_rows(sc['ice'], (1, 1, 2, 0, 2, 0, 0))};")
    w(f"N017_SERACS = {_rows(sc['seracs'], (1, 1, 2, 0, 2, 0))};")
    path.write_text("\n".join(L) + "\n")
    print(f"layout -> {path.relative_to(ROOT)}  ({path.stat().st_size // 1024} KB)")


# Grade local alternatives after scattering so a new turn doesn't reroll distant scenery.
ICE_CROSSING = [(320, -270), (350, -249), (386, -216), (414, -185)]
BYPASSES = [
    dict(name="ice_cut", width=9.0, grade=0.075, pts=ICE_CROSSING),
    dict(name="east_freight", width=8.6, grade=0.095,
         pts=[(268, -266), (320, -270), (378, -262), (417, -240), (422, -210),
              (414, -185), (398, -166)]),
    dict(name="ridge_cut", width=9.2, grade=0.29,
         pts=[(-500, 161), (-530, 155), (-564, 158), (-598, 184)]),
]


def bypasses(X, Y, h, roads, sc):
    for spec in BYPASSES:
        poly = catmull_rom(spec["pts"], 3.0)
        prof, keep, ford = grade_road(h, poly, spec, {})
        h = apply_road(h, X, Y, poly, prof, keep, spec["width"])
        if spec["name"] != "ice_cut":  # painted bare ice, never classified as pavement
            roads.append(dict(spec, poly=poly, prof=prof, keep=keep, ford=ford))
        for key in ("forest", "brush", "crags", "boulders", "drifts"):
            rows = sc[key]
            dist, _ = poly_dist(rows[:, 0], rows[:, 1], poly)
            sc[key] = rows[dist > (12.0 if key == "crags" else 9.0)]
    return h


def roadside_groves(h, roads, feat, sc):
    """Stagger small spruce stands along both verges, keeping gaps between stands."""
    sc["groves"] = np.empty((0, 7))
    r = _rng(137)
    groups = []
    for rd in roads:
        path = resample(rd["poly"], 65.0)
        for side in (-1, 1):
            edges = offset_poly(path, side * rd["width"] * 0.5)
            for i in range(1, len(path) - 1):
                if r.random() < 0.38:
                    continue
                normal = (edges[i] - path[i]) / (rd["width"] * 0.5)
                tangent = np.array([-normal[1], normal[0]])
                along = r.uniform(-20, 20) + r.normal(0, 10, (20, 1))
                depth = r.uniform(13, 23) + r.normal(0, 5, (20, 1))
                groups.append(edges[i] + along * tangent + depth * normal)
    if not groups:
        return
    x, y = np.vstack(groups).T
    clearance = road_distance(x, y, roads)
    ice, _ = poly_dist(x, y, catmull_rom(ICE_CROSSING, 3.0))
    ok = ((clearance > 8) & (clearance < 32) & (ice > 14) & (pad_distance(x, y) > 14)
          & (np.maximum(abs(x), abs(y)) < 790) & (city_dist(x, y) > CITY_KEEP_R + 30)
          & (bilinear(feat["core"], x, y) < 0.02) & (bilinear(feat["lake_q"], x, y) > 1.06)
          & (bilinear(feat["glacier_u"], x, y) > 1.25) & (bilinear(_slope_deg(h), x, y) < 20)
          & (bilinear(h, x, y) < 75))
    for name, (_, bank, _, _, _) in RIVERS.items():
        dist, _ = poly_dist(x, y, feat[name])
        ok &= dist > bank + 4

    occupied = np.vstack([sc[k][:, :2] for k in ("forest", "boulders", "crags")])
    stands = []
    for group, valid in zip(groups, ok.reshape(-1, 20)):
        trees = []
        for point in group[valid]:
            if np.min(np.sum((occupied - point) ** 2, axis=1)) < 5 ** 2:
                continue
            if any(np.linalg.norm(point - other) < 5 for other in trees):
                continue
            trees.append(point)
            if len(trees) == 8:
                break
        if len(trees) >= 4:
            occupied = np.vstack((occupied, trees))
            stands.extend(trees)
    if stands:
        x, y = np.array(stands).T
        n = len(x)
        rows = np.c_[x, y, bilinear(h, x, y) - 0.4, r.uniform(0, 360, n),
                     r.choice([0, 0, 1, 1, 2, 3], n), r.uniform(-4, 4, (n, 2))]
        sc["groves"] = rows
        print(f"  roadside groves: {n} trees")


def washouts(X, Y, h, roads, sc, paints):
    # Centre, half length, scour depth. Keep one shoulder shallower for loaded rigs.
    sections = [
        ("west_line", (-275, -216), 16, 0.65),
        ("south_road", (-181, -496), 19, 1.05),
        ("east_line", (395, -45), 17, 0.85),
        ("glacier_track", (353, -382), 18, 0.95),
        ("ridge_trail", (-383, 139), 17, 0.90),
        ("ne_climb", (543, 310), 16, 1.15),
    ]
    by_name = {rd["name"]: rd for rd in roads}
    for i, (name, near, length, depth) in enumerate(sections):
        rd = by_name[name]
        path = rd["poly"]
        k = np.argmin(np.linalg.norm(path - near, axis=1))
        c = path[k]
        t = path[k + 2] - path[k - 2]
        t /= np.linalg.norm(t)
        n = np.array([-t[1], t[0]]) * (-1 if i % 2 else 1)
        rd["keep"] &= np.linalg.norm(path - c, axis=1) > length
        angle = math.degrees(math.atan2(t[1], t[0]))
        paints.append(("grass_dark", blob_polygon(c, length + 6, 16, angle, 20, 0.09, 70 + i)))
        # Sand within 12 m of deep snow is classified as mud by SampleTerrain.
        paints.append(("sand", blob_polygon(c - t * 4, length * 0.57, 6, angle, 16, 0.10, 80 + i)))
        mask = (abs(X - c[0]) < 24) & (abs(Y - c[1]) < 24)
        delta = np.c_[X[mask] - c[0], Y[mask] - c[1]]
        u, v = delta @ t, delta @ n
        h[mask] -= depth * (1 - smoothstep(2, length - 2, abs(u))) * (
            1 - smoothstep(3, 9, abs(v))) * (0.55 + 0.45 * smoothstep(-3, 3, v))
        for j, (along, side) in enumerate([(-10, 11), (8, -12), (-6, 10), (5, -10), (10, 11), (1, 12)]):
            p = c + along * t + side * n
            if road_distance(*p[:, None], roads)[0] < 5 or pad_distance(*p[:, None])[0] < 4:
                continue
            key = "boulders" if j < 2 else "brush"
            sc[key] = np.vstack((sc[key], [*p, bilinear(h, *p) - 0.2, 53 * j, 10 + 6 * i + j]))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--preview-only", action="store_true")
    ap.add_argument("--scale", type=float, default=0.75)
    args = ap.parse_args()
    outer = build_outer()
    X, Y, h, roads, feat = build(outer)
    h = stitch_border(h)
    sc = scatter(X, Y, h, roads, feat)
    h = bypasses(X, Y, h, roads, sc)
    roadside_groves(h, roads, feat, sc)
    paints = surface_paints(feat)
    washouts(X, Y, h, roads, sc, paints)
    road_report(roads, h)
    paints.append(("dry_grass", band_polygon(catmull_rom(ICE_CROSSING, 3.0), 7.5, 5.0, 0.2, 81)))
    preview(h, roads, paints, OUT_PREVIEW, args.scale)
    if args.preview_only:
        return
    rs = roadside(roads, h)
    write_hmap(OUT_HMAP, h, HALF, CELL, 0.01)
    og, far = build_ranges(outer, h)
    write_hmap(OUT_HMAP.with_name("n017_far.hmap"), far, FAR_HALF, FAR_CELL, 0.05)
    write_hmap(OUT_HMAP_OUTER, og, OUT_HALF, OCELL, 0.05)
    preview_outer(og, OUT_PREVIEW_OUTER)
    write_layout(OUT_SCAD, h, roads, paints, sc, rs)


if __name__ == "__main__":
    main()
