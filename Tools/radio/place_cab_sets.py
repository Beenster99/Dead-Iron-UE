#!/usr/bin/env python3
"""Where each truck's CB set hangs under her dash (Docs/Director.md "The sets"): plain Python + numpy.

For every kind with a seat in Data/Vehicles/cabs.json it looks under her dash, in her real model
(Data/Vehicles/<kind>/<kind>_assembled.glb), for a place for the cab set (Data/Radio/Models/models.json,
made by Tools/radio/blender_cb_sets.py) where:
  * the set, its bracket, its mic and the cord's loop (its bounds, plus 3 mm) touch none of her;
  * there is something of hers within 3 cm over the bracket's top to screw it to (the dash's underside);
  * it is clear of every cab control's reach and of the line from her driver's eye to each control;
  * it sits on the passenger's side of the wheel, its front turned toward the driver (at most 35 degrees).
Of those it takes the one highest up, then nearest the dash's front edge, then nearest the middle. A small
open cab with no room under her dash has it hung overhead instead (from her roof or screen rail), where it
must also keep out of the driver's view ahead.

    python3 Tools/radio/place_cab_sets.py           write Data/Radio/cab_sets.json
    python3 Tools/radio/place_cab_sets.py --check   only check that what's committed is what this finds

Design frame (cabs.json's): metres, x right, y up from the ground, -z forward, origin midway between her
axles. The set's own frame (Blender's): front +x, z up; its origin, the bracket's top, goes at "mount".
Its front is turned to face "yaw" degrees from her +z (toward the seats) round her up axis, positive
toward her -x (the driver's side).
"""
import json
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "Tools", "shed"))
import gltf_mesh  # noqa: E402

OUT = os.path.join(ROOT, "Data", "Radio", "cab_sets.json")
MARGIN = 0.003
SCREW_GAP = 0.03
MOST_YAW = 35.0


def set_box():
    rec = json.load(open(os.path.join(ROOT, "Data", "Radio", "Models", "models.json")))["sets"]["cab"]
    lo = np.array(rec["bounds_m"]["min"], float) - MARGIN
    hi = np.array(rec["bounds_m"]["max"], float) + MARGIN
    return lo, hi


def local_axes(yaw_deg):
    """The set's x (front), y and z (up) in her design frame, for a turn of yaw degrees."""
    a = math.radians(yaw_deg)
    fx = np.array([-math.sin(a), 0.0, math.cos(a)])         # yaw 0: the front faces +z (the seats)
    up = np.array([0.0, 1.0, 0.0])
    fy = np.cross(up, fx)    # Blender's +y (up x front): the viewer's right, seen from the seats (design +x at yaw 0)
    return fx, fy, up


def to_local(P, mount, axes):
    fx, fy, up = axes
    d = P - mount
    return np.stack([d @ fx, d @ fy, d @ up], axis=-1)


def tri_box_overlap(T, lo, hi):
    """Which triangles (N, 3, 3), in the box's frame, overlap the axis-aligned box [lo, hi] (SAT)."""
    if len(T) == 0:
        return np.zeros(0, bool)
    c = (lo + hi) / 2
    h = (hi - lo) / 2
    v = T - c
    hit = np.ones(len(T), bool)
    for i in range(3):   # the box's faces
        hit &= (v[:, :, i].min(1) <= h[i]) & (v[:, :, i].max(1) >= -h[i])
    e = [v[:, 1] - v[:, 0], v[:, 2] - v[:, 1], v[:, 0] - v[:, 2]]
    n = np.cross(e[0], e[1])
    d = np.einsum("ij,ij->i", n, v[:, 0])
    r = np.abs(n) @ h
    hit &= np.abs(d) <= r
    I = np.eye(3)
    for ei in e:
        for a in range(3):
            ax = np.cross(np.broadcast_to(I[a], ei.shape), ei)
            p = np.einsum("nkj,nj->nk", v, ax)
            rr = np.abs(ax) @ h
            hit &= (p.min(1) <= rr) & (p.max(1) >= -rr)
    return hit


def seg_box(p0, p1, lo, hi):
    """Whether a segment (in the box's frame) passes through the box."""
    d = p1 - p0
    t0, t1 = 0.0, 1.0
    for i in range(3):
        if abs(d[i]) < 1e-12:
            if p0[i] < lo[i] or p0[i] > hi[i]:
                return False
            continue
        a, b = (lo[i] - p0[i]) / d[i], (hi[i] - p0[i]) / d[i]
        a, b = min(a, b), max(a, b)
        t0, t1 = max(t0, a), min(t1, b)
        if t0 > t1:
            return False
    return True


def search(V, eye, controls, lo, hi, xs, zs, ys, view=False):
    """The best clear place over a grid: for each x, z the highest clear y (ys run downward)."""
    tmin, tmax = V.min(1), V.max(1)
    # Over the bracket's plate: something to screw it to.
    plate_lo = np.array([-0.04, -0.10, 0.0005])
    plate_hi = np.array([0.04, 0.10, SCREW_GAP])
    reach_lo, reach_hi = np.minimum(lo, plate_lo) - 0.01, np.maximum(hi, plate_hi) + 0.01
    corners = np.array([[x, y, z] for x in (reach_lo[0], reach_hi[0]) for y in (reach_lo[1], reach_hi[1]) for z in (reach_lo[2], reach_hi[2])])
    # The driver's view ahead, for a set hung overhead: none of it through the set.
    ahead = [eye + np.array([dx, dy, -4.0]) for dx in (-1.2, -0.6, 0.0, 0.6, 1.2) for dy in (-1.0, -0.5, 0.0, 0.4, 0.8)]
    best = None
    for mx in xs:
        for mz in zs:
            for my in ys:
                mount = np.array([mx, my, mz])
                to_eye = eye - mount
                yaw = math.degrees(math.atan2(-to_eye[0], to_eye[2]))
                yaw = max(-MOST_YAW, min(MOST_YAW, yaw))
                axes = local_axes(yaw)
                # Only her triangles in reach of the set (a box round its turned corners), in its own frame.
                W = mount + corners @ np.stack(axes)
                close = np.all((tmax >= W.min(0)) & (tmin <= W.max(0)), axis=1)
                Lc = to_local(V[close], mount, axes)
                if tri_box_overlap(Lc, lo, hi).any():
                    continue
                if not tri_box_overlap(Lc, plate_lo, plate_hi).any():
                    continue
                e = to_local(eye[None, :], mount, axes)[0]
                ok = True
                for (at, reach) in controls:
                    a = to_local(at[None, :], mount, axes)[0]
                    gap = np.maximum(np.maximum(lo - a, a - hi), 0.0)
                    if np.linalg.norm(gap) < reach + 0.05 or seg_box(e, a, lo, hi):
                        ok = False
                        break
                if ok and view:
                    ok = not any(seg_box(e, to_local(p[None, :], mount, axes)[0], lo, hi) for p in ahead)
                if not ok:
                    continue
                score = (round(my, 3), -round(abs(mz - zs[0]), 3), -round(abs(mx), 3))
                if best is None or score > best[0]:
                    best = (score, mount, yaw)
                break   # (the highest clear place at this x, z)
    return best


def place(kind, seat, tris, lo, hi):
    eye = np.array(seat["eye"], float)
    dash = seat["dash"]
    wheel = seat.get("steering") or {}
    wx = wheel["centre"][0] if wheel else eye[0]
    controls = [(np.array(c["at"], float), float(c["reach"])) for c in seat["controls"]]
    V = tris * np.array([-1.0, 1.0, -1.0])
    # Under the dash, on the passenger's side of the wheel.
    near = np.all((V.max(1) >= [wx - 0.2, dash["y"] - 0.9, dash["z"] - 0.6]) & (V.min(1) <= [wx + 1.6, dash["y"] + 0.4, dash["z"] + 0.9]), axis=1)
    best = search(V[near], eye, controls, lo, hi, np.arange(wx + 0.30, wx + 1.40, 0.04), np.arange(dash["z"] - 0.15, dash["z"] + 0.40, 0.04),
                  np.arange(dash["y"] + 0.05, dash["y"] - 0.50, -0.01))
    where = "under the dash"
    if best is None:
        # No room there (a small open cab, its controls all along the dash): overhead, from the roof or the
        # screen's top rail, above the driver's view ahead.
        near = np.all((V.max(1) >= [wx - 0.8, eye[1] - 0.2, dash["z"] - 0.6]) & (V.min(1) <= [wx + 1.6, eye[1] + 1.2, eye[2] + 0.8]), axis=1)
        best = search(V[near], eye, controls, lo, hi, np.arange(wx - 0.2, wx + 1.20, 0.04), np.arange(dash["z"] - 0.2, eye[2] + 0.30, 0.04),
                      np.arange(eye[1] + 0.90, eye[1] + 0.10, -0.01), view=True)
        where = "overhead"
    if best is None:
        return None
    _, m, yaw = best
    return {"mount": [round(float(v), 3) for v in m], "yaw": round(yaw, 1), "where": where}


def main():
    check = "--check" in sys.argv
    cabs = json.load(open(os.path.join(ROOT, "Data", "Vehicles", "cabs.json")))
    lo, hi = set_box()
    out = {"_note": ("Where each kind's CB set hangs under her dash, found by Tools/radio/place_cab_sets.py in her real model. "
                     "Design frame (Data/Vehicles/cabs.json): metres, x right, y up, -z forward, origin midway between her axles. "
                     "mount: where the set's origin (the bracket's top) goes; yaw: degrees its front is turned from her +z "
                     "(toward the seats) toward her -x (the driver). Director/DIDirectorSubsystem.cpp hangs SM_CBCab there."),
           "kinds": {}}
    bad = 0
    for kind, seat in cabs.items():
        if kind.startswith("_") or not seat or not seat.get("dash"):
            continue
        path = os.path.join(ROOT, "Data", "Vehicles", kind, "%s_assembled.glb" % kind)
        tris, _ = gltf_mesh.triangles(path)
        got = place(kind, seat, tris, lo, hi)
        if got is None:
            print("%-9s no clear place under her dash" % kind)
            bad += 1
            continue
        out["kinds"][kind] = got
        print("%-9s mount %s yaw %+.1f" % (kind, got["mount"], got["yaw"]))
    text = json.dumps(out, indent=1) + "\n"
    if check:
        same = os.path.exists(OUT) and open(OUT).read() == text
        if not same:
            print("Data/Radio/cab_sets.json isn't what place_cab_sets.py finds: run it and commit")
            bad += 1
    else:
        open(OUT, "w").write(text)
    print("place_cab_sets: %s" % ("FAILED" if bad else "PASS"))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
