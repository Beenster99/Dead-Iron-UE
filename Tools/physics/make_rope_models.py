"""The ropes' models (Docs/Physics.md): one length of each kind of line, laid end to end along a Chaos rope's
beads as spline meshes by Physics/DIRope. Plain Python + numpy (Tools/shed/meshkit.py), written to
Data/Physics/Models/<name>.glb; Tools/physics/ue_import_ropes.py brings them into /Game/Physics/Ropes as
SM_Rope_<Name>.

Each model runs along +x (glTF's own axes, metres), one bead length of its rope long (Data/Physics/ropes.json
beadCm), so a link of the rope shows it at its real size. Its pattern repeats a whole number of times along
that length, so one length runs on into the next without a seam:
  wire     6x19 steel wire rope: six strands laid round a core, each strand's own wires twisted the other way
           (11 mm, lay about 7.5 diameters)
  braid    a kinetic rope's double braid: two sets of strands crossing over and under (24 mm)
  webbing  a recovery strap's flat polyester webbing with its raised edges (75 x 4 mm)
  chain    grade 80 lifting chain: links each turned a quarter to the last (8 mm wire, 24 mm pitch)
  lead     a rubber mains lead with its faint moulding ribs (9 mm)
  hose     an air or washer hose with its braid showing through the rubber (16 mm)

    python3 Tools/physics/make_rope_models.py            # writes them
    python3 Tools/physics/make_rope_models.py --check    # fails if a committed model is out of date
"""
import json
import math
import os
import sys

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "Tools", "shed"))
import meshkit  # noqa: E402

OUT = os.path.join(ROOT, "Data", "Physics", "Models")


def ropes():
    return json.load(open(os.path.join(ROOT, "Data", "Physics", "ropes.json"), encoding="utf-8"))["ropes"]


def bead_m(model):
    """The bead length (m) of the first rope drawn with this model."""
    for r in ropes().values():
        if r["model"] == model:
            return r["beadCm"] / 100.0, r["diaCm"] / 100.0
    raise SystemExit("no rope uses %s" % model)


def helix(length, radius, turns, phase, samples):
    """Points on a helix round +x: radius, whole turns over length, starting at angle phase."""
    pts = []
    for k in range(samples + 1):
        t = k / samples
        a = phase + 2 * math.pi * turns * t
        pts.append((t * length, radius * math.cos(a), radius * math.sin(a)))
    return pts


def wire(m):
    L, d = bead_m("SM_Rope_Wire")
    R = d / 2.0
    lays = max(1, round(L / (7.5 * d)))
    core = R * 0.34
    m.sweep("steel", [(x, 0, 0) for x in np.linspace(0, L, 8)], [core * 0.98] * 8, segs=10, caps=False)
    sr = R * 0.33      # a strand's radius
    at = R - sr        # its middle's distance from the rope's
    for s in range(6):
        ph = 2 * math.pi * s / 6
        path = helix(L, at, lays, ph, lays * 10)
        # (Each strand a little flattened where it beds against its neighbours, as a laid rope's are.)
        m.sweep("steel", path, [sr] * len(path), segs=7, caps=False, squash=0.92)


def braid(m):
    L, d = bead_m("SM_Rope_Braid")
    R = d / 2.0
    turns = max(1, round(L / (3.2 * d)))
    m.sweep("rope", [(x, 0, 0) for x in np.linspace(0, L, 8)], [R * 0.8] * 8, segs=16, caps=False)
    for s in range(6):
        for hand in (1, -1):
            ph = 2 * math.pi * s / 6 + (math.pi / 6 if hand < 0 else 0.0)
            pts, rad = [], []
            n = turns * 14
            for k in range(n + 1):
                t = k / n
                a = ph + hand * 2 * math.pi * turns * t
                # Over and under: each strand rises and dips as it crosses the other set's.
                lift = 0.07 * R * math.cos(6 * a + (0 if hand > 0 else math.pi))
                r = R * 0.84 + lift
                pts.append((t * L, r * math.cos(a), r * math.sin(a)))
                rad.append(R * 0.26)
            m.sweep("rope", pts, rad, segs=5, caps=False, squash=0.55)


def webbing(m):
    L, w = bead_m("SM_Rope_Webbing")
    t = 0.004
    # The band, its middle a touch thinner than its edges (the woven edges stand proud).
    m.box("webbing", (0, -t / 2, -w / 2 + 0.004), (L, t / 2, w / 2 - 0.004))
    for side in (-1, 1):
        z = side * (w / 2 - 0.002)
        m.sweep("webbing", [(x, 0, z) for x in np.linspace(0, L, 4)], [0.0028] * 4, segs=8, caps=False, squash=0.9)
    # The weave's ribs across it, every 4 mm, very low.
    n = int(round(L / 0.004))
    for k in range(n):
        x = (k + 0.5) * L / n
        m.box("webbing", (x - 0.0008, t / 2, -w / 2 + 0.005), (x + 0.0008, t / 2 + 0.0004, w / 2 - 0.005))


def chain(m):
    L, d = bead_m("SM_Rope_Chain")
    pitch = 3.0 * d                         # inside length of a link
    n = max(1, int(round(L / pitch)))
    pitch = L / n
    wr = d / 2.0                            # the link's wire radius
    R = 1.75 * d / 2.0                      # half its outside width, less the wire
    for k in range(n):
        cx = (k + 0.5) * pitch
        if k % 2 == 0:
            m.torus("chain", (cx, 0, 0), (1, 0, 0), (0, 1, 0), R * 0.55, wr, stretch=pitch - R * 0.2, segs=20, tube=8)
        else:
            m.torus("chain", (cx, 0, 0), (1, 0, 0), (0, 0, 1), R * 0.55, wr, stretch=pitch - R * 0.2, segs=20, tube=8)


def ribbed(m, model, slot, ribs_per_m, rib):
    L, d = bead_m(model)
    R = d / 2.0
    n = 64
    xs = np.linspace(0, L, n + 1)
    ribs = max(1, round(L * ribs_per_m))
    rad = [R * (1.0 + rib * math.cos(2 * math.pi * ribs * x / L)) for x in xs]
    m.sweep(slot, [(x, 0, 0) for x in xs], rad, segs=14, caps=False)


def hose(m):
    """Its braid showing through the rubber: the surface rises and falls in a diamond pattern (two helices
    crossing), drawn by the tube's own radius, not more tubes."""
    L, d = bead_m("SM_Rope_Hose")
    R = d / 2.0
    turns = max(1, round(L / 0.03))
    n, segs = 72, 16
    xs = np.linspace(0, L, n + 1)
    p, nn, idx = m._slot("rubber")
    base = len(p)
    for x in xs:
        for j in range(segs + 1):
            a = 2 * math.pi * j / segs
            ph = 2 * math.pi * turns * x / L
            bump = 0.025 * (math.cos(6 * a - 6 * ph) + math.cos(6 * a + 6 * ph)) * 0.5
            r = R * (1.0 + bump)
            p.append(np.array([x, r * math.cos(a), r * math.sin(a)]))
            nn.append(np.array([0.0, math.cos(a), math.sin(a)]))
    for k in range(n):
        for j in range(segs):
            q = base + k * (segs + 1) + j
            q2 = q + segs + 1
            idx.extend([q, q + 1, q2, q + 1, q2 + 1, q2])


MODELS = {
    "SM_Rope_Wire": wire,
    "SM_Rope_Braid": braid,
    "SM_Rope_Webbing": webbing,
    "SM_Rope_Chain": chain,
    "SM_Rope_Lead": lambda m: ribbed(m, "SM_Rope_Lead", "rubber", 200, 0.012),
    "SM_Rope_Hose": hose,
}


def build(name):
    m = meshkit.Mesh()
    MODELS[name](m)
    return m


def main():
    check = "--check" in sys.argv
    os.makedirs(OUT, exist_ok=True)
    stale = []
    used = {r["model"] for r in ropes().values()}
    for name in sorted(used):
        if name not in MODELS:
            raise SystemExit("ropes.json names %s: no builder for it here" % name)
    for name in sorted(MODELS):
        m = build(name)
        path = os.path.join(OUT, name + ".glb")
        if check:
            tmp = path + ".check"
            m.write_glb(tmp, name)
            same = os.path.exists(path) and open(tmp, "rb").read() == open(path, "rb").read()
            os.remove(tmp)
            if not same:
                stale.append(name)
            continue
        m.write_glb(path, name)
        tris = sum(len(I) // 3 for (_, _, _, I) in m.arrays().values())
        lo = np.min([P.min(axis=0) for (P, _, _, _) in m.arrays().values()], axis=0)
        hi = np.max([P.max(axis=0) for (P, _, _, _) in m.arrays().values()], axis=0)
        print("%-16s %6d triangles, %s m" % (name, tris, " x ".join("%.3f" % v for v in hi - lo)))
    if stale:
        print("rope models out of date (run Tools/physics/make_rope_models.py): " + ", ".join(stale))
        sys.exit(1)
    if check:
        print("rope models up to date (%d)" % len(MODELS))


if __name__ == "__main__":
    main()
