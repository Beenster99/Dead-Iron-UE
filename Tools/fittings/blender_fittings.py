"""Dead Iron UE's small fittings, made in Blender from a script (Docs/Tools.md "Fittings").

The pieces the game used to draw from the engine's basic shapes (Data/Quality/standins.json), each modelled at
its real size with bevelled edges and period 1970s military and workshop detail, its procedural materials
baked to one PBR texture set (colour, ORM, normal) as the hand tools' are (Tools/tools/toolkit.py), with two
decimated LODs:

  cabLamp          a cab's dome lamp: pressed steel housing on a flange screwed up under the roof, a steel
                   bezel with two screws round its lens, a rubber grommet where the lead goes up
  cabLampLens      its ribbed lens (one plain material: the game gives it the glowing lens look)
  primerLever      the lift pump's hand priming lever: pressed steel arm, splined boss, nut, black ball knob
  stopLever        the injection pump's stop lever: the same with a cable trunnion and a red knob
  winchBox         a winch's control box: cast box, screwed cover, gasket, data plate, gland, rubber boot
  winchBoxLever    its lever: a steel rod with a green ball knob, pivoting in the boot
  rampRail         a loading ramp's kerb rail, rolled hollow section (the game stretches it to the ramp)
  rampHinge        the clevis cheeks, pin and R-clip at a rail's hinge end
  rampToe          a rail's tapered toe at the ramp's foot
  rampToePlate     the toe plate between a ramp's two rails
  rampSlat         a pressed steel tread slat with notched grip bars, welded between the rails
  tiltBedSection   half a metre of a tilt bed: tread plate on channel side rails with a stake pocket
  rampControl      the ramps' control station: a hi-vis yellow box with a rain hood, green UP and red DOWN
                   mushroom buttons in guard collars, their plates and a conduit out of the bottom
  jackRam          a trolley jack's chrome extension ram (the game stretches it to the lift)
  jackSaddle       its serrated cup saddle
  standPin         an axle stand's ratchet bar with its V-cradle saddle
  migTorch         a MIG welding torch: copper nozzle, swan neck, ribbed handle with trigger, spring guard
  airlinePlug      an air line's male coupling plug: brass probe and hex, crimped ferrule, hose stub
  clockHourHand    the station clock's black baton hour hand
  clockMinuteHand  and its minute hand
  clampRed         a battery charger's heavy-duty crocodile clamp: copper jaws, spring, red sleeves
  clampBlack       the same, black

The frame (Blender's, metres, z up) and origin of each are what the game turns and places them by (each
builder's notes say them; the sockets and stretch axis are written into fittings.json). The importer puts a "Frame" socket on the origin
(its X Blender's +x, its Z Blender's +z) and the record's other sockets, so the game never depends on the
glTF importer's axes (Look/DIFittings).

Run it (Blender 4.2 or later, or the `bpy` module from pip on Python 3.11, as the hand tools are):

    python3.11 Tools/fittings/blender_fittings.py [ids...] [--quick] [--no-render] [--previews DIR]

It writes Data/Fittings/<id>/<id>_LOD{0,1,2}.glb (a plain piece only LOD0), Data/Fittings/fittings.json
(sizes, sockets, triangles: Tools/fittings/ue_import_fittings.py and Tools/fittings/check_fittings.py read
it) and previews in Data/Fittings/Previews (not kept in Git), or DIR. As with the tools, it refuses to
write a piece whose parts have two faces in one plane (z-fighting).
"""
import json
import math
import os
import sys
import time

import bpy
import bmesh  # (after bpy: bpy provides it)
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "tools"))
import toolkit as K  # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(ROOT, "Data", "Fittings")
LABELS = os.path.join(OUT, "Labels")
RES, SAMPLES = (1100, 800), 48


def srgb(h):
    """A linear colour from a hex sRGB one (Dead Iron's colours are given that way)."""
    def lin(c):
        c /= 255.0
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    return (lin((h >> 16) & 255), lin((h >> 8) & 255), lin(h & 255))


# ---------------------------------------------------------------------------------------------
# Materials (made fresh in each piece's scene)

def materials():
    M = {}
    M["steel"] = K.m_metal("steel", (0.60, 0.60, 0.61), 0.40, var=0.08, grime=0.5)
    M["brightsteel"] = K.m_metal("brightsteel", (0.70, 0.70, 0.71), 0.30, var=0.06, brushed="z", grime=0.35)
    M["rawsteel"] = K.m_metal("rawsteel", (0.27, 0.29, 0.31), 0.55, var=0.14, grime=0.55, scratches=0.9)
    M["zinc"] = K.m_metal("zinc", (0.66, 0.67, 0.66), 0.42, var=0.12, grime=0.5)
    M["chrome"] = K.m_metal("chrome", (0.86, 0.86, 0.87), 0.10, var=0.04, brushed="z", grime=0.25, bump=0.02)
    M["brass"] = K.m_metal("brass", (0.78, 0.58, 0.25), 0.32, var=0.1, grime=0.55)
    M["copper"] = K.m_metal("copper", (0.72, 0.38, 0.22), 0.38, var=0.1, grime=0.6)
    M["blackoxide"] = K.m_metal("blackoxide", (0.10, 0.10, 0.11), 0.5, var=0.1, grime=0.3)
    M["castiron"] = K.m_cast("castiron", (0.22, 0.22, 0.22), 0.6, 0.9, grime=0.45, pits=0.4)
    M["blackpaint"] = K.m_paint("blackpaint", (0.025, 0.025, 0.027), 0.5, wear=0.45, grime=0.4)
    M["boxpaint"] = K.m_paint("boxpaint", srgb(0x23282C), 0.55, wear=0.6, grime=0.5)
    M["rampaint"] = K.m_paint("rampaint", (0.11, 0.11, 0.105), 0.55, wear=0.75, grime=0.55, chips=0.7)
    M["hivis"] = K.m_paint("hivis", (0.85, 0.6, 0.03), 0.45, wear=0.55, grime=0.5)
    M["enamel"] = K.m_paint("enamel", (0.012, 0.012, 0.013), 0.42, wear=0.15, grime=0.15, chips=0.05)
    M["redpaint"] = K.m_paint("redpaint", srgb(0xA32E24), 0.45, wear=0.6)
    M["bakelite"] = K.m_plastic("bakelite", srgb(0x1C1E20), 0.28, var=0.05, grime=0.35, texture=0.04)
    M["redknob"] = K.m_plastic("redknob", srgb(0xA32E24), 0.3, var=0.05, grime=0.35)
    M["greenknob"] = K.m_plastic("greenknob", srgb(0x2F6B34), 0.3, var=0.05, grime=0.35)
    M["greenbutton"] = K.m_plastic("greenbutton", (0.03, 0.42, 0.06), 0.3, var=0.05, grime=0.4)
    M["redbutton"] = K.m_plastic("redbutton", (0.62, 0.035, 0.025), 0.3, var=0.05, grime=0.4)
    M["blackplastic"] = K.m_plastic("blackplastic", (0.025, 0.025, 0.027), 0.5, texture=0.1)
    M["rubber"] = K.m_rubber("rubber")
    M["hose"] = K.m_rubber("hose", (0.55, 0.16, 0.03), 0.7, grime=0.5)
    M["redpvc"] = K.m_plastic("redpvc", (0.55, 0.03, 0.02), 0.4, var=0.06, grime=0.45, texture=0.08)
    M["blackpvc"] = K.m_plastic("blackpvc", (0.02, 0.02, 0.022), 0.45, var=0.06, grime=0.35, texture=0.08)
    M["spatter"] = m_spatter("spatter")
    M["tread"] = m_tread("tread", (0.13, 0.13, 0.125))
    M["gasket"] = K.m_rubber("gasket", (0.03, 0.03, 0.03), 0.9, grime=0.5)
    return M


def m_spatter(name):
    """A MIG nozzle's copper, heat-blued toward its end and freckled with weld spatter."""
    def fn(n):
        co = n.coord("Object")
        sep = n.new("ShaderNodeSeparateXYZ")
        n.link(co, sep.inputs[0])
        heat = n.ramp(sep.outputs["Z"], 1.0, 0.0, -0.035, 0.0)    # (z 0 the tip, hotter toward it)
        spots = n.ramp(n.noise(900.0, 2.0, 0.5, co), 0.0, 1.0, 0.66, 0.70)
        smudge = n.noise(60.0, 4.0, 0.6, co)
        copper = (0.72, 0.38, 0.22)
        blued = (0.18, 0.12, 0.16)
        col = n.mix(n.ramp(heat, 0.0, 1.0, 0.25, 1.0), copper, blued)
        col = n.mix(n.math("MULTIPLY", smudge, 0.4), col, (0.20, 0.12, 0.08))
        col = n.mix(spots, col, (0.08, 0.075, 0.07))
        r = n.math("ADD", 0.38, n.math("MULTIPLY", heat, 0.25))
        r = n.math("ADD", r, n.math("MULTIPLY", spots, 0.35), clamp=True)
        met = n.math("SUBTRACT", 1.0, n.math("MULTIPLY", spots, 0.8))
        nn = n.bump(spots, 0.6, 0.0004, n.bevel_normal(0.0005))
        return col, r, met, nn
    return K.MAT(name, fn)


def m_tread(name, tint):
    """Painted tread (chequer) plate: raised lugs 30 mm long in a herringbone grid of 30 mm, worn bright on
    their tops where wheels run, grime between them (a bump the bake turns into the normal map)."""
    def fn(n):
        co = n.coord("Object")
        sep = n.new("ShaderNodeSeparateXYZ")
        n.link(co, sep.inputs[0])
        p = 0.030
        u = n.math("DIVIDE", sep.outputs["X"], p)
        v = n.math("DIVIDE", sep.outputs["Y"], p)
        fu = n.math("SUBTRACT", n.math("FRACT", u), 0.5)
        fv = n.math("SUBTRACT", n.math("FRACT", v), 0.5)
        par = n.math("MODULO", n.math("ADD", n.math("FLOOR", u), n.math("FLOOR", v)), 2.0)
        par = n.math("ABSOLUTE", par)
        s = n.math("SUBTRACT", 1.0, n.math("MULTIPLY", par, 2.0))           # +1 or -1: the lug's lean
        c = 0.7071
        a = n.math("MULTIPLY", n.math("ADD", fu, n.math("MULTIPLY", fv, s)), c)
        b = n.math("MULTIPLY", n.math("SUBTRACT", fv, n.math("MULTIPLY", fu, s)), c)
        d = n.math("ADD", n.math("POWER", n.math("DIVIDE", a, 0.42), 2.0), n.math("POWER", n.math("DIVIDE", b, 0.10), 2.0))
        lug = n.ramp(d, 1.0, 0.0, 0.55, 1.0)
        e = n.edge(0.002)
        mottle = n.noise(25.0, 4.0, 0.6, co)
        cav = n.cavity(0.01)
        dirt = n.math("MULTIPLY", n.ramp(cav, 1.0, 0.0, 0.5, 1.0), 0.5)
        worn = n.math("MULTIPLY", lug, n.ramp(n.noise(6.0, 3.0, 0.6, co), 0.0, 1.0, 0.45, 0.65))
        worn = n.math("ADD", worn, n.math("MULTIPLY", e, 0.8), clamp=True)
        paint = n.mix(n.ramp(mottle, 0.0, 0.25, 0.3, 0.7), tint, (tint[0] * 0.7, tint[1] * 0.7, tint[2] * 0.7))
        col = n.mix(worn, paint, (0.42, 0.42, 0.43))
        col = n.mix(n.math("MULTIPLY", n.math("SUBTRACT", 1.0, lug), dirt), col, (0.05, 0.045, 0.035))
        r = n.mix(worn, 0.6, 0.3, kind="FLOAT")
        met = n.mix(worn, 0.0, 1.0, kind="FLOAT")
        nn = n.bump(lug, 0.9, 0.0025, n.bevel_normal(0.0008))
        return col, r, met, nn
    return K.MAT(name, fn)


# ---------------------------------------------------------------------------------------------
# Small hardware

def hexnut(name, af, h, mat, axis="Z", at=(0, 0, 0), rot=0.0):
    """A hex nut or bolt head: across the flats af, h tall, both ends chamfered."""
    R = af / 2 / math.cos(math.radians(30))
    c = min(h * 0.18, af * 0.08)
    ob = K.lathe(name, [(0, -h / 2), (R - c, -h / 2), (R, -h / 2 + c), (R, h / 2 - c), (R - c, h / 2), (0, h / 2)], 6, mat, smooth=None)
    K.flat(ob)
    K.place(ob, rot=(0, 0, 30 + rot))
    _axis(ob, axis)
    K.place(ob, loc=at)
    return ob


def _axis(ob, axis):
    if axis == "X":
        K.place(ob, rot=(0, 90, 0))
    elif axis == "Y":
        K.place(ob, rot=(-90, 0, 0))
    elif axis == "-X":
        K.place(ob, rot=(0, -90, 0))
    elif axis == "-Y":
        K.place(ob, rot=(90, 0, 0))
    elif axis == "-Z":
        K.place(ob, rot=(180, 0, 0))


def pan_screw(name, r, h, mat, axis="Z", at=(0, 0, 0), slot=True):
    """A slotted pan or cheese head screw, its underside on at, its head toward +axis."""
    # (Its underside sunk a tenth of a millimetre into what it holds, so the two never share a plane.)
    ob = K.lathe(name, [(0, -0.0001), (r, -0.0001), (r, h * 0.55), (r * 0.85, h * 0.92), (r * 0.6, h), (0, h)], 24, mat)
    if slot:
        cut = K.box("slot", (r * 2.4, r * 0.28, h), at=(0, 0, h))
        K.boolean(ob, cut)
    _axis(ob, axis)
    K.place(ob, loc=at)
    return ob


def ball_knob(name, r, mat, at=(0, 0, 0), axis="Z", neck=0.0):
    """A DIN ball knob of radius r, its bore's mouth at at, the ball along +axis (flattened at the mouth)."""
    prof = [(0, 0)]
    prof.append((r * 0.42, 0))
    prof.append((r * 0.5, r * 0.05))
    n = 14
    zc = r * 0.92
    a0 = math.asin(min(1.0, (r * 0.52) / r))
    for k in range(n + 1):
        a = -math.pi / 2 + a0 + (math.pi - a0) * k / n
        prof.append((max(0.0, r * math.cos(a)), zc + r * math.sin(a)))
    prof[-1] = (0.0, zc + r)
    ob = K.lathe(name, prof, 32, mat, smooth=50)
    _axis(ob, axis)
    K.place(ob, loc=at)
    return ob


def bar_between(name, a, b, r, mat, segs=20, chamfer=0.0):
    a, b = Vector(a), Vector(b)
    d = b - a
    ob = K.cyl(name, r, d.length, segs, mat, chamfer=chamfer)
    q = Vector((0, 0, 1)).rotation_difference(d.normalized())
    K.transform_obj(ob, q.to_matrix().to_4x4())
    K.place(ob, loc=(a + b) / 2)
    return ob


def dense(prof, step):
    """A lathe profile with points every step along each of its segments (so an rfunc can rib or knurl it)."""
    out = [prof[0]]
    for a, b in zip(prof, prof[1:]):
        n = max(1, int(math.hypot(b[0] - a[0], b[1] - a[1]) / step))
        for k in range(1, n + 1):
            out.append((a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n))
    return out


def grid_slab(name, w, d, nx, ny, t, mat, bottom=None):
    """A slab w (x) by d (y), t thick, its top at z 0, built on an nx by ny grid so bottom(x, y) -> dz may
    shape its underside (a lens's dome and ribs)."""
    bm = bmesh.new()
    bmesh.ops.create_grid(bm, x_segments=nx, y_segments=ny, size=0.5)
    for v in bm.verts:
        v.co.x *= w
        v.co.y *= d
    f = list(bm.faces)
    r = bmesh.ops.extrude_face_region(bm, geom=f)
    top = [v for v in r["geom"] if isinstance(v, bmesh.types.BMVert)]
    bmesh.ops.translate(bm, verts=top, vec=(0, 0, t))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    ob = K.obj_from_bm(name, bm, mat)
    K.place(ob, loc=(0, 0, -t))
    if bottom is not None:
        for v in ob.data.vertices:
            if v.co.z < -t + 1e-6:
                v.co.z += bottom(v.co.x, v.co.y)
        ob.data.update()
    K.smooth_by_angle(ob, 35.0)
    return ob


# ---------------------------------------------------------------------------------------------
# The cab lamp: origin at the lamp's middle (cab_lights.json's point, 22 mm under the roof's face), x across
# the cab (16 cm), y along it (10 cm), z up. The housing's flange is on the roof at z +0.022; the lens hangs to
# z -0.021 and the game's light is 4 cm under the origin.

LAMP_ROOF = 0.022


def build_cab_lamp(M):
    parts = []
    W, D = 0.150, 0.090           # the body (the flange is wider, to take its screws)
    FW, FD = 0.174, 0.100
    flange = K.extrude_outline("flange", K.rounded_rect(FW, FD, 0.010), 0.0025, M["blackpaint"], at=(0, 0, LAMP_ROOF - 0.00125), bev=0.0007)
    parts.append(flange)
    # The pressed body: a little narrower at its bottom (the press's draft), its corners well rounded.
    def draft(co):
        f = (LAMP_ROOF - co.z) / 0.031
        return Vector((co.x * (1.0 - 0.06 * f), co.y * (1.0 - 0.08 * f), co.z))
    body = K.extrude_outline("body", K.rounded_rect(W, D, 0.009), 0.031, M["blackpaint"], at=(0, 0, LAMP_ROOF - 0.0024 - 0.0155), bev=0.0025, segs=3)
    K.deform(body, draft)
    parts.append(body)
    # A pressed stiffening bead round its sides.
    bead = K.extrude_outline("bead", K.rounded_rect(W + 0.0026, D + 0.0026, 0.0102), 0.0028, M["blackpaint"], at=(0, 0, 0.004), bev=0.0009)
    K.deform(bead, draft)
    parts.append(bead)
    # Two flange screws at its ends, up into the roof.
    for sx in (1, -1):
        parts.append(pan_screw("fscrew", 0.0035, 0.0022, M["zinc"], axis="-Z", at=(sx * 0.0815, 0, LAMP_ROOF - 0.0025)))
    # The steel bezel round the lens, held by two screws.
    bz_out, bz_in = K.rounded_rect(0.136, 0.078, 0.007), K.rounded_rect(0.118, 0.060, 0.004)
    bezel = K.extrude_outline("bezel", bz_out, 0.004, M["brightsteel"], at=(0, 0, -0.0110))
    hole = K.extrude_outline("bezelhole", bz_in, 0.01, at=(0, 0, -0.011))
    K.boolean(bezel, hole)
    K.bevel(bezel, 0.0008, 2, angle=30)
    K.bake_mods(bezel)
    K.smooth_by_angle(bezel, 35)
    parts.append(bezel)
    for sx in (1, -1):
        parts.append(pan_screw("bscrew", 0.0028, 0.0018, M["zinc"], axis="-Z", at=(sx * 0.0635, 0, -0.0130)))
    # The lead out of a rubber grommet in its end and up through the roof.
    gx = -(W / 2) * (1.0 - 0.06 * (LAMP_ROOF - 0.010) / 0.031)
    parts.append(K.lathe("grommet", [(0, 0), (0.0045, 0), (0.0048, 0.0012), (0.0032, 0.0032), (0.0024, 0.0042), (0, 0.0042)], 24, M["rubber"]))
    _axis(parts[-1], "-X")
    K.place(parts[-1], loc=(gx + 0.0004, 0.022, 0.010))
    parts.append(K.pipe("lead", [(gx - 0.003, 0.022, 0.010), (gx - 0.008, 0.022, 0.012), (gx - 0.011, 0.022, 0.017), (gx - 0.012, 0.022, LAMP_ROOF + 0.004)],
                        0.0022, M["rubber"], segs_per=8))
    # A blackout shutter's slide on its other end: a pressed tab in its guide (a military dome lamp's).
    sx = (W / 2) * (1.0 - 0.06 * (LAMP_ROOF + 0.0045) / 0.031)
    parts.append(K.box("slideguide", (0.004, 0.030, 0.004), at=(sx + 0.0012, 0, -0.0045), mat=M["blackpaint"], bev=0.0008))
    parts.append(K.box("slidetab", (0.0045, 0.010, 0.0075), at=(sx + 0.0040, 0.008, -0.0045), mat=M["brightsteel"], bev=0.001))
    return parts, {"name": "Cab dome lamp", "sockets": {"Light": (0.0, 0.0, -0.040)}, "floor": False, "view": (0.6, -0.9, -0.55)}


def build_cab_lamp_lens(M):
    """The yellowed ribbed glass in the bezel: its top inside the body, its face domed 5 mm with prism ribs."""
    w, d = 0.1205, 0.0625
    def bottom(x, y):
        u, v = x / (w / 2), y / (d / 2)
        dome = 0.005 * max(0.0, 1.0 - u * u) * max(0.0, 1.0 - v * v) ** 0.5
        rib = 0.0007 * abs(math.sin(x / 0.0045 * math.pi))
        return -(dome + rib * max(0.0, 1.0 - u * u))
    ob = grid_slab("lens", w, d, 54, 16, 0.003, M["steel"], bottom)
    K.place(ob, loc=(0, 0, -0.0085))
    return [ob], {"name": "Cab dome lamp lens", "plain": True, "floor": False, "view": (0.6, -0.9, -0.55)}


# ---------------------------------------------------------------------------------------------
# Hand levers on the engine: origin on the pivot, the arm along +z (its length the sim's: Sim/Fix/HandLevers),
# turning about y. The knob's middle is at the arm's length.

def _pressed_arm(M, length, w0, w1, mat, name="arm"):
    """A pressed steel lever arm 3 mm thick (y) from the pivot up z, w0 wide at the boss and w1 at the knob,
    with a pressed rib down its middle."""
    t = 0.003
    z1 = length - 0.012
    pts = [(-w0 / 2, 0.0), (-w1 / 2, z1), (w1 / 2, z1), (w0 / 2, 0.0)]
    pts = [(x, z) for (x, z) in pts]
    arm = K.extrude_outline(name, [(p[0], p[1]) for p in pts], t, mat, plane="XZ", bev=0.0008)
    ribs = K.extrude_outline(name + "rib", K.rounded_rect(0.0045, z1 - 0.028, 0.002, cy=(z1 + 0.012) / 2), 0.0018, mat, plane="XZ",
                             at=(0, -t / 2 - 0.0005, 0), bev=0.0006)
    return [arm, ribs]


def _engine_lever(M, length, knob_mat, trunnion):
    parts = []
    # The boss on the pump's splined spindle, its clamp bolt, the spindle's end and nut.
    parts.append(K.cyl("boss", 0.0105, 0.012, 32, M["blackoxide"], axis="Y", at=(0, 0.004, 0), chamfer=0.0012))
    parts.append(K.lathe("spline", [(0, 0), (0.0042, 0), (0.0042, 0.009), (0, 0.009)], 18, M["brightsteel"],
                         rfunc=lambda t, h, r: r * (1.0 - 0.07 * (math.cos(t * 9) > 0))))
    _axis(parts[-1], "Y")
    K.place(parts[-1], loc=(0, 0.0098, 0))
    parts.append(hexnut("nut", 0.013, 0.0065, M["zinc"], axis="Y", at=(0, 0.01465, 0)))
    parts.append(K.tube_ring("washer", 0.0105, 0.0045, 0.0014, 32, M["zinc"], axis="Y", at=(0, 0.01075, 0)))
    parts.append(K.cyl("pumpstub", 0.0065, 0.016, 24, M["castiron"], axis="Y", at=(0, -0.0105, 0), chamfer=0.001))
    # The clamp bolt across the boss's split.
    parts.append(K.box("split", (0.004, 0.0116, 0.010), at=(0, 0.004, -0.013), mat=M["blackoxide"], bev=0.0008))
    parts.append(K.cyl("clampbolt", 0.0025, 0.0236, 16, M["blackoxide"], axis="X", at=(0, 0.004, -0.0145)))
    parts.append(hexnut("clampnut", 0.008, 0.004, M["blackoxide"], axis="X", at=(0.013, 0.004, -0.0145)))
    parts.append(hexnut("clamphead", 0.008, 0.0035, M["blackoxide"], axis="X", at=(-0.0128, 0.004, -0.0145)))
    parts += _pressed_arm(M, length, 0.020, 0.012, M["brightsteel"])
    if trunnion:
        # The stop cable's trunnion: a swivel on the arm with its pinch screw (the cable goes to the cab's stop knob).
        z = length * 0.45
        parts.append(K.cyl("trunnion", 0.0042, 0.009, 20, M["brass"], axis="Y", at=(0, 0.0059, z), chamfer=0.0006))
        parts.append(pan_screw("pinch", 0.0022, 0.002, M["zinc"], axis="Z", at=(0, 0.006, z + 0.0035)))
        parts.append(K.cyl("pivotpin", 0.0018, 0.004, 12, M["brightsteel"], axis="Y", at=(0, -0.0025, z)))
    # The ferrule on its end and the knob screwed onto it.
    parts.append(K.cyl("ferrule", 0.0055, 0.010, 20, M["brightsteel"], at=(0, 0, length - 0.0168), chamfer=0.0008))
    parts.append(ball_knob("knob", 0.0175, knob_mat, at=(0, 0, length - 0.0175 - 0.0005)))
    return parts


def build_primer_lever(M):
    return _engine_lever(M, 0.15, M["bakelite"], False), {"name": "Lift pump priming lever", "sockets": {"Knob": (0.0, 0.0, 0.15)},
                                                           "view": (0.9, -0.6, 0.3)}


def build_stop_lever(M):
    return _engine_lever(M, 0.13, M["redknob"], True), {"name": "Injection pump stop lever", "sockets": {"Knob": (0.0, 0.0, 0.13)},
                                                         "view": (0.9, -0.6, 0.3)}


# ---------------------------------------------------------------------------------------------
# The winch's control box: origin on the middle of its front face (works.json winchBox's point), x out of
# that face, y across (17 cm), z up (10 cm); the box 3.5 cm deep behind it. Its lever pivots on the middle
# of its top (x -0.0175, z 0.05: the "Pivot" socket).

WB_W, WB_H, WB_D = 0.170, 0.100, 0.035


def _plate_label(name, w, h, lines, bg=(0.70, 0.71, 0.70), ink=(0.03, 0.03, 0.03), px=768):
    items = [("rect", (0.002, 0.002, w - 0.002, h - 0.002), bg)]
    for (txt, y, size) in lines:
        items.append(("text", txt, (w / 2, y), size, ink, True))
    return K.label_image(name, px, max(64, int(px * h / w)), w, h, (0.2, 0.2, 0.2), items, os.path.join(LABELS, name + ".png"))


def build_winch_box(M):
    parts = []
    W, H, D = WB_W, WB_H, WB_D
    box = K.extrude_outline("case", K.rounded_rect(W, H, 0.008), D - 0.004, M["boxpaint"], plane="YZ", at=(-D / 2 - 0.002, 0, 0), bev=0.0025, segs=3)
    parts.append(box)
    # The cover, screwed on with four screws, a gasket line round it.
    cover = K.extrude_outline("cover", K.rounded_rect(W - 0.004, H - 0.004, 0.007), 0.0035, M["boxpaint"], plane="YZ", at=(-0.00175, 0, 0), bev=0.0012)
    parts.append(cover)
    parts.append(K.extrude_outline("gasket", K.rounded_rect(W - 0.002, H - 0.002, 0.0075), 0.0009, M["gasket"], plane="YZ", at=(-0.0039, 0, 0)))
    for sy in (1, -1):
        for sz in (1, -1):
            parts.append(pan_screw("cscrew", 0.0032, 0.0022, M["zinc"], axis="X", at=(0, sy * (W / 2 - 0.009), sz * (H / 2 - 0.009))))
    # The data plate, riveted on.
    pw, ph = 0.090, 0.030
    plate = K.extrude_outline("plate", K.rounded_rect(pw, ph, 0.002), 0.0008, M["steel"], plane="YZ", at=(0.0005, 0, -0.012))
    img = _plate_label("winch_plate", pw, ph, [("WINCH", ph * 0.63, 0.0105), ("HOLD LEVER TO WORK", ph * 0.24, 0.0050)])
    lm = K.m_image("winchplate", img, "Label", rough=0.45, metal=0.7)
    K.set_mat(plate, lm)
    K.uv_planar(plate, "Label", (0.0009, -pw / 2, -0.012 - ph / 2), (0, 1, 0), (0, 0, 1), pw, ph, lambda c: c.x > 0.0007)
    parts.append(plate)
    for sy in (1, -1):
        parts.append(K.lathe("rivet", [(0, 0), (0.0018, 0), (0.0016, 0.0006), (0.0008, 0.0011), (0, 0.0012)], 16, M["steel"]))
        _axis(parts[-1], "X")
        K.place(parts[-1], loc=(0.0008, sy * (pw / 2 - 0.004), -0.012))
    # The cable gland under it and the cable stub going back to her.
    parts.append(hexnut("gland", 0.016, 0.007, M["brass"], at=(-D / 2, 0.05, -H / 2 - 0.0034)))
    parts.append(K.lathe("glandcap", [(0, 0), (0.0072, 0), (0.0068, -0.008), (0.0045, -0.012), (0, -0.012)], 24, M["brass"]))
    K.place(parts[-1], loc=(-D / 2, 0.05, -H / 2 - 0.007))
    parts.append(K.pipe("cable", [(-D / 2, 0.05, -H / 2 - 0.016), (-D / 2, 0.05, -H / 2 - 0.035), (-D + 0.002, 0.05, -H / 2 - 0.055)], 0.0042, M["rubber"], segs_per=6))
    # The boot the lever comes up through (its lever is its own piece and turns), on a clamping ring.
    px, pz = -D / 2, H / 2
    parts.append(K.tube_ring("bootring", 0.0150, 0.0105, 0.0025, 40, M["zinc"], at=(px, 0, pz + 0.00115)))
    boot = K.lathe("boot", [(0.0, 0.0002), (0.0130, 0.0002), (0.0128, 0.0040), (0.0112, 0.0050), (0.0116, 0.0072), (0.0098, 0.0082),
                            (0.0098, 0.0098), (0.0080, 0.0106), (0.0072, 0.0120), (0.0062, 0.0122), (0.0062, 0.0040), (0.0, 0.0040)],
                   40, M["rubber"], smooth=60)
    K.place(boot, loc=(px, 0, pz))
    parts.append(boot)
    return parts, {"name": "Winch control box", "sockets": {"Pivot": (px, 0.0, pz)}, "view": (0.9, -0.6, 0.45)}


def build_winch_box_lever(M):
    """The box's lever: origin on its pivot (the box's Pivot socket), a 10 mm rod up z to the green knob at 14 cm."""
    L = 0.14
    parts = [K.cyl("rod", 0.0050, L - 0.012, 24, M["brightsteel"], at=(0, 0, (L - 0.012) / 2 - 0.003), chamfer=0.0008)]
    parts.append(K.cyl("pivotball", 0.0068, 0.008, 24, M["brightsteel"], at=(0, 0, -0.002), chamfer=0.002))
    parts.append(K.cyl("collar", 0.0062, 0.004, 24, M["zinc"], at=(0, 0, L - 0.0187), chamfer=0.0007))
    parts.append(ball_knob("knob", 0.0160, M["greenknob"], at=(0, 0, L - 0.016 - 0.0005)))
    return parts, {"name": "Winch control lever", "sockets": {"Knob": (0.0, 0.0, L)}, "view": (0.9, -0.6, 0.3)}


# ---------------------------------------------------------------------------------------------
# The loading ramps (Haul/DITruckRamps): every piece's origin on a ramp's top line, x along it from the hinge
# toward the foot, y across, z up out of its top. A rail is 5 cm wide and 9 deep (the game's RailW, RailT).

RAIL_W, RAIL_T = 0.05, 0.09
RAIL_LEN = 2.40          # the rail as modelled (the game stretches it along x to the ramp)
TOE_LEN = 0.25           # the toe beyond it, to the ramp's foot
SLAT_L, SLAT_T, SLAT_W = 0.07, 0.035, 0.60   # a slat as modelled (the game stretches it across to its rails)
TOEPLATE_W = 0.50
BED_W, BED_T, BED_LEN = 2.20, 0.06, 0.50


def build_ramp_rail(M):
    rail = K.extrude_outline("rail", K.rounded_rect(RAIL_W, RAIL_T, 0.0055, n=4), RAIL_LEN, M["rampaint"], plane="YZ",
                             at=(RAIL_LEN / 2, 0, -RAIL_T / 2), bev=0.0012)
    # A weld seam along its underside (the section's welded seam), flush ground.
    seam = K.box("seam", (RAIL_LEN - 0.002, 0.006, 0.0016), at=(RAIL_LEN / 2, 0, -RAIL_T - 0.0006), mat=M["rampaint"], bev=0.0006)
    return [rail, seam], {"name": "Ramp rail", "stretch": {"x": RAIL_LEN}, "zoom": 0.12, "view": (0.25, -0.9, 0.5)}


def build_ramp_hinge(M):
    """The clevis at a rail's hinge end: two cheek plates welded to the rail's sides, the hinge pin through
    them on the ramp's turning axis (y through the origin), its head and an R-clip."""
    parts = []
    t = 0.008
    for sy in (1, -1):
        prof = [(-0.026, -0.010), (0.004, -RAIL_T + 0.004), (0.070, -RAIL_T + 0.004), (0.070, -0.004), (0.020, 0.012)]
        prof += [(0.022 * math.cos(math.radians(a)), 0.022 * math.sin(math.radians(a))) for a in range(60, 200, 20)]
        ob = K.extrude_outline("cheek", prof, t, M["rampaint"], plane="XZ", at=(0, sy * (RAIL_W / 2 + t / 2 + 0.0002), 0), bev=0.0015)
        parts.append(ob)
        # The fillet weld along the cheek's edge on the rail.
        parts.append(bar_between("weld", (0.004, sy * (RAIL_W / 2 + 0.0004), -RAIL_T + 0.006), (0.066, sy * (RAIL_W / 2 + 0.0004), -RAIL_T + 0.006),
                                 0.0026, M["rawsteel"], segs=8))
    w = RAIL_W + 2 * t
    parts.append(K.cyl("pin", 0.0095, w + 0.026, 32, M["brightsteel"], axis="Y", at=(0, 0, 0), chamfer=0.0012))
    parts.append(K.cyl("pinhead", 0.016, 0.006, 32, M["brightsteel"], axis="Y", at=(0, w / 2 + 0.004, 0), chamfer=0.0015))
    # The R-clip through the pin's far end.
    yc = -w / 2 - 0.009
    parts.append(K.pipe("rclip", [(0, yc, 0.013), (0, yc, 0.0), (0, yc, -0.013), (0.012, yc, -0.018), (0.024, yc, -0.008), (0.021, yc, 0.006)],
                        0.0016, M["zinc"], segs_per=6))
    return parts, {"name": "Ramp hinge", "view": (0.6, -0.9, 0.45)}


def build_ramp_toe(M):
    """A rail's toe: its top flush with the rail's, its underside rising from 9 cm to 1.2 cm at the tip, an
    end plate across it, the tip's edge rounded where it meets the ground."""
    L = TOE_LEN
    prof = [(0.0, 0.0), (0.0, -RAIL_T), (0.05, -RAIL_T), (L - 0.004, -0.012), (L, -0.007), (L, -0.003), (L - 0.004, 0.0)]
    toe = K.extrude_outline("toe", list(reversed(prof)), RAIL_W, M["rampaint"], plane="XZ", bev=0.0012)
    parts = [toe]
    # The butt weld where it meets the rail.
    parts.append(K.box("buttweld", (0.004, RAIL_W + 0.0012, RAIL_T - 0.004), at=(0.0, 0, -RAIL_T / 2), mat=M["rawsteel"], bev=0.0012))
    return parts, {"name": "Ramp toe", "view": (0.5, -0.9, 0.35)}


def build_ramp_toe_plate(M):
    """The toe plate between a ramp's rails over its last 25 cm: 6 mm tread plate on a tapered stiffener under
    its middle, its leading edge bevelled to the ground."""
    L, W = TOE_LEN, TOEPLATE_W
    plate = K.extrude_outline("toeplate", [(0, 0), (L - 0.003, 0), (L, -0.004), (L, -0.006), (0, -0.006)], W, M["tread"], plane="XZ", bev=0.001)
    rib = K.extrude_outline("toerib", [(0.0, -0.0062), (L - 0.02, -0.0062), (0.02, -0.06), (0.0, -0.06)], 0.008, M["rampaint"], plane="XZ", bev=0.001)
    return [plate, rib], {"name": "Ramp toe plate", "stretch": {"y": W}, "zoom": 0.8, "view": (0.5, -0.9, 0.6)}


def build_ramp_slat(M):
    """A pressed steel slat: a channel 7 cm wide and 3.5 deep open underneath, two rows of notched grip bars
    along its top, its ends welded to the rails."""
    parts = []
    W, L, T, t = SLAT_W, SLAT_L, SLAT_T, 0.004
    prof = [(0.0, 0.0), (L, 0.0), (L, -T), (L - t, -T), (L - t, -t), (t, -t), (t, -T), (0.0, -T)]
    ch = K.extrude_outline("channel", list(reversed(prof)), W - 0.002, M["rawsteel"], plane="XZ", bev=0.0012)
    parts.append(ch)
    # Grip bars: two rows of 15 mm teeth on a 25 mm pitch along y, standing 4 mm proud.
    n = int((W - 0.03) / 0.025)
    for row in (0.022, 0.048):
        for k in range(n):
            y = -W / 2 + 0.0275 + k * 0.025
            parts.append(K.box("tooth", (0.007, 0.015, 0.004), at=(row, y, 0.0019), mat=M["rawsteel"], bev=0.0012))
    # Drain slots between the rows.
    for k in range(5):
        y = -W / 2 + W * (k + 0.5) / 5
        cut = K.extrude_outline("drain", K.rounded_rect(0.008, 0.040, 0.004), 0.02, at=(0.035, y, 0))
        K.boolean(ch, cut)
    K.smooth_by_angle(ch, 35)
    return parts, {"name": "Ramp slat", "stretch": {"y": W}, "zoom": 0.45, "view": (0.6, -0.8, 0.7)}


def build_tilt_bed(M):
    """Half a metre of the tilt bed: 6 mm tread plate across 2.2 m on 60 mm channel side rails, a cross
    member under it, a stake pocket on each side rail."""
    parts = []
    L, W, T = BED_LEN, BED_W, BED_T
    plate = K.box("plate", (L, W - 0.004, 0.006), at=(L / 2, 0, -0.003), mat=M["tread"], bev=0.0008)
    parts.append(plate)
    # (A channel: its web the bed's outer edge, its flanges in under the plate.)
    ch = [(0.0, -0.0062), (0.0, -T), (-0.05, -T), (-0.05, -T + 0.006), (-0.006, -T + 0.006), (-0.006, -0.012), (-0.05, -0.012), (-0.05, -0.0062)]
    for sy in (1, -1):
        rail = K.extrude_outline("siderail", [(sy * (W / 2 + y), z) for (y, z) in ch], L, M["rampaint"], plane="YZ", at=(L / 2, 0, 0), bev=0.001)
        parts.append(rail)
        # The stake pocket: a box section welded to the rail's outside.
        y = sy * (W / 2 + 0.0172)
        pocket = K.box("pocket", (0.06, 0.034, 0.06), at=(L / 2, y, -0.030), mat=M["rampaint"], bev=0.002)
        hole = K.box("pockethole", (0.046, 0.022, 0.08), at=(L / 2, y, -0.02))
        K.boolean(pocket, hole)
        parts.append(pocket)
    # The cross member under the plate (a channel), its ends on the side rails.
    cm = K.extrude_outline("cross", [(0.0, -0.0063), (0.0, -0.056), (0.006, -0.056), (0.006, -0.012), (0.044, -0.012), (0.044, -0.056), (0.05, -0.056),
                                     (0.05, -0.0063)], W - 0.1, M["rampaint"], plane="XZ", at=(L / 2 - 0.025, 0, 0))
    parts.append(cm)
    return parts, {"name": "Tilt bed section", "stretch": {"x": L}, "zoom": 0.6, "view": (0.6, -0.8, 0.6)}


def build_ramp_control(M):
    """The ramps' control station on her side: origin on its back's middle where it is bolted to her (the haul
    data's control point), x out of its face, y along her, z up. The box 10 cm deep, 26 along, 36 tall; its UP
    button 8 cm over the middle, DOWN 8 under, their heads' faces 13.5 cm out (DITruckRamps's ButtonAt)."""
    parts = []
    D, Wd, Ht = 0.10, 0.26, 0.36
    case = K.box("case", (D - 0.006, Wd, Ht), at=((D - 0.006) / 2, 0, 0), mat=M["hivis"], bev=0.006, segs=3)
    parts.append(case)
    door = K.box("door", (0.006, Wd - 0.012, Ht - 0.012), at=(D - 0.0029, 0, 0), mat=M["hivis"], bev=0.002)
    parts.append(door)
    # Its hinges down one side, the quarter-turn lock on the other.
    for sz in (1, -1):
        parts.append(K.cyl("hinge", 0.005, 0.05, 20, M["zinc"], at=(D - 0.001, -Wd / 2 + 0.003, sz * 0.12), chamfer=0.001))
    parts.append(K.cyl("lock", 0.0095, 0.006, 24, M["zinc"], axis="X", at=(D + 0.003, Wd / 2 - 0.024, 0.0), chamfer=0.0012))
    parts.append(K.box("lockslot", (0.003, 0.012, 0.0025), at=(D + 0.0065, Wd / 2 - 0.024, 0.0), mat=M["blackoxide"], bev=0.0006))
    # The rain hood over its top.
    z0 = Ht / 2 + 0.0302
    hood = K.extrude_outline("hood", [(0.0, 0.0), (D + 0.035, -0.035), (D + 0.035, -0.041), (0.0, -0.006)], Wd + 0.02, M["hivis"], plane="XZ",
                             at=(0, 0, z0), bev=0.0012)
    parts.append(hood)
    # Its cheeks down to the box's top each side, closing it.
    for sy in (1, -1):
        parts.append(K.extrude_outline("hoodcheek", [(0.0, z0 - 0.0058), (D - 0.004, z0 - 0.0058 - 0.035 * (D - 0.004) / (D + 0.035)), (D - 0.004, Ht / 2 - 0.004),
                                                     (0.0, Ht / 2 - 0.004)], 0.003, M["hivis"], plane="XZ", at=(0, sy * (Wd / 2 - 0.002), 0), bev=0.0008))
    # The mounting flanges behind it.
    for sy in (1, -1):
        parts.append(K.box("ear", (0.006, 0.03, 0.08), at=(0.0032, sy * (Wd / 2 + 0.012), 0.10), mat=M["hivis"], bev=0.0015))
        parts.append(hexnut("earbolt", 0.013, 0.006, M["zinc"], axis="X", at=(0.009, sy * (Wd / 2 + 0.014), 0.10)))
    # The two buttons: a guard collar on the door, a mushroom head on a stem out to 13.5 cm.
    for (z, mat) in ((0.08, M["greenbutton"]), (-0.08, M["redbutton"])):
        parts.append(K.lathe("guard", [(0.022, 0.0), (0.040, 0.0), (0.040, 0.004), (0.036, 0.006), (0.032, 0.020), (0.028, 0.022), (0.024, 0.022), (0.022, 0.006),
                                       (0.022, 0.0)], 48, M["blackplastic"], cap=False))
        _axis(parts[-1], "X")
        K.place(parts[-1], loc=(D, 0, z))
        parts.append(K.cyl("stem", 0.016, 0.020, 32, M["chrome"], axis="X", at=(D + 0.012, 0, z)))
        parts.append(K.lathe("head", [(0, 0), (0.027, 0), (0.0285, 0.003), (0.0285, 0.007), (0.024, 0.0125), (0.012, 0.0145), (0, 0.0148)], 48, mat))
        _axis(parts[-1], "X")
        K.place(parts[-1], loc=(D + 0.0205, 0, z))
    # The legend plate between the buttons, and the title over them.
    pw, ph = 0.16, 0.075
    plate = K.box("legend", (0.0012, pw, ph), at=(D + 0.0006, 0, 0.0), mat=M["steel"])
    img = _plate_label("ramp_legend", pw, ph, [("UP", ph * 0.74, 0.020), ("RAMPS", ph * 0.47, 0.012), ("DOWN", ph * 0.18, 0.020)],
                       bg=(0.06, 0.06, 0.06), ink=(0.92, 0.92, 0.88))
    K.set_mat(plate, K.m_image("ramplegend", img, "Label", rough=0.45, metal=0.3))
    K.uv_planar(plate, "Label", (D + 0.0012, -pw / 2, -ph / 2), (0, 1, 0), (0, 0, 1), pw, ph, lambda c: c.x > D + 0.001)
    parts.append(plate)
    for sy in (1, -1):
        for sz in (1, -1):
            parts.append(K.lathe("rivet", [(0, 0), (0.0022, 0), (0.0018, 0.0008), (0, 0.0013)], 16, M["zinc"]))
            _axis(parts[-1], "X")
            K.place(parts[-1], loc=(D + 0.0011, sy * (pw / 2 - 0.006), sz * (ph / 2 - 0.006)))
    # The flexible conduit out of its bottom, back toward her.
    parts.append(hexnut("cgland", 0.026, 0.010, M["brass"], at=(D / 2, 0.07, -Ht / 2 - 0.0049)))
    pts = [(D / 2, 0.07, -Ht / 2 - 0.010), (D / 2, 0.07, -Ht / 2 - 0.06), (0.02, 0.07, -Ht / 2 - 0.11), (0.006, 0.07, -Ht / 2 - 0.15)]
    parts.append(K.pipe("conduit", pts, 0.009, M["blackplastic"], segs_per=16))
    for k in range(6):
        t = k / 5.0
        parts.append(K.tube_ring("conduitrib", 0.0098, 0.0080, 0.0025, 24, M["blackplastic"], at=(D / 2, 0.07, -Ht / 2 - 0.016 - t * 0.04)))
    return parts, {"name": "Ramp control station", "sockets": {"Up": (D + 0.035, 0.0, 0.08), "Down": (D + 0.035, 0.0, -0.08)}, 
                   "view": (0.9, -0.55, 0.35)}


# ---------------------------------------------------------------------------------------------
# The trolley jack's ram (Workshop/DITeardownComponent ShowJacks): z up; the ram's origin at its foot (in the
# jack's saddle), 20 cm as modelled (the game stretches it to the lift); the saddle's origin on its top, where
# it meets her.

RAM_LEN = 0.20
SADDLE_H = 0.030


def build_jack_ram(M):
    ram = K.lathe("ram", [(0, 0), (0.0235, 0), (0.025, 0.0015), (0.025, RAM_LEN - 0.0015), (0.0235, RAM_LEN), (0, RAM_LEN)], 48, M["chrome"])
    return [ram], {"name": "Trolley jack ram", "stretch": {"z": RAM_LEN}, "view": (0.8, -0.8, 0.4)}


def build_jack_saddle(M):
    parts = []
    # A cast cup on a neck: the neck over the ram, a collar, the cup with its rim and radial serrations.
    parts.append(K.lathe("neck", [(0, -SADDLE_H), (0.0275, -SADDLE_H), (0.0285, -SADDLE_H + 0.002), (0.0285, -0.016), (0.034, -0.012),
                                  (0.038, -0.0105), (0.038, -0.003), (0.0365, 0.0), (0.030, 0.0), (0.030, -0.004), (0, -0.004)], 48, M["castiron"]))
    for k in range(12):
        a = 30 * k + 15
        r = 0.014
        parts.append(K.box("serration", (0.024, 0.0032, 0.003), at=(r * math.cos(math.radians(a)), r * math.sin(math.radians(a)), -0.0027),
                           mat=M["castiron"], bev=0.0007, rot=(0, 0, a)))
    return parts, {"name": "Trolley jack saddle", "view": (0.7, -0.8, 0.7)}


# ---------------------------------------------------------------------------------------------
# The axle stand's pin (Gear/DIGearSubsystem ShowPin): origin in its cradle's seat, z up; the ratchet bar runs
# 40 cm down into the stand's tube (the game winds it up out of it).

def build_stand_pin(M):
    parts = []
    s = 0.032
    top = -0.0048
    bar = K.box("bar", (s, s, 0.38), at=(0, 0, top - 0.19), mat=M["zinc"], bev=0.0015)
    # The ratchet teeth on its face (-x), 2.5 cm apart (the game's notches).
    for k in range(15):
        z = -0.035 - k * 0.025
        cut = K.extrude_outline("tooth", [(-s / 2 - 0.01, z), (-s / 2 + 0.007, z), (-s / 2 - 0.01, z - 0.018)], s + 0.01, plane="XZ")
        K.boolean(bar, cut)
    K.smooth_by_angle(bar, 30)
    parts.append(bar)
    # The cradle: one plate pressed to a V with a flat seat and two ears, across the bar's top (along y).
    v = [(-0.047, 0.018), (-0.012, 0.0), (0.012, 0.0), (0.047, 0.018), (0.050, 0.0155), (0.0135, -0.005), (-0.0135, -0.005), (-0.050, 0.0155)]
    parts.append(K.extrude_outline("cradle", v, 0.06, M["zinc"], plane="YZ", bev=0.0012))
    # Its gussets under the ears, and the welds round the bar's top.
    for sy in (1, -1):
        parts.append(K.extrude_outline("gusset", [(sy * 0.0155, -0.035), (sy * 0.0155, -0.0046), (sy * 0.040, 0.0101)], 0.006, M["zinc"], plane="YZ", bev=0.0008))
    for sx in (1, -1):
        parts.append(bar_between("weld", (sx * (s / 2 + 0.0008), -s / 2, -0.0062), (sx * (s / 2 + 0.0008), s / 2, -0.0062), 0.0026, M["rawsteel"], segs=8))
    return parts, {"name": "Axle stand pin", "view": (0.8, -0.8, 0.35)}


# ---------------------------------------------------------------------------------------------
# The MIG torch (Weld/DIWelder): origin on the nozzle's mouth, the nozzle along +z (where it welds); its swan
# neck bends 45 degrees toward +x, so the handle is under the nozzle (+x down) as a hand holds it. "Lead" is
# where the torch's lead leaves the spring guard at its back.

def build_mig_torch(M):
    parts = []
    # The nozzle: copper, a little conical, the contact tip just inside its mouth.
    parts.append(K.lathe("nozzle", [(0.0068, 0.0), (0.0080, 0.0), (0.0092, -0.012), (0.0100, -0.045), (0.0100, -0.050), (0.0082, -0.050),
                                    (0.0082, -0.044), (0.0062, -0.010), (0.0062, -0.0015), (0.0068, 0.0)], 40, M["spatter"], cap=False))
    K.bake_mods(parts[-1])
    parts.append(K.lathe("tip", [(0, -0.003), (0.0016, -0.003), (0.0026, -0.006), (0.0030, -0.0205), (0, -0.0205)], 24, M["copper"]))
    parts.append(K.cyl("diffuser", 0.0058, 0.012, 24, M["brass"], at=(0, 0, -0.026)))
    # The swan neck: an insulated tube from the nozzle's base round 45 degrees.
    R = 0.045
    pts = []
    for k in range(9):
        a = math.radians(45.0 * k / 8)
        pts.append((R - R * math.cos(a), 0.0, -0.050 - R * math.sin(a)))
    neck = K.pipe("neck", [(0, 0, -0.046)] + pts, 0.0072, M["blackplastic"], segs_per=6)
    parts.append(neck)
    parts.append(K.lathe("neckcollar", [(0, 0), (0.0098, 0), (0.0098, 0.007), (0.0085, 0.009), (0, 0.009)], 32, M["brass"]))
    K.place(parts[-1], loc=(0, 0, -0.058))
    # The handle along the neck's end direction, its axis h.
    h = Vector((math.sin(math.radians(45)), 0, -math.cos(math.radians(45))))
    p0 = Vector(pts[-1]) + h * 0.004
    hl = 0.115
    def handle_r(t, z, r):
        rib = 0.0008 if (int(z / 0.004) % 2 == 0 and 0.034 < z < 0.096) else 0.0
        return r + rib
    side_prof = dense([(0.0105, 0.0), (0.0140, 0.010), (0.0160, 0.030), (0.0165, 0.060), (0.0158, 0.090), (0.0140, 0.108), (0.0120, hl)], 0.002)
    handle = K.lathe("handle", [(0.0, 0.0)] + side_prof + [(0, hl)], 32, M["blackplastic"], rfunc=handle_r)
    q = Vector((0, 0, 1)).rotation_difference(h)
    K.transform_obj(handle, q.to_matrix().to_4x4())
    K.place(handle, loc=p0)
    parts.append(handle)
    # The trigger under it (+x side), in its guard.
    side = Vector((math.cos(math.radians(45)), 0, math.sin(math.radians(45))))
    tc = p0 + h * 0.030 + side * 0.0165
    trig = K.box("trigger", (0.006, 0.010, 0.030), mat=M["redbutton"], bev=0.002)
    K.transform_obj(trig, q.to_matrix().to_4x4())
    K.place(trig, loc=tc + side * 0.0015)
    parts.append(trig)
    # The spring guard and the lead's boot out of its back.
    sb = p0 + h * (hl + 0.001)
    sg = K.helix("spring", 0.0108, 0.0013, 0.050, 11, M["steel"])
    K.place(sg, loc=(0, 0, 0.025))
    K.transform_obj(sg, q.to_matrix().to_4x4())
    K.place(sg, loc=sb)
    parts.append(sg)
    boot = K.lathe("leadboot", [(0, 0), (0.0100, 0), (0.0095, 0.020), (0.0085, 0.050), (0.0072, 0.053), (0, 0.053)], 24, M["rubber"])
    K.transform_obj(boot, q.to_matrix().to_4x4())
    K.place(boot, loc=sb)
    parts.append(boot)
    lead = sb + h * 0.053
    return parts, {"name": "MIG welding torch", "sockets": {"Lead": tuple(round(v, 4) for v in lead)}, "view": (0.0, -1.0, 0.25)}


# ---------------------------------------------------------------------------------------------
# The air line's end (Bench/DIAirCompressor): a male coupling plug on a crimped hose tail. Origin on its
# shoulder (the face that meets a coupler's), its probe down -z into the coupler, the hose up +z; "Hose" is
# where the air line goes on.

def build_airline_plug(M):
    parts = []
    # The probe: 9.8 mm, its locking groove and chamfered nose.
    parts.append(K.lathe("probe", [(0, -0.022), (0.0036, -0.022), (0.0049, -0.0205), (0.0049, -0.0135), (0.0040, -0.0125), (0.0040, -0.0095),
                                   (0.0049, -0.0085), (0.0049, -0.0010), (0.0062, 0.0004), (0, 0.0004)], 32, M["brass"]))
    parts.append(K.cyl("bore", 0.0022, 0.0012, 16, M["blackoxide"], at=(0, 0, -0.0222)))
    parts.append(hexnut("hex", 0.019, 0.010, M["brass"], at=(0, 0, 0.005)))
    parts.append(K.lathe("thread", [(0, 0.0098)] + dense([(0.0070, 0.0098), (0.0070, 0.0142)], 0.00045) + [(0, 0.0142)], 24, M["brass"],
                         rfunc=lambda t, z, r: r - 0.0004 * (int(round(z / 0.00045)) % 2)))
    # The crimped ferrule over the hose, its crimp flats.
    def crimp(t, z, r):
        return r * (1.0 - 0.035 * (0.5 + 0.5 * math.cos(6 * t))) if 0.020 < z < 0.036 else r
    parts.append(K.lathe("ferrule", [(0, 0.014), (0.0088, 0.014)] + dense([(0.0092, 0.0155), (0.0092, 0.0425)], 0.0015) +
                         [(0.0086, 0.044), (0.0074, 0.044), (0.0074, 0.040), (0, 0.040)], 36, M["zinc"], rfunc=crimp))
    parts.append(K.lathe("hose", [(0, 0.041), (0.0065, 0.041), (0.0065, 0.062), (0, 0.062)], 24, M["hose"]))
    return parts, {"name": "Air line coupling plug", "sockets": {"Hose": (0.0, 0.0, 0.062)}, "view": (0.8, -0.8, 0.3)}


# ---------------------------------------------------------------------------------------------
# The station clock's hands (Upgrades/DIUpgradeSubsystem): origin on the arbor, the hand along +z (toward 12),
# its face along +x (out of the dial); each 2 cm of tail behind the arbor (the game's own lengths).

def _hand(M, name, tip, width, tip_w, hub_r, t, collar):
    parts = []
    outline = [(-width / 2 * 0.9, -0.020), (width / 2 * 0.9, -0.020), (width / 2, -0.004), (tip_w / 2, tip), (-tip_w / 2, tip), (-width / 2, -0.004)]
    blade = K.extrude_outline(name, [(y, z) for (y, z) in outline], t, M["enamel"], plane="YZ", bev=0.0003)
    parts.append(blade)
    parts.append(K.cyl("hub", hub_r, t + 0.0006, 40, M["enamel"], axis="X", at=(0.0, 0, 0), chamfer=0.0003))
    if collar:
        parts.append(K.cyl("collar", 0.0040, 0.0038, 32, M["enamel"], axis="X", at=(-0.0021, 0, 0)))
        parts.append(K.lathe("capnut", [(0, 0), (0.0034, 0), (0.0034, 0.0012), (0.0025, 0.0026), (0, 0.003)], 24, M["enamel"]))
        _axis(parts[-1], "X")
        K.place(parts[-1], loc=(t / 2 + 0.0002, 0, 0))
    return parts


def build_clock_hour(M):
    return _hand(M, "hour", 0.100, 0.018, 0.016, 0.011, 0.0012, False), {"name": "Clock hour hand", "view": (1.0, -0.3, 0.2)}


def build_clock_minute(M):
    return _hand(M, "minute", 0.160, 0.010, 0.0085, 0.0085, 0.0012, True), {"name": "Clock minute hand", "view": (1.0, -0.3, 0.2)}


# ---------------------------------------------------------------------------------------------
# The charger's crocodile clamps (Charger/DIBatteryCharger): origin where its jaws bite (the jaws' tip 15 mm
# further along +x), x along the clamp, its handles back toward -x, z across the jaws (the top jaw +z).
# Sockets: "Lead" where the lead goes in, "Grip" the handles' middle (a hand's), "Hang" the handles' end
# (on the charger's hook).

def _clamp(M, sleeve):
    parts = []
    for sz in (1, -1):
        # A pressed copper-plated steel arm: the jaw from the tip back to the pivot, the handle behind it. The
        # top arm is the wider (its sides over the lower one's at the pivot).
        w = 0.016 if sz > 0 else 0.0124
        top = [(0.015, 0.0012), (0.010, 0.0042), (-0.020, 0.0105), (-0.034, 0.0125), (-0.060, 0.0185), (-0.098, 0.0255)]
        bot = [(-0.098, 0.0195), (-0.060, 0.0125), (-0.034, 0.0075), (-0.020, 0.0060), (0.008, 0.0012)]
        arm = K.extrude_outline("arm", [(x, sz * z) for (x, z) in top + bot], w, M["copper"], plane="XZ", bev=0.0007)
        # The jaw's teeth.
        for k in range(6):
            x = 0.012 - k * 0.0055
            zt = 0.0012 + (0.006 - 0.0012) * (0.012 - x) / 0.032
            cut = K.extrude_outline("tooth", [(x, sz * (zt - 0.0002)), (x - 0.0028, sz * (zt + 0.0012)), (x - 0.0055, sz * (zt - 0.0002))], w + 0.004, plane="XZ")
            K.boolean(arm, cut)
        K.smooth_by_angle(arm, 30)
        parts.append(arm)
        # The PVC sleeve over the handle, with finger ribs, flattened to the handle's section.
        def sl(t, h, r):
            return r * (1.0 + 0.07 * (int(h / 0.004) % 2)) if 0.008 < h < 0.05 else r
        s = K.lathe("sleeve", [(0, 0)] + dense([(0.0105, 0), (0.0112, 0.004), (0.0112, 0.050), (0.0095, 0.058)], 0.002) + [(0, 0.058)], 24, sleeve, rfunc=sl)
        K.place(s, scale=(0.62, 1.0, 1.0))
        a = math.atan2(0.0225 - 0.0117, -0.098 + 0.042)
        d = Vector((math.cos(a), 0, math.sin(a) * sz)).normalized()
        q = Vector((0, 0, 1)).rotation_difference(d)
        K.transform_obj(s, q.to_matrix().to_4x4())
        K.place(s, loc=(-0.042, 0, sz * 0.0117))
        parts.append(s)
    # The top arm's cheeks down over the lower one at the pivot, the rivet through them all, the coil spring
    # round it between the arms and its legs out against the handles.
    for sy in (1, -1):
        parts.append(K.cyl("cheek", 0.0078, 0.0016, 32, M["copper"], axis="Y", at=(-0.030, sy * 0.0088, 0.0), chamfer=0.0005))
        parts.append(K.lathe("rivethead", [(0, 0), (0.0040, 0), (0.0034, 0.0012), (0, 0.0018)], 20, M["steel"]))
        _axis(parts[-1], "Y" if sy > 0 else "-Y")
        K.place(parts[-1], loc=(-0.030, sy * 0.0095, 0))
    parts.append(K.cyl("rivet", 0.0026, 0.0186, 20, M["steel"], axis="Y", at=(-0.030, 0, 0.0)))
    parts.append(K.helix("spring", 0.0040, 0.0008, 0.010, 5.0, M["steel"], axis="Y", at=(-0.030, 0, 0)))
    for sz in (1, -1):
        parts.append(bar_between("springleg", (-0.033, 0.0, sz * 0.0036), (-0.052, 0.0, sz * 0.0085), 0.0010, M["steel"], segs=8))
    info = {"sockets": {"Lead": (-0.099, 0.0, -0.0225), "Grip": (-0.066, 0.0, 0.0), "Hang": (-0.094, 0.0, 0.0)}, "view": (0.4, -0.9, 0.5)}
    return parts, info


def build_clamp_red(M):
    p, i = _clamp(M, M["redpvc"])
    i["name"] = "Charger clamp (red)"
    return p, i


def build_clamp_black(M):
    p, i = _clamp(M, M["blackpvc"])
    i["name"] = "Charger clamp (black)"
    return p, i


# ---------------------------------------------------------------------------------------------
# id: (builder, texture size, asset name, what draws it)

PIECES = {
    "cabLamp": (build_cab_lamp, 1024, "SM_CabLamp", "Vehicle/DITruckCab"),
    "cabLampLens": (build_cab_lamp_lens, 0, "SM_CabLampLens", "Vehicle/DITruckCab"),
    "primerLever": (build_primer_lever, 1024, "SM_PrimerLever", "Fix/DIHandLevers"),
    "stopLever": (build_stop_lever, 1024, "SM_StopLever", "Fix/DIHandLevers"),
    "winchBox": (build_winch_box, 1024, "SM_WinchBox", "Fix/DIHandLevers"),
    "winchBoxLever": (build_winch_box_lever, 512, "SM_WinchBoxLever", "Fix/DIHandLevers"),
    "rampRail": (build_ramp_rail, 1024, "SM_RampRail", "Haul/DITruckRamps"),
    "rampHinge": (build_ramp_hinge, 512, "SM_RampHinge", "Haul/DITruckRamps"),
    "rampToe": (build_ramp_toe, 512, "SM_RampToe", "Haul/DITruckRamps"),
    "rampToePlate": (build_ramp_toe_plate, 1024, "SM_RampToePlate", "Haul/DITruckRamps"),
    "rampSlat": (build_ramp_slat, 1024, "SM_RampSlat", "Haul/DITruckRamps"),
    "tiltBedSection": (build_tilt_bed, 2048, "SM_TiltBedSection", "Haul/DITruckRamps"),
    "rampControl": (build_ramp_control, 1024, "SM_RampControl", "Haul/DITruckRamps"),
    "jackRam": (build_jack_ram, 512, "SM_JackRam", "Workshop/DITeardownComponent"),
    "jackSaddle": (build_jack_saddle, 512, "SM_JackSaddle", "Workshop/DITeardownComponent"),
    "standPin": (build_stand_pin, 1024, "SM_StandPin", "Gear/DIGearSubsystem"),
    "migTorch": (build_mig_torch, 1024, "SM_MigTorch", "Weld/DIWelder"),
    "airlinePlug": (build_airline_plug, 512, "SM_AirlinePlug", "Bench/DIAirCompressor"),
    "clockHourHand": (build_clock_hour, 512, "SM_ClockHourHand", "Upgrades/DIUpgradeSubsystem"),
    "clockMinuteHand": (build_clock_minute, 512, "SM_ClockMinuteHand", "Upgrades/DIUpgradeSubsystem"),
    "clampRed": (build_clamp_red, 512, "SM_ChargerClampRed", "Charger/DIBatteryCharger"),
    "clampBlack": (build_clamp_black, 512, "SM_ChargerClampBlack", "Charger/DIBatteryCharger"),
}


def bounds(objs):
    pts = [o.matrix_world @ Vector(c) for o in objs for c in o.bound_box]
    lo = Vector([min(p[i] for p in pts) for i in range(3)])
    hi = Vector([max(p[i] for p in pts) for i in range(3)])
    return lo, hi


def preview(ob, path, info):
    sc = bpy.context.scene
    K.studio(sc, RES, SAMPLES)
    lo, hi = bounds([ob])
    c = (lo + hi) / 2
    size = max((hi - lo).length, 0.03)
    if info.get("floor", True):
        K.ground_plane(sc, lo.z - max(0.002, size * 0.02), size=40.0)
    d = Vector(info.get("view", (0.85, -0.85, 0.55))).normalized()
    # (Far enough back that its bounding sphere fills the frame's height, nearer by zoom.)
    K.camera(sc, c + d * size * 1.97 * info.get("zoom", 1.0), c, lens=50)
    e = size * size * 10
    K.light(sc, "AREA", c + Vector((0.6, -0.8, 1.0)) * size * 3, c, 22 * e, size * 2.5)
    K.light(sc, "AREA", c + Vector((-1.0, 0.2, 0.5)) * size * 3, c, 8 * e, size * 3, (0.85, 0.9, 1.0))
    K.light(sc, "AREA", c + Vector((0.2, 1.0, -0.6)) * size * 3, c, 10 * e, size * 1.5)
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)


def axis_probe():
    """The same probe the hand tools write (Data/Tools/axis_probe.glb), kept beside these for the importer."""
    K.reset()
    ob = K.box("axis_probe", (0.01, 0.02, 0.03), at=(0.005, 0.01, 0.015))
    K.set_mat(ob, bpy.data.materials.new("probe"))
    K.export_glb([ob], os.path.join(OUT, "axis_probe.glb"), materials=False)


def make(pid, quick=False, render=True, prev_dir=None):
    builder, tex, asset, user = PIECES[pid]
    K.reset()
    t0 = time.time()
    M = materials()
    parts, info = builder(M)
    fights = K.z_fighting(parts)
    for f in {(f[0], f[1]): f for f in fights}.values():
        print("%s: z-fighting between %s and %s, %.2f mm2 near %s" % (pid, f[0], f[1], f[2] * 1e6, f[3]))
    if fights:
        raise SystemExit("FAILED: %s has %d faces that would z-fight" % (pid, len(fights)))
    ob = K.join(parts, pid)
    K.cleanup(ob)
    K.triangulate(ob)
    plain = info.get("plain", False)
    if not quick and not plain:
        K.unwrap(ob)
        K.bake_tool(ob, tex, samples=16, tool_id=pid)
    tris = K.triangles(ob)
    prev_dir = prev_dir or os.path.join(OUT, "Previews")
    os.makedirs(prev_dir, exist_ok=True)
    if render:
        preview(ob, os.path.join(prev_dir, ("quick_%s.png" if quick else "%s.png") % pid), info)
    if quick:
        print("%s: %d triangles (quick, nothing written) in %.1f s" % (pid, tris, time.time() - t0))
        return None
    folder = os.path.join(OUT, pid)
    lo, hi = bounds([ob])
    rec = {"id": pid, "name": info["name"], "asset": asset, "drawnBy": user, "lod0": "%s/%s_LOD0.glb" % (pid, pid),
           "bounds_m": {"min": [round(v, 4) for v in lo], "max": [round(v, 4) for v in hi]},
           "sockets_m": {k: [round(float(x), 4) for x in v] for k, v in sorted(info.get("sockets", {}).items())},
           "zFighting": 0}
    if info.get("stretch"):
        rec["stretch_m"] = info["stretch"]
    if plain:
        K.export_glb([ob], os.path.join(folder, "%s_LOD0.glb" % pid), materials=False)
        rec["plain"] = True
        rec["triangles"] = [tris]
    else:
        l1 = K.lod(ob, 0.5, pid + "_LOD1")
        l2 = K.lod(ob, 0.2, pid + "_LOD2")
        K.export_glb([ob], os.path.join(folder, "%s_LOD0.glb" % pid), materials=True)
        K.export_glb([l1], os.path.join(folder, "%s_LOD1.glb" % pid), materials=False)
        K.export_glb([l2], os.path.join(folder, "%s_LOD2.glb" % pid), materials=False)
        rec.update({"lod1": "%s/%s_LOD1.glb" % (pid, pid), "lod2": "%s/%s_LOD2.glb" % (pid, pid), "images": pid, "texture": tex,
                    "triangles": [tris, K.triangles(l1), K.triangles(l2)]})
        bpy.data.objects.remove(l1)
        bpy.data.objects.remove(l2)
    print("%s: done in %.1f s, triangles %s" % (pid, time.time() - t0, rec["triangles"]))
    return rec


def main(argv):
    global RES, SAMPLES
    quick = "--quick" in argv
    if quick:
        RES, SAMPLES = (800, 560), 16
    render = "--no-render" not in argv
    prev_dir = None
    if "--previews" in argv:
        prev_dir = argv[argv.index("--previews") + 1]
        argv = [a for i, a in enumerate(argv) if a != "--previews" and (i == 0 or argv[i - 1] != "--previews")]
    ids = [a for a in argv if not a.startswith("--")] or list(PIECES)
    for i in ids:
        if i not in PIECES:
            raise SystemExit("unknown fitting %s (have %s)" % (i, ", ".join(PIECES)))
    os.makedirs(LABELS, exist_ok=True)
    index_path = os.path.join(OUT, "fittings.json")
    index = json.load(open(index_path)) if os.path.isfile(index_path) else {}
    index.setdefault("pieces", {})
    for i in ids:
        rec = make(i, quick, render, prev_dir)
        if rec:
            index["pieces"][i] = rec
    if not quick:
        axis_probe()
        index["about"] = ("Small fittings made by Tools/fittings/blender_fittings.py (each piece's frame in its builder's notes). Blender "
                          "frame (m), z up; glTF files are y up. Tools/fittings/ue_import_fittings.py imports them to /Game/Fittings/<asset> "
                          "with a Frame socket on the origin (X Blender +x, Z Blender +z) and the sockets_m; stretch_m is the length a "
                          "piece is modelled at along the axis the game stretches it.")
        index["probe"] = "axis_probe.glb"
        index["pieces"] = dict(sorted(index["pieces"].items()))
        with open(index_path, "w") as f:
            json.dump(index, f, indent=1)
            f.write("\n")


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    main(args)
