"""Dead Iron UE's portable work lights, made in Blender from a script (Docs/Lights.md).

Three lights the players push about the shed and switch on and off:

  tripod   a twin LED flood on a telescopic tripod: yellow steel legs and braces, a chrome inner mast
           with a clamp knob, a rocker switch box on the mast, two black die-cast floods with cooling
           fins on a T-bar, the cable down the mast and off across the floor to a plug
  trolley  a wheeled site flood: an orange tubular sack-truck frame on two 200 mm wheels, rubber feet
           at the front, a push handle, a red cable reel, a 400 mm LED flood tilting in a yoke on top
  under    an under-vehicle light: a 1 m LED bar in an aluminium extrusion with an opal diffuser, tilting
           between two end brackets on a low black tray on four swivel castors (12 cm tall at most), made
           to be slid under a truck

Each light is three meshes in one frame (Blender's, metres; z up, the floor at z 0, the beam along +x
at tilt 0):

  <id>_body  what stands still (legs, frame, tray): baked to one texture set, LOD0..2
  <id>_head  what tilts (the floods, the bar): baked to its own set, LOD0..2, with its origin on the tilt
             pivot so the game turns it about its own origin
  <id>_lens  the glowing faces (the LED panels, the diffuser), origin on the pivot too, one plain
             material: the game gives it an emissive material that lights up when the light is on

Run it (Blender 4.2 or later, or the `bpy` module from pip on Python 3.11, as the hand tools are):

    python3.11 Tools/lights/blender_work_lights.py [ids...] [--quick] [--no-render]

It writes Data/Lights/<id>/<id>_{body,head}_LOD{0,1,2}.glb and <id>_lens.glb, Data/Lights/models.json
(pivot, beam, bounds, triangles: Tools/lights/ue_import_lights.py and the game read it) and previews in
Data/Lights/Previews (not kept in Git). As with the tools, it refuses to write a light whose pieces
have two faces in one plane (z-fighting).
"""
import json
import math
import os
import sys
import time

import bpy
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "tools"))
import toolkit as K  # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(ROOT, "Data", "Lights")
RES, SAMPLES = (1200, 900), 48


def materials():
    M = {}
    M["yellow"] = K.m_paint("yellow", (0.78, 0.52, 0.02), 0.45, wear=0.65, grime=0.5)
    M["orange"] = K.m_paint("orange", (0.80, 0.22, 0.02), 0.45, wear=0.6, grime=0.5)
    M["black"] = K.m_paint("black", (0.03, 0.03, 0.032), 0.55, wear=0.45, grime=0.35)
    M["red"] = K.m_paint("red", (0.55, 0.05, 0.04), 0.4, wear=0.4)
    M["castblack"] = K.m_cast("castblack", (0.045, 0.045, 0.05), 0.55, 0.3, grime=0.35, pits=0.3)
    M["chrome"] = K.m_metal("chrome", (0.86, 0.86, 0.87), 0.12, var=0.04, grime=0.3, bump=0.02)
    M["steel"] = K.m_metal("steel", (0.60, 0.60, 0.61), 0.38, var=0.08, grime=0.45)
    M["zinc"] = K.m_metal("zinc", (0.66, 0.67, 0.68), 0.42, var=0.12, grime=0.4)
    M["alu"] = K.m_metal("alu", (0.78, 0.79, 0.80), 0.32, var=0.05, brushed="y", grime=0.4)
    M["rubber"] = K.m_rubber("rubber")
    M["cable"] = K.m_rubber("cable", (0.02, 0.02, 0.022), 0.6, grime=0.4)
    M["abs"] = K.m_plastic("abs", (0.16, 0.17, 0.18), 0.5, texture=0.12)
    M["blackplastic"] = K.m_plastic("blackplastic", (0.025, 0.025, 0.027), 0.45, texture=0.1)
    M["redplastic"] = K.m_plastic("redplastic", (0.6, 0.04, 0.02), 0.3, var=0.04)
    M["plug"] = K.m_plastic("plug", (0.55, 0.32, 0.02), 0.45, grime=0.5)   # the trolley reel's site socket (yellow)
    M["plugrubber"] = K.m_rubber("plugrubber", (0.03, 0.03, 0.032), 0.7, grime=0.3)   # a heavy-duty 13 A plug
    M["brass"] = K.m_metal("brass", (0.80, 0.62, 0.32), 0.3, var=0.06, grime=0.2)
    M["galv"] = K.m_metal("galv", (0.62, 0.64, 0.65), 0.45, var=0.18, grime=0.45)
    M["faceplate"] = K.m_metal("faceplate", (0.72, 0.73, 0.74), 0.32, var=0.05, brushed="y", grime=0.3)
    M["insert"] = K.m_plastic("insert", (0.02, 0.02, 0.022), 0.5)
    M["slot"] = K.m_plastic("slot", (0.002, 0.002, 0.002), 0.9, var=0.0, grime=0.0)
    M["white"] = K.m_plastic("white", (0.82, 0.80, 0.76), 0.4, grime=0.35)
    M["reflector"] = K.m_metal("reflector", (0.85, 0.85, 0.86), 0.08, var=0.02, grime=0.05)
    return M


def lens_material():
    """The lens meshes' one plain material: the game swaps it for its own emissive one."""
    m = bpy.data.materials.new("Lens")
    m.use_nodes = True
    b = [n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED"][0]
    b.inputs["Base Color"].default_value = (0.85, 0.82, 0.62, 1.0)
    b.inputs["Roughness"].default_value = 0.2
    return m


# ---------------------------------------------------------------------------------------------
# Helpers

def rod(name, a, b, r, mat, segs=24, chamfer=0.0):
    """A round tube of radius r from a to b."""
    a, b = Vector(a), Vector(b)
    d = b - a
    o = K.cyl(name, r, d.length, segs, mat, chamfer=chamfer)
    K.transform_obj(o, Matrix.Translation((a + b) / 2) @ d.normalized().to_track_quat("Z", "Y").to_matrix().to_4x4())
    return o


def bar(name, a, b, w, h, mat, bev=0.0015):
    """A square or rectangular tube w x h from a to b."""
    a, b = Vector(a), Vector(b)
    d = b - a
    up = "X" if abs(d.normalized().z) > 0.9 else "Z"
    o = K.box(name, (w, h, d.length), mat=mat, bev=bev)
    q = d.normalized().to_track_quat("Z", "Y" if up == "Z" else "X")
    K.transform_obj(o, Matrix.Translation((a + b) / 2) @ q.to_matrix().to_4x4())
    return o


def star_knob(name, r, h, mat, axis="Z", at=(0, 0, 0)):
    """A five-lobed clamp knob (the kind on every tripod and yoke)."""
    o = K.lathe(name, [(0, 0), (r * 0.45, 0), (r * 0.96, h * 0.12), (r, h * 0.55), (r * 0.8, h), (0, h)], 40, mat, axis=axis,
                rfunc=lambda t, hh, rr: rr * (1 - 0.22 * max(0.0, math.cos(5 * t)) ** 2) if rr > 0.6 * r else rr)
    K.place(o, loc=at)
    return o


def flood(M, w, h, d, name, fins=9):
    """A die-cast LED flood facing +x, its front face at x = 0, centred on y and z. Returns (parts, lens):
    the lens is the LED panel seen through the glass, 1.5 mm behind the bezel's front."""
    parts = []
    body = K.extrude_outline(name + "_case", K.rounded_rect(w, h, 0.018), d * 0.55, M["castblack"], plane="YZ", at=(-d * 0.30, 0, 0), bev=0.003)
    parts.append(body)
    # The bezel: a frame standing 6 mm proud of the case's front.
    bw = 0.016
    for (sy, sz, ww, hh) in ((0, h / 2 - bw / 2, w - 0.004, bw), (0, -h / 2 + bw / 2, w - 0.004, bw),
                             (w / 2 - bw / 2, 0, bw, h - 2 * bw + 0.002), (-w / 2 + bw / 2, 0, bw, h - 2 * bw + 0.002)):
        parts.append(K.box(name + "_bezel", (0.010, ww, hh), at=(-0.002, sy, sz), mat=M["castblack"], bev=0.0015))
    # Behind the lens: the reflector's rim (seen at the edges).
    parts.append(K.box(name + "_refl", (0.004, w - 2 * bw + 0.004, h - 2 * bw + 0.004), at=(-0.0085, 0, 0), mat=M["reflector"], bev=0.0))
    # Cooling fins down the back.
    pitch = (w - 0.05) / (fins - 1)
    for k in range(fins):
        y = -w / 2 + 0.025 + k * pitch
        parts.append(K.box(name + "_fin", (d * 0.55, 0.0035, h * 0.82), at=(-d * 0.62, y, 0), mat=M["castblack"], bev=0.0008))
    # The cable gland under it.
    parts.append(K.cyl(name + "_gland", 0.009, 0.022, 24, M["blackplastic"], at=(-d * 0.35, w * 0.3, -h / 2 - 0.006), chamfer=0.002))
    # A small data plate on the top.
    parts.append(K.box(name + "_plate", (0.03, 0.06, 0.0015), at=(-d * 0.3, -w * 0.25, h / 2 + 0.0004), mat=M["zinc"]))
    lens = K.box(name + "_lens", (0.003, w - 2 * bw + 0.003, h - 2 * bw + 0.003), at=(-0.0045, 0, 0), mat=None)
    return parts, lens


def lead_from(M, pts):
    """The light's own cable along pts to where its lead leaves it (the last point): a rubber sleeve there. The
    game draws the lead on from that point (models.json lead_m) to the light's 3-pin plug (the plug model)."""
    a, b = Vector(pts[-2]), Vector(pts[-1])
    # The cable stops inside the sleeve, so their ends don't share a plane.
    inner = list(pts[:-1]) + [tuple(b - (b - a).normalized() * 0.012)]
    cable = K.pipe("cable", inner, 0.0045, M["cable"], res=10)
    sleeve = rod("sleeve", b - (b - a).normalized() * 0.03, b, 0.0062, M["rubber"], segs=20, chamfer=0.0015)
    return [cable, sleeve]


# ---------------------------------------------------------------------------------------------
# The tripod twin flood

def build_tripod(M):
    body, head, lens = [], [], []
    hub_z, mast_top = 0.66, 1.86
    pivot = Vector((0, 0, 1.92))
    # The outer mast (yellow), the hub where the legs pivot, a collar for the braces.
    body.append(K.cyl("mast", 0.022, 1.0, 40, M["yellow"], at=(0, 0, 0.36 + 0.5), chamfer=0.002))
    body.append(K.tube_ring("hub", 0.036, 0.021, 0.07, 40, M["black"], at=(0, 0, hub_z)))
    body.append(K.tube_ring("collar", 0.034, 0.021, 0.04, 40, M["black"], at=(0, 0, 0.40)))
    body.append(K.tube_ring("topcollar", 0.03, 0.016, 0.05, 40, M["blackplastic"], at=(0, 0, 1.36)))
    # Three legs: one straight back (-x, where you stand to push it), two forward.
    for ang in (180, 60, 300):
        a = math.radians(ang)
        out = Vector((math.cos(a), math.sin(a), 0))
        top = Vector((0, 0, hub_z)) + out * 0.03
        foot = out * 0.56 + Vector((0, 0, 0.05))
        leg = bar("leg", top, foot, 0.024, 0.024, M["yellow"], bev=0.002)
        body.append(leg)
        body.append(K.box("legpin", (0.012, 0.05, 0.012), at=tuple(top), mat=M["steel"], rot=(0, 0, ang + 90), bev=0.001))
        pad = K.lathe("foot", [(0, 0.0), (0.026, 0.0), (0.028, 0.006), (0.022, 0.058), (0, 0.058)], 32, M["rubber"])
        K.place(pad, loc=tuple(out * 0.56))
        body.append(pad)
        # A brace from the collar to the leg's middle.
        mid = Vector((0, 0, hub_z)) + out * 0.03 + (foot - top) * 0.48
        body.append(bar("brace", Vector((0, 0, 0.40)) + out * 0.03, mid, 0.008, 0.018, M["yellow"], bev=0.001))
    # The chrome inner mast and its clamp knob.
    body.append(K.cyl("inner", 0.0165, mast_top - 1.30, 40, M["chrome"], at=(0, 0, (mast_top + 1.30) / 2)))
    body.append(K.cyl("clampboss", 0.010, 0.03, 24, M["blackplastic"], axis="X", at=(-0.04, 0, 1.36)))
    knob = star_knob("clampknob", 0.022, 0.024, M["blackplastic"], axis="X")
    K.place(knob, rot=(0, 0, 180))
    K.place(knob, loc=(-0.054, 0, 1.36))
    body.append(knob)
    # The pivot's knuckle on the mast top (the head turns on it).
    body.append(K.cyl("knuckle", 0.021, 0.05, 32, M["black"], at=(0, 0, mast_top + 0.02)))
    body.append(K.cyl("knucklepin", 0.006, 0.075, 24, M["steel"], axis="Y", at=tuple(pivot)))
    for s in (1, -1):
        body.append(K.box("cheek", (0.05, 0.006, 0.07), at=(0, s * 0.0245, pivot.z - 0.02), mat=M["black"], bev=0.0012))
    # The switch box on the mast, facing back (-x), its red rocker.
    sw = Vector((-0.05, 0, 1.10))
    body.append(K.box("switchbox", (0.06, 0.07, 0.11), at=tuple(sw), mat=M["abs"], bev=0.004))
    body.append(K.box("switchclamp", (0.03, 0.05, 0.03), at=(-0.022, 0, 1.10), mat=M["black"], bev=0.002))
    body.append(K.box("rocker", (0.008, 0.026, 0.034), at=(sw.x - 0.033, 0, sw.z + 0.02), mat=M["redplastic"], bev=0.002, rot=(0, 8, 0)))
    body.append(K.box("rockerbezel", (0.004, 0.034, 0.042), at=(sw.x - 0.031, 0, sw.z + 0.02), mat=M["blackplastic"], bev=0.001))
    # Cables: up from the box to the knuckle, and down the mast and away across the floor.
    body.append(K.pipe("cableup", [(sw.x - 0.012, 0.022, sw.z + 0.055), (-0.03, 0.03, 1.4), (-0.024, 0.024, 1.75), (-0.026, 0.0, mast_top + 0.01)], 0.0045, M["cable"]))
    lead = [(sw.x, -0.02, sw.z - 0.055), (-0.03, -0.03, 0.8), (-0.03, -0.03, 0.45), (-0.09, -0.055, 0.16), (-0.14, -0.075, 0.06)]
    body += lead_from(M, lead)
    # The head: a tongue between the cheeks on the pivot, a riser up to the T-bar, two floods on brackets.
    tb = 0.36
    T = pivot + Vector((0, 0, 0.05))
    head.append(K.cyl("tongue", 0.017, 0.04, 32, M["black"], axis="Y", at=tuple(pivot)))
    head.append(K.box("riser", (0.026, 0.036, 0.05), at=(0, 0, pivot.z + 0.028), mat=M["black"], bev=0.002))
    head.append(bar("tbar", T + Vector((0, -tb, 0)), T + Vector((0, tb, 0)), 0.03, 0.03, M["black"], bev=0.002))
    for s in (1, -1):
        y = s * 0.20
        c = T + Vector((0.05, y, 0.15))
        fl, ln = flood(M, 0.26, 0.20, 0.07, "flood")
        for o in fl + [ln]:
            K.place(o, loc=tuple(c))
        head += fl
        lens.append(ln)
        # A U-bracket from the T-bar up round the flood's sides, a knob each side.
        for t in (1, -1):
            yy = y + t * 0.137
            head.append(K.box("ubar", (0.03, 0.006, 0.16), at=(c.x - 0.03, yy, T.z + 0.08), mat=M["black"], bev=0.0012))
            kn = star_knob("ukn", 0.016, 0.016, M["blackplastic"], axis="Y")
            if t < 0:
                K.place(kn, rot=(180, 0, 0))
            K.place(kn, loc=(c.x - 0.03, yy + t * 0.002, c.z))
            head.append(kn)
        head.append(K.box("ubase", (0.026, 0.27, 0.008), at=(c.x - 0.03, y, T.z + 0.018), mat=M["black"], bev=0.0012))
        head.append(K.cyl("hcable", 0.0045, 0.06, 16, M["cable"], at=(c.x - 0.03, y + 0.078, T.z + 0.05)))
    info = {"name": "Tripod work light", "kg": 7.5, "pivot": list(pivot), "beam": [0.06, 0.0, 0.20], "lead": list(lead[-1]),
            "about": "twin 30 W LED floods on a telescopic tripod"}
    return body, head, lens, info


# ---------------------------------------------------------------------------------------------
# The wheeled flood trolley

def build_trolley(M):
    body, head, lens = [], [], []
    r_wheel, ax = 0.10, Vector((-0.20, 0, 0.10))
    pivot = Vector((0.0, 0, 1.66))
    # Two side rails from the axle up and back to the handle, the base rails forward to the feet.
    for s in (1, -1):
        y = s * 0.20
        body.append(K.pipe("rail", [(ax.x + 0.01, y, 0.06), (-0.22, y, 0.5), (-0.26, y, 0.95), (-0.30, y, 1.12)], 0.0135, M["orange"], res=12))
        body.append(K.pipe("base", [(ax.x - 0.02, y, 0.06), (0.0, y, 0.055), (0.20, y, 0.055)], 0.0125, M["orange"], res=12))
        # Rubber feet at the front.
        pad = K.lathe("foot", [(0, 0.0), (0.024, 0.0), (0.026, 0.008), (0.02, 0.045), (0, 0.045)], 32, M["rubber"])
        K.place(pad, loc=(0.19, y, 0.0))
        body.append(pad)
        # Wheel: a ribbed tyre on a pressed steel hub.
        tyre = K.lathe("tyre", [(0.055, -0.03), (0.088, -0.03), (0.097, -0.024), r_ok(r_wheel), (0.097, 0.024), (0.088, 0.03), (0.055, 0.03)], 64, M["rubber"], axis="Y",
                       rfunc=lambda t, h, r: r * (1 - 0.02 * (0.5 + 0.5 * math.cos(40 * t))) if r > 0.099 else r, cap=False)
        K.place(tyre, loc=(ax.x, s * 0.265, ax.z))
        body.append(tyre)
        hub = K.lathe("hub", [(0, -0.034), (0.03, -0.034), (0.057, -0.026), (0.057, 0.026), (0.03, 0.034), (0, 0.034)], 48, M["zinc"], axis="Y")
        K.place(hub, loc=(ax.x, s * 0.265, ax.z))
        body.append(hub)
        body.append(K.cyl("cap", 0.016, 0.012, 24, M["steel"], axis="Y", at=(ax.x, s * 0.302, ax.z)))
    body.append(K.cyl("axle", 0.009, 0.62, 24, M["steel"], axis="Y", at=tuple(ax)))
    body.append(K.cyl("toe", 0.0125, 0.43, 24, M["orange"], axis="Y", at=(0.20, 0, 0.055)))
    body.append(K.box("toeplate", (0.16, 0.38, 0.006), at=(0.09, 0, 0.072), mat=M["orange"], bev=0.002))
    for z, x in ((0.35, -0.218), (0.80, -0.248)):
        body.append(K.cyl("cross", 0.0115, 0.43, 24, M["orange"], axis="Y", at=(x, 0, z)))
    # The handle across the top, rubber grip.
    body.append(K.cyl("handle", 0.0135, 0.43, 32, M["orange"], axis="Y", at=(-0.30, 0, 1.12)))
    body.append(K.lathe("grip", [(0, -0.15), (0.017, -0.15), (0.0185, -0.14), (0.0185, 0.14), (0.017, 0.15), (0, 0.15)], 40, M["rubber"], axis="Y",
                        rfunc=lambda t, h, r: r * (1 - 0.05 * (0.5 + 0.5 * math.cos(h * 300.0))) if abs(h) < 0.138 else r))
    body[-1].data.transform(Matrix.Translation((-0.30, 0, 1.12)))
    # The mast: a square tube from the base's middle, stayed to the cross bar.
    body.append(bar("mast", (0.0, 0, 0.06), (0.0, 0, 1.458), 0.04, 0.04, M["black"], bev=0.003))
    body.append(K.box("mastfoot", (0.08, 0.40, 0.008), at=(0.0, 0, 0.066), mat=M["orange"], bev=0.002))
    body.append(bar("stay", (-0.245, 0, 0.80), (-0.005, 0, 0.92), 0.02, 0.012, M["black"]))
    # The cable reel between the rails: a red drum with the cable wound on it, a crank.
    reel = Vector((-0.10, 0, 0.42))
    body.append(K.lathe("drum", [(0.0, -0.13), (0.11, -0.13), (0.11, -0.12), (0.06, -0.115), (0.06, 0.115), (0.11, 0.12), (0.11, 0.13), (0.0, 0.13)], 64, M["redplastic"], axis="Y"))
    body[-1].data.transform(Matrix.Translation(reel))
    body.append(K.helix("wound", 0.072, 0.0055, 0.21, 19, M["cable"], at=tuple(reel), axis="Y", n=28))
    body.append(K.cyl("reelaxle", 0.008, 0.40, 24, M["steel"], axis="Y", at=tuple(reel)))
    crank = K.pipe("crank", [(reel.x, 0.14, reel.z), (reel.x, 0.15, reel.z + 0.01), (reel.x, 0.15, reel.z + 0.08)], 0.005, M["black"])
    body.append(crank)
    body.append(K.cyl("crankknob", 0.009, 0.03, 20, M["redplastic"], axis="Y", at=(reel.x, 0.17, reel.z + 0.08)))
    body.append(K.box("socketbox", (0.06, 0.09, 0.08), at=(reel.x, 0, reel.z + 0.15), mat=M["plug"], bev=0.006))
    lead = [(reel.x + 0.05, 0.05, reel.z - 0.05), (-0.01, 0.07, 0.28), (0.03, 0.08, 0.14), (0.05, 0.08, 0.09)]
    body += lead_from(M, lead)
    for s in (1, -1):
        body.append(K.box("reelarm", (0.03, 0.006, 0.30), at=(-0.17, s * 0.185, 0.42), mat=M["orange"], bev=0.001, rot=(0, 25, 0)))
    # The switch box on the mast, facing back, the cable from the reel up to it and on up to the head.
    sw = Vector((-0.044, 0, 1.12))
    body.append(K.box("switchbox", (0.05, 0.07, 0.11), at=tuple(sw), mat=M["abs"], bev=0.004))
    body.append(K.box("rocker", (0.008, 0.026, 0.034), at=(sw.x - 0.028, 0, sw.z + 0.02), mat=M["redplastic"], bev=0.002, rot=(0, 8, 0)))
    body.append(K.box("rockerbezel", (0.004, 0.034, 0.042), at=(sw.x - 0.026, 0, sw.z + 0.02), mat=M["blackplastic"], bev=0.001))
    body.append(K.pipe("cablesw", [(reel.x + 0.02, 0.02, reel.z + 0.19), (-0.06, 0.03, 0.8), (sw.x, 0.02, sw.z - 0.055)], 0.0045, M["cable"]))
    body.append(K.pipe("cablehead", [(sw.x, -0.02, sw.z + 0.055), (-0.03, -0.03, 1.40), (-0.06, -0.05, 1.58), (-0.05, -0.1, pivot.z - 0.06)], 0.0045, M["cable"]))
    # The yoke on the mast top: a cross plate, two arms up to the pivot, a knob each side.
    body.append(K.box("yokebase", (0.05, 0.448, 0.012), at=(0, 0, 1.46), mat=M["black"], bev=0.002))
    for s in (1, -1):
        body.append(K.box("yokearm", (0.05, 0.008, 0.22), at=(0, s * 0.226, 1.571), mat=M["black"], bev=0.0015))
        kn = star_knob("yokeknob", 0.022, 0.022, M["blackplastic"], axis="Y")
        if s < 0:
            K.place(kn, rot=(180, 0, 0))
        K.place(kn, loc=(0, s * 0.229, pivot.z))
        body.append(kn)
    # The head: one 400 x 300 mm flood, pivot bosses each side.
    fl, ln = flood(M, 0.40, 0.30, 0.09, "flood", fins=13)
    for o in fl + [ln]:
        K.place(o, loc=(0.045, 0, pivot.z))
    head += fl
    lens.append(ln)
    for s in (1, -1):
        head.append(K.cyl("boss", 0.02, 0.02, 32, M["castblack"], axis="Y", at=(0.0, s * 0.211, pivot.z)))
    info = {"name": "Wheeled flood light", "kg": 16.0, "pivot": list(pivot), "beam": [0.05, 0.0, 0.0], "lead": list(lead[-1]),
            "about": "a 100 W LED flood on a two-wheeled stand with a cable reel"}
    return body, head, lens, info


def r_ok(r):
    return (r, 0.0)


# ---------------------------------------------------------------------------------------------
# The under-vehicle light bar

def build_under(M):
    body, head, lens = [], [], []
    tray_z = 0.050
    pivot = Vector((0.0, 0, 0.088))
    L = 0.98
    # The tray: a pressed steel pan, turned-up lips, black.
    body.append(K.extrude_outline("tray", K.rounded_rect(0.22, L, 0.03), 0.008, M["black"], plane="XY", at=(0, 0, tray_z), bev=0.002))
    for s in (1, -1):
        body.append(K.box("lip", (0.006, L - 0.06, 0.016), at=(s * 0.107, 0, tray_z + 0.009), mat=M["black"], bev=0.0015))
    # Four swivel castors under it.
    for sx in (1, -1):
        for sy in (1, -1):
            cx, cy = sx * 0.07, sy * 0.43
            body.append(K.box("cplate", (0.04, 0.04, 0.004), at=(cx, cy, tray_z - 0.0055), mat=M["zinc"], bev=0.0008))
            body.append(K.cyl("swivel", 0.012, 0.006, 24, M["zinc"], at=(cx, cy, tray_z - 0.010)))
            for t in (1, -1):
                body.append(K.box("fork", (0.03, 0.003, 0.031), at=(cx - 0.006, cy + t * 0.0125, 0.0275), mat=M["zinc"], bev=0.0006))
            w = K.lathe("cw", [(0.006, -0.0095), (0.022, -0.0095), (0.025, -0.006), (0.025, 0.006), (0.022, 0.0095), (0.006, 0.0095)], 40, M["rubber"], axis="Y")
            K.place(w, loc=(cx - 0.008, cy, 0.025))
            body.append(w)
            body.append(K.cyl("cpin", 0.003, 0.03, 12, M["steel"], axis="Y", at=(cx - 0.008, cy, 0.025)))
    # End brackets holding the bar's pivots, a knob outside each.
    for s in (1, -1):
        y = s * 0.468
        body.append(K.extrude_outline("bracket", [(-0.03, tray_z + 0.002), (0.03, tray_z + 0.002), (0.03, pivot.z + 0.012), (0.0, pivot.z + 0.03), (-0.03, pivot.z + 0.012)],
                                      0.006, M["black"], plane="XZ", at=(0, y, 0), bev=0.0012))
        kn = star_knob("bknob", 0.017, 0.016, M["blackplastic"], axis="Y")
        if s < 0:
            K.place(kn, rot=(180, 0, 0))
        K.place(kn, loc=(0, y + s * 0.002, pivot.z))
        body.append(kn)
    # A grab rail along the back (the side you push it from), the cable out of the end with its plug.
    body.append(K.pipe("rail", [(-0.105, -0.30, tray_z + 0.004), (-0.125, -0.27, tray_z + 0.04), (-0.125, 0.27, tray_z + 0.04), (-0.105, 0.30, tray_z + 0.004)], 0.007, M["zinc"], res=12))
    body.append(K.box("driver", (0.07, 0.16, 0.022), at=(0.06, -0.25, tray_z + 0.0145), mat=M["alu"], bev=0.003))
    for k in range(6):
        body.append(K.box("dfin", (0.07, 0.003, 0.006), at=(0.06, -0.31 + k * 0.024, tray_z + 0.028), mat=M["alu"], bev=0.0))
    lead = [(0.06, -0.33, tray_z + 0.012), (0.06, -0.43, tray_z + 0.006), (0.055, -0.50, 0.035), (0.05, -0.53, 0.03)]
    body += lead_from(M, lead)
    # The bar: an aluminium extrusion, its diffuser along the front (+x at tilt 0), end caps, pivot pins.
    bl = 0.90
    prof = [(-0.016, -0.022), (0.014, -0.022), (0.018, -0.017), (0.018, 0.017), (0.014, 0.022), (-0.016, 0.022), (-0.02, 0.016), (-0.02, -0.016)]
    ext = K.extrude_outline("bar", prof, bl, M["alu"], plane="XZ", at=tuple(pivot), bev=0.0)
    head.append(ext)
    for k in range(5):
        head.append(K.box("rib", (0.004, bl - 0.004, 0.003), at=(pivot.x - 0.021, 0, pivot.z - 0.012 + k * 0.006), mat=M["alu"]))
    for s in (1, -1):
        head.append(K.extrude_outline("cap", [(p[0] * 1.08, p[1] * 1.08) for p in prof], 0.012, M["blackplastic"], plane="XZ", at=(pivot.x, s * (bl / 2 + 0.004), pivot.z), bev=0.0015))
        head.append(K.cyl("pin", 0.006, 0.028, 16, M["steel"], axis="Y", at=(0, s * 0.455, pivot.z)))
    ln = K.box("diffuser", (0.003, bl - 0.004, 0.030), at=(pivot.x + 0.0185, 0, pivot.z), mat=None)
    lens.append(ln)
    info = {"name": "Under-vehicle light", "kg": 4.0, "pivot": list(pivot), "beam": [0.02, 0.0, 0.0], "lead": list(lead[-1]),
            "about": "a 1 m LED bar on a low wheeled tray, for under a truck"}
    return body, head, lens, info


LIGHTS = {
    "tripod": (build_tripod, 2048, 1024),
    "trolley": (build_trolley, 2048, 1024),
    "under": (build_under, 1024, 1024),
}


# ---------------------------------------------------------------------------------------------

def bounds(objs):
    pts = [o.matrix_world @ Vector(c) for o in objs for c in o.bound_box]
    lo = Vector([min(p[i] for p in pts) for i in range(3)])
    hi = Vector([max(p[i] for p in pts) for i in range(3)])
    return lo, hi


def preview(objs, path, tilt_deg, pivot, zoom=1.9):
    sc = bpy.context.scene
    K.studio(sc, RES, SAMPLES)
    lo, hi = bounds(objs)
    c = (lo + hi) / 2
    size = max((hi - lo).length, 0.1)
    K.ground_plane(sc, -0.0005, size=40.0)
    d = Vector((0.85, -0.85, 0.55)).normalized()
    K.camera(sc, c + d * size * zoom, c, lens=50)
    e = size * size * 10
    K.light(sc, "AREA", c + Vector((0.6, -0.8, 1.0)) * size * 3, c, 22 * e, size * 2.5)
    K.light(sc, "AREA", c + Vector((-1.0, 0.2, 0.5)) * size * 3, c, 8 * e, size * 3, (0.85, 0.9, 1.0))
    K.light(sc, "AREA", c + Vector((0.2, 1.0, 0.8)) * size * 3, c, 14 * e, size * 1.5)
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)


def finish(objs, name, tex, light_id, piece, origin, quick):
    """Join, clean and (unless quick) bake one piece; return the object (moved so origin is 0)."""
    ob = K.join(objs, "%s_%s" % (light_id, piece))
    K.cleanup(ob)
    K.triangulate(ob)
    K.transform_obj(ob, Matrix.Translation(-origin))
    if not quick:
        K.unwrap(ob)
        K.bake_tool(ob, tex, samples=16, tool_id=name)
    return ob


def make(light_id, quick=False, render=True):
    builder, tex_body, tex_head = LIGHTS[light_id]
    K.reset()
    t0 = time.time()
    M = materials()
    body, head, lens, info = builder(M)
    lm = lens_material()
    for o in lens:
        K.set_mat(o, lm)
    fights = K.z_fighting(body + head + lens)
    for f in {(f[0], f[1]): f for f in fights}.values():
        print("%s: z-fighting between %s and %s, %.2f mm2 near %s" % (light_id, f[0], f[1], f[2] * 1e6, f[3]))
    if fights:
        raise SystemExit("FAILED: %s has %d faces that would z-fight" % (light_id, len(fights)))
    pivot = Vector(info["pivot"])
    id_cap = light_id[:1].upper() + light_id[1:]
    b = finish(body, "light%sBody" % id_cap, tex_body, light_id, "body", Vector((0, 0, 0)), quick)
    h = finish(head, "light%sHead" % id_cap, tex_head, light_id, "head", pivot, quick)
    ln = K.join(lens, "%s_lens" % light_id)
    K.triangulate(ln)
    K.transform_obj(ln, Matrix.Translation(-pivot))
    tris = [K.triangles(b), K.triangles(h), K.triangles(ln)]
    print("%s: %d + %d + %d triangles (body, head, lens) in %.1f s" % (light_id, tris[0], tris[1], tris[2], time.time() - t0))
    prev_dir = os.path.join(OUT, "Previews")
    os.makedirs(prev_dir, exist_ok=True)

    def posed():
        # The head and lens shown at the light's default tilt, on the pivot.
        tilt = math.radians(DEFAULT_TILT[light_id])
        m = Matrix.Translation(pivot) @ Matrix.Rotation(-tilt, 4, "Y")
        h.matrix_world = m
        ln.matrix_world = m
        bpy.context.view_layer.update()

    if quick:
        if render:
            posed()
            preview([b, h, ln], os.path.join(prev_dir, "quick_%s.png" % light_id), DEFAULT_TILT[light_id], pivot)
        return None
    folder = os.path.join(OUT, light_id)
    rec = {"id": light_id, "name": info["name"], "about": info["about"], "kg": info["kg"],
           "pivot_m": [round(v, 4) for v in pivot], "beam_m": info["beam"], "lead_m": [round(v, 4) for v in info["lead"]], "pieces": {}}
    for ob, piece, mats in ((b, "body", True), (h, "head", True)):
        l1 = K.lod(ob, 0.5, ob.name + "_LOD1")
        l2 = K.lod(ob, 0.2, ob.name + "_LOD2")
        K.export_glb([ob], os.path.join(folder, "%s_%s_LOD0.glb" % (light_id, piece)), materials=True)
        K.export_glb([l1], os.path.join(folder, "%s_%s_LOD1.glb" % (light_id, piece)), materials=False)
        K.export_glb([l2], os.path.join(folder, "%s_%s_LOD2.glb" % (light_id, piece)), materials=False)
        lo, hi = bounds([ob])
        rec["pieces"][piece] = {"lod0": "%s/%s_%s_LOD0.glb" % (light_id, light_id, piece), "lod1": "%s/%s_%s_LOD1.glb" % (light_id, light_id, piece),
                                "lod2": "%s/%s_%s_LOD2.glb" % (light_id, light_id, piece), "material": ob.data.materials[0].name if ob.data.materials else "",
                                "texture": tex_body if piece == "body" else tex_head, "images": "light%s%s" % (id_cap, piece.capitalize()),
                                "triangles": [K.triangles(ob), K.triangles(l1), K.triangles(l2)],
                                "bounds_m": {"min": [round(v, 4) for v in lo], "max": [round(v, 4) for v in hi]}}
        bpy.data.objects.remove(l1)
        bpy.data.objects.remove(l2)
    K.export_glb([ln], os.path.join(folder, "%s_lens.glb" % light_id), materials=False)
    lo, hi = bounds([ln])
    rec["pieces"]["lens"] = {"lod0": "%s/%s_lens.glb" % (light_id, light_id), "triangles": [K.triangles(ln)],
                             "bounds_m": {"min": [round(v, 4) for v in lo], "max": [round(v, 4) for v in hi]}}
    lo, hi = bounds([b])
    rec["footprint_m"] = {"min": [round(lo.x, 3), round(lo.y, 3)], "max": [round(hi.x, 3), round(hi.y, 3)]}
    rec["zFighting"] = 0
    if render:
        posed()
        preview([b, h, ln], os.path.join(prev_dir, "%s.png" % light_id), DEFAULT_TILT[light_id], pivot)
    print("%s: done in %.1f s" % (light_id, time.time() - t0))
    return rec


# ---------------------------------------------------------------------------------------------
# The fittings: the 3-pin plug on every light's lead, and the double sockets on the shed's walls

# A 13 A plug's pins (BS 1363, m): the earth 4 x 8 mm and 22.7 long, live and neutral 4 x 6.35 and 17.7 long,
# 22.2 apart, the earth 22.2 above their middle.
PIN_LN, PIN_E, PITCH = 0.0177, 0.0227, 0.0222


def build_plug(M):
    """A black rubber heavy-duty 13 A plug: origin on the middle of its pin face (where it meets a socket's face),
    its pins along +x, the cord out of the bottom. Returns (parts, info)."""
    parts = []
    w, h, d = 0.052, 0.058, 0.030
    parts.append(K.extrude_outline("plugbody", K.rounded_rect(w, h, 0.008), d, M["plugrubber"], plane="YZ", at=(-d / 2, 0, 0), bev=0.003))
    # Grip ribs down its sides.
    for sy in (1, -1):
        for k in range(4):
            parts.append(K.box("rib", (d * 0.62, 0.003, 0.004), at=(-d * 0.5, sy * (w / 2 + 0.0006), -0.012 + k * 0.008), mat=M["plugrubber"], bev=0.0008))
    # The cord grip, the cord stub out of the bottom.
    parts.append(K.lathe("grip", [(0, 0), (0.011, 0), (0.0105, -0.008), (0.0078, -0.022), (0.0068, -0.026), (0, -0.026)], 32, M["plugrubber"]))
    K.place(parts[-1], loc=(-d / 2, 0, -h / 2 + 0.002))
    # A fuse carrier's cap on the back, a screw.
    parts.append(K.box("fusecap", (0.004, 0.016, 0.030), at=(-d - 0.0012, 0, 0.004), mat=M["plugrubber"], bev=0.0012))
    parts.append(K.cyl("screw", 0.0035, 0.002, 20, M["steel"], axis="X", at=(-d - 0.0028, 0, -0.016)))
    # The pins: the earth on top, live and neutral below, sleeved black for half their length.
    zc = -0.004
    parts.append(K.box("earth", (PIN_E, 0.004, 0.008), at=(PIN_E / 2 - 0.0005, 0, zc + PITCH / 2), mat=M["brass"], bev=0.0006))
    for sy in (1, -1):
        parts.append(K.box("pin", (PIN_LN, 0.00635, 0.004), at=(PIN_LN / 2 - 0.0005, sy * PITCH / 2, zc - PITCH / 2), mat=M["brass"], bev=0.0005))
        parts.append(K.box("sleeve", (0.009, 0.0069, 0.0046), at=(0.0045 - 0.0004, sy * PITCH / 2, zc - PITCH / 2), mat=M["insert"], bev=0.0005))
    info = {"cord": [-d / 2, 0.0, -h / 2 - 0.022], "size": [d, w, h]}
    return parts, info


def build_socket(M):
    """A metal-clad double switched socket outlet: origin on the middle of its back (on the wall), its face along
    +x, z up. Returns (parts, info): the outlets' middles on its face, where a plug's pin face goes."""
    parts = []
    bw, bh, bd = 0.146, 0.086, 0.038
    parts.append(K.box("backbox", (bd, bw - 0.004, bh - 0.004), at=(bd / 2, 0, 0), mat=M["galv"], bev=0.003))
    # Knockouts on the top and bottom.
    for sz in (1, -1):
        for sy in (1, -1):
            parts.append(K.cyl("knockout", 0.010, 0.002, 24, M["galv"], at=(bd * 0.5, sy * 0.045, sz * (bh / 2 - 0.0012))))
    pd = 0.005
    px = bd - 0.001 + pd / 2
    parts.append(K.box("plate", (pd, bw, bh), at=(px, 0, 0), mat=M["faceplate"], bev=0.0025))
    front = px + pd / 2
    outlets = []
    for half in (-1, 1):
        hc = half * bw / 4
        oc, swc = hc - 0.008, hc + 0.024
        # The outlet: a black insert, slightly proud, its three slots.
        parts.append(K.box("insert", (0.0024, 0.040, 0.050), at=(front + 0.0009, oc, 0.0), mat=M["insert"], bev=0.0009))
        f2 = front + 0.0021
        zc = -0.004
        parts.append(K.box("slot", (0.0008, 0.0046, 0.0086), at=(f2 + 0.0001, oc, zc + PITCH / 2), mat=M["slot"]))
        for sy in (1, -1):
            parts.append(K.box("slot", (0.0008, 0.0072, 0.0046), at=(f2 + 0.0001, oc + sy * PITCH / 2, zc - PITCH / 2), mat=M["slot"]))
        outlets.append([round(front + 0.0021, 4), round(oc, 4), 0.0])
        # The switch: a white rocker in a bezel, a red flash on its "on" end.
        parts.append(K.box("swbezel", (0.0026, 0.016, 0.026), at=(front + 0.001, swc, 0.004), mat=M["insert"], bev=0.0008))
        parts.append(K.box("rocker", (0.0032, 0.011, 0.020), at=(front + 0.0026, swc, 0.004), mat=M["white"], bev=0.001, rot=(0, 0, 0)))
        parts.append(K.box("flash", (0.0008, 0.006, 0.004), at=(front + 0.0045, swc, 0.0105), mat=M["redplastic"]))
    for sy in (1, -1):
        parts.append(K.lathe("screw", [(0, 0), (0.0042, 0), (0.0036, 0.0016), (0, 0.0022)], 24, M["steel"], axis="X"))
        K.place(parts[-1], loc=(front - 0.0004, sy * (bw / 2 - 0.009), 0))
    info = {"outlets": outlets, "size": [front, bw, bh]}
    return parts, info


FITTINGS = {"plug": (build_plug, 512, "fittingPlug"), "wall_socket": (build_socket, 512, "fittingWallSocket")}


def make_fitting(fid, quick=False, render=True):
    builder, tex, images = FITTINGS[fid]
    K.reset()
    M = materials()
    parts, info = builder(M)
    fights = K.z_fighting(parts)
    for f in {(f[0], f[1]): f for f in fights}.values():
        print("%s: z-fighting between %s and %s, %.2f mm2 near %s" % (fid, f[0], f[1], f[2] * 1e6, f[3]))
    if fights:
        raise SystemExit("FAILED: %s has %d faces that would z-fight" % (fid, len(fights)))
    ob = finish(parts, images, tex, fid, "mesh", Vector((0, 0, 0)), quick)
    prev_dir = os.path.join(OUT, "Previews")
    os.makedirs(prev_dir, exist_ok=True)
    if render:
        # (Shown standing on the preview's floor, then back on its origin.)
        lo, _ = bounds([ob])
        ob.location.z = -lo.z
        bpy.context.view_layer.update()
        preview([ob], os.path.join(prev_dir, "%s.png" % fid), 0.0, Vector((0, 0, 0)), zoom=2.2)
        ob.location.z = 0.0
        bpy.context.view_layer.update()
    if quick:
        return None
    folder = os.path.join(OUT, "fittings")
    os.makedirs(folder, exist_ok=True)
    K.export_glb([ob], os.path.join(folder, "%s.glb" % fid), materials=True)
    lo, hi = bounds([ob])
    rec = {"lod0": "fittings/%s.glb" % fid, "material": ob.data.materials[0].name if ob.data.materials else "", "texture": tex, "images": images,
           "triangles": [K.triangles(ob)], "bounds_m": {"min": [round(v, 4) for v in lo], "max": [round(v, 4) for v in hi]}}
    if "cord" in info:
        rec["cord_m"] = [round(v, 4) for v in info["cord"]]
    if "outlets" in info:
        rec["outlets_m"] = info["outlets"]
    print("%s: %d triangles" % (fid, K.triangles(ob)))
    return rec


# Only for the previews: the game's default tilts are in Data/Lights/lights.json.
DEFAULT_TILT = {"tripod": -15.0, "trolley": -10.0, "under": 80.0}


def main(argv):
    global RES, SAMPLES
    quick = "--quick" in argv
    if quick:
        RES, SAMPLES = (900, 680), 16
    render = "--no-render" not in argv
    ids = [a for a in argv if not a.startswith("--")] or list(LIGHTS) + list(FITTINGS)
    for i in ids:
        if i not in LIGHTS and i not in FITTINGS:
            raise SystemExit("unknown light or fitting %s (have %s)" % (i, ", ".join(list(LIGHTS) + list(FITTINGS))))
    index_path = os.path.join(OUT, "models.json")
    index = json.load(open(index_path)) if os.path.isfile(index_path) else {}
    index.setdefault("lights", {})
    index.setdefault("fittings", {})
    for i in ids:
        if i in FITTINGS:
            rec = make_fitting(i, quick, render)
            if rec:
                index["fittings"][i] = rec
            continue
        rec = make(i, quick, render)
        if rec:
            index["lights"][i] = rec
    if not quick:
        index["about"] = ("Work lights made by Tools/lights/blender_work_lights.py. Blender frame (m): z up, the floor at 0, the beam "
                          "along +x at tilt 0. The head and lens meshes have their origin on the tilt pivot (pivot_m in the body's "
                          "frame); the light shines from beam_m (forward, across, up from the pivot, turned with the head). "
                          "glTF files are y up. Tools/lights/ue_import_lights.py imports them to /Game/Lights.")
        index["lights"] = dict(sorted(index["lights"].items()))
        index["fittings"] = dict(sorted(index["fittings"].items()))
        index["about_fittings"] = ("The fittings: 'plug', the 13 A plug on every light's lead (origin on its pin face, pins along +x; cord_m where "
                                   "the lead goes in), and 'wall_socket', the double socket on the shed's walls (origin on the middle of its back, "
                                   "face along +x; outlets_m the middles of its outlets on its face, where a plug's pin face goes). Each light's "
                                   "lead_m is where its lead leaves it (the game draws the lead from there to its plug).")
        with open(index_path, "w") as f:
            json.dump(index, f, indent=1)
            f.write("\n")


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    main(args)
