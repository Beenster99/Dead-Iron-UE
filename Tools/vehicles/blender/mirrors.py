"""Every truck's door mirrors, made in Blender from a script, each bolted on (the person, 1 Dec 2026: "mirrors
should be bolted on" ... "and made as separate parts (3D blender asset needed)").

Three kinds of mirror, as real trucks of theirs carry:

  lorry   (Ranger, Carrier, Surveyor, Drover, Colossus) a tall oblong head on two tubular arms, top and bottom,
          out from the cab's side; each arm ends in a foot plate held to the cab by two bolts (four bolts).
  screen  (Scout) a round head on one cranked arm from a foot plate on her screen pillar (two bolts).
  wing    (Wayfarer) a round head on a stalk standing up from a foot plate on her front wing (two bolts).

Each is fitted to where Dead Iron put that kind's mirror (its pivot and the size of its old model: PLACES; the
Colossus had none), so it sits where the cab expects it. Its origin is that pivot, the middle of the head. The head's glass faces her back. One
material per surface tag (paint_frame the head and arms, black_metal the feet, raw_steel the glass) so the
vehicle materials, blasting and painting act on it as on the rest of her.

Written for each kind and side as

    Data/Vehicles/_mirrors/mirror_<kind>_<L|R>.glb

in glTF's frame (+Y up, +X her left, +Z forward), with Data/Vehicles/_mirrors/mirrors.json listing each
model's pivot, its bolts (glTF frame, from the pivot: the middle of each bolt hole on the foot's face), which
way their heads face (boltOut: out from the cab's side, up from the wing), its style and what it hangs on. Tools/vehicles/mirrors.py (plain Python, run by CI with --check) copies them into
each kind's parts/ and writes their places in vehicle.json and the parts book.

Run it with Blender 4.2 or later, or the `bpy` module from pip on Python 3.11:

    python3.11 Tools/vehicles/blender/mirrors.py [--render <png>]
    blender -b --python Tools/vehicles/blender/mirrors.py -- [--render <png>]

Blender's frame here: X her left, Y her back (glTF's -Z), Z up (glTF's Y). A glTF point (x, y, z) is Blender's
(x, -z, y).
"""
import json
import math
import os
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
OUT = os.path.join(ROOT, "Data", "Vehicles", "_mirrors")

SURFACES = {
    "paint_frame": ((0.0252, 0.0273, 0.0284), 0.0, 0.7),
    "black_metal": ((0.0075, 0.008, 0.0086), 0.6, 0.6),
    "raw_steel": ((0.2918, 0.3813, 0.4342), 1.0, 0.08),   # the glass: silvered, near mirror-smooth
}

STYLE = {"ranger": "lorry", "carrier": "lorry", "surveyor": "lorry", "drover": "lorry", "colossus": "lorry",
         "scout": "screen", "wayfarer": "wing"}
# Where each kind's left mirror goes (the right is its mirror image): its pivot (glTF frame, the head's middle),
# the space it fills about it (as Dead Iron's own model filled it, so it sits where her cab expects it) and the
# part it hangs on (it comes off with that, and that only once it is off). The Colossus had none: hers is placed
# as the Ranger's on her cab (its side at x 1.65, front at z 1.25, roof at y 3.0: 0.3 m out, 0.35 m under the
# roof, just behind its front). The Wayfarer's stands on her front wing.
PLACES = {
    "ranger": {"pivot": [1.42, 2.27, 1.33], "lo": [-0.3244, -0.2605, -0.029], "hi": [0.0797, 0.26, 0.1262], "on": "cabSideL"},
    "carrier": {"pivot": [1.42, 2.27, 1.33], "lo": [-0.3244, -0.2605, -0.029], "hi": [0.0797, 0.26, 0.1262], "on": "cabSideL"},
    "surveyor": {"pivot": [1.42, 2.27, 1.33], "lo": [-0.3244, -0.2605, -0.029], "hi": [0.0797, 0.26, 0.1262], "on": "cabSideL"},
    "drover": {"pivot": [1.6, 2.6, 3.15], "lo": [-0.383, -0.3517, -0.0613], "hi": [0.06, 0.3116, 0.055], "on": "cabSideL"},
    "colossus": {"pivot": [1.95, 2.65, 1.19], "lo": [-0.30, -0.26, -0.03], "hi": [0.08, 0.26, 0.126], "on": "cabSideL"},
    "scout": {"pivot": [1, 1.42, 0.44], "lo": [-0.2039, -0.1091, -0.0098], "hi": [0.09, 0.08, 0.06], "on": "sideL"},
    "wayfarer": {"pivot": [0.9, 1.38, 1.13], "lo": [-0.06, -0.2618, -0.013], "hi": [0.06, 0.05, 0.03], "on": "wingL"},
}


def material(tag):
    m = bpy.data.materials.get(tag)
    if m is None:
        m = bpy.data.materials.new(tag)
        col, metal, rough = SURFACES[tag]
        m.use_nodes = True
        b = m.node_tree.nodes.get("Principled BSDF")
        b.inputs["Base Color"].default_value = (*col, 1.0)
        b.inputs["Metallic"].default_value = metal
        b.inputs["Roughness"].default_value = rough
    return m


def B(x, y, z):
    """A glTF point (x her left, y up, z forward) in Blender's frame."""
    return (x, -z, y)


class Part:
    def __init__(self, name):
        self.name = name
        self.objs = []

    def _take(self, tag, bevel=0.0):
        o = bpy.context.active_object
        o.data.materials.clear()
        o.data.materials.append(material(tag))
        if bevel > 0:
            m = o.modifiers.new("bevel", "BEVEL")
            m.width = bevel
            m.segments = 2
            m.limit_method = "ANGLE"
            bpy.ops.object.modifier_apply(modifier=m.name)
            bpy.ops.object.shade_smooth()
        self.objs.append(o)
        return o

    def box(self, tag, size, at, bevel=0.0):
        """A box of glTF size (x, y, z) about a glTF point."""
        bpy.ops.mesh.primitive_cube_add(size=1, location=B(*at))
        o = bpy.context.active_object
        o.scale = (size[0], size[2], size[1])
        bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
        return self._take(tag, bevel)

    def tube(self, tag, r, a, b, seg=14):
        """A round bar of radius r from glTF point a to b."""
        A, Bb = B(*a), B(*b)
        d = [Bb[k] - A[k] for k in range(3)]
        L = math.sqrt(sum(x * x for x in d))
        mid = [(A[k] + Bb[k]) / 2 for k in range(3)]
        bpy.ops.mesh.primitive_cylinder_add(vertices=seg, radius=r, depth=L, location=mid)
        o = bpy.context.active_object
        # (The cylinder stands along Z: turn Z onto d.)
        z = (0.0, 0.0, 1.0)
        n = [x / L for x in d]
        axis = (z[1] * n[2] - z[2] * n[1], z[2] * n[0] - z[0] * n[2], z[0] * n[1] - z[1] * n[0])
        s = math.sqrt(sum(x * x for x in axis))
        ang = math.acos(max(-1.0, min(1.0, n[2])))
        if s > 1e-9:
            o.rotation_mode = "AXIS_ANGLE"
            o.rotation_axis_angle = (ang, axis[0] / s, axis[1] / s, axis[2] / s)
        bpy.ops.object.transform_apply(location=False, rotation=True, scale=False)
        return self._take(tag)

    def disc(self, tag, r, depth, at, seg=28):
        """A round slab facing fore and aft (its axis along glTF z)."""
        bpy.ops.mesh.primitive_cylinder_add(vertices=seg, radius=r, depth=depth, location=B(*at), rotation=(math.pi / 2, 0, 0))
        return self._take(tag, 0.002)

    def finish(self, mirror=False):
        bpy.ops.object.select_all(action="DESELECT")
        for o in self.objs:
            o.select_set(True)
        bpy.context.view_layer.objects.active = self.objs[0]
        bpy.ops.object.join()
        o = bpy.context.active_object
        o.name = o.data.name = self.name
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        if mirror:
            o.scale = (-1, 1, 1)
            bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
            bpy.ops.object.mode_set(mode="EDIT")
            bpy.ops.mesh.select_all(action="SELECT")
            bpy.ops.mesh.flip_normals()
            bpy.ops.object.mode_set(mode="OBJECT")
        return o


# ---- the three mirrors, her left one, about the head's middle (glTF frame). Each returns (Part, bolts). ----

def lorry(lo, hi):
    """A tall oblong head on two arms in to two foot plates on the cab's side, two bolts in each."""
    p = Part("mirror")
    reach = -lo[0]                       # how far in the cab's side is from the head's middle
    h = min(hi[1] - lo[1], 0.62) * 0.82  # the head's height
    w = 0.17                              # its width
    yc = (hi[1] + lo[1]) / 2
    zc = 0.02                             # (its middle a little ahead of the pivot, as Dead Iron's)
    # The head: a painted shell with the glass in its back face, a rim round the glass.
    p.box("paint_frame", (w, h, 0.045), (0.0, yc, zc), bevel=0.008)
    p.box("raw_steel", (w - 0.024, h - 0.024, 0.004), (0.0, yc, zc - 0.0235))
    # The arms: a top and a bottom bar from the head's inner edge in to the cab, a stay between them.
    ya, yb = yc + h * 0.36, yc - h * 0.36
    foot_x = -reach + 0.006
    for y in (ya, yb):
        p.tube("paint_frame", 0.011, (-w / 2 + 0.01, y, zc), (foot_x + 0.012, y, zc))
        # A clamp where the arm meets the head.
        p.box("paint_frame", (0.03, 0.03, 0.03), (-w / 2 + 0.005, y, zc), bevel=0.004)
    p.tube("paint_frame", 0.008, (-w / 2 - 0.02, ya, zc), (foot_x + 0.06, yb + 0.02, zc))
    bolts = []
    for y in (ya, yb):
        # The foot plate, flat on the cab's side: 70 mm tall, 50 mm fore and aft, 8 mm thick.
        p.box("black_metal", (0.008, 0.07, 0.05), (foot_x, y, zc), bevel=0.0015)
        for dy in (-0.022, 0.022):
            bolts.append([round(foot_x + 0.004, 4), round(y + dy, 4), round(zc, 4)])
    return p, bolts, [1.0, 0.0, 0.0]


def screen(lo, hi):
    """A round head on a cranked arm down and in to a foot plate on the screen pillar (two bolts)."""
    p = Part("mirror")
    r = min(0.08, (hi[1] - lo[1]) * 0.45)
    p.disc("paint_frame", r, 0.035, (0.0, 0.0, 0.025))
    p.disc("raw_steel", r - 0.009, 0.004, (0.0, 0.0, 0.0065))
    foot = (lo[0] + 0.006, lo[1] + 0.012, 0.02)
    elbow = (lo[0] * 0.45, lo[1] * 0.55, 0.025)
    p.tube("paint_frame", 0.009, (0.0, -r * 0.5, 0.025), elbow)
    p.tube("paint_frame", 0.009, elbow, (foot[0] + 0.01, foot[1], foot[2]))
    p.box("paint_frame", (0.022, 0.022, 0.022), elbow, bevel=0.003)
    # The foot: flat on the pillar's side, 60 mm tall, 30 mm fore and aft.
    p.box("black_metal", (0.007, 0.06, 0.03), foot, bevel=0.0015)
    bolts = [[round(foot[0] + 0.0035, 4), round(foot[1] + dy, 4), round(foot[2], 4)] for dy in (-0.018, 0.018)]
    return p, bolts, [1.0, 0.0, 0.0]


def wing(lo, hi):
    """A round head on a stalk standing up from a foot plate on the wing's top (two bolts)."""
    p = Part("mirror")
    r = 0.06
    p.disc("paint_frame", r, 0.03, (0.0, 0.0, 0.012))
    p.disc("raw_steel", r - 0.008, 0.004, (0.0, 0.0, -0.0045))
    base_y = lo[1] + 0.004
    p.tube("paint_frame", 0.008, (0.0, base_y + 0.01, 0.012), (0.0, -r * 0.6, 0.012))
    p.box("paint_frame", (0.02, 0.022, 0.02), (0.0, -r * 0.75, 0.012), bevel=0.003)
    # The foot: flat on the wing, 30 mm across, 60 mm fore and aft, 7 mm thick.
    p.box("black_metal", (0.03, 0.007, 0.06), (0.0, base_y, 0.012), bevel=0.0015)
    bolts = [[0.0, round(base_y + 0.0035, 4), round(0.012 + dz, 4)] for dz in (-0.02, 0.02)]
    return p, bolts, [0.0, 1.0, 0.0]


MAKERS = {"lorry": lorry, "screen": screen, "wing": wing}


def placing(kind):
    """(pivot, local lo, local hi, on) of her left mirror."""
    n = PLACES[kind]
    return n["pivot"], n["lo"], n["hi"], n["on"]


def clear():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete()


def export(obj, path):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_yup=True, export_apply=True,
                              export_normals=True, export_texcoords=True, export_materials="EXPORT", export_extras=False,
                              export_animations=False, export_tangents=False)


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    render = argv[argv.index("--render") + 1] if "--render" in argv else None
    os.makedirs(OUT, exist_ok=True)
    sheet = {}
    for kind in sorted(STYLE):
        pv, lo, hi, on = placing(kind)
        style = STYLE[kind]
        for side in ("L", "R"):
            clear()
            part, bolts, out = MAKERS[style](lo, hi)
            o = part.finish(mirror=(side == "R"))
            bpy.ops.object.mode_set(mode="EDIT")
            bpy.ops.mesh.select_all(action="SELECT")
            bpy.ops.uv.cube_project(cube_size=1.0)
            bpy.ops.object.mode_set(mode="OBJECT")
            name = "mirror_%s_%s" % (kind, side)
            export(o, os.path.join(OUT, name + ".glb"))
            sgn = 1.0 if side == "L" else -1.0
            sheet[name] = {
                "kind": kind, "side": side, "style": style,
                "pivot": [round(pv[0] * sgn, 4), round(pv[1], 4), round(pv[2], 4)],
                "bolts": [[round(b[0] * sgn, 4), b[1], b[2]] for b in bolts],
                "boltOut": [out[0] * sgn, out[1], out[2]],
                "on": on[:-1] + side if on.endswith("L") else on,
            }
    with open(os.path.join(OUT, "mirrors.json"), "w") as f:
        json.dump(sheet, f, indent=1)
        f.write("\n")
    print("mirrors: %d models written to %s" % (len(sheet), os.path.relpath(OUT, ROOT)))
    if render:
        render_sheet(render)


def render_sheet(path):
    """One of each style, lit, seen from behind and her left (the --render picture)."""
    clear()
    x = 0.0
    for kind in ("ranger", "scout", "wayfarer"):
        pv, lo, hi, on = placing(kind)
        part, _, _ = MAKERS[STYLE[kind]](lo, hi)
        o = part.finish()
        o.location = (x, 0, 0)
        x += 0.6
    bpy.ops.object.light_add(type="SUN", location=(1, 3, 4))
    bpy.context.active_object.data.energy = 4
    bpy.ops.object.camera_add(location=(x / 2 - 0.3, 2.2, 0.5), rotation=(math.radians(80), 0, math.radians(180)))
    cam = bpy.context.active_object
    cam.data.lens = 35
    sc = bpy.context.scene
    sc.camera = cam
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 24
    if sc.world is None:
        sc.world = bpy.data.worlds.new("sheet")
    sc.world.color = (0.35, 0.37, 0.4)
    sc.render.resolution_x, sc.render.resolution_y = 1600, 700
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    main()
