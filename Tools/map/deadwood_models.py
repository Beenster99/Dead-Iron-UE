"""The game's own dead wood models (environment plan E3, Docs/RocksAndDeadWood.md): stumps, fallen trunks, windblown
trees with their root plates, and bog pine, written as .glb into Data/Env/DeadWood. Numpy only, made from a seed,
so the files are the same on every machine (--check rebuilds them in memory and compares).

They are stand-ins, like our own rocks: Data/Foliage/scanned.json "deadwood" names the person's Megascans that
replace them (Settings > Graphics > Scanned trees and plants).

Frame: the map tools' (x east, y up, z south, metres). Every model's foot is at y = 0; a lying one (log, windblow)
lies along +x with its middle at x = 0, so the map's yaw turns its long axis to (cos yaw, sin yaw) in (x, z).
Bark has UV0 in metres (round the trunk, along it), so a tiling bark material fits any of them.

    python Tools/map/deadwood_models.py           (write them)
    python Tools/map/deadwood_models.py --check   (the files in git are what this makes)
"""
import argparse, json, math, os, sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from glb import write_glb   # noqa: E402

REPO = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(REPO, "Data", "Env", "DeadWood")

from deadwood_mats import MATS   # noqa: E402  (numpy-free: the editor's Python reads it too)

class Mesh:
    """Triangles by material: one glb primitive each."""

    def __init__(self):
        self.parts = {}

    def add(self, mat, P, N, UV, T):
        p = self.parts.setdefault(mat, [[], [], [], [], 0])
        p[0].append(P); p[1].append(N); p[2].append(UV); p[3].append(T + p[4]); p[4] += len(P)

    def prims(self):
        out = []
        for mat, (P, N, UV, T, _) in self.parts.items():
            out.append({"material": MATS[mat], "attributes": {
                "POSITION": np.concatenate(P).astype(np.float32),
                "NORMAL": np.concatenate(N).astype(np.float32),
                "TEXCOORD_0": np.concatenate(UV).astype(np.float32)},
                "indices": np.concatenate(T).astype(np.uint32)})
        return out


def _frames(pts):
    """Parallel-transported (tangent, u, v) along a polyline."""
    t = np.gradient(pts, axis=0)
    t /= np.linalg.norm(t, axis=1, keepdims=True)
    ref = np.array([0, 1.0, 0]) if abs(t[0, 1]) < 0.9 else np.array([1.0, 0, 0])
    u = np.cross(t[0], ref); u /= np.linalg.norm(u)
    us = [u]
    for k in range(1, len(pts)):
        u = us[-1] - t[k] * np.dot(us[-1], t[k])
        u /= max(np.linalg.norm(u), 1e-9)
        us.append(u)
    U = np.array(us)
    V = np.cross(t, U)
    return t, U, V


def tube(M, mat, pts, radius, sides, rng, wobble=0.08, cap0=None, cap1=None, flare=None):
    """A bark tube along pts (k, 3) with radius (k): its rings wobble a little (not a turned post); caps
    (material names) close either end with a flat cut face."""
    k = len(pts)
    t, U, V = _frames(pts)
    a = np.linspace(0, 2 * math.pi, sides + 1)
    jit = 1 + rng.normal(0, wobble, (k, sides + 1)) * (1 if wobble else 0)
    jit[:, -1] = jit[:, 0]
    if flare is not None:
        jit *= flare
    r = radius[:, None] * jit
    ring = (np.cos(a)[None, :, None] * U[:, None] + np.sin(a)[None, :, None] * V[:, None])
    P = pts[:, None] + ring * r[..., None]
    N = ring
    along = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))])
    UV = np.stack([np.broadcast_to(a[None] * radius.mean(), (k, sides + 1)), np.broadcast_to(along[:, None], (k, sides + 1))], -1)
    idx = np.arange(k * (sides + 1)).reshape(k, sides + 1)
    q0, q1, q2, q3 = idx[:-1, :-1], idx[:-1, 1:], idx[1:, 1:], idx[1:, :-1]
    T = np.concatenate([np.stack([q0, q2, q1], -1).reshape(-1, 3), np.stack([q0, q3, q2], -1).reshape(-1, 3)])
    M.add(mat, P.reshape(-1, 3), N.reshape(-1, 3), UV.reshape(-1, 2), T)
    for end, cmat in ((0, cap0), (k - 1, cap1)):
        if not cmat:
            continue
        rim = P[end, :-1]
        c = rim.mean(0)
        n = -t[end] if end == 0 else t[end]
        Pc = np.concatenate([[c], rim])
        Nc = np.broadcast_to(n, Pc.shape)
        uvc = np.concatenate([[[0, 0]], (np.stack([np.cos(a[:-1]), np.sin(a[:-1])], -1) * radius[end])])
        s = sides
        tri = np.stack([np.zeros(s, int), 1 + np.arange(s), 1 + (np.arange(s) + 1) % s], -1)
        if end == 0:
            tri = tri[:, [0, 2, 1]]
        M.add(cmat, Pc, Nc, uvc, tri)
    return P


def grid(M, mat, P):
    """A surface from a (rings, sides, 3) grid of points, closed round the sides, with smooth normals (each point's
    the mean of its faces')."""
    k, n = P.shape[:2]
    idx = np.arange(k * n).reshape(k, n)
    i0, i1 = idx[:-1], np.roll(idx, -1, axis=1)[:-1]
    i2, i3 = np.roll(idx, -1, axis=1)[1:], idx[1:]
    T = np.concatenate([np.stack([i0, i1, i2], -1).reshape(-1, 3), np.stack([i0, i2, i3], -1).reshape(-1, 3)])
    V = P.reshape(-1, 3)
    fn = np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]])
    N = np.zeros_like(V)
    for c in range(3):
        np.add.at(N, T[:, c], fn)
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    a = np.linspace(0, 1, n, endpoint=False)
    UV = np.stack([np.broadcast_to(a[None] * 4.0, (k, n)), np.broadcast_to(np.linspace(0, 1, k)[:, None], (k, n))], -1)
    M.add(mat, V, N, UV.reshape(-1, 2), T)


def disc_plate(M, centre, normal, radius, thick, rng, sides=56):
    """A root plate torn up on edge: its face along `normal` (the old ground surface, toward the trunk) a turf of
    moss over a lumpy rim, its back (what was underground) a bulging, pitted mass of soil, smooth shaded."""
    n = normal / np.linalg.norm(normal)
    u = np.cross(n, [0, 1.0, 0]); u /= np.linalg.norm(u)
    v = np.cross(n, u)
    a = np.linspace(0, 2 * math.pi, sides, endpoint=False)
    ph = rng.uniform(0, 2 * math.pi, 4)
    # The outline: ragged (torn roots pull lobes out of it) and flatter at its foot, where it sits in its pit.
    rr = radius * (1 + 0.14 * np.sin(3 * a + ph[0]) + 0.08 * np.sin(7 * a + ph[1]) + rng.normal(0, 0.035, sides))
    rim = np.cos(a)[:, None] * u + np.sin(a)[:, None] * v

    def lumps(f, k, k_mid=False):
        # (Smooth toward the middle, where the grid's rings meet: no star of creases there.)
        w = np.sqrt(np.clip(np.minimum(f, 1 - f) * 4, 0, 1))[:, None] if k_mid else np.sqrt(f)[:, None]
        return (0.5 * np.sin(5 * a[None] + ph[2] + 3 * f[:, None]) * np.cos(4 * f[:, None] * math.pi + ph[3])
                + rng.normal(0, 0.35, (len(f), sides))) * k * w

    # Turf face: from its middle (where the trunk was) out to the rim, nearly flat, gently domed and lumpy.
    f = np.linspace(0.0, 1.0, 9)
    z = thick * (0.5 + 0.10 * (1 - f ** 2))[:, None] + lumps(f, thick * 0.05)
    front = centre + n * z[..., None] + rim[None] * (rr[None] * 0.94 * f[:, None])[..., None]
    grid(M, "Turf", front)
    # The rim and back: the turf's edge rolls over into soil, then the underside bulges out to its deepest at the
    # middle (the mass the roots held), pitted where stones fell out.
    g = np.linspace(0.0, 1.0, 12)
    out = 0.94 + 0.10 * np.sin(np.clip(g * 3.0, 0, 1) * math.pi / 2) * (1 - g) ** 0.5
    rad = rr[None] * (out * np.cos(np.clip(g - 0.15, 0, None) / 0.85 * math.pi / 2))[:, None]
    zb = thick * (0.5 - 1.0 * np.sin(np.clip(g, 0, 1) * math.pi / 2) - 0.55 * g ** 2)[:, None] + lumps(1 - g, thick * 0.12)
    zb[0] = z[-1]
    back = centre + n * zb[..., None] + rim[None] * rad[..., None]
    back[0] = front[-1]
    grid(M, "Soil", back)
    # Stones the roots tore up with them, half in the soil of the back and the rim.
    for _ in range(int(10 + radius * 8)):
        k_ = rng.integers(3, 11); s_ = rng.integers(0, sides)
        p = back[k_, s_]
        r = rng.uniform(0.04, 0.11) * radius
        stone(M, p - n * r * 0.3, r, rng)


def stone(M, c, r, rng, rings=7, sides=11):
    """A small lumpy stone (a squashed, jittered ball)."""
    th = np.linspace(0, math.pi, rings)[:, None]
    ph = np.linspace(0, 2 * math.pi, sides, endpoint=False)[None]
    d = np.stack([np.sin(th) * np.cos(ph), np.cos(th) * np.ones_like(ph), np.sin(th) * np.sin(ph)], -1)
    rad = r * (1 + rng.normal(0, 0.08, (rings, sides)))[..., None] * np.array([1.0, 0.7, 1.0])
    rad[0] = rad[0].mean(0); rad[-1] = rad[-1].mean(0)   # (its poles one point each: no pinched tips)
    grid(M, "Stone", c + d * rad)


def roots(M, base, up_axis, out_dirs, length, r0, rng, mat="Bark", droop=0.5, sides=5):
    """Buttress roots from `base`, each out along its direction and down (or, on a root plate, back)."""
    for d in out_dirs:
        L = length * rng.uniform(0.6, 1.2)
        s = np.linspace(0, 1, 6)
        pts = base[None] + d[None] * (s[:, None] * L) - up_axis[None] * (droop * L * s[:, None] ** 1.6)
        pts += rng.normal(0, 0.02, pts.shape) * s[:, None]
        tube(M, mat, pts, np.linspace(r0, r0 * 0.15, 6) * rng.uniform(0.7, 1.2), sides, rng, wobble=0.1)


def stump(seed, dia, tall, old=False, bog=False):
    """A felled tree's stump: a short trunk flaring into its roots, cut flat (a chainsaw's), or rotted and mossy,
    or a bleached, twisted bog pine that has stood in the peat for thousands of years."""
    rng = np.random.default_rng(seed)
    M = Mesh()
    r = dia / 2
    k = 7
    y = np.linspace(-0.12, tall, k)
    pts = np.stack([rng.normal(0, 0.01, k), y, rng.normal(0, 0.01, k)], -1)
    pts[-1, [0, 2]] = pts[-2, [0, 2]]   # (the saw cut level: its face follows the last step, so that step is straight up)
    if bog:
        pts[:, 0] += np.sin(y * 3) * 0.04
    flare = np.ones((k, 1))
    rad = r * (1 + 0.55 * np.exp(-(y + 0.12) / max(0.08, tall * 0.25)))
    bark = "Bleached" if bog else ("BarkGrey" if old else "Bark")
    top = "Bleached" if bog else ("CutOld" if old else "Cut")
    P = tube(M, bark, pts, rad, 12, rng, wobble=0.1 if not bog else 0.18, cap1=top, flare=flare)
    del P
    n = int(rng.integers(4, 7))
    ang = np.sort(rng.uniform(0, 2 * math.pi, n)) + rng.uniform(0, 1)
    dirs = np.stack([np.cos(ang), np.full(n, 0.0), np.sin(ang)], -1)
    roots(M, np.array([0, 0.05, 0]), np.array([0, 1.0, 0]), dirs, dia * (1.6 if not bog else 2.4), r * 0.45, rng,
          mat=bark, droop=0.35 if not bog else 0.15)
    if old:
        # Moss over the top and down one side.
        m = 40
        a = rng.uniform(0, 2 * math.pi, m); rr = np.sqrt(rng.uniform(0, 1, m)) * r * 0.95
        c = np.stack([np.cos(a) * rr, np.full(m, tall + 0.01), np.sin(a) * rr], -1)
        for p in c[: m // 3]:
            sz = rng.uniform(0.04, 0.09)
            q = np.array([[sz, 0, 0], [0, 0, sz], [-sz, 0, 0], [0, 0, -sz]]) + p
            M.add("Moss", q, np.tile([0, 1.0, 0], (4, 1)), q[:, [0, 2]], np.array([[0, 2, 1], [0, 3, 2]]))
    return M


def trunk_path(L, bend, rng, k):
    s = np.linspace(-0.5, 0.5, k)
    x = s * L
    z = bend * L * (1 - (2 * s) ** 2) * rng.choice([-1, 1]) + rng.normal(0, 0.01, k)
    return np.stack([x, np.zeros(k), z], -1), s


def log(seed, L, dia, broadleaf=False, mossy=False):
    """A fallen or left trunk lying on the ground along +x, its butt sawn (or snapped) at -x, its top at +x,
    with the stubs of its branches."""
    rng = np.random.default_rng(seed)
    M = Mesh()
    k = max(8, int(L * 1.5))
    pts, s = trunk_path(L, 0.012 if not broadleaf else 0.04, rng, k)
    rad = dia / 2 * (1 - 0.45 * (s + 0.5))
    pts[:, 1] = rad * 0.92      # resting on the ground, pressed in a little
    bark = "BarkGrey" if (mossy or broadleaf) else "Bark"
    tube(M, bark, pts, rad, 12, rng, wobble=0.05, cap0="CutOld" if mossy else "Cut", cap1="CutOld")
    # Branch stubs: spruce whorls up its length; a broadleaf limb's few heavy ones.
    nst = int(L * (2.2 if not broadleaf else 0.6))
    for _ in range(nst):
        u = rng.uniform(0.15, 0.95)
        i = int(u * (k - 1))
        p = pts[i]
        a = rng.uniform(0, 2 * math.pi)
        d = np.array([0.35, math.sin(a), math.cos(a)])
        if d[1] < -0.3:
            continue        # (the ones underneath broke off as it fell)
        d /= np.linalg.norm(d)
        ln = rng.uniform(0.15, 0.4) if not broadleaf else rng.uniform(0.6, 1.6)
        r0 = rad[i] * (0.18 if not broadleaf else 0.35)
        q = np.stack([p + d * rad[i] * 0.8, p + d * (rad[i] + ln * 0.5), p + d * (rad[i] + ln)])
        tube(M, bark, q, np.array([r0, r0 * 0.7, r0 * 0.4]), 5, rng, wobble=0.05, cap1="CutOld")
    if mossy:
        m = int(L * 10)
        u = rng.uniform(-0.45, 0.45, m)
        a = rng.normal(0, 0.6, m)
        rr = np.interp(u, s, rad)
        c = np.stack([u * L, np.interp(u, s, pts[:, 1]) + np.cos(a) * rr + 0.005, np.interp(u, s, pts[:, 2]) + np.sin(a) * rr], -1)
        for p, aa in zip(c, a):
            sz = rng.uniform(0.05, 0.12)
            nrm = np.array([0, math.cos(aa), math.sin(aa)])
            t1 = np.array([1.0, 0, 0]); t2 = np.cross(nrm, t1)
            q = p + np.array([t1 * sz, t2 * sz, -t1 * sz, -t2 * sz])
            M.add("Moss", q, np.tile(nrm, (4, 1)), q[:, [0, 2]], np.array([[0, 1, 2], [0, 2, 3]]))
    return M


def windblow(seed, L, dia, plate):
    """A spruce the wind pulled over by the roots: the trunk along +x, the root plate standing on edge at its butt
    (x = -L/2), torn soil and roots on its face. Its foot is the ground; the plate's lower third is in its pit."""
    rng = np.random.default_rng(seed)
    M = Mesh()
    k = max(8, int(L * 1.2))
    pts, s = trunk_path(L, 0.01, rng, k)
    rad = dia / 2 * (1 - 0.5 * (s + 0.5))
    # The butt is held up by the plate: the trunk lies on a slant down to the ground a third of the way along.
    lift = np.clip(0.42 - (s + 0.5), 0, None) / 0.42 * (plate * 0.55)
    pts[:, 1] = rad * 0.92 + lift
    tube(M, "Bark", pts, rad, 12, rng, wobble=0.05, cap1="CutOld")
    for _ in range(int(L * 1.6)):
        u = rng.uniform(0.2, 0.95); i = int(u * (k - 1)); p = pts[i]
        a = rng.uniform(0, 2 * math.pi)
        d = np.array([0.35, math.sin(a), math.cos(a)])
        if d[1] < -0.3:
            continue
        d /= np.linalg.norm(d)
        ln = rng.uniform(0.2, 0.5); r0 = rad[i] * 0.18
        q = np.stack([p + d * rad[i] * 0.8, p + d * (rad[i] + ln * 0.5), p + d * (rad[i] + ln)])
        tube(M, "Bark", q, np.array([r0, r0 * 0.7, r0 * 0.4]), 5, rng, wobble=0.05, cap1="CutOld")
    c = np.array([-L / 2 - 0.05, plate * 0.6, 0.0])
    disc_plate(M, c, np.array([1.0, 0, 0]), plate, plate * 0.28, rng)
    # Roots torn out round the plate's face, and the broken ones sticking out of its back.
    n = 22
    ang = np.linspace(0, 2 * math.pi, n, endpoint=False) + rng.uniform(0, 1)
    for a in ang:
        out = np.array([0, math.sin(a), math.cos(a)])
        base = c + out * plate * rng.uniform(0.3, 0.8) + np.array([0.15, 0, 0])
        dirs = [out * 0.8 + np.array([rng.uniform(-0.4, 0.1), 0, 0])]
        dirs = [d / np.linalg.norm(d) for d in dirs]
        roots(M, base, np.array([1.0, 0, 0]), dirs, plate * 0.45, 0.03, rng, droop=-0.1, sides=4)
    for _ in range(26):
        a = rng.uniform(0, 2 * math.pi)
        base = c + np.array([-0.25, math.sin(a), math.cos(a)]) * plate * rng.uniform(0.1, 0.6)
        roots(M, base, np.array([0, 1.0, 0]), [np.array([-1.0, rng.normal(0, 0.4), rng.normal(0, 0.4)]) / 1.15],
              plate * rng.uniform(0.25, 0.5), rng.uniform(0.025, 0.05), rng, droop=0.1, sides=5)
    return M


# name: (builder, shape, what it is[, trunk diameter at the butt, root plate radius]). shape: "stump" (stands, its top flat), "log" (lies along +x), "windblow"
# (a log with a root plate standing at its -x end).
MODELS = {
    "stump_spruce_a": (lambda: stump(301, 0.34, 0.32), "stump", "a spruce stump, sawn lately", 0.34),
    "stump_spruce_b": (lambda: stump(302, 0.42, 0.40), "stump", "a bigger spruce stump", 0.42),
    "stump_spruce_c": (lambda: stump(303, 0.26, 0.24), "stump", "a thin spruce stump (a thinning)", 0.26),
    "stump_old_a": (lambda: stump(311, 0.36, 0.22, old=True), "stump", "an old, rotting, mossy stump", 0.36),
    "stump_old_b": (lambda: stump(312, 0.48, 0.30, old=True), "stump", "a big old stump (a broadleaf's)", 0.48),
    "bogpine_a": (lambda: stump(321, 0.30, 0.35, bog=True), "stump", "a bleached bog pine stump", 0.30),
    "bogpine_b": (lambda: stump(322, 0.40, 0.22, bog=True), "stump", "a low, wide bog pine stump", 0.40),
    "log_spruce_a": (lambda: log(331, 6.0, 0.32), "log", "a spruce log (a left butt length)", 0.32),
    "log_spruce_b": (lambda: log(332, 9.0, 0.40), "log", "a long spruce trunk", 0.40),
    "log_mossy_a": (lambda: log(341, 5.0, 0.36, mossy=True), "log", "a mossy, rotting log", 0.36),
    "log_broadleaf_a": (lambda: log(351, 7.0, 0.50, broadleaf=True, mossy=True), "log", "a fallen oak or birch limb", 0.50),
    "windblow_a": (lambda: windblow(361, 11.0, 0.40, 1.3), "windblow", "a blown spruce on its root plate", 0.40, 1.3),
    "windblow_b": (lambda: windblow(362, 14.0, 0.46, 1.6), "windblow", "a big blown spruce", 0.46, 1.6),
}


def build(name):
    return MODELS[name][0]()


def bounds(M):
    P = np.concatenate([np.concatenate(p[0]) for p in M.parts.values()])
    return P.min(0), P.max(0)


def spec(name, M):
    """The model's numbers for make_rocks.py's deadwood.json."""
    lo, hi = bounds(M)
    shape = MODELS[name][1]
    out = {"shape": shape, "height": round(float(hi[1]), 3), "low": round(float(lo[1]), 3)}
    if shape == "stump":
        out["radius"] = round(float(max(hi[0] - lo[0], hi[2] - lo[2]) / 2), 3)
        out["trunk"] = round(MODELS[name][3] / 2, 3)   # the cut top's radius
    else:
        out["length"] = round(float(hi[0] - lo[0]), 3)
        out["radius"] = round(float(out["length"] / 2), 3)
        # The trunk's radius at its middle (the lying collider and what a wheel climbs), and the root plate's.
        out["trunk"] = round(MODELS[name][3] / 2 * 0.75, 3)
        if shape == "windblow":
            out["plate"] = MODELS[name][4]
    return out


def write(out=OUT):
    os.makedirs(out, exist_ok=True)
    for name in MODELS:
        write_glb(os.path.join(out, name + ".glb"), name, build(name).prims(), generator="Dead Iron UE Tools/map/deadwood_models.py")


def _same(a, b, tol=0.005):
    """Two glbs alike: the same materials and primitives, every vertex attribute within `tol` (numpy's float maths
    differs in the last bits between versions and machines, so not byte for byte)."""
    from glb import read_glb, accessor
    ja, ba = read_glb(a)
    jb, bb = read_glb(b)
    if [m["name"] for m in ja["materials"]] != [m["name"] for m in jb["materials"]]:
        return False
    pa, pb = ja["meshes"][0]["primitives"], jb["meshes"][0]["primitives"]
    if len(pa) != len(pb):
        return False
    for x, y in zip(pa, pb):
        for k in x["attributes"]:
            u, v = accessor(ja, ba, x["attributes"][k]), accessor(jb, bb, y["attributes"].get(k, -1)) if k in y["attributes"] else None
            if v is None or u.shape != v.shape or not np.allclose(u, v, atol=tol):
                return False
        if not np.array_equal(accessor(ja, ba, x["indices"]), accessor(jb, bb, y["indices"])):
            return False
    return True


def check():
    import tempfile
    with tempfile.TemporaryDirectory() as d:
        write(d)
        bad = [n for n in MODELS if not os.path.exists(os.path.join(OUT, n + ".glb"))
               or not _same(os.path.join(d, n + ".glb"), os.path.join(OUT, n + ".glb"))]
    if bad:
        sys.exit("deadwood models differ from deadwood_models.py (run it): %s" % ", ".join(bad))
    print("deadwood models: %d, as made" % len(MODELS))


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    if a.check:
        check()
    else:
        write()
        print(json.dumps({n: MODELS[n][1] for n in MODELS}))
