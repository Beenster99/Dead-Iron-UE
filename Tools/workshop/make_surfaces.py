"""The workshop's surface textures for blasting, priming and painting (the person, 1 Dec 2026: make it look
like the restoration clip, "beautiful surface being revealed"). Plain numpy, deterministic, tileable;
written to Data/Workshop/Surfaces and imported by Tools/ue_build_workshop.py into /Game/Workshop/Surfaces,
where M_DIVehiclePaint lays them on a part (triplanar, in the part's own frame):

  rust_color.png     old rust: orange to deep brown, darker in its pits, with streaks of the green-grey
                     of old paint showing through where it is thin (the clip's casting)
  rust_height.png    its relief: crusty, scaly, pitted (lowest in the pits), 0.5 is the bare surface
  paint_flake.png    where old paint has lifted and flaked (white) or still holds (black), a blotchy
                     map with ragged edges: the old paint shows over its rust only where this is dark
  steel_grain.png    blasted steel's tooth: a fine, even, matt peen (as height), with a scatter of brighter
                     sparkle where the grit cut cleanest
  pits.png           the pits rust left in the steel (white deep): they keep rust in them until blasted out

    python3 Tools/workshop/make_surfaces.py           write them
    python3 Tools/workshop/make_surfaces.py --check   say whether the files are as this script writes them

Sizes: 1024 square each (they tile; the material repeats rust every 30 cm, the grain every 6 cm, so a
texel is a third of a millimetre of rust and 0.06 mm of grain, well under a pixel at arm's length).
"""
import hashlib
import io
import os
import sys

import numpy as np
from PIL import Image

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "Data", "Workshop", "Surfaces")
N = 1024


def spectral(seed, beta, lo=1.0, hi=None, n=N):
    """Tileable fractal noise: white noise shaped by 1/f^beta in frequency (periodic by construction),
    band-limited to [lo, hi] cycles per tile, scaled to 0..1."""
    rng = np.random.default_rng(seed)
    w = rng.standard_normal((n, n))
    F = np.fft.fft2(w)
    fy = np.fft.fftfreq(n)[:, None] * n
    fx = np.fft.fftfreq(n)[None, :] * n
    f = np.sqrt(fx * fx + fy * fy)
    f[0, 0] = 1.0
    amp = 1.0 / np.power(f, beta)
    amp[f < lo] = 0.0
    if hi is not None:
        amp *= np.exp(-np.square(f / hi))
    out = np.real(np.fft.ifft2(F * amp))
    out -= out.min()
    out /= max(out.max(), 1e-12)
    return out


def blobs(seed, count, rmin, rmax, n=N):
    """Tileable round pits (Gaussian), deeper in the middle: a pit map, 0..1."""
    rng = np.random.default_rng(seed)
    out = np.zeros((n, n))
    yy, xx = np.mgrid[0:n, 0:n]
    for _ in range(count):
        cx, cy = rng.uniform(0, n, 2)
        r = rng.uniform(rmin, rmax)
        d = rng.uniform(0.5, 1.0)
        # (Wrapped distance: the pit carries over the tile's edge.)
        dx = np.minimum(np.abs(xx - cx), n - np.abs(xx - cx))
        dy = np.minimum(np.abs(yy - cy), n - np.abs(yy - cy))
        win = (dx < r * 3) & (dy < r * 3)
        out[win] = np.maximum(out[win], d * np.exp(-(dx[win] ** 2 + dy[win] ** 2) / (r * r)))
    return out


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def pitting(seed, lo, cut):
    """Irregular pits: the low tails of a fine noise (ragged, clustered where the coarse noise is high)."""
    fine = spectral(seed, 0.9, lo=lo)
    cluster = spectral(seed + 100, 1.7, lo=3)
    return smoothstep(cut, cut + 0.12, fine * 0.8 + cluster * 0.35)


def rust():
    base = spectral(11, 1.8, lo=2)            # big blotches of more and less rust
    mid = spectral(12, 1.3, lo=10)            # scale
    fine = spectral(13, 0.7, lo=70)           # the crust's grain
    pits = pitting(14, 30, 0.66)
    flake = spectral(15, 1.9, lo=3)
    streak = spectral(16, 1.5, lo=4)
    # Height: crusty scale (raised where the rust is thick), pitted down where it ate in.
    h = 0.5 + 0.25 * (mid - 0.5) + 0.15 * (fine - 0.5) + 0.2 * (base - 0.5) - 0.3 * pits
    h = np.clip(h, 0.0, 1.0)
    # Colour: bright orange (thin, fresh), red-brown and deep brown (thick, old), near black in the pits,
    # with a little of the old green-grey paint where the rust is thinnest (as on the clip's casting).
    orange = np.array([0.62, 0.30, 0.09])
    ochre = np.array([0.55, 0.38, 0.16])
    redbrown = np.array([0.36, 0.13, 0.05])
    brown = np.array([0.18, 0.08, 0.035])
    dark = np.array([0.06, 0.03, 0.02])
    green = np.array([0.22, 0.26, 0.21])
    t = np.clip(base * 0.55 + mid * 0.3 + streak * 0.15, 0, 1)
    def mix(a, b, k):
        return a * (1 - k[..., None]) + b * k[..., None]
    col = mix(orange[None, None, :] + 0 * t[..., None], ochre[None, None, :] + 0 * t[..., None], smoothstep(0.2, 0.5, streak) * 0.5)
    col = mix(col, redbrown[None, None, :] + 0 * t[..., None], smoothstep(0.35, 0.65, t))
    col = mix(col, brown[None, None, :] + 0 * t[..., None], smoothstep(0.6, 0.85, t))
    col = col * (0.6 + 0.6 * fine[..., None]) * 0.85
    thin_paint = smoothstep(0.66, 0.82, flake) * (1 - smoothstep(0.3, 0.6, t)) * 0.75
    col = mix(col, green[None, None, :] * (0.8 + 0.4 * fine[..., None]), thin_paint)
    col = mix(col, dark[None, None, :] + 0 * t[..., None], 0.8 * pits)
    # (Stored as sRGB: the material reads it as colour.)
    srgb = np.power(np.clip(col, 0, 1), 1 / 2.2)
    return srgb, h


def flake():
    big = spectral(21, 1.8, lo=2)
    edge = spectral(22, 0.9, lo=40)
    m = smoothstep(0.52, 0.56, big * 0.85 + edge * 0.15)
    return m


def grain():
    g = spectral(31, 0.3, lo=60)              # the peen: near-white noise, fine and even
    sparkle = (np.random.default_rng(32).random((N, N)) > 0.985).astype(float)
    return np.clip(0.75 * g + 0.25 * sparkle, 0, 1)


def pit_map():
    return pitting(41, 45, 0.68)


def to_png(a):
    if a.ndim == 2:
        im = Image.fromarray(np.round(np.clip(a, 0, 1) * 255).astype(np.uint8), "L")
    else:
        im = Image.fromarray(np.round(np.clip(a, 0, 1) * 255).astype(np.uint8), "RGB")
    buf = io.BytesIO()
    im.save(buf, "PNG", optimize=False, compress_level=9)
    return buf.getvalue()


def build():
    c, h = rust()
    return {
        "rust_color.png": to_png(c),
        "rust_height.png": to_png(h),
        "paint_flake.png": to_png(flake()),
        "steel_grain.png": to_png(grain()),
        "pits.png": to_png(pit_map()),
    }


def main():
    check = "--check" in sys.argv
    files = build()
    bad = []
    for name, data in files.items():
        path = os.path.join(OUT, name)
        if check:
            have = open(path, "rb").read() if os.path.exists(path) else b""
            if hashlib.sha256(have).hexdigest() != hashlib.sha256(data).hexdigest():
                bad.append(name)
        else:
            os.makedirs(OUT, exist_ok=True)
            with open(path, "wb") as f:
                f.write(data)
    if check:
        if bad:
            print("make_surfaces: FAIL, not as this script writes them: " + ", ".join(bad))
            sys.exit(1)
        print("make_surfaces: PASS (%d textures)" % len(files))
    else:
        print("make_surfaces: wrote %d textures to %s" % (len(files), OUT))


if __name__ == "__main__":
    main()
