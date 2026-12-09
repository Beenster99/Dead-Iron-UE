"""Collision boxes for the truck parts whose own simple collision would fill a load space.

Every part mesh is imported with one simple collision (Tools/vehicles/ue_import_vehicles.py: a box for a
small part or a panel, else one 26-sided hull). On a Chaos truck the shown parts are welded into her body
(Vehicle/DITruck.cpp SetupBody), so a hollow part's single hull (her 'fixed' frame, a bed with sides, a tilt's
hoops, a hard body) is a solid block through her bed: anything put on the floor starts inside it and Chaos
throws it out (9 Dec, build 30 reruns: a generator set on the Ranger's bed thrown 3.7 m up).

This builds collision from each such part's real pieces instead: its surface voxelised (8 cm), each voxel's
box shrunk to the triangles inside it, the boxes merged two by two where that adds the least empty space,
never into a load space (her floor and roof, Data/Sim/Vehicles/<kind>.json loadFloor/roofLoad), until the
part is within its budget. Written to Data/Vehicles/<kind>/collision.json, in the part's own glTF frame
(metres, about its pivot): the game welds these boxes in place of the mesh's collision (Docs/TruckPhysics.md
"Collision from real pieces").

    python -I Tools/vehicles/part_collision.py            # every kind
    python -I Tools/vehicles/part_collision.py ranger     # some
    python -I Tools/vehicles/part_collision.py --check    # only say which parts would fill a load space (CI)

Needs numpy, scipy and trimesh (pip install numpy scipy trimesh networkx). Frames: vehicle.json's glTF frame
(x left, y up, z forward, origin on the ground between the axles); the sim's load spaces are the same
metres with z the other way (her back is +z).
"""
import json
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
VOXEL = 0.08          # m
MIN_PART = 0.30       # parts smaller than this every way are never welded (DITruck IsBodyPart)
MARGIN = 0.03         # a load space starts this far above its floor and in from its edges
SPACE_HIGH = 0.6      # and goes this high
INTRUDE = 0.02        # m3 of a load space a part's collision may take beyond its real pieces before it counts as filling it
BUDGET = {"fixed": 40, "shell": 40}
BUDGET_DEFAULT = 16
# Parts whose mesh is drawn over a load space but never welded (or not shown by default) still get boxes when
# they're hollow, so they're right the day they're fitted.
ALWAYS = ("hoops", "upg_canvasTilt", "upg_hardBody")


def kinds():
    out = []
    for k in sorted(os.listdir(os.path.join(ROOT, "Data", "Vehicles"))):
        if os.path.isfile(os.path.join(ROOT, "Data", "Vehicles", k, "vehicle.json")):
            out.append(k)
    return out


def spaces(kind):
    """Her load spaces as boxes in the glTF frame: [(lo, hi, word)]."""
    p = os.path.join(ROOT, "Data", "Sim", "Vehicles", kind + ".json")
    if not os.path.isfile(p):
        return []
    j = json.load(open(p, encoding="utf-8"))
    out = []
    for key in ("loadFloor", "roofLoad"):
        s = j.get(key)
        if not isinstance(s, dict) or "x" not in s or "z" not in s:
            continue
        x, y, (z0, z1) = float(s["x"]), float(s["y"]), s["z"]
        lo = [-x + MARGIN, y + MARGIN, -float(z1) + MARGIN]
        hi = [x - MARGIN, y + SPACE_HIGH, -float(z0) - MARGIN]
        out.append((lo, hi, s.get("word", key)))
    out += deck_spaces(j)
    return out


DECK_HIGH = 1.8       # a deck's space goes this high over its rails (a truck driven up them, her body clear)
DECK_STEP = 0.1       # m: the deck's slope from her ramps' hinge to its crest, as slices this long


def deck_spaces(j):
    """A lorry's deck (Sim/Haul/Deck.h): the room over her rails from her ramps' hinge, up the slope to its crest,
    and along the flat to the headboard's stop, the width of her ramps, so a truck driven up them meets nothing
    but the rails (0.13.0 playtest: her shell's one box stood 1.1 m over the deck and a Scout stopped at it)."""
    d = j.get("deck")
    if not isinstance(d, dict):
        return []
    hz, hh = (d.get("hinge") or [7.3, 0.95])[:2]
    cz, ch = (d.get("crest") or [6.0, 1.35])[:2]
    stop = float(d.get("stop", 2.15))
    w = float(d.get("rampX", 0.8)) + float(d.get("rampWidth", 0.6)) / 2.0

    def rail(z):
        if z >= hz:
            return hh
        if z <= cz:
            return ch
        return ch + (hh - ch) * (z - cz) / max(1e-6, hz - cz)

    out = []
    z = float(hz)
    while z > cz + 1e-6:
        z1 = max(float(cz), z - DECK_STEP)
        floor = min(rail(z), rail(z1)) + MARGIN
        out.append(([-w, floor, -z], [w, floor + DECK_HIGH, -z1], "deck"))
        z = z1
    if cz > stop:
        out.append(([-w, ch + MARGIN, -float(cz)], [w, ch + MARGIN + DECK_HIGH, -stop], "deck"))
    return out


def overlap(alo, ahi, blo, bhi):
    import numpy as np
    d = np.minimum(ahi, bhi) - np.maximum(alo, blo)
    return float(np.prod(np.clip(d, 0, None), axis=-1)) if d.ndim == 1 else np.prod(np.clip(d, 0, None), axis=-1)


def load_mesh(kind, part):
    import trimesh
    m = trimesh.load(os.path.join(ROOT, "Data", "Vehicles", kind, part["file"]), force="scene").to_geometry()
    m.merge_vertices()
    return m


def own_collision_fills(m, piv, sp):
    """How much of each load space the part's imported collision takes (m3): a box if it is small or thin,
    else its convex hull (the importer's 26-sided hull holds at least that)."""
    import numpy as np
    lo, hi = m.bounds + piv
    dims = sorted(hi - lo)
    thin = dims[0] < 0.2 * dims[2]
    fills = []
    for slo, shi, word in sp:
        slo, shi = np.array(slo), np.array(shi)
        if thin:
            fills.append(overlap(lo, hi, slo, shi))
            continue
        if overlap(lo, hi, slo, shi) <= 0:
            fills.append(0.0)
            continue
        # The hull's share of the space, on a 5 cm grid.
        g = [np.arange(slo[i] + 0.025, shi[i], 0.05) for i in range(3)]
        pts = np.stack(np.meshgrid(*g, indexing="ij"), -1).reshape(-1, 3)
        from scipy.spatial import ConvexHull
        eq = ConvexHull(m.vertices).equations
        inside = np.all((pts - piv) @ eq[:, :3].T + eq[:, 3] <= 1e-9, axis=1)
        fills.append(float(inside.sum()) * 0.05 ** 3)
    return fills


def greedy(occ):
    """A voxel grid as boxes: runs along k, grown along j then i."""
    occ = occ.copy()
    out = []
    nx, ny, nz = occ.shape
    for i in range(nx):
        for j in range(ny):
            k = 0
            while k < nz:
                if not occ[i, j, k]:
                    k += 1
                    continue
                k1 = k
                while k1 + 1 < nz and occ[i, j, k1 + 1]:
                    k1 += 1
                j1 = j
                while j1 + 1 < ny and occ[i, j1 + 1, k:k1 + 1].all():
                    j1 += 1
                i1 = i
                while i1 + 1 < nx and occ[i1 + 1, j:j1 + 1, k:k1 + 1].all():
                    i1 += 1
                occ[i:i1 + 1, j:j1 + 1, k:k1 + 1] = False
                out.append((i, j, k, i1 + 1, j1 + 1, k1 + 1))
                k = k1 + 1
    return out


def boxes_of(m, piv, sp, budget):
    """The part's boxes in the vehicle frame: (lo, hi) arrays."""
    import numpy as np
    v = m.voxelized(VOXEL)
    origin = np.asarray(v.translation) - VOXEL / 2.0
    pts = np.vstack([m.sample(max(30000, int(m.area / (VOXEL * VOXEL) * 24))), m.vertices])
    lo, hi = [], []
    for (i0, j0, k0, i1, j1, k1) in greedy(v.matrix):
        a = origin + np.array([i0, j0, k0]) * VOXEL
        b = origin + np.array([i1, j1, k1]) * VOXEL
        inside = pts[np.all((pts >= a - 1e-6) & (pts <= b + 1e-6), axis=1)]
        if len(inside) == 0:
            continue
        p, q = inside.min(0), inside.max(0)
        mid = (p + q) / 2
        half = np.maximum((q - p) / 2, 0.01)   # 2 cm thick at least
        lo.append(mid - half + piv)
        hi.append(mid + half + piv)
    lo, hi = np.array(lo), np.array(hi)
    slo = np.array([s[0] for s in sp]).reshape(-1, 3)
    shi = np.array([s[1] for s in sp]).reshape(-1, 3)

    def into(l, h):
        """How much of every load space a box takes (m3), summed."""
        if len(slo) == 0:
            return np.zeros(len(l)) if l.ndim == 2 else 0.0
        if l.ndim == 1:
            return float(sum(overlap(l, h, slo[s], shi[s]) for s in range(len(slo))))
        return sum(overlap(l, h, slo[s], shi[s]) for s in range(len(slo)))

    vol = np.prod(hi - lo, axis=1)
    took = into(lo, hi)
    while len(lo) > budget:
        n = len(lo)
        ulo = np.minimum(lo[:, None, :], lo[None, :, :])
        uhi = np.maximum(hi[:, None, :], hi[None, :, :])
        uvol = np.prod(uhi - ulo, axis=2)
        cost = uvol - vol[:, None] - vol[None, :]
        # Never further into a load space than the two boxes already were, give or take a litre (a tool chest
        # bolted in her bed, or the load she carries, is really there; the space between two things is not).
        if len(slo):
            uinto = sum(overlap(ulo, uhi, slo[s], shi[s]) for s in range(len(slo)))
            cost = np.where(uinto > took[:, None] + took[None, :] + 0.001, np.inf, cost)
        cost[np.arange(n), np.arange(n)] = np.inf
        cost = np.where(np.tri(n, dtype=bool), np.inf, cost)
        k = int(np.argmin(cost))
        i, j = divmod(k, n)
        if not np.isfinite(cost[i, j]):
            break
        lo[i], hi[i] = ulo[i, j], uhi[i, j]
        vol[i] = uvol[i, j]
        took[i] = into(lo[i], hi[i])
        keep = np.ones(n, bool)
        keep[j] = False
        lo, hi, vol, took = lo[keep], hi[keep], vol[keep], took[keep]
    return lo, hi


def run(kind, check):
    import numpy as np
    veh = json.load(open(os.path.join(ROOT, "Data", "Vehicles", kind, "vehicle.json"), encoding="utf-8"))
    sp = spaces(kind)
    out = {"_doc": "Made by Tools/vehicles/part_collision.py: boxes [cx, cy, cz, hx, hy, hz] (centre and half size, metres) in each part's glTF frame about its pivot, welded in place of the part mesh's own collision on a Chaos truck.", "voxel": VOXEL, "parts": {}}
    bad = []
    for p in veh["parts"]:
        b = p.get("bounds")
        # (A deck lorry's shell is welded too and lies over her deck: it gets its boxes. Other shells don't.)
        skip = ("wheels", "running", "fixtures") if any(w == "deck" for _, _, w in sp) else ("shell", "wheels", "running", "fixtures")
        if not b or p.get("group") in skip:
            continue
        size = [b["max"][i] - b["min"][i] for i in range(3)]
        if max(size) < MIN_PART:
            continue
        piv = np.array(p.get("pivot") or [0, 0, 0], dtype=float)
        if not sp and p["id"] not in ALWAYS:
            continue
        m = load_mesh(kind, p)
        fills = own_collision_fills(m, piv, sp) if sp else []
        if not any(f > INTRUDE for f in fills) and p["id"] not in ALWAYS:
            continue
        # What of that is really there (a rack, a tool chest, a lamp bar: things lie on them) and what is only
        # the hull's fill: the part's fine boxes, unmerged.
        flo, fhi = boxes_of(m, piv, sp, 10 ** 9)
        real = [sum(overlap(a, c, np.array(sp[i][0]), np.array(sp[i][1])) for a, c in zip(flo, fhi)) for i in range(len(sp))]
        # (Summed by space: a deck is many slices.)
        byword = {}
        for i, f in enumerate(fills):
            byword[sp[i][2]] = byword.get(sp[i][2], 0.0) + max(0.0, f - real[i])
        filled = [(w, v) for w, v in byword.items() if v > INTRUDE]
        if not filled and p["id"] not in ALWAYS:
            continue
        if filled:
            bad.append("%s %s fills %s" % (kind, p["id"], ", ".join("%s (%.0f L more than its pieces)" % (w, f * 1000) for w, f in filled)))
        if check:
            continue
        lo, hi = boxes_of(m, piv, sp, BUDGET.get(p["id"], BUDGET_DEFAULT))
        rows = []
        for a, c in zip(lo, hi):
            mid, half = (a + c) / 2 - piv, (c - a) / 2
            rows.append([round(float(x), 4) for x in list(mid) + list(half)])
        left = [(sp[i][2], sum(overlap(a, c, np.array(sp[i][0]), np.array(sp[i][1])) for a, c in zip(lo, hi))) for i in range(len(sp))]
        out["parts"][p["id"]] = {"boxes": rows}
        print("%s %s: %d boxes; in her load spaces now: %s (its pieces: %s)" % (kind, p["id"], len(rows),
              ", ".join("%s %.1f L" % (w, v * 1000) for w, v in left) or "none", ", ".join("%.1f L" % (v * 1000) for v in real) or "-"))
    if not check:
        path = os.path.join(ROOT, "Data", "Vehicles", kind, "collision.json")
        if out["parts"]:
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                json.dump(out, f, indent=1)
                f.write("\n")
        elif os.path.exists(path):
            os.remove(path)
    return bad


def main(argv):
    check = "--check" in argv
    want = [a for a in argv if not a.startswith("--")] or kinds()
    bad = []
    for k in want:
        bad += run(k, check)
    for line in bad:
        print(("FILLS: " if check else "was filling: ") + line)
    if check:
        # (A part listed in collision.json is welded as its boxes, so its own collision doesn't count.)
        listed = set()
        for k in want:
            p = os.path.join(ROOT, "Data", "Vehicles", k, "collision.json")
            if os.path.isfile(p):
                listed |= {k + " " + n for n in json.load(open(p, encoding="utf-8"))["parts"]}
        missing = [l for l in bad if " ".join(l.split(" ")[:2]) not in listed]
        for l in missing:
            print("NO BOXES FOR: " + l + " (run Tools/vehicles/part_collision.py " + l.split(" ")[0] + ")")
        return 1 if missing else 0
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
