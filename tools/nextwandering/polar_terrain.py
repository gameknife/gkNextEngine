"""Shared polar height fields and nested grid seams for NextWandering."""

import numpy as np


def _h2(seed: int, ix, iy):
    h = (ix.astype(np.int64) * 374761393 + iy.astype(np.int64) * 668265263 + seed * 2246822519) & 0xFFFFFFFF
    h = (h ^ (h >> 13)) * 1274126177 & 0xFFFFFFFF
    h = h ^ (h >> 16)
    return (h & 0xFFFFFF).astype(np.float64) / float(0xFFFFFF)


def vnoise(seed: int, x, y):
    fx = np.floor(x)
    fy = np.floor(y)
    ix = fx.astype(np.int64)
    iy = fy.astype(np.int64)
    tx = x - fx
    ty = y - fy
    tx = tx * tx * tx * (tx * (tx * 6 - 15) + 10)
    ty = ty * ty * ty * (ty * (ty * 6 - 15) + 10)
    a = _h2(seed, ix, iy) + (_h2(seed, ix + 1, iy) - _h2(seed, ix, iy)) * tx
    b = _h2(seed, ix, iy + 1) + (_h2(seed, ix + 1, iy + 1) - _h2(seed, ix, iy + 1)) * tx
    return (a + (b - a) * ty) * 2.0 - 1.0


def fbm(seed: int, x, y, octaves=4, lac=2.0, gain=0.5):
    acc = np.zeros_like(x)
    amp, f, tot = 1.0, 1.0, 0.0
    for i in range(octaves):
        acc += amp * vnoise(seed + i * 101, x * f, y * f)
        tot += amp
        amp *= gain
        f *= lac
    return acc / tot


def ridged(seed: int, x, y, octaves=5):
    """Ridged multifractal in [0, 1]: sharp crests, soft valleys (spurs and gullies)."""
    acc = np.zeros_like(x)
    amp, f, tot, weight = 1.0, 1.0, 0.0, np.ones_like(x)
    for i in range(octaves):
        n = 1.0 - np.abs(vnoise(seed + i * 37, x * f, y * f))
        n = n * n * weight
        weight = np.clip(n * 1.6, 0.0, 1.0)
        acc += amp * n
        tot += amp
        amp *= 0.5
        f *= 2.03
    return acc / tot


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def smax(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0.0, 1.0)
    return a + (b - a) * h + k * h * (1.0 - h)


def alpine(X, Y, octaves=6):
    """Dramatic glaciated ranges surrounding the polar shaft: sharp ridged peaks & ice valleys."""
    r1 = ridged(11, X / 3600.0 + 3.1, Y / 3600.0 - 1.7, octaves)
    r2 = ridged(23, X / 1400.0 - 2.4, Y / 1400.0 + 4.1, min(octaves, 5))
    broad = fbm(21, X / 12000.0, Y / 12000.0, 3)
    # Strong alpine relief everywhere around the shaft so 52-56 s shows crisp glaciated snow/rock ridges.
    amp = 0.58 + 0.42 * smoothstep(-1000.0, 2600.0, Y)
    ridges = 920.0 * np.clip(r1, 0.0, 1.0) ** 1.55 + 420.0 * np.clip(r2, 0.0, 1.0) ** 1.85
    return 620.0 + (ridges + 200.0 * broad) * amp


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


def sink_under(coarse, inner, lo_i, lo_j, sub, rings=2, sink=-90.0):
    """Coarse heights: share the outer border line, then step gently beneath the inner terrain.

    Using a gradual 3-step descent (-4 m, -16 m, then `foot.min() + sink`) prevents the border
    vertices (ring == 0) from acquiring a >33 deg cliff normal that would otherwise paint a dark
    rock rectangle around the fine/mid seam in high-altitude views."""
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
            elif ring == 1:
                foot = inner[max(0, fj - sub // 2):min(rows, fj + sub // 2 + 1),
                             max(0, fi - sub // 2):min(cols, fi + sub // 2 + 1)]
                g[jj, ii] = min(inner[fj, fi] - 4.0, foot.min() - 2.0)
            elif ring <= rings:
                foot = inner[max(0, fj - sub):min(rows, fj + sub + 1),
                             max(0, fi - sub):min(cols, fi + sub + 1)]
                g[jj, ii] = min(inner[fj, fi] - 16.0, foot.min() - 10.0)
            else:
                foot = inner[max(0, fj - sub):min(rows, fj + sub + 1),
                             max(0, fi - sub):min(cols, fi + sub + 1)]
                g[jj, ii] = foot.min() + sink
    return g
