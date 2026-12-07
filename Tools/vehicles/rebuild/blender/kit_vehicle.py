"""Shared truck helpers for the Blender rebuild (stage B2; Docs/VehicleRebuild.md), taken out of scout.py so every
`blender/<kind>.py` uses the same ones: the old truck's parts, mirrored left/right builds, plates, carrying over
an old mesh, and finishing (tag-named materials, UVs in metres, Dead Iron's rust boxes, surface colour) and
exporting each part's .glb.

    import kit_vehicle as kv
    T = kv.Truck("ranger")             # reads Data/Vehicles/ranger/vehicle.json
    P = T.part("roof")                 # a kit_shapes.Part at the old pivot, with the old part's tags
    T.write({"roof": P.build()})       # finish + export to Data/VehiclesRebuild/ranger/parts/

Materials: finish_vehicle.py gives every rebuilt slot the old truck's material for its tag (#438), so a truck
script needn't set colours; the slots only need naming by tag (done here). Blender's export is not byte-stable:
pass `only` (e.g. from `--only a,b` via only_arg()) so a run rewrites just the parts it changed.
"""
import json
import math
import os
import sys

import bpy  # (first: it makes bmesh and mathutils importable)
import bmesh  # noqa: E402
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit_shapes as kit  # noqa: E402
from kit_shapes import Part  # noqa: E402

ROOT = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))


class Truck:
    """One kind's old parts (Data/Vehicles/<kind>/vehicle.json) and where its rebuilt parts go."""

    def __init__(self, kind):
        self.kind = kind
        self.old_dir = os.path.join(ROOT, "Data", "Vehicles", kind)
        self.out = os.path.join(ROOT, "Data", "VehiclesRebuild", kind)
        self.v = json.load(open(os.path.join(self.old_dir, "vehicle.json")))
        self.parts = {p["id"]: p for p in self.v["parts"]}
        ch = os.path.join(self.out, "changes.json")
        self.add = json.load(open(ch)).get("addSurfaces", []) if os.path.exists(ch) else []

    def tags(self, pid):
        """The old part's surface tags, and any changes.json `addSurfaces` gives it (#476: e.g. chrome)."""
        out = [s["tag"] for s in self.parts[pid]["surfaces"]]
        for a in self.add:
            if a.get("part") in (pid, "*") and a["tag"] not in out:
                out.append(a["tag"])
        return out

    def pivot(self, pid):
        """Pivots never change (the lock): a part's mesh is reshaped inside its pivot's frame."""
        return list(self.parts[pid]["pivot"])

    def bolts(self, pid):
        """The part's bolt points in the design frame (absolute)."""
        p = Vector(self.pivot(pid))
        return [p + Vector(b) for b in self.parts[pid].get("bolts", [])]

    def part(self, pid):
        return Part(pid, self.pivot(pid), self.tags(pid))

    def pair(self, left, right, fn):
        """Build the left part with fn(part, s) where s = +1 for the left (x > 0), -1 for the right."""
        out = []
        for pid, s in ((left, 1.0), (right, -1.0)):
            P = self.part(pid)
            fn(P, s)
            out.append(P)
        return out

    def colours(self, pid):
        return {s["tag"]: s.get("color", [0.5, 0.5, 0.5]) for s in self.parts[pid]["surfaces"]}

    # -- old meshes -------------------------------------------------------------------------------------
    def import_old(self, pid):
        """The old part's mesh as one Blender object, its origin at the pivot (Blender frame, unplaced)."""
        path = os.path.join(self.old_dir, "parts", pid + ".glb")
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=path)
        obs = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
        assert len(obs) == 1, (pid, obs)
        ob = obs[0]
        for o in [o for o in bpy.data.objects if o not in before and o is not ob]:
            bpy.data.objects.remove(o)
        ob.parent = None
        ob.location = (0, 0, 0)
        ob.rotation_mode = "XYZ"
        ob.rotation_euler = (0, 0, 0)
        ob.scale = (1, 1, 1)
        return ob

    def drop_pieces(self, ob, pid, keep):
        """Delete the connected pieces of an imported part for which keep(tag, points) is False (points in the
        design frame, absolute)."""
        piv = self.pivot(pid)
        me = ob.data
        bm = bmesh.new()
        bm.from_mesh(me)
        bm.faces.ensure_lookup_table()
        mats = [m.name.split(".")[0] for m in me.materials]
        drop = []
        for comp in components(bm):
            pts = [d_of(v.co, piv) for f in comp for v in f.verts]
            if not keep(mats[comp[0].material_index], pts):
                drop += comp
        bmesh.ops.delete(bm, geom=list(set(drop)), context="FACES")
        bm.to_mesh(me)
        bm.free()
        return ob

    # -- finishing and export ---------------------------------------------------------------------------
    def write(self, objs, only=None):
        """Finish and export {part id: object} to <out>/parts/<id>.glb (just the ids in `only`, if given);
        prints triangles per part."""
        os.makedirs(os.path.join(self.out, "parts"), exist_ok=True)
        for pid, ob in objs.items():
            if only and pid not in only:
                continue
            ob.location = (0, 0, 0)
            finish_mesh(ob, self.colours(pid))
            export(ob, pid, os.path.join(self.out, "parts"))
            print("%-14s %6d triangles" % (pid, stats(ob)[0]))

    def save_blend(self, objs, path):
        for pid, ob in objs.items():
            ob.location = kit.D(*self.pivot(pid))
        bpy.ops.wm.save_as_mainfile(filepath=path)


def only_arg(argv=None):
    """The part ids after `--only` (comma-separated) in the script's arguments, or None for all."""
    argv = sys.argv if argv is None else argv
    argv = argv[argv.index("--") + 1:] if "--" in argv else argv[1:]
    if "--only" in argv:
        return set(argv[argv.index("--only") + 1].split(","))
    return None


def slab(P, quad, n, t, tag, bevel=0.0):
    """A plate of thickness t behind the face quad (design points) along -n."""
    n = Vector(n).normalized()
    pts = [Vector(q) for q in quad] + [Vector(q) - n * t for q in quad]
    return P.hull(pts, tag, bevel)


def components(bm):
    seen, out = set(), []
    for f in bm.faces:
        if f.index in seen:
            continue
        stack, comp = [f], []
        seen.add(f.index)
        while stack:
            g = stack.pop()
            comp.append(g)
            for e in g.edges:
                for h in e.link_faces:
                    if h.index not in seen:
                        seen.add(h.index)
                        stack.append(h)
        out.append(comp)
    return out


def d_of(v, piv):
    """Blender local point (part frame) to the design frame (absolute)."""
    return Vector((v.x + piv[0], v.z + piv[1], -v.y + piv[2]))


def tag_materials(ob):
    """One slot per surface tag, each material named exactly as its tag (an imported part's materials come
    in as 'paint.001' where 'paint' is already taken)."""
    me = ob.data
    bases = [m.name.split(".")[0] for m in me.materials]
    order = list(dict.fromkeys(bases))
    remap = [order.index(b) for b in bases]
    idx = [remap[p.material_index] for p in me.polygons]
    me.materials.clear()
    for t in order:
        m = bpy.data.materials.get(t)
        if m is None:
            m = bpy.data.materials.new(t)
            if m.name != t:
                bpy.data.materials[t].name = t + "_old"
                m.name = t
        me.materials.append(m)
    for p, i in zip(me.polygons, idx):
        p.material_index = i


def finish_mesh(ob, cols):
    """UVs box-projected in metres (TEXCOORD_0), Dead Iron's rust boxes per piece (TEXCOORD_1/2,
    Docs/Condition.md), the surface's colour (COLOR_0), flat-shaded hard edges."""
    tag_materials(ob)
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    uv0 = bm.loops.layers.uv.get("UVMap") or bm.loops.layers.uv.new("UVMap")
    uv1 = bm.loops.layers.uv.get("Rust1") or bm.loops.layers.uv.new("Rust1")
    uv2 = bm.loops.layers.uv.get("Rust2") or bm.loops.layers.uv.new("Rust2")
    for f in bm.faces:
        n = f.normal
        ax = max(range(3), key=lambda i: abs(n[i]))
        for lo in f.loops:
            p = lo.vert.co
            u, v = {0: (p.y, p.z), 1: (p.x, p.z), 2: (p.x, p.y)}[ax]
            lo[uv0].uv = (u, v)
    mats = [m.name.split(".")[0] for m in me.materials]
    col = bm.loops.layers.float_color.get("Color") or bm.loops.layers.float_color.new("Color")
    bm.faces.ensure_lookup_table()
    for comp in components(bm):
        vs = {v for f in comp for v in f.verts}
        mn = Vector((min(v.co.x for v in vs), min(v.co.y for v in vs), min(v.co.z for v in vs)))
        mx = Vector((max(v.co.x for v in vs), max(v.co.y for v in vs), max(v.co.z for v in vs)))
        ext = mx - mn
        A, B, C = sorted(range(3), key=lambda i: -ext[i])
        lying = C == 2
        c = cols.get(mats[comp[0].material_index], [0.5, 0.5, 0.5])
        for f in comp:
            for lo in f.loops:
                p = lo.vert.co
                loA, hiA, loB, hiB = p[A] - mn[A], mx[A] - p[A], p[B] - mn[B], mx[B] - p[B]
                if lying:
                    loB = -1.0 - loB
                # (Blender's glTF exporter writes 1 - v: 1 - hi here lands hi in the .glb, as the game
                # reads it. Build 26's parts had it upside down: Tools/vehicles/rebuild/rust_boxes.py.)
                lo[uv1].uv = (loA, 1.0 - hiA)
                lo[uv2].uv = (loB, 1.0 - hiB)
                lo[col] = (c[0], c[1], c[2], 1.0)
    bm.to_mesh(me)
    bm.free()
    me.uv_layers.active = me.uv_layers["UVMap"]
    for poly in me.polygons:
        poly.use_smooth = True
    me.set_sharp_from_angle(angle=math.radians(35))
    if "Color" in me.color_attributes:
        me.color_attributes.active_color = me.color_attributes["Color"]


def export(ob, pid, outdir):
    for o in bpy.context.scene.objects:
        o.select_set(False)
    loc = ob.location.copy()
    ob.location = (0, 0, 0)
    ob.name = pid
    ob.data.name = pid
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    path = os.path.join(outdir, pid + ".glb")
    bpy.ops.export_scene.gltf(filepath=path, use_selection=True, export_format="GLB", export_yup=True, export_apply=True,
                              export_materials="EXPORT", export_vertex_color="ACTIVE", export_texcoords=True, export_normals=True,
                              export_extras=False, export_cameras=False, export_lights=False, export_animations=False)
    ob.location = loc
    return path


def join(objs):
    """Join Blender objects into the first (all at the same origin)."""
    for o in bpy.context.scene.objects:
        o.select_set(o in objs)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.join()
    return objs[0]


def stats(ob):
    me = ob.data
    me.calc_loop_triangles()
    ps = [v.co for v in me.vertices]
    mn = [min(p[i] for p in ps) for i in range(3)]
    mx = [max(p[i] for p in ps) for i in range(3)]
    return len(me.loop_triangles), [mn[0], mn[2], -mx[1]], [mx[0], mx[2], -mn[1]]
