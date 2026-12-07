"""Smoke test of the shared add-on models (kit_upgrades): each is built onto a plain block standing in for the
face it bolts to, and every piece of it must join that block, piece by touching piece (floating.TOUCH), as
check_rebuild asks of a truck. Run by hand (needs bpy): python3 Tools/vehicles/rebuild/blender/test_kit_upgrades.py
[--render dir] writes one picture of the lot."""
import os
import sys

import bpy  # noqa: F401  (first: it makes bmesh importable)
import bmesh
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, ".."))
import floating  # noqa: E402
import kit_shapes as ks  # noqa: E402
import kit_upgrades as ku  # noqa: E402
from meshes import sample_triangles  # noqa: E402

TAGS = ["paint", "paint_frame", "paint_trim", "black_metal", "raw_steel", "chrome", "rubber", "brass", "glass", "lamp_lens"]


def cases():
    """(name, the block's box, build(P))."""
    return [
        ("square_lamp", ((-0.2, 0.9, -0.2), (0.2, 1.0, 0.2)), lambda P: ku.square_lamp(P, (0, 1.1, 0), (0, 0, 1), 0.16, 0.11, 0.07, bracket=(0, 1.0, -0.035))),
        ("air_horns", ((-0.3, 1.9, -0.4), (0.3, 2.0, 0.4)), lambda P: ku.air_horns(P, (-0.12, 2.0, -0.25), (0.12, 2.14, 0.3), 2.0)),
        ("air_horns_back", ((-0.3, 1.9, -0.4), (0.3, 2.0, 0.4)), lambda P: ku.air_horns(P, (-0.1, 2.0, -0.2), (0.1, 2.1, 0.2), 2.0, d=-1)),
        ("jerry_rack_z", ((-0.5, 0.6, -2.1), (0.5, 1.4, -2.0)), lambda P: ku.jerry_rack(P, (-0.2, 0.8, -2.28), (0.2, 1.3, -2.1), -2.1)),
        ("jerry_rack_x", ((0.8, 0.6, -1.0), (0.9, 1.4, 0.0)), lambda P: ku.jerry_rack(P, (0.9, 0.8, -0.7), (1.08, 1.3, -0.3), 0.9, axis="x")),
        ("aerial", ((-0.2, 1.9, -0.2), (0.2, 2.0, 0.2)), lambda P: ku.aerial(P, (0.05, 2.0, 0.05), 3.2)),
        ("wireless_set", ((-0.3, 0.9, -0.2), (0.3, 1.0, 0.2)), lambda P: ku.wireless_set(P, (-0.2, 1.0, -0.12), (0.2, 1.22, 0.12), 1.0)),
        ("tow_hitch", ((-0.5, 0.4, -2.0), (0.5, 0.7, -1.9)), lambda P: ku.tow_hitch(P, (-0.11, 0.42, -2.16), (0.11, 0.68, -2.0), -2.0)),
        ("sump_guard", ((-0.45, 0.55, 0.9), (0.45, 0.65, 1.9)), lambda P: ku.sump_guard(P, (-0.35, 0.36, 1.0), (0.35, 0.5, 1.8), 0.55)),
        ("rock_slider", ((-0.45, 0.4, -0.8), (0.45, 0.6, 0.8)), lambda P: ku.rock_slider(P, (0.6, 0.42, -0.7), (0.9, 0.52, 0.7), 0.45)),
        ("rock_slider_r", ((-0.45, 0.4, -0.8), (0.45, 0.6, 0.8)), lambda P: ku.rock_slider(P, (-0.9, 0.42, -0.7), (-0.6, 0.52, 0.7), -0.45)),
    ]


def tris(bm):
    bm = bm.copy()
    bmesh.ops.triangulate(bm, faces=bm.faces)
    V = np.array([v.co[:] for v in bm.verts], dtype=float)
    bm.verts.index_update()
    F = np.array([[v.index for v in f.verts] for f in bm.faces], dtype=np.int64)
    bm.free()
    return V, F


def hanging(P):
    """Names of pieces (index, tag) not joined to piece 0 (the block)."""
    geo = []
    for pc in P.pieces:
        V, F = tris(pc.bm)
        pts, _ = sample_triangles(V, F, floating.SAMPLE)
        geo.append((np.vstack([pts, V]), V[F], V.min(0) - floating.TOUCH, V.max(0) + floating.TOUCH))
    joined, todo = {0}, [0]
    while todo:
        a = todo.pop()
        for b in range(len(geo)):
            if b in joined or (geo[a][2] > geo[b][3]).any() or (geo[b][2] > geo[a][3]).any():
                continue
            if floating.touches(geo[a][0], geo[b][1], floating.TOUCH) or floating.touches(geo[b][0], geo[a][1], floating.TOUCH):
                joined.add(b)
                todo.append(b)
    return [(i, P.pieces[i].tag) for i in range(len(geo)) if i not in joined]


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bad = 0
    render = sys.argv[sys.argv.index("--render") + 1] if "--render" in sys.argv else None
    for k, (name, (lo, hi), build) in enumerate(cases()):
        P = ks.Part(name, (0, 0, 0), TAGS)
        P.box(lo, hi, "paint", 0.002)
        build(P)
        h = hanging(P)
        print("%-16s %3d pieces  %s" % (name, len(P.pieces), "ok" if not h else "HANGING %s" % h[:8]))
        bad += bool(h)
        if render:
            ob = P.build()
            ob.location.x += (k % 4) * 2.4
            ob.location.y += (k // 4) * 3.5
    if render:
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(render, "kit.blend"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
