"""S-1 expedition map: the whole antarctic long-take terrain as NextWandering's second haul map.

The antarctic long take flies from the memorial plaza over the snow valley, the front ridge and the
main peak to the polar shaft. Its first haul map only used the work plateau beside the shaft; this
module turns the whole terrain on the ground into the second map (design:
docs/projects/nextwandering/nextwandering-s1-expedition-design.md):

  south basin     the 7 lift-shaft transfer base south of the memorial plaza, radome 02
  snow valley     the construction camp behind the close rock hill
  east pass       "the sky road": switchbacks up the east flank, an avalanche slide, the broken gully
                  bridge on the east shelf, the shelter hut, then down onto the plateau's east wing
  west glacier    a glacial trough carved from the plateau's west wing down to the basin: moraine
                  track, crevasse field, icefall
  work plateau    the original S-1 shaft works (antarctic_map.HAUL_SITES), unchanged

antarctic_map.py owns the height function and the tile layout; this module adds the landforms
(carve_landforms, called from the height function), routes and grades the road network on the fine
grid (build_network), and emits the per-tile paint features, the site list and the road graph the
game navigates by. Everything is in SCAD metres: x east, y north, z up.
"""

from __future__ import annotations

import heapq
import json
import math

import numpy as np

from polar_terrain import fbm, smoothstep

# ---------------------------------------------------------------------------------------------
# Play area
# ---------------------------------------------------------------------------------------------
PLAY_MIN = (-2100.0, -820.0)
PLAY_MAX = (2700.0, 4700.0)

# The long take's immediate foreground (plaza, convoy, close rock hill): roads keep out of it.
FILM_KEEP = [(-190.0, -90.0, 240.0, 660.0)]

# ---------------------------------------------------------------------------------------------
# Landforms: valleys carved into the relief. A floor follows the axis at the knotted heights
# (fraction of the axis length, z); within `floor` metres of the axis the ground is the floor
# (with a slight crown), then blends back to the relief over `wall` metres.
# ---------------------------------------------------------------------------------------------
LANDFORMS = [
    # The west glacier: from the plateau's west wing down a glacial trough to the basin. Its floor
    # falls at the glacier road's grade except at the icefall (0.40..0.52), which a ladder climbs.
    dict(name="glacier", floor=150.0, wall=230.0, crown=6.0,
         pts=[(-1235, 3660), (-1460, 3270), (-1600, 2770), (-1660, 2210), (-1600, 1650),
              (-1460, 1170), (-1240, 840), (-1010, 700)],
         z=[(0.0, 648.0), (0.40, 488.0), (0.52, 352.0), (1.0, 150.0)]),
    # A col through the front ridge: the snow valley to the inner valley under the south face.
    dict(name="col", floor=46.0, wall=150.0, crown=1.0,
         pts=[(-700, 1300), (-660, 1700), (-620, 2100)],
         z=[(0.0, 168.0), (0.5, 214.0), (1.0, 174.0)]),
    # The gully across the east rim: a meltwater cut draining west into the inner valley. The sky
    # road crosses it on a bridge (the gully_bridge contract); until then the rim road ends here.
    dict(name="gully", floor=4.0, wall=22.0, crown=0.0,
         pts=[(2980, 1930), (2700, 1955), (2500, 1975), (2360, 1990), (2200, 2010), (2020, 2040)],
         z=[(0.0, 700.0), (0.29, 682.0), (0.48, 664.0), (0.64, 642.0), (0.82, 600.0), (1.0, 545.0)]),
]

# Faces the roads switch back across, smoothed on the fine grid before the roads go in: the crags
# of the long take's relief (features under ~100 m) would put a cliff under every other hairpin.
# (polygon, gaussian sigma m, feather m, strength)
SMOOTH_ZONES = [
    ([(980, 800), (2260, 800), (2260, 1560), (980, 1560)], 34.0, 90.0, 0.9),
]

# ---------------------------------------------------------------------------------------------
# Sites of the new regions. id, x, y, pad radius, ring radius, heading (deg ccw from east; None =
# along the road through the pad, in the road's direction, so the scene can build beside it).
# The plateau's sites stay in antarctic_map.HAUL_SITES. On-road sites sit on a road once routed.
# ---------------------------------------------------------------------------------------------
S1_SITES = [
    ("base",          40.0, -440.0, 56.0, 22.0,  90.0),
    ("base_depot",   230.0, -365.0, 40.0, 18.0,  None),
    ("radome02",    -150.0,   70.0, 20.0, 14.0,  20.0),
    ("valley_camp", -430.0,  860.0, 40.0, 18.0,  None),
    ("pass_gate",    985.0,  790.0, 34.0, 16.0,  None),
    ("pass_hut",    2430.0, 2420.0, 32.0, 16.0,  None),
    ("glacier_camp",-1150.0, 760.0, 34.0, 16.0,  None),
]
# id -> (road, (x, y) near the spot, lateral offset m (+ left of travel), ring radius, pad radius or 0,
#        landing (m before, m after) along the road)
# A site on the road gets a landing: the road eases to LANDING_GRADE over that stretch, so a loaded
# truck stopped there holds still (on the 12 % ramps it creeps away while the crew unloads). The gully's
# landing stops short of the bridge gap, whose deck keeps its own slope.
ON_ROAD_SITES = {
    "slide":    ("sky_road", (1560, 1180), 0.0, 16.0, 0.0, (26.0, 26.0)),
    "gully":    ("sky_road", (2362, 1955), 0.0, 16.0, 0.0, (34.0, 6.0)),
    "crevasse": ("glacier_road", (-1560, 1760), 0.0, 16.0, 0.0, (26.0, 26.0)),
    "icefall":  ("glacier_road", (-1600, 2560), 0.0, 18.0, 0.0, (26.0, 26.0)),
}
LANDING_GRADE = 0.02
# Road closures for route guidance: (on-road site, metres ahead of it along the road, radius, the
# contract that clears it). The avalanche lies across the sky road above the slide site.
CLOSURES = [("slide", 32.0, 14.0, "pass_clear")]

# ---------------------------------------------------------------------------------------------
# Road network, built in order (a later road meets the ground an earlier one left).
#   pts      waypoints; between two of them the road is routed over the terrain (A*, grade-limited)
#            and smoothed. A dict between two waypoints is a switchback ladder instead: hairpin
#            loops of radius R on two lines across the slope (dot(p, u) = a / b), each leg climbing
#            at the road's grade, stepping along v (uphill) until the next waypoint is in reach.
#   attach / attach_end  snap the first / last point onto an earlier road
#            A dict with straight=True instead joins its two waypoints with a straight line.
#   gaps     [((x, y), half length)]: stretches left unbuilt (a bridge spans them in the scene)
#   surface  painted biome of the running surface ("road" packed, "sand" moraine gravel)
#   bed      "snow_bed": the packed surface shows a snowy road bed (minor roads); main roads show
#            their ploughed bed so they read from the air and from the long take
# ---------------------------------------------------------------------------------------------
S1_ROADS = [
    dict(name="base_west", label="西环路", width=8.0, grade=0.08,
         pts=[(10, -398), (-260, -380), (-520, -160), (-700, 220), (-760, 620)]),
    dict(name="base_east", label="东环路", width=8.0, grade=0.08,
         pts=[(76, -398), (230, -365), (380, -330), (640, -60), (800, 330), (900, 700)]),
    dict(name="radome_spur", label="02 站支路", width=6.5, grade=0.10, attach="base_west", bed="snow_bed",
         pts=[(-420, -260), (-300, -60), (-150, 70)]),
    # in the long take's valley shot (13 s): a snowy bed, so it reads as a track, not a stripe
    dict(name="valley_road", label="雪谷路", width=7.0, grade=0.09, attach="base_west", attach_end="base_east",
         bed="snow_bed",
         pts=[(-760, 620), (-430, 860), (-160, 730), (250, 700), (620, 760), (900, 700)]),
    dict(name="sky_road", label="天路", width=7.0, grade=0.125, attach="base_east",
         gaps=[((2362, 1990), 24.0)], gap_opens=["gully_bridge"], gap_labels=["断涧桥"],
         pts=[(900, 700), (985, 790), (1030, 840),
              dict(u=(0.0, 1.0), v=(1.0, 0.0), a=900.0, b=1430.0, first="b", exit="b", R=22.0, grade=0.11),
              (2170, 1610), (2362, 1940), dict(straight=True), (2362, 2040),
              (2430, 2420), (2330, 2950), (2250, 3450), (1900, 3780), (1700, 3880)]),
    dict(name="glacier_road", label="冰川便道", width=6.0, grade=0.125, attach="base_west", surface="sand",
         pts=[(-760, 620), (-1150, 760), (-1390, 1150), (-1520, 1640), (-1600, 2010),
              dict(u=(1.0, 0.0), v=(0.0, 1.0), a=-1540.0, b=-1770.0, first="b", R=16.0, grade=0.115),
              (-1570, 2530), (-1520, 2790), (-1370, 3270), (-1150, 3640), (-1105, 3790)]),
    dict(name="col_road", label="垭口路", width=6.5, grade=0.12, attach="valley_road", bed="snow_bed",
         pts=[(-640, 1000), (-700, 1300), (-660, 1700), (-620, 2100), (-460, 2280)]),
]

# Hazards painted over everything else (later entries win): (biome, kind, params).
#   ("blob", (cx, cy), rx, ry, rot)                 an ellipse
#   ("road", name, (x, y), half length, half width)  a stretch of a road around its point nearest (x, y)
#   ("axis", landform, f0, f1, half width)           a band down a landform's axis
S1_HAZARDS = [
    # glacier: bare ice down the middle of the trough, moraine gravel on both sides
    ("dry_grass", "axis", "glacier", 0.04, 0.36, 38.0),
    ("dry_grass", "axis", "glacier", 0.56, 0.90, 34.0),
    # crevasse field: deep snow bridges across the lower glacier, one reaching the road
    ("grass_dark", "blob", (-1620, 1800), 120.0, 34.0, 70.0),
    ("grass_dark", "blob", (-1650, 1690), 80.0, 26.0, 80.0),
    # the avalanche cone across the ladder
    ("grass_dark", "road", "sky_road", (1560, 1180), 40.0, 16.0),
    # black ice on the shady stretch of the rim road and on the glacier's icefall
    ("dry_grass", "road", "sky_road", (2380, 1700), 50.0, 8.0),
    ("dry_grass", "road", "glacier_road", (-1650, 2250), 40.0, 7.0),
    # wind drifts across the valley road, the col and the shelf
    ("grass_dark", "road", "valley_road", (-640, 700), 30.0, 12.0),
    ("grass_dark", "road", "col_road", (-660, 1700), 60.0, 10.0),
    ("grass_dark", "road", "sky_road", (2360, 2700), 45.0, 13.0),
]


# ---------------------------------------------------------------------------------------------
# Polylines
# ---------------------------------------------------------------------------------------------
def arclen(poly):
    poly = np.asarray(poly, dtype=np.float64)
    return np.r_[0.0, np.cumsum(np.linalg.norm(np.diff(poly, axis=0), axis=1))]


def resample(poly, step):
    poly = np.asarray(poly, dtype=np.float64)
    d = arclen(poly)
    n = max(2, int(round(d[-1] / step)) + 1)
    s = np.linspace(0.0, d[-1], n)
    return np.c_[np.interp(s, d, poly[:, 0]), np.interp(s, d, poly[:, 1])]


def poly_dist(px, py, poly):
    """Distance from points to a polyline and the arc length of the closest point."""
    poly = np.asarray(poly, dtype=np.float64)
    best = np.full(np.shape(px), 1e18)
    best_s = np.zeros(np.shape(px))
    s0 = arclen(poly)
    for i in range(len(poly) - 1):
        ax, ay = poly[i]
        dx, dy = poly[i + 1] - poly[i]
        l2 = dx * dx + dy * dy
        if l2 < 1e-12:
            continue
        t = np.clip(((px - ax) * dx + (py - ay) * dy) / l2, 0.0, 1.0)
        d2 = (px - ax - dx * t) ** 2 + (py - ay - dy * t) ** 2
        m = d2 < best
        best[m] = d2[m]
        best_s[m] = s0[i] + t[m] * math.sqrt(l2)
    return np.sqrt(best), best_s


def strip_polygon(poly, half_w):
    """Closed outline of a band around a polyline (miter-free: per-vertex normals)."""
    arr = np.asarray(poly, dtype=np.float64)
    t = np.gradient(arr, axis=0)
    t /= np.maximum(1e-9, np.linalg.norm(t, axis=1))[:, None]
    n = np.c_[-t[:, 1], t[:, 0]]
    left = arr + n * half_w
    right = arr - n * half_w
    return np.vstack([left, right[::-1]])


def ellipse(c, rx, ry, rot, n=24):
    a = np.linspace(0, 2 * math.pi, n, endpoint=False)
    cr, sr = math.cos(math.radians(rot)), math.sin(math.radians(rot))
    x, y = rx * np.cos(a), ry * np.sin(a)
    return np.c_[c[0] + x * cr - y * sr, c[1] + x * sr + y * cr]


def gauss_smooth_1d(v, sigma):
    if sigma <= 0:
        return v
    r = int(3 * sigma)
    k = np.exp(-0.5 * (np.arange(-r, r + 1) / sigma) ** 2)
    k /= k.sum()
    pad = np.r_[np.full(r, v[0]), v, np.full(r, v[-1])]
    return np.convolve(pad, k, mode="valid")


# ---------------------------------------------------------------------------------------------
# Landforms (vectorised over any grid; called from antarctic_map.base_height)
# ---------------------------------------------------------------------------------------------
def chaikin(pts, iters=3):
    """Corner-cutting: a polyline with rounded corners, same ends."""
    p = np.asarray(pts, float)
    for _ in range(iters):
        q = np.empty((2 * (len(p) - 1), 2))
        q[0::2] = 0.75 * p[:-1] + 0.25 * p[1:]
        q[1::2] = 0.25 * p[:-1] + 0.75 * p[1:]
        p = np.vstack([p[:1], q, p[-1:]])
    return p


def landform_axis(lf):
    return resample(chaikin(lf["pts"]), 8.0)


def carve_landforms(X, Y, h):
    for lf in LANDFORMS:
        pts = np.asarray(lf["pts"], dtype=np.float64)
        reach = lf["floor"] + lf["wall"]
        lo = pts.min(axis=0) - reach
        hi = pts.max(axis=0) + reach
        sel = (X >= lo[0]) & (X <= hi[0]) & (Y >= lo[1]) & (Y <= hi[1])
        if not sel.any():
            continue
        axis = landform_axis(lf)
        sa = arclen(axis)
        f, z = zip(*lf["z"])
        za = np.interp(sa / sa[-1], f, z)
        px, py = X[sel], Y[sel]
        d, _ = poly_dist(px, py, axis)
        # Floor height: the axis heights weighted by how close each axis sample is, relative to
        # the nearest one. Interpolating by the nearest point's arc length would jump across the
        # medial line of every bend and leave a straight crease in the valley side.
        floor = np.empty_like(px)
        for c0 in range(0, len(px), 8192):
            cx, cy = px[c0:c0 + 8192, None], py[c0:c0 + 8192, None]
            da = np.hypot(cx - axis[None, :, 0], cy - axis[None, :, 1])
            w = np.exp(-((da - da.min(axis=1, keepdims=True)) / 40.0) ** 2)
            floor[c0:c0 + 8192] = (w * za[None, :]).sum(axis=1) / w.sum(axis=1)
        q = np.clip(d / lf["floor"], 0.0, 1.0)
        bump = 1.0 - q * q
        floor = floor + lf["crown"] * bump
        # Gentle undulation so long floors do not read as a ruler-straight ramp.
        floor = floor + 3.0 * fbm(53, px / 160.0, py / 160.0, 3) * bump
        w = 1.0 - smoothstep(lf["floor"], reach, d)
        h = h.copy()
        h[sel] = h[sel] * (1.0 - w) + floor * w
    return h


# ---------------------------------------------------------------------------------------------
# Grid helpers (the fine grid: rows = +y)
# ---------------------------------------------------------------------------------------------
class FineGrid:
    def __init__(self, h, x0, y0, cell):
        self.h = h
        self.x0, self.y0, self.cell = x0, y0, cell

    def sample(self, x, y):
        h = self.h
        rows, cols = h.shape
        fx = (np.asarray(x, float) - self.x0) / self.cell
        fy = (np.asarray(y, float) - self.y0) / self.cell
        i = np.clip(np.floor(fx).astype(int), 0, cols - 2)
        j = np.clip(np.floor(fy).astype(int), 0, rows - 2)
        tx = np.clip(fx - i, 0, 1)
        ty = np.clip(fy - j, 0, 1)
        return (h[j, i] * (1 - tx) + h[j, i + 1] * tx) * (1 - ty) + (h[j + 1, i] * (1 - tx) + h[j + 1, i + 1] * tx) * ty

    def window(self, lo, hi):
        """Index slices and coordinate grids of the cells inside [lo, hi]."""
        rows, cols = self.h.shape
        i0 = max(0, int(math.floor((lo[0] - self.x0) / self.cell)))
        i1 = min(cols - 1, int(math.ceil((hi[0] - self.x0) / self.cell)))
        j0 = max(0, int(math.floor((lo[1] - self.y0) / self.cell)))
        j1 = min(rows - 1, int(math.ceil((hi[1] - self.y0) / self.cell)))
        xs = self.x0 + np.arange(i0, i1 + 1) * self.cell
        ys = self.y0 + np.arange(j0, j1 + 1) * self.cell
        X, Y = np.meshgrid(xs, ys)
        return (slice(j0, j1 + 1), slice(i0, i1 + 1)), X, Y


def _in_keep(x, y, margin=0.0):
    return any(x0 - margin <= x <= x1 + margin and y0 - margin <= y <= y1 + margin for x0, y0, x1, y1 in FILM_KEEP)


def astar(g, a, b, gmax, stride=2, margin=320.0):
    """Cheapest path from a to b over the fine grid sampled every `stride` cells: length,
    penalised by grade (hard beyond gmax), by the side slope (cut and fill), the film's foreground
    and the shaft."""
    h = g.h[::stride, ::stride]
    cell = g.cell * stride
    rows, cols = h.shape

    def node(p):
        return (int(round((p[1] - g.y0) / cell)), int(round((p[0] - g.x0) / cell)))

    sa, sb = node(a), node(b)
    m = int(margin / cell)
    j0, j1 = max(1, min(sa[0], sb[0]) - m), min(rows - 2, max(sa[0], sb[0]) + m)
    i0, i1 = max(1, min(sa[1], sb[1]) - m), min(cols - 2, max(sa[1], sb[1]) + m)
    sub = h[j0 - 1:j1 + 2, i0 - 1:i1 + 2]
    gy, gx = np.gradient(sub, cell)
    side = np.hypot(gx, gy)[1:-1, 1:-1]
    xs = g.x0 + np.arange(i0, i1 + 1) * cell
    ys = g.y0 + np.arange(j0, j1 + 1) * cell
    XX, YY = np.meshgrid(xs, ys)
    extra = 0.8 * np.clip(side - 0.35, 0.0, None)
    for x0, y0, x1, y1 in FILM_KEEP:
        extra += 40.0 * ((XX > x0) & (XX < x1) & (YY > y0) & (YY < y1))
    extra += 400.0 * (np.hypot(XX - 0.0, YY - 6000.0) < 2075.0)
    H = h.tolist()
    E = extra.tolist()
    moves = [(dy, dx, cell * math.hypot(dy, dx)) for dy in (-2, -1, 0, 1, 2) for dx in (-2, -1, 0, 1, 2)
             if (dy, dx) != (0, 0) and math.gcd(abs(dy), abs(dx)) == 1]
    gs = {sa: 0.0}
    came = {}
    heap = [(0.0, sa)]
    while heap:
        f, cur = heapq.heappop(heap)
        if cur == sb:
            break
        gc = gs[cur]
        if f - cell * math.hypot(cur[0] - sb[0], cur[1] - sb[1]) > gc + 1e-6:
            continue
        cj, ci = cur
        hc = H[cj][ci]
        for dy, dx, dd in moves:
            nj, ni = cj + dy, ci + dx
            if nj < j0 or nj > j1 or ni < i0 or ni > i1:
                continue
            q = abs(H[nj][ni] - hc) / dd / gmax
            pen = 0.5 * q * q + (60.0 * (q - 1.0) if q > 1.0 else 0.0)
            ng = gc + dd * (1.0 + pen + E[nj - j0][ni - i0])
            nxt = (nj, ni)
            if ng < gs.get(nxt, 1e30):
                gs[nxt] = ng
                came[nxt] = cur
                heapq.heappush(heap, (ng + cell * math.hypot(nj - sb[0], ni - sb[1]), nxt))
    path = [sb]
    while path[-1] != sa:
        path.append(came[path[-1]])
    path.reverse()
    pts = [(g.x0 + ci * cell, g.y0 + cj * cell) for (cj, ci) in path]
    pts[0] = tuple(a)
    pts[-1] = tuple(b)
    return pts


def smooth_road(poly, fixed, win, passes=8):
    """Moving-average the centre line (no kinks where A* legs meet); fixed samples (the ends, the
    switchback ladders) stay, and no window reaches across one."""
    p = poly.copy()
    fixed = fixed.copy()
    fixed[0] = fixed[-1] = True
    for _ in range(passes):
        cs = np.cumsum(np.vstack([np.zeros((1, 2)), p]), axis=0)
        out = p.copy()
        for k in range(1, len(p) - 1):
            if fixed[k]:
                continue
            a, b = max(0, k - win), min(len(p), k + win + 1)
            fa = np.nonzero(fixed[a:k])[0]
            fb = np.nonzero(fixed[k + 1:b])[0]
            a = a + fa[-1] if len(fa) else a
            b = k + 1 + fb[0] + 1 if len(fb) else b
            w = min(k - a, b - 1 - k)
            out[k] = (cs[k + w + 1] - cs[k - w]) / (2 * w + 1)
        p = out
    return p


def _unit(v):
    v = np.asarray(v, float)
    return v / max(1e-9, float(np.linalg.norm(v)))


def _left(d):
    return np.array([-d[1], d[0]])


def ladder_centres(g, start, end, spec, grade):
    """Hairpin centres of a switchback ladder from start towards end: alternately on the lines
    dot(p, u) = a and = b, each leg climbing at `grade` (hairpin loop included) over the ground.
    A hairpin whose loop would bite into a steeper bank beyond its line moves in from the line."""
    u, v = _unit(spec["u"]), _unit(spec["v"])
    lines = [spec["a"], spec["b"]]
    k = 0 if spec.get("first", "a") == "a" else 1
    R = spec["R"]
    p = np.asarray(start, float)
    z = float(g.sample(*p))
    end = np.asarray(end, float)
    centres = []
    for _ in range(40):
        # done once a straight last leg stays within reach of the ground all the way to the end
        line = resample([p, end], 8.0)
        reach = z + grade * (arclen(line) + (math.pi * R if centres else 0.0))
        toward_exit = "exit" not in spec or k == (0 if spec["exit"] == "a" else 1)
        if toward_exit and (g.sample(line[:, 0], line[:, 1]) - reach).max() <= 8.0:
            break
        outward = 1.0 if lines[k] > lines[1 - k] else -1.0
        best = None
        for inset in range(0, 200, 10):
            t = lines[k] - outward * inset
            s = np.arange(float(np.dot(p, v)) - 120.0, float(np.dot(p, v)) + 700.0, 2.0)
            q = t * u[None, :] + s[:, None] * v[None, :]
            L = np.hypot(q[:, 0] - p[0], q[:, 1] - p[1]) + (math.pi * R if centres else 0.0)
            want = z + grade * L
            f = g.sample(q[:, 0], q[:, 1]) - want
            idx = np.nonzero((f[:-1] < 0) & (f[1:] >= 0))[0]
            idx = idx[s[idx] >= float(np.dot(p, v)) - 40.0]
            j = int(idx[0]) if len(idx) else int(np.argmin(np.abs(f)))
            # the loop's outer half, a little beyond the road edge
            ang = np.zeros(1)
            ring = q[j][None, :] + (R + 6.0) * (np.cos(ang)[:, None] * (outward * u)[None, :] + np.sin(ang)[:, None] * v[None, :])
            bite = float((g.sample(ring[:, 0], ring[:, 1]) - want[j]).max())
            if best is None or bite < best[0]:
                best = (bite, q[j].copy(), float(want[j]))
            if bite <= 8.0:
                break
        _, c, z = best
        centres.append(c)
        p = c
        k ^= 1
    return centres


def hairpin_path(start, centres, end, R, step=4.0):
    """Centre line start -> loops of radius R around each centre -> end: common tangents between
    consecutive loops, arcs around them. Turn direction follows the centres' order."""
    nodes = [np.asarray(start, float)] + [np.asarray(c, float) for c in centres] + [np.asarray(end, float)]
    n = len(nodes)
    rad = [0.0] + [R] * len(centres) + [0.0]
    # +1: clockwise (centre on the right of travel), -1: counter-clockwise
    sgn = [0.0] * n
    for k in range(1, n - 1):
        din, dout = nodes[k] - nodes[k - 1], nodes[k + 1] - nodes[k]
        sgn[k] = 1.0 if din[0] * dout[1] - din[1] * dout[0] < 0 else -1.0
    d = [_unit(nodes[i + 1] - nodes[i]) for i in range(n - 1)]
    for _ in range(12):
        for i in range(n - 1):
            a = nodes[i] + sgn[i] * rad[i] * _left(d[i])
            b = nodes[i + 1] + sgn[i + 1] * rad[i + 1] * _left(d[i])
            d[i] = _unit(b - a)
    out = [nodes[0]]
    for k in range(1, n - 1):
        T = nodes[k] + sgn[k] * R * _left(d[k - 1])
        E = nodes[k] + sgn[k] * R * _left(d[k])
        out += list(resample([out[-1], T], step)[1:])
        a0 = math.atan2(*(T - nodes[k])[::-1])
        a1 = math.atan2(*(E - nodes[k])[::-1])
        if sgn[k] > 0:
            while a1 > a0:
                a1 -= 2 * math.pi
        else:
            while a1 < a0:
                a1 += 2 * math.pi
        m = max(2, int(math.ceil(abs(a1 - a0) * R / step)))
        for t in np.linspace(a0, a1, m + 1)[1:]:
            out.append(nodes[k] + R * np.array([math.cos(t), math.sin(t)]))
    out += list(resample([out[-1], nodes[-1]], step)[1:])
    return np.array(out)


def grade_profile(g, poly, grade, sigma=20.0, landings=()):
    """Road heights along the polyline: the smoothed ground within the grade limit, ends pinned
    (the limit relaxes when the ends are further apart than it allows). `landings` [(s0, s1)] are
    stretches (arc length, m) held to LANDING_GRADE."""
    s = arclen(poly)
    ds = max(1e-6, np.diff(s).mean())
    t = g.sample(poly[:, 0], poly[:, 1])
    grade = max(grade, abs(t[-1] - t[0]) / max(1.0, s[-1]) * 1.02)
    want = gauss_smooth_1d(t, sigma / ds)
    step = np.full(len(poly) - 1, grade * ds)
    mid = 0.5 * (s[:-1] + s[1:])
    for s0, s1 in landings:
        step[(mid > s0) & (mid < s1)] = min(grade, LANDING_GRADE) * ds
    G = np.r_[0.0, np.cumsum(step)]
    lo = np.maximum(t[0] - G, t[-1] - (G[-1] - G))
    hi = np.minimum(t[0] + G, t[-1] + (G[-1] - G))
    prof = np.clip(want, lo, hi)
    for _ in range(4):
        for k in range(1, len(prof)):
            prof[k] = np.clip(prof[k], prof[k - 1] - step[k - 1], prof[k - 1] + step[k - 1])
        for k in range(len(prof) - 2, -1, -1):
            prof[k] = np.clip(prof[k], prof[k + 1] - step[k], prof[k + 1] + step[k])
        prof = np.clip(gauss_smooth_1d(prof, 4.0 / ds), lo, hi)
    prof[0], prof[-1] = t[0], t[-1]
    return prof


def apply_road(g, poly, prof, width, shoulder, keep=None):
    """Cut and fill a bench along the road: flat to half width + shoulder, then 37 degree batters.
    Stretches with keep False (bridge gaps) are left as they are."""
    half = width * 0.5
    flat = half + shoulder
    reach = flat + 60.0
    sl = arclen(poly)
    runs = [(poly, prof, sl)]
    if keep is not None and not keep.all():
        runs = []
        idx = np.nonzero(keep)[0]
        for r in np.split(idx, np.nonzero(np.diff(idx) > 1)[0] + 1):
            if len(r) >= 2:
                runs.append((poly[r], prof[r], sl[r]))
    for rp, rz, rs in runs:
        lo = rp.min(axis=0) - reach
        hi = rp.max(axis=0) + reach
        win, X, Y = g.window(lo, hi)
        d, s = poly_dist(X, Y, rp)
        L = np.interp(s, rs - rs[0], rz)
        cur = g.h[win]
        allow = np.maximum(0.0, d - flat) * 0.75
        new = L + np.clip(cur - L, -allow, allow)
        new = np.where(d <= flat, L, new)
        g.h[win] = np.where(d < reach, new, cur)


def apply_disc(g, c, r, z=None, apron=24.0):
    """Flatten a disc (work pad or hairpin) to z (default: the mean ground over it)."""
    win, X, Y = g.window((c[0] - r - apron, c[1] - r - apron), (c[0] + r + apron, c[1] + r + apron))
    d = np.hypot(X - c[0], Y - c[1])
    if z is None:
        z = float(g.h[win][d <= r].mean())
    k = smoothstep(r, r + apron, d)
    g.h[win] = z + (g.h[win] - z) * k
    return z


# ---------------------------------------------------------------------------------------------
# Network build
# ---------------------------------------------------------------------------------------------
def _nearest_on(poly, p):
    d = np.hypot(poly[:, 0] - p[0], poly[:, 1] - p[1])
    return tuple(poly[int(np.argmin(d))])


def _nearest_index(poly, p):
    return int(np.argmin(np.hypot(poly[:, 0] - p[0], poly[:, 1] - p[1])))


def route(g, rd):
    """Centre line of a road spec: A* legs and switchback ladders. Returns (poly at 6 m, fixed
    mask, hairpins [(x, y, R)])."""
    pts = rd["pts"]
    pieces, hairpins = [], []
    cur = np.asarray(pts[0], float)
    i = 1
    while i < len(pts):
        item = pts[i]
        if isinstance(item, dict) and item.get("straight"):
            end = np.asarray(pts[i + 1], float)
            pieces.append((resample([cur, end], 4.0), True))
            cur = end
            i += 2
        elif isinstance(item, dict):
            end = np.asarray(pts[i + 1], float)
            centres = ladder_centres(g, cur, end, item, item.get("grade", rd["grade"]))
            pieces.append((hairpin_path(cur, centres, end, item["R"]), True))
            hairpins += [(float(c[0]), float(c[1]), item["R"]) for c in centres]
            cur = end
            i += 2
        else:
            nxt = np.asarray(item, float)
            pieces.append((np.asarray(astar(g, tuple(cur), tuple(nxt), rd["grade"]), float), False))
            cur = nxt
            i += 1
    pts_all, flags = [], []
    for k, (pc, fx) in enumerate(pieces):
        pc = resample(pc, 3.0) if not fx else pc
        if k:
            pc = pc[1:]
        pts_all.append(pc)
        flags.append(np.full(len(pc), fx))
    raw = np.vstack(pts_all)
    rflag = np.concatenate(flags)
    poly = resample(raw, 6.0)
    # carry the fixed flags over by arc length
    s_raw = arclen(raw)
    s_new = arclen(poly)
    fixed = rflag[np.clip(np.searchsorted(s_raw, s_new), 0, len(raw) - 1)]
    poly = smooth_road(poly, fixed, rd.get("smooth", 4))
    return poly, fixed, hairpins


def gaussian_blur(h, sigma):
    """Separable gaussian blur (sigma in cells), edges padded with their own values."""
    r = max(1, int(3 * sigma))
    k = np.exp(-0.5 * (np.arange(-r, r + 1) / sigma) ** 2)
    k /= k.sum()
    p = np.pad(h, r, mode="edge")
    p = sum(k[i] * p[:, i:i + p.shape[1] - 2 * r] for i in range(2 * r + 1))
    p = sum(k[i] * p[i:i + p.shape[0] - 2 * r, :] for i in range(2 * r + 1))
    return p


def smooth_zones(g):
    for poly, sigma, feather, strength in SMOOTH_ZONES:
        poly = np.asarray(poly, float)
        pad = feather + 4 * sigma
        win, X, Y = g.window(poly.min(axis=0) - pad, poly.max(axis=0) + pad)
        h = g.h[win]
        blur = gaussian_blur(h, sigma / g.cell)
        inside = point_in_poly(X, Y, poly)
        d, _ = poly_dist(X, Y, np.vstack([poly, poly[:1]]))
        w = np.where(inside, 1.0, 1.0 - smoothstep(0.0, feather, d)) * strength
        g.h[win] = h * (1.0 - w) + blur * w


def point_in_poly(px, py, poly):
    inside = np.zeros(np.shape(px), bool)
    n = len(poly)
    for i in range(n):
        x1, y1 = poly[i]
        x2, y2 = poly[(i + 1) % n]
        crosses = (y1 > py) != (y2 > py)
        xint = (x2 - x1) * (py - y1) / ((y2 - y1) if y2 != y1 else 1e-12) + x1
        inside ^= crosses & (px < xint)
    return inside


def build_network(fine, x0, y0, cell, protect=(), service=(), verbose=True):
    """Route, grade and cut every road into `fine` (modified in place), flatten the new sites'
    pads and the hairpins. `protect` [(x, y, r, z, apron)] are pads already in the ground (the
    plateau's work pads): they are laid again after the roads, so a road arriving at one never
    trenches it. `service` [(polyline, half width)] are the plateau's service roads: graded into
    smooth benches at 7.8 m like the new roads (the relief between them keeps its rough spoil).
    Returns (roads, sites): roads with their polylines and profiles, sites with their pad heights."""
    g = FineGrid(fine, x0, y0, cell)
    smooth_zones(g)
    pad_z = {sid: apply_disc(g, (x, y), pr, apron=30.0) for sid, x, y, pr, ring, hd in S1_SITES}
    roads = {}
    for spec in S1_ROADS:
        rd = dict(spec)
        pts = [p if isinstance(p, dict) else tuple(p) for p in rd["pts"]]
        if rd.get("attach"):
            pts[0] = _nearest_on(roads[rd["attach"]]["poly"], pts[0])
        if rd.get("attach_end"):
            pts[-1] = _nearest_on(roads[rd["attach_end"]]["poly"], pts[-1])
        rd["pts"] = pts
        poly, fixed, hp = route(g, rd)
        sl = arclen(poly)
        keep = np.ones(len(poly), bool)
        for (gx, gy), half in rd.get("gaps", []):
            k = _nearest_index(poly, (gx, gy))
            keep &= np.abs(sl - sl[k]) > half
        ground = g.sample(poly[:, 0], poly[:, 1])
        landings = []
        for rname, hint, _off, _ring, _pr, (before, after) in ON_ROAD_SITES.values():
            if rname == rd["name"]:
                sk = sl[_nearest_index(poly, hint)]
                landings.append((sk - before, sk + after))
        prof = grade_profile(g, poly, rd["grade"], landings=landings)
        if not keep.all():
            # across a gap the deck runs straight between the abutments
            idx = np.nonzero(~keep)[0]
            for r in np.split(idx, np.nonzero(np.diff(idx) > 1)[0] + 1):
                a, b = max(0, r[0] - 1), min(len(poly) - 1, r[-1] + 1)
                prof[a:b + 1] = np.interp(sl[a:b + 1], [sl[a], sl[b]], [prof[a], prof[b]])
        apply_road(g, poly, prof, rd["width"], shoulder=cell, keep=keep)
        hairpins = []
        for (hx, hy, R) in hp:
            # the loop's island: flat at the mean height of the road around it
            d = np.hypot(poly[:, 0] - hx, poly[:, 1] - hy)
            ring = d < R + 2.0
            z = float(prof[ring].mean()) if ring.any() else float(g.sample(hx, hy))
            apply_disc(g, (hx, hy), max(2.0, R - rd["width"] * 0.5 - cell), z=z, apron=cell * 1.5)
            hairpins.append((hx, hy, z, R))
        roads[rd["name"]] = dict(rd, poly=poly, prof=prof, ground=ground, hairpins=hairpins, keep=keep, fixed=fixed)
        if verbose:
            ds = float(np.mean(np.diff(sl)))
            gr = np.abs(np.diff(prof)) / ds
            gr[~(keep[:-1] & keep[1:])] = 0.0
            cut = np.where(keep, ground - prof, 0.0)
            kc = int(np.argmax(cut))
            print(f"  road {rd['name']:<13} {sl[-1]:7.0f} m  z {prof.min():5.0f}..{prof.max():5.0f}"
                  f"  max grade {gr.max() * 100:4.1f}%  cut {cut.max():4.0f} at ({poly[kc, 0]:.0f}, {poly[kc, 1]:.0f})"
                  f"  fill {-cut.min():4.0f}  hairpins {len(hairpins)}")

    for pts, hw in service:
        poly = resample(chaikin(pts, 2), 6.0)
        apply_road(g, poly, grade_profile(g, poly, 0.12), 2.0 * hw, shoulder=cell)
    for sid, x, y, pr, ring, hd in S1_SITES:
        apply_disc(g, (x, y), pr, z=pad_z[sid], apron=20.0)
    for x, y, r, z, apron in protect:
        apply_disc(g, (x, y), r, z=z, apron=apron)
    sites = []
    for sid, x, y, pr, ring, hd in S1_SITES:
        if hd is None:
            best = min((float(np.min(np.hypot(rd["poly"][:, 0] - x, rd["poly"][:, 1] - y))), name)
                       for name, rd in roads.items())
            poly = roads[best[1]]["poly"]
            k = _nearest_index(poly, (x, y))
            t = poly[min(k + 3, len(poly) - 1)] - poly[max(k - 3, 0)]
            hd = round(math.degrees(math.atan2(t[1], t[0])), 1)
        sites.append((sid, x, y, round(pad_z[sid], 1), ring, hd, pr))
    for sid, (rname, hint, off, ring, pr, _landing) in ON_ROAD_SITES.items():
        poly, prof = roads[rname]["poly"], roads[rname]["prof"]
        k = _nearest_index(poly, hint)
        t = poly[min(k + 1, len(poly) - 1)] - poly[max(k - 1, 0)]
        hd = math.degrees(math.atan2(t[1], t[0]))
        n = np.array([-t[1], t[0]]) / max(1e-6, np.linalg.norm(t))
        p = poly[k] + n * off
        z = float(prof[k]) if off == 0 else float(g.sample(p[0], p[1]))
        if pr > 0:
            z = apply_disc(g, p, pr, apron=20.0)
        sites.append((sid, round(float(p[0]), 1), round(float(p[1]), 1), round(z, 1), ring, round(hd, 1), pr))
    return roads, sites


# ---------------------------------------------------------------------------------------------
# Per-tile paint features
# ---------------------------------------------------------------------------------------------
def _road_runs(rd):
    """The built stretches of a road (bridge gaps cut out)."""
    poly, keep = rd["poly"], rd["keep"]
    idx = np.nonzero(keep)[0]
    return [poly[r] for r in np.split(idx, np.nonzero(np.diff(idx) > 1)[0] + 1) if len(r) >= 2]


def bridges(roads):
    """[(road, (x, y, z) start abutment, (x, y, z) end abutment)] for every gap left in a road."""
    out = []
    for name, rd in roads.items():
        keep = rd["keep"]
        idx = np.nonzero(~keep)[0]
        if not len(idx):
            continue
        for r in np.split(idx, np.nonzero(np.diff(idx) > 1)[0] + 1):
            a, b = max(0, r[0] - 1), min(len(keep) - 1, r[-1] + 1)
            out.append((name, tuple(map(float, (*rd["poly"][a], rd["prof"][a]))),
                        tuple(map(float, (*rd["poly"][b], rd["prof"][b])))))
    return out


def _road_around(rd, hint, half_len):
    poly = rd["poly"]
    sl = arclen(poly)
    k = _nearest_index(poly, hint)
    m = (np.abs(sl - sl[k]) <= half_len) & rd["keep"]
    return poly[m]


def _landform(name):
    return next(lf for lf in LANDFORMS if lf["name"] == name)


def paint_list(roads, sites):
    """Ordered [(polygon, biome, alt)]: later entries win. Long bands come in short pieces."""
    out = []
    # glacier: moraine gravel across the whole trough floor, bare ice down its middle (hazards)
    gl = _landform("glacier")
    for piece in chunked_strips(landform_axis(gl), gl["floor"] + 30.0, 16.0):
        out.append((piece, "sand", None))
    for name, rd in roads.items():
        surf = rd.get("surface", "road")
        for run in _road_runs(rd):
            for piece in chunked_strips(run, rd["width"] * 0.5 + 3.0):
                out.append((piece, surf, rd.get("bed")))
        for (x, y, _, R) in rd["hairpins"]:
            out.append((ellipse((x, y), R + rd["width"] * 0.5 + 2.0, R + rd["width"] * 0.5 + 2.0, 0.0, 24), surf, None))
    for sid, x, y, z, ring, hd, pr in sites:
        if pr > 0:
            out.append((ellipse((x, y), pr, pr, 0.0, 28), "road", None))
    for hz in S1_HAZARDS:
        biome, kind = hz[0], hz[1]
        if kind == "blob":
            out.append((ellipse(hz[2], hz[3], hz[4], hz[5]), biome, None))
        elif kind == "road":
            seg = _road_around(roads[hz[2]], hz[3], hz[4])
            if len(seg) >= 2:
                for piece in chunked_strips(seg, hz[5], 8.0):
                    out.append((piece, biome, None))
        elif kind == "axis":
            lf = _landform(hz[2])
            ax = resample(landform_axis(lf), 14.0)
            sl = arclen(ax)
            m = (sl >= hz[3] * sl[-1]) & (sl <= hz[4] * sl[-1])
            for piece in chunked_strips(ax[m], hz[5], 16.0):
                out.append((piece, biome, None))
    return out


def tile_features(cx, cy, tile, roads, sites, paints):
    """gk_terrain features of the fine tile centred at (cx, cy), in its local coordinates."""
    lo = (cx - tile / 2 - 60.0, cy - tile / 2 - 60.0)
    hi = (cx + tile / 2 + 60.0, cy + tile / 2 + 60.0)

    def hits(poly):
        p = np.asarray(poly)
        return not (p[:, 0].max() < lo[0] or p[:, 0].min() > hi[0] or p[:, 1].max() < lo[1] or p[:, 1].min() > hi[1])

    def local(poly):
        return [[round(float(x) - cx, 1), round(float(y) - cy, 1)] for x, y in poly]

    feats = []
    for poly, biome, alt in paints:
        if hits(poly):
            f = ["paint", local(poly), biome]
            if alt:
                f.append(alt)
            feats.append(f)
    for name, rd in roads.items():
        if rd.get("surface", "road") != "road":
            continue
        for run in _road_runs(rd):
            path = resample(run, 10.0)
            if hits(path):
                feats.append(["road_overlay", local(path), rd["width"] * 0.5 * 1.5])
    return feats


# ---------------------------------------------------------------------------------------------
# Road graph for the game's route guidance
# ---------------------------------------------------------------------------------------------
def road_graph(roads, sites, plateau_roads, plateau_sites, step=24.0):
    """The game's route guidance graph (SCAD x, y): road polylines with their half width and label
    (a bridge gap splits a road; the bridge itself is a two-point road that opens with its contract),
    the sites with their pad radius, and closures (a road stretch blocked until a contract is done).
    The game snaps junctions itself. `plateau_roads` [(pts, half width, label)], `plateau_sites`
    [(id, x, y, pad r)]."""
    out = {"roads": [], "sites": [], "closures": []}

    def pts_of(p):
        return [[round(float(x), 1), round(float(y), 1)] for x, y in p]

    for name, rd in roads.items():
        runs = _road_runs(rd)
        hw = rd["width"] * 0.5
        for k, run in enumerate(runs):
            out["roads"].append({"name": name if len(runs) == 1 else f"{name}_{k}", "label": rd.get("label", ""),
                                 "hw": hw, "pts": pts_of(resample(run, step))})
            if k + 1 < len(runs):
                opens = rd.get("gap_opens", [])
                labels = rd.get("gap_labels", [])
                bridge = {"name": f"{name}_bridge_{k}", "label": labels[k] if k < len(labels) else rd.get("label", ""),
                          "hw": hw, "pts": pts_of([run[-1], runs[k + 1][0]])}
                if k < len(opens):
                    bridge["until"] = opens[k]
                out["roads"].append(bridge)
    for pts, hw, label in plateau_roads:
        k = sum(1 for r in out["roads"] if r["name"].startswith("plateau_"))
        out["roads"].append({"name": f"plateau_{k}", "label": label, "hw": hw,
                             "pts": pts_of(resample(np.asarray(pts, float), step))})
    for sid, x, y, z, ring, hd, pr in sites:
        out["sites"].append({"id": sid, "x": x, "y": y, "r": pr})
    for sid, x, y, pr in plateau_sites:
        out["sites"].append({"id": sid, "x": x, "y": y, "r": pr})
    at = {s[0]: s for s in sites}
    for sid, ahead, r, until in CLOSURES:
        _, x, y, _z, _ring, hd, _pr = at[sid]
        a = math.radians(hd)
        out["closures"].append({"x": round(x + ahead * math.cos(a), 1), "y": round(y + ahead * math.sin(a), 1),
                                "r": r, "until": until})
    return out


def write_graph(path, graph):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(graph, ensure_ascii=False, separators=(",", ":")) + "\n", encoding="utf-8")


def chunked_strips(poly, half_w, step=12.0, n=24):
    """Band polygons around a long polyline, cut into short overlapping pieces: the terrain tests
    paint polygons per triangle against their bounding box first, so short pieces stay cheap."""
    p = resample(poly, step)
    out = []
    for a in range(0, len(p) - 1, n - 1):
        seg = p[a:a + n]
        if len(seg) >= 2:
            out.append(strip_polygon(seg, half_w))
    return out


# ---------------------------------------------------------------------------------------------
# Preview: shaded relief of the play area, slope classes, roads, hairpins and sites
# ---------------------------------------------------------------------------------------------
def preview_map(fine, x0, y0, cell, roads, sites, plateau_sites, path, plateau_roads=(), lo=None, hi=None,
                scale=1, contour=50.0, grid_step=500):
    from PIL import Image, ImageDraw
    lo = lo or (PLAY_MIN[0] - 300, PLAY_MIN[1] - 200)
    hi = hi or (PLAY_MAX[0] + 200, PLAY_MAX[1] + 200)
    g = FineGrid(fine, x0, y0, cell)
    (sj, si), X, Y = g.window(lo, hi)
    h = fine[sj, si]
    gy, gx = np.gradient(h, cell)
    slope = np.degrees(np.arctan(np.hypot(gx, gy)))
    light = np.array([-0.6, -0.5, 0.62])
    light /= np.linalg.norm(light)
    nz = 1.0 / np.sqrt(gx * gx + gy * gy + 1.0)
    shade = np.clip((-gx * light[0] - gy * light[1] + light[2]) * nz, 0.0, 1.0)
    cls = np.array([[0.80, 0.88, 0.80], [0.93, 0.90, 0.62], [0.95, 0.70, 0.45], [0.80, 0.42, 0.36], [0.42, 0.30, 0.30]])
    k = np.digitize(slope, [8.0, 16.0, 25.0, 35.0])
    img = cls[k] * (0.45 + 0.6 * shade[..., None])
    img[h < -100] = (0.05, 0.05, 0.08)
    cq = np.floor(h / contour)
    edge = (cq != np.roll(cq, 1, 0)) | (cq != np.roll(cq, 1, 1))
    img[edge] *= 0.75
    img = (np.clip(img, 0, 1) * 255).astype(np.uint8)[::-1]
    im = Image.fromarray(img)
    if scale != 1:
        im = im.resize((im.width * scale, im.height * scale), Image.BILINEAR)
    rows = img.shape[0]
    xs0, ys0 = X[0, 0], Y[0, 0]

    def P(x, y):
        return ((x - xs0) / cell * scale, (rows - 1 - (y - ys0) / cell) * scale)

    d = ImageDraw.Draw(im)
    for gxv in range(int(math.ceil(lo[0] / grid_step) * grid_step), int(hi[0]), grid_step):
        d.line([P(gxv, lo[1]), P(gxv, hi[1])], fill=(255, 255, 255), width=1)
        d.text(P(gxv, lo[1]) if False else (P(gxv, 0)[0] + 3, im.height - 14), f"{gxv}", fill=(0, 0, 0))
    for gyv in range(int(math.ceil(lo[1] / grid_step) * grid_step), int(hi[1]), grid_step):
        d.line([P(lo[0], gyv), P(hi[0], gyv)], fill=(255, 255, 255), width=1)
        d.text((3, P(0, gyv)[1] - 12), f"{gyv}", fill=(0, 0, 0))
    d.rectangle([P(PLAY_MIN[0], PLAY_MAX[1]), P(PLAY_MAX[0], PLAY_MIN[1])], outline=(40, 40, 200), width=2)
    for pts in plateau_roads:
        d.line([P(x, y) for x, y in pts], fill=(70, 70, 70), width=3)
    colors = {"road": (30, 30, 30), "sand": (120, 70, 20)}
    for name, rd in roads.items():
        poly = rd["poly"]
        ds = max(1e-6, float(np.mean(np.diff(arclen(poly)))))
        gr = np.abs(np.diff(rd["prof"])) / ds
        for a in range(len(poly) - 1):
            c = colors.get(rd.get("surface", "road"))
            if gr[a] > rd["grade"] * 1.02:
                c = (230, 0, 230)
            if not rd["keep"][a]:
                c = (0, 160, 255)
            d.line([P(*poly[a]), P(*poly[a + 1])], fill=c, width=max(2, scale))
        for i, (x, y, z, R) in enumerate(rd["hairpins"]):
            px, py = P(x, y)
            r = R / cell * scale
            d.ellipse([px - r, py - r, px + r, py + r], outline=(0, 0, 0))
            d.text((px + r + 2, py - 6), f"H{i + 1} {z:.0f}", fill=(0, 0, 0))
        mid = poly[len(poly) // 2]
        d.text(P(mid[0] + 20, mid[1]), name, fill=(0, 0, 120))
    for s in list(sites) + list(plateau_sites):
        px, py = P(s[1], s[2])
        d.ellipse([px - 5, py - 5, px + 5, py + 5], outline=(200, 0, 0), width=2)
        d.text((px + 7, py - 6), f"{s[0]} z{s[3]:.0f}", fill=(160, 0, 0))
    path.parent.mkdir(parents=True, exist_ok=True)
    im.save(path)
    print(f"s1 preview -> {path}")


def preview_profiles(roads, path):
    """Road profile (black) over the ground before the cut (grey), one strip per road."""
    from PIL import Image, ImageDraw
    W, Hs = 1400, 160
    im = Image.new("RGB", (W, Hs * len(roads)), (250, 250, 250))
    d = ImageDraw.Draw(im)
    for r, (name, rd) in enumerate(roads.items()):
        sl = arclen(rd["poly"])
        z0, z1 = min(rd["ground"].min(), rd["prof"].min()), max(rd["ground"].max(), rd["prof"].max())
        top = r * Hs

        def P(s_, z):
            return (10 + (W - 20) * s_ / sl[-1], top + Hs - 10 - (Hs - 30) * (z - z0) / max(1.0, z1 - z0))

        d.line([P(a, b) for a, b in zip(sl, rd["ground"])], fill=(150, 150, 150), width=1)
        d.line([P(a, b) for a, b in zip(sl, rd["prof"])], fill=(0, 0, 0), width=2)
        cut = rd["ground"] - rd["prof"]
        d.text((12, top + 4), f"{name}: {sl[-1]:.0f} m, z {rd['prof'].min():.0f}..{rd['prof'].max():.0f}, "
                              f"cut max {cut.max():.0f} m, fill max {-cut.min():.0f} m", fill=(0, 0, 160))
        d.line([(0, top + Hs - 1), (W, top + Hs - 1)], fill=(200, 200, 200))
    im.save(path)
