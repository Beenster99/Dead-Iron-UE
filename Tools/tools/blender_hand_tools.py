"""Dead Iron UE's hand tools, made in Blender from a script.

The nine tools on the hot bar (Data/Kit/items.json): spanner, screwdriver, jack, multimeter, oilcan
(penetrating oil), pump (foot pump), blaster (sandblaster), primerGun and sprayGun; and the body
filler (filler, for rust holes: in the backpack, put on a key with Tab), and the recovery kit (shovel,
plank and a broken one, tree strap and block, kinetic rope). Each is modelled
at its real size from turned, extruded and bevelled pieces, given procedural materials (worn paint,
chrome, cast aluminium, rubber, printed labels), and baked to one PBR texture set (base colour,
roughness/metallic, normal) so it draws as one mesh and one material. Two decimated LODs go with it.

Run it (Blender 4.2 or later, or the `bpy` module from pip on Python 3.11):

    blender -b --python Tools/tools/blender_hand_tools.py -- [ids...] [--quick] [--no-render]
    python3.11 Tools/tools/blender_hand_tools.py [ids...] [--quick] [--no-render]

With no ids, every tool. --quick renders the procedural look only (no bake, nothing written to
Data). It writes, per tool, Data/Tools/<id>/<id>_LOD0.glb (with its textures), <id>_LOD1.glb and
<id>_LOD2.glb (no textures; the LODs share LOD0's material), Data/Tools/tools.json (sizes, triangle
counts, masses, the grip), Data/Tools/axis_probe.glb (for the importer to measure the glTF frame),
and previews in Data/Tools/Previews/. Tools/tools/ue_import_tools.py brings them into Unreal.

The frame (Blender's, metres): the origin is where a hand holds the tool (the grip), its working end
points +x and its top is +z. A tool that is set down on a bench sits on its flat side; the game
turns it in the hand (Kit/DIKitItem.cpp, ViewOf).
"""
import json
import math
import os
import sys
import time

import bpy
import bmesh  # (after bpy: bpy provides it)
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import toolkit as K  # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(ROOT, "Data", "Tools")
LABELS = os.path.join(OUT, "Labels")
RES, SAMPLES = (1200, 800), 48


# ---------------------------------------------------------------------------------------------
# Materials (made fresh in each tool's scene)

def materials():
    M = {}
    M["chrome"] = K.m_metal("chrome", (0.86, 0.86, 0.87), 0.10, var=0.04, brushed="x", grime=0.25, bump=0.02)
    M["satin"] = K.m_metal("satin", (0.70, 0.70, 0.71), 0.34, var=0.06, grime=0.35, bump=0.05)
    M["steel"] = K.m_metal("steel", (0.62, 0.62, 0.62), 0.38, var=0.08, grime=0.45)
    M["blacksteel"] = K.m_metal("blacksteel", (0.07, 0.07, 0.075), 0.45, var=0.08, grime=0.3)
    M["brass"] = K.m_metal("brass", (0.78, 0.58, 0.25), 0.28, var=0.08, grime=0.5)
    M["alu"] = K.m_metal("alu", (0.80, 0.80, 0.80), 0.30, var=0.06, grime=0.45)
    M["castalu"] = K.m_cast("castalu", (0.62, 0.62, 0.63), 0.48, 1.0, grime=0.5, pits=0.3)
    M["castiron"] = K.m_cast("castiron", (0.22, 0.22, 0.22), 0.6, 0.9, grime=0.4, pits=0.4)
    M["red"] = K.m_paint("red", (0.62, 0.07, 0.05), 0.42, wear=0.7)
    M["black"] = K.m_paint("black", (0.025, 0.025, 0.027), 0.5, wear=0.5, grime=0.3)
    M["blue"] = K.m_paint("blue", (0.08, 0.17, 0.36), 0.45, wear=0.5)
    M["grey"] = K.m_paint("grey", (0.32, 0.34, 0.35), 0.5, wear=0.55)
    M["rubber"] = K.m_rubber("rubber")
    M["yellowrubber"] = K.m_rubber("yellowrubber", (0.75, 0.48, 0.03), 0.75, grime=0.5)
    M["plastic"] = K.m_plastic("plastic", (0.02, 0.02, 0.022), 0.45)
    M["darkgrey"] = K.m_plastic("darkgrey", (0.07, 0.075, 0.08), 0.5, texture=0.15)
    M["redplastic"] = K.m_plastic("redplastic", (0.55, 0.035, 0.02), 0.18, var=0.04, grime=0.4)
    M["amber"] = K.m_plastic("amber", (0.6, 0.28, 0.03), 0.15, var=0.04, grime=0.4)
    M["white"] = K.m_plastic("white", (0.75, 0.75, 0.72), 0.35)
    M["hdpe"] = K.m_plastic("hdpe", (0.68, 0.68, 0.64), 0.55, grime=0.5, texture=0.1)
    M["lcd"] = K.m_flat("lcd", (0.32, 0.36, 0.30), 0.08)
    M["seg"] = K.m_flat("seg", (0.03, 0.035, 0.03), 0.3)
    M["glass"] = K.m_flat("glass", (0.02, 0.02, 0.02), 0.05)
    M["oxide"] = K.m_metal("oxide", (0.10, 0.10, 0.11), 0.5, var=0.1, grime=0.3)
    M["primer"] = K.m_paint("primer", (0.28, 0.08, 0.05), 0.7, wear=0.3, grime=0.3)
    M["hickory"] = K.m_plastic("hickory", (0.46, 0.29, 0.13), 0.62, var=0.22, grime=0.45, texture=0.35, scale=160.0)
    M["polished"] = K.m_metal("polished", (0.80, 0.80, 0.81), 0.16, var=0.05, grime=0.2, scratches=0.8, bump=0.03)
    M["orange"] = K.m_paint("orange", (0.70, 0.22, 0.03), 0.45, wear=0.55)
    M["wrenchred"] = K.m_plastic("wrenchred", (0.66, 0.035, 0.025), 0.32, var=0.05, grime=0.35)
    M["orangeplastic"] = K.m_plastic("orangeplastic", (0.86, 0.26, 0.03), 0.38, var=0.05, grime=0.4)
    M["wrenchlcd"] = K.m_flat("wrenchlcd", (0.56, 0.66, 0.72), 0.12)
    M["timber"] = K.m_plastic("timber", (0.33, 0.22, 0.12), 0.8, var=0.3, grime=0.6, texture=0.45, scale=90.0)
    M["darktimber"] = K.m_plastic("darktimber", (0.16, 0.11, 0.06), 0.85, var=0.3, grime=0.7, texture=0.45, scale=90.0)
    M["hemp"] = K.m_plastic("hemp", (0.55, 0.45, 0.28), 0.9, var=0.15, grime=0.5, texture=0.5, scale=400.0)
    M["webbing"] = K.m_plastic("webbing", (0.85, 0.66, 0.04), 0.7, var=0.08, grime=0.45, texture=0.4, scale=600.0)
    M["ropeorange"] = K.m_plastic("ropeorange", (0.85, 0.3, 0.04), 0.75, var=0.08, grime=0.4, texture=0.5, scale=500.0)
    M["ledlens"] = K.m_flat("ledlens", (0.03, 0.04, 0.035), 0.08)
    M["blueplastic"] = K.m_plastic("blueplastic", (0.05, 0.16, 0.45), 0.25, var=0.04, grime=0.4)
    M["yellowplastic"] = K.m_plastic("yellowplastic", (0.80, 0.55, 0.03), 0.4, var=0.05, grime=0.5)
    M["batterycase"] = K.m_plastic("batterycase", (0.03, 0.03, 0.032), 0.55, var=0.06, grime=0.55, texture=0.1)
    M["lead"] = K.m_metal("lead", (0.42, 0.43, 0.44), 0.55, var=0.12, grime=0.6)
    M["copper"] = K.m_metal("copper", (0.72, 0.38, 0.22), 0.35, var=0.08, grime=0.5)
    M["millscale"] = K.m_metal("millscale", (0.28, 0.29, 0.31), 0.52, var=0.16, grime=0.4, scratches=0.9)
    M["chalk"] = K.m_flat("chalk", (0.82, 0.82, 0.78), 0.9)
    M["lens"] = K.m_flat("lens", (0.55, 0.57, 0.52), 0.05)
    # (D3L) A shop rag's red cotton and where it has wiped oil; cork and fibre gaskets.
    M["ragcloth"] = K.m_plastic("ragcloth", (0.50, 0.07, 0.05), 0.95, var=0.25, grime=0.6, texture=0.6, scale=350.0)
    M["ragoil"] = K.m_plastic("ragoil", (0.10, 0.04, 0.03), 0.45, var=0.2, grime=0.3, texture=0.5, scale=350.0)
    M["cork"] = K.m_plastic("cork", (0.55, 0.36, 0.18), 0.9, var=0.25, grime=0.2, texture=0.7, scale=500.0)
    M["fibre"] = K.m_plastic("fibre", (0.42, 0.40, 0.33), 0.85, var=0.15, grime=0.25, texture=0.5, scale=400.0)
    # (The air impact wrench's green trim, its cast hammer case.)
    M["greenplastic"] = K.m_plastic("greenplastic", (0.10, 0.36, 0.08), 0.35, var=0.05, grime=0.4)
    # (The hand winch's stove-enamelled green casing, its galvanised wire rope.)
    M["winchgreen"] = K.m_paint("winchgreen", (0.12, 0.22, 0.10), 0.45, wear=0.65, grime=0.55)
    M["wirerope"] = K.m_metal("wirerope", (0.55, 0.56, 0.56), 0.42, var=0.12, grime=0.55, scratches=0.3, bump=0.06)
    return M


# ---------------------------------------------------------------------------------------------
# Spanner: a 19 mm combination spanner, 240 mm, chrome vanadium, an I-beam shank.

def build_spanner(M):
    T = 0.0065
    # The shank's outline (top edge out and bottom edge back).
    xs = [i / 20.0 for i in range(21)]
    def w(t):  # half width along the shank (t 0 at the ring, 1 at the open end)
        return 0.0074 + 0.0012 * math.sin(math.pi * t) * 0 + 0.0026 * t ** 3 + 0.004 * (1 - t) ** 4
    x0, x1 = -0.098, 0.096
    top = [(x0 + (x1 - x0) * t, w(t)) for t in xs]
    bot = [(x0 + (x1 - x0) * t, -w(t)) for t in reversed(xs)]
    shank = K.extrude_outline("shank", top + bot, T, M["chrome"])
    ring = K.cyl("ring", 0.0168, 0.0092, 48, M["chrome"], at=(-0.108, 0, 0))
    K.boolean(shank, ring, "UNION")
    head = K.cyl("head", 0.0215, 0.0078, 48, M["chrome"], at=(0.112, 0, 0))
    K.boolean(shank, head, "UNION")
    # The 12-point ring.
    star = []
    for k in range(24):
        a = math.radians(15 * k + 7.5)
        r = 0.0109 if k % 2 == 0 else 0.0099
        star.append((-0.108 + r * math.cos(a), r * math.sin(a)))
    hole = K.extrude_outline("hole", star, 0.03, M["satin"])
    K.boolean(shank, hole)
    # The open jaw, 19 mm across the flats, at 15 degrees.
    jaw = K.box("jaw", (0.05, 0.0191, 0.03), at=(0.025, 0, 0), mat=M["satin"])
    end = K.cyl("jend", 0.00955, 0.03, 32, M["satin"])
    K.boolean(jaw, end, "UNION")
    K.place(jaw, rot=(0, 0, 15))
    K.place(jaw, loc=(0.112 + 0.002, 0, 0))
    K.boolean(shank, jaw)
    # The I-beam recess on both faces.
    for s in (1, -1):
        rec = K.extrude_outline("rec", K.rounded_rect(0.12, 0.0072, 0.0035), 0.0026, M["satin"], at=(-0.012, 0, s * (T / 2 + 0.0001)))
        K.boolean(shank, rec)
    K.bevel(shank, 0.0007, 2, angle=30)
    K.bake_mods(shank)
    K.smooth_by_angle(shank, 32)
    return [shank], {"name": "Spanner", "grip": "the middle of the shank", "lying": "flat", "zoom": 1.25}


# ---------------------------------------------------------------------------------------------
# Torque wrench (the hot bar's "spanner" since 30 Nov 2026, from the person's pictures): a digital
# torque wrench with a 1/2" square drive. A satin ratchet head with an orange direction dial, a chrome
# shaft with a black O-ring, a red housing with a black control panel (a backlit LCD, two strips of
# LEDs, five red buttons C, U, M, up and down, a speaker grille) and a black rubber handle with red
# sides and a red end cap. No maker's name. The LCD is left blank: the game draws the reading and lights
# the LEDs (Workshop/DITorqueWrenchLook), at the sockets this writes into tools.json ("Lcd", "LedL",
# "LedR": their x out of the glass, their z the way the digits stand up, toward the head).

WR_PANEL = (0.085, 0.215, 0.01525)      # the panel's x from, x to, half width (y)
WR_PANEL_TOP = 0.0188
WR_LCD = (0.178, 0.040, 0.020)          # its middle (x), length (x), width (y)
WR_LED_Y = 0.0124
WR_BUTTONS = (("C", 0.099, 0.0), ("U", 0.111, 0.0072), ("M", 0.111, -0.0072),
              ("down", 0.124, 0.0072), ("up", 0.124, -0.0072))


def wrench_panel_art():
    """The control panel's print (black, the buttons' red tops and letters, the speaker grille). u runs
    across the panel from her left (+y) to right, v along it from the handle end (as you read it, holding
    her by the handle)."""
    x0, x1, hw = WR_PANEL
    w, h = 2 * hw, x1 - x0
    uv = lambda x, y: (hw - y, x - x0)
    wht, red, grey = (0.92, 0.92, 0.9), (0.62, 0.035, 0.025), (0.16, 0.16, 0.17)
    items = [("rect", (0, 0, w, h), (0.018, 0.018, 0.02))]
    for (name, x, y) in WR_BUTTONS:
        u, v = uv(x, y)
        items.append(("disc", (u, v), 0.0046, red))
        if name in ("up", "down"):
            # A chevron: two strokes from its point (v up for "up", down for "down").
            s = 1 if name == "up" else -1
            tip = (u, v + s * 0.0016)
            for side in (1, -1):
                ang = math.degrees(math.atan2(-s * 0.0028, side * 0.0024))
                items.append(("tick", tip, 0.0, 0.0037, ang, 0.0010, wht))
        else:
            items.append(("text", name, (u, v), 0.0052, wht, True))
    # The speaker grille: a round of short slots.
    gu, gv = uv(0.141, -0.0055)
    for k in range(5):
        items.append(("rect", (gu - 0.0032, gv - 0.0022 + k * 0.0011, gu + 0.0032, gv - 0.0022 + k * 0.0011 + 0.0005), grey))
    # A thin rule round the glass.
    lu, lv = uv(WR_LCD[0], 0.0)
    L, W = WR_LCD[1], WR_LCD[2]
    for (a, b, c, d) in ((lu - W / 2 - 0.0012, lv - L / 2 - 0.0012, lu + W / 2 + 0.0012, lv - L / 2 - 0.0008),
                         (lu - W / 2 - 0.0012, lv + L / 2 + 0.0008, lu + W / 2 + 0.0012, lv + L / 2 + 0.0012)):
        items.append(("rect", (a, b, c, d), grey))
    return items, w, h


def build_torque_wrench(M):
    parts = []
    superell = lambda n: (lambda t, h, r: r / (abs(math.cos(t)) ** n + abs(math.sin(t)) ** n) ** (1.0 / n))
    # The handle: black rubber, a squarish round, red down both sides, a red end cap.
    hp = [(0, -0.104), (0.0175, -0.104), (0.0188, -0.098), (0.019, -0.04), (0.0186, 0.02), (0.0182, 0.06), (0.0178, 0.075), (0, 0.075)]
    grip = K.lathe("grip", hp, 64, M["rubber"], axis="X", rfunc=superell(2.6), smooth=40)
    K.paint_faces(grip, M["wrenchred"], lambda c: abs(c.z) < 0.0042 and abs(c.y) > 0.012)
    cap = K.lathe("cap", [(0, -0.1145), (0.0150, -0.1145), (0.0186, -0.1125), (0.0198, -0.108), (0.0198, -0.100), (0.0185, -0.097), (0, -0.097)], 64,
                  M["wrenchred"], axis="X", rfunc=superell(2.6), smooth=40)
    K.paint_faces(cap, M["rubber"], lambda c: c.x < -0.1140)
    parts += [grip, cap]
    # The red housing, the panel's pocket cut out of its top.
    bp = [(0, 0.052), (0.0196, 0.052), (0.0214, 0.055), (0.0219, 0.070), (0.0210, 0.074), (0.0236, 0.082), (0.0255, 0.094),
          (0.0256, 0.205), (0.0238, 0.222), (0.0172, 0.243), (0.0122, 0.257), (0, 0.258)]
    body = K.lathe("body", bp, 72, M["wrenchred"], axis="X", rfunc=superell(2.4), smooth=40)
    x0, x1, hw = WR_PANEL
    pocket = K.extrude_outline("pocket", K.rounded_rect(x1 - x0 + 0.004, 2 * hw + 0.0015, 0.006, cx=(x0 + x1) / 2), 0.03, M["wrenchred"],
                               at=(0, 0, 0.0175 + 0.015))
    K.boolean(body, pocket)
    K.smooth_by_angle(body, 40)
    parts.append(body)
    # The panel, 1.1 mm under the pocket's rim, and its glass let into it.
    panel = K.extrude_outline("panel", K.rounded_rect(x1 - x0, 2 * hw, 0.005, cx=(x0 + x1) / 2), 0.004, M["plastic"],
                              at=(0, 0, WR_PANEL_TOP - 0.002), bev=0.0004)
    lx, L, W = WR_LCD
    win = K.extrude_outline("win", K.rounded_rect(L + 0.0006, W + 0.0006, 0.002, cx=lx), 0.004, M["plastic"], at=(0, 0, WR_PANEL_TOP - 0.0007 + 0.002))
    K.boolean(panel, win)
    glass = K.extrude_outline("lcd", K.rounded_rect(L, W, 0.0018, cx=lx), 0.0016, M["wrenchlcd"], at=(0, 0, WR_PANEL_TOP - 0.0004 - 0.0008))
    art, aw, ah = wrench_panel_art()
    img = K.label_image("wrench_panel", 360, int(360 * ah / aw), aw, ah, (0.018, 0.018, 0.02), art, os.path.join(LABELS, "wrench_panel.png"))
    face = K.m_image("wrenchface", img, "Label", rough=0.45, scuffs=0.06)
    on_top = lambda c: c.z > WR_PANEL_TOP - 0.0002
    K.paint_faces(panel, face, on_top)
    K.uv_planar(panel, "Label", (x0, hw, 0), (0, -1, 0), (1, 0, 0), aw, ah, on_top)
    parts += [panel, glass]
    # The buttons: red domes, their tops printed.
    for (name, x, y) in WR_BUTTONS:
        top = WR_PANEL_TOP + 0.0019
        b = K.lathe("btn", [(0, top), (0.0030, top - 0.0002), (0.0040, top - 0.0008), (0.0043, top - 0.0016), (0.0043, WR_PANEL_TOP - 0.001),
                            (0, WR_PANEL_TOP - 0.001)], 32, M["wrenchred"], smooth=50)
        K.place(b, loc=(x, y, 0))
        btop = lambda c, t=top: c.z > t - 0.0009
        K.paint_faces(b, face, btop)
        K.uv_planar(b, "Label", (x0, hw, 0), (0, -1, 0), (1, 0, 0), aw, ah, btop)
        parts.append(b)
    # Two strips of four LEDs beside the glass, dark until the game lights them.
    for s in (1, -1):
        for k in range(4):
            parts.append(K.box("led", (0.0042, 0.0016, 0.0008), at=(lx - 0.0135 + k * 0.009, s * WR_LED_Y, WR_PANEL_TOP), mat=M["ledlens"], bev=0.0002))
    # The chrome shaft, a black O-ring and the neck into the head.
    parts.append(K.cyl("shaft", 0.0095, 0.111, 64, M["chrome"], axis="X", at=(0.3005, 0, 0)))
    parts.append(K.tube_ring("oring", 0.0106, 0.0090, 0.0026, 48, M["rubber"], axis="X", at=(0.3485, 0, 0)))
    neck = K.lathe("neck", [(0, 0.3515), (0.0099, 0.3515), (0.0108, 0.3555), (0.0108, 0.3655), (0.0094, 0.370), (0.0089, 0.3845), (0, 0.386)], 64,
                   M["satin"], axis="X", smooth=40)
    parts.append(neck)
    # The ratchet head: a flat teardrop, the dial on top, the square drive under.
    hx = 0.408
    outline = [(hx + 0.021 * math.cos(math.radians(a)), 0.021 * math.sin(math.radians(a))) for a in range(-118, 119, 6)]
    outline += [(0.380, 0.0125), (0.380, -0.0125)]
    head = K.extrude_outline("head", outline, 0.019, M["satin"], bev=0.0018, segs=3)
    parts.append(head)
    knurl = lambda t, h, r: r * (1.0 - 0.07 * max(0.0, math.cos(16 * t)) ** 2) if h < 0.0138 else r
    dial = K.lathe("dial", [(0, 0.009), (0.0128, 0.009), (0.0128, 0.0132), (0.0122, 0.0142), (0.0070, 0.0146), (0, 0.0146)], 96,
                   M["orangeplastic"], rfunc=knurl, smooth=40)
    K.place(dial, loc=(hx, 0, 0))
    hub = K.lathe("hub", [(0, 0.0140), (0.0048, 0.0140), (0.0046, 0.0156), (0.0036, 0.0161), (0, 0.0162)], 48, M["orangeplastic"], smooth=50)
    K.place(hub, loc=(hx, 0, 0))
    boss = K.cyl("boss", 0.0105, 0.0032, 64, M["satin"], at=(hx, 0, -0.0106), chamfer=0.0005)
    drive = K.box("drive", (0.0127, 0.0127, 0.0115), at=(hx, 0, -0.0172), mat=M["satin"], bev=0.0009)
    ball = K.lathe("ball", [(0, -0.0019), (0.0012, -0.0012), (0.0016, 0), (0.0012, 0.0012), (0, 0.0019)], 16, M["chrome"], axis="Y")
    K.place(ball, loc=(hx, 0.0063, -0.0185))
    parts += [dial, hub, boss, drive, ball]
    # Where the game draws on her: the glass (just over it) and the two LED strips.
    sockets = {
        "Lcd": {"at": [lx, 0.0, round(WR_PANEL_TOP - 0.0004 + 0.0003, 5)], "x": [0, 0, 1], "z": [1, 0, 0]},
        "LedL": {"at": [lx, WR_LED_Y, round(WR_PANEL_TOP + 0.0006, 5)], "x": [0, 0, 1], "z": [1, 0, 0]},
        "LedR": {"at": [lx, -WR_LED_Y, round(WR_PANEL_TOP + 0.0006, 5)], "x": [0, 0, 1], "z": [1, 0, 0]},
    }
    return parts, {"name": "Torque wrench", "grip": "the rubber handle", "lying": "on its side", "zoom": 1.15, "sockets": sockets}


# ---------------------------------------------------------------------------------------------
# Screwdriver: a 6 mm flat blade, 150 mm shaft, a fluted cellulose handle with a black rubber grip.

def build_screwdriver(M):
    # Handle along +x: its back end at -0.062, the ferrule at +0.038.
    prof = [(0, -0.062), (0.0085, -0.0617), (0.0125, -0.0598), (0.0146, -0.0565), (0.0154, -0.050),
            (0.0156, -0.03), (0.0152, -0.005), (0.0143, 0.015), (0.0128, 0.028), (0.0108, 0.034),
            (0.0094, 0.038), (0, 0.038)]
    def flutes(t, h, r):
        if h < -0.054 or h > 0.03:
            return r
        f = 0.5 + 0.5 * math.cos(6 * t)
        s = min(1.0, (h + 0.054) / 0.008, (0.03 - h) / 0.01)
        return r * (1.0 - 0.10 * s * f ** 3)
    handle = K.lathe("handle", prof, 96, M["redplastic"], axis="X", rfunc=flutes, smooth=40)
    # The soft grip: black rubber over the back two thirds of the flutes (a separate shell, a touch
    # proud of the handle so no faces share a plane).
    grip_prof = [(0.0, -0.0415), (0.0153, -0.0415), (0.0159, -0.040), (0.0160, -0.020), (0.0157, -0.004), (0.0151, -0.0025), (0, -0.0025)]
    def ribs(t, h, r):
        f = 0.5 + 0.5 * math.cos(6 * t + math.pi / 6)
        return r * (1.0 - 0.09 * f ** 2) + 0.0003 * math.cos(h * 2000.0)
    grip = K.lathe("grip", grip_prof, 96, M["rubber"], axis="X", rfunc=ribs, smooth=50)
    cap = K.lathe("cap", [(0, -0.0627), (0.0075, -0.0625), (0.0098, -0.0612), (0.0104, -0.0596), (0, -0.0596)], 48, M["plastic"], axis="X")
    bolster = K.lathe("bolster", [(0, 0.037), (0.0052, 0.037), (0.0052, 0.046), (0.0036, 0.049), (0, 0.049)], 6, M["chrome"], axis="X", smooth=None)
    K.flat(bolster)
    shaft = K.lathe("shaft", [(0, 0.048), (0.0031, 0.048), (0.0031, 0.170), (0.0031, 0.182), (0.0031, 0.1935), (0.0031, 0.196), (0, 0.196)], 32, M["chrome"], axis="X")
    # Forge the tip flat: 6 mm wide, 0.9 mm thick at the edge.
    def forge(v):
        x = v.x
        if x <= 0.172:
            return v
        t = min(1.0, (x - 0.172) / 0.022)
        e = t * t * (3 - 2 * t)
        wy = 0.0031 + (0.0030 - 0.0031) * e
        tz = 0.0031 + (0.00045 - 0.0031) * e
        v.y = v.y / 0.0031 * wy
        v.z = v.z / 0.0031 * tz
        return v
    # More rings near the tip so it can be forged smoothly.
    bm = bmesh.new()
    bm.from_mesh(shaft.data)
    edges = [e for e in bm.edges if abs(e.verts[0].co.x - e.verts[1].co.x) > 0.005 and min(e.verts[0].co.x, e.verts[1].co.x) > 0.169]
    bmesh.ops.subdivide_edges(bm, edges=edges, cuts=10, use_grid_fill=True)
    bm.to_mesh(shaft.data)
    bm.free()
    K.deform(shaft, forge)
    K.smooth_by_angle(shaft, 40)
    K.paint_faces(shaft, M["oxide"], lambda c: c.x > 0.183)
    return [handle, grip, cap, bolster, shaft], {"name": "Screwdriver", "grip": "the handle", "lying": "on its side", "zoom": 1.4}


# ---------------------------------------------------------------------------------------------
# Penetrating oil: a 400 ml aerosol, printed label, red actuator, a straw clipped to the side.

def oil_label():
    w, h = 0.2105, 0.13
    red, yel, blk, cream = (0.55, 0.04, 0.02), (0.95, 0.70, 0.08), (0.03, 0.03, 0.03), (0.92, 0.88, 0.76)
    items = [("rect", (0, 0, w, h), red),
             ("rect", (0, 0.074, w, 0.104), yel),
             ("rect", (0, 0.071, w, 0.074), blk), ("rect", (0, 0.104, w, 0.107), blk),
             ("text", "KINTYRE", (w * 0.27, 0.118), 0.011, cream, True),
             ("text", "PENETRATING OIL", (w * 0.27, 0.089), 0.0092, blk, True),
             ("text", "FREES RUSTED NUTS, BOLTS", (w * 0.27, 0.060), 0.0062, cream, False),
             ("text", "HINGES & SEIZED PARTS", (w * 0.27, 0.051), 0.0062, cream, False),
             ("text", "400 ml", (w * 0.27, 0.024), 0.008, cream, True),
             ("text", "Shake well. Spray, wait 5 minutes,", (w * 0.77, 0.060), 0.0045, cream, False),
             ("text", "then work the part free.", (w * 0.77, 0.053), 0.0045, cream, False),
             ("text", "Extremely flammable aerosol.", (w * 0.77, 0.040), 0.0042, cream, False),
             ("text", "Keep from heat and naked flame.", (w * 0.77, 0.034), 0.0042, cream, False),
             ("rect", (w * 0.69, 0.012, w * 0.85, 0.026), cream)]
    for k in range(18):
        items.append(("rect", (w * 0.695 + k * w * 0.0085, 0.014, w * 0.695 + k * w * 0.0085 + w * (0.003 if k % 3 else 0.005), 0.024), blk))
    return K.label_image("oil_label", 2048, 1264, w, h, red, items, os.path.join(LABELS, "oil_label.png")), w, h


def build_oilcan(M, label=None, cap=None, info=None, shoulder=None):
    R = 0.0335
    body_lo, body_hi = -0.095, 0.075
    img, lw, lh = (label or oil_label)()
    mat_label = K.m_image("label", img, "Label", rough=0.32, metal=0.0)
    cap = M[cap or "redplastic"]
    # The can: a rolled bottom, the straight body, the shoulder dome, the valve cup.
    prof = [(0, -0.089), (0.026, -0.090), (0.031, -0.0975), (0.0335, -0.0968), (R, -0.094),
            (R, -0.08), (R, 0.06), (R, 0.075), (0.0334, 0.077), (0.0328, 0.0795), (0.031, 0.084), (0.027, 0.090),
            (0.021, 0.0945), (0.0145, 0.0972), (0.0132, 0.0985), (0.0134, 0.1005), (0.0118, 0.1012), (0.0118, 0.0995), (0, 0.0995)]
    can = K.lathe("can", prof, 96, M["satin"], smooth=30)
    K.paint_faces(can, mat_label, lambda c: -0.0805 < c.z < 0.0605 and math.hypot(c.x, c.y) > R - 0.001)
    K.paint_faces(can, M[shoulder] if shoulder else (M["red"] if cap is M["redplastic"] else M["blue"]), lambda c: 0.0605 <= c.z < 0.0985 and math.hypot(c.x, c.y) > 0.012)
    K.uv_cylindrical(can, "Label", -0.0805 + 0.0, -0.0805 + lh * (0.1405 / 0.13), lambda c: -0.0805 < c.z < 0.0605 and math.hypot(c.x, c.y) > R - 0.001, a0=0.0)
    # The valve stem and the actuator (a red button with its spout pointing +x).
    stem = K.cyl("stem", 0.0018, 0.008, 16, M["white"], at=(0, 0, 0.103))
    act_prof = [(0, 0.1035), (0.0105, 0.1035), (0.011, 0.105), (0.0112, 0.114), (0.0105, 0.1165), (0.007, 0.118), (0, 0.1182)]
    def finger(t, h, r):
        return r
    act = K.lathe("actuator", act_prof, 48, cap)
    dip = K.lathe("dip", [(0, 0.1155), (0.0075, 0.1155), (0.0075, 0.125), (0, 0.125)], 32, cap)
    K.place(dip, loc=(-0.003, 0, 0.0015))
    K.boolean(act, dip)
    spout = K.cyl("spout", 0.0026, 0.010, 16, cap, axis="X", at=(0.0125, 0, 0.1095))
    straw_hole = K.cyl("strawhole", 0.0011, 0.03, 12, cap, axis="X", at=(0.016, 0, 0.1095))
    K.boolean(spout, straw_hole)
    # The straw, in the spout as if just used, and a clip round the can holding a spare.
    straw = K.cyl("straw", 0.001, 0.10, 12, cap, axis="X", at=(0.066, 0, 0.1095))
    band = K.tube_ring("band", R + 0.0016, R + 0.0002, 0.006, 96, M["white"], at=(0, 0, 0.068))
    clip = K.box("clip", (0.004, 0.006, 0.010), at=(0, R + 0.0035, 0.068), mat=M["white"], bev=0.0008)
    spare = K.cyl("spare", 0.001, 0.105, 12, cap, at=(0, R + 0.0046, 0.020))
    objs = [can, stem, act, spout, straw, band, clip, spare]
    for o in objs:
        K.place(o, loc=(0, 0, -0.005))
    # The end of the straw, where the spray leaves it (Kit/DIOilSquirt draws the jet from this socket).
    sockets = {"Nozzle": {"at": [0.116, 0.0, 0.1045], "x": [1, 0, 0], "z": [0, 0, 1]}}
    return objs, info or {"name": "Penetrating oil", "grip": "the middle of the can", "lying": "on its side", "upright": True, "sockets": sockets}


# ---------------------------------------------------------------------------------------------
# Multimeter: a digital meter in a yellow rubber holster, lying face up (its display end +x), its
# test leads plugged in and the probes clipped down its sides.

def meter_face(w, h):
    """The printed face: range marks round the dial, the sockets' names, the maker's line. The label's
    u runs along the meter's -y (left to right as you read it) and v along +x (bottom to top)."""
    wht, yel, red, grey = (0.88, 0.88, 0.85), (0.95, 0.72, 0.1), (0.8, 0.1, 0.06), (0.45, 0.46, 0.47)
    cx, cy = w / 2, 0.0745  # the dial's centre on the label (v from the panel's bottom edge)
    items = [("rect", (0, 0, w, h), (0.07, 0.075, 0.08))]
    marks = [("OFF", 90), ("V~", 55), ("V=", 25), ("mV", 0), ("Ω", -25), ("•))", -50), ("A", -75), ("mA", -100),
             ("µA", -125), ("Hz", 145), ("°C", 120)]
    for name, a in marks:
        ang = a
        items.append(("tick", (cx, cy), 0.0255, 0.0285, ang, 0.0009, wht))
        r = 0.0335
        items.append(("text", name, (cx + r * math.cos(math.radians(ang)), cy + r * math.sin(math.radians(ang))), 0.0042, yel if name in ("V~", "V=", "Ω") else wht, True))
    items += [("ring", (cx, cy), 0.0244, 0.0250, grey),
              ("text", "KINTYRE  DM-62", (cx, 0.134), 0.0052, wht, True),
              ("text", "AUTO RANGE  600V CAT III", (cx, 0.127), 0.0028, grey, False),
              ("text", "HOLD", (cx + 0.018, 0.1035), 0.0026, wht, False),
              ("text", "RANGE", (cx - 0.018, 0.1035), 0.0026, wht, False)]
    # The sockets' names (under them, at v 0.006).
    for (u, name, col) in ((w / 2 - 0.027, "10A", red), (w / 2 - 0.009, "mA µA", red), (w / 2 + 0.009, "COM", wht), (w / 2 + 0.027, "VΩ", red)):
        items.append(("text", name, (u, 0.0055), 0.0028, col, True))
    items.append(("rect", (0.004, 0.0185, w - 0.004, 0.0192), grey))
    return items


def build_multimeter(M):
    L, W, H = 0.178, 0.088, 0.042   # along x, y, z
    top = H / 2
    holster = K.extrude_outline("holster", K.rounded_rect(L, W, 0.013), H, M["yellowrubber"], bev=0.005, segs=3)
    # The face recess (2.6 mm deep) and a thumb notch at each side.
    rec = K.extrude_outline("rec", K.rounded_rect(L - 0.016, W - 0.014, 0.008), 0.02, M["yellowrubber"], at=(0, 0, top - 0.0026 + 0.01))
    K.boolean(holster, rec)
    for s in (1, -1):
        notch = K.cyl("notch", 0.012, 0.03, 32, M["yellowrubber"], axis="Z", at=(0.01, s * (W / 2 + 0.006), top))
        K.boolean(holster, notch)
    K.smooth_by_angle(holster, 40)
    # The meter's face, standing 1.2 mm proud of the recess floor (it sits in the holster); its display
    # window is 0.8 mm deep, so the glass stays 0.4 mm over the holster.
    pz = top - 0.0026 + 0.0012
    pw, pl = W - 0.016, L - 0.018
    panel = K.extrude_outline("panel", K.rounded_rect(pl, pw, 0.007), 0.012, M["darkgrey"], at=(0, 0, pz - 0.006), bev=0.0006)
    win = K.extrude_outline("win", K.rounded_rect(0.033, 0.064, 0.002), 0.01, M["lcd"], at=(0.052, 0, pz + 0.005 - 0.0008))
    K.boolean(panel, win)
    # The printed face on the panel's top.
    img = K.label_image("meter_face", 1024, 1792, pw, pl, (0.07, 0.075, 0.08), meter_face(pw, pl), os.path.join(LABELS, "meter_face.png"))
    face = K.m_image("face", img, "Label", rough=0.5)
    on_top = lambda c: c.z > pz - 0.0002
    K.paint_faces(panel, face, on_top)
    K.uv_planar(panel, "Label", (-pl / 2, pw / 2, 0), (0, -1, 0), (1, 0, 0), pw, pl, on_top)
    # (Its reading is drawn live by the game on the "Lcd" socket, just over the glass: Fix/UDIFixHands. It
    # was "12.6 V" in seven segments baked into the model until 1 Dec 2026, which read the same whatever
    # the meter was on: the person, "the meter seems to show 12.6 v all the time and doesnt respond".)
    segs = []
    # The rotary switch with its pointer, and two buttons.
    dz = pz + 0.0001
    def knurl(t, h, r):
        return r * (1 - 0.035 * (0.5 + 0.5 * math.cos(24 * t))) if h < dz + 0.008 else r
    dial = K.lathe("dial", [(0, dz - 0.003), (0.0215, dz - 0.003), (0.0215, dz + 0.0075), (0.0205, dz + 0.0088), (0.016, dz + 0.0092), (0, dz + 0.0092)], 96, M["plastic"], rfunc=knurl, smooth=40)
    K.place(dial, loc=(-0.0155, 0, 0))
    bar = K.box("bar", (0.036, 0.007, 0.007), at=(-0.0155, 0, dz + 0.011), mat=M["plastic"], bev=0.0015)
    stripe = K.box("stripe", (0.012, 0.0018, 0.0006), at=(-0.0155 + 0.011, 0, dz + 0.0144), mat=M["white"])
    K.place(bar, loc=(0.0155, 0, 0)); K.place(bar, rot=(0, 0, 90 - 25)); K.place(bar, loc=(-0.0155, 0, 0))
    K.place(stripe, loc=(0.0155, 0, 0)); K.place(stripe, rot=(0, 0, 90 - 25)); K.place(stripe, loc=(-0.0155, 0, 0))
    btns = [K.box("btn", (0.006, 0.011, 0.004), at=(0.0205, y, dz + 0.0015), mat=m, bev=0.0012) for (y, m) in ((0.018, M["yellowrubber"]), (-0.018, M["blue"]))]
    # The four sockets, and the two leads plugged into COM and VΩ.
    parts = [holster, panel, dial, bar, stripe] + segs + btns
    sx = -L / 2 + 0.0095 + 0.0185 - 0.007
    sockets = ((-0.027, M["redplastic"]), (-0.009, M["redplastic"]), (0.009, M["plastic"]), (0.027, M["redplastic"]))
    for (y, m) in sockets:
        parts.append(K.lathe("sock", [(0.0022, dz + 0.0015), (0.0046, dz + 0.0015), (0.0046, dz + 0.0032), (0.0040, dz + 0.0038), (0.0022, dz + 0.0038), (0.0016, dz - 0.004), (0, dz - 0.004)], 32, m))
        K.place(parts[-1], loc=(sx, -y, 0))
    leads = []
    for (y, m, side) in ((-0.009, M["plastic"], 1), (-0.027, M["redplastic"], -1)):
        # (y here is +: COM at -0.009 on the label is +0.009 in y; VΩ at +0.027 on the label is -0.027.)
        py = -y
        plug = K.lathe("plug", [(0.0028, dz + 0.0005), (0.0039, dz + 0.0045), (0.0040, dz + 0.020), (0.0026, dz + 0.026), (0.0019, dz + 0.031), (0, dz + 0.031)], 32, m)
        K.place(plug, loc=(sx, py, 0))
        cable_col = m
        side_y = side * (W / 2 + 0.0055)
        cable = K.pipe("cable", [(sx, py, dz + 0.029), (sx - 0.006, py, dz + 0.038), (-L / 2 - 0.012, py * 0.6 + side_y * 0.4, dz + 0.02),
                                 (-L / 2 - 0.016, side_y, -0.002), (-L / 2 + 0.004, side_y, -0.004)], 0.0019, cable_col, res=8)
        probe = K.lathe("probe", [(0.0019, -0.088), (0.0032, -0.083), (0.0036, -0.060), (0.0042, -0.010), (0.0048, -0.004),
                                  (0.0068, -0.002), (0.0068, 0.001), (0.0036, 0.004), (0.0032, 0.016), (0.0012, 0.019), (0.0006, 0.032), (0, 0.034)], 32, m, axis="X")
        K.paint_faces(probe, M["chrome"], lambda c: c.x > 0.0175)
        K.place(probe, loc=(0.0, 0, 0))
        K.place(probe, loc=(-L / 2 + 0.092, side_y, -0.004))
        clipa = K.box("clip", (0.008, 0.007, 0.012), at=(-0.03, side * (W / 2 + 0.002), -0.004), mat=M["yellowrubber"], bev=0.002)
        clipb = K.box("clip", (0.008, 0.007, 0.012), at=(0.05, side * (W / 2 + 0.002), -0.004), mat=M["yellowrubber"], bev=0.002)
        leads += [plug, cable, probe, clipa, clipb]
    # The glass's middle, 0.2 mm over it: x out of the glass, z the digits' up (the meter's +x).
    sockets = {"Lcd": {"at": [0.052, 0.0, round(pz - 0.0008 + 0.0002, 5)], "x": [0, 0, 1], "z": [1, 0, 0]}}
    return parts + leads, {"name": "Multimeter", "grip": "the middle of the meter", "lying": "face up", "sockets": sockets}


# ---------------------------------------------------------------------------------------------
# Guns: the sandblaster, the primer gun and the spray gun share a pistol body (a cast head on a
# raked handle, a two-finger trigger, adjusters at the back, an air fitting under the handle).

def gun(M, body, front, feed):
    parts = []
    hz = 0.078  # the barrel's height above the grip
    # The handle: a side outline extruded across, rounded hard.
    hp = [(0.019, 0.064), (0.012, 0.03), (0.004, -0.02), (-0.004, -0.058), (-0.012, -0.066), (-0.034, -0.066), (-0.04, -0.058),
          (-0.031, -0.02), (-0.024, 0.03), (-0.026, 0.064)]
    handle = K.extrude_outline("handle", hp, 0.027, body, plane="XZ", bev=0.0095, segs=4)
    parts.append(handle)
    # The head: a turned barrel with a boss over and under it.
    head = K.lathe("head", [(0, -0.056), (0.0105, -0.056), (0.0155, -0.052), (0.0178, -0.044), (0.0182, -0.02), (0.0182, 0.02),
                            (0.0172, 0.032), (0.0152, 0.038), (0, 0.038)], 64, body, axis="X")
    K.place(head, loc=(0, 0, hz))
    parts.append(head)
    neck = K.box("neck", (0.034, 0.024, 0.03), at=(-0.004, 0, hz - 0.016), mat=body, bev=0.006, segs=3)
    parts.append(neck)
    # The front: an air cap with horns (spray guns) or a long nozzle (the blaster).
    if front == "aircap":
        def knurl(t, h, r):
            return r * (1 - 0.03 * (0.5 + 0.5 * math.cos(40 * t))) if 0.0395 < h < 0.0485 else r
        ring = K.lathe("ring", [(0, 0.037), (0.0186, 0.037), (0.0198, 0.039), (0.0198, 0.048), (0.0185, 0.0495), (0.0, 0.0495)], 80, M["chrome"], axis="X", rfunc=knurl)
        cap = K.lathe("cap", [(0, 0.049), (0.0168, 0.049), (0.0165, 0.053), (0.0135, 0.0575), (0.0075, 0.0605), (0.0034, 0.0612), (0.0026, 0.0605), (0, 0.0605)], 64, M["chrome"], axis="X")
        for o in (ring, cap):
            K.place(o, loc=(0, 0, hz))
        parts += [ring, cap]
        for s in (1, -1):
            horn = K.extrude_outline("horn", [(0.050, 0.009), (0.060, 0.012), (0.067, 0.0145), (0.067, 0.0225), (0.062, 0.0235), (0.052, 0.018)], 0.008, M["chrome"], plane="XZ", bev=0.0018)
            if s < 0:
                K.place(horn, scale=(1, 1, -1))
                K.flat(horn)
                bm = bmesh.new(); bm.from_mesh(horn.data); bmesh.ops.reverse_faces(bm, faces=bm.faces); bm.to_mesh(horn.data); bm.free()
                K.smooth_by_angle(horn, 35)
            K.place(horn, loc=(0, 0, hz))
            parts.append(horn)
    else:
        nut = K.lathe("nut", [(0, 0.037), (0.016, 0.037), (0.016, 0.050), (0.012, 0.054), (0, 0.054)], 6, M["steel"], axis="X", smooth=None)
        K.flat(nut)
        tube = K.lathe("nozzle", [(0, 0.053), (0.0085, 0.053), (0.0075, 0.06), (0.0068, 0.112), (0.0074, 0.113), (0.0074, 0.128), (0.0044, 0.131), (0.0030, 0.131), (0, 0.128)], 48, M["steel"], axis="X")
        K.paint_faces(tube, M["white"], lambda c: c.x > 0.1125)
        for o in (nut, tube):
            K.place(o, loc=(0, 0, hz))
        parts += [nut, tube]
    # The back: the needle (flow) knob with its lock nut, and the fan knob on top.
    def knurl2(t, h, r):
        return r * (1 - 0.05 * (0.5 + 0.5 * math.cos(30 * t))) if h < -0.064 else r
    lock = K.lathe("lock", [(0, -0.057), (0.0105, -0.057), (0.0105, -0.0625), (0, -0.0625)], 6, M["chrome"], axis="X", smooth=None)
    K.flat(lock)
    knob = K.lathe("knob", [(0, -0.062), (0.0115, -0.062), (0.0122, -0.064), (0.0122, -0.078), (0.011, -0.081), (0.006, -0.0825), (0, -0.0825)], 64, M["blue"] if feed == "gravity" else M["chrome"], axis="X", rfunc=knurl2)
    for o in (lock, knob):
        K.place(o, loc=(0, 0, hz))
    parts += [lock, knob]
    if front == "aircap":
        stem = K.cyl("fanstem", 0.004, 0.022, 24, M["chrome"], at=(0, 0, 0.011))
        fan = K.lathe("fan", [(0, 0.020), (0.0085, 0.020), (0.0092, 0.022), (0.0092, 0.031), (0.008, 0.0335), (0, 0.0335)], 48, M["chrome"], rfunc=lambda t, h, r: r * (1 - 0.05 * (0.5 + 0.5 * math.cos(24 * t))) if h < 0.031 else r)
        for o in (stem, fan):
            K.place(o, rot=(0, -50, 0))
            K.place(o, loc=(-0.040, 0, hz + 0.008))
        parts += [stem, fan]
    # The trigger, pivoted at the head's front and hanging in front of the handle.
    tp = [(0.024, hz - 0.006), (0.034, hz - 0.006), (0.039, hz - 0.03), (0.041, 0.012), (0.044, -0.012), (0.046, -0.022),
          (0.040, -0.026), (0.035, -0.012), (0.032, 0.012), (0.029, hz - 0.03)]
    trig = K.extrude_outline("trigger", tp, 0.016, M["chrome"], plane="XZ", bev=0.0022, segs=3)
    pin = K.cyl("pin", 0.0028, 0.022, 24, M["steel"], axis="Y", at=(0.029, 0, hz - 0.009))
    valve = K.cyl("valve", 0.0026, 0.016, 24, M["chrome"], axis="X", at=(0.024, 0, hz - 0.025))
    parts += [trig, pin, valve]
    # Under the handle: the air adjuster and a quick-release plug.
    base = Vector((-0.022, 0, -0.066))
    adj = K.lathe("airadj", [(0, 0.0), (0.0095, 0.0), (0.0095, -0.009), (0.0075, -0.012), (0, -0.012)], 48, M["chrome"])
    fit = K.lathe("fitting", [(0, -0.011), (0.0062, -0.011), (0.0062, -0.020), (0, -0.020)], 6, M["brass"], smooth=None)
    K.flat(fit)
    plug = K.lathe("plug", [(0, -0.019), (0.0045, -0.019), (0.0045, -0.026), (0.0035, -0.028), (0.0042, -0.031), (0.0042, -0.034), (0.0030, -0.036), (0, -0.036)], 32, M["steel"])
    for o in (adj, fit, plug):
        K.place(o, rot=(0, -8, 0))
        K.place(o, loc=base + Vector((0.0, 0, 0.004)))
    parts += [adj, fit, plug]
    # The feed.
    if feed == "gravity":
        # A 600 ml plastic cup on a short brass stem, a screw lid with a drip-check vent.
        boss = K.cyl("boss", 0.0105, 0.02, 48, body, at=(0.018, 0, hz + 0.018))
        stem = K.cyl("cupstem", 0.0082, 0.018, 6, M["brass"], at=(0.018, 0, hz + 0.033))
        K.flat(stem)
        cz = hz + 0.040
        cup = K.lathe("cup", [(0, cz), (0.010, cz), (0.022, cz + 0.010), (0.036, cz + 0.026), (0.0395, cz + 0.034), (0.0405, cz + 0.088),
                              (0.0425, cz + 0.090), (0.0425, cz + 0.094), (0, cz + 0.094)], 80, M["hdpe"])
        lid = K.lathe("lid", [(0, cz + 0.0935), (0.0438, cz + 0.0935), (0.0438, cz + 0.104), (0.041, cz + 0.107), (0.012, cz + 0.109),
                              (0.006, cz + 0.110), (0.0040, cz + 0.124), (0.0030, cz + 0.126), (0, cz + 0.126)], 80, M["hdpe"],
                      rfunc=lambda t, h, r: r * (1 - 0.02 * (0.5 + 0.5 * math.cos(48 * t))) if cz + 0.095 < h < cz + 0.103 else r)
        for o in (cup, lid):
            K.place(o, loc=(0.018, 0, 0))
        parts += [boss, stem, cup, lid]
    elif feed == "suction":
        # A litre pot hung under the head on a lid with a clamp yoke, primer run down its side. It hangs
        # ahead of the trigger, fed by a pipe from a boss under the head's front, so the hand round the
        # handle and the fingers on the trigger are clear of it (grip_test; 0.6.0's pot sat in the handle).
        boss = K.cyl("boss", 0.0085, 0.016, 48, body, at=(0.05, 0, hz - 0.022))
        px, ptop = 0.115, hz - 0.046
        feedp = K.pipe("feed", [(0.05, 0.0, hz - 0.029), (0.062, 0.0, ptop + 0.014), (0.085, 0.0, ptop + 0.013), (px - 0.018, 0.0, ptop + 0.011), (px - 0.016, 0.0, ptop + 0.004)],
                       0.0042, M["brass"], res=10)
        parts.append(feedp)
        lid = K.lathe("plid", [(0, ptop + 0.006), (0.050, ptop + 0.006), (0.052, ptop + 0.002), (0.052, ptop - 0.010), (0.048, ptop - 0.012), (0, ptop - 0.012)], 96, M["alu"])
        pot = K.lathe("pot", [(0, ptop - 0.125), (0.040, ptop - 0.125), (0.0465, ptop - 0.120), (0.0475, ptop - 0.112), (0.0475, ptop - 0.016),
                              (0.0495, ptop - 0.014), (0.0495, ptop - 0.009), (0, ptop - 0.009)], 96, M["alu"])
        bead = K.tube_ring("bead", 0.049, 0.0465, 0.004, 96, M["alu"], at=(0, 0, ptop - 0.05))
        yoke = K.pipe("yoke", [(0.0, -0.051, ptop - 0.03), (0.0, -0.054, ptop + 0.004), (0.0, -0.03, ptop + 0.022), (0.0, 0.0, ptop + 0.026),
                               (0.0, 0.03, ptop + 0.022), (0.0, 0.054, ptop + 0.004), (0.0, 0.051, ptop - 0.03)], 0.0028, M["steel"], res=8)
        screw = K.lathe("tscrew", [(0, ptop + 0.003), (0.0035, ptop + 0.003), (0.0035, ptop + 0.032), (0, ptop + 0.032)], 24, M["steel"])
        K.place(screw, loc=(px + 0.032, 0, 0))   # (the clamp screw ahead: the feed pipe comes in behind)
        tbar = K.cyl("tbar", 0.003, 0.032, 24, M["steel"], axis="Y", at=(px + 0.032, 0, ptop + 0.032))
        drip = K.lathe("drip", [(0, ptop - 0.070), (0.0479, ptop - 0.070), (0.0479, ptop - 0.017), (0, ptop - 0.017)], 96, M["primer"],
                       rfunc=lambda t, h, r: r if (math.cos(2 * t + 0.5) > 0.7 and h > ptop - 0.017 - 0.05 * (0.5 + 0.5 * math.sin(11 * t))) else 0.040)
        for o in (lid, pot, bead, yoke, drip):
            K.place(o, loc=(px, 0, 0))
        parts += [boss, lid, pot, bead, yoke, screw, tbar, drip]
    else:
        # The blaster's hopper: a ribbed plastic funnel of grit on a brass elbow, a screw cap.
        boss = K.cyl("boss", 0.0105, 0.02, 48, body, at=(0.010, 0, hz + 0.018))
        elbow = K.cyl("elbow", 0.0095, 0.03, 6, M["brass"], at=(0.010, 0, hz + 0.038))
        K.flat(elbow)
        hz0 = hz + 0.052
        def ribs(t, h, r):
            return r * (1 + 0.025 * max(0.0, math.cos(12 * t)) ** 8) if hz0 + 0.03 < h < hz0 + 0.115 else r
        hop = K.lathe("hopper", [(0, hz0), (0.0125, hz0), (0.0135, hz0 + 0.012), (0.030, hz0 + 0.035), (0.050, hz0 + 0.062), (0.056, hz0 + 0.075),
                                 (0.056, hz0 + 0.112), (0.0585, hz0 + 0.114), (0.0585, hz0 + 0.12), (0, hz0 + 0.12)], 96, M["hdpe"], rfunc=ribs)
        cap = K.lathe("hcap", [(0, hz0 + 0.119), (0.0605, hz0 + 0.119), (0.0605, hz0 + 0.131), (0.058, hz0 + 0.134), (0.02, hz0 + 0.136), (0, hz0 + 0.137)], 96, M["redplastic"],
                      rfunc=lambda t, h, r: r * (1 - 0.018 * (0.5 + 0.5 * math.cos(60 * t))) if h < hz0 + 0.132 else r)
        for o in (hop, cap):
            K.place(o, loc=(0.010, 0, 0))
        parts += [boss, elbow, hop, cap]
    # A short whip of air hose from the plug, cut off at its own coupler (the hose itself is the
    # shed's: the tool is free in the hand).
    return parts


def build_blaster(M):
    return gun(M, M["blue"], "nozzle", "hopper"), {"name": "Sandblaster", "grip": "the handle", "lying": "on its side"}


def build_primergun(M):
    return gun(M, M["castalu"], "aircap", "suction"), {"name": "Primer gun", "grip": "the handle", "lying": "on its side"}


def build_spraygun(M):
    return gun(M, M["chrome"], "aircap", "gravity"), {"name": "Spray gun", "grip": "the handle", "lying": "on its side"}


# ---------------------------------------------------------------------------------------------
# Foot pump: a single-barrel pump on a pressed-steel base, a ribbed rubber pedal, a dial gauge
# and a coiled hose ending in a brass chuck clipped to the base.

def gauge_face(d):
    wht, blk, red = (0.93, 0.92, 0.88), (0.03, 0.03, 0.03), (0.75, 0.08, 0.05)
    c = (d / 2, d / 2)
    items = [("rect", (0, 0, d, d), wht)]
    for k in range(0, 61):
        a = 225 - 270 * k / 60.0
        major = k % 10 == 0
        items.append(("tick", c, d * (0.36 if major else 0.40), d * 0.46, a, d * (0.012 if major else 0.006), blk))
        if major:
            r = d * 0.29
            items.append(("text", str(k), (c[0] + r * math.cos(math.radians(a)), c[1] + r * math.sin(math.radians(a))), d * 0.085, blk, True))
    items.append(("ring", c, d * 0.46, d * 0.47, blk, -45, 225))
    items.append(("ring", c, d * 0.44, d * 0.47, red, -45, -45 + 270 * 15 / 60))
    items.append(("text", "PSI", (c[0], c[1] - d * 0.2), d * 0.08, blk, True))
    items.append(("text", "lb/in²", (c[0], c[1] + d * 0.16), d * 0.055, blk, False))
    return items


def build_pump(M):
    parts = []
    L, Wd = 0.29, 0.125
    # The base: two pressed rails, cross members, rubber feet.
    for s in (1, -1):
        rail = K.extrude_outline("rail", [(-L / 2, 0.0), (L / 2, 0.0), (L / 2, 0.012), (L / 2 - 0.02, 0.03), (-L / 2 + 0.02, 0.03), (-L / 2, 0.018)],
                                 0.006, M["black"], plane="XZ", bev=0.0015, at=(0, s * (Wd / 2 - 0.003), 0.004))
        parts.append(rail)
        for x in (-L / 2 + 0.02, L / 2 - 0.02):
            parts.append(K.cyl("foot", 0.009, 0.007, 24, M["rubber"], at=(x, s * (Wd / 2 - 0.004), 0.0035), chamfer=0.002))
    parts.append(K.box("crossF", (0.02, Wd - 0.008, 0.012), at=(L / 2 - 0.03, 0, 0.012), mat=M["black"], bev=0.0015))
    parts.append(K.box("crossR", (0.03, Wd - 0.008, 0.016), at=(-L / 2 + 0.03, 0, 0.014), mat=M["black"], bev=0.0015))
    # The pedal: hinged at the back, 22 degrees up.
    hx, hzz, ang = -L / 2 + 0.03, 0.03, 22.0
    pedal = K.extrude_outline("pedal", [(0, -0.004), (0.25, -0.004), (0.255, 0.0), (0.255, 0.004), (0, 0.004)], 0.106, M["black"], plane="XZ", bev=0.0012)
    lips = [K.box("lip", (0.24, 0.004, 0.016), at=(0.128, s * 0.051, -0.009), mat=M["black"], bev=0.0012) for s in (1, -1)]
    tread = K.box("tread", (0.17, 0.088, 0.004), at=(0.15, 0, 0.0055), mat=M["rubber"], bev=0.0012)
    ribs = [K.box("rib", (0.006, 0.084, 0.0028), at=(0.075 + k * 0.0125, 0, 0.0085), mat=M["rubber"], bev=0.001) for k in range(13)]
    knuckle = K.cyl("knuckle", 0.008, 0.07, 32, M["black"], axis="Y", at=(0, 0, 0))
    ped = [pedal, tread, knuckle] + lips + ribs
    for o in ped:
        K.place(o, rot=(0, -ang, 0))
        K.place(o, loc=(hx, 0, hzz))
    parts += ped
    parts.append(K.cyl("hinge", 0.004, Wd + 0.006, 24, M["steel"], axis="Y", at=(hx, 0, hzz), chamfer=0.001))
    for s in (1, -1):
        parts.append(K.helix("spring", 0.0085, 0.0014, 0.018, 5.5, M["steel"], at=(hx, s * 0.047, hzz), axis="Y"))
    # The barrel: pivoted on the front cross member, its rod up and back to a bracket under the pedal.
    a = Vector((L / 2 - 0.035, 0, 0.026))
    tx = -0.02
    b = Vector((tx, 0, hzz + (tx - hx) * math.tan(math.radians(ang)) - 0.012))
    d = (b - a).normalized()
    blen = 0.11
    barrel = K.lathe("barrel", [(0, 0), (0.0175, 0), (0.019, 0.003), (0.019, 0.008), (0.0168, 0.010), (0.0168, blen - 0.01), (0.019, blen - 0.008),
                                (0.019, blen - 0.002), (0.0165, blen), (0.006, blen + 0.003), (0, blen + 0.003)], 64, M["red"])
    rod = K.cyl("rod", 0.0052, (b - a).length - blen + 0.01, 32, M["chrome"], at=(0, 0, blen + ((b - a).length - blen + 0.01) / 2 - 0.004))
    eye = K.cyl("eye", 0.007, 0.016, 24, M["chrome"], axis="Y", at=(0, 0, (b - a).length))
    lug = K.cyl("lug", 0.008, 0.03, 24, M["red"], axis="Y", at=(0, 0, 0))
    rot = d.to_track_quat("Z", "Y").to_matrix().to_4x4()
    for o in (barrel, rod, eye, lug):
        K.transform_obj(o, Matrix.Translation(a) @ rot)
    parts += [barrel, rod, eye, lug]
    brk = K.box("bracket", (0.02, 0.024, 0.016), at=(b.x, 0, b.z + 0.006), mat=M["black"], bev=0.0015)
    parts.append(brk)
    # The gauge on a stalk at the front left, face up and back.
    gimg = K.label_image("gauge_face", 768, 768, 0.04, 0.04, (0.93, 0.92, 0.88), gauge_face(0.04), os.path.join(LABELS, "gauge_face.png"))
    gmat = K.m_image("gface", gimg, "Label", rough=0.25)
    gc = Vector((L / 2 - 0.012, 0.028, 0.052))
    house = K.lathe("gauge", [(0, -0.012), (0.019, -0.012), (0.0215, -0.009), (0.0215, 0.0), (0.0225, 0.0005), (0.0225, 0.0035), (0.0195, 0.0035), (0.0195, 0.0015), (0, 0.0015)], 80, M["chrome"])
    face = K.cyl("face", 0.0196, 0.002, 80, M["white"], at=(0, 0, 0.001))
    K.paint_faces(face, gmat, lambda c: c.z > 0.0015)
    K.uv_planar(face, "Label", (-0.02, -0.02, 0), (1, 0, 0), (0, 1, 0), 0.04, 0.04, lambda c: c.z > 0.0015)
    needle = K.extrude_outline("needle", [(-0.004, -0.0008), (0.0165, -0.0002), (0.0165, 0.0002), (-0.004, 0.0008)], 0.0005, M["redplastic"], at=(0, 0, 0.0025))
    K.place(needle, rot=(0, 0, 225 - 270 * 12 / 60))
    hub = K.cyl("hub", 0.0016, 0.0012, 16, M["plastic"], at=(0, 0, 0.0028))
    stalk = K.cyl("stalk", 0.004, 0.03, 6, M["brass"], at=(0, 0, -0.026))
    K.flat(stalk)
    for o in (house, face, needle, hub, stalk):
        K.place(o, rot=(-35, 0, -70))
        K.place(o, loc=gc)
    parts += [house, face, needle, hub, stalk]
    # The hose, from the barrel's foot round the front and back along the right rail to the chuck.
    cy = -Wd / 2 - 0.012
    hose = K.pipe("hose", [(a.x + 0.012, -0.012, a.z - 0.004), (L / 2 + 0.015, -0.03, 0.012), (L / 2 + 0.01, cy - 0.01, 0.01), (L / 2 - 0.04, cy - 0.005, 0.008),
                           (0.03, cy, 0.009), (-0.06, cy, 0.012)], 0.0048, M["rubber"], res=12)
    chuck = K.lathe("chuck", [(0, 0), (0.0062, 0), (0.0068, 0.004), (0.0068, 0.026), (0.0075, 0.028), (0.0075, 0.036), (0.0052, 0.040), (0.0034, 0.041), (0, 0.041)], 48, M["brass"], axis="X")
    K.place(chuck, rot=(0, 0, 180))
    K.place(chuck, loc=(-0.058, cy, 0.012))
    lever = K.box("lever", (0.03, 0.004, 0.006), at=(-0.085, cy, 0.022), mat=M["steel"], bev=0.0012, rot=(0, -12, 0))
    clip = K.box("clip", (0.012, 0.01, 0.014), at=(-0.075, cy + 0.008, 0.014), mat=M["black"], bev=0.0015)
    parts += [hose, chuck, lever, clip]
    # The origin: the grip is the pedal's front end, where it's picked up.
    for o in parts:
        K.place(o, loc=(-0.06, 0, -0.07))
    return parts, {"name": "Foot pump", "grip": "the pedal", "lying": "on its base"}


# ---------------------------------------------------------------------------------------------
# Trolley jack: a 2-tonne garage jack: pressed side plates, a lifting arm and saddle, a hydraulic
# pump and ram, steel front wheels, swivel casters, a carry handle and the pump handle.

def build_jack(M):
    parts = []
    side = [(-0.32, 0.035), (0.30, 0.035), (0.30, 0.085), (0.10, 0.10), (-0.20, 0.155), (-0.32, 0.155)]
    for s in (1, -1):
        p = K.extrude_outline("side", side, 0.004, M["red"], plane="XZ", at=(0, s * 0.12, 0), bev=0.0012)
        for (x, z, r) in ((-0.06, 0.085, 0.024), (0.14, 0.064, 0.018)):
            K.boolean(p, K.cyl("hole", r, 0.03, 48, M["red"], axis="Y", at=(x, s * 0.12, z)))
        K.smooth_by_angle(p, 35)
        parts.append(p)
        # A flange along the top edge, turned in.
        for (a, b) in ((side[2], side[3]), (side[3], side[4]), (side[4], side[5])):
            ax, az = a
            bx, bz = b
            ln = math.hypot(bx - ax, bz - az)
            ang = math.degrees(math.atan2(bz - az, bx - ax))
            f = K.box("flange", (ln + 0.004, 0.028, 0.004), at=(0, 0, 0), mat=M["red"], bev=0.0012)
            K.place(f, rot=(0, -ang, 0))
            K.place(f, loc=((ax + bx) / 2, s * (0.12 - 0.016), (az + bz) / 2 - 0.002))
            parts.append(f)
    parts.append(K.box("rearplate", (0.004, 0.236, 0.112), at=(-0.318, 0, 0.097), mat=M["red"], bev=0.0012))
    # Front wheels inside the plates, on an axle.
    def wheel(r, wdt, mat_rim):
        return K.lathe("wheel", [(0.006, -wdt / 2), (r - 0.004, -wdt / 2), (r, -wdt / 2 + 0.004), (r, wdt / 2 - 0.004), (r - 0.004, wdt / 2),
                                 (0.012, wdt / 2), (0.012, wdt / 2 + 0.003), (0.006, wdt / 2 + 0.003)], 64, mat_rim, axis="Y", cap=True)
    for s in (1, -1):
        w = wheel(0.04, 0.03, M["steel"])
        K.place(w, loc=(0.25, s * 0.095, 0.04))
        parts.append(w)
    parts.append(K.cyl("axle", 0.006, 0.25, 24, M["steel"], axis="Y", at=(0.25, 0, 0.04), chamfer=0.001))
    # Rear swivel casters outside the plates.
    for s in (1, -1):
        cx, cy = -0.27, s * 0.148
        plate = K.box("cplate", (0.05, 0.05, 0.004), at=(cx, cy - s * 0.008, 0.094), mat=M["black"], bev=0.001)
        arm = K.box("carm", (0.05, 0.02, 0.005), at=(cx, s * 0.126, 0.0955), mat=M["red"], bev=0.001)
        swivel = K.cyl("swivel", 0.014, 0.008, 32, M["steel"], at=(cx, cy, 0.0875))
        fork = []
        for t in (1, -1):
            fork.append(K.extrude_outline("fork", [(-0.012, 0.085), (0.012, 0.085), (0.012, 0.05), (-0.02, 0.03), (-0.032, 0.03), (-0.032, 0.04)],
                                          0.003, M["black"], plane="XZ", at=(cx, cy + t * 0.017, 0), bev=0.0008))
        cw = wheel(0.032, 0.024, M["rubber"])
        K.place(cw, loc=(cx - 0.024, cy, 0.034))
        hub = K.cyl("chub", 0.016, 0.026, 32, M["steel"], axis="Y", at=(cx - 0.024, cy, 0.034))
        bolt = K.cyl("cbolt", 0.004, 0.044, 16, M["steel"], axis="Y", at=(cx - 0.024, cy, 0.034))
        parts += [plate, arm, swivel, cw, hub, bolt] + fork
    # The lifting arm (two plates), the saddle, the arm's pivot.
    piv, sad = Vector((-0.12, 0, 0.08)), Vector((0.255, 0, 0.11))
    ln = (sad - piv).length
    ang = math.degrees(math.atan2(sad.z - piv.z, sad.x - piv.x))
    for s in (1, -1):
        a = K.extrude_outline("arm", [(0, -0.018), (ln, -0.012), (ln + 0.012, 0.0), (ln, 0.014), (0, 0.022), (-0.016, 0.002)], 0.005, M["red"], plane="XZ", bev=0.0012)
        K.place(a, rot=(0, -ang, 0))
        K.place(a, loc=(piv.x, s * 0.075, piv.z))
        parts.append(a)
    parts.append(K.cyl("armpivot", 0.008, 0.25, 24, M["steel"], axis="Y", at=(piv.x, 0, piv.z), chamfer=0.0015))
    parts.append(K.cyl("armcross", 0.01, 0.16, 24, M["steel"], axis="Y", at=(0.03, 0, piv.z + (0.03 - piv.x) * math.tan(math.radians(ang)) + 0.004)))
    parts.append(K.cyl("sadpin", 0.007, 0.17, 24, M["steel"], axis="Y", at=(sad.x, 0, sad.z)))
    def serr(t, h, r):
        return r * (1 - 0.03 * (0.5 + 0.5 * math.cos(36 * t))) if h > 0.03 else r
    saddle = K.lathe("saddle", [(0, 0.0), (0.018, 0.0), (0.02, 0.012), (0.044, 0.022), (0.05, 0.028), (0.05, 0.036), (0.046, 0.038), (0.04, 0.032),
                                (0.012, 0.030), (0.006, 0.036), (0, 0.036)], 80, M["black"], rfunc=serr)
    K.place(saddle, loc=(sad.x + 0.004, 0, sad.z + 0.004))
    parts.append(saddle)
    # The hydraulics: the pump block at the back, the reservoir, the ram up to the arm.
    parts.append(K.box("pumpblock", (0.08, 0.10, 0.07), at=(-0.25, 0, 0.078), mat=M["castiron"], bev=0.006, segs=3))
    res = K.lathe("reservoir", [(0, -0.16), (0.03, -0.16), (0.033, -0.156), (0.033, -0.02), (0.03, -0.016), (0, -0.016)], 64, M["black"], axis="X")
    K.place(res, loc=(0, 0, 0.076))
    parts.append(res)
    rb = Vector((-0.02, 0, 0.076))
    re = Vector((0.03, 0, piv.z + (0.03 - piv.x) * math.tan(math.radians(ang)) + 0.004))
    d = (re - rb).normalized()
    ram = K.cyl("ram", 0.019, (re - rb).length, 48, M["chrome"], at=(0, 0, (re - rb).length / 2))
    K.transform_obj(ram, Matrix.Translation(rb) @ d.to_track_quat("Z", "Y").to_matrix().to_4x4())
    parts.append(ram)
    plunger = K.cyl("plunger", 0.009, 0.06, 32, M["chrome"], at=(-0.27, 0, 0.13))
    parts.append(plunger)
    knob = K.lathe("release", [(0, 0), (0.008, 0), (0.008, 0.018), (0.006, 0.021), (0, 0.021)], 32, M["black"], axis="X",
                   rfunc=lambda t, h, r: r * (1 - 0.06 * (0.5 + 0.5 * math.cos(16 * t))))
    K.place(knob, rot=(0, 0, 180))
    K.place(knob, loc=(-0.322, 0.05, 0.06))
    parts.append(knob)
    # The handle: a yoke on the back, a socket, the pump handle raked up and back with a rubber grip.
    yk = Vector((-0.30, 0, 0.14))
    for s in (1, -1):
        parts.append(K.box("yoke", (0.05, 0.006, 0.03), at=(yk.x - 0.01, s * 0.03, yk.z + 0.006), mat=M["black"], bev=0.0015))
    parts.append(K.cyl("ypin", 0.006, 0.075, 24, M["steel"], axis="Y", at=(yk.x - 0.01, 0, yk.z + 0.006)))
    rake = math.radians(38)
    hd = Vector((-math.cos(rake), 0, math.sin(rake)))
    sock = K.cyl("socket", 0.019, 0.1, 48, M["black"], at=(0, 0, 0.05), chamfer=0.002)
    pipe_ = K.cyl("handle", 0.0135, 0.62, 32, M["red"], at=(0, 0, 0.36))
    grip = K.lathe("hgrip", [(0, 0.55), (0.0145, 0.55), (0.0165, 0.556), (0.0165, 0.66), (0.0145, 0.67), (0.006, 0.672), (0, 0.672)], 48, M["rubber"],
                   rfunc=lambda t, h, r: r * (1 - 0.04 * (0.5 + 0.5 * math.cos(h * 900.0))) if 0.56 < h < 0.66 else r)
    hm = Matrix.Translation(yk + Vector((-0.02, 0, 0.01))) @ hd.to_track_quat("Z", "Y").to_matrix().to_4x4()
    for o in (sock, pipe_, grip):
        K.transform_obj(o, hm)
    parts += [sock, pipe_, grip]
    # The carry handle over the reservoir.
    ch = K.pipe("carry", [(-0.14, 0.118, 0.13), (-0.14, 0.09, 0.185), (-0.14, 0.0, 0.20), (-0.14, -0.09, 0.185), (-0.14, -0.118, 0.13)], 0.0075, M["black"], res=12)
    parts.append(ch)
    for o in parts:
        K.place(o, loc=(0.14, 0, -0.20))
    return parts, {"name": "Jack", "grip": "the carry handle", "lying": "on its wheels", "zoom": 1.5}


# ---------------------------------------------------------------------------------------------
# Body hammer: a panel beater's planishing hammer, a 1 lb forged head with a round, slightly crowned
# face (it beats a dent out without marking the metal) and a long finishing pick, on a hickory shaft.
# The dolly that goes with it is in the other hand (not drawn).

def build_hammer(M):
    parts = []
    # The shaft along +x: the grip at the origin, the head at x 0.215. Oval, thicker at the butt.
    L0, L1 = -0.11, 0.225
    def oval(t, h, r):
        u = (h - L0) / (L1 - L0)
        w = 0.0142 - 0.0036 * u + 0.0018 * max(0.0, 1 - u * 6) ** 2
        return w * (1.0 - 0.22 * math.sin(t) ** 2)
    shaft = K.lathe("shaft", [(0, L0), (0.010, L0), (0.0125, L0 + 0.004), (0.013, L0 + 0.02), (0.013, L1 - 0.01), (0.012, L1), (0, L1)], 64,
                    M["hickory"], axis="X", rfunc=oval, smooth=50)
    parts.append(shaft)
    # The head: a block through which the shaft's eye goes, a round neck to the face (below, -z) and a
    # tapered pick (up, +z), all along z through x 0.215.
    hx = 0.215
    eye = K.box("eye", (0.026, 0.022, 0.034), at=(hx, 0, 0), mat=M["blacksteel"], bev=0.003, segs=3)
    neck = K.lathe("neck", [(0, -0.013), (0.0125, -0.013), (0.0145, -0.032), (0.0175, -0.046), (0.0182, -0.050), (0, -0.050)], 64, M["blacksteel"])
    K.place(neck, loc=(hx, 0, 0))
    # (The face: polished, a hair crowned, its edge rolled.)
    face = K.lathe("face", [(0, -0.0565), (0.0105, -0.0561), (0.0165, -0.0549), (0.0181, -0.0532), (0.0183, -0.0495), (0, -0.0495)], 64, M["polished"], smooth=60)
    K.place(face, loc=(hx, 0, 0))
    pick = K.lathe("pick", [(0, 0.016), (0.012, 0.016), (0.0105, 0.04), (0.0075, 0.068), (0.0042, 0.088), (0.0022, 0.095), (0, 0.0965)], 48, M["blacksteel"], smooth=50)
    K.place(pick, loc=(hx, 0, 0))
    tip = K.lathe("tip", [(0, 0.094), (0.0026, 0.0942), (0.0012, 0.0985), (0, 0.0992)], 32, M["polished"], smooth=60)
    K.place(tip, loc=(hx, 0, 0))
    # A steel wedge across the top of the eye, a little proud of the shaft's end.
    wedge = K.box("wedge", (0.004, 0.019, 0.0012), at=(hx, 0, 0.0177), mat=M["steel"], bev=0.0003)
    parts += [eye, neck, face, pick, tip, wedge]
    # A black rubber sleeve where the hand goes.
    sleeve = K.lathe("sleeve", [(0, -0.108), (0.0137, -0.108), (0.0146, -0.104), (0.0146, 0.03), (0.0136, 0.036), (0, 0.036)], 64, M["rubber"], axis="X",
                     rfunc=lambda t, h, r: oval(t, h, r) / 0.0130 * r * (1.0 - 0.035 * (0.5 + 0.5 * math.cos(h * 700.0))), smooth=50)
    parts.append(sleeve)
    return parts, {"name": "Body hammer", "grip": "the rubber sleeve", "lying": "on its side", "zoom": 1.5}


# ---------------------------------------------------------------------------------------------
# id: (builder, texture size, kg as items.json)

# ---------------------------------------------------------------------------------------------
# Body filler: an open 1 litre tin of two-part filler (grey paste), its lid off, and a flexible plastic spreader lying across the rim. For filling rust holes
# (Docs/Condition.md). Held by the tin.

def filler_label():
    w, h = 2 * math.pi * 0.056, 0.07
    cream, red, blk, grey = (0.90, 0.87, 0.78), (0.55, 0.06, 0.03), (0.03, 0.03, 0.03), (0.45, 0.46, 0.45)
    items = [("rect", (0, 0, w, h), cream),
             ("rect", (0, 0.046, w, 0.064), red),
             ("text", "BODY FILLER", (w * 0.25, 0.051), 0.011, cream, True),
             ("text", "BODY FILLER", (w * 0.75, 0.051), 0.011, cream, True),
             ("text", "Two-part polyester. Mix with hardener, fill, sand smooth, prime.", (w * 0.25, 0.034), 0.0042, blk, False),
             ("text", "Fills rust holes, dents and seams.  1 litre", (w * 0.25, 0.026), 0.0042, blk, False),
             ("text", "Two-part polyester. Mix with hardener, fill, sand smooth, prime.", (w * 0.75, 0.034), 0.0042, blk, False),
             ("text", "Fills rust holes, dents and seams.  1 litre", (w * 0.75, 0.026), 0.0042, blk, False),
             ("rect", (0, 0.004, w, 0.012), grey)]
    return K.label_image("filler_label", 2048, 410, w, h, cream, items, os.path.join(LABELS, "filler_label.png")), w, h


def build_filler(M):
    R = 0.056
    img, lw, lh = filler_label()
    mat_label = K.m_image("filler_label", img, "Label", rough=0.4, metal=0.0)
    paste = K.m_plastic("paste", (0.50, 0.48, 0.42), 0.8, var=0.08, grime=0.15, texture=0.3, scale=300.0)
    # The tin: rolled bottom bead, straight wall, the rim's double seam, open (the paste inside).
    prof = [(0, -0.002), (R - 0.004, -0.002), (R - 0.001, 0.0), (R, 0.004), (R, 0.08), (R + 0.0015, 0.082),
            (R + 0.0015, 0.086), (R - 0.0005, 0.087), (R - 0.0025, 0.085), (R - 0.0025, 0.004), (0, 0.004)]
    tin = K.lathe("tin", prof, 96, M["satin"], smooth=30)
    K.paint_faces(tin, mat_label, lambda c: 0.008 < c.z < 0.078 and math.hypot(c.x, c.y) > R - 0.0005)
    K.uv_cylindrical(tin, "Label", 0.008, 0.008 + lh, lambda c: 0.008 < c.z < 0.078 and math.hypot(c.x, c.y) > R - 0.0005, a0=0.0)
    # The paste, level in the tin.
    fill_prof = [(0, 0.0045), (R - 0.0027, 0.0045), (R - 0.0027, 0.062), (0, 0.062)]
    fill = K.lathe("paste", fill_prof, 64, paste, smooth=60)
    # The spreader: a thin flexible plastic blade with a rounded back, lying across the rim, a smear on it.
    blade = K.extrude_outline("spreader", K.rounded_rect(0.10, 0.065, 0.008), 0.0016, M["white"], plane="XY", bev=0.0004)
    K.place(blade, loc=(0.012, 0.0, 0.0885), rot=(0, -6, 28))
    smear = K.box("smear", (0.03, 0.02, 0.0012), at=(0.052, -0.004, 0.0908), mat=paste, bev=0.0004, rot=(0, -6, 28))
    objs = [tin, fill, blade, smear]
    for o in objs:
        K.place(o, loc=(0, 0, -0.04))
    return objs, {"name": "Body filler", "grip": "the tin", "lying": "upright", "upright": True, "zoom": 2.4}


# ---------------------------------------------------------------------------------------------
# Shovel: the recovery kit's (Data/Kit/items.json "shovel"), an army-style square-mouth shovel with a
# steel D handle and a hickory shaft, its blade dished and its socket riveted on. Held at the middle of
# its shaft (the grip), blade ahead (+x), the blade's hollow up (+z).

def shovel_blade(mat):
    """The blade: a dished plate 2.5 mm thick, wider at its mouth, its sides turned up, its back lifted
    a little where it meets the socket."""
    x0, x1, nx, ny, t = 0.315, 0.605, 26, 20, 0.0025
    bm = bmesh.new()
    def top(i, j):
        u, v = i / nx, -1 + 2 * j / ny
        half = 0.098 + 0.016 * u
        x = x0 + (x1 - x0) * u - (0.012 * abs(v) ** 8 if i == nx else 0.0)
        z = -0.012 + 0.026 * v * v * (0.55 + 0.45 * (1 - u)) + 0.006 * max(0.0, 1 - u * 8) ** 2
        return (x, v * half, z)
    T = [[bm.verts.new(top(i, j)) for j in range(ny + 1)] for i in range(nx + 1)]
    B = [[bm.verts.new((T[i][j].co.x, T[i][j].co.y, T[i][j].co.z - t)) for j in range(ny + 1)] for i in range(nx + 1)]
    for i in range(nx):
        for j in range(ny):
            bm.faces.new((T[i][j], T[i + 1][j], T[i + 1][j + 1], T[i][j + 1]))
            bm.faces.new((B[i][j], B[i][j + 1], B[i + 1][j + 1], B[i + 1][j]))
    ring = [(i, 0) for i in range(nx + 1)] + [(nx, j) for j in range(1, ny + 1)] + \
           [(i, ny) for i in range(nx - 1, -1, -1)] + [(0, j) for j in range(ny - 1, 0, -1)]
    for a, b in zip(ring, ring[1:] + ring[:1]):
        bm.faces.new((T[a[0]][a[1]], B[a[0]][a[1]], B[b[0]][b[1]], T[b[0]][b[1]]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    ob = K.obj_from_bm("blade", bm, mat)
    K.smooth_by_angle(ob, 50.0)
    return ob


def build_shovel(M):
    parts = []
    # The shaft along +x: hickory, a touch fatter at the handle's end; into the socket at x 0.19.
    shaft = K.lathe("shaft", [(0, -0.455), (0.0185, -0.455), (0.0185, 0.0), (0.0172, 0.215), (0, 0.215)], 48, M["hickory"], axis="X", smooth=50)
    parts.append(shaft)
    # The socket: a black steel cone over the shaft's end, flattening into the blade's back.
    sock = K.lathe("socket", [(0, 0.185), (0.0205, 0.185), (0.0212, 0.24), (0.0195, 0.29), (0.012, 0.325), (0, 0.33)], 48, M["black"], axis="X", smooth=50)
    def flatten(c):
        k = min(1.0, max(0.0, (c.x - 0.255) / 0.07))
        c.z = c.z * (1 - 0.72 * k) - 0.009 * k
        c.y = c.y * (1 + 0.9 * k)
        return c
    K.deform(sock, flatten)
    parts.append(sock)
    # Two rivets through it, domed heads on top.
    for x in (0.215, 0.245):
        head = K.lathe("rivet", [(0, 0.0195), (0.0048, 0.0195), (0.0045, 0.0215), (0.003, 0.0238), (0, 0.0245)], 16, M["steel"], smooth=60)
        K.place(head, loc=(x, 0, 0))
        parts.append(head)
    blade = shovel_blade(M["black"])
    # (Its mouth worn bright from digging.)
    K.paint_faces(blade, M["polished"], lambda c: c.x > 0.588)
    parts.append(blade)
    # The D handle: a steel ferrule on the shaft's end, two steel straps out to a hickory grip across.
    ferrule = K.lathe("ferrule", [(0, -0.47), (0.0198, -0.47), (0.0205, -0.465), (0.0205, -0.425), (0.0192, -0.42), (0, -0.42)], 48, M["black"], axis="X")
    parts.append(ferrule)
    for sy in (1, -1):
        side = K.pipe("dside", [(-0.462, 0.0, 0.0), (-0.50, sy * 0.032, 0.0), (-0.548, sy * 0.05, 0.0), (-0.585, sy * 0.051, 0.0)], 0.0085, M["black"], segs_per=10)
        parts.append(side)
    grip = K.lathe("dgrip", [(0, -0.062), (0.0135, -0.062), (0.0155, -0.055), (0.0162, 0.0), (0.0155, 0.055), (0.0135, 0.062), (0, 0.062)], 40, M["hickory"], axis="Y", smooth=50)
    K.place(grip, loc=(-0.592, 0, 0))
    parts.append(grip)
    return parts, {"name": "Shovel", "grip": "the middle of its shaft", "lying": "on its back", "zoom": 1.7}


# ---------------------------------------------------------------------------------------------
# The rest of the recovery kit (Data/Kit/items.json "plank", "strap", "kineticRope"), each about its
# middle, lying as it lies on the ground (top +z). The plank is the sim's size exactly (Data/Sim/
# Recovery/kit.json), so the wheels stand on what you see; "plankBroken" is one cracked under a wheel.

def kit_plank():
    k = json.load(open(os.path.join(ROOT, "Data", "Sim", "Recovery", "kit.json")))["plank"]
    return k["length"], k["width"], k["thick"]


def plank_bands(M, L, W, T, xs):
    """Steel bands round a plank's ends (they stop it splitting), a hair proud of the wood."""
    out = []
    for x in xs:
        out.append(K.box("band", (0.035, W + 0.003, T + 0.003), at=(x, 0, 0), mat=M["black"], bev=0.0008))
    return out


def rope_handle(M, x, sx, W, T):
    """A rope loop through a hole near a plank's end, hanging out past the end: a carry handle."""
    return K.pipe("handle", [(x, -0.045, 0.0), (x + sx * 0.06, -0.05, 0.0), (x + sx * 0.1, 0.0, 0.0), (x + sx * 0.06, 0.05, 0.0), (x, 0.045, 0.0)],
                  0.007, M["hemp"], segs_per=8)


def build_plank(M):
    L, W, T = kit_plank()
    parts = [K.box("board", (L, W, T), mat=M["timber"], bev=0.006, segs=3)]
    # (Grooves across its top for the tyres to bite: shallow cuts, not cleats, so its top is the sim's.)
    for i in range(-9, 10):
        cut = K.box("groove", (0.008, W + 0.02, 0.012), at=(i * 0.11, 0, T / 2 + 0.002))
        K.boolean(parts[0], cut)
    parts += plank_bands(M, L, W, T, (-L / 2 + 0.06, L / 2 - 0.06))
    parts += [rope_handle(M, -L / 2 + 0.03, -1, W, T), rope_handle(M, L / 2 - 0.03, 1, W, T)]
    return parts, {"name": "Recovery plank", "grip": "its middle", "lying": "flat", "zoom": 1.3}


def build_plank_broken(M):
    L, W, T = kit_plank()
    parts = []
    # Two halves split across with a ragged break, sagged where the wheel broke it.
    rag = [(0.0, -W / 2), (0.03, -W / 2 + 0.05), (-0.02, -W / 2 + 0.1), (0.045, -W / 2 + 0.15), (0.0, 0.03), (0.05, 0.08), (-0.01, W / 2 - 0.06), (0.025, W / 2)]
    for sx in (-1, 1):
        # (Anticlockwise; the two halves' broken ends are the same ragged line, 24 mm apart.)
        brk = [(sx * 0.012 + x, y) for x, y in rag]
        if sx < 0:
            pts = [(-L / 2, -W / 2)] + brk + [(-L / 2, W / 2)]
        else:
            pts = [brk[0], (L / 2, -W / 2), (L / 2, W / 2)] + list(reversed(brk[1:]))
        half = K.extrude_outline("half", pts, T, M["darktimber"], plane="XY", bev=0.004)
        K.place(half, rot=(0, -sx * 3.0, 0), loc=(0, 0, -0.018))
        parts.append(half)
    for b, x in zip(plank_bands(M, L, W, T, (-L / 2 + 0.06, L / 2 - 0.06)), (-1, 1)):
        K.place(b, rot=(0, -x * 3.0, 0), loc=(0, 0, -0.018))
        parts.append(b)
    return parts, {"name": "Broken plank", "grip": "its middle", "lying": "flat", "zoom": 1.3}


def build_strap(M):
    parts = []
    # The tree strap rolled up: yellow webbing 75 mm wide, a hollow roll, its sewn eye standing off it.
    # (Its turns show on its faces as shallow steps, 5 mm apart.)
    rs = [0.03 + 0.005 * i for i in range(16)]
    bottom = [(r, -0.0375 + (0.0022 if i % 2 else 0.0)) for i, r in enumerate(rs)]
    top = [(r, 0.0375 - (0.0022 if i % 2 else 0.0)) for i, r in reversed(list(enumerate(rs)))]
    prof = bottom + [(0.108, -0.035), (0.11, -0.031), (0.11, 0.031), (0.108, 0.035)] + top + [(0.03, -0.0375)]
    roll = K.lathe("roll", prof, 64, M["webbing"], cap=False, smooth=20)
    parts.append(roll)
    eye = K.pipe("eye", [(0.104, -0.02, 0.0), (0.15, -0.035, 0.0), (0.19, 0.0, 0.0), (0.15, 0.035, 0.0), (0.104, 0.02, 0.0)], 0.009, M["webbing"], segs_per=8)
    parts.append(eye)
    # The snatch block lying on the roll: two side plates, its sheave, the axle bolt and its shackle. It lies
    # over the far side of the roll's hole, clear of the hand round the near side (grip_test).
    bz, by = 0.0375 + 0.0035, 0.03
    outline = [(-0.085, -0.012), (-0.06, -0.045)] + [(0.05 * math.cos(math.radians(a)) - 0.005, 0.05 * math.sin(math.radians(a))) for a in range(-70, 71, 14)] + [(-0.06, 0.045), (-0.085, 0.012)]
    for z in (bz, bz + 0.036):
        p = K.extrude_outline("plate", outline, 0.006, M["red"], plane="XY", bev=0.0015)
        K.place(p, loc=(0, by, z))
        parts.append(p)
    sheave = K.cyl("sheave", 0.04, 0.028, 40, M["steel"], at=(0, by, bz + 0.018), chamfer=0.006)
    bolt = K.cyl("axle", 0.009, 0.05, 6, M["steel"], at=(0, by, bz + 0.018))
    K.flat(bolt)
    parts += [sheave, bolt]
    shackle = K.pipe("shackle", [(-0.085, by, bz - 0.002), (-0.11, by - 0.022, bz + 0.018), (-0.135, by, bz + 0.018), (-0.11, by + 0.022, bz + 0.018), (-0.085, by, bz + 0.04)],
                     0.0055, M["satin"], segs_per=8)
    parts.append(shackle)
    return parts, {"name": "Tree strap and block", "grip": "the roll", "lying": "flat", "zoom": 1.6}


# A ratchet strap (Data/Kit/items.json "ratchetStrap", Docs/Cargo.md "Ratchet straps"): 5 m of 50 mm orange
# polyester webbing rolled up, its zinc-plated ratchet buckle and J hook lying off the far side of the roll.
# Held by the roll's near side, the hand through its hole (as the tree strap is). The buckle on its own
# ("ratchetBuckle", not held: "fitted") is what a strap done up over a load shows (Cargo/DIStrapLook).

STRAP_W = 0.05     # the webbing's width (m)
STRAP_T = 0.0016   # its thickness


def ratchet_buckle(M):
    """The ratchet buckle about its middle: x along the strap (the fixed end -x, the take-up end +x), z its face
    up. Two pressed side plates, the slotted spool between its toothed wheels, the handle's frame over it with
    its rubber grip, the release catch, and the webbing through it."""
    parts = []
    for sy in (-1, 1):
        base = K.extrude_outline("baseplate", [(-0.062, 0.0), (0.028, 0.0), (0.034, 0.012), (0.018, 0.026), (-0.03, 0.026), (-0.062, 0.008)],
                                 0.0028, M["satin"], plane="XZ", at=(0, sy * 0.0262, 0.0), bev=0.0007)
        parts.append(base)
        wheel = K.cyl("ratchet", 0.0175, 0.0024, 14, M["satin"], axis="Y", at=(-0.012, sy * 0.0222, 0.017), chamfer=0.0006)
        K.flat(wheel)
        parts.append(wheel)
        arm = K.extrude_outline("handle", [(-0.022, 0.006), (0.062, 0.022), (0.066, 0.032), (0.058, 0.038), (-0.02, 0.03), (-0.03, 0.018)],
                                0.0026, M["satin"], plane="XZ", at=(0, sy * 0.0304, 0.0), bev=0.0007)
        parts.append(arm)
    spool = K.cyl("spool", 0.0085, 0.0415, 20, M["satin"], axis="Y", at=(-0.012, 0.0, 0.017), chamfer=0.0008)
    pivot = K.cyl("pivot", 0.0042, 0.069, 12, M["satin"], axis="Y", at=(-0.012, 0.0, 0.017))
    grip = K.cyl("grip", 0.0095, 0.058, 20, M["rubber"], axis="Y", at=(0.058, 0.0, 0.031), chamfer=0.002)
    bar = K.cyl("gripbar", 0.004, 0.066, 10, M["satin"], axis="Y", at=(0.058, 0.0, 0.031))
    catch = K.box("catch", (0.018, 0.03, 0.004), at=(0.036, 0.0, 0.031), mat=M["satin"], bev=0.0012, rot=(0, -18, 0))
    rivets = [K.cyl("rivet", 0.004, 0.064, 10, M["satin"], axis="Y", at=(x, 0.0, z)) for x, z in ((-0.052, 0.008), (0.022, 0.008))]
    parts += [spool, pivot, grip, bar, catch] + rivets
    # The webbing: in from the fixed end, round the spool, out at the take-up end (a little proud of the plates).
    web_in = K.box("webin", (0.05, STRAP_W - 0.006, STRAP_T), at=(-0.075, 0.0, 0.004), mat=M["ropeorange"])
    wrap = K.tube_ring("wrap", 0.0085 + STRAP_T * 2.2, 0.0085 + 0.0004, STRAP_W - 0.0105, 24, M["ropeorange"], axis="Y", at=(-0.012, 0.0, 0.017))
    web_out = K.box("webout", (0.05, STRAP_W - 0.006, STRAP_T), at=(0.05, 0.0, 0.0025), mat=M["ropeorange"], rot=(0, 8, 0))
    parts += [web_in, wrap, web_out]
    return parts


def j_hook(M, at, turn=0.0):
    """A J hook on a webbing loop: a bent bar 10 mm thick, lying flat."""
    x0, y0, z0 = at
    c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn))

    def r(x, y):
        return (x0 + c * x - s * y, y0 + s * x + c * y, z0)
    hook = K.pipe("jhook", [r(0.0, -0.018), r(0.03, -0.022), r(0.065, -0.012), r(0.075, 0.008), r(0.06, 0.022), r(0.045, 0.012)], 0.005, M["satin"], segs_per=8)
    eye = K.pipe("jeye", [r(-0.002, -0.02), r(-0.012, 0.0), r(-0.002, 0.02), r(0.012, 0.012), r(0.012, -0.012), r(-0.002, -0.02)], 0.0042, M["satin"], segs_per=6)
    return [hook, eye]


def build_ratchet_strap(M):
    """Bundled as it comes out of a truck's locker: the webbing folded into a flat hank 22 cm long, a turn of it
    round each end to hold it, the ratchet buckle on beyond one end and the J hooks beyond the other. Held round
    the hank's middle, a hand's breadth clear of both."""
    parts = []
    L, T = 0.22, 0.042
    hw = STRAP_W / 2
    # The hank: its folds' stack, their rounded ends showing at each end, and the thin lines between them.
    hank = K.box("hank", (L, STRAP_W, T), mat=M["ropeorange"], bev=0.010, segs=4)
    parts.append(hank)
    for sx in (-1, 1):
        for k in range(4):
            z = -T / 2 + T * (k + 0.5) / 4
            fold = K.cyl("fold", T / 8 + 0.0004, STRAP_W - 0.002, 12, M["ropeorange"], axis="Y", at=(sx * (L / 2 - 0.001), 0.0, z))
            parts.append(fold)
        # A turn of webbing round each end, holding the hank together (clear of the hand round its middle).
        wrap = K.box("wrap", (STRAP_W - 0.004, STRAP_W + 0.004, T + 0.004), at=(sx * (L / 2 - 0.045), 0.0, 0.0), mat=M["ropeorange"], bev=0.002)
        parts.append(wrap)
    # Its tail out of the +x end to the buckle lying beyond it, face up.
    tail = K.box("tail", (0.03, STRAP_W - 0.004, STRAP_T), at=(L / 2 + 0.012, 0.0, -T / 2 + STRAP_T / 2 + 0.0002), mat=M["ropeorange"])
    parts.append(tail)
    for ob in ratchet_buckle(M):
        K.place(ob, loc=(L / 2 + 0.115, 0.0, -T / 2 + 0.0025))
        parts.append(ob)
    # The J hooks beyond the -x end.
    parts += j_hook(M, (-L / 2 - 0.02, -0.012, -T / 2 + 0.006), turn=180)
    parts += j_hook(M, (-L / 2 - 0.03, 0.03, -T / 2 + 0.014), turn=180)
    return parts, {"name": "Ratchet strap", "grip": "the folded hank's middle", "lying": "flat", "zoom": 1.5}


def build_ratchet_hook(M):
    """A ratchet strap's J hook as it hangs on a truck's rail (Cargo/DIStrapLook): its eye at the middle, the hook
    on along +x, its face up z, the doubled webbing tab coming into the eye from -x."""
    parts = j_hook(M, (0.0, 0.0, 0.0))
    # (Over and under the eye's wire: the webbing looped through it and stitched.)
    for sz in (1, -1):
        tab = K.box("tab", (0.062, 0.036, STRAP_T), at=(-0.037, 0.0, sz * (0.0042 + STRAP_T)), mat=M["ropeorange"], bev=0.0005)
        parts.append(tab)
    return parts, {"name": "Ratchet strap hook (on a strap over a load)", "grip": "not held: on the strap", "lying": "as fitted", "zoom": 1.2, "fitted": True}


def build_ratchet_buckle(M):
    parts = ratchet_buckle(M)
    return parts, {"name": "Ratchet buckle (on a strap over a load)", "grip": "not held: on the strap", "lying": "as fitted", "zoom": 1.2, "fitted": True}


def build_kinetic_rope(M):
    parts = []
    # A kinetic rope coiled flat, five turns of 24 mm rope, its two sleeved eyes lying out over it.
    coil = K.helix("coil", 0.15, 0.012, 0.096, 4.0, M["ropeorange"], at=(0, 0, 0.0), n=40)
    parts.append(coil)
    for sy in (1, -1):
        eye = K.pipe("eye", [(0.11, sy * 0.04, 0.066), (0.19, sy * 0.06, 0.07), (0.25, sy * 0.03, 0.066), (0.25, sy * 0.1, 0.062), (0.19, sy * 0.09, 0.064), (0.13, sy * 0.075, 0.066)],
                     0.011, M["ropeorange"], segs_per=8)
        sleeve = K.cyl("sleeve", 0.016, 0.07, 24, M["black"], axis="X", at=(0.15, sy * 0.062, 0.066))
        parts += [eye, sleeve]
    return parts, {"name": "Kinetic rope", "grip": "the coil", "lying": "flat", "zoom": 1.6}



# ---------------------------------------------------------------------------------------------
# The lifting bag (Data/Kit/items.json "liftBag", Docs/Recovery.md "The lifting bag"; Dead Iron's exhaust jack):
# carried as a heavy black rubberised kit bag, 16 kg, its hose coiled on its end and the exhaust cone strapped on
# top, held by its webbing carry handle (the palm on top). Laid and blown up it is "liftBagTube": a yellow PVC
# tube 2.0 m long and 1.8 m across when round (Data/Sim/Recovery/liftbag.json), its length along +x, its bottom
# on z = 0 and its middle at the origin; the game squashes it to its height by scale (Recovery/DILiftBag.cpp),
# and its hose mouth is at its +x end, as ADILiftBag::Mouth is.

def build_lift_bag(M):
    parts = []
    # The kit bag: a fat roll 0.62 m long, 0.34 m across, lying along x below the handle, its ends capped.
    L, R, top = 0.62, 0.17, -0.075
    zc = top - R
    prof = [(0.0, -L / 2), (R * 0.82, -L / 2), (R * 0.97, -L / 2 + 0.03), (R, -L / 2 + 0.07),
            (R, L / 2 - 0.07), (R * 0.97, L / 2 - 0.03), (R * 0.82, L / 2), (0.0, L / 2)]
    body = K.lathe("kitbag", prof, 40, M["rubber"], axis="X", smooth=30)
    K.place(body, loc=(0.0, 0.0, zc))
    parts.append(body)
    # Two yellow webbing bands round it, sewn into the handle's ends.
    for x in (-0.16, 0.16):
        band = K.tube_ring("band", R + 0.004, R - 0.01, 0.05, 40, M["webbing"], axis="X", at=(x, 0.0, zc))
        parts.append(band)
    # The carry handle: webbing from band to band, padded with a rubber sleeve where the hand closes.
    strap = K.pipe("strap", [(-0.16, 0.0, top + 0.002), (-0.12, 0.0, -0.02), (-0.06, 0.0, 0.0), (0.06, 0.0, 0.0), (0.12, 0.0, -0.02), (0.16, 0.0, top + 0.002)],
                   0.006, M["webbing"], segs_per=8)
    sleeve = K.cyl("sleeve", 0.014, 0.11, 24, M["plastic"], axis="X", at=(0.0, 0.0, 0.0), chamfer=0.004)
    parts += [strap, sleeve]
    # The hose coiled flat against its +x end; the exhaust cone strapped across its top, behind the handle.
    coil = K.helix("hose", 0.12, 0.022, 0.13, 2.5, M["rubber"], at=(L / 2 + 0.07, 0.0, zc - 0.065), axis="X", n=36)
    cone = K.lathe("cone", [(0.0, 0.0), (0.03, 0.0), (0.03, 0.04), (0.075, 0.16), (0.075, 0.175), (0.0, 0.175)], 32, M["red"], axis="Y", smooth=30)
    K.place(cone, loc=(-0.25, -0.0875, top - 0.01))
    parts += [coil, cone]
    return parts, {"name": "Lifting bag", "grip": "the carry handle", "lying": "flat", "zoom": 1.8}


def build_lift_bag_tube(M):
    parts = []
    # Blown round: 2.0 m long, 1.8 m across, its ends drawn in round a clamped seam; its middle at z = 0.9.
    L, R = 2.0, 0.9
    prof = [(0.0, -L / 2), (R * 0.45, -L / 2 + 0.01)]
    for i in range(1, 9):
        a = math.radians(90 * i / 8)
        prof.append((R * 0.45 + R * 0.55 * math.sin(a), -L / 2 + 0.01 + 0.24 * (1 - math.cos(a))))
    prof += [(R, 0.0)]
    prof += [(r, -h) for (r, h) in reversed(prof[1:-1])] + [(0.0, L / 2)]
    prof = sorted(prof, key=lambda p: p[1])
    tube = K.lathe("tube", prof, 64, M["yellowrubber"], axis="X", smooth=40)
    K.place(tube, loc=(0.0, 0.0, R))
    parts.append(tube)
    # Black wear bands round it where it takes a truck's weight.
    for x in (-0.55, 0.0, 0.55):
        band = K.tube_ring("band", R + 0.006, R - 0.03, 0.12, 64, M["rubber"], axis="X", at=(x, 0.0, R))
        parts.append(band)
    # The clamped end seams, and its hose mouth on the +x end.
    for sx in (-1, 1):
        seam = K.cyl("seam", R * 0.45, 0.02, 48, M["rubber"], axis="X", at=(sx * (L / 2 - 0.001), 0.0, R))
        parts.append(seam)
    mouth = K.cyl("mouth", 0.045, 0.12, 24, M["rubber"], axis="X", at=(L / 2 + 0.06, 0.0, R), chamfer=0.01)
    collar = K.cyl("collar", 0.055, 0.03, 24, M["steel"], axis="X", at=(L / 2 + 0.035, 0.0, R))
    parts += [mouth, collar]
    return parts, {"name": "Lifting bag (laid and blown up)", "grip": "not held: laid under a truck", "lying": "as fitted", "zoom": 1.4, "fitted": True}


# ---------------------------------------------------------------------------------------------
# Supplies and equipment sold in the parts book (Data/Shop/shop.json) or kept in the backpack, which
# were engine boxes until 2026-11-30 (the person: "a grey box has been delivered which should
# obviously have looked like the item"). Nothing here is dressing: each is a thing the game spawns.

def dispersant_label():
    w, h = 0.2105, 0.13
    blue, wht, yel, blk = (0.06, 0.18, 0.50), (0.93, 0.93, 0.90), (0.95, 0.75, 0.10), (0.03, 0.03, 0.03)
    items = [("rect", (0, 0, w, h), blue),
             ("rect", (0, 0.070, w, 0.106), wht),
             ("rect", (0, 0.067, w, 0.070), yel), ("rect", (0, 0.106, w, 0.109), yel),
             ("text", "KINTYRE", (w * 0.27, 0.119), 0.011, wht, True),
             ("text", "WATER DISPERSANT", (w * 0.27, 0.088), 0.0088, blue, True),
             ("text", "DRIVES OUT DAMP FROM", (w * 0.27, 0.056), 0.0062, wht, False),
             ("text", "STARTERS, PLUGS & LEADS", (w * 0.27, 0.047), 0.0062, wht, False),
             ("text", "300 ml", (w * 0.27, 0.022), 0.008, wht, True),
             ("text", "Spray on the wet part, wait a minute,", (w * 0.77, 0.060), 0.0045, wht, False),
             ("text", "then try her again.", (w * 0.77, 0.053), 0.0045, wht, False),
             ("text", "Extremely flammable aerosol.", (w * 0.77, 0.040), 0.0042, wht, False),
             ("rect", (w * 0.69, 0.012, w * 0.85, 0.026), wht)]
    for k in range(18):
        items.append(("rect", (w * 0.695 + k * w * 0.0085, 0.014, w * 0.695 + k * w * 0.0085 + w * (0.003 if k % 3 else 0.005), 0.024), blk))
    return K.label_image("dispersant_label", 2048, 1264, w, h, blue, items, os.path.join(LABELS, "dispersant_label.png")), w, h


def build_dispersant(M):
    # The oil can's aerosol in blue: a can of water dispersant with its straw.
    return build_oilcan(M, dispersant_label, "blueplastic",
                        {"name": "Water dispersant", "grip": "the middle of the can", "lying": "on its side", "upright": True})


def build_torch(M):
    """A rubber-armoured inspection torch, 21 cm: a ribbed black grip, a flared head with a chrome
    bezel round the lens, a rubber switch on top and a lanyard at its tail. Held round the middle,
    shining +x."""
    def ribs(t, h, r):
        return r * (1.0 - 0.06 * (0.5 + 0.5 * math.cos(2 * math.pi * h / 0.008))) if -0.07 < h < 0.035 else r
    prof = [(0, -0.105), (0.012, -0.105), (0.0165, -0.101), (0.0170, -0.092), (0.0160, -0.088),
            (0.0160, 0.040), (0.0175, 0.050), (0.0235, 0.074), (0.0245, 0.080), (0.0245, 0.096),
            (0.0215, 0.098), (0.0200, 0.098), (0.0200, 0.094), (0, 0.094)]
    body = K.lathe("body", prof, 64, M["blacksteel"], axis="X", rfunc=ribs, smooth=30)
    K.paint_faces(body, M["rubber"], lambda c: -0.072 < c.x < 0.037)
    bezel = K.tube_ring("bezel", 0.0255, 0.0198, 0.008, 64, M["chrome"], axis="X", at=(0.0955, 0, 0))
    lens = K.cyl("lens", 0.0203, 0.002, 48, M["lens"], axis="X", at=(0.0952, 0, 0))
    led = K.cyl("led", 0.004, 0.003, 16, M["white"], axis="X", at=(0.0945, 0, 0))
    switch = K.cyl("switch", 0.0065, 0.008, 24, M["rubber"], at=(0.018, 0, 0.0155), chamfer=0.002)
    loop = K.pipe("lanyard", [(-0.103, 0.0, 0.004), (-0.125, 0.0, 0.018), (-0.15, 0.0, 0.0), (-0.125, 0.0, -0.018), (-0.103, 0.0, -0.004)], 0.0022, M["black"], segs_per=8)
    return [body, bezel, lens, led, switch, loop], {"name": "Torch", "grip": "round its middle", "lying": "on its side"}


def compass_card(d):
    """The compass's card (the person, 3 Dec 2026: "Add a compass to the players tool set"): a ring of
    degrees, the four cardinal letters and the four between, north in red. u along +x, v along +y."""
    wht, blk, red, grey = (0.93, 0.92, 0.86), (0.04, 0.04, 0.04), (0.78, 0.08, 0.05), (0.45, 0.45, 0.44)
    c = (d / 2, d / 2)
    items = [("rect", (0, 0, d, d), wht)]
    for k in range(0, 72):
        a = -k * 5
        major = k % 6 == 0
        items.append(("tick", c, d * (0.38 if major else 0.42), d * 0.47, a, d * (0.010 if major else 0.005), blk))
    for name, deg, size in (("N", 0, 0.13), ("E", 90, 0.11), ("S", 180, 0.11), ("W", 270, 0.11),
                            ("NE", 45, 0.06), ("SE", 135, 0.06), ("SW", 225, 0.06), ("NW", 315, 0.06)):
        a = math.radians(-deg)   # (north along the tool's +x, east to its right, -y)
        r = d * 0.28
        items.append(("text", name, (c[0] + r * math.cos(a), c[1] + r * math.sin(a)), d * size, red if name == "N" else blk, True))
    items.append(("ring", c, d * 0.47, d * 0.48, grey))
    return items


def build_compass(M):
    """A pocket compass, 58 mm across: a brass case with a bail to hang it by, a printed card under the
    bezel (no glass drawn: the baked look has no see-through), a red and white needle on a jewel, a knurled bezel. Lies flat in the palm, north (+x) ahead."""
    R = 0.029
    case = K.lathe("case", [(0, -0.006), (R - 0.002, -0.006), (R, -0.004), (R, 0.004), (R - 0.0015, 0.0055),
                            (R - 0.0035, 0.0055), (R - 0.0035, 0.002), (0, 0.002)], 96, M["brass"])
    bezel = K.tube_ring("bezel", R + 0.0008, R - 0.003, 0.003, 96, M["brass"], at=(0, 0, 0.0066))
    img = K.label_image("compass_card", 768, 768, 0.048, 0.048, (0.93, 0.92, 0.86), compass_card(0.048), os.path.join(LABELS, "compass_card.png"))
    cmat = K.m_image("ccard", img, "Label", rough=0.4)
    card = K.cyl("card", R - 0.0036, 0.001, 96, M["white"], at=(0, 0, 0.0027))
    K.paint_faces(card, cmat, lambda c: c.z > 0.003)
    K.uv_planar(card, "Label", (-0.024, -0.024, 0), (1, 0, 0), (0, 1, 0), 0.048, 0.048, lambda c: c.z > 0.003)
    north = K.extrude_outline("needleN", [(0.0, -0.0022), (0.019, 0.0), (0.0, 0.0022)], 0.0006, M["redplastic"], at=(0, 0, 0.0042))
    south = K.extrude_outline("needleS", [(-0.0005, -0.0021), (-0.019, 0.0), (-0.0005, 0.0021)], 0.0006, M["white"], at=(0, 0, 0.0041))
    hub = K.cyl("jewel", 0.0018, 0.0014, 24, M["chrome"], at=(0, 0, 0.0048))
    lug = K.cyl("lug", 0.0035, 0.006, 24, M["brass"], axis="X", at=(-(R + 0.002), 0, 0.0))
    bail = K.tube_ring("bail", 0.0065, 0.0045, 0.0018, 32, M["brass"], axis="Y", at=(-(R + 0.008), 0, 0.0))
    return [case, bezel, card, north, south, hub, lug, bail], {"name": "Compass", "grip": "flat in the palm", "lying": "flat"}


# The compass held up to read (hold K, on foot or driving: Compass/DIHandCompass, Docs/Ping.md) is the same pocket
# compass in two pieces, so its card can swing round to north: the case ("compassCase": brass case, bezel, bail and a
# lubber mark at the front, +x, where you read your heading) and the floating card ("compassCard": the printed card
# with the needle and jewel on it), both about the compass's middle, the card turning about +z. Not held as tools
# of their own ("fitted"): Kit/DIKitItem loads them as /Game/Tools/SM_CompassCase and SM_CompassCard.
def build_compass_case(M):
    R = 0.029
    case = K.lathe("case", [(0, -0.006), (R - 0.002, -0.006), (R, -0.004), (R, 0.004), (R - 0.0015, 0.0055),
                            (R - 0.0035, 0.0055), (R - 0.0035, 0.002), (0, 0.002)], 96, M["brass"])
    bezel = K.tube_ring("bezel", R + 0.0008, R - 0.003, 0.003, 96, M["brass"], at=(0, 0, 0.0066))
    lug = K.cyl("lug", 0.0035, 0.006, 24, M["brass"], axis="X", at=(-(R + 0.002), 0, 0.0))
    bail = K.tube_ring("bail", 0.0065, 0.0045, 0.0018, 32, M["brass"], axis="Y", at=(-(R + 0.008), 0, 0.0))
    # (The lubber mark: a red-orange pointer from the case's wall at the front, over the card's edge and under the
    # bezel's lip, so the bearing you face is the one on the card under it.)
    lubber = K.extrude_outline("lubber", [(R - 0.0025, 0.0016), (R - 0.0075, 0.0), (R - 0.0025, -0.0016)], 0.0007, M["redplastic"], at=(0, 0, 0.0052))
    return [case, bezel, lug, bail, lubber], {"name": "Compass case (held up to read)", "grip": "not held: the hand compass's case",
                                              "lying": "flat", "fitted": True}


def build_compass_card(M):
    R = 0.029
    img = K.label_image("compass_card", 768, 768, 0.048, 0.048, (0.93, 0.92, 0.86), compass_card(0.048), os.path.join(LABELS, "compass_card.png"))
    cmat = K.m_image("ccard", img, "Label", rough=0.4)
    card = K.cyl("card", R - 0.0036, 0.001, 96, M["white"], at=(0, 0, 0.0027))
    K.paint_faces(card, cmat, lambda c: c.z > 0.003)
    K.uv_planar(card, "Label", (-0.024, -0.024, 0), (1, 0, 0), (0, 1, 0), 0.048, 0.048, lambda c: c.z > 0.003)
    north = K.extrude_outline("needleN", [(0.0, -0.0022), (0.019, 0.0), (0.0, 0.0022)], 0.0006, M["redplastic"], at=(0, 0, 0.0042))
    south = K.extrude_outline("needleS", [(-0.0005, -0.0021), (-0.019, 0.0), (-0.0005, 0.0021)], 0.0006, M["white"], at=(0, 0, 0.0041))
    hub = K.cyl("jewel", 0.0018, 0.0014, 24, M["chrome"], at=(0, 0, 0.0048))
    return [card, north, south, hub], {"name": "Compass card (swings to north)", "grip": "not held: turns in the hand compass's case",
                                      "lying": "flat", "fitted": True}


def booster_label():
    w, h = 0.15, 0.05
    blk, yel, wht = (0.03, 0.03, 0.03), (0.85, 0.6, 0.04), (0.9, 0.9, 0.88)
    items = [("rect", (0, 0, w, h), blk),
             ("text", "JUMP START", (w * 0.5, 0.034), 0.010, yel, True),
             ("text", "12 V  /  24 V   1800 A", (w * 0.5, 0.017), 0.0065, wht, False),
             ("text", "RED +   BLACK -", (w * 0.5, 0.007), 0.0045, wht, False)]
    return K.label_image("booster_label", 1200, 400, w, h, blk, items, os.path.join(LABELS, "booster_label.png")), w, h


def build_booster(M):
    """A 12/24 V jump-start pack, 9 kg: a yellow moulded case on a black rubber base, a carry handle
    on top (the grip), a charge gauge, a switch and a printed panel on its front, and its two heavy
    leads wound round the hooks at its ends, the red and black clamps parked on them."""
    parts = []
    case = K.extrude_outline("case", K.rounded_rect(0.30, 0.20, 0.03), 0.24, M["yellowplastic"], at=(0, 0, -0.155), bev=0.008, segs=3)
    base = K.extrude_outline("base", K.rounded_rect(0.31, 0.21, 0.035), 0.03, M["rubber"], at=(0, 0, -0.272), bev=0.005)
    handle = K.pipe("handle", [(-0.09, 0.0, -0.045), (-0.075, 0.0, -0.005), (0.0, 0.0, 0.012), (0.075, 0.0, -0.005), (0.09, 0.0, -0.045)], 0.014, M["plastic"], segs_per=10)
    parts += [case, base, handle]
    # The front panel: a black plate set into the case, printed, with the gauge and the switch on it.
    img, lw, lh = booster_label()
    label = K.m_image("booster_label", img, "Label", rough=0.45)
    panel = K.box("panel", (0.17, 0.008, 0.12), at=(0, -0.1005, -0.13), mat=M["plastic"], bev=0.002)
    K.paint_faces(panel, label, lambda c: c.y < -0.104 and c.z < -0.145)
    K.uv_planar(panel, "Label", (-lw / 2, -0.1045, -0.188), (1, 0, 0), (0, 0, 1), lw, lh, lambda c: c.y < -0.104 and c.z < -0.145)
    gauge = K.cyl("gauge", 0.024, 0.008, 40, M["chrome"], axis="Y", at=(-0.04, -0.105, -0.11), chamfer=0.002)
    dial = K.cyl("dial", 0.019, 0.002, 40, M["white"], axis="Y", at=(-0.04, -0.1085, -0.11))
    needle = K.box("needle", (0.002, 0.0012, 0.016), at=(-0.04, -0.1098, -0.104), mat=M["red"], rot=(0, 35, 0))
    rocker = K.box("rocker", (0.022, 0.012, 0.03), at=(0.035, -0.1065, -0.11), mat=M["redplastic"], bev=0.002)
    socket = K.cyl("socket", 0.011, 0.01, 24, M["plastic"], axis="Y", at=(0.07, -0.1057, -0.11))
    parts += [panel, gauge, dial, needle, rocker, socket]
    # The leads: out of the top at each end, wound round a hook on the end, the clamp hung below.
    for sx, clamp_mat in ((1, M["redplastic"]), (-1, M["plastic"])):
        hook = K.box("hook", (0.03, 0.08, 0.03), at=(sx * 0.152, 0, -0.07), mat=M["plastic"], bev=0.006)
        lead = K.pipe("lead", [(sx * 0.11, 0.05, -0.04), (sx * 0.15, 0.06, -0.025), (sx * 0.175, 0.03, -0.06), (sx * 0.175, -0.03, -0.075),
                                (sx * 0.17, -0.06, -0.055), (sx * 0.178, 0.0, -0.09), (sx * 0.172, 0.02, -0.14)], 0.007, M["rubber"], segs_per=10)
        jaw_a = K.box("jaw", (0.018, 0.035, 0.10), at=(sx * 0.172, 0.012, -0.19), mat=clamp_mat, bev=0.005, rot=(8, 0, 0))
        jaw_b = K.box("jaw", (0.018, 0.035, 0.10), at=(sx * 0.172, -0.012, -0.19), mat=clamp_mat, bev=0.005, rot=(-8, 0, 0))
        teeth = K.box("teeth", (0.014, 0.03, 0.03), at=(sx * 0.172, 0.0, -0.245), mat=M["copper"], bev=0.002)
        spring = K.cyl("spring", 0.006, 0.05, 16, M["steel"], axis="Y", at=(sx * 0.172, 0, -0.175))
        parts += [hook, lead, jaw_a, jaw_b, teeth, spring]
    return parts, {"name": "Booster pack", "grip": "the carry handle", "lying": "upright", "upright": True, "zoom": 1.8}


def battery_label():
    w, h = 0.30, 0.10
    blk, wht, red = (0.04, 0.04, 0.045), (0.9, 0.9, 0.88), (0.6, 0.06, 0.04)
    items = [("rect", (0, 0, w, h), wht),
             ("rect", (0, 0.062, w, 0.092), red),
             ("text", "KINTYRE HEAVY DUTY", (w * 0.5, 0.075), 0.014, wht, True),
             ("text", "12 V   143 Ah   900 A", (w * 0.5, 0.042), 0.011, blk, True),
             ("text", "Commercial and plant. Keep upright. Charge before use.", (w * 0.5, 0.020), 0.0055, blk, False)]
    return K.label_image("battery_label", 1500, 500, w, h, wht, items, os.path.join(LABELS, "battery_label.png")), w, h


def build_batteries(M):
    """A pair of charged 12 V heavy-duty truck batteries (two in series make the 24 V the big trucks
    want), side by side: black cases with their lids, six cell caps each, lead posts (the plus under a
    red cover), a printed label on the outer side and a rope carry handle across each. The grip is
    between the two handles."""
    parts = []
    img, lw, lh = battery_label()
    label = K.m_image("battery_label", img, "Label", rough=0.45)
    for k, sy in enumerate((1, -1)):
        y = sy * 0.116
        case = K.box("case", (0.51, 0.22, 0.22), at=(0, y, -0.15), mat=M["batterycase"], bev=0.006)
        outer = lambda c, sy=sy: c.y * sy > 0.224 and -0.24 < c.z < -0.06 and abs(c.x) < 0.17
        K.paint_faces(case, label, outer)
        K.uv_planar(case, "Label", (sy * lw / 2, y + sy * 0.11, -0.20), (-sy, 0, 0), (0, 0, 1), lw, lh, outer)
        lid = K.box("lid", (0.514, 0.224, 0.032), at=(0, y, -0.031), mat=M["darkgrey"], bev=0.004)
        parts += [case, lid]
        for i in range(6):
            parts.append(K.cyl("cellcap", 0.012, 0.008, 20, M["plastic"], at=(-0.15 + 0.06 * i, y, -0.0135), chamfer=0.002))
        for sx, plus in ((0.215, True), (-0.215, False)):
            post = K.lathe("post", [(0.0, -0.02), (0.0105, -0.02), (0.0095, 0.004), (0.0, 0.004)], 24, M["lead"])
            K.place(post, loc=(sx, y - sy * 0.06, 0))
            parts.append(post)
            if plus:
                cover = K.lathe("cover", [(0.0, -0.016), (0.019, -0.016), (0.018, 0.0), (0.012, 0.012), (0.0, 0.014)], 24, M["redplastic"])
                K.place(cover, loc=(sx, y - sy * 0.06, 0))
                parts.append(cover)
        rope = K.pipe("handle", [(0.0, y - 0.09, -0.02), (0.0, y - 0.06, 0.03), (0.0, y, 0.045), (0.0, y + 0.06, 0.03), (0.0, y + 0.09, -0.02)], 0.007, M["hemp"], segs_per=10)
        lugs = [K.box("lug", (0.03, 0.02, 0.02), at=(0.0, y + d * 0.09, -0.018), mat=M["plastic"], bev=0.004) for d in (1, -1)]
        parts += [rope] + lugs
    return parts, {"name": "Charged batteries", "grip": "the carry handles", "lying": "upright", "upright": True, "zoom": 1.7}


def build_plate(M):
    """A steel plate as bought for welding over a rust hole (Weld/, Docs/Weld.md): a 30 cm square of
    1.5 mm sheet in its mill scale, the edges sheared bright, chalk marks on it, and a welder's magnetic
    sheet handle stuck near one edge to hold it up to the hole by (a 1.5 mm sheet can't be gripped: the
    fingers would go through it). The origin is the handle's bar (the grip), the plate ahead (+x)."""
    t = 0.0015
    bx, bz = 0.06, 0.068   # the bar, from the plate's near edge and above its top
    plate = K.box("plate", (0.30, 0.30, t), at=(0.15, 0, 0), mat=M["millscale"], bev=0.0003, segs=1)
    K.paint_faces(plate, M["satin"], lambda c: abs(c.z) < t * 0.4)
    marks = [K.box("chalk", (0.11, 0.004, 0.0003), at=(0.16, 0.08, t / 2 + 0.00005), mat=M["chalk"], rot=(0, 0, 8)),
             K.box("chalk", (0.05, 0.004, 0.0003), at=(0.22, -0.06, t / 2 + 0.00005), mat=M["chalk"], rot=(0, 0, -50)),
             K.box("chalk", (0.025, 0.004, 0.0003), at=(0.20, -0.075, t / 2 + 0.00005), mat=M["chalk"], rot=(0, 0, 40))]
    # The magnet: a red block on the plate (its foot a hair into the sheet), two posts and the bar.
    magnet = K.box("magnet", (0.05, 0.19, 0.024), at=(bx, 0, t / 2 + 0.0118), mat=M["red"], bev=0.003)
    posts = [K.cyl("post", 0.006, 0.046, 16, M["satin"], at=(bx, sy * 0.082, t / 2 + 0.044)) for sy in (1, -1)]
    bar = K.cyl("bar", 0.011, 0.18, 32, M["rubber"], axis="Y", at=(bx, 0, bz))
    objs = [plate] + marks + [magnet] + posts + [bar]
    for o in objs:
        K.place(o, loc=(-bx, 0, -bz))
    return objs, {"name": "Steel plate", "grip": "its magnetic handle", "lying": "flat", "zoom": 1.6}

def job_card_label():
    """The job card's print (the fault-finding board's card, Docs/Diagnosis.md): its heading, the truck,
    what she does, ruled lines for the questions and answers, and tick boxes."""
    w, h = 0.20, 0.28
    ink, paper, blue = (0.05, 0.05, 0.06), (0.92, 0.91, 0.86), (0.10, 0.18, 0.40)
    items = [("rect", (0, 0, w, h), paper),
             ("rect", (0, h - 0.044, w, h - 0.022), blue),
             ("text", "JOB CARD", (w * 0.5, h - 0.038), 0.013, paper, True),
             ("text", "Truck ..........   Bay ....", (w * 0.5, h - 0.060), 0.0075, ink, False),
             ("text", "She ......................", (w * 0.5, h - 0.075), 0.0075, ink, False)]
    for k in range(9):
        y = h - 0.098 - 0.019 * k
        items.append(("rect", (0.012, y, w - 0.040, y + 0.0008), ink))
        items.append(("rect", (w - 0.030, y, w - 0.018, y + 0.012), ink))
        items.append(("rect", (w - 0.0292, y + 0.0008, w - 0.0188, y + 0.0112), paper))
    items.append(("text", "Found: ..................", (w * 0.5, 0.020), 0.0075, ink, False))
    return K.label_image("job_card", 1000, 1400, w, h, paper, items, os.path.join(LABELS, "job_card.png")), w, h


def build_clipboard(M):
    """The fault-finding board's clipboard (Docs/Diagnosis.md "The fault-finding board"), the card taken out
    to a truck in the field: a 23 x 32 cm hardboard clipboard with a printed job card under a steel spring
    clip, a pencil lying on it, and a moulded black carry handle standing off the clip, as site clipboards
    have. Held by the handle's bar (the grip, along y), the board ahead of it (-x) lying flat, face up."""
    parts = []
    zb = -0.012                         # the board's face
    board = K.box("board", (0.32, 0.23, 0.004), at=(-0.215, 0, zb - 0.002), mat=M["timber"], bev=0.0015)
    img, lw, lh = job_card_label()
    label = K.m_image("job_card", img, "Label", rough=0.7, scuffs=0.2)
    card = K.box("card", (0.29, 0.205, 0.0006), at=(-0.22, 0, zb + 0.0005), mat=M["white"])
    top = lambda c: c.z > zb + 0.0007
    K.paint_faces(card, label, top)
    K.uv_planar(card, "Label", (-0.362, lw / 2, zb + 0.0008), (0, -1, 0), (1, 0, 0), lw, lh, top)
    clip = K.box("clip", (0.035, 0.12, 0.003), at=(-0.08, 0, zb + 0.0008 + 0.0017), mat=M["satin"], bev=0.001)
    roll = K.cyl("roll", 0.005, 0.124, 24, M["chrome"], axis="Y", at=(-0.062, 0, zb + 0.004))
    pencil = K.cyl("pencil", 0.0036, 0.15, 6, M["yellowplastic"], axis="X", at=(-0.235, 0.088, zb + 0.0008 + 0.0038))
    tip = K.lathe("tip", [(0.0, 0.0), (0.0036, 0.0), (0.0, 0.016)], 12, M["hickory"], axis="X")
    K.place(tip, loc=(-0.309, 0.088, zb + 0.0008 + 0.0038), rot=(0, 0, 180))
    rubber = K.cyl("rubber", 0.0034, 0.012, 12, M["redplastic"], axis="X", at=(-0.1535, 0.088, zb + 0.0008 + 0.0038))
    handle = K.pipe("handle", [(-0.060, -0.062, zb + 0.004), (-0.032, -0.062, -0.002), (-0.010, -0.060, 0.0), (0.0, -0.048, 0.0),
                               (0.0, 0.0, 0.0), (0.0, 0.048, 0.0), (-0.010, 0.060, 0.0), (-0.032, 0.062, -0.002), (-0.060, 0.062, zb + 0.004)],
                    0.0072, M["plastic"], segs_per=8)
    parts += [board, card, clip, roll, pencil, tip, rubber, handle]
    return parts, {"name": "Clipboard", "grip": "its carry handle", "lying": "flat, face up", "zoom": 1.6}


# ---------------------------------------------------------------------------------------------
# The engine's test tools (fault-finding stage D3, Docs/EngineFaults.md "The tests"): the test oil
# gauge, the spark tester, the timing light, the feeler gauges, the compression tester, the listening
# rod and the thermometer. Each but the feeler gauges is held like the torch, round a ribbed rubber grip
# along x (GRIP_R round, from x -0.078 to 0.040), its working end ahead (+x) and what you read at the back,
# tipped toward your eye. Nothing else stands within 3 cm of the grip under the hand (grip_test).

GRIP_R = 0.0158


def ribbed_grip(M, mat=None, r=GRIP_R, x0=-0.078, x1=0.040):
    def ribs(t, h, rr):
        return rr * (1.0 - 0.06 * (0.5 + 0.5 * math.cos(2 * math.pi * h / 0.008))) if x0 + 0.006 < h < x1 - 0.006 else rr
    prof = [(0, x0), (r - 0.003, x0), (r, x0 + 0.003), (r, x1 - 0.003), (r - 0.003, x1), (0, x1)]
    return K.lathe("grip", prof, 64, mat or M["rubber"], axis="X", rfunc=ribs, smooth=30)


def dial_face(d, top, step, unit, red_from=None, sub=5, label=""):
    """A round gauge's printed face: 0..top over 270 degrees, a number every step, sub ticks between,
    a red band from red_from (or none) and the unit and a maker's line."""
    wht, blk, red = (0.93, 0.92, 0.88), (0.03, 0.03, 0.03), (0.75, 0.08, 0.05)
    c = (d / 2, d / 2)
    items = [("rect", (0, 0, d, d), wht)]
    n = int(round(top / step)) * sub
    for k in range(0, n + 1):
        v = top * k / n
        a = 225 - 270 * v / top
        major = k % sub == 0
        items.append(("tick", c, d * (0.36 if major else 0.40), d * 0.46, a, d * (0.012 if major else 0.006), blk))
        if major:
            r = d * 0.29
            txt = ("%g" % v)
            items.append(("text", txt, (c[0] + r * math.cos(math.radians(a)), c[1] + r * math.sin(math.radians(a))), d * 0.075, blk, True))
    items.append(("ring", c, d * 0.46, d * 0.47, blk, -45, 225))
    if red_from is not None:
        a0 = 225 - 270 * red_from / top
        items.append(("ring", c, d * 0.44, d * 0.47, red, -45, a0) if red_from > top / 2 else ("ring", c, d * 0.44, d * 0.47, red, a0, 225))
    items.append(("text", unit, (c[0], c[1] - d * 0.2), d * 0.08, blk, True))
    if label:
        items.append(("text", label, (c[0], c[1] + d * 0.17), d * 0.05, blk, False))
    return items


def dial(M, name, d, face_items, needle_at, bezel=None):
    """A round gauge facing +z, its face's middle at the origin: a chrome case, the printed face, a red
    needle at needle_at (0..1 of the sweep) and a hub. Returns the pieces."""
    r = d / 2
    img = K.label_image(name, 768, 768, d, d, (0.93, 0.92, 0.88), face_items, os.path.join(LABELS, name + ".png"))
    gmat = K.m_image(name, img, "Label", rough=0.25)
    rc = r + 0.0035
    house = K.lathe(name + "_case", [(0, -0.022), (rc - 0.004, -0.022), (rc, -0.018), (rc, 0.0), (rc + 0.001, 0.0005), (rc + 0.001, 0.0035),
                                     (r - 0.0004, 0.0035), (r - 0.0004, 0.0015), (0, 0.0015)], 80, bezel or M["chrome"])
    face = K.cyl(name + "_face", r - 0.0004 + 0.0001, 0.002, 80, M["white"], at=(0, 0, 0.001))
    K.paint_faces(face, gmat, lambda c: c.z > 0.0015)
    K.uv_planar(face, "Label", (-r, -r, 0), (1, 0, 0), (0, 1, 0), d, d, lambda c: c.z > 0.0015)
    needle = K.extrude_outline(name + "_needle", [(-r * 0.2, -0.0009), (r * 0.82, -0.0002), (r * 0.82, 0.0002), (-r * 0.2, 0.0009)], 0.0005, M["redplastic"], at=(0, 0, 0.0025))
    K.place(needle, rot=(0, 0, 225 - 270 * needle_at))
    hub = K.cyl(name + "_hub", r * 0.08, 0.0012, 16, M["plastic"], at=(0, 0, 0.0028))
    return [house, face, needle, hub]


def at_back(objs, x, tilt=50.0, z=0.0):
    """Stand a +z-facing piece at the grip's back end, its face tipped back toward the eye (up and -x)."""
    for o in objs:
        K.place(o, rot=(0, -tilt, 0))
        K.place(o, loc=(x, 0, z))


def hose_gauge(M, name, top, step, unit, red_from, needle_at, label, end):
    """The test oil gauge and the compression tester: a 63 mm gauge on the grip's back end, a braided
    hose from its front coiled out ahead to the adapter that screws in (end: 'oil' a brass gallery
    union; 'comp' a long rigid extension ending in a rubber cone and a plug thread)."""
    d = 0.063
    parts = [ribbed_grip(M)]
    # The gauge's stem, out of the grip's back, and the gauge on it.
    stem = K.cyl(name + "_stem", 0.0055, 0.03, 6, M["brass"], axis="X", at=(-0.090, 0, 0))
    K.flat(stem)
    parts.append(stem)
    g = dial(M, name, d, dial_face(d, top, step, unit, red_from, label=label), needle_at)
    for o in g:
        K.place(o, loc=(0, 0, 0.022))   # (the case's back on the stem)
    at_back(g, -0.105 - 0.014, tilt=60.0, z=0.0)
    parts += g
    if end == "comp":
        # The release button on the gauge's side, red.
        btn = K.cyl(name + "_release", 0.005, 0.012, 24, M["redplastic"], axis="Y", at=(-0.122, 0.037, 0.0), chamfer=0.0015)
        parts.append(btn)
    # The ferrule at the grip's front, and the hose.
    fer = K.cyl(name + "_ferrule", 0.0085, 0.018, 6, M["brass"], axis="X", at=(0.048, 0, 0))
    K.flat(fer)
    parts.append(fer)
    if end == "oil":
        hose = K.pipe(name + "_hose", [(0.056, 0, 0), (0.12, 0.0, 0.005), (0.20, 0.03, 0.0), (0.24, 0.08, -0.01), (0.20, 0.12, -0.015),
                                       (0.12, 0.11, -0.02), (0.10, 0.07, -0.022), (0.15, 0.05, -0.024), (0.22, 0.05, -0.024)], 0.0048, M["steel"], res=10)
        union = K.lathe(name + "_union", [(0, 0), (0.0062, 0), (0.0062, 0.010), (0.0050, 0.012), (0.0050, 0.022), (0.0035, 0.023), (0, 0.023)], 6, M["brass"], axis="X", smooth=None)
        K.flat(union)
        K.place(union, loc=(0.218, 0.05, -0.024))
        parts += [hose, union]
    else:
        hose = K.pipe(name + "_hose", [(0.056, 0, 0), (0.12, 0.0, 0.004), (0.18, 0.02, 0.0), (0.22, 0.04, -0.006), (0.27, 0.045, -0.01)], 0.0045, M["rubber"], res=10)
        ext = K.lathe(name + "_ext", [(0, 0), (0.0042, 0), (0.0042, 0.12), (0.0060, 0.123), (0.0060, 0.135), (0.0035, 0.142), (0.0028, 0.158), (0, 0.16)], 32, M["chrome"], axis="X")
        K.paint_faces(ext, M["rubber"], lambda c: c.x > 0.122)
        K.place(ext, loc=(0.266, 0.045, -0.01))
        parts += [hose, ext]
    return parts


def build_oil_gauge(M):
    """The test oil gauge: a 0-7 bar gauge on a grip, a braided hose and a brass union that goes in her
    oil gallery where her sender comes out."""
    parts = hose_gauge(M, "oilgauge_face", 7, 1, "bar", None, 0.43, "OIL", "oil")
    return parts, {"name": "Test oil gauge", "grip": "its rubber grip", "lying": "on its side", "zoom": 1.6}


def build_compression_tester(M):
    """The compression tester: a 0-40 bar gauge with a release button, a rubber hose and a long rigid
    extension with a rubber cone that's held in a plug hole while she cranks."""
    parts = hose_gauge(M, "compression_face", 40, 10, "bar", None, 0.6, "COMPRESSION", "comp")
    return parts, {"name": "Compression tester", "grip": "its rubber grip", "lying": "on its side", "zoom": 1.6}


def build_spark_tester(M):
    """The spark tester: an in-line tester, a clear barrel with its neon behind a window at the back, a
    plug boot ahead for the lead to go on, a plug terminal behind and an earth lead and clip."""
    parts = [ribbed_grip(M, M["blueplastic"])]
    # The window and its neon at the back.
    win = K.lathe("sparkwin", [(0, -0.120), (0.0095, -0.120), (0.0118, -0.117), (0.0118, -0.082), (0.0140, -0.079), (0, -0.079)], 48, M["glass"], axis="X")
    neon = K.cyl("neon", 0.0045, 0.028, 24, M["amber"], axis="X", at=(-0.100, 0, 0))
    term = K.lathe("sparkterm", [(0, -0.150), (0.0025, -0.150), (0.0032, -0.144), (0.0024, -0.140), (0.0024, -0.121), (0, -0.121)], 24, M["chrome"], axis="X")
    # The boot ahead, red rubber, and the spring terminal in it.
    boot = K.lathe("sparkboot", [(0, 0.039), (0.0135, 0.039), (0.0105, 0.050), (0.0085, 0.085), (0.0070, 0.098), (0.0035, 0.098), (0.0035, 0.092), (0, 0.092)], 48, M["redplastic"], axis="X")
    # The earth lead, from under the back, to a croc clip.
    lead = K.pipe("earthlead", [(-0.088, 0, -0.012), (-0.10, 0, -0.035), (-0.06, 0.0, -0.06), (0.02, 0.0, -0.065), (0.08, 0.01, -0.06)], 0.0022, M["plastic"], res=8)
    clip = K.box("croc", (0.035, 0.008, 0.009), at=(0.098, 0.01, -0.06), mat=M["redplastic"], bev=0.002)
    jaw = K.box("crocjaw", (0.014, 0.006, 0.004), at=(0.121, 0.01, -0.06), mat=M["chrome"], bev=0.001)
    parts += [win, neon, term, boot, lead, clip, jaw]
    return parts, {"name": "Spark tester", "grip": "its barrel", "lying": "on its side", "zoom": 1.8}


def build_timing_light(M):
    """The timing light: a strobe in a black barrel, its lens ahead, a pistol-free tube held like a torch,
    the inductive clamp and the two battery leads coming out of its back."""
    parts = [ribbed_grip(M)]
    head = K.lathe("tlhead", [(0, 0.038), (0.0165, 0.038), (0.019, 0.048), (0.030, 0.078), (0.031, 0.090), (0.031, 0.112), (0.027, 0.115), (0, 0.115)], 64, M["plastic"], axis="X")
    bezel = K.tube_ring("tlbezel", 0.0318, 0.0255, 0.008, 64, M["chrome"], axis="X", at=(0.113, 0, 0))
    lens = K.cyl("tllens", 0.026, 0.002, 48, M["lens"], axis="X", at=(0.1155, 0, 0))
    tube = K.cyl("tltube", 0.008, 0.012, 24, M["amber"], axis="X", at=(0.1162, 0, 0))
    back = K.lathe("tlback", [(0, -0.096), (0.012, -0.096), (0.0158, -0.090), (0.0158, -0.077), (0, -0.077)], 48, M["plastic"], axis="X")
    parts += [head, bezel, lens, tube, back]
    # Three leads out of the back: red and black to croc clips, the inductive clamp on a thicker one.
    for (y, mat, end) in ((0.006, M["redplastic"], "croc"), (-0.006, M["plastic"], "croc"), (0.0, M["plastic"], "clamp")):
        zz = -0.004 if end == "croc" else 0.006
        lead = K.pipe("tllead", [(-0.095, y, zz), (-0.13, y * 3, zz - 0.01), (-0.16, y * 8, -0.05), (-0.10, y * 10, -0.075), (0.00, y * 10, -0.08)],
                      0.0022 if end == "croc" else 0.0032, mat, res=8)
        parts.append(lead)
        if end == "croc":
            parts.append(K.box("tlcroc", (0.035, 0.008, 0.009), at=(0.018, y * 10, -0.08), mat=mat, bev=0.002))
        else:
            parts.append(K.box("tlclamp", (0.05, 0.022, 0.03), at=(0.025, 0.0, -0.085), mat=M["yellowplastic"], bev=0.004))
    return parts, {"name": "Timing light", "grip": "its barrel", "lying": "on its side", "zoom": 1.7}


def build_feeler_gauges(M):
    """A set of feeler gauges: twelve spring-steel blades, 0.05 to 0.60 mm, fanned out of a pressed steel
    holder from the pivot screw at its front. Held round the holder."""
    parts = []
    L, Wd, T = 0.112, 0.025, 0.014
    holder = K.extrude_outline("fgholder", K.rounded_rect(L, Wd, 0.005), T, M["blacksteel"], at=(-0.020, 0, 0), bev=0.0015)
    parts.append(holder)
    pivot = K.cyl("fgpivot", 0.0045, T + 0.004, 24, M["chrome"], at=(0.030, 0, 0))
    parts.append(pivot)
    # The blades, out of the holder's front in a fan, each on its own height (no two faces flush).
    n = 12
    for k in range(n):
        th = 0.00025 + 0.00003 * k
        zk = -T / 2 + 0.0012 + k * (T - 0.0024) / (n - 1)
        ang = -35 + 70 * k / (n - 1)
        bl = K.extrude_outline("blade", K.rounded_rect(0.10, 0.0125, 0.006, cx=0.05), th, M["polished"], at=(0, 0, 0))
        K.place(bl, rot=(0, 0, ang))
        K.place(bl, loc=(0.030, 0, zk))
        parts.append(bl)
    return parts, {"name": "Feeler gauges", "grip": "the holder", "lying": "flat"}


def build_listening_rod(M):
    """The listening rod: a 30 cm steel rod with a hardwood handle and a cupped ear piece at its back. The
    rod's point on a part, the cup to your ear: a knock, a tap or a whine comes up it."""
    parts = [ribbed_grip(M, M["hickory"])]
    cup = K.lathe("earcup", [(0, -0.081), (0.0090, -0.081), (0.0090, -0.088), (0.0160, -0.098), (0.0215, -0.110), (0.0225, -0.114),
                              (0.0195, -0.114), (0.0140, -0.104), (0.0, -0.104)], 64, M["plastic"], axis="X")
    ferrule = K.cyl("lrferrule", 0.0072, 0.016, 32, M["brass"], axis="X", at=(0.047, 0, 0), chamfer=0.0015)
    rod = K.lathe("lrrod", [(0, 0.050), (0.0032, 0.050), (0.0032, 0.33), (0.0018, 0.345), (0, 0.348)], 24, M["steel"], axis="X")
    parts += [cup, ferrule, rod]
    return parts, {"name": "Listening rod", "grip": "its wooden handle", "lying": "on its side", "zoom": 1.5}


def build_thermometer(M):
    """A probe thermometer: a yellow body, its display at the back reading 88 degrees, and a steel probe
    ahead that goes in her radiator's neck or against a hose."""
    parts = [ribbed_grip(M, M["yellowplastic"])]
    head = K.box("thhead", (0.05, 0.046, 0.030), at=(-0.105, 0, 0.002), mat=M["yellowplastic"], bev=0.006, segs=3)
    win = K.box("thwin", (0.030, 0.032, 0.002), at=(-0.105, 0, 0.0172), mat=M["lcd"])
    segs = []
    zz = 0.0182 + 0.00025   # (standing 0.1 mm off the glass)
    def seg(cx, cy, horiz, length):
        sx, sy = (0.0013, length) if horiz else (length, 0.0013)
        segs.append(K.box("thseg", (sx, sy, 0.0003), at=(cx, cy, zz), mat=M["seg"]))
    shapes = {"8": "abcdefg"}
    for i, d in enumerate("88"):
        y0 = 0.007 - i * 0.011
        x0 = -0.105
        hx, wy = 0.0075, 0.0038
        pos = {"a": (x0 + hx, y0, True), "g": (x0, y0, True), "d": (x0 - hx, y0, True),
               "f": (x0 + hx / 2, y0 + wy, False), "b": (x0 + hx / 2, y0 - wy, False),
               "e": (x0 - hx / 2, y0 + wy, False), "c": (x0 - hx / 2, y0 - wy, False)}
        for sname in shapes[d]:
            x, y, horiz = pos[sname]
            seg(x, y, horiz, 0.0062 if horiz else 0.0062)
    btn = K.cyl("thbtn", 0.0045, 0.004, 24, M["redplastic"], at=(-0.124, 0, 0.0175), chamfer=0.001)
    nose = K.lathe("thnose", [(0, 0.039), (0.0130, 0.039), (0.0090, 0.052), (0.0040, 0.058), (0, 0.058)], 48, M["yellowplastic"], axis="X")
    probe = K.lathe("thprobe", [(0, 0.055), (0.0022, 0.055), (0.0022, 0.17), (0.0008, 0.178), (0, 0.179)], 24, M["steel"], axis="X")
    parts += [head, win, btn, nose, probe] + segs
    return parts, {"name": "Thermometer", "grip": "its body", "lying": "on its side", "zoom": 1.6}
# Oil leaks you can trace (Docs/OilLeaks.md, the fault-finding board's D3L): the rag and the degreaser
# that show where the oil comes from, and the seals each leak is mended with, as the parts book sends
# them: a copper washer for the sump plug, the rocker cover's and the sump's gaskets, a head gasket set.

def degreaser_label():
    w, h = 0.2105, 0.13
    org, wht, blk, yel = (0.80, 0.30, 0.03), (0.95, 0.94, 0.90), (0.03, 0.03, 0.03), (0.98, 0.82, 0.10)
    items = [("rect", (0, 0, w, h), org),
             ("rect", (0, 0.070, w, 0.106), blk),
             ("rect", (0, 0.067, w, 0.070), yel), ("rect", (0, 0.106, w, 0.109), yel),
             ("text", "KINTYRE", (w * 0.27, 0.119), 0.011, blk, True),
             ("text", "ENGINE DEGREASER", (w * 0.27, 0.088), 0.0088, yel, True),
             ("text", "CUTS OIL AND GRIME", (w * 0.27, 0.056), 0.0062, wht, False),
             ("text", "OFF ENGINES & GEARBOXES", (w * 0.27, 0.047), 0.0062, wht, False),
             ("text", "500 ml", (w * 0.27, 0.022), 0.008, wht, True),
             ("text", "Spray on, leave a minute,", (w * 0.77, 0.060), 0.0045, wht, False),
             ("text", "hose or wipe off. Then run her", (w * 0.77, 0.053), 0.0045, wht, False),
             ("text", "and see what goes wet first.", (w * 0.77, 0.046), 0.0045, wht, False),
             ("rect", (w * 0.69, 0.012, w * 0.85, 0.026), wht)]
    for k in range(18):
        items.append(("rect", (w * 0.695 + k * w * 0.0085, 0.014, w * 0.695 + k * w * 0.0085 + w * (0.003 if k % 3 else 0.005), 0.024), blk))
    return K.label_image("degreaser_label", 2048, 1264, w, h, org, items, os.path.join(LABELS, "degreaser_label.png")), w, h


def build_degreaser(M):
    # The aerosol can in orange: engine degreaser, its straw in the spout.
    return build_oilcan(M, degreaser_label, "orangeplastic",
                        {"name": "Engine degreaser", "grip": "the middle of the can", "lying": "on its side", "upright": True},
                        shoulder="orange")


def build_rag(M):
    """A shop rag folded in four and bunched in the hand: 16 x 10 cm and 3 cm thick, red cotton gone dark
    with oil in patches, its edges frayed soft. Its wrinkles stay within 2.5 mm of its folded block, so the
    hand's hold fits it. The origin is its middle (the grip), the long way +x."""
    L, W, T = 0.16, 0.10, 0.03
    rag = K.box("rag", (L, W, T), mat=M["ragcloth"], bev=0.011, segs=4)
    # More faces to wrinkle: subdivide, then push each point a little in and out along its own normal.
    bm = bmesh.new()
    bm.from_mesh(rag.data)
    bmesh.ops.subdivide_edges(bm, edges=bm.edges[:], cuts=3, use_grid_fill=True)
    bm.to_mesh(rag.data)
    bm.free()

    def wrinkle(c):
        f = 0.0016 * math.sin(c.x * 95.0 + c.y * 31.0) * math.cos(c.y * 70.0) + 0.0008 * math.sin(c.x * 260.0 - c.y * 140.0)
        n = Vector((c.x / (L / 2), c.y / (W / 2), c.z / (T / 2)))
        # (Only across the faces it lies on: the top and bottom move up and down, the sides in and out.)
        if abs(n.z) >= max(abs(n.x), abs(n.y)):
            return Vector((c.x, c.y, c.z + f * (1 if c.z > 0 else -1)))
        if abs(n.x) >= abs(n.y):
            return Vector((c.x + f * (1 if c.x > 0 else -1), c.y, c.z))
        return Vector((c.x, c.y + f * (1 if c.y > 0 else -1), c.z))
    K.deform(rag, wrinkle)
    K.paint_faces(rag, M["ragoil"], lambda c: math.sin(c.x * 40.0) * math.cos(c.y * 55.0) > 0.55)
    K.smooth_by_angle(rag, 50.0)
    return [rag], {"name": "Shop rag", "grip": "bunched in the hand", "lying": "flat", "zoom": 1.8}


def _packet(M, name, size, label_fn, card, info, extra=None):
    """A parts-book packet: a printed card box or envelope of `size` (m), its label across its top, lying
    flat. Held round its middle, the palm on top (the origin at its middle)."""
    L, W, T = size
    bev = min(0.0015, T * 0.2)
    box = K.box(name, (L, W, T), mat=M[card], bev=bev, segs=2)
    img, lw, lh = label_fn(L, W)
    lab = K.m_image(name + "_label", img, "Label", rough=0.6, scuffs=0.25)
    top = lambda c: c.z > T / 2 - 0.0002
    K.paint_faces(box, lab, top)
    K.uv_planar(box, "Label", (-L / 2, -W / 2, T / 2), (1, 0, 0), (0, 1, 0), lw, lh, top)
    return [box] + (extra or []), info


def _seal_label(name, title, what, fits, L, W, picture):
    """A seal's packet's print: the maker's band, the part's name, what it fits, a drawing of it."""
    bg, ink, red, cream = (0.86, 0.84, 0.76), (0.05, 0.05, 0.06), (0.62, 0.08, 0.05), (0.95, 0.93, 0.86)
    items = [("rect", (0, 0, L, W), bg),
             ("rect", (0, W * 0.78, L, W), red),
             ("text", "KINTYRE MOTOR FACTORS", (L * 0.5, W * 0.86), W * 0.09, cream, True),
             ("text", title, (L * 0.5, W * 0.62), W * 0.11, ink, True),
             ("text", what, (L * 0.5, W * 0.48), W * 0.065, ink, False),
             ("text", fits, (L * 0.5, W * 0.10), W * 0.06, ink, False)]
    items += picture
    return K.label_image(name, 2048, max(256, int(2048 * W / L)), L, W, bg, items, os.path.join(LABELS, name + ".png")), L, W


def _gasket_picture(L, W, holes, ring):
    """A drawn gasket on a packet: its outline (a dark band) and its bolt holes, in the label's middle."""
    ink, bg = (0.18, 0.12, 0.07), (0.86, 0.84, 0.76)
    x0, x1, y0, y1 = L * 0.12, L * 0.88, W * 0.22, W * 0.40
    t = (y1 - y0) * ring
    p = [("rect", (x0, y0, x1, y1), ink), ("rect", (x0 + t, y0 + t, x1 - t, y1 - t), bg)]
    for k in range(holes):
        x = x0 + (k + 0.5) * (x1 - x0) / holes
        p.append(("rect", (x - t * 0.25, y1 - t * 0.7, x + t * 0.25, y1 - t * 0.3), bg))
        p.append(("rect", (x - t * 0.25, y0 + t * 0.3, x + t * 0.25, y0 + t * 0.7), bg))
    return p


def build_copper_washer(M):
    """A box of copper sump plug washers (the parts book sells them one at a time, in a small box), the
    washer drawn on its lid: 5.5 x 3.5 x 2.2 cm, small enough for the fingers to close round. (A washer
    lying on the lid hid its name.)"""
    L, W, T = 0.055, 0.035, 0.022
    def lab(l, w):
        return _seal_label("copper_washer_label", "COPPER WASHER", "Sump plug sealing washer", "Fit new each time the plug comes out",
                           l, w, [("ring", (l * 0.5, w * 0.31), w * 0.045, w * 0.10, (0.72, 0.38, 0.22))])
    return _packet(M, "copperWasher", (L, W, T), lab, "white",
                   {"name": "Copper washer", "grip": "the box", "lying": "flat", "zoom": 2.2}, [])


def _uv_tube(ob, uvname, lo, hi, arc, test):
    """A label round the front of a z-axis tube, its text along the tube: u = z from lo to hi, v = the
    angle over `arc` degrees about -y (the side towards you as it lies); other faces blank."""
    me = ob.data
    if uvname not in me.uv_layers:
        me.uv_layers.new(name=uvname)
    uv = me.uv_layers[uvname]
    for p in me.polygons:
        inside = test(p.center)
        for li in p.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            a = math.degrees(math.atan2(co.x, -co.y))   # (0 at -y, the front)
            if not inside or abs(a) > arc / 2 + 1e-6:
                uv.data[li].uv = (-1.0, -1.0)
                continue
            uv.data[li].uv = ((co.z - lo) / (hi - lo), 0.5 - a / arc)


def _tube(M, name, length, label_fn, end_mat, info, peek=None):
    """A cork or fibre gasket rolled up in a card postal tube, as the parts book posts them: a white card
    tube of 6 cm across, its print along it round the front, plastic end caps, the gasket's edge showing
    where one cap sits on (peek: its material). Held round its middle like a can, lying along x."""
    R = 0.03
    arc = 200.0
    lw, lh = length * 0.86, 2 * math.pi * R * arc / 360.0
    # (Rings where the print starts and ends, so no face of the tube runs past its edge.)
    tube = K.lathe(name, [(0.0, -length / 2), (R, -length / 2), (R, -lw / 2), (R, lw / 2), (R, length / 2), (0.0, length / 2)], 64, M["white"], smooth=35.0)
    img, _, _ = label_fn(lw, lh)
    lab = K.m_image(name + "_label", img, "Label", rough=0.65, scuffs=0.25)
    front = lambda c: abs(c.z) < lw / 2 - 1e-4 and math.hypot(c.x, c.y) > R - 0.001 and abs(math.degrees(math.atan2(c.x, -c.y))) < arc / 2
    K.paint_faces(tube, lab, front)
    _uv_tube(tube, "Label", -lw / 2, lw / 2, arc, front)
    caps = [K.cyl(name + "_cap", R + 0.0018, 0.014, 64, M[end_mat], axis="Z", at=(0, 0, z * (length / 2 - 0.004)), chamfer=0.0015) for z in (-1, 1)]
    parts = [tube] + caps
    if peek:
        # (The rolled gasket's edge in the open end: a ring of it just inside the far cap's lip.)
        parts.append(K.tube_ring(name + "_gasket", R - 0.004, R - 0.010, 0.008, 48, M[peek], at=(0, 0, length / 2 + 0.0055)))
    for ob in parts:
        K.place(ob, rot=(0, 90, 0))
    return parts, info


def build_rocker_gasket(M):
    """A rocker cover gasket, cork, rolled in its card tube: 30 cm long."""
    def lab(l, w):
        return _seal_label("rocker_gasket_label", "ROCKER COVER GASKET", "Cork, with its bolt grommets", "Lift the cover, lay it in, nuts to torque",
                           l, w, _gasket_picture(l, w, 6, 0.2))
    return _tube(M, "rockerGasket", 0.30, lab, "redplastic",
                 {"name": "Rocker cover gasket", "grip": "the middle of its tube", "lying": "on its side", "zoom": 1.6})


def build_sump_gasket(M):
    """A sump gasket, fibre, rolled in its card tube: 36 cm long."""
    def lab(l, w):
        return _seal_label("sump_gasket_label", "SUMP GASKET", "Fibre, for the oil pan's flange", "Drain her, drop the sump, lay it on, bolts back in",
                           l, w, _gasket_picture(l, w, 8, 0.15))
    return _tube(M, "sumpGasket", 0.36, lab, "blue",
                 {"name": "Sump gasket", "grip": "the middle of its tube", "lying": "on its side", "zoom": 1.6})


def build_head_gasket_set(M):
    """A head gasket set in its flat box, 50 x 20 x 3.5 cm (a steel-faced gasket doesn't roll), printed
    with the gasket and its bores, and a black plastic strap handle riveted on top to carry it by, as the
    big sets come. The origin is the handle's bar (the grip, along x), 4.5 cm over the box's top, 5.5 cm
    to the left of its middle line so the print's name shows."""
    L, W, T = 0.50, 0.20, 0.035
    zt = -0.045
    def lab(l, w):
        pic = [("rect", (l * 0.12, w * 0.20, l * 0.88, w * 0.42), (0.55, 0.56, 0.57))]
        for k in range(6):
            x = l * (0.18 + k * 0.128)
            pic.append(("rect", (x - w * 0.07, w * 0.235, x + w * 0.07, w * 0.385), (0.86, 0.84, 0.76)))
        return _seal_label("head_gasket_label", "HEAD GASKET SET", "Steel-faced head gasket, rocker cover gasket, seals", "Head off with the crane, the new gasket on the block, bolts to torque",
                           l, w, pic)
    parts, info = _packet(M, "headGasketSet", (L, W, T), lab, "white",
                          {"name": "Head gasket set", "grip": "its strap handle", "lying": "flat", "zoom": 1.4})
    for ob in parts:
        K.place(ob, loc=(0, -0.055, zt - T / 2))   # (the handle off the print's name, over its lower half)
    handle = K.pipe("handle", [(-0.085, 0.0, zt - 0.002), (-0.08, 0.0, -0.02), (-0.06, 0.0, -0.003), (-0.045, 0.0, 0.0), (0.0, 0.0, 0.0),
                               (0.045, 0.0, 0.0), (0.06, 0.0, -0.003), (0.08, 0.0, -0.02), (0.085, 0.0, zt - 0.002)],
                    0.0072, M["plastic"], segs_per=8)
    rivets = [K.cyl("rivet", 0.011, 0.004, 24, M["satin"], at=(x, 0.0, zt + 0.0015), chamfer=0.001) for x in (-0.085, 0.085)]
    return parts + [handle] + rivets, info


# ---------------------------------------------------------------------------------------------
# Air impact wrench (the person, 0.13.0 playtest: "we need an actual impact wrench which plugs into the
# compressor"; the shed's reel model, Tools/upgrades/blender_kit_models.py impact_wrench, from their 7 Dec
# pictures): a 1/2 inch pistol-grip gun, black rubber motor body, a cast aluminium hammer case at the front,
# green trim bands, the power dial on its back, a forward/reverse rocker over the trigger, a ribbed grip,
# the air inlet's swivel and brass nipple under the grip (the shed's hose goes on there), and a 19 mm
# chrome impact socket on its drive for wheel nuts. Its drive points +x, the grip at the origin.
def build_impact_wrench(M):
    parts = []
    hz = 0.082   # the motor's axis over the grip
    body = K.lathe("motor", [(0, -0.085), (0.026, -0.085), (0.031, -0.080), (0.034, -0.070), (0.034, 0.026), (0.0, 0.026)], 64, M["rubber"], axis="X")
    trimb = K.lathe("trimback", [(0, -0.089), (0.024, -0.089), (0.0255, -0.0855), (0.025, -0.084), (0, -0.084)], 64, M["greenplastic"], axis="X")
    case = K.lathe("hammercase", [(0, 0.025), (0.036, 0.025), (0.037, 0.030), (0.034, 0.068), (0.026, 0.090), (0.0, 0.090)], 64, M["castalu"], axis="X")
    trimf = K.lathe("trimfront", [(0, 0.022), (0.0365, 0.022), (0.0378, 0.026), (0.0368, 0.030), (0, 0.030)], 64, M["greenplastic"], axis="X")
    anvil = K.lathe("anvil", [(0, 0.089), (0.012, 0.089), (0.012, 0.100), (0, 0.100)], 32, M["steel"], axis="X")
    drive = K.box("drive", (0.016, 0.0127, 0.0127), at=(0.107, 0, 0), mat=M["blacksteel"], bev=0.001)
    sock = K.lathe("socket", [(0, 0.112), (0.0155, 0.112), (0.0155, 0.150), (0.0148, 0.152), (0.0125, 0.152), (0.0125, 0.140), (0, 0.140)], 6, M["blacksteel"], axis="X", smooth=None)
    K.flat(sock)
    for o in (body, trimb, case, trimf, anvil, drive, sock):
        K.place(o, loc=(0, 0, hz))
    parts += [body, trimb, case, trimf, anvil, drive, sock]
    # The power dial on its back, its four white dots.
    dial = K.lathe("dial", [(0, -0.097), (0.021, -0.097), (0.022, -0.094), (0.022, -0.088), (0, -0.088)], 48, M["greenplastic"], axis="X",
                   rfunc=lambda t, h, r: r * (1 - 0.04 * (0.5 + 0.5 * math.cos(20 * t))) if h < -0.090 else r)
    K.place(dial, loc=(0, 0, hz))
    parts.append(dial)
    for k in range(4):
        a = math.radians(40 + k * 30)
        dot = K.cyl("dot%d" % k, 0.0025, 0.001, 12, M["white"], axis="X", at=(-0.0976, 0.015 * math.cos(a), hz + 0.015 * math.sin(a)))
        parts.append(dot)
    # The grip: down and a little back from under the motor (the guns' handle, so the hand closes round it the
    # same: grip_test), soft rubber, the green base band.
    hp = [(0.019, 0.064), (0.012, 0.03), (0.004, -0.02), (-0.004, -0.058), (-0.012, -0.066), (-0.034, -0.066), (-0.04, -0.058),
          (-0.031, -0.02), (-0.024, 0.03), (-0.026, 0.064)]
    grip = K.extrude_outline("grip", hp, 0.028, M["rubber"], plane="XZ", bev=0.0095, segs=4)
    parts.append(grip)
    base = K.box("gripbase", (0.034, 0.032, 0.010), at=(-0.023, 0, -0.069), mat=M["greenplastic"], bev=0.004, segs=3)
    parts.append(base)
    # The trigger, and the forward/reverse rocker over it.
    # (A two-finger lever hanging in front of the grip, as the guns' is, so the first two fingers close on it: grip_test.)
    tp = [(0.020, hz - 0.028), (0.033, hz - 0.028), (0.040, 0.030), (0.043, 0.008), (0.046, -0.014), (0.048, -0.022),
          (0.040, -0.026), (0.034, -0.012), (0.031, 0.010), (0.025, 0.035)]
    trig = K.extrude_outline("trigger", tp, 0.018, M["plastic"], plane="XZ", bev=0.0022, segs=3)
    rocker = K.box("rocker", (0.012, 0.034, 0.006), at=(0.012, 0, hz - 0.036), mat=M["greenplastic"], bev=0.002)
    parts += [trig, rocker]
    # The air inlet under the grip: a swivel and a brass quick-coupler nipple.
    swv = K.cyl("swivel", 0.009, 0.015, 6, M["steel"], at=(-0.023, 0, -0.0805))
    K.flat(swv)
    nip = K.lathe("nipple", [(0, -0.0865), (0.007, -0.0865), (0.007, -0.095), (0.0085, -0.097), (0.0085, -0.101), (0.006, -0.103), (0.006, -0.111), (0, -0.111)], 24, M["brass"])
    K.place(nip, loc=(-0.023, 0, 0))
    parts += [swv, nip]
    return parts, {"name": "Air impact wrench", "grip": "the handle", "lying": "on its side"}


# ---------------------------------------------------------------------------------------------
# Sander: the body filler's second stage (Workshop/DIWorkshopHands, "sand it"), a 150 mm air
# dual-action palm sander. Held by its rubber palm dome (the grip, the origin), the pad's face down
# (-z), held round the dome's waist, the throttle lever at its front (+x) under the fingers, the air inlet out of its back (-x).

def build_sander(M):
    parts = []
    abrasive = K.m_plastic("abrasive", (0.62, 0.47, 0.27), 0.95, var=0.12, grime=0.4, texture=0.7, scale=1400.0)
    foam = K.m_rubber("padfoam", (0.035, 0.035, 0.04), 0.9, grime=0.25)
    # The abrasive disc and the pad it hooks on to: a foam pad on a stiff backing plate.
    disc = K.lathe("disc", [(0, -0.0905), (0.0745, -0.0905), (0.075, -0.0900), (0.075, -0.0892), (0, -0.0892)], 96, abrasive, smooth=None)
    pad = K.lathe("pad", [(0, -0.0894), (0.0740, -0.0894), (0.0752, -0.0885), (0.0752, -0.0790), (0.0700, -0.0770),
                          (0.0, -0.0770)], 96, foam, smooth=30)
    # (The disc's dust holes: six dark dots, the pad's black showing through.)
    for k in range(6):
        a = math.radians(30 + 60 * k)
        hole = K.cyl("hole%d" % k, 0.0045, 0.0006, 16, M["plastic"], at=(0.048 * math.cos(a), 0.048 * math.sin(a), -0.0906))
        parts.append(hole)
    back = K.lathe("backing", [(0, -0.0778), (0.0690, -0.0778), (0.0700, -0.0768), (0.0640, -0.0730), (0.0300, -0.0715),
                               (0.0, -0.0715)], 96, M["blacksteel"], smooth=30)
    # The housing: a cast body flaring to a shroud over the pad, its waist under the palm.
    body = K.lathe("housing", [(0, -0.0722), (0.0560, -0.0722), (0.0575, -0.0700), (0.0520, -0.0640), (0.0420, -0.0575),
                               (0.0362, -0.0470), (0.0355, -0.0300), (0.0355, -0.0120), (0.0, -0.0120)], 96, M["castalu"], smooth=40)
    # The palm grip: soft rubber, straight-sided round its waist, domed on top.
    dome = K.lathe("dome", [(0, -0.0140), (0.0380, -0.0140), (0.0389, -0.0100), (0.0390, 0.0000), (0.0386, 0.0120),
                            (0.0355, 0.0220), (0.0260, 0.0300), (0.0130, 0.0337), (0.0, 0.0345)], 96, M["rubber"], smooth=50)
    parts += [disc, pad, back, body, dome]
    # The throttle lever: a short paddle hinged under the grip's front, lying along the housing.
    # (Slim, lying close along the waist, so the fingers closing round the dome rest on it: grip_test.)
    # (Ends above the little finger, which goes round the bare waist under it.)
    lp = [(0.0335, -0.013), (0.0385, -0.015), (0.0398, -0.021), (0.0398, -0.028), (0.0380, -0.031), (0.0355, -0.029), (0.0340, -0.020)]
    lever = K.extrude_outline("lever", lp, 0.024, M["redplastic"], plane="XZ", bev=0.0012, segs=3)
    parts.append(lever)
    # The air inlet out of the back: an elbow, a swivel and a brass quick-coupler nipple; the exhaust
    # port beside it.
    inlet = K.pipe("inlet", [(-0.030, 0.0, -0.040), (-0.050, 0.0, -0.040), (-0.068, 0.0, -0.036)], 0.0085, M["castalu"], res=24, segs_per=6)
    swv = K.cyl("swivel", 0.0095, 0.016, 6, M["steel"], axis="X", at=(-0.078, 0, -0.035))
    K.flat(swv)
    nip = K.lathe("nipple", [(0, -0.0855), (0.007, -0.0855), (0.007, -0.095), (0.0085, -0.097), (0.0085, -0.101),
                             (0.006, -0.103), (0.006, -0.112), (0, -0.112)], 24, M["brass"], axis="X")
    K.place(nip, loc=(0, 0, -0.035))
    exh = K.cyl("exhaust", 0.0070, 0.020, 24, M["plastic"], axis="Y", at=(-0.030, 0.028, -0.052), chamfer=0.001)
    parts += [inlet, swv, nip, exh]
    return parts, {"name": "Air sander", "grip": "the palm dome's waist", "lying": "on its pad", "upright": True, "zoom": 2.4}


# ---------------------------------------------------------------------------------------------
# The hand winch (Data/Kit/items.json "handWinch", Docs/Recovery.md "The hand winch"): a lever-worked wire rope
# puller of the kind a light 4x4 carries (Dead Iron's `puller`, 1.6 t rated). A long green casing, its anchor
# hook on a swivel at the back (slung round a tree or post), the wire out of a guide at the front, two lever
# sockets on top (forward draws wire in, reverse lets it out), its carry handle between them and a release
# catch on its side. The telescopic lever and 20 m of wire on a coil go with it.
#
# Three models: "handWinch" as carried (the casing by its carry handle, the coil of wire and the lever strapped
# along its side); "handWinchBody" as slung (fitted: its anchor hook's seat at the origin, the casing along +x
# to the wire's guide, sockets "Fwd" and "Rev" at the levers' pivots and "Wire" where the wire leaves it); and
# "handWinchLever" (fitted: the telescopic lever, its pivot at the origin, up +z to its grip).

HW_LEN, HW_H, HW_W = 0.50, 0.17, 0.092   # the casing (m)
HW_HOOK = 0.11                             # its anchor hook's seat behind the casing's back end


def winch_casing(M):
    """The casing about its middle, x along it (back -x, wire end +x), its top +z."""
    parts = []
    hl, hh, hw = HW_LEN / 2, HW_H / 2, HW_W / 2
    core = K.extrude_outline("casing", K.rounded_rect(HW_LEN, HW_H, 0.05, n=6), HW_W - 0.012, M["winchgreen"], plane="XZ", bev=0.004)
    parts.append(core)
    # The two pressed side covers a little proud of the casing, their rims bolted.
    for sy in (1, -1):
        cover = K.extrude_outline("cover", K.rounded_rect(HW_LEN - 0.04, HW_H - 0.03, 0.04, n=6), 0.006, M["winchgreen"], plane="XZ",
                                  at=(0.0, sy * (hw - 0.004), 0.0), bev=0.0018)
        parts.append(cover)
        for k in range(7):
            x = -hl + 0.045 + k * (HW_LEN - 0.09) / 6
            for z in (hh - 0.028, -hh + 0.028):
                b = K.cyl("bolt", 0.0055, 0.004, 6, M["satin"], axis="Y", at=(x, sy * (hw + 0.0005), z))
                K.flat(b)
                parts.append(b)
        # A cast boss for the jaws' shafts in the middle of each cover.
        parts.append(K.cyl("boss", 0.026, 0.008, 32, M["castalu"], axis="Y", at=(0.02, sy * (hw + 0.002), -0.005), chamfer=0.002))
    # The wire's guide at the front, and its way in at the back (the wire runs right through).
    parts.append(K.lathe("guide", [(0.0075, 0.0), (0.017, 0.0), (0.019, 0.004), (0.019, 0.05), (0.0075, 0.05)], 32, M["chrome"], axis="X"))
    K.place(parts[-1], loc=(hl - 0.004, 0.0, -0.01))
    parts.append(K.cyl("tail", 0.013, 0.03, 24, M["castiron"], axis="X", at=(-hl - 0.01, 0.0, -0.045)))
    # The back: a clevis and the anchor hook on its swivel.
    for sy in (1, -1):
        parts.append(K.box("clevis", (0.06, 0.008, 0.05), at=(-hl - 0.02, sy * 0.016, 0.02), mat=M["castiron"], bev=0.002))
    parts.append(K.cyl("clevispin", 0.008, 0.05, 16, M["satin"], axis="Y", at=(-hl - 0.035, 0.0, 0.02)))
    parts.append(K.cyl("swivel", 0.012, 0.03, 24, M["satin"], axis="X", at=(-hl - 0.06, 0.0, 0.02)))
    hx = -hl - HW_HOOK
    hook = K.pipe("anchorhook", [(-hl - 0.07, 0.0, 0.02), (hx + 0.01, 0.0, 0.035), (hx - 0.025, 0.0, 0.01), (hx - 0.01, 0.0, -0.03), (hx + 0.025, 0.0, -0.02),
                                  (hx + 0.03, 0.0, 0.0)], 0.011, M["red"], segs_per=8)
    parts.append(hook)
    # On top: the forward (draw) lever's socket ahead of the carry handle, the reverse one behind it.
    for name, x, lean in (("fwd", 0.13, 20.0), ("rev", -0.15, -20.0)):
        sock = K.cyl(name, 0.019, 0.07, 24, M["castiron"], at=(0.0, 0.0, 0.035), chamfer=0.002)
        K.place(sock, rot=(0.0, lean, 0.0))
        K.place(sock, loc=(x, 0.0, hh - 0.01))
        hole = K.cyl(name + "hole", 0.0155, 0.004, 24, M["blacksteel"], at=(0.0, 0.0, 0.0705))
        K.place(hole, rot=(0.0, lean, 0.0))
        K.place(hole, loc=(x, 0.0, hh - 0.01))
        parts += [sock, hole]
    # (A low arch like the booster pack's, so a fist closes round its top: grip_test.)
    handle = K.pipe("carry", [(-0.09, 0.0, hh + 0.003), (-0.075, 0.0, hh + 0.043), (0.0, 0.0, hh + 0.06), (0.075, 0.0, hh + 0.043), (0.09, 0.0, hh + 0.003)], 0.012, M["blacksteel"], segs_per=10)
    parts.append(handle)
    # The release catch on its right side.
    parts.append(K.box("catch", (0.07, 0.008, 0.016), at=(-0.06, -hw - 0.007, hh - 0.04), mat=M["red"], bev=0.002, rot=(0, -12, 0)))
    parts.append(K.cyl("catchpin", 0.006, 0.012, 12, M["satin"], axis="Y", at=(-0.09, -hw - 0.004, hh - 0.034)))
    # A plate riveted on its left: its maker's and its rating.
    parts.append(K.box("plate", (0.09, 0.002, 0.04), at=(-0.05, hw + 0.0035, 0.0), mat=M["satin"], bev=0.0006))
    return parts, {"Fwd": (0.13 + math.sin(math.radians(20.0)) * 0.07, hh - 0.01 + math.cos(math.radians(20.0)) * 0.07),
                   "Rev": (-0.15 - math.sin(math.radians(20.0)) * 0.07, hh - 0.01 + math.cos(math.radians(20.0)) * 0.07),
                   "Wire": (hl + 0.046, -0.01), "Hook": (hx - 0.01, -0.02), "Top": hh + 0.06}


def winch_lever(M, L=0.8):
    """The telescopic lever, its socket end at the origin, up +z: the inner tube, the outer one, a rubber grip."""
    inner = K.cyl("inner", 0.0145, 0.42, 24, M["satin"], at=(0.0, 0.0, 0.21), chamfer=0.002)
    outer = K.cyl("outer", 0.0175, L - 0.36, 24, M["winchgreen"], at=(0.0, 0.0, 0.36 + (L - 0.36) / 2), chamfer=0.002)
    collar = K.cyl("collar", 0.021, 0.025, 24, M["blacksteel"], at=(0.0, 0.0, 0.37), chamfer=0.002)
    grip = K.lathe("grip", [(0, 0.0), (0.021, 0.0), (0.023, 0.006), (0.023, 0.14), (0.021, 0.146), (0, 0.146)], 32, M["rubber"],
                   rfunc=lambda t, h, r: r * (1 - 0.05 * (0.5 + 0.5 * math.cos(h * 420.0))) if 0.01 < h < 0.135 else r)
    K.place(grip, loc=(0.0, 0.0, L - 0.15))
    return [inner, outer, collar, grip]


def build_hand_winch(M):
    """As carried, by its carry handle (the origin, the palm over its top bar): the casing under it, the coil of
    wire against its left side and the lever along its right."""
    parts, at = winch_casing(M)
    top = at["Top"]
    for o in parts:
        K.place(o, loc=(0.0, 0.0, -top))
    coil = K.helix("coil", 0.11, 0.0042, 0.07, 6.0, M["wirerope"], at=(0.0, HW_W / 2 + 0.045, -top - 0.0), axis="Y", n=28)
    parts.append(coil)
    eye = K.pipe("wireeye", [(0.1, HW_W / 2 + 0.06, -top + 0.06), (0.16, HW_W / 2 + 0.06, -top + 0.09), (0.2, HW_W / 2 + 0.06, -top + 0.06), (0.16, HW_W / 2 + 0.06, -top + 0.03),
                              (0.12, HW_W / 2 + 0.06, -top + 0.05)], 0.0045, M["wirerope"], segs_per=6)
    parts.append(eye)
    lev = winch_lever(M, 0.78)
    for o in lev:
        K.place(o, rot=(0.0, 90.0, 0.0))
        K.place(o, loc=(-0.39, -HW_W / 2 - 0.025, -top - 0.03))
    parts += lev
    return parts, {"name": "Hand winch", "grip": "the carry handle", "lying": "on its side", "zoom": 1.5}


def build_hand_winch_body(M):
    parts, at = winch_casing(M)
    hx, hz = at["Hook"]
    for o in parts:
        K.place(o, loc=(-hx, 0.0, -hz))
    sk = {}
    for name in ("Fwd", "Rev", "Wire"):
        x, z = at[name]
        sk[name] = {"at": [round(x - hx, 4), 0.0, round(z - hz, 4)], "x": [1, 0, 0], "z": [0, 0, 1]}
    return parts, {"name": "Hand winch (slung round a tree)", "grip": "not held: slung", "lying": "as fitted", "zoom": 1.6, "fitted": True, "sockets": sk}


def build_hand_winch_lever(M):
    return winch_lever(M, 0.8), {"name": "Hand winch lever (on the slung winch)", "grip": "not held: on the winch", "lying": "as fitted", "zoom": 1.4, "fitted": True}


TOOLS = {
    "spanner": (build_torque_wrench, 2048, 1.1),
    "screwdriver": (build_screwdriver, 1024, 0.2),
    "jack": (build_jack, 2048, 12.0),
    "multimeter": (build_multimeter, 1024, 0.5),
    "oilcan": (build_oilcan, 1024, 0.5),
    "pump": (build_pump, 2048, 2.2),
    "blaster": (build_blaster, 1024, 2.5),
    "primerGun": (build_primergun, 1024, 0.8),
    "sprayGun": (build_spraygun, 1024, 0.8),
    "filler": (build_filler, 1024, 1.2),
    "hammer": (build_hammer, 1024, 0.6),
    "shovel": (build_shovel, 1024, 3.0),
    "plank": (build_plank, 2048, 22.0),
    "plankBroken": (build_plank_broken, 2048, 22.0),
    "strap": (build_strap, 1024, 12.0),
    "kineticRope": (build_kinetic_rope, 1024, 9.0),
    "ratchetStrap": (build_ratchet_strap, 1024, 1.4),
    "ratchetBuckle": (build_ratchet_buckle, 1024, 0.5),
    "ratchetHook": (build_ratchet_hook, 512, 0.2),
    "dispersant": (build_dispersant, 1024, 0.4),
    "torch": (build_torch, 1024, 0.3),
    "compass": (build_compass, 1024, 0.1),
    "compassCase": (build_compass_case, 1024, 0.08),
    "compassCard": (build_compass_card, 1024, 0.02),
    "booster": (build_booster, 2048, 9.0),
    "batteries": (build_batteries, 2048, 50.0),
    "plate": (build_plate, 1024, 1.1),
    "clipboard": (build_clipboard, 1024, 0.4),
    "oilGauge": (build_oil_gauge, 1024, 0.6),
    "sparkTester": (build_spark_tester, 1024, 0.15),
    "timingLight": (build_timing_light, 1024, 0.9),
    "feelerGauges": (build_feeler_gauges, 1024, 0.1),
    "compressionTester": (build_compression_tester, 1024, 0.7),
    "listeningRod": (build_listening_rod, 1024, 0.25),
    "thermometer": (build_thermometer, 1024, 0.15),
    "degreaser": (build_degreaser, 1024, 0.6),
    "rag": (build_rag, 1024, 0.05),
    "copperWasher": (build_copper_washer, 512, 0.02),
    "rockerGasket": (build_rocker_gasket, 1024, 0.15),
    "sumpGasket": (build_sump_gasket, 1024, 0.2),
    "headGasketSet": (build_head_gasket_set, 1024, 0.6),
    "impactWrench": (build_impact_wrench, 1024, 2.4),
    "sander": (build_sander, 1024, 1.3),
    "liftBag": (build_lift_bag, 2048, 16.0),
    "liftBagTube": (build_lift_bag_tube, 2048, 16.0),
    "handWinch": (build_hand_winch, 2048, 18.0),
    "handWinchBody": (build_hand_winch_body, 2048, 12.0),
    "handWinchLever": (build_hand_winch_lever, 512, 2.0),
}


def preview(ob, tool_id, path, info):
    sc = bpy.context.scene
    K.studio(sc, RES, SAMPLES)
    # Frame the tool from its bounds.
    pts = [ob.matrix_world @ Vector(c) for c in ob.bound_box]
    lo = Vector([min(p[i] for p in pts) for i in range(3)])
    hi = Vector([max(p[i] for p in pts) for i in range(3)])
    c = (lo + hi) / 2
    size = max((hi - lo).length, 0.05)
    K.ground_plane(sc, lo.z - 0.0005, size=40.0)
    d = Vector((-0.55, -0.95, 0.62)).normalized()
    K.camera(sc, c + d * size * info.get("zoom", 2.0), c, lens=50)
    e = size * size * 10
    K.light(sc, "AREA", c + Vector((-0.6, -0.8, 1.0)) * size * 3, c, 22 * e, size * 2.5)
    K.light(sc, "AREA", c + Vector((1.0, 0.2, 0.5)) * size * 3, c, 8 * e, size * 3, (0.85, 0.9, 1.0))
    K.light(sc, "AREA", c + Vector((0.2, 1.0, 0.8)) * size * 3, c, 14 * e, size * 1.5)
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)


# How each tool is held (Docs/Avatar.md "Tool grips"; SimTest/Avatar/grip_test checks every one on its
# model): the handle the right hand closes round, its cross-section a rounded rectangle about "mid"
# (Blender's frame, m), square to "along" (the hand's thumb side that way), "palm" the way from its middle
# to the palm, "half" deep that way, "wide" across, its corners "round"; the palm's middle "slide" across
# from "mid". The fingers go round it one way from the palm and the thumb the other.
RIGHT = (0.0, -1.0, 0.0)   # (the tool's right: the palm on the handle's right side, as a fist holds a bar)
# (A gun by its handle, the first two fingers round the trigger in front of it too.)
GUN = {"mid": (-0.010, 0.0, 0.0), "along": (0.15, 0.0, 0.989), "palm": RIGHT, "half": 0.014, "wide": 0.0185, "round": 0.012, "trigger": 0.033}
TEST_GRIP = {"mid": (-0.035, 0.0, 0.0), "along": (1.0, 0.0, 0.0), "palm": RIGHT, "half": 0.0158, "wide": 0.0158, "round": 0.0158, "loose": 0.004}
HOLDS = {
    "hammer": {"mid": (0.0, 0.0, 0.0), "along": (1.0, 0.0, 0.0), "palm": RIGHT, "half": 0.0105, "wide": 0.013, "round": 0.0100},
    "spanner": {"mid": (0.0, 0.0, 0.0), "along": (1.0, 0.0, 0.0), "palm": RIGHT, "half": 0.019, "wide": 0.019, "round": 0.017},
    "screwdriver": {"mid": (-0.03, 0.0, 0.0), "along": (1.0, 0.0, 0.0), "palm": RIGHT, "half": 0.0148, "wide": 0.0148, "round": 0.0148},
    "shovel": {"mid": (0.0, 0.0, 0.0), "along": (1.0, 0.0, 0.0), "palm": (0.0, 0.0, -1.0), "half": 0.018, "wide": 0.018, "round": 0.018},
    "jack": {"mid": (0.0, 0.0, 0.0), "along": (0.0, 1.0, 0.0), "palm": (0.0, 0.0, 1.0), "half": 0.0075, "wide": 0.0075, "round": 0.0075},
    "oilcan": {"mid": (0.0, 0.0, -0.01), "along": (0.0, 0.0, 1.0), "palm": RIGHT, "half": 0.0335, "wide": 0.0335, "round": 0.0335},
    "filler": {"mid": (0.0, 0.0, 0.0), "along": (0.0, 0.0, 1.0), "palm": RIGHT, "half": 0.056, "wide": 0.056, "round": 0.056},
    "blaster": GUN, "primerGun": GUN, "sprayGun": GUN,
    # (The impact wrench by its fat rubber grip, the first two fingers on its trigger.)
    "impactWrench": GUN,
    # (The sander round its palm dome's waist, as the filler tin is held, the fingers over the lever's top.)
    "sander": {"mid": (0.0, 0.0, -0.004), "along": (0.0, 0.0, 1.0), "palm": RIGHT, "half": 0.0388, "wide": 0.0388, "round": 0.0388},
    # (The meter in the palm, its leads along its sides: the fingers round its left side, the thumb its right.)
    # (The compass flat in the palm, north ahead: the fingers round its far side, the thumb its near.)
    "compass": {"mid": (0.0, 0.0, 0.0), "along": (1.0, 0.0, 0.0), "palm": (0.0, -1.0, 0.0), "half": 0.029, "wide": 0.012, "round": 0.005, "loose": 0.014},
    "multimeter": {"mid": (0.01, 0.0, 0.0005), "along": (1.0, 0.0, 0.0), "palm": (0.0, 0.0, -1.0), "half": 0.0205, "wide": 0.054, "round": 0.012,
                   "loose": 0.012},   # (its leads stand off its sides)
    "strap": {"mid": (0.0, -0.07, 0.0), "along": (1.0, 0.0, 0.0), "palm": RIGHT, "half": 0.04, "wide": 0.0375, "round": 0.006},
    # (The ratchet strap round its folded hank's middle: 50 mm across, 28 mm thick.)
    "ratchetStrap": {"mid": (0.0, 0.0, 0.0), "along": (1.0, 0.0, 0.0), "palm": RIGHT, "half": 0.025, "wide": 0.021, "round": 0.010},
    "kineticRope": {"mid": (0.0, -0.15, 0.006), "along": (1.0, 0.0, 0.0), "palm": RIGHT, "half": 0.012, "wide": 0.047, "round": 0.012,
                    "loose": 0.016},   # (its stacked turns: round, not flat-sided)
    "plank": {"mid": (0.055, 0.0, 0.0), "along": (1.0, 0.0, 0.0), "palm": RIGHT, "half": 0.1615, "wide": 0.0315, "round": 0.006},
    "plankBroken": {"mid": (-0.15, 0.0, -0.01), "along": (1.0, 0.0, 0.0), "palm": RIGHT, "half": 0.1615, "wide": 0.031, "round": 0.006},
    # (The pump by its pedal's front end: the palm on top, the fingers round the front edge and under.)
    # (Modelled 2026-11-30.) The dispersant is the oil can's can; the torch round its ribbed grip behind the
    # switch; the booster's carry handle, the palm on top; the batteries by the near one's rope handle; the
    # plate by the bar of its magnetic sheet handle.
    "dispersant": {"mid": (0.0, 0.0, -0.01), "along": (0.0, 0.0, 1.0), "palm": RIGHT, "half": 0.0335, "wide": 0.0335, "round": 0.0335},
    "torch": {"mid": (-0.035, 0.0, 0.0), "along": (1.0, 0.0, 0.0), "palm": RIGHT, "half": 0.0158, "wide": 0.0158, "round": 0.0158, "loose": 0.004},
    "booster": {"mid": (0.0, 0.0, 0.012), "along": (1.0, 0.0, 0.0), "palm": (0.0, 0.0, 1.0), "half": 0.014, "wide": 0.014, "round": 0.014, "loose": 0.006},
    "batteries": {"mid": (0.0, -0.116, 0.045), "along": (0.0, 1.0, 0.0), "palm": (0.0, 0.0, 1.0), "half": 0.007, "wide": 0.007, "round": 0.007, "loose": 0.012},
    "plate": {"mid": (0.0, 0.0, 0.0), "along": (0.0, 1.0, 0.0), "palm": (0.0, 0.0, 1.0), "half": 0.011, "wide": 0.011, "round": 0.011},
    # (The fault-finding board's clipboard by the bar of its carry handle, the palm on top, the board ahead.)
    "clipboard": {"mid": (0.0, 0.0, 0.0), "along": (0.0, 1.0, 0.0), "palm": (0.0, 0.0, 1.0), "half": 0.0072, "wide": 0.0072, "round": 0.0072},
    # (The engine's test tools, fault-finding stage D3: each but the feeler gauges round a ribbed grip like
    # the torch's; the feeler gauges round their flat holder, the palm under it.)
    "oilGauge": TEST_GRIP, "sparkTester": TEST_GRIP, "timingLight": TEST_GRIP, "compressionTester": TEST_GRIP,
    "listeningRod": TEST_GRIP, "thermometer": TEST_GRIP,
    "feelerGauges": {"mid": (-0.025, 0.0, 0.0), "along": (1.0, 0.0, 0.0), "palm": (0.0, 0.0, -1.0), "half": 0.007, "wide": 0.0125, "round": 0.005},
    # (D3L, Docs/OilLeaks.md.) The degreaser is the oil can's can; the rag bunched round its folded middle,
    # the palm on top; the washer's little box round its middle, the palm on top; the gaskets' tubes round
    # their middles like a can; the head gasket set by its strap handle's bar, the palm on top.
    "degreaser": {"mid": (0.0, 0.0, -0.01), "along": (0.0, 0.0, 1.0), "palm": RIGHT, "half": 0.0335, "wide": 0.0335, "round": 0.0335},
    "rag": {"mid": (0.0, 0.0, 0.0), "along": (1.0, 0.0, 0.0), "palm": (0.0, 0.0, 1.0), "half": 0.017, "wide": 0.051, "round": 0.011, "loose": 0.006},   # (over its wrinkles)
    "copperWasher": {"mid": (0.0, 0.0, 0.0), "along": (1.0, 0.0, 0.0), "palm": (0.0, 0.0, 1.0), "half": 0.011, "wide": 0.0175, "round": 0.0015},
    "rockerGasket": {"mid": (0.0, 0.0, 0.0), "along": (1.0, 0.0, 0.0), "palm": RIGHT, "half": 0.03, "wide": 0.03, "round": 0.03},
    "sumpGasket": {"mid": (0.0, 0.0, 0.0), "along": (1.0, 0.0, 0.0), "palm": RIGHT, "half": 0.03, "wide": 0.03, "round": 0.03},
    "headGasketSet": {"mid": (0.0, 0.0, 0.0), "along": (1.0, 0.0, 0.0), "palm": (0.0, 0.0, 1.0), "half": 0.0072, "wide": 0.0072, "round": 0.0072},
    # (The lifting bag by the rubber sleeve on its carry handle, the palm on top.)
    "liftBag": {"mid": (0.0, 0.0, 0.0), "along": (1.0, 0.0, 0.0), "palm": (0.0, 0.0, 1.0), "half": 0.014, "wide": 0.014, "round": 0.014},
    # (The hand winch by the top bar of its carry handle, the palm on top, as the booster is carried.)
    "handWinch": {"mid": (0.0, 0.0, 0.0), "along": (1.0, 0.0, 0.0), "palm": (0.0, 0.0, 1.0), "half": 0.012, "wide": 0.012, "round": 0.012},
    "pump": {"mid": (-0.0586, 0.0, 0.0122), "along": (0.0, 1.0, 0.0), "palm": (-0.375, 0.0, 0.927), "half": 0.0085, "wide": 0.1275, "round": 0.004,
             "slide": 0.0975, "loose": 0.008},   # (its tread's ribs, the lips under its sides)
}


def hold_record(tool_id):
    h = HOLDS.get(tool_id)
    if not h:
        return None
    return {k: ([round(float(x), 4) for x in v] if isinstance(v, tuple) else v) for k, v in h.items()}


def make(tool_id, quick=False, render=True):
    builder, tex, kg = TOOLS[tool_id]
    sc = K.reset()
    t0 = time.time()
    M = materials()
    objs, info = builder(M)
    fights = K.z_fighting(objs)
    for f in fights:
        print("%s: z-fighting between %s and %s, %.2f mm2 near %s" % (tool_id, f[0], f[1], f[2] * 1e6, f[3]))
    if fights:
        raise SystemExit("FAILED: %s has %d faces that would z-fight" % (tool_id, len(fights)))
    ob = K.join(objs, tool_id)
    K.cleanup(ob)
    K.triangulate(ob)
    tris = K.triangles(ob)
    print("%s: %d triangles (LOD0) built in %.1f s" % (tool_id, tris, time.time() - t0))
    prev_dir = os.path.join(OUT, "Previews")
    os.makedirs(prev_dir, exist_ok=True)
    if quick:
        if render:
            preview(ob, tool_id, os.path.join(prev_dir, "quick_%s.png" % tool_id), info)
        return None
    K.unwrap(ob)
    K.bake_tool(ob, tex, samples=16, tool_id=tool_id)
    print("%s: baked %d px in %.1f s" % (tool_id, tex, time.time() - t0))
    folder = os.path.join(OUT, tool_id)
    l1 = K.lod(ob, 0.5, tool_id + "_LOD1")
    l2 = K.lod(ob, 0.2, tool_id + "_LOD2")
    K.export_glb([ob], os.path.join(folder, "%s_LOD0.glb" % tool_id), materials=True)
    K.export_glb([l1], os.path.join(folder, "%s_LOD1.glb" % tool_id), materials=False)
    K.export_glb([l2], os.path.join(folder, "%s_LOD2.glb" % tool_id), materials=False)
    pts = [Vector(c) for c in ob.bound_box]
    lo = [min(p[i] for p in pts) for i in range(3)]
    hi = [max(p[i] for p in pts) for i in range(3)]
    rec = {"id": tool_id, "name": info["name"], "kg": kg, "texture": tex,
           "lod0": "%s/%s_LOD0.glb" % (tool_id, tool_id), "lod1": "%s/%s_LOD1.glb" % (tool_id, tool_id),
           "lod2": "%s/%s_LOD2.glb" % (tool_id, tool_id),
           "triangles": [tris, K.triangles(l1), K.triangles(l2)],
           "bounds_blender_m": {"min": [round(v, 4) for v in lo], "max": [round(v, 4) for v in hi]},
           "grip": info["grip"], "zFighting": 0}
    if info.get("sockets"):
        rec["sockets"] = info["sockets"]
    if info.get("fitted"):
        rec["fitted"] = True
    if hold_record(tool_id):
        rec["hold"] = hold_record(tool_id)
    bpy.data.objects.remove(l1)
    bpy.data.objects.remove(l2)
    if render:
        preview(ob, tool_id, os.path.join(prev_dir, "%s.png" % tool_id), info)
    print("%s: done in %.1f s, LODs %s triangles" % (tool_id, time.time() - t0, rec["triangles"]))
    return rec


def axis_probe():
    """A small solid with a different size along each axis and its corner at the origin, so the
    importer can see how glTF lands in Unreal: Blender x 0..1 cm, y 0..2 cm, z 0..3 cm."""
    K.reset()
    ob = K.box("axis_probe", (0.01, 0.02, 0.03), at=(0.005, 0.01, 0.015))
    K.set_mat(ob, bpy.data.materials.new("probe"))
    K.export_glb([ob], os.path.join(OUT, "axis_probe.glb"), materials=False)


def main(argv):
    global RES, SAMPLES
    quick = "--quick" in argv
    if quick:
        RES, SAMPLES = (800, 520), 16
    render = "--no-render" not in argv
    ids = [a for a in argv if not a.startswith("--")] or list(TOOLS)
    for i in ids:
        if i not in TOOLS:
            raise SystemExit("unknown tool %s (have %s)" % (i, ", ".join(TOOLS)))
    os.makedirs(LABELS, exist_ok=True)
    index_path = os.path.join(OUT, "tools.json")
    index = json.load(open(index_path)) if os.path.isfile(index_path) else {}
    index.setdefault("tools", {})
    for i in ids:
        rec = make(i, quick, render)
        if rec:
            index["tools"][i] = rec
    if not quick:
        axis_probe()
        index["about"] = ("Hand tools made by Tools/tools/blender_hand_tools.py. Blender frame (m): origin at the grip, "
                          "working end +x, top +z. glTF files are y up (export_yup). Tools/tools/ue_import_tools.py "
                          "imports them to /Game/Tools/SM_<Id> with LODs, collision and a Grip socket.")
        index["probe"] = "axis_probe.glb"
        index["tools"] = dict(sorted(index["tools"].items()))
        with open(index_path, "w") as f:
            json.dump(index, f, indent=1)
            f.write("\n")


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    main(args)
