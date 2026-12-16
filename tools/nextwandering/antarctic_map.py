#!/usr/bin/env python3
"""Generate the terrain of NextWandering's second long take (the antarctic shaft).

The take flies north from the memorial plaza: over a close rocky hillside right behind the convoy,
across a snowy construction valley and a sharp front ridge, straight up the steep rocky south face
of the main peak (radome 03 on its summit, jagged peak to its right), down its short north slope to
the digger work plateau right outside the polar shaft, then straight up above the shaft until it
shrinks to a dot in glaciated alpine ranges.

Layout (SCAD metres, x east, y north, z up):
  plaza            flat at z = 0 around (0, 20), radius ~110 m
  radome 02 bench  rocky snow bench at (-52, 98, z ~ 10)
  close rock hill  steep dark rock slope rising right behind convoy at y = 135..540 (z ~ 240 m)
  work valley      snow valley with construction site at y = 580..1350 (z ~ 140..210 m)
  front ridge      sharp east-west snow/rock crest at y ~ 1700 (z ~ 560 m)
  main peak        summit (24, 3160) at 1280 m, steep rocky south face, jagged east horn (420, 3040)
  shaft            centre (0, 6000), radius 2000 m (south rim at y = 4000); work plateau at z = 650 m
  alpine ranges    organic glaciated peaks surrounding the shaft on every side (no rectangular seam)

Three nested terrains, stitched like the N-017 map (tools/nextwandering/n017_map.py):
  fine   15 tiles of 2 km at 7.8125 m (centre column) / 15.625 m (side columns) over x -3..3 km, y -1..9 km
  mid    one 32 km terrain at 125 m centred on the shaft, smoothly sunk under the fine tiles
  outer  one 96 km terrain at 375 m centred on the shaft, smoothly sunk under the mid terrain
Inside the shaft the fine terrain drops to the shaft floor; the shaft's wall city covers the cliff.

The work plateau south of the shaft is also the take's haul map (the S-1 south works, see
docs/projects/nextwandering/nextwandering-antarctic-haul-design.md): HAUL_SITES get flattened work pads
painted as compacted road, HAUL_ROADS are service roads (spoil cleared, painted road), DRIFTS and
ICE_SHEETS paint deep snow and bare ice. Painted road / pad biome drives as packed road in the game.

Writes:
  assets/scad/source/wandering/antarctic/*.hmap      heightfields (GKHM v1)
  assets/scad/source/wandering/antarctic_layout.scad generated include: tile list and TERR specs
  out/nextwandering/antarctic_preview.png             shaded relief of the fine region
"""

from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from polar_terrain import alpine, fbm, ridged, sink_under, smax, smoothstep, stitch_ring  # noqa: E402
import s1_network as s1  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
HMAP_DIR_ASSET = "assets/scad/source/wandering/antarctic"
HMAP_DIR = ROOT / HMAP_DIR_ASSET
OUT_SCAD = ROOT / "assets/scad/source/wandering/antarctic_layout.scad"
OUT_PREVIEW = ROOT / "out/nextwandering/antarctic_preview.png"
OUT_S1_PREVIEW = ROOT / "out/nextwandering/s1_preview.png"
OUT_ROADS = ROOT / "assets/configs/nextwandering/roads_antarctic.json"

# Landmarks (SCAD metres)
SHAFT = (0.0, 6000.0)
SHAFT_R = 2000.0
SHAFT_CUT_R = SHAFT_R + 36.0      # terrain inside drops to the floor; the wall city covers the cliff
SHAFT_FLOOR = -2800.0
PLATEAU_Z = 650.0
SUMMIT = (24.0, 3160.0, 940.0)
PLAZA = (0.0, 20.0)
RADOME02 = (-52.0, 98.0, 11.0)
PALETTE_SPAN = 1400.0             # one colour band for every terrain, so the seams never change colour

# ---------------------------------------------------------------------------------------------
# Haul map of the S-1 south works (the work plateau between the summit and the shaft)
# ---------------------------------------------------------------------------------------------
# id, x, y, pad radius, ring radius, truck heading (deg ccw from east; the garage's recovery heading)
HAUL_SITES = [
    ("garage",     -1075.0, 3850.0, 46.0, 20.0,  20.0),
    ("depot",      -1196.0, 4086.0, 44.0, 20.0,  58.0),
    ("rim_lift",    -799.0, 4022.0, 30.0, 16.0,  -8.0),
    ("thaw",        -550.0, 3660.0, 34.0, 16.0,  18.0),
    ("loader",       918.0, 3938.0, 36.0, 16.0,  -5.0),
    ("dump",        1631.0, 3912.0, 40.0, 18.0,   2.0),
    ("substation",  1130.0, 4191.0, 30.0, 16.0,  45.0),
    ("survey",      1499.0, 4501.0, 26.0, 14.0,  42.0),
    ("stranded",    1250.0, 3700.0, 16.0, 16.0, 110.0),
]
# Sites whose pad stays snow (the stranded truck sits in a drift, not on a work pad).
HAUL_PAD_UNPAVED = {"stranded"}
PAD_APRON = 34.0
# Service roads: polyline, half width. The concentric haul arteries already link the two wings.
DUMP_ROAD = ([(918.0, 3938.0), (1120.0, 3905.0), (1330.0, 3880.0), (1500.0, 3890.0),
              (1631.0, 3912.0)], 8.0)
HAUL_ROADS = [
    ([(-1075.0, 3850.0), (-1128.0, 3962.0), (-1196.0, 4086.0)], 8.0),                       # garage -> depot
    ([(-1196.0, 4086.0), (-1010.0, 4072.0), (-799.0, 4022.0)], 8.0),                        # depot -> rim lift
    ([(-1075.0, 3850.0), (-1010.0, 3800.0), (-880.0, 3752.0), (-720.0, 3700.0),
      (-550.0, 3660.0)], 8.0),                                                              # garage -> thaw station
    DUMP_ROAD,
    ([(918.0, 3938.0), (1010.0, 4060.0), (1130.0, 4191.0)], 8.0),                           # loader -> substation
    ([(1130.0, 4191.0), (1310.0, 4345.0), (1499.0, 4501.0)], 7.0),                          # rim road -> survey post
]
# Route guidance names of the plateau roads, in mine_roads() + HAUL_ROADS order.
PLATEAU_ROAD_LABELS = ["井沿内环", "中环运输道", "外环运输道", "西翼联络道", "西翼支线", "中路支线", "东翼支线",
                       "调度站坡道", "井沿路", "解冻站路", "排土场坡道", "装车站路", "测量站路"]
# Deep wind-packed drifts (grass_dark = deep snow): centre, radii, rotation (deg).
DRIFTS = [
    (1250.0, 3700.0, 120.0, 70.0, 20.0),   # the drift that swallowed the stranded CN171
    (-830.0, 3880.0, 90.0, 40.0, -30.0),   # the short cut between the garage and the rim lift
    (1180.0, 4040.0, 70.0, 34.0, 40.0),    # between the loader and the substation, off the road
]
# Bare ice sheets (dry_grass = black ice).
ICE_SHEETS = [
    (1420.0, 3820.0, 70.0, 26.0, 8.0),     # on the climb to the east dump, below the road
    (-690.0, 3600.0, 60.0, 22.0, -15.0),   # wind-scoured hollow south of the thaw road
]


def _seg_dist(X, Y, a, b):
    ax, ay = a
    bx, by = b
    dx, dy = bx - ax, by - ay
    L2 = dx * dx + dy * dy
    t = np.clip(((X - ax) * dx + (Y - ay) * dy) / max(L2, 1e-9), 0.0, 1.0)
    return np.hypot(X - (ax + t * dx), Y - (ay + t * dy))


def _road_clear(X, Y):
    """1 on the centre line of a service road, fading to 0 a road width outside it."""
    clear = np.zeros_like(X, dtype=np.float64)
    for pts, hw in HAUL_ROADS:
        d = np.full_like(X, 1e9, dtype=np.float64)
        for a, b in zip(pts[:-1], pts[1:]):
            d = np.minimum(d, _seg_dist(X, Y, a, b))
        clear = np.maximum(clear, np.exp(-(d / (hw * 1.6)) ** 2))
    return clear


_PAD_Z = {}


def _pad_targets():
    """Work-pad heights: the mean of the unflattened ground over each pad."""
    if not _PAD_Z:
        for sid, x, y, pr, _, _ in HAUL_SITES:
            ang = np.linspace(0.0, 2.0 * np.pi, 24, endpoint=False)
            rr = np.array([0.0, 0.5, 1.0])
            R, A = np.meshgrid(rr * pr, ang)
            hs = base_height(x + R * np.cos(A), y + R * np.sin(A))
            _PAD_Z[sid] = float(np.round(hs.mean(), 1))
    return _PAD_Z


def _apply_pads(X, Y, h):
    targets = _pad_targets()
    # The east spoil climb crosses a mountain flank. Grade along the road, keeping
    # a full side-tile cell of flat shoulder so both axles see the same crossfall.
    if X.max() > 1000 and X.min() < 1631:
        road, half_width = DUMP_ROAD
        xs, ys = zip(*road)
        lateral = np.abs(Y - np.interp(X, xs, ys))
        bed = half_width + FCELL
        blend = smoothstep(1000, 1060, X) * (1 - smoothstep(1570, 1631, X))
        blend *= 1 - smoothstep(bed, bed + 36, lateral)
        grade = np.interp(X, [1040, 1590], [targets["loader"], targets["dump"]])
        h = h + blend * (grade - h)
    for sid, x, y, pr, _, _ in HAUL_SITES:
        d = np.hypot(X - x, Y - y)
        if d.min() > pr + PAD_APRON:
            continue
        w = 1.0 - smoothstep(pr, pr + PAD_APRON, d)
        h = h * (1.0 - w) + targets[sid] * w
    return h


# Fine tiles: 3 x 5 = 15 tiles covering x -3..3 km, y -1..9 km. The S-1 expedition map plays over
# the three southern rows (y -1..5 km), so those are all at 7.8 m; north of it only the centre
# column is (the long take's climb), the side tiles of the alpine ring use every second sample.
TILE = 2000.0
TILE_CELLS = 256
SIDE_STRIDE = 2
FULL_ROWS = 3
FCELL = TILE / TILE_CELLS
FX0, FX1 = -3000.0, 3000.0
FY0, FY1 = -1000.0, 9000.0
TILES_X = int(round((FX1 - FX0) / TILE))
TILES_Y = int(round((FY1 - FY0) / TILE))


def tile_stride(ti, tj):
    return 1 if ti == TILES_X // 2 or tj < FULL_ROWS else SIDE_STRIDE

# Mid and outer terrains centred near the shaft so the 52-57 s vertical climb looks straight down at rings
CX, CY = 0.0, 5750.0
MID_SIZE, MID_CELLS = 24000.0, 256
OUT_SIZE, OUT_CELLS = 96000.0, 256
HSCALE = 0.1                      # hmap quantisation (m): int16 covers +-3276 m


# ---------------------------------------------------------------------------------------------
# Height function
# ---------------------------------------------------------------------------------------------
def corridor(X, Y, octaves=5):
    """Memorial plaza -> close dark rocky hill -> work valley -> sharp front ridge -> steep main peak."""
    # Base floor: plaza flat at 0, gentle rise through the snow valley toward the front ridge.
    h = 4.0 + 165.0 * smoothstep(260.0, 1180.0, Y) + 22.0 * fbm(3, X / 500.0, Y / 500.0, 4)

    # Rock outcrops scattered across the valley floor (reference 10-14 s).
    outcrop = np.clip(ridged(5, X / 200.0, Y / 200.0, octaves) - 0.48, 0.0, None)
    h += 95.0 * outcrop * smoothstep(140.0, 400.0, Y)

    # Close dark rocky mountain wall right behind the parked trucks (reference 0-11 s).
    # Starts rising steeply immediately past y = 125 so it fills the entire upper frame with zero sky!
    hill_d = np.hypot((X - 55.0) / 480.0, (Y - 370.0) / 260.0)
    hill = 255.0 * np.clip(1.0 - hill_d, 0.0, None) ** 1.22
    # Secondary western shoulder behind radome 02 so the left backdrop is also closed rock/snow.
    west_d = np.hypot((X + 260.0) / 380.0, (Y - 340.0) / 240.0)
    west_hill = 225.0 * np.clip(1.0 - west_d, 0.0, None) ** 1.25
    crags = 0.72 + 0.58 * ridged(9, X / 115.0, Y / 115.0, octaves)
    h = smax(h, np.maximum(hill, west_hill) * crags, 24.0)

    # Sharp front snow/rock ridge across the corridor (reference 15-17 s).
    d_front = Y - (1700.0 + 130.0 * np.sin(X / 680.0) + 55.0 * np.sin(X / 230.0 + 1.1))
    crest = np.clip(1.0 - np.abs(d_front) / 410.0, 0.0, None) ** 1.65
    ridge = 475.0 * crest * (0.76 + 0.48 * ridged(13, X / 310.0, Y / 310.0, octaves))
    h = smax(h, ridge, 35.0)

    # Main peak: steep rocky south wall, sharp crest, multi-ridged east spire, short north drop onto work plateau.
    sx, sy, sz = SUMMIT
    crest_z = sz - 0.10 * np.abs(X - sx) + 120.0 * (ridged(17, X / 720.0, 0.3, 4) - 0.48)
    crest_y = sy + 60.0 * np.sin((X - sx) / 520.0)
    # Steep south face (~42 deg average) so climbing 17-22 s stays tight against craggy rock with no sky.
    south = crest_z - 0.90 * np.clip(crest_y - Y, 0.0, None)
    # Steep north drop so the work plateau at 650 m is flat by y ~ 3420 (keeping digger 1's 325 m body above snow!).
    north_d = np.clip(Y - crest_y, 0.0, None)
    forget = smoothstep(0.0, 220.0, north_d)
    north_top = crest_z * (1.0 - forget) + (sz - 0.08 * np.abs(X - sx)) * forget
    north = north_top - 1.35 * north_d + 16.0 * fbm(19, X / 480.0, Y / 480.0, 4) * forget
    massif = np.where(Y < crest_y, south, north)

    # Multi-ridged jagged dark-rock spire cluster on the east flank (reference 19-20.5 s upper-right peak).
    # Broad shouldered alpine peak with sharp ridges so it blends naturally with the main face.
    h1_d = np.hypot((X - 420.0) / 560.0, (Y - 2960.0) / 480.0)
    h2_d = np.hypot((X - 680.0) / 520.0, (Y - 3150.0) / 460.0)
    arete = np.maximum(np.clip(1.0 - h1_d, 0.0, None) ** 1.35, 0.88 * np.clip(1.0 - h2_d, 0.0, None) ** 1.30)
    horn = 1090.0 * arete * (0.76 + 0.40 * ridged(27, X / 250.0, Y / 220.0, 5))
    massif = smax(massif, horn, 75.0)

    # Heavy rocky ribs & gullies on the south face so rock/snow contrast reads richly at 17-24 s.
    face = smoothstep(2000.0, 2400.0, Y) * (1.0 - smoothstep(3080.0, 3200.0, Y))
    massif += 125.0 * (ridged(7, X / 230.0, Y / 210.0, octaves) - 0.48) * face
    h = smax(h, massif, 55.0)

    # Summit pad for radome 03 (small enough to look perched on a rocky peak).
    rp = np.hypot(X - sx, Y - sy)
    pad = 1.0 - smoothstep(24.0, 68.0, rp)
    h = h * (1.0 - pad) + sz * pad

    # Bench for radome 02 on the northwest side of the plaza (reference 0-10 s left edge).
    r02 = np.hypot(X - RADOME02[0], Y - RADOME02[1])
    bench = 1.0 - smoothstep(18.0, 46.0, r02)

    # Memorial plaza & convoy apron: flat at z = 0 around PLAZA, extending gently to y ~ 115.
    rz = np.hypot((X - PLAZA[0]) / 135.0, (Y - 38.0) / 96.0)
    plaza_flat = 1.0 - smoothstep(0.75, 1.32, rz)
    h = h * (1.0 - plaza_flat)

    # Blend the radome 02 bench back in on top of the plaza fringe.
    h = h * (1.0 - bench) + RADOME02[2] * bench
    return h


def height(X, Y, octaves=6):
    X = np.asarray(X, dtype=np.float64)
    Y = np.asarray(Y, dtype=np.float64)
    h = base_height(X, Y, octaves)
    rs = np.hypot(X - SHAFT[0], Y - SHAFT[1])
    return np.where(rs < SHAFT_CUT_R, SHAFT_FLOOR, _apply_pads(X, Y, h))


def base_height(X, Y, octaves=6):
    rs = np.hypot(X - SHAFT[0], Y - SHAFT[1])
    far = alpine(X, Y, octaves)

    # Work plateau around the shaft: narrower on the south (where diggers work, y ~ 3400..4000) and
    # transitioning organically into steep glaciated mountains right beyond r ~ 2350..3600 m so the
    # 52-55 s overhead climb shows alpine peaks ringing the shaft closely (not a blank flat plain!).
    ang = np.arctan2(Y - SHAFT[1], X - SHAFT[0])
    # South sector (-130 deg .. -50 deg) keeps a work apron for the diggers; other sides rise into
    # crisp glaciated ridges closely ringing the shaft (matching reference 52-55 s).
    south_apron = np.exp(-((ang + np.pi * 0.5) / 0.56) ** 2)
    r_inner = 2110.0 + 520.0 * south_apron
    r_outer = 2850.0 + 920.0 * south_apron
    warp = 240.0 * fbm(37, X / 1900.0, Y / 1900.0, 3)
    plateau = PLATEAU_Z + 10.0 * fbm(31, X / 260.0, Y / 260.0, 3)

    # Excavated mining benches & spoil-bank ridges between haul roads on the south mining site:
    # Three smooth curved haul-road corridors (r ~ 2175, 2340, 2520) separated by craggy rocky spoil mounds
    # so the terrain itself breaks up any flat white snow sheet into an industrial open-pit quarry.
    in_mine_arc = smoothstep(2050.0, 2120.0, rs) * (1.0 - smoothstep(2620.0, 2760.0, rs)) * \
                  np.exp(-((ang + np.pi * 0.5) / 0.62) ** 2)
    road_clear = np.maximum.reduce([
        np.exp(-((rs - 2175.0) / 34.0) ** 2),
        np.exp(-((rs - 2340.0) / 36.0) ** 2),
        np.exp(-((rs - 2520.0) / 38.0) ** 2),
        _road_clear(X, Y),
    ])
    spoil_noise = np.clip(ridged(43, X / 170.0 + 1.3, Y / 170.0 - 0.8, 4) - 0.44, 0.0, None)
    plateau += in_mine_arc * (1.0 - 0.92 * road_clear) * (42.0 * spoil_noise + 9.0 * fbm(47, X / 95.0, Y / 95.0, 3))
    # Flatten roadbeds smoothly to PLATEAU_Z along the 3 concentric haul arteries.
    plateau = plateau * (1.0 - 0.75 * in_mine_arc * road_clear) + PLATEAU_Z * (0.75 * in_mine_arc * road_clear)

    near = plateau + (np.maximum(far, plateau) - plateau) * smoothstep(r_inner, r_outer, rs + warp)

    # Organic capsule distance field along the plaza-to-summit axis (x = 0, y in [-250, 3220]):
    # Strictly wc = 1.0 everywhere inside 900 m of the corridor spine so the plaza sits at z = 0.0
    # and the summit sits at z = 940.0 with zero alpine bleed-in, then blends organically into ranges.
    cwarp = 320.0 * fbm(41, X / 1700.0, Y / 1700.0, 3)
    y_clamped = np.clip(Y, -260.0, 3220.0)
    d_spine = np.hypot(X, Y - y_clamped)
    # Apply organic warp only outside the inner 650 m safe zone so the plaza and summit never move.
    warp_amt = smoothstep(550.0, 1200.0, d_spine)
    wc = 1.0 - smoothstep(920.0, 2350.0, d_spine + cwarp * warp_amt)
    wc *= 1.0 - smoothstep(3320.0, 3540.0, Y)
    h = near * (1.0 - wc) + corridor(X, Y, min(octaves, 5)) * wc

    # Raise a gentle lip at the rim of the shaft so the concrete rim sector sits flush.
    rim_blend = smoothstep(SHAFT_R + 180.0, SHAFT_R + 30.0, rs)
    h = h * (1.0 - rim_blend) + PLATEAU_Z * rim_blend

    # The S-1 expedition map's valleys: the west glacier and the front ridge's col.
    h = s1.carve_landforms(X, Y, h)

    # The shaft abyss is cut by height() after the work pads.
    return h


# ---------------------------------------------------------------------------------------------
# Grids, nesting and stitching
# ---------------------------------------------------------------------------------------------
def grid(x0, y0, cell, cols, rows, octaves):
    xs = x0 + np.arange(cols) * cell
    ys = y0 + np.arange(rows) * cell
    X, Y = np.meshgrid(xs, ys)
    return X, Y, height(X, Y, octaves)


def stitch_strides(fine):
    """A tile sampled every second cell meets a full-resolution neighbour along straight segments
    between its samples: put the neighbour's in-between vertices on them (no T-junction cracks)."""
    T = TILE_CELLS
    for tj in range(TILES_Y):
        for ti in range(TILES_X):
            if tile_stride(ti, tj) == 1:
                continue
            j0, i0 = tj * T, ti * T
            for col in (i0, i0 + T):
                fine[j0 + 1:j0 + T:2, col] = 0.5 * (fine[j0:j0 + T - 1:2, col] + fine[j0 + 2:j0 + T + 1:2, col])
            for row in (j0, j0 + T):
                fine[row, i0 + 1:i0 + T:2] = 0.5 * (fine[row, i0:i0 + T - 1:2] + fine[row, i0 + 2:i0 + T + 1:2])


def write_hmap(path, grid_h, x0, y0, cell):
    raw = np.clip(np.round(grid_h / HSCALE), -32767, 32767).astype("<i2")
    rows, cols = grid_h.shape
    path.parent.mkdir(parents=True, exist_ok=True)
    with open(path, "wb") as f:
        f.write(b"GKHM")
        f.write(struct.pack("<III", 1, cols, rows))
        f.write(struct.pack("<ffffff", x0, y0, cell, cell, HSCALE, 0.0))
        f.write(raw.tobytes())


def preview(h, path):
    """Hillshade with the polar palette's reading: snow, rock on steep slopes, the shaft dark."""
    from PIL import Image
    gy, gx = np.gradient(h, FCELL)
    light = np.array([-0.68, -0.45, 0.58])  # from west-south-west, matching the reference sun
    light /= np.linalg.norm(light)
    nz = 1.0 / np.sqrt(gx * gx + gy * gy + 1.0)
    shade = np.clip((-gx * light[0] - gy * light[1] + light[2]) * nz, 0.0, 1.0)
    slope = np.degrees(np.arctan(np.hypot(gx, gy)))
    snow = np.array([0.88, 0.91, 0.95])
    crust = np.array([0.78, 0.83, 0.90])
    rock = np.array([0.32, 0.34, 0.38])
    base = np.where((h > 0.6 * PALETTE_SPAN)[..., None], snow, crust)
    base = np.where((slope > 33.0)[..., None], rock, base)
    base = np.where((h < 0.0)[..., None], np.array([0.05, 0.06, 0.08]), base)
    img = base * (0.30 + 0.80 * shade[..., None])
    contour = (np.floor(h / 100.0) != np.floor(np.roll(h, 1, 0) / 100.0)) | \
              (np.floor(h / 100.0) != np.floor(np.roll(h, 1, 1) / 100.0))
    img[contour] *= 0.8
    img = (np.clip(img, 0, 1) * 255).astype(np.uint8)[::-1]
    path.parent.mkdir(parents=True, exist_ok=True)
    im = Image.fromarray(img)
    im = im.resize((im.width // 2, im.height // 2))
    im.save(path)
    print(f"preview -> {path.relative_to(ROOT)}")


def _arc_pts(cx, cy, r, a0_deg, a1_deg, steps):
    return [(cx + r * np.cos(np.radians(a)), cy + r * np.sin(np.radians(a)))
            for a in np.linspace(a0_deg, a1_deg, steps)]


def _ring_poly(cx, cy, r_in, r_out, a0_deg, a1_deg, steps):
    outer = _arc_pts(cx, cy, r_out, a0_deg, a1_deg, steps)
    inner = _arc_pts(cx, cy, r_in, a1_deg, a0_deg, steps)
    return outer + inner


def _strip_poly(pts, half_w):
    """Build a closed polygon ribbon of width 2*half_w around a polyline for fast zero-decal terrain paint."""
    arr = np.asarray(pts, dtype=np.float64)
    tangents = np.zeros_like(arr)
    tangents[0] = arr[1] - arr[0]
    tangents[-1] = arr[-1] - arr[-2]
    if len(arr) > 2:
        tangents[1:-1] = arr[2:] - arr[:-2]
    norms = np.hypot(tangents[:, 0], tangents[:, 1])
    norms = np.maximum(norms, 1e-6)
    nx = -tangents[:, 1] / norms
    ny = tangents[:, 0] / norms
    left = [(arr[i, 0] + nx[i] * half_w, arr[i, 1] + ny[i] * half_w) for i in range(len(arr))]
    right = [(arr[i, 0] - nx[i] * half_w, arr[i, 1] - ny[i] * half_w) for i in range(len(arr) - 1, -1, -1)]
    return left + right


def mine_roads():
    """The plateau's haul arteries and connectors: (polyline, half width)."""
    sx, sy = SHAFT
    return [
        (_arc_pts(sx, sy, 2175.0, -144.0, -36.0, 32), 24.0),  # Inner rim haul artery
        (_arc_pts(sx, sy, 2340.0, -140.0, -40.0, 30), 26.0),  # Mid quarry haul artery
        (_arc_pts(sx, sy, 2520.0, -132.0, -48.0, 26), 28.0),  # Outer quarry haul artery
        ([(-560.0, 3280.0), (-450.0, 3365.0), (-340.0, 3440.0), (-220.0, 3500.0), (-90.0, 3510.0)], 20.0),
        ([(-520.0, 3550.0), (-470.0, 3720.0), (-430.0, 3890.0)], 16.0),
        ([(  40.0, 3480.0), (  45.0, 3660.0), (  50.0, 3830.0)], 18.0),
        ([( 560.0, 3560.0), ( 515.0, 3730.0), ( 470.0, 3900.0)], 16.0),
    ]


def plateau_road_lines():
    return [pts for pts, _ in mine_roads()] + [pts for pts, _ in HAUL_ROADS]


def build_mine_features(cx, cy):
    """Build local-space gk_terrain paint features for the tile centred at (cx, cy).

    Turns the south/east/west apron around the polar shaft from bare white snow into an excavated
    dark-grey moraine/rock quarry crisscrossed by wide compacted haul roads (ref 27-36 s).
    Uses polygon paint ribbons rather than terrain 'road' decals so tile meshes stay lightweight
    and 3D multi-rut road strips carry the fine tyre-track relief cleanly.
    """
    sx, sy = SHAFT
    if cx + TILE / 2 < -1900 or cx - TILE / 2 > 1900 or cy + TILE / 2 < 3180 or cy - TILE / 2 > 5200:
        return []

    def to_local(pts):
        return [[round(x - cx, 1), round(y - cy, 1)] for x, y in pts]

    def intersects_tile(pts, margin=90.0):
        xs = [p[0] for p in pts]
        ys = [p[1] for p in pts]
        return not (max(xs) < cx - TILE / 2 - margin or min(xs) > cx + TILE / 2 + margin or
                    max(ys) < cy - TILE / 2 - margin or min(ys) > cy + TILE / 2 + margin)

    feats = []
    # 1. Broad excavated dark moraine-gravel quarry floor wrapping the south 120 deg of the shaft.
    quarry_poly = _ring_poly(sx, sy, SHAFT_R + 40.0, SHAFT_R + 720.0, -148.0, -32.0, 28)
    if intersects_tile(quarry_poly):
        feats.append(["paint", to_local(quarry_poly), "sand"])

    # 2. Darker churned-rock excavation bands & work pads between the haul roads (ref 28-35 s dark mottled ground).
    dark_bands = [
        _ring_poly(sx, sy, 2060.0, 2145.0, -138.0, -42.0, 22),
        _ring_poly(sx, sy, 2220.0, 2305.0, -134.0, -46.0, 22),
        _ring_poly(sx, sy, 2385.0, 2480.0, -130.0, -52.0, 20),
        _ring_poly(sx, sy, 2560.0, 2690.0, -122.0, -60.0, 16),
    ]
    for idx, poly in enumerate(dark_bands):
        if intersects_tile(poly):
            feats.append(["paint", to_local(poly), "rock" if idx % 2 == 0 else "rock_high"])

    # 3. Four concentric wide multi-lane haul roads + SW entry road + radial connectors painted onto the terrain.
    for pts, half_w in mine_roads():
        poly = _strip_poly(pts, half_w)
        if intersects_tile(poly):
            feats.append(["paint", to_local(poly), "road"])

    # 4. Haul map: drifts and ice first, then the service roads and the work pads over them.
    def ellipse(cx_, cy_, rx, ry, rot, n=24):
        c, s_ = np.cos(np.radians(rot)), np.sin(np.radians(rot))
        out = []
        for t in np.linspace(0.0, 2.0 * np.pi, n, endpoint=False):
            ex, ey = rx * np.cos(t), ry * np.sin(t)
            out.append((cx_ + ex * c - ey * s_, cy_ + ex * s_ + ey * c))
        return out

    for e in DRIFTS:
        poly = ellipse(*e)
        if intersects_tile(poly):
            feats.append(["paint", to_local(poly), "grass_dark"])
    for e in ICE_SHEETS:
        poly = ellipse(*e)
        if intersects_tile(poly):
            feats.append(["paint", to_local(poly), "dry_grass"])
    for pts, hw in HAUL_ROADS:
        poly = _strip_poly(pts, hw)
        if intersects_tile(poly):
            # Preserve the full drivable width while the narrower ribbon blends into snow.
            feats.append(["paint", to_local(poly), "road", "snow_bed"])
    for sid, x, y, pr, _, _ in HAUL_SITES:
        poly = ellipse(x, y, pr, pr, 0.0, 28)
        if intersects_tile(poly):
            feats.append(["paint", to_local(poly), "grass_dark" if sid in HAUL_PAD_UNPAVED else "road"])

    # Render-only centre ribbons: keep the same path on both sides of a tile boundary.
    # Stop short of the end pads so markings cannot run through a loading or parking bay.
    radii = {(x, y): pr for _, x, y, pr, _, _ in HAUL_SITES}
    for pts, hw in HAUL_ROADS:
        if not intersects_tile(pts):
            continue
        path = np.asarray(pts, dtype=float).copy()
        for end, neighbour in ((0, 1), (-1, -2)):
            direction = path[neighbour] - path[end]
            path[end] += direction / np.linalg.norm(direction) * (radii[pts[end]] + hw)
        feats.append(["road_overlay", to_local(path), hw * 1.5, [18, -18]])
    return feats


def _scad_val(v):
    if isinstance(v, str):
        return f'"{v}"'
    if isinstance(v, (int, float)):
        return f"{v:g}"
    return "[" + ", ".join(_scad_val(x) for x in v) + "]"


def write_layout(tiles, h, net):
    L = [
        "// Generated by tools/nextwandering/antarctic_map.py — do not edit by hand.",
        "// Terrain of the antarctic long take: fine 2 km tiles over the camera corridor, a 24 km mid ring",
        "// and a 96 km backdrop, each smoothly sunk under the one inside it.",
        f"WA_SHAFT = [{SHAFT[0]:g}, {SHAFT[1]:g}];",
        f"WA_SHAFT_R = {SHAFT_R:g};",
        f"WA_SHAFT_FLOOR = {SHAFT_FLOOR:g};",
        f"WA_PLATEAU_Z = {PLATEAU_Z:g};",
        f"WA_SUMMIT = [{SUMMIT[0]:g}, {SUMMIT[1]:g}, {SUMMIT[2]:g}];",
        f"WA_RADOME02 = [{RADOME02[0]:g}, {RADOME02[1]:g}, {RADOME02[2]:g}];",
        f"WA_TILE = {TILE:g};",
        f"WA_TILE_CELLS = {TILE_CELLS};",
        f"WA_FINE_MIN = [{FX0:g}, {FY0:g}];",
        f"WA_TILES_X = {TILES_X};",
        f"WA_TILES_Y = {TILES_Y};",
        f"WA_PALETTE_SPAN = {PALETTE_SPAN:g};",
        "// Haul map sites (S-1 south works): [id, x, y, pad z, ring r, heading deg ccw from east].",
        "WA_HAUL_SITES = [",
    ]
    pads = _pad_targets()
    for sid, x, y, pr, ring, hd in HAUL_SITES:
        L.append(f'    ["{sid}", {x:g}, {y:g}, {pads[sid]:g}, {ring:g}, {hd:g}],')
    L.append("];")
    L.append("// Service roads: [[x, y]...] polylines with their half width.")
    L.append("WA_HAUL_ROADS = [")
    for pts, hw in HAUL_ROADS:
        L.append(f"    [{_scad_val([list(p) for p in pts])}, {hw:g}],")
    L.append("];")
    roads, sites, paints = net
    L.append("// S-1 expedition sites outside the plateau: [id, x, y, ground z, ring r, heading deg ccw from east, pad r].")
    L.append("WA_S1_SITES = [")
    for sid, x, y, z, ring, hd, pr in sites:
        L.append(f'    ["{sid}", {x:g}, {y:g}, {z:g}, {ring:g}, {hd:g}, {pr:g}],')
    L.append("];")
    L.append("function wa_s1_site(id) = [for (s = WA_S1_SITES) if (s[0] == id) s][0];")
    L.append("// S-1 roads: [name, width, [[x, y, road z] every ~10 m]]; hairpin pads [x, y, z, r].")
    L.append("WA_S1_ROADS = [")
    for name, rd in roads.items():
        pts = s1.resample(rd["poly"], 10.0)
        z = np.interp(s1.arclen(pts), s1.arclen(rd["poly"]), rd["prof"])
        rows = ", ".join(f"[{x:.1f}, {y:.1f}, {zz:.1f}]" for (x, y), zz in zip(pts, z))
        L.append(f'    ["{name}", {rd["width"]:g}, [{rows}]],')
    L.append("];")
    L.append("function wa_s1_road(name) = [for (r = WA_S1_ROADS) if (r[0] == name) r][0];")
    hp = [h for rd in roads.values() for h in rd["hairpins"]]
    L.append("WA_S1_HAIRPINS = [" + ", ".join(f"[{x:.1f}, {y:.1f}, {z:.1f}, {r:g}]" for x, y, z, r in hp) + "];")
    L.append("// Bridge gaps left in the roads: [road, [x, y, deck z] start abutment, [x, y, deck z] end abutment].")
    L.append("WA_S1_BRIDGES = [" + ", ".join(
        f'["{n}", [{a[0]:.1f}, {a[1]:.1f}, {a[2]:.2f}], [{b[0]:.1f}, {b[1]:.1f}, {b[2]:.2f}]]' for n, a, b in s1.bridges(roads)) + "];")
    L += [
        "// [centre x, centre y, hmap, cells, extra_features]",
        "WA_TILES = [",
    ]
    for cx, cy, asset, cells in tiles:
        feats = build_mine_features(cx, cy) + s1.tile_features(cx, cy, TILE, roads, sites, paints)
        L.append(f'    [{cx:g}, {cy:g}, "{asset}", {cells}, {_scad_val(feats)}],')
    L.append("];")
    L.append(f"WA_MID = [{CX:g}, {CY:g}, {MID_SIZE:g}, {MID_CELLS}, \"{HMAP_DIR_ASSET}/mid.hmap\"];")
    L.append(f"WA_OUTER = [{CX:g}, {CY:g}, {OUT_SIZE:g}, {OUT_CELLS}, \"{HMAP_DIR_ASSET}/outer.hmap\"];")
    L.append("")
    L.append("function wa_terr(size, cells, hmap, seed, extra = []) = [")
    L.append('    "gkterr1", [size, size], [cells, cells], seed, [0.0, 0.0, 0.45, WA_PALETTE_SPAN], undef, "polar",')
    L.append('    concat([["hmap", hmap, "set", 1, 0]], extra)];')
    L.append("function wa_tile_terr(k) = wa_terr(WA_TILE, WA_TILES[k][3], WA_TILES[k][2], 4100 + k, WA_TILES[k][4]);")
    L.append("function wa_tile_index(x, y) =")
    L.append("    let (i = max(0, min(WA_TILES_X - 1, floor((x - WA_FINE_MIN[0]) / WA_TILE))),")
    L.append("         j = max(0, min(WA_TILES_Y - 1, floor((y - WA_FINE_MIN[1]) / WA_TILE))))")
    L.append("        j * WA_TILES_X + i;")
    L.append("// Ground height under (x, y) inside the fine region (the rendered surface, not the hmap).")
    L.append("function wa_ground(x, y) =")
    L.append("    let (k = wa_tile_index(x, y))")
    L.append("        gk_terrain_height(wa_tile_terr(k), x - WA_TILES[k][0], y - WA_TILES[k][1]);")
    L.append("")
    L.append("// Centre local FP16 vertex heights on the work plateau to preserve centimetre-scale paint clearance.")
    L.append("module wa_terrain_piece(terr)")
    L.append("{")
    L.append("    translate([0,0,-WA_PLATEAU_Z]) gk_terrain(terr, detail = true, snow_cover = true, road_paint = [0.96,0.61,0.14]);")
    L.append("}")
    L.append("")
    L.append("module wa_terrain()")
    L.append("{")
    L.append("    for (k = [0 : len(WA_TILES) - 1])")
    L.append("        translate([WA_TILES[k][0], WA_TILES[k][1], WA_PLATEAU_Z]) wa_terrain_piece(wa_tile_terr(k));")
    L.append("    translate([WA_MID[0], WA_MID[1], WA_PLATEAU_Z]) wa_terrain_piece(wa_terr(WA_MID[2], WA_MID[3], WA_MID[4], 4090));")
    L.append("    translate([WA_OUTER[0], WA_OUTER[1], WA_PLATEAU_Z]) wa_terrain_piece(wa_terr(WA_OUTER[2], WA_OUTER[3], WA_OUTER[4], 4091));")
    L.append("}")
    OUT_SCAD.write_text("\n".join(L) + "\n", encoding="utf-8")
    print(f"layout -> {OUT_SCAD.relative_to(ROOT)}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--preview-only", action="store_true")
    args = ap.parse_args()

    fcols = int(round((FX1 - FX0) / FCELL)) + 1
    frows = int(round((FY1 - FY0) / FCELL)) + 1
    _, _, fine = grid(FX0, FY0, FCELL, fcols, frows, 6)
    pads = _pad_targets()
    protect = [(x, y, pr, pads[sid], PAD_APRON) for sid, x, y, pr, _, _ in HAUL_SITES]
    service = [r for r in HAUL_ROADS if r is not DUMP_ROAD]  # the dump climb is graded in _apply_pads
    roads, sites = s1.build_network(fine, FX0, FY0, FCELL, protect, service)
    mcell = MID_SIZE / MID_CELLS
    sub_fm = int(round(mcell / FCELL))
    assert abs(sub_fm * FCELL - mcell) < 1e-6, f"mcell {mcell} not a multiple of FCELL {FCELL}"
    fine = stitch_ring(fine, sub_fm)
    stitch_strides(fine)
    print(f"fine {fcols}x{frows} at {FCELL:g} m: {fine.min():.0f}..{fine.max():.0f} m")
    preview(fine, OUT_PREVIEW)
    plateau_sites = [(sid, x, y, _pad_targets()[sid]) for sid, x, y, *_ in HAUL_SITES]
    s1.preview_map(fine, FX0, FY0, FCELL, roads, sites, plateau_sites, OUT_S1_PREVIEW, plateau_road_lines())
    if args.preview_only:
        return

    # Mid: own relief, the fine region's lattice on its band, smoothly sunk inside.
    mx0, my0 = CX - MID_SIZE / 2, CY - MID_SIZE / 2
    assert abs((FX0 - mx0) % mcell) < 1e-6 and abs((FY0 - my0) % mcell) < 1e-6, "fine not aligned to mid lattice"
    _, _, mid = grid(mx0, my0, mcell, MID_CELLS + 1, MID_CELLS + 1, 5)
    lo_i = int(round((FX0 - mx0) / mcell))
    lo_j = int(round((FY0 - my0) / mcell))
    mid = sink_under(mid, fine, lo_i, lo_j, sub_fm)
    ocell = OUT_SIZE / OUT_CELLS
    sub_mo = int(round(ocell / mcell))
    assert abs(sub_mo * mcell - ocell) < 1e-6, f"ocell {ocell} not a multiple of mcell {mcell}"
    mid = stitch_ring(mid, sub_mo)

    ox0, oy0 = CX - OUT_SIZE / 2, CY - OUT_SIZE / 2
    assert abs((mx0 - ox0) % ocell) < 1e-6 and abs((my0 - oy0) % ocell) < 1e-6, "mid not aligned to outer lattice"
    _, _, outer = grid(ox0, oy0, ocell, OUT_CELLS + 1, OUT_CELLS + 1, 4)
    outer = sink_under(outer, mid, int(round((mx0 - ox0) / ocell)), int(round((my0 - oy0) / ocell)), sub_mo)

    # Remove stale tiles from previous tile counts (e.g. tile_*_5.hmap)
    for old in HMAP_DIR.glob("tile_*.hmap"):
        old.unlink()

    tiles = []
    for tj in range(TILES_Y):
        for ti in range(TILES_X):
            j0, i0 = tj * TILE_CELLS, ti * TILE_CELLS
            sub = fine[j0:j0 + TILE_CELLS + 1, i0:i0 + TILE_CELLS + 1]
            stride = tile_stride(ti, tj)
            sub = sub[::stride, ::stride]
            name = f"tile_{ti}_{tj}.hmap"
            write_hmap(HMAP_DIR / name, sub, -TILE / 2, -TILE / 2, FCELL * stride)
            tiles.append((FX0 + (ti + 0.5) * TILE, FY0 + (tj + 0.5) * TILE, f"{HMAP_DIR_ASSET}/{name}",
                          TILE_CELLS // stride))
    write_hmap(HMAP_DIR / "mid.hmap", mid, -MID_SIZE / 2, -MID_SIZE / 2, mcell)
    write_hmap(HMAP_DIR / "outer.hmap", outer, -OUT_SIZE / 2, -OUT_SIZE / 2, ocell)
    print(f"hmaps -> {HMAP_DIR.relative_to(ROOT)} ({len(tiles)} tiles + mid + outer)")
    write_layout(tiles, fine, (roads, sites, s1.paint_list(roads, sites)))
    labels = PLATEAU_ROAD_LABELS
    plateau = [(pts, hw, labels[k]) for k, (pts, hw) in enumerate(list(mine_roads()) + list(HAUL_ROADS))]
    graph = s1.road_graph(roads, sites, plateau, [(sid, x, y, pr) for sid, x, y, pr, *_ in HAUL_SITES])
    s1.write_graph(OUT_ROADS, graph)
    print(f"road graph -> {OUT_ROADS.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
