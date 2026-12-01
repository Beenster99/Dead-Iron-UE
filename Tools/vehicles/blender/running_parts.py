"""The running gear's new parts, made in Blender from a script (fault-finding board stage D4, Docs/RunningGear.md).

Every part the running gear's faults live on that Dead Iron never drew: the regulator (control box), the fuse box
and its fuses, the headlamp bulbs, the engine's earth strap, the clutch and its release bearing, the propeller
shafts' universal joints, the wheel bearings, the rear half shafts, the brake drums and shoes, the flexible brake
hoses, the master cylinder (its reservoir see-through, so the fluid's level shows), the track rod ends, the
steering box, the dampers and the spring shackles. Drawn as Dead Iron draws its trucks: turned and boxed pieces in
real metres, bevelled edges, one material per surface tag (raw_steel, black_metal, rubber, brass, glass,
paint_frame) so the vehicle materials, blasting and painting act on them as on the rest of her.

Each is written twice, heavy (the big trucks) and light (the Scout and the Wayfarer, three quarters the size),
and a part that faces one side (a track rod end, a half shaft) once for each side, as

    Data/Vehicles/_running/<family>_<heavy|light>[_L|_R].glb

with its origin at its pivot (where it is held on) and glTF's frame (+Y up, +X her left, +Z forward). Then
Tools/vehicles/running_parts.py (plain Python, run by CI with --check) copies each into every kind's parts/ as
the part it is and writes its place in vehicle.json.

Run it with Blender 4.2 or later, or the `bpy` module from pip on Python 3.11:

    python3.11 Tools/vehicles/blender/running_parts.py [--render <png>]
    blender -b --python Tools/vehicles/blender/running_parts.py -- [--render <png>]

Blender's frame here: X her left, Y her back (glTF's -Z), Z up. A pivot is Blender's origin.
"""
import math
import os
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
OUT = os.path.join(ROOT, "Data", "Vehicles", "_running")

# The trucks' own surfaces (vehicle.json "surfaces", as the export writes them).
SURFACES = {
    "raw_steel": ((0.2582, 0.2789, 0.2961), 1.0, 0.55),
    "black_metal": ((0.0075, 0.008, 0.0086), 0.6, 0.6),
    "rubber": ((0.0137, 0.0144, 0.0152), 0.0, 0.9),
    "brass": ((0.3916, 0.2423, 0.0482), 1.0, 0.4),
    "glass": ((0.3968, 0.5457, 0.624), 0.0, 0.05),
    "paint_frame": ((0.0252, 0.0273, 0.0284), 0.0, 0.7),
}

FWD = (0.0, -1.0, 0.0)   # her forward in Blender's frame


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
        if tag == "glass":
            b.inputs["Alpha"].default_value = 0.35
    return m


class Part:
    """The pieces of one part as they are made; finish() joins them into one object about the origin."""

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
        bpy.ops.object.shade_smooth() if bevel > 0 else None
        self.objs.append(o)
        return o

    def cyl(self, tag, r, length, at, axis="x", seg=24, bevel=0.0, r2=None):
        """A cylinder (a cone with r2) of radius r, length along an axis ('x' across her, 'y' fore and aft, 'z' up)."""
        rot = {"x": (0, math.pi / 2, 0), "y": (math.pi / 2, 0, 0), "z": (0, 0, 0)}[axis]
        if r2 is None:
            bpy.ops.mesh.primitive_cylinder_add(vertices=seg, radius=r, depth=length, location=at, rotation=rot)
        else:
            bpy.ops.mesh.primitive_cone_add(vertices=seg, radius1=r, radius2=r2, depth=length, location=at, rotation=rot)
        return self._take(tag, bevel)

    def box(self, tag, size, at, bevel=0.0, rot=(0, 0, 0)):
        bpy.ops.mesh.primitive_cube_add(size=1, location=at, rotation=rot)
        o = bpy.context.active_object
        o.scale = size
        bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
        return self._take(tag, bevel)

    def ball(self, tag, r, at, seg=20):
        bpy.ops.mesh.primitive_uv_sphere_add(segments=seg, ring_count=seg // 2, radius=r, location=at)
        o = self._take(tag)
        bpy.ops.object.shade_smooth()
        return o

    def ring(self, tag, r, minor, at, axis="x", seg=28):
        rot = {"x": (0, math.pi / 2, 0), "y": (math.pi / 2, 0, 0), "z": (0, 0, 0)}[axis]
        bpy.ops.mesh.primitive_torus_add(major_radius=r, minor_radius=minor, major_segments=seg, minor_segments=10, location=at, rotation=rot)
        o = self._take(tag)
        bpy.ops.object.shade_smooth()
        return o

    def arc(self, tag, r_in, r_out, width, a0, a1, at=(0, 0, 0), seg=16):
        """A curved block about the x axis (a brake shoe's web or lining): between radii, across `width` in x,
        from angle a0 to a1 (radians, 0 = up, towards her back)."""
        verts, faces = [], []
        for k in range(seg + 1):
            a = a0 + (a1 - a0) * k / seg
            for r in (r_in, r_out):
                for x in (-width / 2, width / 2):
                    verts.append((at[0] + x, at[1] + r * math.sin(a), at[2] + r * math.cos(a)))
        for k in range(seg):
            b, n = 4 * k, 4 * (k + 1)
            # (inner, outer) x (left, right): 0 in-l, 1 in-r, 2 out-l, 3 out-r
            faces += [(b + 0, b + 1, n + 1, n + 0), (b + 2, n + 2, n + 3, b + 3), (b + 0, n + 0, n + 2, b + 2), (b + 1, b + 3, n + 3, n + 1)]
        faces += [(0, 2, 3, 1), (4 * seg + 0, 4 * seg + 1, 4 * seg + 3, 4 * seg + 2)]
        me = bpy.data.meshes.new(tag + "_arc")
        me.from_pydata(verts, [], faces)
        me.update()
        o = bpy.data.objects.new(tag + "_arc", me)
        bpy.context.collection.objects.link(o)
        bpy.ops.object.select_all(action="DESELECT")
        o.select_set(True)
        bpy.context.view_layer.objects.active = o
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.mesh.normals_make_consistent(inside=False)
        bpy.ops.object.mode_set(mode="OBJECT")
        return self._take(tag)

    def finish(self, scale=1.0, mirror=False):
        bpy.ops.object.select_all(action="DESELECT")
        for o in self.objs:
            o.select_set(True)
        bpy.context.view_layer.objects.active = self.objs[0]
        bpy.ops.object.join()
        o = bpy.context.active_object
        o.name = o.data.name = self.name
        # (The joined object takes its first piece's place and turn: bake them in, so the part's origin is the
        # world's, where every piece was made about, and the glb's node carries no transform of its own.)
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        o.scale = (-scale if mirror else scale, scale, scale)
        bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
        if mirror:
            # (A mirror turns the faces inside out: put them right.)
            bpy.ops.object.mode_set(mode="EDIT")
            bpy.ops.mesh.select_all(action="SELECT")
            bpy.ops.mesh.flip_normals()
            bpy.ops.object.mode_set(mode="OBJECT")
        return o


# ---- the parts (heavy size; light is three quarters). Each returns its Part. ----------------------------

def regulator():
    """The control box: a black pressed-steel cover on a base plate, its back (+X) against her inner wing, three
    brass terminals underneath and a fixing lug each end."""
    p = Part("regulator")
    p.box("black_metal", (0.006, 0.16, 0.10), (0.003, 0, 0), bevel=0.001)
    p.box("black_metal", (0.055, 0.135, 0.085), (-0.03, 0, 0.002), bevel=0.008)
    p.box("raw_steel", (0.004, 0.03, 0.03), (0.002, 0.095, 0), bevel=0.001)
    p.box("raw_steel", (0.004, 0.03, 0.03), (0.002, -0.095, 0), bevel=0.001)
    for k, y in enumerate((-0.04, 0, 0.04)):
        p.cyl("brass", 0.006, 0.02, (-0.025, y, -0.052), axis="z", seg=12)
        p.cyl("brass", 0.009, 0.004, (-0.025, y, -0.044), axis="z", seg=6)
    return p


def fuse_box():
    """The fuse box: a black bakelite block with two pairs of brass clips (the fuses are parts of their own), its
    back (+X) to her inner wing."""
    p = Part("fuseBox")
    p.box("black_metal", (0.022, 0.12, 0.075), (-0.011, 0, 0), bevel=0.004)
    for z in (0.018, -0.018):
        for y in (-0.025, 0.025):
            p.box("brass", (0.01, 0.006, 0.012), (-0.026, y, z), bevel=0.001)
        p.cyl("brass", 0.004, 0.012, (-0.024, -0.05, z), axis="x", seg=8)
        p.cyl("brass", 0.004, 0.012, (-0.024, 0.05, z), axis="x", seg=8)
    return p


def fuse():
    """A glass cartridge fuse with brass end caps, along her length, its middle at the origin."""
    p = Part("fuse")
    p.cyl("glass", 0.0035, 0.024, (0, 0, 0), axis="y", seg=12)
    p.cyl("brass", 0.0042, 0.007, (0, -0.0135, 0), axis="y", seg=12)
    p.cyl("brass", 0.0042, 0.007, (0, 0.0135, 0), axis="y", seg=12)
    p.cyl("raw_steel", 0.0006, 0.022, (0, 0, 0), axis="y", seg=6)
    return p


def bulb():
    """A headlamp bulb: the glass envelope forward, the brass bayonet cap behind it with its two pins."""
    p = Part("bulb")
    p.ball("glass", 0.022, (0, -0.012, 0))
    p.cyl("glass", 0.011, 0.02, (0, 0.008, 0), axis="y", seg=16)
    p.cyl("brass", 0.0125, 0.022, (0, 0.026, 0), axis="y", seg=20)
    p.cyl("brass", 0.003, 0.01, (0.0145, 0.026, 0), axis="x", seg=8)
    p.cyl("brass", 0.003, 0.01, (-0.0145, 0.026, 0), axis="x", seg=8)
    p.ball("raw_steel", 0.003, (0, 0.038, 0), seg=8)
    return p


def earth_strap():
    """The engine's earth strap: a flat braided copper strap (brass-coloured) with a steel ring lug each end,
    hanging from the origin (its top lug)."""
    p = Part("earthStrap")
    p.box("brass", (0.004, 0.026, 0.17), (0, 0, -0.1), bevel=0.0012)
    for z in (-0.06, -0.1, -0.14):
        p.box("brass", (0.0045, 0.027, 0.004), (0, 0, z))
    for z in (0, -0.2):
        p.cyl("raw_steel", 0.016, 0.004, (0, 0, z), axis="x", seg=16)
        p.cyl("raw_steel", 0.007, 0.012, (0, 0, z), axis="x", seg=6)
    return p


def clutch():
    """The clutch: the pressure plate's pressed steel cover with its diaphragm fingers, and the friction plate in
    front of it (towards the engine's flywheel, forward). Origin on the crank's centre at the cover's face."""
    p = Part("clutch")
    p.cyl("raw_steel", 0.175, 0.045, (0, 0.0225, 0), axis="y", seg=36, bevel=0.004)
    p.cyl("raw_steel", 0.19, 0.006, (0, 0.003, 0), axis="y", seg=36)
    for k in range(6):
        a = 2 * math.pi * k / 6
        p.cyl("raw_steel", 0.008, 0.012, (0.18 * math.cos(a), 0.004, 0.18 * math.sin(a)), axis="y", seg=6)
    for k in range(12):
        a = 2 * math.pi * (k + 0.5) / 12
        p.box("raw_steel", (0.016, 0.004, 0.08), (0.08 * math.cos(a), 0.047, 0.08 * math.sin(a)), rot=(0, -a + math.pi / 2, 0))
    p.cyl("black_metal", 0.155, 0.012, (0, -0.008, 0), axis="y", seg=36)
    p.cyl("raw_steel", 0.045, 0.03, (0, -0.012, 0), axis="y", seg=16)
    return p


def release_bearing():
    """The clutch release bearing on its carrier: a steel race with a black carrier and its fork's lugs."""
    p = Part("releaseBearing")
    p.cyl("raw_steel", 0.046, 0.022, (0, 0, 0), axis="y", seg=28, bevel=0.002)
    p.cyl("black_metal", 0.034, 0.05, (0, 0.03, 0), axis="y", seg=20)
    p.box("black_metal", (0.11, 0.012, 0.016), (0, 0.03, 0), bevel=0.002)
    return p


def joint():
    """A universal joint: the spider's cross with its four bearing caps, and the two yokes either side, along her
    length. Origin at the cross."""
    p = Part("joint")
    p.cyl("raw_steel", 0.011, 0.085, (0, 0, 0), axis="x", seg=12)
    p.cyl("raw_steel", 0.011, 0.085, (0, 0, 0), axis="z", seg=12)
    for at, ax in (((0.042, 0, 0), "x"), ((-0.042, 0, 0), "x"), ((0, 0, 0.042), "z"), ((0, 0, -0.042), "z")):
        p.cyl("black_metal", 0.016, 0.018, at, axis=ax, seg=12)
    for y, ax in ((0.03, "x"), (-0.03, "z")):
        side = (0.044, 0, 0) if ax == "x" else (0, 0, 0.044)
        for s in (1, -1):
            p.box("black_metal", (0.016 if ax == "x" else 0.03, 0.05, 0.03 if ax == "x" else 0.016), (side[0] * s, y, side[2] * s), bevel=0.003)
        p.cyl("black_metal", 0.05, 0.016, (0, y * 1.9, 0), axis="y", seg=20, bevel=0.002)
    return p


def hub():
    """A wheel bearing: the outer race and its rollers' cage, across her (x). Origin at its middle."""
    p = Part("hub")
    p.cyl("raw_steel", 0.075, 0.045, (0, 0, 0), axis="x", seg=32, bevel=0.002)
    p.cyl("black_metal", 0.058, 0.05, (0, 0, 0), axis="x", seg=24)
    p.cyl("raw_steel", 0.04, 0.056, (0, 0, 0), axis="x", seg=20)
    return p


def half_shaft():
    """A rear half shaft: its flange (the wheel studs' plate) at the origin, the shaft running in towards her
    middle (-X: made for her left, mirrored for her right)."""
    p = Part("halfShaft")
    p.cyl("raw_steel", 0.085, 0.014, (0, 0, 0), axis="x", seg=32, bevel=0.002)
    p.cyl("raw_steel", 0.035, 0.05, (-0.03, 0, 0), axis="x", seg=20)
    p.cyl("raw_steel", 0.021, 0.6, (-0.35, 0, 0), axis="x", seg=16)
    p.cyl("raw_steel", 0.026, 0.06, (-0.66, 0, 0), axis="x", seg=16)
    for k in range(6):
        a = 2 * math.pi * k / 6
        p.cyl("raw_steel", 0.006, 0.03, (0.012, 0.06 * math.cos(a), 0.06 * math.sin(a)), axis="x", seg=8)
    return p


def drum():
    """A brake drum: cast iron (black), its rim and cooling ribs, a turned steel face and six wheel studs. Across
    her (x), origin at its middle."""
    p = Part("drum")
    p.cyl("black_metal", 0.22, 0.12, (0, 0, 0), axis="x", seg=40, bevel=0.004)
    for x in (-0.035, 0.0, 0.035):
        p.cyl("black_metal", 0.228, 0.01, (x, 0, 0), axis="x", seg=40)
    p.cyl("raw_steel", 0.12, 0.01, (0.062, 0, 0), axis="x", seg=32)
    p.cyl("raw_steel", 0.05, 0.03, (0.07, 0, 0), axis="x", seg=20)
    for k in range(6):
        a = 2 * math.pi * k / 6
        p.cyl("raw_steel", 0.008, 0.05, (0.08, 0.09 * math.cos(a), 0.09 * math.sin(a)), axis="x", seg=8)
    return p


def shoes():
    """A pair of brake shoes: steel webs and tables with their linings, top and bottom, the springs between them
    and the wheel cylinder at the top. Across her (x), origin at the drum's middle."""
    p = Part("shoes")
    for a0, a1 in ((-1.35, 1.35), (math.pi - 1.35, math.pi + 1.35)):
        p.arc("raw_steel", 0.15, 0.188, 0.004, a0, a1)
        p.arc("raw_steel", 0.186, 0.192, 0.05, a0, a1)
        p.arc("rubber", 0.192, 0.205, 0.046, a0 + 0.05, a1 - 0.05)
    p.cyl("black_metal", 0.014, 0.07, (0, 0, 0.16), axis="y", seg=12)
    p.cyl("raw_steel", 0.004, 0.16, (0.006, 0, -0.12), axis="y", seg=8)
    p.cyl("raw_steel", 0.004, 0.16, (0.006, 0, 0.12), axis="y", seg=8)
    return p


def brake_hose():
    """A flexible brake hose: black rubber with a steel crimped end and union nut each end, upright, hanging from
    the origin (its top union on her frame)."""
    p = Part("brakeHose")
    p.cyl("rubber", 0.0085, 0.22, (0, 0, -0.13), axis="z", seg=12)
    for z in (-0.012, -0.248):
        p.cyl("raw_steel", 0.011, 0.025, (0, 0, z), axis="z", seg=12)
        p.cyl("raw_steel", 0.013, 0.012, (0, 0, z + (0.014 if z > -0.1 else -0.014)), axis="z", seg=6)
    return p


def master_cylinder():
    """The brake master cylinder: its cast body along her length with the mounting flange (-X: her right inner
    wing), and on top a see-through reservoir with a brass filler cap, so the fluid's level shows."""
    p = Part("masterCylinder")
    p.box("black_metal", (0.012, 0.03, 0.1), (-0.006, 0.0, 0), bevel=0.002)
    p.cyl("black_metal", 0.026, 0.17, (0.03, 0.0, 0), axis="y", seg=24, bevel=0.002)
    p.cyl("raw_steel", 0.008, 0.03, (0.03, 0.095, 0), axis="y", seg=10)
    p.box("glass", (0.05, 0.07, 0.06), (0.03, -0.02, 0.055), bevel=0.006)
    p.cyl("brass", 0.016, 0.014, (0.03, -0.02, 0.092), axis="z", seg=16, bevel=0.001)
    p.cyl("raw_steel", 0.005, 0.03, (0.055, -0.06, -0.01), axis="x", seg=8)
    return p


def track_rod_end():
    """A track rod end: the ball joint's black housing, its rubber boot and the taper pin going down into the
    steering arm with its castle nut, the threaded shank running in towards her middle (-X: her left's; mirrored
    for her right). Origin at the ball."""
    p = Part("trackRodEnd")
    p.ball("black_metal", 0.032, (0, 0, 0))
    p.cyl("black_metal", 0.02, 0.06, (-0.05, 0, 0), axis="x", seg=16, bevel=0.002)
    p.cyl("raw_steel", 0.014, 0.08, (-0.11, 0, 0), axis="x", seg=12)
    for k in range(6):
        p.cyl("raw_steel", 0.0155, 0.003, (-0.08 - 0.009 * k, 0, 0), axis="x", seg=12)
    p.cyl("rubber", 0.026, 0.03, (0, 0, -0.035), axis="z", seg=16, r2=0.012)
    p.cyl("raw_steel", 0.011, 0.06, (0, 0, -0.07), axis="z", seg=12)
    p.cyl("raw_steel", 0.016, 0.012, (0, 0, -0.1), axis="z", seg=6)
    return p


def steering_box():
    """The steering box: the cast body bolted to her frame, the column's input shaft up and back, the sector
    shaft out and the drop arm hanging down from it. Origin at the body's middle."""
    p = Part("steeringBox")
    p.box("black_metal", (0.11, 0.15, 0.12), (0, 0, 0), bevel=0.012)
    p.cyl("black_metal", 0.055, 0.12, (0, 0, 0), axis="x", seg=24, bevel=0.004)
    p.cyl("raw_steel", 0.016, 0.16, (0, 0.06, 0.12), axis="z", seg=12)
    p.cyl("raw_steel", 0.02, 0.04, (0.075, 0, 0), axis="x", seg=12)
    p.box("black_metal", (0.025, 0.05, 0.2), (0.1, 0, -0.09), bevel=0.006)
    p.ball("black_metal", 0.018, (0.1, 0, -0.19))
    for y in (-0.05, 0.05):
        for z in (-0.04, 0.04):
            p.cyl("raw_steel", 0.011, 0.012, (-0.058, y, z), axis="x", seg=6)
    return p


def damper():
    """A telescopic damper: the black body below with its eye on the axle (the origin), the chrome rod and its
    dust shroud above to the top eye on her frame. 0.42 m eye to eye (heavy)."""
    p = Part("damper")
    p.ring("raw_steel", 0.02, 0.008, (0, 0, 0), axis="x", seg=20)
    p.cyl("black_metal", 0.032, 0.24, (0, 0, 0.14), axis="z", seg=24, bevel=0.003)
    p.cyl("raw_steel", 0.011, 0.12, (0, 0, 0.3), axis="z", seg=12)
    p.cyl("black_metal", 0.036, 0.1, (0, 0, 0.33), axis="z", seg=24, bevel=0.003)
    p.ring("raw_steel", 0.02, 0.008, (0, 0, 0.42), axis="x", seg=20)
    p.cyl("rubber", 0.012, 0.03, (0, 0, 0), axis="x", seg=12)
    p.cyl("rubber", 0.012, 0.03, (0, 0, 0.42), axis="x", seg=12)
    return p


def shackle():
    """A spring shackle: two side plates and the two pins with their bushes, the top pin on her frame's hanger and
    the bottom one through the spring's eye. Origin at its middle."""
    p = Part("shackle")
    for x in (-0.055, 0.055):
        p.box("black_metal", (0.012, 0.04, 0.14), (x, 0, 0), bevel=0.004)
    for z in (-0.05, 0.05):
        p.cyl("raw_steel", 0.012, 0.13, (0, 0, z), axis="x", seg=14)
        p.cyl("rubber", 0.02, 0.09, (0, 0, z), axis="x", seg=16)
        for x in (-0.068, 0.068):
            p.cyl("raw_steel", 0.016, 0.008, (x, 0, z), axis="x", seg=6)
    return p


FAMILIES = [
    ("regulator", regulator, False), ("fuseBox", fuse_box, False), ("fuse", fuse, False), ("bulb", bulb, False),
    ("earthStrap", earth_strap, False), ("clutch", clutch, False), ("releaseBearing", release_bearing, False),
    ("joint", joint, False), ("hub", hub, True), ("halfShaft", half_shaft, True), ("drum", drum, True),
    ("shoes", shoes, True), ("brakeHose", brake_hose, False), ("masterCylinder", master_cylinder, False),
    ("trackRodEnd", track_rod_end, True), ("steeringBox", steering_box, False), ("damper", damper, False),
    ("shackle", shackle, False),
]
SIZES = {"heavy": 1.0, "light": 0.75}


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
    made = []
    for fam, make, sided in FAMILIES:
        for size, s in SIZES.items():
            for side in (("L", "R") if sided else ("",)):
                clear()
                o = make().finish(scale=s, mirror=(side == "R"))
                # (Box UVs at 1 m a unit, as the trucks': the vehicle materials' grain and wear.)
                bpy.ops.object.mode_set(mode="EDIT")
                bpy.ops.mesh.select_all(action="SELECT")
                bpy.ops.uv.cube_project(cube_size=1.0)
                bpy.ops.object.mode_set(mode="OBJECT")
                name = "%s_%s%s" % (fam, size, "_" + side if side else "")
                export(o, os.path.join(OUT, name + ".glb"))
                made.append(name)
    print("running_parts: %d models written to %s" % (len(made), os.path.relpath(OUT, ROOT)))
    if render:
        render_sheet(render)


def render_sheet(path):
    """Every heavy part laid out in a row, lit, for a look (the --render picture)."""
    clear()
    x = 0.0
    for fam, make, sided in FAMILIES:
        o = make().finish(scale=1.0)
        o.location = (x, 0, 0)
        x += 0.45
    bpy.ops.object.light_add(type="SUN", location=(0, -3, 5))
    bpy.context.active_object.data.energy = 4
    bpy.ops.object.camera_add(location=(x / 2, -5.5, 1.6), rotation=(math.radians(78), 0, 0))
    cam = bpy.context.active_object
    cam.data.lens = 30
    sc = bpy.context.scene
    sc.camera = cam
    # Cycles on the CPU: it needs no GPU or display, so the picture renders on a headless machine too.
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 24
    if sc.world is None:
        sc.world = bpy.data.worlds.new("sheet")
    sc.world.color = (0.35, 0.37, 0.4)
    sc.render.resolution_x, sc.render.resolution_y = 2400, 700
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    main()
