"""Dead Iron's hill beasts (environment plan E7, Docs/Wildlife.md): Scottish Blackface sheep, red deer and roe deer, made
here for being seen at a distance (the person, 17 Dec: "maybe only seen at distance"), in the poses ADIWildlife flips
between: standing, grazing, alert (head up), lying, and a walk and a run of four frames each. Numpy only, from a seed,
so the files are the same on every machine (--check rebuilds them in memory and compares).

  ewe          Blackface ewe, about 1.25 m nose to tail, 0.65 m at the shoulder: off-white fleece weathered grey and
               yellow, the black face and legs with their white flashes, curled horns
  lamb         the same at 0.6, a cleaner fleece, no horns
  hind         red deer hind, 1.9 m long, 1.1 m at the shoulder: red-brown, the pale buff rump, a dark short tail
  stag         red deer stag, 2.1 m, 1.2 m: darker, the shaggy neck, branching antlers
  roe          roe deer, 1.15 m, 0.7 m: foxy red, black nose, the white rump; roe_buck with his short three-point antlers

Models SM_Beast_<kind>_<pose>[_<variant>] with _LOD1 (about a quarter of the triangles) and _LOD2 (a silhouette of a
couple of hundred): pose stand, graze, alert, lie, walk0..walk3, run0..run3 (a trot for the sheep, the deer's gallop).
Frame: the map tools' (x along the beast, nose +x; y up; z across), metres, the feet at y = 0 under the middle.
Vertex colour RGB the coat (linear), A dirt; drawn with M_DIWildlife (Tools/map/ue_wildlife.py).

    python Tools/wildlife/make_beasts.py            # writes Data/Env/Wildlife/Beasts/*.glb and beasts.json
    python Tools/wildlife/make_beasts.py --check    # the files in git are what this makes
"""
import json
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "env", "torque_shed"))
import buttertubs_stone as ST            # noqa: E402
from export_buttertubs import write_glb  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(ROOT, "Data", "Env", "Wildlife", "Beasts")

POSES = ["stand", "graze", "alert", "lie", "walk0", "walk1", "walk2", "walk3", "run0", "run1", "run2", "run3"]
LODS = {0: (1.0, 8), 1: (0.5, 6), 2: (0.25, 4)}   # (sphere resolution, tube sides)


def srgb(h):
    c = np.array([int(h[i:i + 2], 16) / 255.0 for i in (1, 3, 5)])
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


class Kind:
    def __init__(self, name, **k):
        self.name = name
        self.length = 1.9        # body (rump to chest), m
        self.height = 1.1        # at the shoulder
        self.girth = 0.42        # body width
        self.depth = 0.5         # body height
        self.neck = 0.55         # neck length
        self.neck_r = (0.16, 0.1)
        self.head = (0.36, 0.12, 0.1)   # half sizes x, y, z (the head's own frame, nose +x)
        self.leg_r = (0.06, 0.035, 0.03)
        self.tail = 0.15
        self.stride = 0.35       # hip swing at the walk (radians)
        self.run = "gallop"
        self.coat = "#7a4a2a"
        self.dark = "#3a2416"
        self.belly = "#b89070"
        self.rump = "#d8c098"
        self.leg = "#4a3020"
        self.face = None
        self.antlers = 0         # points a side
        self.horns = False
        self.fleece = False
        self.mane = False
        self.poses = POSES
        self.variants = 2
        self.__dict__.update(k)


KINDS = [
    Kind("ewe", length=0.95, height=0.65, girth=0.5, depth=0.46, neck=0.28, neck_r=(0.16, 0.11), head=(0.15, 0.085, 0.075),
         leg_r=(0.05, 0.03, 0.028), tail=0.12, stride=0.4, run="trot", coat="#bdb6a2", dark="#9a9282", belly="#8a8272",
         rump="#bdb6a2", leg="#141210", face="blackface", horns=True, fleece=True, variants=3),
    Kind("lamb", length=0.55, height=0.42, girth=0.3, depth=0.28, neck=0.2, neck_r=(0.1, 0.07), head=(0.1, 0.06, 0.05),
         leg_r=(0.03, 0.02, 0.018), tail=0.1, stride=0.45, run="trot", coat="#ddd8cc", dark="#c8c2b4", belly="#bab4a6",
         rump="#ddd8cc", leg="#141210", face="blackface", fleece=True,
         poses=["stand", "graze", "lie", "walk0", "walk1", "walk2", "walk3", "run0", "run1", "run2", "run3"]),
    Kind("hind", length=1.15, height=1.1, girth=0.4, depth=0.5, neck=0.46, neck_r=(0.15, 0.09), head=(0.22, 0.09, 0.075),
         leg_r=(0.055, 0.03, 0.025), tail=0.14, coat="#7a4428", dark="#4e2c1a", belly="#a07858", rump="#d8c098", leg="#4a2c1a"),
    Kind("stag", length=1.3, height=1.2, girth=0.48, depth=0.58, neck=0.6, neck_r=(0.22, 0.12), head=(0.25, 0.1, 0.085),
         leg_r=(0.065, 0.035, 0.03), tail=0.14, coat="#6a3a22", dark="#3a2214", belly="#8a6448", rump="#d0b890", leg="#3a2214",
         antlers=5, mane=True),
    Kind("roe", length=0.72, height=0.7, girth=0.26, depth=0.32, neck=0.3, neck_r=(0.08, 0.055), head=(0.15, 0.06, 0.05),
         leg_r=(0.035, 0.02, 0.016), tail=0.0, stride=0.4, coat="#9a4a22", dark="#6a3418", belly="#b8885a", rump="#f0ece0",
         leg="#7a4a2a"),
    Kind("roe_buck", length=0.74, height=0.72, girth=0.27, depth=0.33, neck=0.35, neck_r=(0.085, 0.058), head=(0.15, 0.062, 0.05),
         leg_r=(0.036, 0.02, 0.016), tail=0.0, stride=0.4, coat="#94461f", dark="#643016", belly="#b8885a", rump="#f0ece0",
         leg="#7a4a2a", antlers=3, variants=1),
]


# --- gaits -------------------------------------------------------------------------------------------------
# Each leg's phase offset (0..1 of the cycle): left fore, right fore, left hind, right hind.
GAITS = {"walk": (0.25, 0.75, 0.0, 0.5), "trot": (0.0, 0.5, 0.5, 0.0), "gallop": (0.0, 0.1, 0.5, 0.6)}


def leg_angles(kind, pose, fore, side):
    """(swing at the hip or shoulder, bend at the knee or hock) in radians: + swings the foot forward."""
    if pose.startswith("walk") or pose.startswith("run"):
        run = pose.startswith("run")
        frame = int(pose[-1])
        gait = kind.run if run else "walk"
        off = GAITS[gait][(0 if fore else 2) + (0 if side < 0 else 1)]
        ph = 2 * math.pi * (frame / 4.0 + off)
        amp = kind.stride * (1.6 if run else 1.0) * (1.2 if gait == "gallop" else 1.0)
        swing = amp * math.sin(ph)
        lift = max(0.0, math.cos(ph))          # the leg coming forward is lifted: its knee bends
        bend = (0.9 if run else 0.5) * lift
        return swing, bend
    if pose == "graze":
        return (0.12 if fore else -0.05), 0.05
    return 0.0, 0.0


def body_frame(kind, pose, frame=0):
    """(body's middle height, its pitch) for the pose: the gallop rocks it, grazing tips it a little forward."""
    y = kind.height - kind.depth * 0.35
    pitch = 0.0
    if pose == "lie":
        return kind.depth * 0.55, 0.0
    if pose.startswith("run"):
        f = int(pose[-1])
        if kind.run == "gallop":
            pitch = 0.12 * math.sin(2 * math.pi * f / 4.0)
            y += kind.height * 0.06 * max(0.0, math.sin(2 * math.pi * f / 4.0 + 0.6))
        else:
            y += kind.height * 0.03 * abs(math.sin(2 * math.pi * f / 4.0))
    if pose == "graze":
        pitch = -0.04
    return y, pitch


def head_pose(kind, pose):
    """The neck's angle up from the body's line (radians) and the head's pitch (radians, nose down -)."""
    return {"graze": (-1.05, -1.25), "alert": (0.95, -0.35), "lie": (0.6, -0.25), "stand": (0.55, -0.45)}.get(
        pose, (0.3, -0.35) if pose.startswith("run") else (0.45, -0.5))


def coat_colour(kind, P, centre, rng, variant, w):
    """The coat at each point: back darker, belly paler, the rump patch, a little mottling."""
    base, dark, belly, rump = (srgb(c) for c in (kind.coat, kind.dark, kind.belly, kind.rump))
    shade = 1.0 + 0.08 * (variant - 1) if kind.fleece else 1.0 + 0.04 * (variant - 0.5)
    rel = P - centre
    up = np.clip(rel[:, 1] / (kind.depth * 0.5), -1, 1)
    c = base[None, :] * np.ones((len(P), 1))
    c = c + (dark - base)[None, :] * np.clip(up, 0, 1)[:, None] * 0.5
    c = c + (belly - base)[None, :] * np.clip(-up, 0, 1)[:, None] * 0.8
    back = np.clip((-rel[:, 0] / (kind.length * 0.5) - 0.65) / 0.35, 0, 1) * np.clip(1 - np.abs(up - 0.1), 0, 1)
    c = c + (rump - c) * back[:, None]
    if kind.fleece:   # the weather on a fleece: yellow on the back, grey round the belly
        c = c * (1 + 0.12 * w(P * 0.6))[:, None]
        c = c + (srgb("#a89a70") - c) * (np.clip(up, 0, 1) * 0.25)[:, None]
    else:
        c = c * (1 + 0.05 * w(P * 2.0))[:, None]
    return np.clip(c * shade, 0, 1)


def add(M, P, T, rgb, dirt=0.1, uv=None):
    col = np.zeros((len(P), 4))
    col[:, :3] = rgb
    col[:, 3] = dirt
    M.add(P, T, col, P[:, [0, 1]] if uv is None else uv)


def ellipsoid(res, size, R, at, e=(0.85, 0.9)):
    nu = max(4, int(round(res[0])))
    nv = max(6, int(round(res[1])))
    P = ST._unit(nu, nv, e[0], e[1]) * np.asarray(size)
    return P @ R.T + at, ST._topology(nu, nv), P


def antler(M, base, side, points, scale, sides, rgb):
    """A red deer's (or a roe buck's) antler: a beam back and up with tines off its front."""
    beam = [base]
    a = np.array([-0.35, 1.0, 0.45 * side]); a /= np.linalg.norm(a)
    p = base.copy()
    n = max(2, points)
    for k in range(n):
        bend = np.array([0.06 * (k - n / 2), 0.0, -0.05 * side * k / n])
        p = p + (a + bend) * scale / n
        beam.append(p.copy())
    beam = np.array(beam)
    P, T = ST.tube(beam, np.linspace(0.035, 0.012, len(beam)) * scale / 0.9, sides)
    add(M, P, T, rgb, 0.2)
    for k in range(1, n):
        q = beam[k]
        tip = q + np.array([0.6, 0.55 if k > 1 else 0.15, 0.1 * side]) * scale * (0.32 - 0.03 * k)
        P, T = ST.tube(np.array([q, tip]), [0.02 * scale / 0.9, 0.008 * scale / 0.9], max(3, sides - 1))
        add(M, P, T, rgb, 0.2)


def build(kind, pose, lod, variant):
    rng = np.random.default_rng(sum(map(ord, kind.name)) * 31 + variant)
    res_k, sides = LODS[lod]
    M = ST.Mesh()
    w = ST.Waves(np.random.default_rng(7 + variant), 12, (2.0, 10.0), 1.0)
    y, pitch = body_frame(kind, pose)
    Rb = ST.rot_xyz(0, 0, pitch)
    centre = np.array([0.0, y, 0.0])
    # The body: a long, deep barrel, deeper at the chest; a fleece lumpier and rounder.
    nu, nv = 16 * res_k, 24 * res_k
    P = ST._unit(max(4, int(nu)), max(6, int(nv)), 0.85 if kind.fleece else 0.8, 0.9) * [kind.length * 0.5, kind.depth * 0.5, kind.girth * 0.5]
    chest = np.clip(P[:, 0] / (kind.length * 0.5), -1, 1)
    P[:, 1] *= 1.0 + 0.12 * chest
    P[:, 1] += 0.03 * kind.depth * chest
    if kind.fleece and lod < 2:
        nrm = P / np.maximum(np.linalg.norm(P, axis=1, keepdims=True), 1e-9)
        P += nrm * (np.abs(w(P)) * kind.depth * 0.08)[:, None]
    Pw = P @ Rb.T + centre
    add(M, Pw, ST._topology(max(4, int(nu)), max(6, int(nv))), coat_colour(kind, Pw, centre, rng, variant, w), 0.15)
    front = centre + Rb @ np.array([kind.length * 0.42, kind.depth * 0.18, 0.0])
    rear = centre + Rb @ np.array([-kind.length * 0.42, kind.depth * 0.12, 0.0])

    # The neck and head.
    up, hp = head_pose(kind, pose)
    nd = Rb @ np.array([math.cos(up), math.sin(up), 0.0])
    neck_end = front + nd * kind.neck
    if pose == "graze":
        neck_end[1] = max(neck_end[1], kind.head[1] * 1.2 + 0.03)
    path = np.linspace(front - nd * kind.neck * 0.15, neck_end, 5)
    radii = np.linspace(kind.neck_r[0] * (1.25 if kind.mane else 1.0), kind.neck_r[1], 5)
    Pn, Tn = ST.tube(path, radii, max(5, sides + 2))
    add(M, Pn, Tn, coat_colour(kind, Pn, centre, rng, variant, w) * (0.75 if kind.mane else 1.0), 0.1)
    Rh = ST.rot_xyz(0, 0, hp)
    hx, hy, hz = kind.head
    head_c = neck_end + Rh @ np.array([hx * 0.7, 0.0, 0.0])
    Ph = ST._unit(max(4, int(8 * res_k)), max(6, int(12 * res_k)), 0.8, 0.85) * [hx, hy, hz]
    Ph[:, 1] *= 1 - 0.35 * np.clip(Ph[:, 0] / hx, 0, 1)   # tapering to the nose
    Ph[:, 2] *= 1 - 0.3 * np.clip(Ph[:, 0] / hx, 0, 1)
    Hw = Ph @ Rh.T + head_c
    hc = np.tile(srgb(kind.coat) * 0.85, (len(Ph), 1))
    nose = Ph[:, 0] > hx * 0.75
    hc[nose] = srgb("#141010")
    if kind.face == "blackface":
        hc[:] = srgb("#121010")
        flash = (Ph[:, 0] > hx * 0.2) & (Ph[:, 0] < hx * 0.75) & (Ph[:, 1] > 0) & (np.abs(Ph[:, 2]) < hz * 0.45)
        if variant % 2 == 0:
            hc[flash] = srgb("#b8b0a0")    # (some ewes have the white blaze)
    elif not kind.fleece:
        hc[(Ph[:, 1] < -hy * 0.2) & (Ph[:, 0] > 0)] = srgb(kind.belly)
    add(M, Hw, ST._topology(max(4, int(8 * res_k)), max(6, int(12 * res_k))), hc, 0.05)
    # Ears: up when alert, back otherwise.
    ear_up = 0.9 if pose == "alert" else 0.4
    for side in (-1, 1):
        e0 = head_c + Rh @ np.array([-hx * 0.55, hy * 0.6, side * hz * 0.6])
        ed = Rh @ np.array([-0.4, ear_up, side * (0.5 if not kind.fleece else 1.0)])
        ed /= np.linalg.norm(ed)
        el = hx * (0.6 if not kind.fleece else 0.45)
        Pe, Te = ST.tube(np.array([e0, e0 + ed * el]), [hz * 0.35, hz * 0.12], max(3, sides - 2))
        add(M, Pe, Te, srgb("#121010") if kind.face else srgb(kind.dark), 0.05)
        if kind.horns and lod < 2:
            a = np.linspace(0, 1.5 * math.pi, max(5, int(12 * res_k)))
            rad = hy * 0.9 * (1 - 0.4 * a / a[-1])
            hp_ = np.stack([-hx * 0.4 - np.sin(a) * rad, hy * 0.6 + np.cos(a) * rad - hy * 0.9, side * (hz * 0.7 + a * 0.015)], 1)
            Pr, Tr = ST.tube(hp_ @ Rh.T + head_c, np.linspace(0.022, 0.007, len(a)), max(3, sides - 2))
            add(M, Pr, Tr, srgb("#8a7a60"), 0.2)
        if kind.antlers:
            base = head_c + Rh @ np.array([-hx * 0.35, hy * 0.85, side * hz * 0.45])
            antler(M, base, side, kind.antlers if lod < 2 else 2, kind.height * (0.72 if kind.antlers > 3 else 0.3), max(3, sides - 2),
                   srgb("#5a4a38"))

    # The legs: shoulder/hip -> knee/hock -> hoof, from the pose's swing and bend.
    lie = pose == "lie"
    for fore in (True, False):
        for side in (-1, 1):
            root = (front if fore else rear) + Rb @ np.array([-kind.length * 0.06 if fore else kind.length * 0.04,
                                                             -kind.depth * 0.3, side * kind.girth * 0.28])
            if lie:
                # Folded under: a short upper leg down, the lower leg tucked along the ground.
                knee = root + np.array([0.12 * kind.height if fore else -0.05 * kind.height, -root[1] + 0.06, 0.0])
                foot = knee + np.array([(-0.25 if fore else 0.28) * kind.height, 0.0, side * 0.02])
                foot[1] = 0.04
            else:
                swing, bend = leg_angles(kind, pose, fore, side)
                L = root[1]
                upper, lower = L * 0.48, L * 0.52
                d1 = np.array([math.sin(swing), -math.cos(swing), 0.0])
                knee = root + d1 * upper
                # A fore leg's knee bends back (the foot goes back), a hind's hock forward.
                b = bend * (1 if fore else -1)
                d2 = np.array([math.sin(swing - b), -math.cos(swing - b), 0.0])
                foot = knee + d2 * lower
            Pl, Tl = ST.tube(np.array([root, knee, foot]), list(kind.leg_r), max(3, sides - 2))
            lc = np.tile(srgb(kind.leg), (len(Pl), 1))
            if kind.face == "blackface":
                lc[(Pl[:, 1] < knee[1]) & (Pl[:, 1] > foot[1] + 0.06)] = srgb("#c0b8a8") if variant % 3 == 1 else srgb(kind.leg)
            else:
                lc[Pl[:, 1] > knee[1]] = coat_colour(kind, Pl[Pl[:, 1] > knee[1]], centre, rng, variant, w)
            lc[Pl[:, 1] < foot[1] + 0.05] = srgb("#0c0a08")   # the hoof
            add(M, Pl, Tl, lc, 0.5)
    # The tail.
    if kind.tail > 0:
        t0 = rear + Rb @ np.array([-kind.length * 0.05, kind.depth * 0.15, 0.0])
        Pt, Tt = ST.tube(np.array([t0, t0 + Rb @ np.array([-0.3, -1.0, 0.0]) * kind.tail]), [kind.girth * 0.08, kind.girth * 0.05],
                         max(3, sides - 2))
        add(M, Pt, Tt, srgb(kind.dark) if not kind.fleece else srgb(kind.coat) * 0.9, 0.2)
    P, T, N, C, U = M.arrays()
    # (lying: nothing below the ground)
    P[:, 1] = np.maximum(P[:, 1], -0.02)
    return P, T, N, C, U


def name_of(kind, pose, variant, lod):
    v = "" if kind.variants == 1 else "_%d" % variant
    return "SM_Beast_%s_%s%s%s" % (kind.name, pose, v, "" if lod == 0 else "_LOD%d" % lod)


def make_all(out=None):
    out = out or OUT
    os.makedirs(out, exist_ok=True)
    rows = {}
    for kind in KINDS:
        info = {"poses": kind.poses, "variants": kind.variants, "length": kind.length, "height": kind.height, "tris": {}}
        for pose in kind.poses:
            for v in range(kind.variants):
                for lod in (0, 1, 2):
                    P, T, N, C, U = build(kind, pose, lod, v)
                    nm = name_of(kind, pose, v, lod)
                    write_glb(os.path.join(out, nm + ".glb"), P.astype(np.float32), T, N.astype(np.float32), C, nm, U.astype(np.float32))
                    if v == 0:
                        info["tris"].setdefault(pose, []).append(int(len(T)))
        rows[kind.name] = info
        print("%-9s %s" % (kind.name, " ".join("%s %d/%d/%d" % (p, *info["tris"][p]) for p in kind.poses[:4])))
    spec = {"note": "Tools/wildlife/make_beasts.py: the beasts' models (ADIWildlife); lod screen sizes for Tools/map/ue_wildlife.py",
            "hand_lods": [0.06, 0.015], "kinds": rows}
    json.dump(spec, open(os.path.join(out, "beasts.json"), "w"), indent=1)
    return rows


if __name__ == "__main__":
    if "--check" in sys.argv[1:]:
        import glbcheck   # noqa: E402
        glbcheck.check("beast models", OUT, make_all)
    else:
        make_all()
