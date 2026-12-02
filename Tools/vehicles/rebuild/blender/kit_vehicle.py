"""The vehicle rebuild's shared truck kit (stage B2, Docs/VehicleRebuild.md): everything a truck's Blender
script needs around its modelling, so each truck file (blender/<kind>.py) only models parts.

    import bpy                       # first: it makes bmesh and mathutils importable
    import kit_vehicle as kv
    V = kv.Vehicle("ranger")         # Data/Vehicles/ranger/vehicle.json, writes Data/VehiclesRebuild/ranger
    P = V.part("bumper")             # a kit_shapes.Part at the part's own (locked) pivot, with its own tags
    ...
    V.run({"bumper": build_bumper, ...}, carried={"fixed": carry_fixed})

`run` reads `--only a,b` (build just those parts, so untouched glbs don't change: Blender's export is not
byte for byte the same from run to run) and `--render DIR` (save the truck as a .blend there for pictures).
Each part gets: one material per surface tag named as the tag (finish_vehicle.py then gives each the old
truck's colour, metal and roughness for that tag), box-projected UVs in metres (TEXCOORD_0), Dead Iron's
rust boxes per piece (TEXCOORD_1/2, Docs/Condition.md), the surface colour (COLOR_0), and sharp edges
over 35 degrees. Then run finish_vehicle.py <kind> and check_rebuild.py --kind <kind>.

Kept from the Scout pilot (blender/scout.py), where these were first written.
"""
import json
import math
import os
import sys

import bpy  # noqa: F401  (first: it makes bmesh and mathutils importable)
import bmesh  # noqa: E402
from mathutils import Vector  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit_shapes as kit  # noqa: E402
from kit_shapes import Part  # noqa: E402

ROOT = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))


# ---------------------------------------------------------------------------------------------------------
# Plain helpers
# ---------------------------------------------------------------------------------------------------------
def slab(P, quad, n, t, tag, bevel=0.0):
    """A plate of thickness t behind the face quad (points) along -n."""
    n = Vector(n).normalized()
    pts = [Vector(q) for q in quad] + [Vector(q) - n * t for q in quad]
    return P.hull(pts, tag, bevel)


def components(bm):
    """The face islands of a bmesh (each a list of faces)."""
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
            if m.name != t:   # (an imported 'paint' renamed: take the name back)
                bpy.data.materials[t].name = t + "_old"
                m.name = t
        me.materials.append(m)
    for p, i in zip(me.polygons, idx):
        p.material_index = i


def stats(ob):
    """(triangles, design-frame min offset, max offset) of a part object."""
    me = ob.data
    me.calc_loop_triangles()
    ps = [v.co for v in me.vertices]
    mn = [min(p[i] for p in ps) for i in range(3)]
    mx = [max(p[i] for p in ps) for i in range(3)]
    # Blender local (x, y, z) -> design offset (x, z, -y)
    return len(me.loop_triangles), [mn[0], mn[2], -mx[1]], [mx[0], mx[2], -mn[1]]


def join(objs):
    """Join objects into the first one (all in the same part frame)."""
    for o in bpy.context.scene.objects:
        o.select_set(o in objs)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.join()
    return objs[0]


# ---------------------------------------------------------------------------------------------------------
# A truck
# ---------------------------------------------------------------------------------------------------------
class Vehicle:
    def __init__(self, kind):
        self.kind = kind
        self.old_dir = os.path.join(ROOT, "Data", "Vehicles", kind)
        self.out = os.path.join(ROOT, "Data", "VehiclesRebuild", kind)
        self.v = json.load(open(os.path.join(self.old_dir, "vehicle.json")))
        self.parts = {p["id"]: p for p in self.v["parts"] + self.v.get("levers", [])}

    # What the lock keeps: tags and pivot.
    def tags(self, pid):
        return [s["tag"] for s in self.parts[pid]["surfaces"]]

    def pivot(self, pid):
        """The part's pivot, kept as it is (the lock, Docs/VehicleRebuild.md): reshape the mesh in its frame."""
        return list(self.parts[pid]["pivot"])

    def bolts(self, pid):
        """The part's fixings in the design frame (absolute)."""
        piv = Vector(self.pivot(pid))
        return [piv + Vector(b) for b in self.parts[pid].get("bolts", [])]

    def colours(self, pid):
        return {s["tag"]: s.get("color", [0.5, 0.5, 0.5]) for s in self.parts[pid]["surfaces"]}

    def part(self, pid):
        return Part(pid, self.pivot(pid), self.tags(pid))

    def mirror_x(self, fn):
        """Build a left and right pair with fn(part, s), s = +1 for the left, -1 for the right."""
        def both(left, right):
            out = []
            for pid, s in ((left, 1.0), (right, -1.0)):
                P = self.part(pid)
                fn(P, s)
                out.append(P)
            return out
        return both

    def import_old(self, pid):
        """Today's mesh of the part, as a Blender object in its own frame (to carry over or cut down)."""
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

    def finish_mesh(self, ob, pid):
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
                lo[uv0].uv = {0: (p.y, p.z), 1: (p.x, p.z), 2: (p.x, p.y)}[ax]
        # Rust boxes per piece: distances to the piece's edges along its two longest ways.
        cols = self.colours(pid)
        mats = [m.name.split(".")[0] for m in me.materials]
        col = bm.loops.layers.float_color.get("Color") or bm.loops.layers.float_color.new("Color")
        bm.faces.ensure_lookup_table()
        for comp in components(bm):
            vs = {v for f in comp for v in f.verts}
            mn = Vector((min(v.co.x for v in vs), min(v.co.y for v in vs), min(v.co.z for v in vs)))
            mx = Vector((max(v.co.x for v in vs), max(v.co.y for v in vs), max(v.co.z for v in vs)))
            ext = mx - mn
            A, B, C = sorted(range(3), key=lambda i: -ext[i])
            lying = C == 2     # thinnest way is Blender's z (design y): a piece lying flat
            c = cols.get(mats[comp[0].material_index], [0.5, 0.5, 0.5])
            for f in comp:
                for lo in f.loops:
                    p = lo.vert.co
                    loA, hiA, loB, hiB = p[A] - mn[A], mx[A] - p[A], p[B] - mn[B], mx[B] - p[B]
                    if lying:
                        loB = -1.0 - loB
                    lo[uv1].uv = (loA, hiA)
                    lo[uv2].uv = (loB, hiB)
                    lo[col] = (c[0], c[1], c[2], 1.0)
        bm.to_mesh(me)
        bm.free()
        me.uv_layers.active = me.uv_layers["UVMap"]
        for poly in me.polygons:
            poly.use_smooth = True
        me.set_sharp_from_angle(angle=math.radians(35))
        if "Color" in me.color_attributes:
            me.color_attributes.active_color = me.color_attributes["Color"]

    def export(self, ob, pid):
        outdir = os.path.join(self.out, "parts")
        os.makedirs(outdir, exist_ok=True)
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

    def run(self, builders, carried=None, argv=None):
        """builders: {name: fn() -> [Part, ...]} (a name may make several parts, e.g. a left and right pair);
        carried: {part id: fn() -> Blender object in the part's frame} for parts made from today's mesh.
        Builds, finishes and exports every part (or those named by --only), prints triangles."""
        if argv is None:
            argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
        render = argv[argv.index("--render") + 1] if "--render" in argv else None
        only = set(argv[argv.index("--only") + 1].split(",")) if "--only" in argv else None
        bpy.ops.wm.read_factory_settings(use_empty=True)
        objs = {}
        for name, fn in builders.items():
            made = fn()
            for P in (made if isinstance(made, list) else [made]):
                if only is None or P.id in only or name in only:
                    objs[P.id] = P.build()
                else:
                    pass
        for pid, fn in (carried or {}).items():
            if only is None or pid in only:
                objs[pid] = fn()
        for pid, ob in objs.items():
            ob.location = (0, 0, 0)
            self.finish_mesh(ob, pid)
            self.export(ob, pid)
            print("%-14s %6d triangles" % (pid, stats(ob)[0]))
        if render:
            for pid, ob in objs.items():
                ob.location = kit.D(*self.pivot(pid))
            bpy.ops.wm.save_as_mainfile(filepath=os.path.join(render, "%s_rebuild.blend" % self.kind))
        return objs
