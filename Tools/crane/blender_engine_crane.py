"""Dead Iron UE's engine crane, made in Blender from a script.

A folding two-tonne workshop engine crane on castors: a base with two legs, a mast, a boom with a
black extension and a bracing frame on top, a hydraulic ram (pale orange) worked by a pump handle
with a release button on its grip, and a tackle hanging from the boom's tip (swivel, chain, hook and
a load-levelling bar with its crank and two chains). Modelled from scratch at real size; the
person's reference pictures were only a guide to the shape.

It is made as moving parts, each its own mesh with its origin at its pivot, all drawn in the same
"crane frame" at rest (Blender's frame, metres: x towards the boom's tip, z up, the floor at z = 0,
the origin under the middle of the mast's foot):

    frame    base, legs, mast, brace, push handle (doesn't move against the crane)
    boom     turns about the boom pin (y axis) at the mast's top
    ramBody  the ram's cylinder and pump block; turns about its foot pin (y axis)
    ramRod   the chrome rod; turns about its top pin under the boom and slides in the cylinder
    pump     the pump handle; rocks about its pivot on the pump block (x axis); release button on its grip
    tackle   swivel, chain, hook and levelling bar; hangs from the boom's tip pin, always upright
    castor   one swivel castor's fork (turns about z at its top); four of them
    wheel    one castor wheel (turns about its axle, y)

Data/Crane/crane.json carries every pivot and the boom's range; the game's Sim/Workshop/CraneRig
holds the same numbers (SimTest/Crane checks they agree) and moves the parts.

Run it (Blender 4.2 or later, or the `bpy` module from pip on Python 3.11):

    python3.11 Tools/crane/blender_engine_crane.py [--quick] [--no-render]

It writes Data/Crane/<part>/crane_<part>_LOD0.glb (textures inside), _LOD1/_LOD2.glb, crane.json and
previews in Data/Crane/Previews (not kept in Git). Tools/crane/ue_import_crane.py brings it into Unreal.
"""
import json
import math
import os
import sys
import time

import bpy
import bmesh  # (after bpy)
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "Tools", "tools"))
import toolkit as K  # noqa: E402

OUT = os.path.join(ROOT, "Data", "Crane")
RES, SAMPLES = (1400, 1000), 48

# ---------------------------------------------------------------------------------------------
# The rig (crane frame, m). Everything that moves hangs on these numbers.

BOOM_PIVOT = Vector((0.07, 0.0, 1.46))
RAM_BASE = Vector((0.30, 0.0, 0.52))
RAM_TOP_ON_BOOM = Vector((0.45, 0.0, -0.09))      # from the boom pin, boom at rest (level)
TIP_ON_BOOM = Vector((1.73, 0.0, -0.075))         # the tackle's pin under the extension's end
BOOM_RANGE_DEG = (-15.0, 60.0)                     # down .. up from level
BODY_LEN = 0.70                                    # foot pin to the gland's top
ROD_LEN = 0.66                                     # rod, top pin to its bottom end
PUMP_ON_RAM = Vector((0.0, 0.075, 0.095))          # from the foot pin along the ram's own frame (z up the ram)
PUMP_REST_DEG = 28.0                               # the handle's rise above level at rest
PUMP_STROKE_DEG = 42.0                             # how far one stroke pushes it down
HOOK_BELOW_TIP = 0.70                              # tackle pin to where a part's eye is held
CASTORS = [(0.05, 0.36), (0.05, -0.36), (1.45, 0.515), (1.45, -0.515)]
CASTOR_TOP = 0.0975                                # the castors' top plates are under the tubes here
CASTOR_TRAIL = 0.035                               # wheel axle behind the swivel axis
WHEEL_R = 0.0375
PUSH_GRIP = Vector((-0.27, 0.0, 1.02))             # middle of the push handle's crossbar
MASS_KG = 68.0

TUBE_Z = 0.135                                     # base and legs: tube centres


def ram_dir():
    top = BOOM_PIVOT + RAM_TOP_ON_BOOM
    return (top - RAM_BASE).normalized(), (top - RAM_BASE).length


def ram_turn():
    """The turn (about y) that lays the ram's own +z along its line; its pins stay along y."""
    d, _ = ram_dir()
    return Matrix.Rotation(math.atan2(d.x, d.z), 4, "Y")


# ---------------------------------------------------------------------------------------------
# Materials

def materials():
    M = {}
    M["orange"] = K.m_paint("orange", (0.76, 0.13, 0.008), 0.38, wear=0.35, grime=0.4, chips=0.25)
    M["paleorange"] = K.m_paint("paleorange", (0.80, 0.30, 0.05), 0.30, wear=0.25, grime=0.35, chips=0.15)
    M["black"] = K.m_paint("black", (0.022, 0.022, 0.024), 0.45, wear=0.4, grime=0.3, chips=0.3)
    M["chrome"] = K.m_metal("chrome", (0.86, 0.86, 0.87), 0.08, var=0.03, brushed="z", grime=0.15, bump=0.01)
    M["zinc"] = K.m_metal("zinc", (0.66, 0.67, 0.69), 0.32, var=0.08, grime=0.45)
    M["steel"] = K.m_metal("steel", (0.55, 0.55, 0.56), 0.4, var=0.08, grime=0.5)
    M["rubber"] = K.m_rubber("rubber")
    M["tyre"] = K.m_rubber("tyre", (0.03, 0.03, 0.03), 0.8, grime=0.55)
    M["red"] = K.m_plastic("red", (0.60, 0.03, 0.02), 0.25, var=0.05, grime=0.35)
    M["castiron"] = K.m_cast("castiron", (0.2, 0.2, 0.2), 0.6, 0.9, grime=0.4, pits=0.35)
    return M


# ---------------------------------------------------------------------------------------------
# Builders

def section_rings(bm, a, b, pts, up):
    """Two rings of a 2D section (u along `side`, v along `up`) at a and b."""
    a, b = Vector(a), Vector(b)
    ax = (b - a).normalized()
    upv = Vector(up)
    upv = (upv - ax * upv.dot(ax)).normalized()
    side = upv.cross(ax).normalized()
    ra = [bm.verts.new(a + side * u + upv * v) for (u, v) in pts]
    rb = [bm.verts.new(b + side * u + upv * v) for (u, v) in pts]
    return ra, rb


def sq_tube(name, a, b, w, h, mat, wall=0.0035, r=0.005, up=(0, 0, 1), open_a=True, open_b=True):
    """A square (w x h) steel tube with rounded corners from a to b; open ends show the wall."""
    bm = bmesh.new()
    outer = K.rounded_rect(w, h, r, 3)
    inner = K.rounded_rect(w - 2 * wall, h - 2 * wall, max(0.0008, r - wall), 3)
    oa, ob = section_rings(bm, a, b, outer, up)
    n = len(outer)
    for k in range(n):
        bm.faces.new((oa[k], oa[(k + 1) % n], ob[(k + 1) % n], ob[k]))
    ends = []
    if open_a or open_b:
        ia, ib = section_rings(bm, Vector(a) + (Vector(b) - Vector(a)).normalized() * 0.0, b, inner, up)
        # The inside, a short way in from each open end (closed by a dark baffle so it reads as a tube).
        depth = min(0.06, (Vector(b) - Vector(a)).length * 0.45)
        d = (Vector(b) - Vector(a)).normalized()
        for (ring_o, ring_i, end, sgn, is_open) in ((oa, ia, a, 1, open_a), (ob, ib, b, -1, open_b)):
            if is_open:
                deep = [bm.verts.new(v.co + d * sgn * depth) for v in ring_i]
                for k in range(n):
                    if sgn > 0:
                        bm.faces.new((ring_o[k], ring_i[k], ring_i[(k + 1) % n], ring_o[(k + 1) % n]))
                        bm.faces.new((ring_i[k], deep[k], deep[(k + 1) % n], ring_i[(k + 1) % n]))
                    else:
                        bm.faces.new((ring_o[(k + 1) % n], ring_i[(k + 1) % n], ring_i[k], ring_o[k]))
                        bm.faces.new((ring_i[(k + 1) % n], deep[(k + 1) % n], deep[k], ring_i[k]))
                f = bm.faces.new(deep if sgn < 0 else list(reversed(deep)))
                ends.append(f)
            else:
                for v in ring_i:
                    bm.verts.remove(v)
                f = bm.faces.new(ring_o if sgn < 0 else list(reversed(ring_o)))
    else:
        bm.faces.new(list(reversed(oa)))
        bm.faces.new(ob)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    ob_ = K.obj_from_bm(name, bm, mat)
    K.smooth_by_angle(ob_, 40)
    return ob_


def rod(name, a, b, r, mat, segs=24, chamfer=0.0):
    a, b = Vector(a), Vector(b)
    ln = (b - a).length
    c = K.cyl(name, r, ln, segs, mat, chamfer=chamfer)
    K.transform_obj(c, Matrix.Translation((a + b) / 2) @ (b - a).normalized().to_track_quat("Z", "Y").to_matrix().to_4x4())
    return c


def pin(name, at, length, r, M, axis="Y", nut=True):
    """A pivot pin with a domed head on one side and a nut and washer on the other."""
    parts = [K.cyl(name, r, length, 24, M["zinc"], axis=axis, at=at, chamfer=r * 0.3)]
    ax = Vector({"X": (1, 0, 0), "Y": (0, 1, 0), "Z": (0, 0, 1)}[axis])
    at = Vector(at)
    head = K.lathe(name + "h", [(0, 0), (r * 1.7, 0), (r * 1.7, -r * 0.5), (r * 1.2, -r * 0.9), (0, -r * 1.0)], 24, M["zinc"], axis=axis)
    K.place(head, loc=at - ax * (length / 2 - 0.0005))
    parts.append(head)
    if nut:
        hexn = K.lathe(name + "n", [(0, 0), (r * 1.75, 0), (r * 1.75, r * 0.9), (0, r * 0.9)], 6, M["zinc"], axis=axis, smooth=None)
        K.place(hexn, loc=at + ax * (length / 2 - r * 0.95))
        parts.append(hexn)
    return parts


def plate(name, outline_xz, thick, y, mat, bev=0.0012):
    return K.extrude_outline(name, outline_xz, thick, mat, plane="XZ", at=(0, y, 0), bev=bev)


def sweep_closed(name, path, r, mat, segs=8):
    """A closed tube (a chain link) of radius r round a closed path of 3D points."""
    bm = bmesh.new()
    n = len(path)
    rings = []
    for i in range(n):
        p = Vector(path[i])
        t = (Vector(path[(i + 1) % n]) - Vector(path[i - 1])).normalized()
        ref = Vector((0, 0, 1)) if abs(t.z) < 0.9 else Vector((1, 0, 0))
        u = t.cross(ref).normalized()
        v = t.cross(u).normalized()
        rings.append([bm.verts.new(p + (u * math.cos(2 * math.pi * k / segs) + v * math.sin(2 * math.pi * k / segs)) * r) for k in range(segs)])
    for i in range(n):
        a, b = rings[i], rings[(i + 1) % n]
        for k in range(segs):
            bm.faces.new((a[k], a[(k + 1) % segs], b[(k + 1) % segs], b[k]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return K.obj_from_bm(name, bm, mat, smooth_deg=80)


def chain(name, top, n_links, mat, pitch=0.030, wire=0.0042, width=0.019, twist0=0.0):
    """A chain hanging straight down from top: n links, each turned 90 degrees on the last."""
    out = []
    half = pitch / 2 + wire
    rr = width / 2 - wire
    for i in range(n_links):
        pts = []
        for k in range(10):
            a = math.pi * k / 9
            pts.append((rr * math.cos(a), 0.0, (half - rr) + rr * math.sin(a)))
        for k in range(10):
            a = math.pi + math.pi * k / 9
            pts.append((rr * math.cos(a), 0.0, -(half - rr) + rr * math.sin(a)))
        link = sweep_closed("%s%d" % (name, i), pts, wire, mat)
        rot = twist0 + (90.0 if i % 2 else 0.0)
        K.place(link, rot=(0, 0, rot))
        K.place(link, loc=(top[0], top[1], top[2] - half - i * pitch))
        out.append(link)
    end = (top[0], top[1], top[2] - 2 * half - (n_links - 1) * pitch)
    return out, end


def castor(M):
    """One swivel castor, its swivel axis on the origin, the top plate's top at z = 0. Returns
    (fork parts, wheel parts in its own frame with the axle on the origin)."""
    h = CASTOR_TOP
    axle_z = WHEEL_R - h
    fork = [K.box("cplate", (0.075, 0.064, 0.005), at=(0, 0, -0.003), mat=M["zinc"], bev=0.001)]
    for (x, y) in ((0.027, 0.022), (-0.027, 0.022), (0.027, -0.022), (-0.027, -0.022)):
        fork.append(K.cyl("cbolt", 0.0035, 0.004, 12, M["zinc"], at=(x, y, -0.0072)))
    fork.append(K.cyl("cbear", 0.021, 0.012, 32, M["zinc"], at=(0, 0, -0.0112), chamfer=0.002))
    fork.append(K.cyl("crace", 0.016, 0.004, 32, M["steel"], at=(0, 0, -0.0185)))
    yoke = [(-0.02, -0.0185), (0.02, -0.0185), (0.02, -0.024), (0.006, -0.03), (-CASTOR_TRAIL + 0.014, axle_z + 0.004),
            (-CASTOR_TRAIL - 0.012, axle_z - 0.006), (-CASTOR_TRAIL - 0.016, axle_z + 0.01), (-0.02, -0.024)]
    for s in (1, -1):
        fork.append(K.extrude_outline("cfork", yoke, 0.0035, M["zinc"], plane="XZ", at=(0, s * 0.0195, 0), bev=0.0008))
    fork.append(K.box("cbridge", (0.036, 0.042, 0.004), at=(0, 0, -0.0212), mat=M["zinc"], bev=0.001))
    fork += pin("caxle", (-CASTOR_TRAIL, 0, axle_z), 0.046, 0.004, M, axis="Y")
    # The wheel: a moulded black tyre on a grey hub.
    tyre = K.lathe("ctyre", [(0.022, -0.0135), (WHEEL_R - 0.006, -0.0135), (WHEEL_R - 0.001, -0.010), (WHEEL_R, -0.004), (WHEEL_R, 0.004),
                             (WHEEL_R - 0.001, 0.010), (WHEEL_R - 0.006, 0.0135), (0.022, 0.0135), (0.022, -0.0135)], 40, M["tyre"], axis="Y", cap=False)
    hub = K.lathe("chub", [(0.0045, -0.0155), (0.012, -0.0155), (0.013, -0.012), (0.0225, -0.011), (0.0225, 0.011), (0.013, 0.012),
                           (0.012, 0.0155), (0.0045, 0.0155), (0.0045, -0.0155)], 32, M["steel"], axis="Y", cap=False)
    wheel = [tyre, hub]
    return fork, wheel


def build_frame(M):
    P = []
    t = 0.08
    # Rear and front crossmembers and the spine between them.
    P.append(sq_tube("rear", (0.05, -0.42, TUBE_Z), (0.05, 0.42, TUBE_Z), t, t, M["orange"], up=(0, 0, 1)))
    P.append(sq_tube("front", (0.45, -0.34, TUBE_Z), (0.45, 0.34, TUBE_Z), t, t, M["orange"], up=(0, 0, 1)))
    P.append(sq_tube("spine", (0.085, 0, TUBE_Z + 0.002), (0.415, 0, TUBE_Z + 0.002), 0.07, 0.07, M["orange"], open_a=False, open_b=False))
    # The legs, splayed, pinned in brackets on the front crossmember (they fold up for storage).
    for s in (1, -1):
        a = Vector((0.484, s * 0.29, TUBE_Z))
        b = Vector((1.50, s * 0.515, TUBE_Z))
        P.append(sq_tube("leg", a, b, 0.075, 0.07, M["orange"], wall=0.003, up=(0, 0, 1), open_a=False))
        # Bracket: two plates over and under the joint, a pin and an R-clip.
        for dz in (0.0425, -0.0425):
            P.append(K.box("lbr", (0.13, 0.1, 0.006), at=(0.47, s * 0.30, TUBE_Z + dz + (0.003 if dz > 0 else -0.003)), mat=M["orange"], bev=0.0015))
        P += pin("lpin", (0.515, s * 0.296, TUBE_Z), 0.115, 0.009, M, axis="Z")
        clip = K.pipe("rclip", [(0.515, s * 0.296, TUBE_Z - 0.062), (0.515 + 0.02, s * 0.296, TUBE_Z - 0.07), (0.515 + 0.035, s * 0.296, TUBE_Z - 0.04),
                                (0.515 + 0.03, s * 0.296, TUBE_Z - 0.0)], 0.0018, M["zinc"], res=8)
        P.append(clip)
        # The leg's castor plate.
        P.append(K.box("lcp", (0.085, 0.07, 0.0056), at=(1.45, s * 0.515, CASTOR_TOP + 0.003 - 0.0005), mat=M["orange"], bev=0.0012))
    for (x, y) in CASTORS[:2]:
        P.append(K.box("rcp", (0.085, 0.07, 0.006), at=(x, y, CASTOR_TOP + 0.003 - 0.0005), mat=M["orange"], bev=0.0012))
    # Mast: a foot plate with gussets on the rear crossmember, the tube up to the boom's cheeks.
    P.append(K.box("foot", (0.16, 0.16, 0.008), at=(0.05, 0, TUBE_Z + 0.04 + 0.004 - 0.0005), mat=M["orange"], bev=0.0015))
    mtop = 1.37
    P.append(sq_tube("mast", (0.05, 0, TUBE_Z + 0.047), (0.05, 0, mtop), 0.09, 0.09, M["orange"], up=(1, 0, 0), open_a=False, open_b=False))
    for s in (1, -1):
        P.append(plate("mgus", [(-0.02, 0.18), (0.13, 0.18), (0.0, 0.34)], 0.006, s * 0.0475, M["orange"]))
        P.append(K.box("spacer", (0.09, 0.011, 0.08), at=(0.05, s * 0.05, 1.33), mat=M["orange"], bev=0.001))
        # Cheeks at the top either side of the boom, the boom pin through them.
        cheek = [(-0.04, 1.29), (0.14, 1.29), (0.14, 1.43), (0.115, 1.505), (0.025, 1.505), (-0.04, 1.43)]
        P.append(plate("cheek", cheek, 0.008, s * 0.0585, M["orange"]))
    P.append(K.box("mcap", (0.098, 0.098, 0.006), at=(0.05, 0, mtop + 0.002), mat=M["orange"], bev=0.0012))
    P += pin("bpin", (BOOM_PIVOT.x, 0, BOOM_PIVOT.z), 0.15, 0.011, M)
    # Brace from the spine up to the mast; the ram's foot bracket on it.
    bb, bt = Vector((0.40, 0, TUBE_Z + 0.04)), Vector((0.095, 0, 0.98))
    P.append(sq_tube("brace", bb + Vector((0.0, 0, -0.01)), bt + Vector((-0.012, 0, 0.0)), 0.06, 0.06, M["orange"], up=(1, 0, 0.35), open_a=False, open_b=False))
    for s in (1, -1):
        P.append(plate("bfoot", [(0.33, 0.17), (0.47, 0.17), (0.40, 0.25)], 0.006, s * 0.034, M["orange"]))
        P.append(plate("rambr", [(0.29, 0.44), (0.36, 0.43), (0.38, 0.50), (0.355, 0.56), (0.30, 0.565), (0.265, 0.53)], 0.006, s * 0.034, M["orange"]))
    P += pin("rpin", (RAM_BASE.x, 0, RAM_BASE.z), 0.088, 0.0085, M)
    # Push handle: a bar out of the back of the mast, a crossbar with rubber grips.
    hz = PUSH_GRIP.z
    P.append(rod("harm", (0.0, 0, hz), (PUSH_GRIP.x, 0, hz), 0.017, M["orange"], 24))
    P.append(K.cyl("hsock", 0.03, 0.05, 32, M["orange"], axis="X", at=(0.0, 0, hz), chamfer=0.003))
    P.append(K.cyl("hbar", 0.016, 0.56, 24, M["orange"], axis="Y", at=(PUSH_GRIP.x, 0, hz), chamfer=0.003))
    P.append(K.cyl("hjoin", 0.021, 0.05, 24, M["orange"], axis="Y", at=(PUSH_GRIP.x, 0, hz), chamfer=0.003))
    for s in (1, -1):
        g = K.lathe("hgrip", [(0.0185, 0.0), (0.021, 0.004), (0.021, 0.12), (0.019, 0.128), (0.012, 0.13), (0.0, 0.13)], 32, M["rubber"], axis="Y",
                    rfunc=lambda t, h, r: r * (1 - 0.05 * (0.5 + 0.5 * math.cos(h * 520.0))) if 0.01 < h < 0.118 else r)
        if s < 0:
            K.place(g, rot=(0, 0, 180))
        K.place(g, loc=(PUSH_GRIP.x, s * 0.18, hz))
        P.append(g)
    # Hooks on the mast's side to hang the levelling bar's chains when not in use.
    for s in (1, -1):
        P.append(K.pipe("mhook", [(0.05, s * 0.044, 0.78), (0.05, s * 0.075, 0.78), (0.05, s * 0.085, 0.80), (0.05, s * 0.082, 0.82)], 0.004, M["zinc"], res=8))
    # Castor bolts through the plates' corners show from above.
    return P


def build_boom(M):
    """In the boom's own frame: origin on the boom pin, level."""
    P = []
    P.append(sq_tube("boom", (-0.06, 0, 0), (1.12, 0, 0), 0.10, 0.10, M["orange"], wall=0.004, up=(0, 0, 1), open_a=False))
    P.append(sq_tube("ext", (0.80, 0, 0), (1.79, 0, 0), 0.084, 0.084, M["black"], wall=0.0035, up=(0, 0, 1)))
    # Extension's locking pin (down through boom and extension) with a ring, and the extension's holes.
    P += pin("xpin", (1.06, 0, 0), 0.15, 0.008, M, axis="Z", nut=False)
    P.append(K.tube_ring("xring", 0.02, 0.016, 0.004, 24, M["zinc"], axis="X", at=(1.06, 0, 0.096)))
    for x in (1.22, 1.34, 1.46):
        P.append(K.cyl("xhole", 0.0085, 0.0022, 20, M["castiron"], axis="Y", at=(x, 0.0420 + 0.0005, 0)))
        P.append(K.cyl("xhole", 0.0085, 0.0022, 20, M["castiron"], axis="Y", at=(x, -0.0420 - 0.0005, 0)))
    for x in (0.62, 0.78, 0.94):
        P.append(K.cyl("bhole", 0.0085, 0.0022, 20, M["castiron"], axis="Y", at=(x, 0.0500 + 0.0005, 0)))
        P.append(K.cyl("bhole", 0.0085, 0.0022, 20, M["castiron"], axis="Y", at=(x, -0.0500 - 0.0005, 0)))
    # Bracing frame on top: a post and two diagonals.
    P.append(sq_tube("post", (0.36, 0, 0.045), (0.36, 0, 0.30), 0.06, 0.05, M["orange"], up=(1, 0, 0), open_a=False, open_b=False))
    P.append(sq_tube("diag1", (-0.04, 0, 0.04), (0.38, 0, 0.30), 0.05, 0.04, M["orange"], up=(0.5, 0, 1), open_a=False, open_b=False))
    P.append(sq_tube("diag2", (0.34, 0, 0.30), (1.10, 0, 0.04), 0.05, 0.04, M["orange"], up=(-0.33, 0, 1), open_a=False, open_b=False))
    P.append(K.box("topcap", (0.08, 0.065, 0.008), at=(0.36, 0, 0.31), mat=M["orange"], bev=0.002))
    # The pivot's boss through the boom and the ram's bracket under it.
    P.append(K.cyl("pboss", 0.022, 0.1035, 32, M["orange"], axis="Y", at=(0, 0, 0), chamfer=0.002))
    for s in (1, -1):
        P.append(plate("rtbr", [(RAM_TOP_ON_BOOM.x - 0.06, -0.045), (RAM_TOP_ON_BOOM.x + 0.06, -0.045), (RAM_TOP_ON_BOOM.x + 0.03, RAM_TOP_ON_BOOM.z - 0.022),
                                (RAM_TOP_ON_BOOM.x - 0.03, RAM_TOP_ON_BOOM.z - 0.022)], 0.006, s * 0.030, M["orange"]))
    P += pin("rtpin", (RAM_TOP_ON_BOOM.x, 0, RAM_TOP_ON_BOOM.z), 0.078, 0.008, M)
    # The tip: a bracket under the extension's end with the tackle's pin.
    for s in (1, -1):
        P.append(plate("tipbr", [(TIP_ON_BOOM.x - 0.035, -0.036), (TIP_ON_BOOM.x + 0.035, -0.036), (TIP_ON_BOOM.x + 0.022, TIP_ON_BOOM.z - 0.02),
                                 (TIP_ON_BOOM.x - 0.022, TIP_ON_BOOM.z - 0.02)], 0.006, s * 0.024, M["black"]))
    P += pin("tippin", (TIP_ON_BOOM.x, 0, TIP_ON_BOOM.z), 0.066, 0.008, M)
    return P


def build_ram_body(M):
    """The cylinder and its pump, built along +z from the foot pin, then laid along the ram's line."""
    P = []
    P.append(K.lathe("foot", [(0, -0.026), (0.016, -0.026), (0.026, -0.018), (0.028, 0.0), (0.028, 0.02), (0.03, 0.03), (0, 0.03)], 32, M["paleorange"]))
    P.append(K.cyl("feye", 0.017, 0.058, 32, M["paleorange"], axis="Y", at=(0, 0, 0), chamfer=0.002))
    block = K.box("pblock", (0.085, 0.09, 0.09), at=(0, 0.01, 0.072), mat=M["paleorange"], bev=0.007, segs=3)
    P.append(block)
    P.append(K.lathe("cyl", [(0, 0.11), (0.040, 0.11), (0.044, 0.118), (0.044, BODY_LEN - 0.035), (0.040, BODY_LEN - 0.03), (0, BODY_LEN - 0.03)], 48, M["paleorange"]))
    P.append(K.lathe("gland", [(0.0155, BODY_LEN - 0.0305), (0.038, BODY_LEN - 0.0305), (0.038, BODY_LEN - 0.006), (0.034, BODY_LEN), (0.0155, BODY_LEN)], 6, M["steel"], cap=True, smooth=None))
    P.append(K.cyl("seal", 0.0165, 0.006, 32, M["rubber"], at=(0, 0, BODY_LEN + 0.0025)))
    for z in (0.15, BODY_LEN - 0.06):
        P.append(K.tube_ring("band", 0.0465, 0.0438, 0.012, 48, M["paleorange"], at=(0, 0, z)))
    # Oil filler and the pump's socket (the handle's pivot) on the side.
    P.append(K.cyl("filler", 0.009, 0.014, 6, M["black"], axis="X", at=(0.046, 0.0, 0.08), smooth=None))
    px, py, pz = PUMP_ON_RAM
    P.append(K.box("pumpear", (0.05, 0.03, 0.05), at=(px, py - 0.02, pz), mat=M["paleorange"], bev=0.004))
    P += pin("ppin", (px, py, pz), 0.07, 0.0065, M, axis="X")
    m = Matrix.Translation(RAM_BASE) @ ram_turn()
    for o in P:
        K.transform_obj(o, m)
    return P


def build_ram_rod(M):
    """The chrome rod down from its top pin into the cylinder (in the crane frame, at rest)."""
    P = []
    P.append(K.cyl("rod", 0.0145, ROD_LEN, 40, M["chrome"], at=(0, 0, -ROD_LEN / 2 - 0.02), chamfer=0.002))
    P.append(K.lathe("reye", [(0, -0.03), (0.017, -0.03), (0.02, -0.02), (0.02, 0.0), (0, 0.0)], 32, M["steel"]))
    P.append(K.cyl("reyeb", 0.016, 0.046, 32, M["steel"], axis="Y", at=(0, 0, 0), chamfer=0.002))
    top = BOOM_PIVOT + RAM_TOP_ON_BOOM
    m = Matrix.Translation(top) @ ram_turn()
    for o in P:
        K.transform_obj(o, m)
    return P


def pump_frame():
    """The pump pivot's place and the ram's turn (the pump hangs on the ram body)."""
    piv = RAM_BASE + (ram_turn() @ PUMP_ON_RAM.to_4d()).to_3d()
    return piv


def build_pump(M):
    """The pump handle at rest: out along +y from its pivot, raised PUMP_REST_DEG; a rubber grip and
    the red release button on its end."""
    P = []
    ln = 0.62
    P.append(K.cyl("psock", 0.016, 0.07, 32, M["paleorange"], axis="Y", at=(0, 0.035 + 0.012, 0), chamfer=0.002))
    P.append(K.cyl("pyoke", 0.013, 0.04, 24, M["paleorange"], axis="X", at=(0, 0.0, 0), chamfer=0.002))
    P.append(K.cyl("prod", 0.0115, ln, 32, M["zinc"], axis="Y", at=(0, 0.07 + ln / 2, 0), chamfer=0.002))
    g = K.lathe("pgrip", [(0.0125, 0.0), (0.0165, 0.006), (0.0165, 0.118), (0.0155, 0.124), (0.0125, 0.126)], 32, M["rubber"], axis="Y",
                rfunc=lambda t, h, r: r * (1 - 0.05 * (0.5 + 0.5 * math.cos(h * 520.0))) if 0.01 < h < 0.115 else r)
    K.place(g, loc=(0, 0.07 + ln - 0.124, 0))
    P.append(g)
    # The release button: a red cap pressed into the grip's end, a chrome bezel round it.
    P.append(K.tube_ring("pbez", 0.0135, 0.0085, 0.006, 32, M["chrome"], axis="Y", at=(0, 0.07 + ln + 0.002, 0)))
    btn = K.lathe("pbtn", [(0, 0.0), (0.0084, 0.0), (0.0084, 0.006), (0.0074, 0.0085), (0.004, 0.0098), (0, 0.010)], 32, M["red"], axis="Y")
    K.place(btn, loc=(0, 0.07 + ln - 0.0005, 0))
    P.append(btn)
    for o in P:
        K.place(o, rot=(PUMP_REST_DEG, 0, 0))
        K.place(o, loc=pump_frame())
    return P


def build_tackle(M):
    """The tackle in the crane frame at rest, hanging from the boom's tip pin."""
    tip = BOOM_PIVOT + TIP_ON_BOOM
    P = []
    # Swivel eye round the tip pin, the swivel, a shackle and the main chain.
    eye = sweep_closed("seye", [(0.022 * math.cos(math.radians(a)), 0.0, 0.022 * math.sin(math.radians(a)) * 1.25 - 0.012) for a in range(0, 360, 20)], 0.006, M["zinc"])
    P.append(eye)
    P.append(K.lathe("swivel", [(0.0, -0.035), (0.016, -0.035), (0.019, -0.045), (0.019, -0.072), (0.015, -0.08), (0.0, -0.08)], 32, M["zinc"]))
    P.append(K.cyl("sneck", 0.008, 0.03, 24, M["zinc"], at=(0, 0, -0.038)))
    links, end = chain("mch", (0.0, 0.0, -0.078), 5, M["zinc"], pitch=0.03, wire=0.0045, width=0.02)
    P += links
    # The hook: a forged J with its eye on the chain's last link and a spring latch.
    hz = end[2] + 0.004
    heye = sweep_closed("heye", [(0.013 * math.cos(math.radians(a)), 0.0, hz - 0.013 + 0.013 * math.sin(math.radians(a))) for a in range(0, 360, 20)], 0.0045, M["zinc"])
    P.append(heye)
    j = [(0.0, 0, hz - 0.026), (0.0, 0, hz - 0.05), (-0.006, 0, hz - 0.085), (0.012, 0, hz - 0.112), (0.038, 0, hz - 0.098), (0.044, 0, hz - 0.07)]
    hook = K.pipe("hook", j, 0.0085, M["zinc"], res=12, segs_per=6)
    P.append(hook)
    P.append(rod("latch", (0.004, 0, hz - 0.04), (0.04, 0, hz - 0.066), 0.0018, M["steel"], 8))
    # The levelling bar: a slider block on a lead screw over a box bar, a crank at one end.
    bar_z = hz - 0.205
    hook_bot = hz - 0.112
    P.append(K.pipe("shackle", [(0.012, -0.022, bar_z + 0.07), (0.012, -0.022, hook_bot - 0.004), (0.012, 0.0, hook_bot - 0.012),
                                (0.012, 0.022, hook_bot - 0.004), (0.012, 0.022, bar_z + 0.07)], 0.005, M["zinc"], res=8))
    P.append(K.box("slider", (0.06, 0.07, 0.11), at=(0.012, 0, bar_z + 0.032), mat=M["black"], bev=0.004))
    P.append(K.cyl("slpin", 0.007, 0.082, 20, M["zinc"], axis="Y", at=(0.012, 0, bar_z + 0.07), chamfer=0.001))
    half = 0.30
    P.append(sq_tube("lbar", (-half, 0, bar_z), (half, 0, bar_z), 0.03, 0.05, M["orange"], wall=0.003, r=0.003, up=(0, 0, 1), open_a=False, open_b=False))
    screw_z = bar_z + 0.045
    prof = [(0.0, -half - 0.02)]
    n = 200
    for k in range(n + 1):
        prof.append((0.0085, -half - 0.02 + (2 * half + 0.04) * k / n))
    prof.append((0.0, half + 0.02))
    screw = K.lathe("screw", prof, 16, M["steel"], rfunc=lambda t, h, r: r * (1 - 0.16 * (0.5 + 0.5 * math.cos(h * 2 * math.pi / 0.004 + t))), smooth=60)
    K.place(screw, rot=(0, 90, 0))
    K.place(screw, loc=(0, 0, screw_z))
    P.append(screw)
    for x in (-half - 0.0035, half + 0.0035):
        P.append(K.box("lend", (0.008, 0.04, 0.10), at=(x, 0, bar_z + 0.02), mat=M["zinc"], bev=0.002))
    crank_x = half + 0.03
    P.append(K.box("crank", (0.008, 0.016, 0.10), at=(crank_x, 0, screw_z - 0.045), mat=M["black"], bev=0.002))
    P.append(K.cyl("cknob", 0.011, 0.07, 24, M["rubber"], axis="X", at=(crank_x + 0.04, 0, screw_z - 0.085), chamfer=0.003))
    P.append(K.cyl("cpin", 0.004, 0.04, 12, M["steel"], axis="X", at=(crank_x + 0.012, 0, screw_z - 0.085)))
    # Two chains off each end, each with a flat lifting tab and a bolt hole (bolted to the engine).
    for x in (-half + 0.03, half - 0.03):
        P.append(K.cyl("ceye", 0.007, 0.042, 20, M["zinc"], axis="Y", at=(x, 0, bar_z - 0.01)))
        for (dy, nl) in ((-0.012, 7), (0.012, 7)):
            links, cend = chain("lch", (x, dy, bar_z - 0.012), nl, M["zinc"], pitch=0.026, wire=0.0036, width=0.017, twist0=90.0)
            P += links
            tab = K.extrude_outline("tab", [(-0.012, 0.0), (0.012, 0.0), (0.012, -0.05), (0.0, -0.062), (-0.012, -0.05)], 0.005, M["zinc"],
                                    plane="XZ", at=(x, dy, cend[2] + 0.006), bev=0.0012)
            K.boolean(tab, K.cyl("thole", 0.005, 0.02, 20, M["zinc"], axis="Y", at=(x, dy, cend[2] - 0.036)))
            P.append(tab)
    for o in P:
        K.place(o, loc=tip)
    return P


PARTS = {
    # id: (builder, texture, pivot (crane frame, m), what turns, collision kind)
    "frame": (build_frame, 2048),
    "boom": (build_boom, 2048),
    "ramBody": (build_ram_body, 1024),
    "ramRod": (build_ram_rod, 512),
    "pump": (build_pump, 512),
    "tackle": (build_tackle, 1024),
    "castor": (None, 512),
    "wheel": (None, 512),
}


def pivots():
    d, _ = ram_dir()
    return {
        "frame": Vector((0, 0, 0)),
        "boom": BOOM_PIVOT.copy(),
        "ramBody": RAM_BASE.copy(),
        "ramRod": BOOM_PIVOT + RAM_TOP_ON_BOOM,
        "pump": pump_frame(),
        "tackle": BOOM_PIVOT + TIP_ON_BOOM,
        "castor": Vector((0, 0, 0)),
        "wheel": Vector((0, 0, 0)),
    }


def build(part_id, M):
    if part_id == "frame":
        return build_frame(M)
    if part_id == "boom":
        P = build_boom(M)
        for o in P:
            K.place(o, loc=BOOM_PIVOT)
        return P
    if part_id == "ramBody":
        return build_ram_body(M)
    if part_id == "ramRod":
        return build_ram_rod(M)
    if part_id == "pump":
        return build_pump(M)
    if part_id == "tackle":
        return build_tackle(M)
    fork, wheel = castor(M)
    if part_id == "castor":
        for o in wheel:
            bpy.data.objects.remove(o)
        return fork
    for o in fork:
        bpy.data.objects.remove(o)
    return wheel


def make_part(part_id, M, quick):
    t0 = time.time()
    objs = build(part_id, M)
    fights = K.z_fighting(objs)
    for f in fights:
        print("%s: z-fighting between %s and %s, %.2f mm2 near %s" % (part_id, f[0], f[1], f[2] * 1e6, f[3]))
    if fights:
        raise SystemExit("FAILED: crane %s has %d faces that would z-fight" % (part_id, len(fights)))
    ob = K.join(objs, "crane_" + part_id)
    piv = pivots()[part_id]
    K.transform_obj(ob, Matrix.Translation(-piv))
    K.cleanup(ob)
    K.triangulate(ob)
    tris = K.triangles(ob)
    print("crane %s: %d triangles built in %.1f s" % (part_id, tris, time.time() - t0))
    return ob, tris


def bake_part(part_id, ob, tex):
    K.unwrap(ob)
    K.bake_tool(ob, tex, samples=16, tool_id="crane_" + part_id)


def export_part(part_id, ob, tris, tex):
    folder = os.path.join(OUT, part_id)
    name = "crane_" + part_id
    l1 = K.lod(ob, 0.5, name + "_LOD1")
    l2 = K.lod(ob, 0.2, name + "_LOD2")
    K.export_glb([ob], os.path.join(folder, "%s_LOD0.glb" % name), materials=True)
    K.export_glb([l1], os.path.join(folder, "%s_LOD1.glb" % name), materials=False)
    K.export_glb([l2], os.path.join(folder, "%s_LOD2.glb" % name), materials=False)
    pts = [Vector(c) for c in ob.bound_box]
    lo = [min(p[i] for p in pts) for i in range(3)]
    hi = [max(p[i] for p in pts) for i in range(3)]
    rec = {"lod0": "%s/%s_LOD0.glb" % (part_id, name), "lod1": "%s/%s_LOD1.glb" % (part_id, name), "lod2": "%s/%s_LOD2.glb" % (part_id, name),
           "texture": tex, "triangles": [tris, K.triangles(l1), K.triangles(l2)],
           "bounds_m": {"min": [round(v, 4) for v in lo], "max": [round(v, 4) for v in hi]}}
    bpy.data.objects.remove(l1)
    bpy.data.objects.remove(l2)
    return rec


# ---------------------------------------------------------------------------------------------
# Posing (the same sums as Source/DeadIron/Sim/Workshop/CraneRig.cpp), for the previews.

def rot_y(deg):
    # Blender: +deg about -y raises +x towards +z (the boom up).
    return Matrix.Rotation(math.radians(-deg), 4, "Y")


def pose(objs, boom_deg, pump_deg=0.0, castor_yaw=0.0):
    piv = pivots()
    B = Matrix.Translation(piv["boom"]) @ rot_y(boom_deg)
    tip = B @ TIP_ON_BOOM.to_4d()
    top = B @ RAM_TOP_ON_BOOM.to_4d()
    top = top.to_3d()
    d0, _ = ram_dir()
    d = (top - RAM_BASE).normalized()
    a0 = math.degrees(math.atan2(d0.z, d0.x))
    a = math.degrees(math.atan2(d.z, d.x))
    R = Matrix.Translation(RAM_BASE) @ rot_y(a - a0)
    pump_at = R @ (piv["pump"] - RAM_BASE).to_4d()
    objs["frame"].matrix_world = Matrix.Identity(4)
    objs["boom"].matrix_world = B
    objs["ramBody"].matrix_world = R
    objs["ramRod"].matrix_world = Matrix.Translation(top) @ rot_y(a - a0)
    objs["pump"].matrix_world = Matrix.Translation(pump_at.to_3d()) @ rot_y(a - a0) @ Matrix.Rotation(math.radians(-pump_deg), 4, "X")
    objs["tackle"].matrix_world = Matrix.Translation(tip.to_3d())
    for i, (x, y) in enumerate(CASTORS):
        c = Matrix.Translation((x, y, CASTOR_TOP)) @ Matrix.Rotation(math.radians(castor_yaw), 4, "Z")
        objs["castor%d" % i].matrix_world = c
        objs["wheel%d" % i].matrix_world = c @ Matrix.Translation((-CASTOR_TRAIL, 0, WHEEL_R - CASTOR_TOP))


def preview(objs, path, boom_deg, pump_deg, cam_dir, zoom=1.0, target=None):
    sc = bpy.context.scene
    pose(objs, boom_deg, pump_deg)
    for o in [o for o in sc.objects if o.type in ("CAMERA", "LIGHT") or o.name.startswith("bench")]:
        bpy.data.objects.remove(o)
    K.studio(sc, RES, SAMPLES)
    c = Vector(target or (0.75, 0.0, 0.9))
    K.ground_plane(sc, 0.0, size=40.0, tint=(0.09, 0.085, 0.08))
    d = Vector(cam_dir).normalized()
    K.camera(sc, c + d * 5.2 * zoom, c, lens=50)
    K.light(sc, "AREA", c + Vector((-2.0, -3.0, 3.5)), c, 900, 3.0)
    K.light(sc, "AREA", c + Vector((3.5, 1.0, 2.0)), c, 300, 3.0, (0.85, 0.9, 1.0))
    K.light(sc, "AREA", c + Vector((0.5, 3.5, 3.0)), c, 450, 2.0)
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)


def main(argv):
    global RES, SAMPLES
    quick = "--quick" in argv
    render = "--no-render" not in argv
    if quick:
        RES, SAMPLES = (900, 640), 16
    K.reset()
    M = materials()
    t0 = time.time()
    objs, index = {}, {}
    for part_id, (_, tex) in PARTS.items():
        ob, tris = make_part(part_id, M, quick)
        objs[part_id] = ob
        index[part_id] = {"triangles": tris, "texture": tex}
    only = [a for a in argv if not a.startswith("--")]
    for a in only:
        if a not in PARTS:
            raise SystemExit("unknown part %s (have %s)" % (a, ", ".join(PARTS)))
    if not quick:
        old = os.path.join(OUT, "crane.json")
        kept = json.load(open(old)).get("parts", {}) if (only and os.path.isfile(old)) else {}
        for part_id, (_, tex) in PARTS.items():
            if only and part_id not in only and part_id in kept:
                index[part_id] = kept[part_id]
                continue
            bake_part(part_id, objs[part_id], tex)
            print("crane %s: baked %d px (%.0f s)" % (part_id, tex, time.time() - t0))
            index[part_id] = export_part(part_id, objs[part_id], index[part_id]["triangles"], tex)
    # The four castors and wheels for the previews (copies sharing the meshes).
    for i in range(4):
        for k in ("castor", "wheel"):
            cp = K.link(bpy.data.objects.new("%s%d" % (k, i), objs[k].data))
            objs["%s%d" % (k, i)] = cp
    objs["castor"].hide_render = True
    objs["wheel"].hide_render = True
    piv = pivots()
    d, ram_len = ram_dir()
    rig = {
        "about": ("The engine crane, made by Tools/crane/blender_engine_crane.py. Crane frame (Blender, m): x towards the boom's tip, "
                  "z up, floor z = 0, origin under the mast. Each part's .glb has its origin on its pivot (below). The boom turns about "
                  "y at boomPivot (+deg raises the tip); the ram's body about y at ramBase; the rod hangs from ramTopOnBoom; the pump "
                  "handle rocks about x at its pivot on the ram body; the tackle hangs upright from tipOnBoom; castors swivel about z "
                  "and their wheels turn about y. Source/DeadIron/Sim/Workshop/CraneRig.h holds the same numbers (SimTest/Crane checks)."),
        "boomPivot": [round(v, 4) for v in BOOM_PIVOT], "ramBase": [round(v, 4) for v in RAM_BASE],
        "ramTopOnBoom": [round(v, 4) for v in RAM_TOP_ON_BOOM], "tipOnBoom": [round(v, 4) for v in TIP_ON_BOOM],
        "boomRangeDeg": list(BOOM_RANGE_DEG), "ramRestLength": round(ram_len, 4), "bodyLength": BODY_LEN, "rodLength": ROD_LEN,
        "pumpPivot": [round(v, 4) for v in piv["pump"]], "pumpRestDeg": PUMP_REST_DEG, "pumpStrokeDeg": PUMP_STROKE_DEG,
        "hookBelowTip": HOOK_BELOW_TIP, "castors": [[x, y, CASTOR_TOP] for (x, y) in CASTORS], "castorTrail": CASTOR_TRAIL,
        "wheelRadius": WHEEL_R, "pushGrip": [round(v, 4) for v in PUSH_GRIP], "massKg": MASS_KG,
        "pivots": {k: [round(c, 4) for c in v] for k, v in piv.items()},
    }
    if not quick:
        rig["parts"] = index
        os.makedirs(OUT, exist_ok=True)
        with open(os.path.join(OUT, "crane.json"), "w") as f:
            json.dump(rig, f, indent=1)
            f.write("\n")
    if render:
        prev = os.path.join(OUT, "Previews")
        os.makedirs(prev, exist_ok=True)
        preview(objs, os.path.join(prev, "crane_rest.png"), 0.0, 0.0, (-0.75, -1.0, 0.45))
        preview(objs, os.path.join(prev, "crane_up.png"), 45.0, 20.0, (0.15, -1.0, 0.25), zoom=1.25, target=(0.7, 0, 1.3))
        preview(objs, os.path.join(prev, "crane_pump.png"), 0.0, 30.0, (0.6, 1.0, 0.35), zoom=0.33, target=(0.33, 0.25, 0.65))
        preview(objs, os.path.join(prev, "crane_down.png"), -15.0, 0.0, (1.0, -0.7, 0.5))
    if not quick:
        # The axis probe the importer measures the glTF frame on (as the hand tools').
        K.reset()
        probe = K.box("axis_probe", (0.01, 0.02, 0.03), at=(0.005, 0.01, 0.015))
        K.set_mat(probe, bpy.data.materials.new("probe"))
        K.export_glb([probe], os.path.join(OUT, "axis_probe.glb"), materials=False)
        print("crane: written to %s in %.0f s" % (OUT, time.time() - t0))


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    main(args)
