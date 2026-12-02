"""Where each kind's open filler necks stand on her own model (Data/Fix/filler_necks.json, Fix/DIFillerLook).

With a cap off the game draws a neck (a metal rim round a black bore) on the filler's point (Data/Fix/works.json
engine.radiatorCap / engine.oilFiller). Anything of the truck's own model higher than the neck's floor inside the
bore shows up in the hole: in 0.9.0 the Scout's radiator showed its own capped neck as a flat plate (the person,
1 Dec 2026: "the radiator and the engine block are hollow - I can still see the flat plate in both caps"), and
the Wayfarer's oil filler sits on her sloping rocker cover, so a neck stood straight up was half buried in it.

For each kind this finds the surface under the point (casting down through her assembled model,
Data/Vehicles/<kind>/<kind>_assembled.glb), stands the neck square to it where it slopes more than SLOPE_DEG,
and casts along that way at the bore's middle, half way out and at its edge for the highest of her inside it.
The neck's floor goes CLEAR cm over that (at least MIN_FLOOR over the point). A surface more than COVER cm over
the point (a cab floor over the engine, her bonnet) is a cover, not the filler, and is left out.

    <python with bpy> Tools/fix/measure_filler_necks.py          # writes Data/Fix/filler_necks.json
    <python with bpy> Tools/fix/measure_filler_necks.py --check  # fails if the file is out of date
"""
import json
import math
import os
import sys

import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "Data/Fix/filler_necks.json")
# Fix/DIFillerLook.h NeckOuter (cap radius x 0.76) and ADIFillerCap::RadiusOf (cm).
OUTER = {"radiatorCap": 5.0 * 0.76, "oilFiller": 4.5 * 0.76}
COVER = 3.0       # cm over the point: higher is a cover over the filler
CLEAR = 0.3       # cm the floor stands over the highest of her in the bore
MIN_FLOOR = 0.5   # cm over the point at least
SLOPE_DEG = 10.0  # a top sloping more than this has its neck stood square to it
SKIP = {"lid", "roof", "scuttle"}


def trees():
    out = []
    for o in bpy.data.objects:
        if o.type != "MESH" or o.name in SKIP or o.name.startswith("upg_"):
            continue
        m = o.matrix_world
        verts = [m @ v.co for v in o.data.vertices]
        out.append((o.name, BVHTree.FromPolygons(verts, [list(p.vertices) for p in o.data.polygons])))
    return out


def cast(ts, origin, way, reach):
    best = None
    for name, t in ts:
        loc, nrm, _, dist = t.ray_cast(origin, way, reach)
        if loc is not None and (best is None or dist < best[2]):
            best = (loc, nrm, dist, name)
    return best


def measure(ts, at, outer):
    down = Vector((0, 0, -1))
    # The way the top faces under the point: from casts round it, the surface's own slope.
    hit = cast(ts, at + Vector((0, 0, COVER / 100)), down, (COVER + 30) / 100)
    if hit is None:
        return None
    up = Vector((0, 0, 1))
    n = hit[1].normalized()
    if n.z < 0:
        n = -n
    if math.degrees(up.angle(n)) > SLOPE_DEG:
        up = n
    # Across the bore, square to that way.
    a = up.cross(Vector((1, 0, 0)) if abs(up.x) < 0.9 else Vector((0, 1, 0))).normalized()
    b = up.cross(a).normalized()
    top, by = None, ""
    for ring in (0.0, 0.5, 1.0):
        for k in range(12 if ring else 1):
            ang = k * math.pi / 6
            o = at + (a * math.cos(ang) + b * math.sin(ang)) * (outer / 100 * ring) + up * (COVER / 100)
            h = cast(ts, o, -up, (COVER + 30) / 100)
            if h is None:
                continue
            over = (h[0] - at).dot(up) * 100
            if top is None or over > top:
                top, by = over, h[3]
    floor = max(MIN_FLOOR, (top if top is not None else 0.0) + CLEAR)
    return {"up": up, "floor": floor, "top": top, "by": by}


def main():
    check = "--check" in sys.argv
    works = json.load(open(os.path.join(ROOT, "Data/Fix/works.json")))
    out = {"_note": "Where each kind's open filler necks stand (Fix/DIFillerLook): floor, cm along up from the filler's point "
                    "(works.json engine.radiatorCap / oilFiller) to the neck's floor, clear of her own model inside the bore; "
                    "up, the neck's axis in the design frame (x right, y up, -z forward). Written by "
                    "Tools/fix/measure_filler_necks.py from her assembled model."}
    for kind, w in works.items():
        if kind.startswith("_") or "engine" not in w:
            continue
        glb = os.path.join(ROOT, "Data/Vehicles", kind, kind + "_assembled.glb")
        if not os.path.exists(glb):
            continue
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.gltf(filepath=glb)
        ts = trees()
        own = {}
        for key, outer in OUTER.items():
            p = w["engine"].get(key)
            if not p:
                continue
            # Design frame (x right, y up, -z forward) to the glTF's (x left, z forward), then Blender's z up.
            at = Vector((-p[0], p[2], p[1]))
            m = measure(ts, at, outer)
            if m is None:
                print(f"{kind:9s} {key:12s} nothing under it")
                continue
            u = m["up"]
            design_up = [round(-u.x, 4) + 0.0, round(u.z, 4) + 0.0, round(u.y, 4) + 0.0]
            own[key] = {"floor": round(m["floor"], 2), "up": design_up}
            tilt = math.degrees(Vector((0, 0, 1)).angle(u))
            print(f"{kind:9s} {key:12s} her top {m['top']:+5.1f} cm ({m['by']}), floor {m['floor']:.1f} cm, tilted {tilt:4.1f} deg")
        if own:
            out[kind] = own
    text = json.dumps(out, indent=1) + "\n"
    if check:
        have = open(OUT).read() if os.path.exists(OUT) else ""
        if have != text:
            print("Data/Fix/filler_necks.json is out of date: run Tools/fix/measure_filler_necks.py")
            sys.exit(1)
        print("filler_necks.json is up to date")
        return
    with open(OUT, "w") as f:
        f.write(text)
    print("wrote", OUT)


main()
