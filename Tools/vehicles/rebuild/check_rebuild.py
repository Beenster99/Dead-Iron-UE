#!/usr/bin/env python3
"""The vehicle rebuild's "nothing changed" checks (Docs/VehicleRebuild.md).

A rebuilt truck (Data/Vehicles/<kind>/, made in Blender) must come apart, drive, take upgrades and
be diagnosed exactly as the truck it replaces (Data/Vehicles/<kind>/, exported from Dead Iron). Before any
truck was rebuilt, the old one was written down in a lock, Data/Vehicles/_lock/<kind>.json: every
part's name, place, pivot, hinge, fixings, weight, what it hangs on, its surface tags and its outline; the
truck's weight, centre of mass and axles (Data/Sim/Vehicles/<kind>.json) and its upgrade fitting points
(points.json). This compares a rebuilt truck with its lock and fails on any difference that
Data/Vehicles/<kind>/changes.json does not allow (with the reason, e.g. the person asking for the
Scout's roof to go back to its original height). It also fails if any piece of the rebuilt truck hangs in
the air (floating.py), or the truck is over its triangle budget.

    python3 Tools/vehicles/rebuild/check_rebuild.py                 # every rebuilt kind (CI)
    python3 Tools/vehicles/rebuild/check_rebuild.py --kind scout     # one
    python3 Tools/vehicles/rebuild/check_rebuild.py --lock scout     # write a lock from Data/Vehicles (once, before rebuilding)
    python3 Tools/vehicles/rebuild/check_rebuild.py --floating ranger   # list what hangs in the air on the old truck

Plain Python and numpy; no Blender, no Unreal.
"""
import argparse
import hashlib
import json
import os
import sys
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import floating  # noqa: E402
import outline  # noqa: E402
from meshes import KINDS, TRAILERS, ROOT, VEH, load_mesh, on_truck, placed  # noqa: E402

NEW = os.environ.get("DI_REBUILD_DIR") or os.path.join(ROOT, "Data", "Vehicles")   # (the self-test points it elsewhere)
LOCKS = os.path.join(ROOT, "Data", "Vehicles", "_lock")
FLEET = os.path.join(ROOT, "Data", "Vehicles", "fleet_changes.json")

POS_TOL = 0.005        # metres: pivots, hinges, grips, bolts, eyes, wheels, fitting points ("a few mm")
BOUNDS_TOL = 0.005     # metres: a part's box against the old one
MESH_BOX_TOL = 0.01    # metres: the .glb's own box against the bounds vehicle.json says (the importer's same_box)
OUTLINE_TOL = 1        # cells of 1 cm an outline may move (weld beads, rivet heads, plate edges)
OUTLINE_MARGIN = 0.05  # metres of grid kept round a part's old box, so growth shows in its outline
# Triangle budget (Nanite on for opaque parts; see the doc): whole truck, one part, and see-through
# slots (glass and lamp lenses are not Nanite, and are drawn twice).
BUDGET_TRUCK = 3_000_000
BUDGET_PART = 600_000
BUDGET_CLEAR = 20_000
CLEAR_TAGS = ("glass", "lamp_lens", "lamp_red", "lamp_amber")

# Part fields a rebuild may change freely (its mesh's own numbers and its looks).
# ("about": an upgrade's words in the parts book, rewritten 15 Dec 2026 when vehicles became "it": not the truck.)
FREE = {"file", "triangles", "bounds", "wholeBounds", "surfaces", "maker", "about"}
# Part fields that are positions in metres: compared within POS_TOL, not exactly.
POSITIONS = {"pivot", "grip", "bolts", "eye", "hinge", "foot", "beams", "boltOut", "instances", "pivotUE"}
# Vehicle fields that must not change (vehicle.json); "parts" and "levers" are compared one by one.
VEHICLE_KEYS = ("kind", "frame", "wheels", "wheelRadius", "wheelWidth", "mass", "upgradeAllowanceKg")
SIM_KEYS = ("mass", "com", "inertia", "axles", "track", "wheel", "trailer")


def load(path):
    with open(path) as f:
        return json.load(f)


def num_equal(a, b, tol, path, out):
    """Compare two JSON values; numbers within tol (pivotUE in cm: tol*100)."""
    if isinstance(a, (int, float)) and isinstance(b, (int, float)) and not isinstance(a, bool) and not isinstance(b, bool):
        if abs(a - b) > tol:
            out.append("%s: was %s, now %s" % (path, a, b))
        return
    if isinstance(a, dict) and isinstance(b, dict):
        for k in sorted(set(a) | set(b)):
            if k not in a or k not in b:
                out.append("%s.%s: %s" % (path, k, "added" if k not in a else "gone"))
            else:
                num_equal(a[k], b[k], tol, "%s.%s" % (path, k), out)
        return
    if isinstance(a, list) and isinstance(b, list):
        if len(a) != len(b):
            out.append("%s: had %d entries, now %d" % (path, len(a), len(b)))
            return
        for i, (x, y) in enumerate(zip(a, b)):
            num_equal(x, y, tol, "%s[%d]" % (path, i), out)
        return
    if a != b:
        out.append("%s: was %s, now %s" % (path, json.dumps(a)[:80], json.dumps(b)[:80]))


def contract(part):
    """The part's fields a rebuild must keep (all but FREE), and its surface tags."""
    c = {k: v for k, v in part.items() if k not in FREE}
    c["tags"] = sorted({s["tag"] for s in part.get("surfaces", [])})
    c["paintable"] = sorted({s["tag"] for s in part.get("surfaces", []) if s.get("paintable")})
    return c


def truck_triangles(kind_dir, parts, only=None):
    Vs, Fs, base = [], [], 0
    per = {}
    for p in parts:
        f = p.get("file")
        if not f or not on_truck(p) or (only and p["id"] not in only):
            continue
        path = os.path.join(kind_dir, f)
        if not os.path.exists(path):
            continue
        m = load_mesh(path)
        per[p["id"]] = (p, m)
        V, F, _ = placed(m, p)
        Vs.append(V)
        Fs.append(F + base)
        base += len(V)
    if not Vs:
        return np.zeros((0, 3)), np.zeros((0, 3), dtype=np.int64), per
    return np.vstack(Vs), np.vstack(Fs), per


def part_outlines(p, m):
    b = p.get("bounds")
    pv = np.array(p.get("pivot", [0, 0, 0]), dtype=float)
    if not b or m is None or m.triangles == 0 or p.get("instances") or p.get("onPlates"):
        return None
    lo = np.round(np.array(b["min"]) - pv - OUTLINE_MARGIN, 4)
    hi = np.round(np.array(b["max"]) - pv + OUTLINE_MARGIN, 4)
    s = outline.silhouettes(m.V, m.F, lo, hi)
    return {"lo": [round(float(x), 4) for x in lo], "hi": [round(float(x), 4) for x in hi],
            "views": {k: outline.pack(g) for k, (o, g) in s.items()}}


# --------------------------------------------------------------------------------------------- lock

def write_lock(kind):
    src = os.path.join(VEH, kind)
    v = load(os.path.join(src, "vehicle.json"))
    sim_p = os.path.join(ROOT, "Data", "Sim", "Vehicles", "%s.json" % kind)
    sim = load(sim_p) if os.path.exists(sim_p) else {}
    pts_p = os.path.join(src, "points.json")
    pts = load(pts_p) if os.path.exists(pts_p) else {}
    V, F, per = truck_triangles(src, v["parts"])
    lo = np.round(V.min(0) - 0.1, 4)
    hi = np.round(V.max(0) + 0.1, 4)
    s = outline.silhouettes(V, F, lo, hi)
    parts = {}
    for p in v["parts"]:
        e = {"contract": contract(p), "bounds": p.get("bounds")}
        pm = per.get(p["id"])
        if pm:
            e["outline"] = part_outlines(*pm)
            e["triangles"] = pm[1].triangles
        parts[p["id"]] = e
    groups, _ = floating.check(list(per.values()))
    lock = {
        "kind": kind,
        "about": "What the rebuilt %s must keep (Tools/vehicles/rebuild/check_rebuild.py). Written from "
                 "Data/Vehicles/%s before the rebuild; don't edit by hand." % (kind, kind),
        "made": time.strftime("%Y-%m-%d"),
        "sourceHash": hashlib.sha1(open(os.path.join(src, "vehicle.json"), "rb").read()).hexdigest(),
        "vehicle": {k: v.get(k) for k in VEHICLE_KEYS},
        "sim": {k: sim.get(k) for k in SIM_KEYS},
        "points": pts.get("points", []),
        "levers": [{k: x for k, x in lv.items() if k not in FREE} for lv in v.get("levers", [])],
        "parts": parts,
        "outline": {"lo": [round(float(x), 4) for x in lo], "hi": [round(float(x), 4) for x in hi],
                    "views": {k: outline.pack(g) for k, (o, g) in s.items()}},
        "floatingBefore": groups,
    }
    os.makedirs(LOCKS, exist_ok=True)
    out = os.path.join(LOCKS, "%s.json" % kind)
    with open(out, "w") as f:
        json.dump(lock, f, indent=1, sort_keys=False)
        f.write("\n")
    print("lock %s: %d parts, %d pieces hanging in the air on the old truck -> %s"
          % (kind, len(parts), len(groups), os.path.relpath(out, ROOT)))


# --------------------------------------------------------------------------------------------- check

class Allow:
    def __init__(self, kind):
        p = os.path.join(NEW, kind, "changes.json")
        d = load(p) if os.path.exists(p) else {}
        fleet = load(FLEET) if os.path.exists(FLEET) else {}
        # Parts whose old mesh was only refined (blender/refine_rest.py lists them beside the truck's own changes).
        r = os.path.join(NEW, kind, "refined.json")
        rd = load(r) if os.path.exists(r) else {}
        d = dict(d, allow=d.get("allow", []) + rd.get("allow", []), floating=d.get("floating", []) + rd.get("floating", []))
        self.entries = [e for e in fleet.get("allow", []) if not e.get("only")] + d.get("allow", [])
        self.floating = fleet.get("floating", []) + d.get("floating", [])
        # Surface tags a rebuilt part may gain (finish_vehicle.py adds them to its surfaces): {(part or "*", tag)}.
        self.added = {(e.get("part"), e.get("tag")) for e in fleet.get("addSurfaces", []) + d.get("addSurfaces", [])}
        # Parts left out of the whole truck's outline (their own outline is allowed to change).
        self.outline_skip = {x for e in fleet.get("allow", []) + d.get("allow", []) for x in e.get("only", [])}
        for e in self.entries + self.floating + fleet.get("addSurfaces", []) + d.get("addSurfaces", []):
            if not str(e.get("why", "")).strip():
                raise SystemExit("%s: every allowed change needs a why: %s" % (os.path.relpath(p, ROOT), e))
        self.used = set()

    def ok(self, part, field):
        for i, e in enumerate(self.entries):
            if e.get("part") in (part, "*") and (field in e.get("fields", []) or "*" in e.get("fields", [])):
                self.used.add(i)
                return True
        return False

    def added_tag(self, part, tag):
        return (part, tag) in self.added or ("*", tag) in self.added

    def floating_ok(self, parts):
        for i, e in enumerate(self.floating):
            if set(parts) <= set(e.get("parts", [])):
                return True
        return False


def check_kind(kind, do_floating=True):
    bad = []
    lock_p = os.path.join(LOCKS, "%s.json" % kind)
    if not os.path.exists(lock_p):
        return ["%s: no lock (run --lock %s from the old truck first)" % (kind, kind)]
    lock = load(lock_p)
    d = os.path.join(NEW, kind)
    v = load(os.path.join(d, "vehicle.json"))
    allow = Allow(kind)

    def fail(part, field, msg):
        if not allow.ok(part, field):
            bad.append("%s %s: %s" % (kind, part, msg))

    # The truck as a whole.
    for k in VEHICLE_KEYS:
        diffs = []
        num_equal(lock["vehicle"].get(k), v.get(k), POS_TOL, k, diffs)
        for m in diffs:
            fail("_truck", k, m)
    sim_p = os.path.join(ROOT, "Data", "Sim", "Vehicles", "%s.json" % kind)
    sim = load(sim_p) if os.path.exists(sim_p) else {}
    for k in SIM_KEYS:
        diffs = []
        num_equal(lock["sim"].get(k), sim.get(k), POS_TOL, "sim." + k, diffs)
        for m in diffs:
            fail("_truck", "sim", m)
    pts_p = os.path.join(d, "points.json")
    if not os.path.exists(pts_p):
        pts_p = os.path.join(VEH, kind, "points.json")
    pts = load(pts_p).get("points", []) if os.path.exists(pts_p) else []
    diffs = []
    num_equal(lock["points"], pts, POS_TOL, "points", diffs)
    for m in diffs:
        fail("_truck", "points", "upgrade fitting " + m)
    diffs = []
    num_equal(lock["levers"], [{k: x for k, x in lv.items() if k not in FREE} for lv in v.get("levers", [])], POS_TOL, "levers", diffs)
    for m in diffs:
        fail("_truck", "levers", m)

    # Every part.
    now = {p["id"]: p for p in v["parts"]}
    for pid in lock["parts"]:
        if pid not in now:
            fail(pid, "gone", "part gone (same part names)")
    for pid in now:
        if pid not in lock["parts"]:
            fail(pid, "added", "new part not in the old truck")
    total = 0
    clear_parts = []
    for pid, p in now.items():
        L = lock["parts"].get(pid)
        if not L:
            continue
        c = contract(p)
        all_tags = list(c["tags"])
        c["tags"] = [t for t in c["tags"] if t in L["contract"].get("tags", []) or not allow.added_tag(pid, t)]
        old = L["contract"]
        for k in sorted(set(old) | set(c)):
            if k in FREE:
                continue
            diffs = []
            tol = POS_TOL * 100 if k == "pivotUE" else POS_TOL if k in POSITIONS else 1e-6
            num_equal(old.get(k), c.get(k), tol, k, diffs)
            for m in diffs:
                fail(pid, k, m)
        ob, nb = L.get("bounds"), p.get("bounds")
        if ob and nb:
            dmax = max(abs(a - b) for a, b in zip(ob["min"] + ob["max"], nb["min"] + nb["max"]))
            if dmax > BOUNDS_TOL:
                fail(pid, "bounds", "box moved %.1f mm from the old one (limit %.0f mm)" % (dmax * 1000, BOUNDS_TOL * 1000))
        f = p.get("file")
        if not f:
            continue
        path = os.path.join(d, f)
        if not os.path.exists(path):
            fail(pid, "file", "no mesh %s" % f)
            continue
        m = load_mesh(path)
        if m.triangles == 0:
            fail(pid, "file", "mesh is empty")
            continue
        total += m.triangles * max(1, len((p.get("instances") or {}).get("matrices", [])))
        if m.triangles > BUDGET_PART:
            fail(pid, "budget", "%d triangles (limit %d a part)" % (m.triangles, BUDGET_PART))
        clear = int(np.isin(m.tags, CLEAR_TAGS).sum())
        if clear > BUDGET_CLEAR:
            clear_parts.append(pid)
            fail(pid, "budget", "%d glass/lens triangles (limit %d: not Nanite)" % (clear, BUDGET_CLEAR))
        mats = set(t for t in m.materials)
        if mats != set(all_tags):
            fail(pid, "tags", "mesh materials %s are not the part's surface tags %s" % (sorted(mats), all_tags))
        if nb and not (p.get("instances") or p.get("onPlates")):
            pv = np.array(p["pivot"])
            mlo, mhi = m.V.min(0) + pv, m.V.max(0) + pv
            dm = max(np.abs(mlo - nb["min"]).max(), np.abs(mhi - nb["max"]).max())
            if dm > MESH_BOX_TOL:
                bad.append("%s %s: the mesh's box is %.1f mm off the bounds in vehicle.json (the importer re-imports by box)" % (kind, pid, dm * 1000))
        lo = L.get("outline")
        if lo:
            s = outline.silhouettes(m.V, m.F, np.array(lo["lo"]), np.array(lo["hi"]))
            for view, (o, g) in s.items():
                og = outline.unpack(lo["views"][view])
                grew, lost = outline.compare(og, g, OUTLINE_TOL)
                if grew or lost:
                    fail(pid, "outline", "outline from the %s changed: %d cm² more, %d cm² less" % (view, grew, lost))
    if total > BUDGET_TRUCK:
        fail("_truck", "budget", "%d triangles (limit %d a truck)" % (total, BUDGET_TRUCK))

    # The whole truck's outline, and nothing hanging in the air.
    V, F, per = truck_triangles(d, v["parts"])
    lo = lock["outline"]
    s = outline.silhouettes(V, F, np.array(lo["lo"]), np.array(lo["hi"]))
    skip = None
    if allow.outline_skip & set(per):
        # The parts allowed to change shape, as they were and as they are, masked out of both outlines.
        Vk, Fk, _ = truck_triangles(d, v["parts"], only=allow.outline_skip)
        skip = outline.silhouettes(Vk, Fk, np.array(lo["lo"]), np.array(lo["hi"]))
        old_skip = {}
        for pid in allow.outline_skip:
            L = lock["parts"].get(pid, {})
            ob = L.get("bounds")
            if ob:
                bx = np.array([ob["min"], ob["max"]])
                old_skip[pid] = bx
    for view, (o, g) in s.items():
        og = outline.unpack(lo["views"][view])
        if skip is not None:
            mask = outline.dilate(skip[view][1], 2)
            a, b = dict(outline.VIEWS)[view]
            for bx in old_skip.values():
                i0 = np.floor((bx[0, [a, b]] - o) / outline.CELL).astype(int) - 2
                i1 = np.ceil((bx[1, [a, b]] - o) / outline.CELL).astype(int) + 2
                mask[max(0, i0[0]):max(0, i1[0]), max(0, i0[1]):max(0, i1[1])] = True
            og = og & ~mask
            g = g & ~mask
        grew, lost = outline.compare(og, g, OUTLINE_TOL)
        if grew or lost:
            fail("_truck", "outline", "outline from the %s changed: %d cm² more, %d cm² less (silhouette)" % (view, grew, lost))
    if do_floating:
        groups, _ = floating.check(list(per.values()))
        for g in groups:
            if not allow.floating_ok(g["parts"]):
                bad.append("%s: hangs in the air: %s, %d triangles at %s (size %s m, at least %.0f mm from the body)"
                           % (kind, "+".join(g["parts"]), g["triangles"], g["at"], g["size"], 1000 * (g["gapAtLeast"] or 0)))
    return bad


def rebuilt_kinds():
    if not os.path.isdir(NEW):
        return []
    return [k for k in sorted(os.listdir(NEW)) if os.path.exists(os.path.join(NEW, k, "vehicle.json"))]


def _check_one(kf):
    k, fl = kf
    t = time.time()
    b = check_kind(k, fl)
    print("%s: %s (%.0f s)" % (k, "same as the old truck" if not b else "%d differences" % len(b), time.time() - t), flush=True)
    return b


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--kind", action="append")
    ap.add_argument("--lock", nargs="*", help="write locks from Data/Vehicles (no names: all nine)")
    ap.add_argument("--floating", nargs="*", help="list what hangs in the air on the old trucks")
    ap.add_argument("--no-floating", action="store_true")
    ap.add_argument("--jobs", type=int, default=1, help="trucks checked at once (the floating check is slow)")
    a = ap.parse_args()
    if a.lock is not None:
        for k in a.lock or KINDS:
            write_lock(k)
        return 0
    if a.floating is not None:
        from meshes import part_meshes
        for k in a.floating or KINDS:
            groups, n = floating.check(part_meshes(k))
            print("%s: %d pieces, %d groups hang in the air" % (k, n, len(groups)))
            for g in groups:
                print("  %s: %d triangles at %s, size %s, >= %.0f mm off" % ("+".join(g["parts"]), g["triangles"], g["at"], g["size"], 1000 * (g["gapAtLeast"] or 0)))
        return 0
    # Every kind with a lock must be a known truck, and the locks themselves present for all nine.
    bad = []
    for k in KINDS:
        if not os.path.exists(os.path.join(LOCKS, "%s.json" % k)):
            bad.append("%s: no lock in Data/Vehicles/_lock" % k)
    kinds = a.kind or rebuilt_kinds()
    for k in kinds:
        if k not in KINDS + TRAILERS:
            bad.append("%s: not a kind in Data/Vehicles/kinds.json" % k)
    known = [(k, not a.no_floating) for k in kinds if k in KINDS + TRAILERS]
    if a.jobs > 1 and len(known) > 1:
        import multiprocessing
        with multiprocessing.Pool(min(a.jobs, len(known))) as pool:
            for b in pool.imap_unordered(_check_one, known):
                bad += b
    else:
        for kf in known:
            bad += _check_one(kf)
    if not kinds:
        print("no rebuilt trucks yet (Data/Vehicles/<kind>/vehicle.json); locks checked")
    for b in bad:
        print("FAIL " + b)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
