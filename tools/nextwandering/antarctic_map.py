#!/usr/bin/env python3
"""Generate the terrain of NextWandering's second long take (the antarctic shaft).

The take flies north from the memorial plaza: over a rocky hillside and a snowfield, across a sharp
front ridge, up the south face of the main peak (radome on its summit), down its north slope to the
work plateau around the polar shaft, then straight up until the shaft is a dot in the ice cap.

Layout (SCAD metres, x east, y north, z up):
  plaza            flat at z = 0 around (0, 20)
  front ridge      crest ~380 m along y ~ 1900
  main peak        summit (0, 3600) at 1300 m, steep south face, levelled pad for the radome
  shaft            centre (0, 7600), radius 2000 m; the plateau around it sits at 650 m
  alpine ranges    everywhere outside the corridor and the plateau

Three nested terrains, stitched like the N-017 map (tools/nextwandering/n017_map.py):
  fine   18 tiles of 2 km at 7.8125 m over x -3..3 km, y -1..11 km (the camera's corridor)
  mid    one 24 km terrain at 93.75 m, sunk under the fine tiles
  outer  one 96 km terrain at 375 m, sunk under the mid terrain
Inside the shaft the fine terrain drops to the shaft floor; the shaft's wall city covers the cliff.

Writes:
  assets/scad/source/wandering/antarctic/*.hmap      heightfields (GKHM v1)
  assets/scad/source/wandering/antarctic_layout.scad generated include: tile list and TERR specs
  out/nextwandering/antarctic_preview.png             shaded relief of the fine region

Run after editing:  python3 tools/nextwandering/antarctic_map.py
Then rebuild NextWandering (the game reads the build copy of assets/).
"""

from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from n017_map import fbm, ridged, smax, smoothstep  # noqa: E402  (shared noise)

ROOT = Path(__file__).resolve().parents[2]
HMAP_DIR_ASSET = "assets/scad/source/wandering/antarctic"
HMAP_DIR = ROOT / HMAP_DIR_ASSET
OUT_SCAD = ROOT / "assets/scad/source/wandering/antarctic_layout.scad"
OUT_PREVIEW = ROOT / "out/nextwandering/antarctic_preview.png"

# Landmarks
SHAFT = (0.0, 7600.0)
SHAFT_R = 2000.0
SHAFT_CUT_R = SHAFT_R + 36.0      # terrain inside drops to the floor; the wall city covers the cliff
SHAFT_FLOOR = -2350.0
PLATEAU_Z = 650.0
SUMMIT = (0.0, 3600.0, 1300.0)
PLAZA = (0.0, 20.0)
PALETTE_SPAN = 1400.0             # one colour band for every terrain, so the seams never change colour

# Fine tiles
TILE = 2000.0
TILE_CELLS = 256
# Tile columns off the camera corridor keep every second sample (15.6 m cells): the long take only
# sees them from a distance (the full fine grid would be 2.4 M triangles).
SIDE_STRIDE = 2
FCELL = TILE / TILE_CELLS
FX0, FX1 = -3000.0, 3000.0
FY0, FY1 = -1000.0, 11000.0
TILES_X = int(round((FX1 - FX0) / TILE))
TILES_Y = int(round((FY1 - FY0) / TILE))
# Mid and outer terrains share the fine region's centre
CX, CY = 0.0, 5000.0
MID_SIZE, MID_CELLS = 24000.0, 256
OUT_SIZE, OUT_CELLS = 96000.0, 256
HSCALE = 0.1                      # hmap quantisation (m): int16 covers +-3276 m


# ---------------------------------------------------------------------------------------------
# Height function
# ---------------------------------------------------------------------------------------------
def alpine(X, Y, octaves=6):
    """Glaciated ranges everywhere: sharp ridged crests over broad valleys, 380..2100 m."""
    r = ridged(11, X / 5200.0 + 3.1, Y / 5200.0 - 1.7, octaves)
    broad = fbm(21, X / 14000.0, Y / 14000.0, 3)
    # Lower foothills around the plaza (the sun must clear them), full ranges from the main peak north.
    amp = 0.42 + 0.58 * smoothstep(-1000.0, 5000.0, Y)
    return 380.0 + (1550.0 * np.clip(r, 0, 1) ** 1.35 + 260.0 * broad) * amp


def corridor(X, Y, octaves=5):
    """The plaza, the snowfield, the front ridge and the main peak the camera climbs."""
    # Snowfield rising gently north, with a broad swell and rock outcrops.
    h = 6.0 + 55.0 * smoothstep(-200.0, 1700.0, Y) + 16.0 * fbm(3, X / 650.0, Y / 650.0, 4)
    outcrop = np.clip(ridged(5, X / 230.0, Y / 230.0, octaves) - 0.52, 0.0, None)
    h += 70.0 * outcrop * smoothstep(150.0, 450.0, Y)
    # The rocky hill right behind the plaza (reference 6-11 s).
    hill_d = np.hypot((X - 180.0) / 520.0, (Y - 700.0) / 380.0)
    hill = 125.0 * np.clip(1.0 - hill_d, 0.0, None) ** 1.3
    h += hill * (0.85 + 0.35 * ridged(9, X / 160.0, Y / 160.0, octaves))
    # Front ridge (reference 15-17 s): a sharp crest across the corridor.
    d = Y - (1900.0 + 160.0 * np.sin(X / 820.0) + 60.0 * np.sin(X / 270.0 + 1.3))
    crest = np.clip(1.0 - np.abs(d) / 520.0, 0.0, None) ** 1.7
    ridge = 380.0 * crest * (0.82 + 0.36 * ridged(13, X / 420.0, Y / 420.0, octaves))
    h = smax(h, ridge, 40.0)
    # Main peak: an east-west crest through the summit, a steep south face, a long north slope.
    sx, sy, sz = SUMMIT
    crest_z = sz - 0.11 * np.abs(X - sx) + 120.0 * (ridged(17, X / 900.0, 0.3, 3) - 0.5)
    crest_y = sy + 70.0 * np.sin(X / 700.0)
    south = crest_z - 1.12 * np.clip(crest_y - Y, 0.0, None) ** 1.0
    # The north slope forgets the crest's notches within a few hundred metres and rolls down to the plateau.
    north_d = np.clip(Y - crest_y, 0.0, None)
    forget = smoothstep(0.0, 500.0, north_d)
    north_top = crest_z * (1.0 - forget) + (sz - 0.11 * np.abs(X - sx)) * forget
    north = north_top - 0.33 * north_d + 45.0 * fbm(19, X / 700.0, Y / 700.0, 4) * forget
    massif = np.where(Y < crest_y, south, north)
    face = smoothstep(2300.0, 2700.0, Y) * (1.0 - smoothstep(3500.0, 3700.0, Y))
    massif += 110.0 * (ridged(7, X / 360.0, Y / 360.0, octaves) - 0.5) * face
    h = smax(h, massif, 90.0)
    # Summit pad for the radome station.
    rp = np.hypot(X - sx, Y - sy)
    pad = 1.0 - smoothstep(26.0, 80.0, rp)
    h = h * (1.0 - pad) + sz * pad
    # Memorial plaza: dead flat.
    rz = np.hypot(X - PLAZA[0], Y - PLAZA[1])
    return h * smoothstep(240.0, 460.0, rz)


def height(X, Y, octaves=6):
    rs = np.hypot(X - SHAFT[0], Y - SHAFT[1])
    far = alpine(X, Y, octaves)
    # Plateau around the shaft, then the ranges rise again.
    plateau = PLATEAU_Z + 5.0 * fbm(31, X / 300.0, Y / 300.0, 3)
    near = plateau + (np.maximum(far, plateau) - plateau) * smoothstep(2700.0, 5400.0, rs)
    # The corridor fades into the ranges sideways and into the plateau to the north.
    wc = (1.0 - smoothstep(1700.0, 2900.0, np.abs(X))) * (1.0 - smoothstep(3900.0, 4800.0, Y))
    h = near * (1.0 - wc) + corridor(X, Y, min(octaves, 5)) * wc
    # The shaft.
    return np.where(rs < SHAFT_CUT_R, SHAFT_FLOOR, h)


# ---------------------------------------------------------------------------------------------
# Grids, nesting and stitching
# ---------------------------------------------------------------------------------------------
def grid(x0, y0, cell, cols, rows, octaves):
    xs = x0 + np.arange(cols) * cell
    ys = y0 + np.arange(rows) * cell
    X, Y = np.meshgrid(xs, ys)
    return X, Y, height(X, Y, octaves)


def stitch_ring(h, sub, rings=2):
    """Lay the outermost `rings` coarse cells of a nested terrain on the coarse lattice (bilinear)."""
    g = h.copy()
    rows, cols = h.shape
    lr, lc = rows - 1, cols - 1
    band = sub * rings
    for j in range(rows):
        for i in range(cols):
            if min(j, i, lr - j, lc - i) > band:
                continue
            j0 = min(j // sub * sub, lr - sub)
            i0 = min(i // sub * sub, lc - sub)
            ty, tx = (j - j0) / sub, (i - i0) / sub
            g[j, i] = ((h[j0, i0] * (1 - tx) + h[j0, i0 + sub] * tx) * (1 - ty)
                       + (h[j0 + sub, i0] * (1 - tx) + h[j0 + sub, i0 + sub] * tx) * ty)
    return g


def sink_under(coarse, inner, lo_i, lo_j, sub, rings=2, sink=-60.0):
    """Coarse heights: the inner terrain's lattice values on its outer edge, sunk inside.

    The edge ring shares the inner terrain's border line (stitch_ring put it on this lattice). The
    rest of the band sits 1 m under the inner surface, so the inner terrain always wins the depth
    test (a band laid on top of it showed as dark lines from high up). Deeper in, a coarse vertex
    sits `sink` below the lowest inner height within one coarse cell of it, so the coarse triangles
    stay under the inner surface everywhere, also across the shaft's cliff."""
    g = coarse.copy()
    hi_i = lo_i + (inner.shape[1] - 1) // sub
    hi_j = lo_j + (inner.shape[0] - 1) // sub
    rows, cols = inner.shape
    for jj in range(lo_j, hi_j + 1):
        for ii in range(lo_i, hi_i + 1):
            ring = min(jj - lo_j, hi_j - jj, ii - lo_i, hi_i - ii)
            fj, fi = (jj - lo_j) * sub, (ii - lo_i) * sub
            if ring == 0:
                g[jj, ii] = inner[fj, fi]
            elif ring <= rings:
                g[jj, ii] = inner[fj, fi] - 1.0
            else:
                foot = inner[max(0, fj - sub):min(rows, fj + sub + 1), max(0, fi - sub):min(cols, fi + sub + 1)]
                g[jj, ii] = foot.min() + sink
    return g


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
    light = np.array([0.79, 0.49, 0.38])  # from the east-south-east, like the take's sun
    light /= np.linalg.norm(light)
    nz = 1.0 / np.sqrt(gx * gx + gy * gy + 1.0)
    shade = np.clip((-gx * light[0] - gy * light[1] + light[2]) * nz, 0.0, 1.0)
    slope = np.degrees(np.arctan(np.hypot(gx, gy)))
    snow = np.array([0.88, 0.91, 0.95])
    crust = np.array([0.78, 0.83, 0.90])
    rock = np.array([0.36, 0.38, 0.42])
    base = np.where((h > 0.6 * PALETTE_SPAN)[..., None], snow, crust)
    base = np.where((slope > 33.0)[..., None], rock, base)
    base = np.where((h < 0.0)[..., None], np.array([0.05, 0.06, 0.08]), base)
    img = base * (0.30 + 0.80 * shade[..., None])
    contour = (np.floor(h / 100.0) != np.floor(np.roll(h, 1, 0) / 100.0)) |               (np.floor(h / 100.0) != np.floor(np.roll(h, 1, 1) / 100.0))
    img[contour] *= 0.8
    img = (np.clip(img, 0, 1) * 255).astype(np.uint8)[::-1]
    path.parent.mkdir(parents=True, exist_ok=True)
    im = Image.fromarray(img)
    im = im.resize((im.width // 2, im.height // 2))
    im.save(path)
    print(f"preview -> {path.relative_to(ROOT)}")


def write_layout(tiles, h):
    L = [
        "// Generated by tools/nextwandering/antarctic_map.py — do not edit by hand.",
        "// Terrain of the antarctic long take: fine 2 km tiles over the camera corridor, a 24 km mid ring",
        "// and a 96 km backdrop, each sunk under the one inside it.",
        f"WA_SHAFT = [{SHAFT[0]:g}, {SHAFT[1]:g}];",
        f"WA_SHAFT_R = {SHAFT_R:g};",
        f"WA_SHAFT_FLOOR = {SHAFT_FLOOR:g};",
        f"WA_PLATEAU_Z = {PLATEAU_Z:g};",
        f"WA_SUMMIT = [{SUMMIT[0]:g}, {SUMMIT[1]:g}, {SUMMIT[2]:g}];",
        f"WA_TILE = {TILE:g};",
        f"WA_TILE_CELLS = {TILE_CELLS};",
        f"WA_FINE_MIN = [{FX0:g}, {FY0:g}];",
        f"WA_TILES_X = {TILES_X};",
        f"WA_TILES_Y = {TILES_Y};",
        f"WA_PALETTE_SPAN = {PALETTE_SPAN:g};",
        "// [centre x, centre y, hmap, cells]",
        "WA_TILES = [",
    ]
    for cx, cy, asset, cells in tiles:
        L.append(f'    [{cx:g}, {cy:g}, "{asset}", {cells}],')
    L.append("];")
    L.append(f"WA_MID = [{CX:g}, {CY:g}, {MID_SIZE:g}, {MID_CELLS}, \"{HMAP_DIR_ASSET}/mid.hmap\"];")
    L.append(f"WA_OUTER = [{CX:g}, {CY:g}, {OUT_SIZE:g}, {OUT_CELLS}, \"{HMAP_DIR_ASSET}/outer.hmap\"];")
    L.append("")
    L.append("function wa_terr(size, cells, hmap, seed) = [")
    L.append('    "gkterr1", [size, size], [cells, cells], seed, [0.0, 0.0, 0.45, WA_PALETTE_SPAN], undef, "polar",')
    L.append('    [["hmap", hmap, "set", 1, 0]]];')
    L.append("function wa_tile_terr(k) = wa_terr(WA_TILE, WA_TILES[k][3], WA_TILES[k][2], 4100 + k);")
    L.append("function wa_tile_index(x, y) =")
    L.append("    let (i = max(0, min(WA_TILES_X - 1, floor((x - WA_FINE_MIN[0]) / WA_TILE))),")
    L.append("         j = max(0, min(WA_TILES_Y - 1, floor((y - WA_FINE_MIN[1]) / WA_TILE))))")
    L.append("        j * WA_TILES_X + i;")
    L.append("// Ground height under (x, y) inside the fine region (the rendered surface, not the hmap).")
    L.append("function wa_ground(x, y) =")
    L.append("    let (k = wa_tile_index(x, y))")
    L.append("        gk_terrain_height(wa_tile_terr(k), x - WA_TILES[k][0], y - WA_TILES[k][1]);")
    L.append("")
    # One module call per terrain piece, so each becomes its own node and model. Built-ins called
    # straight inside one module merge into that module's single mesh, and a model only has slots
    # for 10 x 65535 triangles: a merged 2.6 M-triangle terrain lost most of its raster triangles
    # and corrupted ray tracing (black props, device loss).
    L.append("module wa_terrain_piece(terr) { gk_terrain(terr, detail = true); }")
    L.append("")
    L.append("module wa_terrain()")
    L.append("{")
    L.append("    for (k = [0 : len(WA_TILES) - 1])")
    L.append("        translate([WA_TILES[k][0], WA_TILES[k][1], 0]) wa_terrain_piece(wa_tile_terr(k));")
    L.append("    translate([WA_MID[0], WA_MID[1], 0]) wa_terrain_piece(wa_terr(WA_MID[2], WA_MID[3], WA_MID[4], 4090));")
    L.append("    translate([WA_OUTER[0], WA_OUTER[1], 0]) wa_terrain_piece(wa_terr(WA_OUTER[2], WA_OUTER[3], WA_OUTER[4], 4091));")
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
    mcell = MID_SIZE / MID_CELLS
    sub_fm = int(round(mcell / FCELL))
    fine = stitch_ring(fine, sub_fm)
    # The centre column's long edges meet coarser side tiles: put its in-between edge samples on the
    # coarse edge so the two meshes share one line (no cracks at the T-junctions).
    for edge in (TILES_X // 2 * TILE_CELLS, (TILES_X // 2 + 1) * TILE_CELLS):
        fine[1:-1:SIDE_STRIDE, edge] = 0.5 * (fine[0:-2:SIDE_STRIDE, edge] + fine[2::SIDE_STRIDE, edge])
    print(f"fine {fcols}x{frows} at {FCELL:g} m: {fine.min():.0f}..{fine.max():.0f} m")
    preview(fine, OUT_PREVIEW)
    if args.preview_only:
        return

    # Mid: own relief, the fine region's lattice on its band, sunk inside.
    mx0, my0 = CX - MID_SIZE / 2, CY - MID_SIZE / 2
    _, _, mid = grid(mx0, my0, mcell, MID_CELLS + 1, MID_CELLS + 1, 5)
    lo_i = int(round((FX0 - mx0) / mcell))
    lo_j = int(round((FY0 - my0) / mcell))
    mid = sink_under(mid, fine, lo_i, lo_j, sub_fm)
    ocell = OUT_SIZE / OUT_CELLS
    sub_mo = int(round(ocell / mcell))
    mid = stitch_ring(mid, sub_mo)

    ox0, oy0 = CX - OUT_SIZE / 2, CY - OUT_SIZE / 2
    _, _, outer = grid(ox0, oy0, ocell, OUT_CELLS + 1, OUT_CELLS + 1, 4)
    outer = sink_under(outer, mid, int(round((mx0 - ox0) / ocell)), int(round((my0 - oy0) / ocell)), sub_mo)

    tiles = []
    for tj in range(TILES_Y):
        for ti in range(TILES_X):
            j0, i0 = tj * TILE_CELLS, ti * TILE_CELLS
            sub = fine[j0:j0 + TILE_CELLS + 1, i0:i0 + TILE_CELLS + 1]
            stride = 1 if ti == TILES_X // 2 else SIDE_STRIDE
            sub = sub[::stride, ::stride]
            name = f"tile_{ti}_{tj}.hmap"
            write_hmap(HMAP_DIR / name, sub, -TILE / 2, -TILE / 2, FCELL * stride)
            tiles.append((FX0 + (ti + 0.5) * TILE, FY0 + (tj + 0.5) * TILE, f"{HMAP_DIR_ASSET}/{name}",
                          TILE_CELLS // stride))
    write_hmap(HMAP_DIR / "mid.hmap", mid, -MID_SIZE / 2, -MID_SIZE / 2, mcell)
    write_hmap(HMAP_DIR / "outer.hmap", outer, -OUT_SIZE / 2, -OUT_SIZE / 2, ocell)
    print(f"hmaps -> {HMAP_DIR.relative_to(ROOT)} ({len(tiles)} tiles + mid + outer)")
    write_layout(tiles, fine)


if __name__ == "__main__":
    main()
