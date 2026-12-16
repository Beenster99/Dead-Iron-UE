"""The vehicle surface library (Docs/Surfaces.md): every surface a Dead Iron truck is made of, as tileable
PBR texture sets, plus the masks that age a painted panel from New to Wreck.

Stage B0b of the vehicle rebuild (vehicle-rebuild/brief.md): "the rust, paint wear, holes, welds, marks,
dents should all be high fidelity". Shared with the workshop's blasting and painting (Docs/Workshop.md),
so the surface that the sandblaster reveals and the one a rebuilt truck arrives with are the same.

Plain numpy, deterministic, every texture tiles with no seam. Writes Data/Surfaces/:

  <set>_C.png      base colour (sRGB). Paint and primer are near white: the material multiplies the colour in
  <set>_N.png      normal, DirectX (Unreal) convention, from the set's physical relief in millimetres
  <set>_ARMH.png   linear: R ambient occlusion, G roughness, B metallic, A height (0..1 over the set's
                   height_mm range in library.json)
  masks_wear_M.png linear: R paint loss (0 sound .. 1 deep: through primer to steel), G scratches,
                   B streaks (rain and rust runs, downward in V), A blisters (rust under the paint)
  masks_age_M.png  linear: R chalking (old paint fading), G crazing, B pits, A perforation (rust-through lace)
  library.json     every set's tile size (cm), height range (mm), what it is and which channels mean what

    python3 Tools/surfaces/make_library.py            write them (about a minute)
    python3 Tools/surfaces/make_library.py --check    say whether the files are as this script writes them
    python3 Tools/surfaces/make_library.py --only rust_heavy,weld_bead   write some

Texel density: 1024 texels over each set's tile (40 cm for paint, 30 cm for rust...) is 25-35 texels a
centimetre, about 0.3 mm a texel: finer than a screen pixel with your face at the panel.
"""
import argparse
import hashlib
import io
import json
import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from field import (spectral, blur, smoothstep, warp, worley, scatter_lines, normal_dx, cavity_ao,  # noqa: E402
                   to_srgb, rgb, mix, norm01)

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "Data", "Surfaces")
N = 1024


def S(name, seed):
    """A stable seed per set and field (so editing one set never changes another)."""
    return int(hashlib.sha256(name.encode()).hexdigest()[:8], 16) + seed


def pitfield(k, n, lo=45, cut=0.2, cluster_lo=3, cluster_cut=(0.4, 0.7), warp_px=3.0):
    """Corrosion pits: the low tails of a warped fine noise, so they come ragged, merged and of every size
    (never round dots), clustered where a coarse noise says. 0..1, 1 the deepest."""
    f = spectral(S(k, 901), n, 0.95, lo=lo)
    f = warp(f, S(k, 902), warp_px, lo=lo * 0.5, beta=1.1)
    f = norm01(f * 0.8 + spectral(S(k, 903), n, 0.5, lo=lo * 3) * 0.2)
    zone = smoothstep(cluster_cut[0], cluster_cut[1], spectral(S(k, 904), n, 1.7, lo=cluster_lo))
    t = cut * (0.35 + 0.9 * zone)
    return np.clip((t - f) / 0.07, 0.0, 1.0) ** 0.7 * (zone > 0.02)


def islands(k, n, lo, cover, edge=0.02, warp_px=8.0):
    """Ragged islands (flakes, scale, lifted plates): a thresholded warped fBm covering about `cover`."""
    f = spectral(S(k, 911), n, 1.5, lo=lo)
    f = warp(f, S(k, 912), warp_px, lo=lo * 4, beta=1.0)
    f = norm01(f * 0.85 + spectral(S(k, 913), n, 0.7, lo=lo * 12) * 0.15)
    t = float(np.quantile(f, 1.0 - cover))
    return smoothstep(t - edge, t + edge, f), f - t


# ---------------------------------------------------------------------------------------------------------
# The sets. Each returns colour (linear RGB), roughness, metallic (arrays or scalars) and height in mm.
# Albedos stay in physically plausible ranges (checked by check_library.py): dielectrics 0.02..0.85
# linear, rust 0.02..0.35, metals 0.45..0.75.

def paint_gloss(n):
    """Fresh enamel or a good factory coat, as a 1970s works truck wore it: a satin coach enamel, not a car's
    deep gloss (the person, 0.18.0: "why is there such a metallic sheen to the surfaces?": at roughness 0.17
    every panel mirrored the sky like polished metal). The orange peel of a spray gun, a few dust nibs, the
    long ripple of pressed sheet steel under it. Near white: the material multiplies in the colour."""
    k = "paint_gloss"
    peel = spectral(S(k, 1), n, 1.1, lo=40, hi=160)
    ripple = spectral(S(k, 2), n, 2.2, lo=1, hi=4)
    tone = spectral(S(k, 3), n, 1.6, lo=2)
    rng = np.random.default_rng(S(k, 4))
    nib = (rng.random((n, n)) > 0.99997).astype(float)
    nib = np.clip(blur(nib, 1.6) * 60.0, 0, 1)
    h = 0.012 * (peel - 0.5) + 0.05 * (ripple - 0.5) + 0.008 * nib
    col = np.ones((n, n, 3)) * (0.86 + 0.04 * (tone - 0.5))[..., None]
    rough = 0.5 + 0.06 * tone + 0.03 * (peel - 0.5) + 0.25 * nib
    return col, rough, 0.0, h


def paint_old(n):
    """Years-old enamel: chalky and dull in blotches, the orange peel worn soft, fine crazing, a haze of
    fine scratches from washing and brushing past. Near white: the colour is multiplied in."""
    k = "paint_old"
    peel = spectral(S(k, 1), n, 1.1, lo=40, hi=120)
    blot = spectral(S(k, 2), n, 1.8, lo=2)
    fine = spectral(S(k, 3), n, 0.6, lo=120)
    f1, f2, _ = worley(S(k, 4), n, 46)
    craze = 1.0 - smoothstep(0.0, 0.035, f2 - f1)
    craze = warp(craze, S(k, 5), 3.0, lo=20) * smoothstep(0.45, 0.75, spectral(S(k, 6), n, 1.5, lo=2))
    scr = scatter_lines(S(k, 7), n, 260, 140, 0.15, 1.2, width_px=0.6) * smoothstep(0.5, 0.8, spectral(S(k, 8), n, 1.6, lo=3))
    h = 0.008 * (peel - 0.5) - 0.012 * craze - 0.006 * scr + 0.003 * (fine - 0.5)
    v = 0.84 - 0.06 * (blot - 0.5) - 0.03 * craze + 0.03 * (fine - 0.5)
    col = np.ones((n, n, 3)) * v[..., None]
    rough = np.clip(0.42 + 0.28 * blot + 0.12 * fine - 0.1 * scr, 0.3, 0.9)
    return col, rough, 0.0, h


def primer(n):
    """Spray primer (etch or red oxide; the colour is multiplied in): dead matt, a fine dry stipple, flatted
    in two directions with 320 paper where it was sanded."""
    k = "primer"
    stip = spectral(S(k, 1), n, 0.4, lo=150)
    soft = spectral(S(k, 2), n, 1.3, lo=6)
    sand = scatter_lines(S(k, 3), n, 900, 90, 0.6, 0.3, width_px=0.4) * 0.35 + \
        scatter_lines(S(k, 4), n, 900, 90, -0.9, 0.3, width_px=0.4) * 0.35
    sanded = smoothstep(0.45, 0.65, spectral(S(k, 5), n, 1.7, lo=2))
    h = 0.010 * (stip - 0.5) + 0.02 * (soft - 0.5) - 0.006 * np.clip(sand, 0, 1) * sanded
    v = 0.80 + 0.05 * (soft - 0.5) + 0.04 * (stip - 0.5) + 0.03 * sand * sanded
    col = np.ones((n, n, 3)) * v[..., None]
    rough = np.clip(0.78 + 0.08 * (stip - 0.5) - 0.12 * sand * sanded, 0.55, 0.92)
    return col, rough, 0.0, h


def steel_blasted(n):
    """Freshly blasted steel ("white metal"): a fine, even, matt peen, faintly warm grey, sparkling where
    the grit cut cleanest. What the sandblaster reveals."""
    k = "steel_blasted"
    peen = spectral(S(k, 1), n, 0.35, lo=90)
    dimp = 1.0 - worley(S(k, 2), n, 180)[0]
    cloud = spectral(S(k, 3), n, 1.7, lo=2)
    rng = np.random.default_rng(S(k, 4))
    sp = (rng.random((n, n)) > 0.993).astype(float)
    h = 0.018 * (peen - 0.5) + 0.012 * (dimp - 0.5) + 0.006 * (cloud - 0.5)
    base = rgb("#c9c6c1")
    col = base[None, None, :] * (0.92 + 0.12 * cloud + 0.06 * (peen - 0.5))[..., None]
    col = mix(col, rgb("#cfcdc9")[None, None, :] + 0 * col, sp * 0.8)
    rough = np.clip(0.60 + 0.08 * (peen - 0.5) - 0.06 * cloud - 0.3 * sp, 0.25, 0.8)
    return col, rough, 1.0, h


def steel_bare(n):
    """Steel rubbed bright where hands, boots, chains and tools wear it: brushed one way, scored across,
    darker and duller where it has sat a while."""
    k = "steel_bare"
    brush = spectral(S(k, 1), n, 0.9, lo=20, aniso=14.0, angle=0.0)
    scr = 0.7 * scatter_lines(S(k, 2), n, 500, 220, 0.05, 0.35, width_px=0.6) + \
        0.5 * scatter_lines(S(k, 3), n, 160, 100, 1.2, 1.8, width_px=0.5)
    dull = spectral(S(k, 4), n, 1.8, lo=2)
    h = 0.004 * (brush - 0.5) - 0.01 * np.clip(scr, 0, 1)
    base = rgb("#b7b5b1")
    col = base[None, None, :] * (0.88 + 0.1 * brush - 0.14 * dull + 0.08 * np.clip(scr, 0, 1))[..., None]
    rough = np.clip(0.28 + 0.22 * dull + 0.08 * (brush - 0.5) - 0.1 * np.clip(scr, 0, 1), 0.15, 0.6)
    return col, rough, 1.0, h


def steel_millscale(n):
    """Hot-rolled steel as it comes from the mill (chassis rails, brackets): blue-black scale, cloudy and
    blotched, cracked off in places to the grey steel under it."""
    k = "steel_millscale"
    cloud = spectral(S(k, 1), n, 1.7, lo=2)
    fine = spectral(S(k, 2), n, 0.8, lo=60)
    off, _ = islands(k, n, 5, 0.16, edge=0.015, warp_px=10.0)
    roll = spectral(S(k, 5), n, 1.2, lo=8, aniso=10.0, angle=0.0)
    h = 0.02 * (fine - 0.5) + 0.01 * (roll - 0.5) - 0.03 * off
    scale = mix(rgb("#3a3f45"), rgb("#55555a"), cloud)
    col = mix(scale * (0.85 + 0.25 * fine[..., None]), rgb("#b8b5b0")[None, None, :] + 0 * scale, off)
    metal = off   # the scale is an oxide (not a metal); bright steel where it has cracked off
    rough = np.clip(0.46 + 0.14 * cloud + 0.08 * fine - 0.05 * off, 0.3, 0.75)
    return col, rough, metal, h


def rust_light(n):
    """Flash rust and surface bloom: the thin orange-brown film bare steel takes within days, powdery,
    brighter where it is thin, browner where it has gathered."""
    k = "rust_light"
    a = spectral(S(k, 1), n, 1.6, lo=3)
    b = spectral(S(k, 2), n, 0.9, lo=40)
    spots = smoothstep(0.62, 0.8, spectral(S(k, 3), n, 1.0, lo=25))
    t = np.clip(a * 0.6 + b * 0.25 + spots * 0.3, 0, 1)
    col = mix(rgb("#8a5030"), rgb("#5e3019"), smoothstep(0.35, 0.8, t))
    col = mix(col, rgb("#4a2412"), spots * 0.6) * (0.85 + 0.3 * (b[..., None] - 0.5) + 0.15)
    h = 0.02 * (b - 0.5) + 0.03 * spots + 0.01 * (a - 0.5)
    rough = np.clip(0.82 + 0.1 * b, 0.7, 0.97)
    return col, rough, 0.0, h


def rust_heavy(n):
    """Old, thick rust: laminated scale lifting in plates with curled edges, blistered crust, pits eaten
    into the steel, deep brown to bright orange, near black in the cracks and pits."""
    k = "rust_heavy"
    base = spectral(S(k, 1), n, 1.8, lo=2)
    mid = spectral(S(k, 2), n, 1.25, lo=10)
    fine = spectral(S(k, 3), n, 0.7, lo=80)
    lift, dist = islands(k, n, 6, 0.42, edge=0.01, warp_px=14.0)      # plates of scale lifting off
    curl = smoothstep(0.06, 0.0, np.abs(dist)) * lift                     # their raised, curled rims
    f1, f2, _ = worley(S(k, 4), n, 20)
    crack = 1.0 - smoothstep(0.0, 0.025, warp(f2 - f1, S(k, 6), 12.0, lo=8))
    crack = crack * smoothstep(0.45, 0.7, spectral(S(k, 5), n, 1.4, lo=4)) * 0.8
    pits = pitfield(k, n, lo=40, cut=0.22)
    blis = smoothstep(0.55, 0.85, spectral(S(k, 9), n, 1.1, lo=14))
    h = (0.35 * (base - 0.5) + 0.25 * (mid - 0.5) + 0.12 * (fine - 0.5) + 0.3 * lift + 0.25 * curl
         + 0.2 * blis - 0.35 * crack - 0.6 * pits)
    t = np.clip(base * 0.5 + mid * 0.35 + fine * 0.15, 0, 1)
    col = mix(rgb("#7c4122"), rgb("#4f2511"), smoothstep(0.3, 0.6, t))
    col = mix(col, rgb("#341709"), smoothstep(0.5, 0.8, t))
    col = mix(col, rgb("#a8703f"), smoothstep(0.7, 1.0, fine) * smoothstep(0.4, 0.9, lift) * 0.6)  # dry ochre on top
    col = col * (0.62 + 0.55 * fine[..., None])
    col = mix(col, rgb("#150a05"), np.clip(crack * 0.8 + pits * 0.9, 0, 1))
    rough = np.clip(0.86 + 0.08 * fine - 0.08 * pits, 0.7, 0.98)
    return col, rough, 0.0, h


def steel_pitted(n):
    """Steel blasted out of old rust: bright peen, pocked with pits where the rust ate in, a little brown
    left deep in the worst of them. The 'beautiful surface being revealed' of the restoration clip."""
    k = "steel_pitted"
    c, r, _, h = steel_blasted(n)
    pits = np.clip(pitfield(k, n, lo=55, cut=0.36, cluster_cut=(0.3, 0.65)) + 0.8 * pitfield(k + "big", n, lo=18, cut=0.3, warp_px=5.0, cluster_cut=(0.45, 0.75)), 0, 1)
    h = h - 0.35 * pits
    resid = smoothstep(0.5, 0.9, pits) * 0.7
    c = mix(c * (1.0 - 0.25 * pits[..., None]), rgb("#4a2412")[None, None, :] + 0 * c, resid)
    metal = 1.0 - resid
    r = np.clip(r + 0.15 * pits, 0, 1)
    return c, r, metal, h


def weld_bead(n):
    """A MIG/stick weld run along the tile's U (it tiles end to end): the stacked ripples of the bead,
    straw to blue heat tint either side, a scatter of spatter, ground flat in the last third of the tile
    (a dressed weld). The bead sits in the middle 40% of V; the rest is the plate beside it, tinted."""
    k = "weld_bead"
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float64)
    v = (yy / n - 0.5) / 0.16                        # -1..1 across the bead's width
    wob = (spectral(S(k, 1), n, 2.0, lo=1, hi=6) - 0.5) * 0.25
    v = v + wob
    prof = np.clip(1.0 - v * v, 0.0, 1.0) ** 0.6     # the bead's crown
    ph = xx / n * 64.0 * 2 * np.pi + (v * v) * 2.2   # ripples curve back from the travel (chevrons)
    rip = 0.5 + 0.5 * np.cos(ph)
    rip = rip ** 3
    noise = spectral(S(k, 2), n, 0.8, lo=40)
    dressed = smoothstep(0.62, 0.68, xx / n) * smoothstep(1.0, 0.94, xx / n)
    bead = prof * (1.6 + 0.25 * rip + 0.1 * (noise - 0.5))
    bead = bead * (1.0 - 0.75 * dressed)
    rng = np.random.default_rng(S(k, 3))
    sp = (rng.random((n, n)) > 0.99975).astype(float) * (np.abs(v) > 1.1) * (np.abs(v) < 2.6)
    sp = np.clip(blur(sp, 1.3) * 22.0, 0, 1) ** 0.6
    plate = 0.01 * (noise - 0.5)
    h = np.maximum(bead, 0) + plate + 0.25 * sp
    # Heat tint: away from the bead edge, silver-grey -> straw -> brown -> purple -> blue -> scale.
    d = np.clip((np.abs(v) - 1.0) / 1.4, 0.0, 1.0)
    tint_cols = [rgb("#3e3a37"), rgb("#3a4050"), rgb("#4d4048"), rgb("#6e5a44"), rgb("#9c9278"), rgb("#9a9894")]
    stops = [0.0, 0.18, 0.32, 0.5, 0.72, 1.0]
    col = np.zeros((n, n, 3))
    for i in range(len(stops) - 1):
        kk = smoothstep(stops[i], stops[i + 1], d)
        if i == 0:
            col = mix(tint_cols[0][None, None, :] + 0 * col, tint_cols[1][None, None, :] + 0 * col, kk)
        else:
            col = mix(col, tint_cols[i + 1][None, None, :] + 0 * col, kk)
    on = prof > 0.02
    beadcol = mix(rgb("#8e8b85"), rgb("#bdbab4"), rip * 0.6 + 0.4 * noise)
    beadcol = mix(beadcol, rgb("#c8c5c0"), dressed)
    col = np.where(on[..., None], beadcol, col)
    col = mix(col, rgb("#2c2824"), sp)
    metal = np.where(on, 1.0, 0.3)   # heat tint is a thin oxide film
    rough = np.where(on, 0.42 + 0.2 * (1 - rip) - 0.15 * dressed, 0.5 + 0.1 * noise)
    return col, rough, metal, h


def grime(n):
    """Road grime and old oil: dark, greasy where it is thick (a little glossier), dry and dusty at its
    edges, in streaks and splashes. Laid in cavities, low down and behind wheels by the material."""
    k = "grime"
    a = spectral(S(k, 1), n, 1.5, lo=3)
    b = spectral(S(k, 2), n, 0.8, lo=50)
    oil = smoothstep(0.6, 0.8, spectral(S(k, 3), n, 1.4, lo=6))
    col = mix(rgb("#4d4438"), rgb("#1e1a16"), smoothstep(0.3, 0.8, a))
    col = mix(col, rgb("#0d0b09"), oil * 0.8) * (0.85 + 0.3 * (b[..., None] - 0.5) + 0.15)
    h = 0.04 * (a - 0.5) + 0.02 * (b - 0.5)
    rough = np.clip(0.88 - 0.5 * oil + 0.06 * b, 0.25, 0.97)
    return col, rough, 0.0, h


def mud_dust(n):
    """Dried mud and dust: pale, cracked into crazed plates where thick, a fine film where thin."""
    k = "mud_dust"
    a = spectral(S(k, 1), n, 1.4, lo=4)
    f1, f2, cv = worley(S(k, 2), n, 30)
    crack = 1.0 - smoothstep(0.0, 0.05, warp(f2 - f1, S(k, 3), 3.0, lo=20))
    fine = spectral(S(k, 4), n, 0.6, lo=100)
    thick = smoothstep(0.45, 0.75, a)
    h = 0.4 * thick + 0.05 * (fine - 0.5) - 0.25 * crack * thick + 0.05 * (cv - 0.5) * thick
    col = mix(rgb("#6e604c"), rgb("#43382c"), smoothstep(0.3, 0.9, a)) * (0.9 + 0.2 * fine[..., None])
    col = mix(col, rgb("#2f281f"), crack * thick * 0.7)
    rough = np.clip(0.93 + 0.04 * fine, 0.85, 1.0)
    return col, rough, 0.0, h


def rubber_worn(n):
    """Old rubber (tyres, pedals, seals): never quite black, a brown perished bloom, fine crazing in the
    sun-side, scuffed matt with a faint sheen where it flexes."""
    k = "rubber_worn"
    a = spectral(S(k, 1), n, 1.6, lo=3)
    fine = spectral(S(k, 2), n, 0.7, lo=90)
    f1, f2, _ = worley(S(k, 3), n, 80)
    craze = (1.0 - smoothstep(0.0, 0.04, f2 - f1)) * smoothstep(0.5, 0.8, a)
    h = 0.02 * (fine - 0.5) - 0.03 * craze + 0.02 * (a - 0.5)
    col = mix(rgb("#262422"), rgb("#3b342e"), a) * (0.9 + 0.2 * fine[..., None])
    col = mix(col, rgb("#121110"), craze)
    rough = np.clip(0.72 + 0.12 * a + 0.06 * fine, 0.5, 0.95)
    return col, rough, 0.0, h


def wood_weathered(n):
    """Weathered planks (bed floors, dropsides): four planks across the 60 cm tile (15 cm each, grain along
    U), each its own board: its own tone and its own flat-sawn grain (arched "cathedral" rings, the hard late
    wood standing proud where the soft early wood has worn away), silvered by the sun, brown down in the
    grain, checked along it, dark open seams between the boards, a pair of rusty nails at each board's end
    with their stain bled into the wood."""
    k = "wood_weathered"
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float64)
    P = 4                                            # planks across the tile
    pw = n / P
    pid = np.floor(yy / pw).astype(int) % P
    py = (yy % pw) / pw                              # 0..1 across this plank
    rng = np.random.default_rng(S(k, 1))
    tone = rng.random(P)
    arch = rng.random(P) * 0.6 + 0.2                 # how strongly each board's rings arch
    phase = rng.random(P) * 10.0
    freq = rng.integers(9, 15, P)
    wob = (spectral(S(k, 2), n, 1.9, lo=1, aniso=10.0) - 0.5) * 0.6
    # Flat-sawn grain: ring "distance" across the board, arched along it (periodic in U, so it tiles).
    arc = arch[pid] * (np.cos(2 * np.pi * xx / n * 1.0 + phase[pid]) * 0.5 + 0.5)
    ring_d = (np.abs(py - 0.5) * 2.0 + arc + wob) * freq[pid] + phase[pid]
    ring = ring_d - np.floor(ring_d)                 # 0 early wood .. 1 late wood, then a sharp step
    late = smoothstep(0.62, 0.9, ring) * (1.0 - smoothstep(0.95, 1.0, ring))
    fibre = spectral(S(k, 3), n, 0.7, lo=30, aniso=35.0, angle=0.0)
    fine = spectral(S(k, 4), n, 0.5, lo=120, aniso=12.0, angle=0.0)
    silver = smoothstep(0.25, 0.75, spectral(S(k, 5), n, 1.6, lo=2) * 0.7 + tone[pid] * 0.3)
    check = smoothstep(0.86, 0.96, spectral(S(k, 6), n, 0.9, lo=8, aniso=45.0, angle=0.0)) * (0.3 + 0.7 * late)
    seam = 1.0 - smoothstep(0.0, 0.012, np.minimum(py, 1.0 - py))      # the gap between boards (~2 mm)
    edge_wear = smoothstep(0.06, 0.0, np.minimum(py, 1.0 - py)) * 0.5   # rounded, worn board edges
    # Nails: two per board near the tile's start (a board's end over a bearer), with rust bled along the grain.
    nail = np.zeros((n, n))
    stain = np.zeros((n, n))
    for p in range(P):
        for f in (0.28, 0.72):
            nx, ny = 0.035 * n, (p + f) * pw
            dx = (xx - nx + n / 2) % n - n / 2
            dy = yy - ny
            r = np.sqrt(dx * dx + dy * dy)
            nail = np.maximum(nail, smoothstep(5.0, 3.5, r))
            stain = np.maximum(stain, np.exp(-np.square(dx / 30.0) - np.square(dy / 9.0)) * (0.6 + 0.4 * fibre))
    h = (0.35 * late - 0.12 * (1 - late) + 0.06 * (fibre - 0.5) + 0.03 * (fine - 0.5) - 0.5 * check
         - 1.2 * seam - 0.4 * edge_wear + 0.1 * nail)
    brown = mix(rgb("#6e5236"), rgb("#3b2a1b"), 1 - late) * (0.8 + 0.4 * tone[pid])[..., None]
    grey = mix(rgb("#9a958c"), rgb("#6a645b"), 1 - late)
    col = mix(brown, grey, silver * (0.35 + 0.65 * late))
    col = col * (0.82 + 0.25 * fibre[..., None] + 0.1 * (fine[..., None] - 0.5))
    col = mix(col, rgb("#5a2e14"), np.clip(stain, 0, 1) * 0.55)
    col = mix(col, rgb("#1a120b"), np.clip(check * 0.9 + seam, 0, 1))
    col = mix(col, rgb("#3a3430"), nail)
    rough = np.clip(0.8 + 0.1 * fibre - 0.15 * nail, 0.55, 0.97)
    metal = nail * 0.6
    return col, rough, metal, h


def canvas_weave(n):
    """Heavy cotton duck (tilts, seat covers): a plain weave of 3.2 mm threads, faded olive-khaki (the
    colour is multiplied in, so this is near white with the weave's shading), fuzzy and matt."""
    k = "canvas_weave"
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float64)
    T = 64.0                                        # threads per tile: a 20 cm tile -> 3.1 mm threads
    u = xx / n * T
    v = yy / n * T
    rng = np.random.default_rng(S(k, 3))
    tu = rng.random(int(T)) * 0.5 + 0.75                  # each thread its own thickness (slubs)
    tv = rng.random(int(T)) * 0.5 + 0.75
    warpth = (0.5 + 0.5 * np.cos(2 * np.pi * u)) * tu[np.floor(u).astype(int) % int(T)]
    weft = (0.5 + 0.5 * np.cos(2 * np.pi * v)) * tv[np.floor(v).astype(int) % int(T)]
    over = (np.floor(u) + np.floor(v)) % 2
    under = 0.5 + 0.5 * np.sin(np.pi * (u % 1.0)) * 0 + 0.5 * np.cos(np.pi * 2 * (v % 1.0)) * 0
    h1 = warpth * (0.6 + 0.4 * np.sin(np.pi * (v % 1.0)))
    h2 = weft * (0.6 + 0.4 * np.sin(np.pi * (u % 1.0)))
    hw = np.where(over > 0, np.maximum(h1, h2 * 0.7), np.maximum(h2, h1 * 0.7)) + under * 0
    fuzz = spectral(S(k, 1), n, 0.4, lo=200)
    crease = spectral(S(k, 2), n, 1.9, lo=2)
    h = 0.35 * hw + 0.03 * (fuzz - 0.5) + 0.6 * (crease - 0.5)
    v_ = 0.78 + 0.1 * (hw - 0.5) + 0.06 * (fuzz - 0.5) - 0.06 * (crease - 0.5)
    col = np.ones((n, n, 3)) * v_[..., None]
    rough = np.clip(0.9 + 0.05 * fuzz, 0.8, 1.0)
    return col, rough, 0.0, h


def glass_dirt(n):
    """The film on old glass: road film in patches, wiper arcs, fine scratches. Colour is the film's (the
    glass material lays it on top), roughness is the film's, height is the film's thickness (0 clean)."""
    k = "glass_dirt"
    a = smoothstep(0.45, 0.85, spectral(S(k, 1), n, 1.6, lo=2))
    spots = smoothstep(0.7, 0.9, spectral(S(k, 2), n, 0.9, lo=40)) * 0.5
    scr = scatter_lines(S(k, 3), n, 600, 200, 0.0, 3.14, width_px=0.5)
    film = np.clip(a * 0.7 + spots, 0, 1)
    col = mix(rgb("#3a362f"), rgb("#7d7466"), spots) * np.ones((n, n, 1))
    h = 0.01 * film - 0.003 * scr
    rough = np.clip(0.05 + 0.6 * film + 0.2 * scr, 0.02, 0.9)
    return col, rough, 0.0, h


# ---------------------------------------------------------------------------------------------------------
# Masks: what ages a painted panel. All 0..1, tile like the sets (the material tiles them every 60 cm).

def masks_wear(n):
    """R paint loss: chips with ragged edges, graded so a low cut takes the topcoat only (primer shows),
    deeper cuts reach steel; G scratches (keys, branches, cargo); B streaks running down V (rain, rust
    runs); A blisters (rust lifting the paint from under)."""
    k = "masks_wear"
    chip = spectral(S(k, 1), n, 1.55, lo=3)
    chip = warp(chip, S(k, 2), 10.0, lo=12, beta=1.2)
    chip = norm01(chip * 0.85 + spectral(S(k, 3), n, 0.8, lo=60) * 0.15)
    scr = np.clip(scatter_lines(S(k, 4), n, 70, 260, 0.3, 1.4, width_px=0.8)
                  + scatter_lines(S(k, 5), n, 25, 420, -0.2, 0.4, width_px=1.2), 0, 1)
    streak = spectral(S(k, 6), n, 1.1, lo=6, aniso=18.0, angle=0.0)
    streak = norm01(streak * 0.8 + spectral(S(k, 7), n, 1.6, lo=2) * 0.2)
    # Blisters: irregular bubbles in clusters (rust working under sound paint), of every size.
    blis = pitfield(k + "blis", n, lo=30, cut=0.3, cluster_lo=4, cluster_cut=(0.5, 0.8), warp_px=5.0)
    return np.stack([chip, scr, streak, norm01(blis)], axis=-1)


def masks_age(n):
    """R chalking (where old paint fades first), G crazing, B pits, A perforation: the lace of rust-through,
    ragged holes clustered in rings (cut at a level by the material; low values go first)."""
    k = "masks_age"
    chalk = spectral(S(k, 1), n, 1.8, lo=2)
    f1, f2, _ = worley(S(k, 2), n, 50)
    craze = 1.0 - smoothstep(0.0, 0.04, warp(f2 - f1, S(k, 3), 2.5, lo=24))
    pits = pitfield(k, n, lo=50, cut=0.25, cluster_cut=(0.2, 0.6))
    lace = spectral(S(k, 5), n, 1.3, lo=3)
    lace = warp(lace, S(k, 6), 8.0, lo=20, beta=1.1)
    lace = norm01(lace * 0.8 + spectral(S(k, 7), n, 0.7, lo=60) * 0.2)
    return np.stack([chalk, craze, pits, 1.0 - lace], axis=-1)


# name: (function, tile cm, tint (colour multiplied in by the material), what it is for)
SETS = {
    "paint_gloss": (paint_gloss, 40, True, "fresh or well-kept enamel topcoat"),
    "paint_old": (paint_old, 40, True, "years-old enamel: chalky, crazed, scratched"),
    "primer": (primer, 30, True, "spray primer, red oxide or grey etch"),
    "steel_blasted": (steel_blasted, 12, False, "freshly blasted bare steel"),
    "steel_pitted": (steel_pitted, 20, False, "steel blasted out of heavy rust, pitted"),
    "steel_bare": (steel_bare, 30, False, "steel rubbed bright by wear"),
    "steel_millscale": (steel_millscale, 40, False, "hot-rolled steel with its mill scale (frames, brackets)"),
    "rust_light": (rust_light, 25, False, "flash rust and surface bloom"),
    "rust_heavy": (rust_heavy, 30, False, "thick laminated rust scale with pits"),
    "weld_bead": (weld_bead, 10, False, "a weld run along U with heat tint and spatter (tiles end to end)"),
    "grime": (grime, 50, False, "road grime and old oil"),
    "mud_dust": (mud_dust, 40, False, "dried mud and dust"),
    "rubber_worn": (rubber_worn, 20, False, "old rubber: tyres, pedals, seals"),
    "wood_weathered": (wood_weathered, 60, False, "weathered planks, grain along U"),
    "canvas_weave": (canvas_weave, 20, True, "cotton duck canvas, plain weave"),
    "glass_dirt": (glass_dirt, 50, False, "road film and scratches laid over glass"),
}
MASKS = {
    "masks_wear": (masks_wear, 60, "R paint loss, G scratches, B streaks (down V), A blisters"),
    "masks_age": (masks_age, 60, "R chalking, G crazing, B pits, A perforation (low first)"),
}


def png(a, mode):
    a8 = np.round(np.clip(a, 0, 1) * 255).astype(np.uint8)
    buf = io.BytesIO()
    Image.fromarray(a8, mode).save(buf, "PNG", optimize=False, compress_level=9)
    return buf.getvalue()


def build_set(name, n):
    fn, tile_cm, tint, what = SETS[name]
    col, rough, metal, h = fn(n)
    rough = np.broadcast_to(np.asarray(rough, dtype=np.float64), (n, n))
    metal = np.broadcast_to(np.asarray(metal, dtype=np.float64), (n, n))
    tile_mm = tile_cm * 10.0
    lo, hi = float(h.min()), float(h.max())
    ao = cavity_ao(h, tile_mm)
    files = {
        name + "_C.png": png(to_srgb(col), "RGB"),
        name + "_N.png": png(normal_dx(h, tile_mm), "RGB"),
        name + "_ARMH.png": png(np.stack([ao, rough, metal, (h - lo) / max(hi - lo, 1e-9)], axis=-1), "RGBA"),
    }
    meta = {"tile_cm": tile_cm, "height_mm": [round(lo, 4), round(hi, 4)], "tint": tint, "what": what,
            "files": {"color": name + "_C.png", "normal": name + "_N.png", "armh": name + "_ARMH.png"}}
    return files, meta


def build_mask(name, n):
    fn, tile_cm, what = MASKS[name]
    m = fn(n)
    return {name + "_M.png": png(m, "RGBA")}, {"tile_cm": tile_cm, "what": what, "files": {"mask": name + "_M.png"}}


def build(only=None, n=N):
    files, lib = {}, {"size": n, "normal": "DirectX (Unreal): green points down the texture",
                      "armh": "R ambient occlusion, G roughness, B metallic, A height (0..1 over height_mm)",
                      "sets": {}, "masks": {}}
    for name in SETS:
        if only and name not in only:
            continue
        f, meta = build_set(name, n)
        files.update(f)
        lib["sets"][name] = meta
    for name in MASKS:
        if only and name not in only:
            continue
        f, meta = build_mask(name, n)
        files.update(f)
        lib["masks"][name] = meta
    if not only:
        # A tiny black linear texture: what a part's wear map and work map default to (no wear, no work).
        files["none_M.png"] = png(np.zeros((8, 8, 4)), "RGBA")
        files["library.json"] = (json.dumps(lib, indent=1, sort_keys=True) + "\n").encode()
    return files


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--only", default="")
    ap.add_argument("--out", default=OUT)
    a = ap.parse_args()
    only = set(x for x in a.only.split(",") if x)
    files = build(only or None)
    if a.check:
        # Pixel for pixel, give or take one level on a few texels (another numpy's FFT can round differently).
        bad = []
        for name, data in files.items():
            path = os.path.join(a.out, name)
            if not os.path.exists(path):
                bad.append(name + " (missing)")
                continue
            have = open(path, "rb").read()
            if have == data:
                continue
            if not name.endswith(".png"):
                bad.append(name)
                continue
            x = np.asarray(Image.open(io.BytesIO(have))).astype(int)
            y = np.asarray(Image.open(io.BytesIO(data))).astype(int)
            if x.shape != y.shape or np.abs(x - y).max() > 1 or np.mean(x != y) > 0.002:
                bad.append(name)
        if bad:
            print("make_library: FAIL, not as this script writes them (run it and commit): " + ", ".join(bad))
            sys.exit(1)
        print("make_library: PASS (%d files)" % len(files))
        return
    os.makedirs(a.out, exist_ok=True)
    for name, data in files.items():
        with open(os.path.join(a.out, name), "wb") as f:
            f.write(data)
    print("make_library: wrote %d files to %s" % (len(files), a.out))


if __name__ == "__main__":
    main()
