"""Dead Iron UE's light glare (Docs/Lighting.md 'Glare and lens flare'): draws the two pictures Unreal's post-process
uses so every bright light on screen gets a star glare and lens flare ghosts, from Data/Lights/glare.json:

  Data/Lights/Glare/glare_kernel.exr  the convolution bloom kernel: a bright centre pixel (the light that isn't
                                      spread), a soft halo, a long thin horizontal streak, star spikes and fine rays
  Data/Lights/Glare/flare_ghost.exr   the lens flare's ghost: a six-sided ring with a faint fill (an iris's shape)

Both are linear half-float OpenEXR (no compression), written here without any EXR library, so the dim tails of
the streak keep their precision (a 16-bit PNG rounds them away). Tools/lights/ue_import_glare.py imports them.

    python3 Tools/lights/make_glare.py            write them
    python3 Tools/lights/make_glare.py --check    fail if they are not what glare.json draws (CI)
    python3 Tools/lights/make_glare.py --preview out.png   also write a tone-mapped look at the kernel
"""
import json
import math
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
SPEC = os.path.join(ROOT, "Data", "Lights", "glare.json")
OUT = os.path.join(ROOT, "Data", "Lights", "Glare")


def line(xx, yy, deg, length, width_px, half, two_sided=True):
    """A thin line through the centre at deg (0 = to the right, 90 = up): exp(-along / length) along it,
    a Gaussian of width_px pixels (sigma) across it, a little wider further out."""
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    along = xx * c + yy * s
    across = -xx * s + yy * c
    if not two_sided:
        along = np.where(along > 0, along, np.inf)
    d = np.abs(along)
    sig = (width_px / half) * (1.0 + 2.0 * d)
    return np.exp(-d / length) * np.exp(-0.5 * (across / sig) ** 2)


def kernel(spec):
    k = spec["kernel"]
    n = int(k["pixels"])
    half = n / 2.0
    # pixel centres, the kernel's centre on pixel (n/2, n/2) exactly
    ax = (np.arange(n) - n // 2) / half
    xx, yy = np.meshgrid(ax, -ax)
    r = np.hypot(xx, yy)
    img = np.zeros((n, n, 3), np.float64)
    h = k["halo"]
    halo = h["amp"] * np.exp(-r / h["radius"]) + h["veil"] / (1.0 + (r / h["veil_radius"]) ** 2) ** 1.5
    img += halo[..., None]
    st = k["streak"]
    tint = np.array(st["tint"], np.float64)
    streak = st["amp"] * line(xx, yy, 0, st["length"], st["width_px"], half)
    streak += st["tail"] * line(xx, yy, 0, st["tail_length"], st["width_px"] * 1.4, half)
    streak += st["soft_amp"] * line(xx, yy, 0, st["length"] * 0.7, st["soft_width_px"], half)
    img += streak[..., None] * tint
    # Spikes and rays: diffraction spreads red further than blue (a faint colour edge at their tips).
    f = float(k.get("fringe", 0.0))
    scale = np.array([1.0 + 0.3 * f, 1.0, 1.0 - 0.3 * f])
    for sp in k["spikes"]:
        for ch in range(3):
            img[..., ch] += sp["amp"] * line(xx, yy, sp["deg"], sp["length"] * scale[ch], sp["width_px"], half)
    ra = k["rays"]
    rng = np.random.default_rng(int(ra["seed"]))
    for _ in range(int(ra["count"])):
        deg = float(rng.uniform(0, 180))
        amp = ra["amp"] * float(rng.uniform(0.4, 1.0))
        ln = ra["length"] * float(rng.uniform(0.5, 1.3))
        for ch in range(3):
            img[..., ch] += amp * line(xx, yy, deg, ln * scale[ch], ra["width_px"], half)
    # the edge fades to nothing (a kernel that ends in a step draws a box round every light)
    edge = np.clip((1.0 - np.maximum(np.abs(xx), np.abs(yy))) / 0.06, 0.0, 1.0)
    img *= (edge * edge * (3 - 2 * edge))[..., None]
    # The light spread out is 'spread' times the light that isn't (the centre pixel, 1): a real lens keeps most
    # of a lamp's light in its image, so only lights far brighter than the scene show their glare.
    img[n // 2, n // 2, :] = 0.0
    img *= float(k["spread"]) / (img.sum() / 3.0)
    img[n // 2, n // 2, :] = 1.0
    return img


def ghost(spec):
    g = spec["ghost"]
    n = int(g["pixels"])
    ax = (np.arange(n) + 0.5 - n / 2.0) / (n / 2.0)
    xx, yy = np.meshgrid(ax, -ax)
    sides = int(g["sides"])
    ang = np.arctan2(yy, xx)
    seg = 2 * math.pi / sides
    # distance to a regular polygon (apothem 1) along each direction
    rp = np.hypot(xx, yy) * np.cos((ang % seg) - seg / 2) / math.cos(seg / 2)
    ring = np.exp(-0.5 * ((rp - g["ring"]) / g["ring_width"]) ** 2)
    inside = np.clip((g["ring"] - rp) / g["soft"], 0.0, 1.0)
    v = ring + g["fill"] * inside
    return np.repeat(v[..., None], 3, axis=2)


def exr_bytes(img):
    """img: h x w x 3 linear floats -> an uncompressed half-float scanline OpenEXR (channels B, G, R)."""
    h, w, _ = img.shape
    half = img.astype(np.float16)

    def attr(name, typ, data):
        return name.encode() + b"\0" + typ.encode() + b"\0" + struct.pack("<i", len(data)) + data

    ch = b""
    for c in ("B", "G", "R"):
        ch += c.encode() + b"\0" + struct.pack("<iB3xii", 1, 0, 1, 1)
    ch += b"\0"
    box = struct.pack("<iiii", 0, 0, w - 1, h - 1)
    head = b"\x76\x2f\x31\x01" + struct.pack("<i", 2)
    head += attr("channels", "chlist", ch)
    head += attr("compression", "compression", b"\0")
    head += attr("dataWindow", "box2i", box)
    head += attr("displayWindow", "box2i", box)
    head += attr("lineOrder", "lineOrder", b"\0")
    head += attr("pixelAspectRatio", "float", struct.pack("<f", 1.0))
    head += attr("screenWindowCenter", "v2f", struct.pack("<ff", 0.0, 0.0))
    head += attr("screenWindowWidth", "float", struct.pack("<f", 1.0))
    head += b"\0"
    row_bytes = w * 2 * 3
    block = 8 + row_bytes
    start = len(head) + 8 * h
    table = b"".join(struct.pack("<Q", start + y * block) for y in range(h))
    rows = []
    for y in range(h):
        data = half[y, :, 2].tobytes() + half[y, :, 1].tobytes() + half[y, :, 0].tobytes()
        rows.append(struct.pack("<ii", y, len(data)) + data)
    return head + table + b"".join(rows)


def preview(img, path):
    from PIL import Image
    v = img.copy()
    n = v.shape[0]
    v[n // 2, n // 2, :] = 0
    v = v / (v.max() + 1e-9) * 40.0
    v = 1.0 - np.exp(-v)
    Image.fromarray((np.clip(v, 0, 1) ** (1 / 2.2) * 255).astype(np.uint8)).save(path)


def main(argv):
    with open(SPEC) as f:
        spec = json.load(f)
    k = kernel(spec)
    off = k.sum() / 3.0 - 1.0
    outs = {"glare_kernel.exr": exr_bytes(k), "flare_ghost.exr": exr_bytes(ghost(spec))}
    if "--preview" in argv:
        preview(k, argv[argv.index("--preview") + 1])
    if "--check" in argv:
        bad = []
        for name, data in outs.items():
            p = os.path.join(OUT, name)
            if not os.path.exists(p) or open(p, "rb").read() != data:
                bad.append(name)
        if bad:
            print("glare: out of date (run python3 Tools/lights/make_glare.py): " + ", ".join(bad))
            return 1
        print("glare: up to date (spread light %.2f x the centre's)" % off)
        return 0
    os.makedirs(OUT, exist_ok=True)
    for name, data in outs.items():
        with open(os.path.join(OUT, name), "wb") as f:
            f.write(data)
    print("glare: wrote %s (spread light %.2f x the centre's)" % (", ".join(outs), off))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
