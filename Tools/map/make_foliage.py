#!/usr/bin/env python3
"""The estate's ground plants: what grows on every 2 m of the hill, for the game to plant around the
camera as it goes (Source/DeadIron/Map/DIFoliageCover, from Source/DeadIron/Sim/Foliage/GroundCover).

    python3 -I Tools/map/make_foliage.py               the cover map and the new plant meshes (about a minute)
    python3 -I Tools/map/make_foliage.py --meshes-only just the meshes

Torque-shed-ue planted its moor once, along one road, into a file of every plant (Tools/make_foliage.py,
copied to Tools/env/torque_shed/make_foliage.py). A 10 km open estate would need hundreds of millions,
so here the plan is split: this tool decides WHAT grows WHERE (a plant community and a density for each
point of the 2 m grid, from the ground's class, softness, slope, height, the burns, the ways, the
canopy over it and big soft noise patches), and the game scatters the plants themselves near the
camera on fixed lattices with stable hashes, so every player sees the same plant in the same place
and nothing is stored per plant. The communities, layers and species are in foliage.json.

The meshes: torque-shed-ue's moor plants (Data/Env/TorqueShed/Foliage, made by its make_foliage.py:
sward carpets, bent and fescue tufts, purple moor grass tussocks, mat grass, soft rush, ling, sphagnum,
bracken) and three new ones made here for a Kintyre hill estate, into Data/Maps/Estate/Foliage/Meshes:

    cottongrass  hare's-tail cotton grass on the bog: a tussock of fine leaves and white heads
    fern         lady and male fern in the woods, by the burns and along the forest rides
    brash        the felled plantations' brash: dead spruce branches lying in rows, rust-brown needles

Writes Data/Maps/Estate/Foliage/:
    foliage.json          layers, species, communities (the game reads it; see GroundCover.h)
    c_<i>_<j>.bin         1 km chunk (i, j) of the cover map, format DIC1:
                              "DIC1", u16 cols, u16 rows (501 x 501, edges shared, as Ground/g_<i>_<j>.bin),
                              then two planes, each u32 byte length + runs of (u8 count - 1, u8 value),
                              row by row from the north-west: the community, then the density (0..255)
    Meshes/<name>.glb     the new meshes (metres, y up, base at the origin; vertex colour and UVs as
                          torque-shed's plants, which M_Foliage reads)
    build/map/preview/cover.png

Numpy only (Pillow for the picture). Deterministic.
"""
import argparse, json, math, os, struct, sys, time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "Tools", "env", "torque_shed"))
import foliage_land as FL   # noqa: E402
import ground_types as GT   # noqa: E402

OUT = os.path.join(FL.ESTATE, "Foliage")
MESHES = os.path.join(OUT, "Meshes")
TS_FOLIAGE = "Data/Env/TorqueShed/Foliage"
PREVIEW = os.path.join(REPO, "build", "map", "preview")


# --- New plants ------------------------------------------------------------------------------------

_TSF = None


def _ts():
    """torque-shed-ue's make_foliage (Tools/env/torque_shed/make_foliage.py: its builders), loaded by path
    (this file has the same name)."""
    global _TSF
    if _TSF is None:
        import importlib.util
        spec = importlib.util.spec_from_file_location(
            "ts_make_foliage", os.path.join(REPO, "Tools", "env", "torque_shed", "make_foliage.py"))
        _TSF = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(_TSF)
    return _TSF


def cottongrass(seed):
    """Hare's-tail cotton grass: a dense tussock of fine, wiry, dark leaves, and stalks with white
    fluffy heads standing out of it (late summer: some heads gone brown)."""
    T = _ts()
    rng = np.random.default_rng(seed)
    M = T.Mesh()
    n = 140
    base, a, rr = T.disk(rng, n, 0.09)
    lean = (rr / 0.09) * rng.uniform(0.3, 0.9, n) + 0.05
    cb = T.mixcol(rng, n, [(58, 74, 34), (70, 80, 40), (96, 88, 56)], [3, 2, 1])
    ct = T.mixcol(rng, n, [(110, 104, 62), (140, 120, 80)], [2, 1])
    T.ribbons(M, base, a + rng.normal(0, 0.4, n), rng.uniform(0.14, 0.32, n), rng.uniform(0.0015, 0.003, n), lean,
              rng.uniform(0.3, 1.1, n), cb * 0.8, ct, np.full(n, 0.25) + 0.3 * rr / 0.09, 4, rng=rng, twist=rng.normal(0, 0.4, n))
    heads = int(rng.integers(9, 16))
    hb, _, _ = T.disk(rng, heads, 0.07)
    hgt = rng.uniform(0.28, 0.48, heads)
    k = 5
    t = np.linspace(0, 1, k)
    bend = rng.normal(0, 0.06, (heads, 2))
    pts = np.stack([hb[:, None, 0] + bend[:, None, 0] * t[None] ** 2 * hgt[:, None], hgt[:, None] * t[None],
                    hb[:, None, 2] + bend[:, None, 1] * t[None] ** 2 * hgt[:, None]], -1)
    T.tubes(M, pts, np.full((heads, k), 0.0011), np.broadcast_to(T.lin((84, 92, 50)), (heads, k, 3)),
            np.linspace(0.4, 0.9, k)[None].repeat(heads, 0), sides=3, rng=rng)
    for h_ in range(heads):
        top = pts[h_, -1]
        m = 46
        d = T.normalize(rng.normal(0, 1, (m, 3)) + np.array([0, 0.3, 0]))
        cen = top + d * rng.uniform(0.004, 0.014, (m, 1)) + np.array([0, 0.012, 0])
        brown = rng.uniform() < 0.25
        col = T.lin((196, 178, 140) if brown else (236, 234, 226)) * rng.uniform(0.9, 1.05, (m, 1))
        T.leaves(M, cen, d, np.full(m, rng.uniform(0.016, 0.024)), np.full(m, 0.004), col, np.full(m, 1.0),
                 np.full(m, hgt[h_]), rng)
    return M


def fern(seed, autumn=0.0):
    """Lady and male fern: a shuttlecock of fronds from one crown, each a stalk rising then arching
    out, its blade of paired pinnae, longest in the middle."""
    T = _ts()
    rng = np.random.default_rng(seed)
    M = T.Mesh()
    nf = int(rng.integers(6, 11))
    for f in range(nf):
        a = 2 * math.pi * f / nf + rng.normal(0, 0.25)
        d = np.array([math.cos(a), 0, math.sin(a)])
        L = rng.uniform(0.45, 0.85)
        turn = rng.uniform() < autumn
        colf = T.lin((132, 96, 46)) if turn else T.lin((72, 104, 40)) * rng.uniform(0.85, 1.12)
        k = 8
        t = np.linspace(0, 1, k)
        ang = rng.uniform(0.35, 0.6) + 1.05 * t ** 1.8     # from upright, out and over
        seg = L / (k - 1)
        horiz = np.concatenate([[0], np.cumsum(np.sin(ang[1:]) * seg)]); vert = np.concatenate([[0], np.cumsum(np.cos(ang[1:]) * seg)])
        rach = d[None] * (0.02 + horiz[:, None]) + np.array([0, 1.0, 0]) * vert[:, None]
        T.tubes(M, rach[None], np.linspace(0.003, 0.001, k)[None], np.broadcast_to(colf * 0.6, (1, k, 3)),
                np.linspace(0.3, 0.9, k)[None], sides=3, rng=rng)
        npin = 16
        for j in range(npin):
            u = 0.18 + 0.8 * j / (npin - 1)
            p = np.array([np.interp(u, t, rach[:, q]) for q in range(3)])
            tang = T.normalize(np.array([np.interp(min(u + 0.02, 1), t, rach[:, q]) for q in range(3)]) - p)
            side = T.normalize(np.cross(tang, np.array([0, 1.0, 0])))
            length = (0.13 * math.sin(math.pi * min(1.0, (u - 0.1) / 0.95)) + 0.015) * L / 0.65
            for sgn in (-1, 1):
                sd = side * sgn + tang * 0.35
                T.ribbons(M, p[None], np.array([math.atan2(sd[2], sd[0])]), np.array([length]),
                          np.array([length * 0.32]), np.array([1.3]), np.array([0.25]),
                          (colf * 0.8)[None], (colf * 1.05)[None], np.array([0.55]), 3, taper=0.5,
                          up_normal=1.0, round_=0.0, rng=rng)
    return M


def brash(seed):
    """Brash from a felled spruce plantation: dead branches and tops lying across each other in a
    low, untidy heap a couple of metres long, grey wood and a few clumps of rust-brown dead needles."""
    T = _ts()
    rng = np.random.default_rng(seed)
    M = T.Mesh()
    nb = int(rng.integers(14, 22))
    k = 6
    for b in range(nb):
        a = rng.normal(0, 0.35) + (math.pi / 2 if rng.uniform() < 0.25 else 0)   # mostly along the row
        d = np.array([math.cos(a), 0, math.sin(a)])
        L = rng.uniform(0.8, 2.2)
        c = np.array([rng.normal(0, 0.5), 0, rng.normal(0, 0.25)])
        t = np.linspace(-0.5, 0.5, k)
        lift = rng.uniform(0.02, 0.28) * (1 - (2 * t) ** 2) + rng.uniform(0.0, 0.12)
        pts = c[None] + d[None] * (t[:, None] * L) + np.array([0, 1.0, 0]) * lift[:, None]
        pts[:, [0, 2]] += rng.normal(0, 0.03, (k, 2))
        r = np.linspace(rng.uniform(0.012, 0.035), 0.004, k)
        wood = T.lin((112, 104, 92)) * rng.uniform(0.75, 1.1)
        T.tubes(M, pts[None], r[None], np.broadcast_to(wood, (1, k, 3)), np.full((1, k), 0.45), sides=4,
                flex=np.zeros(1), rng=rng)
        # Side twigs, some with dead needles.
        for s in range(int(rng.integers(3, 7))):
            u = rng.uniform(0.1, 0.9)
            p = np.array([np.interp(u, np.linspace(0, 1, k), pts[:, q]) for q in range(3)])
            sd = T.normalize(np.cross(d, np.array([0, 1.0, 0])) * rng.choice([-1, 1]) + d * rng.normal(0, 0.4) + np.array([0, rng.uniform(-0.2, 0.5), 0]))
            q = np.stack([p, p + sd * 0.12, p + sd * rng.uniform(0.2, 0.35)])
            T.tubes(M, q[None], np.array([[0.006, 0.004, 0.002]]), np.broadcast_to(wood, (1, 3, 3)), np.full((1, 3), 0.5),
                    sides=3, flex=np.zeros(1), rng=rng)
            if rng.uniform() < 0.45:
                m = 60
                cen = q[1] + rng.normal(0, 0.05, (m, 3)) * np.array([1, 0.5, 1])
                dd = T.normalize(rng.normal(0, 1, (m, 3)))
                col = T.lin((136, 82, 44)) * rng.uniform(0.75, 1.1, (m, 1))
                T.leaves(M, cen, dd, np.full(m, 0.022), np.full(m, 0.003), col, np.full(m, 0.6), np.zeros(m), rng)
    return M


# --- Small detail (environment plan E2, 18 Dec 2026): what lies on the ground between the plants ---------

def _lump(M, T, rng, c, r, col, k=2, ao=0.55, squash=0.6):
    """A rounded, knobbly lump (a pebble, a pellet): an icosphere k times subdivided, pushed in and out."""
    t = (1 + 5 ** 0.5) / 2
    V = [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t), (0, 1, -t),
         (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]
    F = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6),
         (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    V = [np.array(v, float) / np.linalg.norm(v) for v in V]
    for _ in range(k):
        mid = {}
        def m(a, b):
            key = (min(a, b), max(a, b))
            if key not in mid:
                v = V[a] + V[b]; V.append(v / np.linalg.norm(v)); mid[key] = len(V) - 1
            return mid[key]
        F = [f for a, b, c_ in F for f in ((a, m(a, b), m(a, c_)), (b, m(b, c_), m(a, b)), (c_, m(a, c_), m(b, c_)), (m(a, b), m(b, c_), m(a, c_)))]
    P = np.array(V)
    bump = 1 + rng.normal(0, 0.09, len(P))
    stretch = np.array([rng.uniform(0.8, 1.3), squash * rng.uniform(0.8, 1.1), rng.uniform(0.7, 1.1)])
    N = P.copy()
    P = P * bump[:, None] * stretch * r
    P[:, 1] = np.maximum(P[:, 1], -0.25 * r)          # sat in the ground, flat below
    P = P + c
    shade = np.clip(0.75 + 0.25 * N[:, 1:2], 0, 1) * rng.uniform(0.92, 1.06, (len(P), 1))
    C = np.concatenate([np.clip(col[None] * shade, 0, 1), np.clip(ao + (1 - ao) * (N[:, 1:2] * 0.5 + 0.5), 0, 1)], 1)
    UV = np.stack([np.arctan2(N[:, 2], N[:, 0]) / (2 * math.pi) + 0.5, N[:, 1] * 0.5 + 0.5], 1) * r * 6
    M.add(P, N, UV, C, np.array(F)[:, ::-1])


def pebbles(seed, n=(4, 9), size=(0.015, 0.07), cols=((118, 116, 110), (96, 94, 90), (132, 126, 112), (84, 86, 80))):
    """A few loose stones half sunk in the turf: grey schist and quartz, some with lichen's paler crust."""
    T = _ts()
    rng = np.random.default_rng(seed)
    M = T.Mesh()
    for _ in range(int(rng.integers(*n))):
        c = np.array([rng.normal(0, 0.18), 0, rng.normal(0, 0.18)])
        r = rng.uniform(*size)
        col = T.lin(cols[int(rng.integers(len(cols)))]) * rng.uniform(0.85, 1.1)
        if rng.uniform() < 0.12:
            col = T.lin((176, 172, 160))                 # quartz
        _lump(M, T, rng, c + np.array([0, r * 0.2, 0]), r, col, squash=rng.uniform(0.45, 0.75))
    return M


def dung(seed):
    """Sheep droppings on the grazing: a little scatter of dark pellets, some old and paler."""
    T = _ts()
    rng = np.random.default_rng(seed)
    M = T.Mesh()
    old = rng.uniform() < 0.4
    for _ in range(int(rng.integers(10, 22))):
        c = np.array([rng.normal(0, 0.05), 0.004, rng.normal(0, 0.05)])
        col = T.lin((92, 80, 60) if old else (40, 34, 26)) * rng.uniform(0.85, 1.15)
        _lump(M, T, rng, c, rng.uniform(0.005, 0.008), col, k=1, ao=0.6, squash=0.85)
    return M


def twigs(seed, n=(6, 14), wood=(104, 92, 76)):
    """Fallen twigs and small sticks, grey-brown, lying across each other in the litter."""
    T = _ts()
    rng = np.random.default_rng(seed)
    M = T.Mesh()
    k = 4
    for _ in range(int(rng.integers(*n))):
        a = rng.uniform(0, 2 * math.pi)
        d = np.array([math.cos(a), 0, math.sin(a)])
        L = rng.uniform(0.12, 0.55)
        c = np.array([rng.normal(0, 0.2), 0, rng.normal(0, 0.2)])
        t = np.linspace(-0.5, 0.5, k)
        pts = c[None] + d[None] * (t[:, None] * L) + np.array([0, 1.0, 0]) * (0.004 + rng.uniform(0, 0.012) * (1 - (2 * t) ** 2))[:, None]
        pts[:, [0, 2]] += rng.normal(0, 0.008, (k, 2))
        r0 = rng.uniform(0.0025, 0.008)
        col = T.lin(wood) * rng.uniform(0.7, 1.15)
        T.tubes(M, pts[None], np.linspace(r0, r0 * 0.5, k)[None], np.broadcast_to(col, (1, k, 3)), np.full((1, k), 0.5),
                sides=3, flex=np.zeros(1), rng=rng)
    return M


def cones(seed):
    """Sitka spruce cones under the plantation: pale brown, a finger long, a few lying together."""
    T = _ts()
    rng = np.random.default_rng(seed)
    M = T.Mesh()
    for _ in range(int(rng.integers(2, 6))):
        a = rng.uniform(0, 2 * math.pi)
        d = np.array([math.cos(a), 0.05, math.sin(a)])
        L = rng.uniform(0.06, 0.09)
        c = np.array([rng.normal(0, 0.12), 0.012, rng.normal(0, 0.12)])
        col = T.lin((150, 112, 72)) * rng.uniform(0.8, 1.1)
        side = T.normalize(np.cross(d, np.array([0, 1.0, 0])))
        up = np.cross(side, d)
        for j in range(26):                               # its scales, round the axis in a spiral
            u = j / 25
            th = j * 2.4
            rad = 0.013 * math.sin(math.pi * (0.15 + 0.8 * u))
            p = c + d * (u - 0.5) * L + (side * math.cos(th) + up * math.sin(th)) * rad
            out = T.normalize(side * math.cos(th) + up * math.sin(th) + d * 0.5)
            T.leaves(M, p[None], out[None], np.array([0.011]), np.array([0.009]), col[None], np.array([0.5]),
                     np.zeros(1), rng)
    return M


def flowers(seed, kind):
    """Small hill flowers on fine stems: tormentil (four yellow petals, in the grass and heath), bog asphodel
    (yellow spikes in the bog), devil's-bit (blue-mauve heads in damp grass) or spear thistle (pasture)."""
    T = _ts()
    rng = np.random.default_rng(seed)
    M = T.Mesh()
    spec = {"tormentil": ((236, 200, 40), 0.06, 0.14, 4, 0.009, 7),
            "asphodel": ((226, 170, 40), 0.12, 0.22, 10, 0.006, 6),
            "devilsbit": ((130, 104, 168), 0.18, 0.4, 14, 0.006, 5),
            "thistle": ((150, 70, 140), 0.35, 0.7, 18, 0.011, 3)}[kind]
    col, h0, h1, petals, plen, n = spec
    stem = T.lin((70, 92, 42))
    for _ in range(int(rng.integers(max(1, n - 2), n + 1))):
        b = np.array([rng.normal(0, 0.06), 0, rng.normal(0, 0.06)])
        h = rng.uniform(h0, h1)
        k = 4
        t = np.linspace(0, 1, k)
        lean = rng.normal(0, 0.15, 2) * h
        pts = np.stack([b[0] + lean[0] * t ** 2, h * t, b[2] + lean[1] * t ** 2], -1)
        T.tubes(M, pts[None], np.full((1, k), 0.0012 if kind != "thistle" else 0.004), np.broadcast_to(stem, (1, k, 3)),
                np.linspace(0.4, 0.9, k)[None], sides=3, rng=rng)
        top = pts[-1]
        if kind == "thistle":                             # its spiny leaves low on the stem
            for _ in range(5):
                a = rng.uniform(0, 2 * math.pi)
                T.ribbons(M, b[None], np.array([a]), np.array([rng.uniform(0.12, 0.2)]), np.array([0.03]), np.array([1.2]),
                          np.array([0.3]), (stem * 0.8)[None], stem[None], np.array([0.4]), 3, rng=rng)
        dirs = T.normalize(rng.normal(0, 1, (petals, 3)) * np.array([1, 0.3, 1]) + np.array([0, 0.6 if kind != "tormentil" else 0.2, 0]))
        if kind == "asphodel":                            # a spike: florets up the top of the stem
            cen = top[None] - np.array([0, 1.0, 0]) * rng.uniform(0, 0.04, (petals, 1))
        else:
            cen = np.repeat(top[None], petals, 0)
        T.leaves(M, cen, dirs, np.full(petals, plen), np.full(petals, plen * 0.7), T.lin(col)[None].repeat(petals, 0) * rng.uniform(0.9, 1.05),
                 np.full(petals, 0.9), np.full(petals, h), rng)
    return M


def shrub(seed, kind):
    """The hill's shrubs (19 Dec 2026), drawn where the grown ones (Tools/map/ue_pve_shrubs.py) aren't: gorse (a dense
    spiny dome, yellow flowers), broom (a sheaf of upright green twigs, yellow flowers), juniper (dark blue-green,
    upright to spreading) or bramble (low thorny canes arching over, leaves in threes). Woody stems, side twigs off
    them, and spines, scale leaves or leaflets along the twigs."""
    T = _ts()
    rng = np.random.default_rng(seed)
    M = T.Mesh()
    # height, radius, main stems, side twigs a stem, how far the stems lean out, leaf every m, leaf length, width
    H, R, mains, sides, out, step, ll, lw = {
        "gorse": (1.25, 0.75, 16, 9, 0.8, 0.032, 0.05, 0.007), "broom": (1.4, 0.55, 26, 6, 0.35, 0.045, 0.045, 0.006),
        "juniper": (1.4, 0.5, 14, 11, 0.45, 0.026, 0.05, 0.012), "bramble": (0.7, 1.1, 12, 0, 1.0, 0.075, 0.075, 0.05)}[kind]
    leaf = {"gorse": [(52, 70, 34), (66, 84, 40), (92, 88, 52)], "broom": [(66, 96, 44), (80, 108, 50), (54, 82, 40)],
            "juniper": [(48, 70, 58), (60, 84, 72), (40, 58, 46)], "bramble": [(50, 78, 36), (66, 92, 42), (96, 58, 44)]}[kind]
    wood = T.lin({"gorse": (92, 76, 56), "broom": (70, 92, 48), "juniper": (104, 78, 58), "bramble": (96, 62, 56)}[kind])
    stems, first = [], []
    K = 7
    for i in range(mains):
        a = 2 * math.pi * i / mains + rng.normal(0, 0.3)
        o = np.array([math.cos(a), 0.0, math.sin(a)])
        t = np.linspace(0, 1, K)[:, None]
        if kind == "bramble":                              # up, over, and its tip back to the ground to root
            h, r = H * rng.uniform(0.5, 1.0), R * rng.uniform(0.6, 1.15)
            line = o * (0.04 + r * t) + np.array([0, 1.0, 0]) * (4 * h * t * (1 - t) + 0.02)
        else:
            h, r = H * rng.uniform(0.6, 1.0), R * rng.uniform(0.3, 1.0) * out / 0.8
            line = o * (0.03 + r * t ** 0.8) + np.array([0, 1.0, 0]) * (h * t ** (1.0 if kind != "juniper" else 0.85))
        line = line + rng.normal(0, 0.02, (K, 3)) * t
        line[:, 1] = np.maximum(line[:, 1], 0.0)
        stems.append(line); first.append(True)
        for _ in range(sides):
            u = rng.uniform(0.25, 0.95)
            p = np.array([np.interp(u, t[:, 0], line[:, q]) for q in range(3)])
            d = T.normalize(o * rng.uniform(0.2, 1.0) + rng.normal(0, 0.5, 3) * np.array([1, 0.3, 1])
                            + np.array([0, {"gorse": 0.7, "broom": 2.2, "juniper": 1.2}[kind], 0]))
            L = rng.uniform(0.18, 0.42) * H / 1.25
            stems.append(p + d * L * t + np.array([0, 0.06 * L, 0]) * t ** 2); first.append(False)
    S, first = np.array(stems), np.array(first)
    n = len(S)
    up = np.clip(S[..., 1] / H, 0, 1)
    T.tubes(M, S, np.outer(np.where(first, 0.009 if kind != "bramble" else 0.005, 0.0028), np.linspace(1, 0.4, K)),
            np.broadcast_to(wood, (n, K, 3)) * rng.uniform(0.85, 1.12, (n, 1, 1)), 0.25 + 0.65 * up, sides=3,
            flex=np.where(first, 0.25, 0.4), rng=rng)
    cen, dirs, cols, size, yellow = [], [], [], [], []
    for q, line in enumerate(S):
        L = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))])
        m = max(3, int(L[-1] / step * (0.6 if first[q] else 1.0)))
        if kind == "bramble":
            m *= 3
        u = np.sort(rng.uniform(0.35 if first[q] and kind != "bramble" else 0.06, 1.0, m))
        p = np.stack([np.interp(u * L[-1], L, line[:, j]) for j in range(3)], 1)
        ax = T.normalize(np.gradient(p, axis=0) + 1e-6)
        dd = T.normalize(ax * {"gorse": 0.5, "broom": 1.6, "juniper": 1.0, "bramble": 0.2}[kind] + rng.normal(0, 0.7, (m, 3)) + np.array([0, 0.2, 0]))
        cen.append(p + dd * ll * 0.5); dirs.append(dd)
        c = T.mixcol(rng, m, leaf, [3, 2, 1], 0.1)
        f = (rng.uniform(0, 1, m) < (0.22 if kind in ("gorse", "broom") else 0.0)) & (u > 0.45)
        c[f] = T.lin((232, 186, 24)) * rng.uniform(0.85, 1.08, (int(f.sum()), 1))
        cols.append(c); yellow.append(f); size.append(rng.uniform(0.7, 1.25, m))
    cen, dirs, cols, size, yellow = (np.concatenate(v) for v in (cen, dirs, cols, size, yellow))
    h_ = np.clip(cen[:, 1], 0, None)
    T.leaves(M, cen, dirs, np.where(yellow, 0.022, ll * size), np.where(yellow, 0.016, lw * size), cols,
             0.35 + 0.65 * np.clip(h_ / H, 0, 1), h_ * 0.3, rng)
    return M


NEW_SPECIES = {   # name: builder (made here; the rest are torque-shed's, in Data/Env/TorqueShed/Foliage)
    "cottongrass_a": lambda: cottongrass(201),
    "cottongrass_b": lambda: cottongrass(202),
    "fern_a": lambda: fern(211),
    "fern_b": lambda: fern(212, autumn=0.15),
    "brash_a": lambda: brash(221),
    "brash_b": lambda: brash(222),
    "pebbles_a": lambda: pebbles(231),
    "pebbles_b": lambda: pebbles(232, n=(2, 5), size=(0.04, 0.1)),
    "dung": lambda: dung(241),
    "twigs_a": lambda: twigs(251),
    "twigs_b": lambda: twigs(252, n=(3, 7), wood=(120, 108, 92)),
    "cones": lambda: cones(261),
    "tormentil": lambda: flowers(271, "tormentil"),
    "asphodel": lambda: flowers(272, "asphodel"),
    "devilsbit": lambda: flowers(273, "devilsbit"),
    "thistle": lambda: flowers(274, "thistle"),
    "gorse": lambda: shrub(281, "gorse"),
    "broom": lambda: shrub(282, "broom"),
    "juniper": lambda: shrub(283, "juniper"),
    "bramble": lambda: shrub(284, "bramble"),
}


# --- The layers, species and communities -------------------------------------------------------------
#
# A LAYER is one lattice the game scatters on: `spacing` m apart (hexagonal), out to `reach` m from
# the camera, each point kept with the community's share for that layer, then given one of the
# layer's species by the community's weights. Each species has its draw distance (cull_m, thinning
# out to cull_m x cull_spread), shadows, its size range, how far it is sunk, and whether it lies
# tilted to the slope (align).

LAYERS = [
    # name,     spacing, reach, min_draw (the far mats: drawn only beyond, where the fine ones end)
    ("mat", 1.45, 48.0, 0.0),
    ("farmat", 3.0, 300.0, 30.0),
    ("clump", 0.62, 58.0, 0.0),
    ("farclump", 2.1, 300.0, 0.0),
    ("rush", 1.4, 95.0, 0.0),
    ("heather", 0.85, 75.0, 0.0),
    ("twig", 1.3, 34.0, 0.0),
    ("moss", 1.5, 30.0, 0.0),
    ("fern", 1.1, 105.0, 0.0),
    ("brash", 2.6, 90.0, 0.0),
    # E2's small sizes: loose stones, droppings, twigs and cones on the ground, and the hill's small flowers.
    ("litter", 0.95, 26.0, 0.0),
    ("flower", 1.25, 42.0, 0.0),
    # (19 Dec) The shrubs: gorse, broom, juniper, bramble.
    ("shrub", 2.2, 190.0, 0.0),
]

SPECIES = {
    # name: (mesh folder, cull m, cull spread, shadow, scale lo, hi, sink m, align, ground blend)
    "carpet_green": (TS_FOLIAGE, 36, 1.4, False, 0.9, 1.15, 0.02, True, 0.7),
    "carpet_moor": (TS_FOLIAGE, 36, 1.4, False, 0.9, 1.15, 0.02, True, 0.7),
    "carpet_far_green": (TS_FOLIAGE, 175, 1.7, False, 0.9, 1.15, 0.02, True, 0.7),
    "carpet_far_moor": (TS_FOLIAGE, 175, 1.7, False, 0.9, 1.15, 0.02, True, 0.7),
    "tuft_a": (TS_FOLIAGE, 40, 1.6, False, 0.75, 1.3, 0.03, False, 1.0),
    "tuft_b": (TS_FOLIAGE, 40, 1.6, False, 0.75, 1.3, 0.03, False, 1.0),
    "tussock_a": (TS_FOLIAGE, 55, 1.6, True, 0.75, 1.3, 0.03, False, 1.0),
    "tussock_b": (TS_FOLIAGE, 55, 1.6, True, 0.75, 1.3, 0.03, False, 1.0),
    "matgrass": (TS_FOLIAGE, 40, 1.6, False, 0.75, 1.3, 0.03, False, 1.0),
    "cottongrass_a": ("Data/Maps/Estate/Foliage/Meshes", 45, 1.5, False, 0.8, 1.2, 0.03, False, 0.6),
    "cottongrass_b": ("Data/Maps/Estate/Foliage/Meshes", 45, 1.5, False, 0.8, 1.2, 0.03, False, 0.6),
    "far_a": (TS_FOLIAGE, 175, 1.7, False, 0.8, 1.3, 0.03, False, 1.0),
    "far_b": (TS_FOLIAGE, 175, 1.7, False, 0.8, 1.3, 0.03, False, 1.0),
    "rush_a": (TS_FOLIAGE, 80, 1.3, True, 0.75, 1.25, 0.05, False, 1.0),
    "rush_b": (TS_FOLIAGE, 80, 1.3, True, 0.75, 1.25, 0.05, False, 1.0),
    "heather_a": (TS_FOLIAGE, 70, 1.4, False, 0.75, 1.3, 0.04, False, 0.15),
    "heather_b": (TS_FOLIAGE, 70, 1.4, False, 0.75, 1.3, 0.04, False, 0.15),
    "heather_twig_a": (TS_FOLIAGE, 34, 1.3, True, 0.75, 1.3, 0.04, False, 0.15),
    "heather_twig_b": (TS_FOLIAGE, 34, 1.3, True, 0.75, 1.3, 0.04, False, 0.15),
    "moss": (TS_FOLIAGE, 25, 1.4, False, 0.7, 1.4, 0.02, True, 1.0),
    "bracken": (TS_FOLIAGE, 90, 1.3, True, 0.8, 1.25, 0.03, False, 1.0),
    "fern_a": ("Data/Maps/Estate/Foliage/Meshes", 60, 1.4, True, 0.75, 1.25, 0.03, False, 0.5),
    "fern_b": ("Data/Maps/Estate/Foliage/Meshes", 60, 1.4, True, 0.75, 1.25, 0.03, False, 0.5),
    "brash_a": ("Data/Maps/Estate/Foliage/Meshes", 90, 1.2, True, 0.8, 1.3, 0.05, True, 0.3),
    "brash_b": ("Data/Maps/Estate/Foliage/Meshes", 90, 1.2, True, 0.8, 1.3, 0.05, True, 0.3),
    # Drawn only as photo-scans (the person's Megaplants, Data/Foliage/scanned.json "plants", 17 Dec: "use many as we
    # can for variety"); with scans off each draws our nearest own plant (OWN_MESH).
    "bilberry": (TS_FOLIAGE, 50, 1.4, False, 0.8, 1.25, 0.03, False, 0.3),
    "lingonberry": (TS_FOLIAGE, 40, 1.4, False, 0.8, 1.25, 0.03, False, 0.3),
    "nettle": ("Data/Maps/Estate/Foliage/Meshes", 60, 1.4, True, 0.8, 1.25, 0.03, False, 0.5),
    "anemone": (TS_FOLIAGE, 28, 1.3, False, 0.8, 1.2, 0.02, False, 0.6),
    # (18 Dec) Megascans Clovers / Clover Varieties and Ribbon Grass, for pasture and the verges.
    "clover": (TS_FOLIAGE, 24, 1.3, False, 0.8, 1.2, 0.02, False, 0.5),
    "ribbongrass": (TS_FOLIAGE, 40, 1.5, False, 0.75, 1.3, 0.03, False, 0.9),
    "toadrush": (TS_FOLIAGE, 40, 1.5, False, 0.75, 1.2, 0.02, False, 0.7),   # (19 Dec: small, at its own size on wet ground)
    # Small detail (E2, 18 Dec 2026): our own models (Data/Maps/Estate/Foliage/Meshes), scans where scanned.json finds one.
    "pebbles_a": ("Data/Maps/Estate/Foliage/Meshes", 22, 1.3, False, 0.8, 1.3, 0.0, True, 0.1),
    "pebbles_b": ("Data/Maps/Estate/Foliage/Meshes", 26, 1.3, True, 0.8, 1.3, 0.0, True, 0.1),
    "dung": ("Data/Maps/Estate/Foliage/Meshes", 14, 1.3, False, 0.8, 1.2, 0.0, True, 0.0),
    "twigs_a": ("Data/Maps/Estate/Foliage/Meshes", 20, 1.3, False, 0.8, 1.3, 0.0, True, 0.2),
    "twigs_b": ("Data/Maps/Estate/Foliage/Meshes", 22, 1.3, False, 0.8, 1.3, 0.0, True, 0.2),
    "cones": ("Data/Maps/Estate/Foliage/Meshes", 16, 1.3, False, 0.8, 1.2, 0.0, True, 0.1),
    "tormentil": ("Data/Maps/Estate/Foliage/Meshes", 30, 1.4, False, 0.8, 1.2, 0.01, False, 0.4),
    "asphodel": ("Data/Maps/Estate/Foliage/Meshes", 34, 1.4, False, 0.8, 1.2, 0.01, False, 0.4),
    "devilsbit": ("Data/Maps/Estate/Foliage/Meshes", 36, 1.4, False, 0.8, 1.2, 0.01, False, 0.4),
    "thistle": ("Data/Maps/Estate/Foliage/Meshes", 42, 1.4, True, 0.8, 1.25, 0.02, False, 0.5),
    # Shrubs (19 Dec): grown in the Procedural Vegetation Editor (Tools/map/ue_pve_shrubs.py), ours (shrub()) without it.
    "gorse": ("Data/Maps/Estate/Foliage/Meshes", 170, 1.1, True, 0.6, 1.45, 0.04, False, 0.0),
    "broom": ("Data/Maps/Estate/Foliage/Meshes", 150, 1.1, True, 0.65, 1.35, 0.04, False, 0.0),
    "juniper": ("Data/Maps/Estate/Foliage/Meshes", 150, 1.1, True, 0.4, 1.35, 0.04, False, 0.0),
    "bramble": ("Data/Maps/Estate/Foliage/Meshes", 110, 1.15, True, 0.75, 1.5, 0.03, False, 0.1),
}

# A species with no mesh of its own draws this one of ours (the scans-off set): our nearest plant.
OWN_MESH = {"bilberry": "heather_b", "lingonberry": "heather_twig_b", "nettle": "fern_a", "anemone": "tuft_b", "clover": "tuft_b", "ribbongrass": "tuft_a", "toadrush": "tuft_b"}

G = ("carpet_green",); MO = ("carpet_moor",); FG = ("carpet_far_green",); FM = ("carpet_far_moor",)


def L(p, **w):
    """A community's use of one layer: share of lattice points kept, and its species' weights."""
    return {"p": p, "species": w}


# Each community: what each layer grows there (layers it leaves out grow nothing).
COMMUNITIES = [
    ("none", {}),
    ("pasture", {"litter": L(0.10, dung=1, pebbles_a=0.3), "flower": L(0.10, tormentil=0.6, thistle=1), "mat": L(0.95, carpet_green=1), "farmat": L(0.9, carpet_far_green=1),
                 "clump": L(0.35, tuft_a=1, tuft_b=1, clover=0.5), "farclump": L(0.5, far_a=1, far_b=1), "rush": L(0.04, rush_a=1, rush_b=1),
                 "fern": L(0.015, nettle=1)}),
    ("verge", {"litter": L(0.10, pebbles_a=1, pebbles_b=0.4, twigs_b=0.2), "flower": L(0.08, thistle=0.6, devilsbit=0.4, tormentil=0.5), "mat": L(0.95, carpet_green=1), "farmat": L(0.9, carpet_far_green=1),
               "clump": L(0.45, tuft_a=1, tuft_b=1, matgrass=0.3, clover=0.3, ribbongrass=0.25, toadrush=0.2), "farclump": L(0.6, far_a=1, far_b=1),
               "fern": L(0.05, nettle=1)}),
    ("moor_grass", {"litter": L(0.05, dung=1, pebbles_a=0.6), "flower": L(0.07, devilsbit=1, tormentil=0.8), "mat": L(0.9, carpet_moor=1), "farmat": L(0.9, carpet_far_moor=1),
                    "clump": L(0.7, tussock_a=1, tussock_b=1, tuft_a=0.25, matgrass=0.15), "farclump": L(0.85, far_a=1, far_b=1),
                    "rush": L(0.05, rush_a=1, rush_b=1), "heather": L(0.04, heather_a=1, heather_b=1)}),
    ("moor_heath", {"litter": L(0.07, pebbles_a=1, pebbles_b=0.5, dung=0.3), "flower": L(0.06, tormentil=1), "mat": L(0.85, carpet_moor=1), "farmat": L(0.85, carpet_far_moor=1),
                    "clump": L(0.3, matgrass=1, tuft_b=0.5, tussock_a=0.3), "farclump": L(0.55, far_a=1, far_b=1),
                    "heather": L(0.65, heather_a=1.2, heather_b=1, bilberry=0.35, lingonberry=0.2),
                    "twig": L(0.45, heather_twig_a=1, heather_twig_b=1, lingonberry=0.25)}),
    ("moor_dry", {"litter": L(0.10, pebbles_a=1, pebbles_b=0.6, dung=0.6), "flower": L(0.08, tormentil=1, thistle=0.15), "mat": L(0.9, carpet_moor=1, carpet_green=0.3), "farmat": L(0.9, carpet_far_moor=1),
                  "clump": L(0.55, matgrass=1, tuft_a=0.6, tuft_b=0.6), "farclump": L(0.75, far_a=1, far_b=1),
                  "heather": L(0.16, heather_a=1, heather_b=1, bilberry=0.6, lingonberry=0.35),
                  "twig": L(0.06, heather_twig_a=1, heather_twig_b=1)}),
    ("bog", {"flower": L(0.14, asphodel=1, devilsbit=0.2), "mat": L(0.6, carpet_moor=1), "farmat": L(0.7, carpet_far_moor=1),
             "clump": L(0.3, cottongrass_a=1, cottongrass_b=1, tussock_b=0.4), "farclump": L(0.4, far_a=1, far_b=1),
             "rush": L(0.08, rush_a=1, rush_b=1), "heather": L(0.3, heather_a=1, heather_b=1, lingonberry=0.45),
             "twig": L(0.2, heather_twig_a=1, lingonberry=0.6)}),
    # (No flat moss on open ground: our own sphagnum mat drew as smooth raised sheets in the bog (E0 pictures, 17 Dec);
    # the bog's peat-moss look is the ground's scanned layer now. Moss stays under the trees.)
    ("rush", {"litter": L(0.03, dung=1), "flower": L(0.08, devilsbit=1, asphodel=0.3), "mat": L(0.85, carpet_green=1), "farmat": L(0.85, carpet_far_green=1),
              "clump": L(0.25, tuft_a=1, tussock_a=0.5), "farclump": L(0.5, far_a=1, far_b=1),
              "rush": L(0.7, rush_a=1, rush_b=1), "clump": L(0.3, toadrush=1, tuft_b=0.6)}),
    ("bracken", {"litter": L(0.05, pebbles_a=1, twigs_b=0.5), "mat": L(0.85, carpet_green=1, carpet_moor=0.4), "farmat": L(0.8, carpet_far_green=1),
                 "clump": L(0.2, tuft_a=1, tuft_b=1), "farclump": L(0.4, far_a=1, far_b=1), "fern": L(0.8, bracken=1)}),
    ("forest_floor", {"litter": L(0.35, cones=1, twigs_a=1, twigs_b=0.6), "moss": L(0.35, moss=1), "fern": L(0.03, fern_a=1, fern_b=1), "brash": L(0.03, brash_a=1, brash_b=1),
                      "heather": L(0.04, bilberry=1)}),
    ("forest_edge", {"litter": L(0.15, twigs_a=1, cones=0.6, pebbles_a=0.3), "flower": L(0.04, tormentil=1), "mat": L(0.75, carpet_moor=1, carpet_green=0.5), "farmat": L(0.7, carpet_far_moor=1),
                     "clump": L(0.55, tussock_a=1, tussock_b=1, tuft_a=0.4), "farclump": L(0.6, far_a=1, far_b=1),
                     "rush": L(0.12, rush_a=1, rush_b=1), "fern": L(0.2, fern_a=1, fern_b=1, bracken=0.5),
                     "heather": L(0.15, bilberry=1, lingonberry=0.4), "twig": L(0.12, anemone=1)}),
    ("clearfell", {"litter": L(0.25, twigs_a=1, twigs_b=1, cones=0.4, pebbles_a=0.3), "flower": L(0.05, devilsbit=0.5, thistle=1), "mat": L(0.6, carpet_moor=1), "farmat": L(0.6, carpet_far_moor=1),
                   "clump": L(0.4, tussock_a=1, tussock_b=1), "farclump": L(0.5, far_a=1, far_b=1),
                   "rush": L(0.1, rush_a=1, rush_b=1), "fern": L(0.06, fern_a=1, bracken=0.5), "brash": L(0.4, brash_a=1, brash_b=1)}),
    ("wood_floor", {"litter": L(0.30, twigs_a=1, twigs_b=1, pebbles_a=0.3), "mat": L(0.6, carpet_green=1), "farmat": L(0.5, carpet_far_green=1), "clump": L(0.12, tuft_a=1, tuft_b=1),
                    "moss": L(0.4, moss=1), "fern": L(0.45, fern_a=1, fern_b=1, bracken=0.4),
                    "heather": L(0.2, bilberry=1, lingonberry=0.4), "twig": L(0.35, anemone=1)}),
    ("burnside", {"litter": L(0.10, pebbles_a=1, pebbles_b=1, twigs_b=0.5), "flower": L(0.07, devilsbit=1, thistle=0.3), "mat": L(0.85, carpet_green=1), "farmat": L(0.8, carpet_far_green=1),
                  "clump": L(0.45, tussock_a=1, tuft_a=0.5), "farclump": L(0.5, far_a=1, far_b=1),
                  "rush": L(0.35, rush_a=1, rush_b=1), "fern": L(0.25, fern_a=1, fern_b=1, nettle=0.35)}),
    ("crag", {"litter": L(0.30, pebbles_a=1, pebbles_b=1.2), "flower": L(0.04, tormentil=1), "clump": L(0.12, matgrass=1, tuft_b=1), "farclump": L(0.2, far_a=1, far_b=1),
              "heather": L(0.14, heather_a=1, heather_b=1, bilberry=0.7, lingonberry=0.7)}),
    # Nettles round the ruins, the shieling, the quarry and the yard (old dung and rubble: rich, disturbed ground).
    ("nettle_bed", {"litter": L(0.12, pebbles_a=1, pebbles_b=0.8, twigs_b=0.4), "flower": L(0.05, thistle=1), "mat": L(0.9, carpet_green=1), "farmat": L(0.85, carpet_far_green=1),
                    "clump": L(0.35, tuft_a=1, tussock_a=0.5), "farclump": L(0.5, far_a=1, far_b=1),
                    "fern": L(0.5, nettle=1)}),
    # A ride or firebreak through the plantation: rank grass and tussock, rush in the drains, bracken and bilberry
    # creeping in from the trees' edge (forest.bin codes ride/firebreak, ground type RIDE).
    ("ride", {"litter": L(0.10, twigs_a=1, cones=0.6, pebbles_a=0.3), "flower": L(0.06, devilsbit=1, tormentil=0.6, thistle=0.3), "mat": L(0.95, carpet_green=1, carpet_moor=0.6), "farmat": L(0.9, carpet_far_green=1, carpet_far_moor=0.5),
              "clump": L(0.75, tussock_a=1, tussock_b=1, tuft_a=0.6, tuft_b=0.4, matgrass=0.3), "farclump": L(0.8, far_a=1, far_b=1),
              "rush": L(0.22, rush_a=1, rush_b=0.6), "fern": L(0.12, bracken=1, fern_a=0.4),
              "heather": L(0.08, bilberry=1, heather_a=0.4)}),
    # A boulder field's ground between the stones (the stones are the rocks' own, Tools/map/make_rocks.py): short
    # bitten grass, heather and berries in the shelter of the blocks, a little bracken.
    ("boulder", {"litter": L(0.30, pebbles_a=1, pebbles_b=1.4, dung=0.3), "flower": L(0.06, tormentil=1), "mat": L(0.85, carpet_moor=1, carpet_green=0.3), "farmat": L(0.85, carpet_far_moor=1),
                 "clump": L(0.4, matgrass=1, tuft_b=0.8, tuft_a=0.4), "farclump": L(0.6, far_a=1, far_b=1),
                 "heather": L(0.3, heather_a=1, heather_b=0.8, bilberry=0.9, lingonberry=0.6),
                 "twig": L(0.15, heather_twig_b=1, lingonberry=0.8), "fern": L(0.06, bracken=1)}),
    # The foot of a dry-stone dyke (E2 edges): rank grass, nettles and ferns the sheep leave, stones fallen out of it.
    ("wall_foot", {"mat": L(0.9, carpet_green=1, carpet_moor=0.4), "farmat": L(0.85, carpet_far_green=1),
                   "clump": L(0.7, tussock_a=1, tuft_a=0.8, tuft_b=0.6), "farclump": L(0.7, far_a=1, far_b=1),
                   "fern": L(0.3, nettle=1, fern_a=0.8, bracken=0.3), "litter": L(0.5, pebbles_b=1.5, pebbles_a=1),
                   "flower": L(0.06, thistle=0.6, devilsbit=0.4)}),
    # Under a fence (E2 edges): the line the sheep can't graze, taller grass and tussock.
    ("fence_line", {"mat": L(0.95, carpet_green=1, carpet_moor=0.5), "farmat": L(0.9, carpet_far_green=1),
                    "clump": L(0.8, tussock_a=1, tussock_b=0.6, tuft_a=0.8, matgrass=0.3), "farclump": L(0.8, far_a=1, far_b=1),
                    "fern": L(0.05, bracken=1), "flower": L(0.08, thistle=1, devilsbit=0.5)}),
    # (19 Dec) The shrubs' own patches, each over the plants of the ground it stands in. (New ones go last: a community is
    # its number in the cover chunks.)
    # Gorse on dry banks: the foot of the moor, rough pasture, round the crags.
    ("gorse_bank", {"shrub": L(0.5, gorse=1, broom=0.08), "mat": L(0.8, carpet_green=1, carpet_moor=0.6), "farmat": L(0.8, carpet_far_green=1, carpet_far_moor=0.6),
                    "clump": L(0.4, tuft_a=1, tuft_b=0.6, matgrass=0.6), "farclump": L(0.6, far_a=1, far_b=1),
                    "fern": L(0.08, bracken=1), "flower": L(0.05, tormentil=1), "litter": L(0.08, pebbles_a=1, dung=0.3)}),
    # Broom by burns, tracks and the wood's edge.
    ("broom_bank", {"shrub": L(0.4, broom=1, gorse=0.15), "mat": L(0.85, carpet_green=1), "farmat": L(0.8, carpet_far_green=1),
                    "clump": L(0.5, tuft_a=1, tussock_a=0.6), "farclump": L(0.6, far_a=1, far_b=1),
                    "fern": L(0.1, fern_a=0.6, bracken=1), "flower": L(0.07, devilsbit=1, thistle=0.3), "litter": L(0.08, pebbles_a=1, twigs_b=0.6)}),
    # Juniper scattered in the heather, on the drier knolls and round the crags.
    ("juniper_heath", {"shrub": L(0.16, juniper=1), "litter": L(0.07, pebbles_a=1, pebbles_b=0.5), "flower": L(0.06, tormentil=1), "mat": L(0.85, carpet_moor=1),
                       "farmat": L(0.85, carpet_far_moor=1), "clump": L(0.3, matgrass=1, tuft_b=0.5), "farclump": L(0.55, far_a=1, far_b=1),
                       "heather": L(0.55, heather_a=1.2, heather_b=1, bilberry=0.5, lingonberry=0.3), "twig": L(0.35, heather_twig_a=1, heather_twig_b=1)}),
    # Bramble: thickets on felled ground, along the wood's edge and over a dyke's foot.
    ("bramble_patch", {"shrub": L(0.55, bramble=1), "litter": L(0.2, twigs_a=1, twigs_b=1), "mat": L(0.6, carpet_green=1, carpet_moor=0.6),
                       "farmat": L(0.6, carpet_far_green=1, carpet_far_moor=0.6), "clump": L(0.35, tussock_a=1, tuft_a=0.8), "farclump": L(0.5, far_a=1, far_b=1),
                       "fern": L(0.15, fern_a=0.6, bracken=0.8, nettle=0.8), "brash": L(0.08, brash_a=1, brash_b=1)}),
]
CID = {name: k for k, (name, _) in enumerate(COMMUNITIES)}


# --- What grows where --------------------------------------------------------------------------------

def smooth_patches(noise, X, Z):
    """Thicker and thinner patches tens of metres across, 0..1."""
    return np.clip((noise.fbm(X, Z, 26.0, 30) - 0.3) / 0.4, 0, 1)


def plan(est, C):
    """(community u8, density u8), each [j, i] on the estate's grid."""
    t0 = time.time()
    K, H, S = est.K, est.H, est.S
    slope, gx, gz = est.slope()
    X, Z = np.meshgrid(est.xs(), est.zs())
    noise = FL.Noise(5)
    molinia = noise.fbm(X, Z, 55.0, 0)
    heath = noise.fbm(X, Z, 38.0, 10)
    dry = noise.fbm(X, Z, 70.0, 20)
    fern_n = noise.fbm(X, Z, 40.0, 50)
    # Wet: soft ground on the flat and in hollows (the map's softness already knows: peat 0.82, rush,
    # dips), plus a little noise.
    hollow = FL.box_mean(H, 20) - FL.box_mean(H, 3)
    wet = np.clip(0.9 * (S - 0.3) / 0.5 + 0.25 * np.clip(hollow / 1.5, -1, 1) + (noise.fbm(X, Z, 22.0, 40) - 0.5) * 0.5, 0, 1)
    print("  fields (%.0f s)" % (time.time() - t0), flush=True)
    ways = np.isin(K, (FL.TRACK, FL.ROAD, FL.YARD, FL.MUD, FL.BRIDGE))
    way_d = FL.distance(ways, 4, est.cell)
    burns = FL.rasterise_lines(est, [np.asarray(s["line"]) for s in est.features.get("streams", [])]) | (K == FL.BED)
    burn_d = FL.distance(burns, 4, est.cell)
    canopy = C >= 3
    under = FL.box_mean(canopy.astype(np.float32), 2) > 0.5          # under a closed canopy
    edge = FL.dilate(canopy, 4) & ~under
    plantation = (K == FL.FOREST) | (FL.box_mean(canopy.astype(np.float32), 20) > 0.55)
    print("  distances (%.0f s)" % (time.time() - t0), flush=True)

    com = np.zeros(K.shape, np.uint8)
    open_ = np.isin(K, (FL.GRASS, FL.MOOR, FL.PEAT, FL.RUSH, FL.ROCK, FL.FOREST, FL.WOOD))
    # Open hill: grass, heath or dry by the patches, bracken on the steep dry lower slopes.
    hill = np.isin(K, (FL.MOOR,))
    m_grass = hill & (molinia + 0.25 * wet > 0.52)
    m_heath = hill & ~m_grass & (heath > 0.5)
    com[hill] = CID["moor_dry"]
    com[m_grass] = CID["moor_grass"]
    com[m_heath] = CID["moor_heath"]
    com[(K == FL.GRASS)] = CID["pasture"]
    com[(K == FL.PEAT)] = CID["bog"]
    com[hill & (wet > 0.75)] = CID["bog"]
    com[(K == FL.RUSH) | (np.isin(K, (FL.GRASS, FL.MOOR)) & (wet > 0.62) & (wet <= 0.75))] = CID["rush"]
    brk = np.isin(K, (FL.GRASS, FL.MOOR)) & (H < 220) & (slope > 0.25) & (wet < 0.45) & (fern_n > 0.52)
    com[brk] = CID["bracken"]
    com[(K == FL.ROCK) | (open_ & (slope > 1.0))] = CID["crag"]
    # Burnsides.
    bs = open_ & (burn_d <= 4) & ~burns & ~np.isin(K, (FL.ROCK,))
    com[bs] = CID["burnside"]
    # Woods and plantations: the floor under closed canopy, its edges and rides, the felled ground.
    fo = (K == FL.FOREST) | (plantation & open_)
    com[fo & under] = CID["forest_floor"]
    com[fo & edge] = CID["forest_edge"]
    # Felled ground: brash where it was felled lately (patches, and wherever restock is coming up),
    # purple moor grass and rush where it has lain longer.
    felled = (K == FL.FOREST) & ~canopy & ~edge
    recent = noise.fbm(X, Z, 150.0, 60) < 0.5
    com[felled] = CID["moor_grass"]
    com[felled & (recent | (C >= 1))] = CID["clearfell"]
    com[felled & (wet > 0.62)] = CID["rush"]
    com[(K == FL.WOOD)] = CID["wood_floor"]
    com[(K == FL.WOOD) & ~under] = CID["forest_edge"]
    # The ground types (Tools/map/ground_types.py, Docs/GroundTypes.md), where the pack has them: the plants
    # follow what the ground IS, so what you see is what the truck finds. (Woods keep the canopy's own rules.)
    Ty = GT.read(est.folder)
    if Ty is not None:
        by_type = {GT.PASTURE: "pasture", GT.TUSSOCK: "moor_grass", GT.HEATHER: "moor_heath", GT.BOG: "bog",
                   GT.BRACKEN: "bracken", GT.BOULDER: "boulder", GT.CRAG: "crag", GT.CLEARFELL: "clearfell",
                   GT.RIDE: "ride",
                   GT.PATH: "verge", GT.ROCKY_PATH: "none"}   # (trails: grazed short turf beside the line; bare stones)
        for t, name in by_type.items():
            com[Ty == t] = CID[name]
        com[(Ty == GT.TUSSOCK) & (wet > 0.62)] = CID["rush"]
        com[(Ty == GT.BURN) & open_ & ~burns] = CID["burnside"]
    # Verges, then nothing on the ways, the yard, burn beds, the shore, the sea, under bridges.
    vg = open_ & (way_d > 0) & (way_d <= 4) & ~under
    com[vg & ~np.isin(com, (CID["bog"], CID["rush"]))] = CID["verge"]
    bare = np.isin(K, FL.BARE) | burns | (H < est.sea + 0.3)
    com[bare] = CID["none"]
    # Nothing under a roof: a made map's buildings (features.json sites with a "bare" radius, Tools/mapbaker/make_places.py).
    for st in est.features.get("sites", {}).values():
        if st.get("bare"):
            com[np.hypot(X - st["x"], Z - st["z"]) < st["bare"]] = CID["none"]
    # Edges (E2): the strip along a dyke's foot that the sheep and the mower never reach (rank grass, nettle,
    # fern, stones fallen from the wall), and the ungrazed line under a fence (taller grass, rush where wet).
    bar_path = os.path.join(est.folder, "Barriers", "barriers.json")
    if os.path.exists(bar_path):
        lines = json.load(open(bar_path)).get("lines", [])
        dykes = FL.rasterise_lines(est, [np.asarray(b_["pts"]) for b_ in lines if b_.get("kind") == "dyke"])
        fences = FL.rasterise_lines(est, [np.asarray(b_["pts"]) for b_ in lines if b_.get("kind") in ("stock", "deer")])
        grassy = np.isin(com, (CID["pasture"], CID["verge"], CID["moor_grass"], CID["moor_dry"], CID["moor_heath"], CID["bracken"], CID["boulder"]))
        dyke_d = FL.distance(dykes, 1, est.cell)
        com[(dyke_d > 0) & (dyke_d <= est.cell) & grassy] = CID["wall_foot"]
        com[fences & grassy & (wet <= 0.62)] = CID["fence_line"]
        com[fences & grassy & (wet > 0.62)] = CID["rush"]
    # Nettle beds: a ring round each site (ruins, the shieling, the quarry, the yard), patchy, on open grassy ground.
    patch = noise.fbm(X, Z, 9.0, 70) > 0.45
    for st in est.features.get("sites", {}).values():
        r0 = float(st.get("bare", st.get("radius", 8)))
        d = np.hypot(X - st["x"], Z - st["z"])
        ring = (d > r0) & (d < r0 + 18) & patch & np.isin(com, (CID["pasture"], CID["verge"], CID["moor_grass"], CID["moor_dry"], CID["burnside"]))
        com[ring] = CID["nettle_bed"]
    # The shrubs (19 Dec), in patches some tens of metres across, never on the wet: gorse on the low moor's dry
    # slopes, rough pasture's banks and round the crags; broom by burns, tracks and the wood's edge; juniper in the heather
    # and round the crags, higher; bramble on felled ground, the wood's edge and a dyke's foot.
    sh, sh2 = noise.fbm(X, Z, 34.0, 80), noise.fbm(X, Z, 11.0, 81)
    dry_ = (wet < 0.5) & (slope < 1.0)
    was = com.copy()

    def patchy(names, where, over):
        com[np.isin(was, [CID[c] for c in names]) & where & dry_ & (0.65 * sh + 0.35 * sh2 > over[1])] = CID[over[0]]

    by_crag = FL.dilate(was == CID["crag"], 8)
    patchy(("moor_heath", "moor_dry", "boulder", "crag"), (H > 60) & ((slope > 0.12) | by_crag), ("juniper_heath", 0.63))
    patchy(("moor_dry", "moor_grass", "moor_heath", "bracken", "pasture", "boulder", "crag"),
           (H < 190) & ((slope > 0.22) | by_crag), ("gorse_bank", 0.62))
    sh, sh2 = noise.fbm(X, Z, 26.0, 82), noise.fbm(X, Z, 9.0, 83)
    patchy(("burnside", "forest_edge", "verge", "ride"), H < 230, ("broom_bank", 0.64))
    sh, sh2 = noise.fbm(X, Z, 20.0, 84), noise.fbm(X, Z, 7.0, 85)
    patchy(("clearfell", "forest_edge", "wood_floor", "wall_foot"), H < 260, ("bramble_patch", 0.60))
    # Density: patchy at a few metres, thin at the very edge of a way, thinner on steep ground.
    # (In 16 steps, so the runs stay long: the game adds its own small-scale scatter.)
    dens = (0.75 + 0.25 * smooth_patches(noise, X, Z)) * np.clip(1.1 - np.maximum(slope - 0.6, 0) * 0.8, 0.3, 1.0)
    dens = np.where(way_d <= 2, dens * 0.6, dens)
    dens8 = (np.clip(np.round(dens * 15), 1, 15) * 17).astype(np.uint8)
    dens8[com == 0] = 0
    print("  communities (%.0f s): %s" % (time.time() - t0, {n: round(float((com == k).mean() * 100), 1) for n, k in CID.items()}), flush=True)
    return com, dens8


def write_chunks(est, com, dens):
    os.makedirs(OUT, exist_ok=True)
    for f in os.listdir(OUT):
        if f.startswith("c_") and f.endswith(".bin"):
            os.remove(os.path.join(OUT, f))
    ch = est.chunk_cells
    total = 0
    for cj in range(est.meta["chunksZ"]):
        for ci in range(est.meta["chunksX"]):
            c = com[cj * ch:cj * ch + ch + 1, ci * ch:ci * ch + ch + 1]
            d = dens[cj * ch:cj * ch + ch + 1, ci * ch:ci * ch + ch + 1]
            pa, pb = FL.rle(c), FL.rle(d)
            data = (b"DIC1" + struct.pack("<HH", c.shape[1], c.shape[0]) + struct.pack("<I", len(pa)) + pa
                    + struct.pack("<I", len(pb)) + pb)
            with open(os.path.join(OUT, "c_%d_%d.bin" % (ci, cj)), "wb") as f:
                f.write(data)
            total += len(data)
    return total


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--meshes-only", action="store_true")
    ap.add_argument("--spec-only", action="store_true", help="foliage.json alone (the cover chunks unchanged, shares as last measured)")
    ap.add_argument("--pack", help="a baked map's pack folder (Tools/mapbaker/bake.py): its cover map, the estate's plants")
    ap.add_argument("--canopy-file", help="the canopy on the grid, cached (make_trees.py --canopy-file)")
    ap.add_argument("--chm-cache", default=os.path.join(REPO, "build", "canopy"))
    args = ap.parse_args()
    t0 = time.time()
    if args.pack:
        return baked(args, t0)
    os.makedirs(MESHES, exist_ok=True)
    tris = {}
    for name, build in NEW_SPECIES.items():
        tris[name] = build().write(os.path.join(MESHES, name + ".glb"), name)
        print("%-14s %6d triangles" % (name, tris[name]), flush=True)
    ts_spec = {s["name"]: s for s in json.load(open(os.path.join(REPO, TS_FOLIAGE, "foliage.json")))["species"]}
    if args.meshes_only:
        return
    if args.spec_only:
        # foliage.json alone, the cover chunks as they are (their communities keep their ids: new ones are appended),
        # each community's share as last measured. For a change to the mixes where the canopy cache isn't to hand.
        old = {e["name"]: e["share"] for e in json.load(open(os.path.join(OUT, "foliage.json")))["communities"]}
        write_spec(None, tris, ts_spec, old)
        print("foliage.json only (chunks unchanged)")
        return
    est = FL.Estate()
    cache = os.path.join(REPO, "build", "map", "canopy_2m.npy")
    if not os.path.exists(cache):
        import make_trees
        C = make_trees.sample_canopy(est, os.path.join(REPO, "build", "canopy"))
        os.makedirs(os.path.dirname(cache), exist_ok=True)
        np.save(cache, C)
    C = np.load(cache)
    com, dens = plan(est, C)
    nbytes = write_chunks(est, com, dens)
    write_spec(est, tris, ts_spec, {name: float((com == CID[name]).mean()) for name, _ in COMMUNITIES})
    print("cover map %.1f MB in %s (%.0f s)" % (nbytes / 1e6, OUT, time.time() - t0))


def write_spec(est, tris, ts_spec, shares):
    """foliage.json: the layers, species and communities (with each one's share of the map)."""
    chunk = est.chunk_cells * est.cell if est is not None else json.load(open(os.path.join(OUT, "foliage.json")))["chunkSize"]
    layer_index = {n: k for k, (n, *_r) in enumerate(LAYERS)}
    species_names = list(SPECIES)
    spec = {
        "about": "The estate's ground plants, made by Tools/map/make_foliage.py (see its docstring for the DIC1 cover "
                 "chunks c_<i>_<j>.bin). The game scatters the plants near the camera: for each layer a hexagonal "
                 "lattice 'spacing' m apart out to 'reach' m; a lattice point is kept with its community's share 'p' "
                 "for that layer times the point's density (0..255) times the game's density setting, and takes one "
                 "of the layer's species by the community's weights. Source/DeadIron/Sim/Foliage/GroundCover.h.",
        "format": "DIC1",
        "chunkSize": chunk,
        "layers": [{"name": n, "spacing": sp, "reach": r, "min_draw_m": md} for n, sp, r, md in LAYERS],
        "species": [],
        "communities": [],
        "credits": ["Moor plants: torque-shed-ue Tools/make_foliage.py (our own, no scans)."],
    }
    for n in species_names:
        folder, cull, spread, shadow, lo, hi, sink, align, blend = SPECIES[n]
        spec["species"].append({"name": n, "mesh": folder + "/" + OWN_MESH.get(n, n) + ".glb", "cull_m": cull, "cull_spread": spread,
                                "shadow": shadow, "scale": [lo, hi], "sink_m": sink, "align": align, "ground_blend": blend,
                                "triangles": tris.get(OWN_MESH.get(n, n), ts_spec.get(OWN_MESH.get(n, n), {}).get("triangles", 0))})
    for name, layers in COMMUNITIES:
        e = {"name": name, "share": round(float(shares.get(name, 0.0)), 4), "layers": []}
        for ln, v in layers.items():
            e["layers"].append({"layer": layer_index[ln], "p": v["p"],
                                "species": [[species_names.index(s), w] for s, w in v["species"].items()]})
        spec["communities"].append(e)
    json.dump(spec, open(os.path.join(OUT, "foliage.json"), "w"), indent=1)


def baked(args, t0):
    """A baked map's cover map (Tools/mapbaker/bake.py): the pack's ground, the estate's plants and
    communities (foliage.json copied, its shares the pack's own)."""
    global OUT
    import make_trees
    OUT = os.path.join(args.pack, "Foliage")
    est = FL.Estate(args.pack)
    if args.canopy_file and os.path.exists(args.canopy_file):
        C = np.load(args.canopy_file)
    else:
        mp = json.load(open(os.path.join(args.pack, "map.json")))
        C = make_trees.sample_canopy(est, args.chm_cache, float(mp.get("shorten", 1.0)))
    com, dens = plan(est, C)
    nbytes = write_chunks(est, com, dens)
    spec = json.load(open(os.path.join(FL.ESTATE, "Foliage", "foliage.json")))
    spec["about"] = "A baked map's ground plants (Tools/mapbaker/bake.py, Tools/map/make_foliage.py --pack): " + spec["about"]
    for e in spec["communities"]:
        e["share"] = round(float((com == CID[e["name"]]).mean()), 4)
    json.dump(spec, open(os.path.join(OUT, "foliage.json"), "w"), indent=1)
    print("cover map %.1f MB in %s (%.0f s)" % (nbytes / 1e6, OUT, time.time() - t0))
    # A picture of the communities.
    pal = np.array([(90, 80, 70), (120, 160, 70), (150, 170, 90), (170, 160, 90), (110, 70, 90), (180, 170, 120),
                    (80, 70, 50), (70, 110, 60), (140, 110, 50), (30, 60, 35), (60, 120, 60), (150, 120, 90),
                    (50, 100, 40), (60, 140, 140), (130, 130, 130), (90, 150, 60)], np.uint8)
    FL.preview(os.path.join(PREVIEW, "cover.png"), pal[np.minimum(com, len(pal) - 1)])


if __name__ == "__main__":
    main()
