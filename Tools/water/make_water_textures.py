"""The water's own textures (Docs/Water.md "The water's look"), made here from numbers, no photographs:

  Data/Water/T_WaterNormal.png  512 x 512, tiling: the small waves' slopes as a normal map (OpenGL green
                                up, Unreal flips it on import). A height field of a few thousand random
                                waves (a power-law spectrum, as wind and current roughen water, every
                                wavelength a whole number of times across so it tiles), so there is no
                                single pattern to repeat: the water's surface no longer shows the regular
                                diamonds of the sums of sines it was made of before.
  Data/Water/T_WaterFoam.png    512 x 512, tiling, grey: foam's bubbles and the lacy holes between them
                                (cells, three sizes), 0 none to 1 thick.

The material (Tools/water/water_material.py) samples the normals two or three times at different sizes
and angles, carried downstream along each burn at its current; the foam where the water is fast and
shallow or churned.

    python3 Tools/water/make_water_textures.py           write them
    python3 Tools/water/make_water_textures.py --check   make them in memory and check them (CI)
"""
import os
import struct
import sys
import zlib

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "Data", "Water")
N = 512


def png(path, img):
    """img (h, w) or (h, w, 3) uint8 to a PNG, with nothing but zlib."""
    h, w = img.shape[:2]
    kind = 0 if img.ndim == 2 else 2
    raw = b"".join(b"\x00" + img[y].tobytes() for y in range(h))

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, kind, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def height(seed=7):
    """A tiling height field, 0 mean, 1 standard deviation: random waves of 2 to 96 cycles a tile, their
    amplitude falling as k^-2.2 (rough water's), a little stretched one way so it has a grain to it."""
    rng = np.random.default_rng(seed)
    k = np.fft.fftfreq(N, 1.0 / N)
    kx, ky = np.meshgrid(k, k)
    kk = np.hypot(kx * 1.0, ky * 1.25)
    amp = np.where((kk >= 2.0) & (kk <= 96.0), np.power(np.maximum(kk, 1.0), -2.2), 0.0)
    # (Softly cut at the top so the finest waves don't alias into a grid.)
    amp *= np.exp(-(kk / 64.0) ** 4)
    spec = amp * np.exp(2j * np.pi * rng.random((N, N)))
    h = np.real(np.fft.ifft2(spec))
    return (h - h.mean()) / h.std()


def normals(h, steep=24.0):
    """The tiling heights' slopes (wrapping round the edges) as unit normals, (N, N, 3) floats."""
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5
    s = steep / N * 64.0
    n = np.stack([-dx * s, -dy * s, np.ones_like(h)], -1)
    return n / np.linalg.norm(n, axis=-1, keepdims=True)


def cells(count, seed):
    """Distance to the nearest and second nearest of count random points (tiling), each (N, N), in pixels."""
    rng = np.random.default_rng(seed)
    pts = rng.random((count, 2)) * N
    ys, xs = np.mgrid[0:N, 0:N].astype(np.float32)
    f1 = np.full((N, N), 1e9, np.float32)
    f2 = np.full((N, N), 1e9, np.float32)
    for px, py in pts:
        ddx = np.abs(xs - px)
        ddx = np.minimum(ddx, N - ddx)
        ddy = np.abs(ys - py)
        ddy = np.minimum(ddy, N - ddy)
        d = np.sqrt(ddx * ddx + ddy * ddy)
        f2 = np.where(d < f1, f1, np.minimum(f2, d))
        f1 = np.minimum(f1, d)
    return f1, f2


def foam():
    """Bubbles: bright rims where cells meet (F2 - F1 small), holes in their middles, three sizes over
    each other, and a slow patchiness so it comes in rafts and streaks rather than evenly."""
    out = np.zeros((N, N))
    for count, seed, weight in ((60, 11, 0.45), (260, 12, 0.35), (1100, 13, 0.2)):
        f1, f2 = cells(count, seed)
        size = N / np.sqrt(count)
        rim = np.clip(1.0 - (f2 - f1) / (0.32 * size), 0.0, 1.0) ** 1.5
        out += weight * rim
    patch = height(seed=21)
    patch = 1.0 / (1.0 + np.exp(-1.6 * patch))
    out = np.clip(out * (0.35 + 0.9 * patch), 0.0, 1.0)
    return out


def make():
    n = normals(height())
    nrm = np.clip(np.round((n * 0.5 + 0.5) * 255.0), 0, 255).astype(np.uint8)
    fm = np.clip(np.round(foam() * 255.0), 0, 255).astype(np.uint8)
    return n, nrm, fm


def check(n, nrm, fm):
    """They tile, the normals are normals and lean as small waves do, there is no repeat inside a tile,
    and the foam has both bubbles and holes."""
    problems = []
    z = nrm[..., 2].astype(float) / 255.0 * 2 - 1
    if z.min() < 0.55:
        problems.append("normals too steep (z %.2f)" % z.min())
    tilt = np.degrees(np.arccos(np.clip(n[..., 2], -1, 1)))
    if not 4.0 < tilt.mean() < 20.0:
        problems.append("mean tilt %.1f degrees, want 4 to 20" % tilt.mean())
    # Seams: the jump across the tile's edge is no bigger than any other step.
    for name, img in (("normal", nrm[..., 0].astype(float)), ("foam", fm.astype(float))):
        inner = np.abs(np.diff(img, axis=1)).mean()
        seam = np.abs(img[:, 0] - img[:, -1]).mean()
        if seam > inner * 1.6 + 1.0:
            problems.append("%s seam %.1f against %.1f inside" % (name, seam, inner))
    # No repeat inside a tile: the slopes' autocorrelation off its middle stays low.
    a = n[..., 0] - n[..., 0].mean()
    f = np.fft.fft2(a)
    ac = np.real(np.fft.ifft2(f * np.conj(f)))
    ac /= ac[0, 0]
    # (At a half, third and quarter of the tile each way: a pattern repeating inside it would match there.)
    shifts = [(N // d * i, N // d * j) for d in (2, 3, 4) for i in range(d) for j in range(d) if i or j]
    peak = max(abs(ac[y, x]) for x, y in shifts)
    if peak > 0.5:
        problems.append("the normals repeat inside a tile (autocorrelation %.2f)" % peak)
    cover = (fm > 128).mean()
    holes = (fm < 40).mean()
    if not (0.12 < cover < 0.6 and holes > 0.15):
        problems.append("foam: %.0f%% thick, %.0f%% holes" % (cover * 100, holes * 100))
    return problems, dict(tilt=tilt.mean(), peak=peak, cover=cover, holes=holes)


def main():
    n, nrm, fm = make()
    problems, s = check(n, nrm, fm)
    print("water textures: tilt %.1f deg, repeat %.2f, foam %.0f%% thick %.0f%% holes" % (
        s["tilt"], s["peak"], s["cover"] * 100, s["holes"] * 100))
    if "--check" in sys.argv:
        for name, img in (("T_WaterNormal.png", nrm), ("T_WaterFoam.png", fm)):
            if not os.path.exists(os.path.join(OUT, name)):
                problems.append("%s is not in Data/Water (run make_water_textures.py)" % name)
    else:
        os.makedirs(OUT, exist_ok=True)
        png(os.path.join(OUT, "T_WaterNormal.png"), nrm)
        png(os.path.join(OUT, "T_WaterFoam.png"), fm)
        print("wrote Data/Water/T_WaterNormal.png, T_WaterFoam.png")
    for p in problems:
        print("WATER TEXTURES FAILED: " + p)
    sys.exit(1 if problems else 0)


if __name__ == "__main__":
    main()
