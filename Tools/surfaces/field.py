"""Tileable noise and image helpers for the vehicle surface library (Docs/Surfaces.md).

Plain numpy, deterministic (every field takes a seed), and periodic by construction: everything is built
on an N x N torus (FFT shaping, wrapped lookups), so every texture tiles with no seam.
"""
import numpy as np


def grid(n):
    """Frequencies (cycles per tile) for an n x n FFT, and the pixel grid (0..1 across the tile)."""
    fy = np.fft.fftfreq(n)[:, None] * n
    fx = np.fft.fftfreq(n)[None, :] * n
    return fx, fy


def norm01(a):
    a = a - a.min()
    return a / max(float(a.max()), 1e-12)


def spectral(seed, n, beta, lo=1.0, hi=None, aniso=1.0, angle=0.0):
    """Fractal noise: white noise shaped by 1/f^beta, band-limited to [lo, hi] cycles per tile.
    aniso > 1 stretches it along `angle` (radians from +x): long streaks, brushing, grain."""
    rng = np.random.default_rng(seed)
    w = rng.standard_normal((n, n))
    fx, fy = grid(n)
    if aniso != 1.0:
        c, s = np.cos(angle), np.sin(angle)
        u = fx * c + fy * s
        v = -fx * s + fy * c
        fx, fy = u * aniso, v
    f = np.sqrt(fx * fx + fy * fy)
    f[0, 0] = 1.0
    amp = 1.0 / np.power(f, beta)
    amp[f < lo] = 0.0
    if hi is not None:
        amp *= np.exp(-np.square(f / hi))
    amp[0, 0] = 0.0
    return norm01(np.real(np.fft.ifft2(np.fft.fft2(w) * amp)))


def blur(a, sigma_px):
    """Periodic Gaussian blur (FFT)."""
    if sigma_px <= 0:
        return a
    n = a.shape[0]
    fx, fy = grid(n)
    g = np.exp(-2.0 * (np.pi * sigma_px / n) ** 2 * (fx * fx + fy * fy))
    return np.real(np.fft.ifft2(np.fft.fft2(a) * g))


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def sample(a, x, y):
    """Bilinear lookup of a periodic field at pixel coordinates (x, y), wrapped."""
    n = a.shape[0]
    x0 = np.floor(x).astype(np.int64)
    y0 = np.floor(y).astype(np.int64)
    tx = x - x0
    ty = y - y0
    x0 %= n
    y0 %= n
    x1 = (x0 + 1) % n
    y1 = (y0 + 1) % n
    return (a[y0, x0] * (1 - tx) * (1 - ty) + a[y0, x1] * tx * (1 - ty)
            + a[y1, x0] * (1 - tx) * ty + a[y1, x1] * tx * ty)


def warp(a, seed, amount_px, lo=2.0, beta=1.6):
    """Domain warp: push a field around by smooth noise (ragged, organic edges)."""
    n = a.shape[0]
    dx = (spectral(seed, n, beta, lo=lo) - 0.5) * 2.0 * amount_px
    dy = (spectral(seed + 1, n, beta, lo=lo) - 0.5) * 2.0 * amount_px
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float64)
    return sample(a, xx + dx, yy + dy)


def worley(seed, n, cells, jitter=1.0):
    """Cellular noise on the torus: (F1, F2, cell value) per pixel, distances in cell units.
    F2 - F1 is small on the borders between cells (cracks, flake edges)."""
    rng = np.random.default_rng(seed)
    pts = rng.random((cells, cells, 2)) * jitter + (1.0 - jitter) * 0.5
    val = rng.random((cells, cells))
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float64)
    gx = xx * cells / n
    gy = yy * cells / n
    cx = np.floor(gx).astype(np.int64)
    cy = np.floor(gy).astype(np.int64)
    f1 = np.full((n, n), 9.0)
    f2 = np.full((n, n), 9.0)
    v1 = np.zeros((n, n))
    for oy in (-1, 0, 1):
        for ox in (-1, 0, 1):
            ix = (cx + ox) % cells
            iy = (cy + oy) % cells
            px = cx + ox + pts[iy, ix, 0]
            py = cy + oy + pts[iy, ix, 1]
            d = np.sqrt((gx - px) ** 2 + (gy - py) ** 2)
            closer = d < f1
            f2 = np.where(closer, f1, np.minimum(f2, d))
            v1 = np.where(closer, val[iy, ix], v1)
            f1 = np.where(closer, d, f1)
    return f1, f2, v1


def scatter_lines(seed, n, count, length_px, angle, spread, width_px=1.0, depth=1.0):
    """Thin scratches: `count` straight-ish strokes of about length_px around `angle` (radians), each
    fading at its ends, drawn with soft anti-aliased edges onto a periodic field (0..1, 1 = deepest)."""
    rng = np.random.default_rng(seed)
    out = np.zeros((n, n))
    for _ in range(count):
        L = length_px * (0.3 + rng.random() * 1.0)
        a = angle + (rng.random() - 0.5) * spread
        x0, y0 = rng.random() * n, rng.random() * n
        steps = max(int(L), 2)
        t = np.linspace(0.0, 1.0, steps)
        bend = (rng.random() - 0.5) * 0.15
        xs = x0 + np.cos(a + bend * t) * L * t
        ys = y0 + np.sin(a + bend * t) * L * t
        w = np.sin(np.pi * t) ** 0.5 * depth * (0.4 + 0.6 * rng.random())
        xi = np.round(xs).astype(np.int64) % n
        yi = np.round(ys).astype(np.int64) % n
        np.maximum.at(out, (yi, xi), w)
    return np.clip(blur(out, width_px * 0.5) * (1.6 + width_px), 0.0, 1.0) if width_px > 0 else out


def normal_dx(height_mm, tile_mm):
    """A DirectX-style (Unreal) tangent-space normal map, 0..1 RGB, from a height field in millimetres
    over a tile tile_mm across. Physical slopes, so relief reads at its true depth."""
    n = height_mm.shape[0]
    px = tile_mm / n
    dhdx = (np.roll(height_mm, -1, axis=1) - np.roll(height_mm, 1, axis=1)) / (2.0 * px)
    dhdy = (np.roll(height_mm, -1, axis=0) - np.roll(height_mm, 1, axis=0)) / (2.0 * px)
    nx = -dhdx
    ny = -dhdy            # rows run down the texture; DirectX green points down the texture too
    nz = np.ones_like(nx)
    ln = np.sqrt(nx * nx + ny * ny + nz * nz)
    return np.stack([nx / ln, ny / ln, nz / ln], axis=-1) * 0.5 + 0.5


def cavity_ao(height_mm, tile_mm, radius_mm=3.0, strength=1.0):
    """Ambient occlusion from relief: how far each texel sits below its surroundings (0 dark .. 1 open)."""
    n = height_mm.shape[0]
    r_px = radius_mm / (tile_mm / n)
    near = blur(height_mm, r_px)
    far = blur(height_mm, r_px * 3.0)
    below = np.maximum(near * 0.5 + far * 0.5 - height_mm, 0.0)
    scale = max(float(np.percentile(below, 99.5)), 1e-6)
    return np.clip(1.0 - strength * 0.6 * below / scale, 0.0, 1.0)


def to_srgb(lin):
    lin = np.clip(lin, 0.0, 1.0)
    return np.where(lin <= 0.0031308, lin * 12.92, 1.055 * np.power(lin, 1 / 2.4) - 0.055)


def from_srgb(s):
    s = np.clip(s, 0.0, 1.0)
    return np.where(s <= 0.04045, s / 12.92, np.power((s + 0.055) / 1.055, 2.4))


def rgb(hexstr):
    """A linear colour from an sRGB hex string (colours are picked by eye in sRGB)."""
    h = hexstr.lstrip("#")
    return from_srgb(np.array([int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]))


def mix(a, b, k):
    k = np.asarray(k)
    if np.ndim(k) == 2 and (np.ndim(a) == 3 or np.ndim(b) == 3 or np.ndim(a) == 1 or np.ndim(b) == 1):
        k = k[..., None]
    return a * (1.0 - k) + b * k


def blur_np(a, sigma_px):
    """Gaussian blur of any 2D array (not periodic: edges are mirrored), separable."""
    if sigma_px <= 0:
        return a
    r = int(np.ceil(sigma_px * 3))
    k = np.exp(-0.5 * np.square(np.arange(-r, r + 1) / sigma_px))
    k /= k.sum()
    p = np.pad(a, ((r, r), (0, 0)), mode="reflect")
    a = sum(k[i] * p[i:i + a.shape[0]] for i in range(2 * r + 1))
    p = np.pad(a, ((0, 0), (r, r)), mode="reflect")
    return sum(k[i] * p[:, i:i + a.shape[1]] for i in range(2 * r + 1))
