"""Dead Iron UE's CB radio sets, made in Blender from a script (Docs/Director.md "The sets").

Two sets, real size, worn as an old estate's would be:

  shed   the base station on its own shelf by the shed's noticeboard: a painted plank on two pressed
         steel brackets screwed to the wall; a 40-channel base set in a woodgrain case (brushed front,
         S/RF meter, red channel figures, knurled channel knob, volume, squelch, RF and mic gain,
         toggles), on rubber feet; a 13.8 V power supply in a grey steel box (voltmeter, rocker, red and
         black terminals) with its leads to the set; a desk microphone on a weighted base with a press
         bar, plugged into the set's front; the coax out of the back, up the wall in cable clips
  cab    the mobile set hung under a cab's dash: a zinc U-bracket screwed up under the dash, the set
         between its arms on two thumb screws (black steel case with louvres, brushed front, channel
         figures, meter, knobs, toggles), the palm microphone hanging in its clip beside it on a curly
         cord from the front socket, the power lead (red, black, an inline fuse) and the coax out of
         the back and up behind the dash

Frames (Blender's, metres, z up, the front +x):

  shed   origin on the wall at the middle of the shelf's back edge, level with the shelf's top: the
         shelf comes out of the wall along +x, the wall is the plane x = 0 (nothing goes behind it)
  cab    origin at the middle of the bracket's top face, where it is screwed up under the dash: all of
         it hangs below z = 0, its front (the faceplate) +x toward whoever sits in the cab

Run it (Blender 4.2 or later, or the `bpy` module from pip on Python 3.11, as the hand tools are):

    python3.11 Tools/radio/blender_cb_sets.py [shed|cab ...] [--quick] [--no-render]

It writes Data/Radio/Models/<id>_LOD{0,1,2}.glb and Data/Radio/Models/models.json (bounds, triangles,
the front and the mount: Tools/radio/ue_import_radio.py and Tools/radio/place_cab_sets.py read it) and
previews in Data/Radio/Models/Previews (not kept in Git). As with the tools and the lights, it refuses
to write a set whose pieces have two faces in one plane (z-fighting).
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
OUT = os.path.join(ROOT, "Data", "Radio", "Models")
LABELS = os.path.join(OUT, "Labels")
RES, SAMPLES = (1200, 900), 48


def materials():
    M = {}
    M["blacksteel"] = K.m_paint("blacksteel", (0.03, 0.03, 0.032), 0.5, wear=0.35, grime=0.35)
    M["zinc"] = K.m_metal("zinc", (0.66, 0.67, 0.68), 0.42, var=0.12, grime=0.45)
    M["chrome"] = K.m_metal("chrome", (0.86, 0.86, 0.87), 0.12, var=0.04, grime=0.3, bump=0.02)
    M["steel"] = K.m_metal("steel", (0.60, 0.60, 0.61), 0.38, var=0.08, grime=0.45)
    M["alu"] = K.m_metal("alu", (0.78, 0.79, 0.80), 0.30, var=0.05, brushed="y", grime=0.35)
    M["knob"] = K.m_plastic("knob", (0.02, 0.02, 0.022), 0.35, texture=0.05)
    M["blackplastic"] = K.m_plastic("blackplastic", (0.025, 0.025, 0.027), 0.45, texture=0.1)
    M["greyplastic"] = K.m_plastic("greyplastic", (0.12, 0.125, 0.13), 0.5, texture=0.12)
    M["smoked"] = K.m_flat("smoked", (0.05, 0.008, 0.006), 0.06)
    M["led"] = K.m_flat("led", (0.95, 0.07, 0.03), 0.3)
    M["needle"] = K.m_plastic("needle", (0.7, 0.06, 0.03), 0.3, var=0.02)
    M["redplastic"] = K.m_plastic("redplastic", (0.6, 0.04, 0.02), 0.3, var=0.04)
    M["cable"] = K.m_rubber("cable", (0.02, 0.02, 0.022), 0.6, grime=0.4)
    M["redwire"] = K.m_plastic("redwire", (0.5, 0.03, 0.02), 0.45, grime=0.4)
    M["rubber"] = K.m_rubber("rubber")
    M["woodgrain"] = K.m_plastic("woodgrain", (0.17, 0.09, 0.04), 0.5, var=0.25, grime=0.35, texture=0.2, scale=120.0)
    M["greypaint"] = K.m_paint("greypaint", (0.36, 0.37, 0.36), 0.5, wear=0.4, grime=0.45)
    M["plank"] = K.m_paint("plank", (0.30, 0.31, 0.27), 0.6, wear=0.55, base=(0.26, 0.17, 0.09), grime=0.55, chips=0.6)
    M["bracketpaint"] = K.m_paint("bracketpaint", (0.08, 0.17, 0.12), 0.5, wear=0.5, grime=0.5)
    M["fuse"] = K.m_plastic("fuse", (0.08, 0.08, 0.09), 0.4)
    return M


# ---------------------------------------------------------------------------------------------
# Shapes shared by both sets

def knob(name, r, h, mat, knurl=0, skirt=0.0, at=(0, 0, 0), M=None):
    """A radio knob on a front facing +x: a skirt, the body (knurled if asked), a domed cap, a line on
    its face; at is the knob's back, on the faceplate."""
    prof = [(0, 0)]
    if skirt > 0:
        prof += [(r + skirt, 0.0), (r + skirt, h * 0.12), (r * 0.98, h * 0.16)]
    else:
        prof += [(r, 0.0)]
    prof += [(r, h * 0.85), (r * 0.9, h), (0, h * 1.02)]
    rf = None
    if knurl:
        rf = lambda t, hh, rr: rr * (1.0 - 0.06 * max(0.0, math.cos(knurl * t))) if h * 0.18 < hh < h * 0.86 else rr
    o = K.lathe(name, prof, 72 if knurl else 48, mat, axis="X", rfunc=rf, smooth=35.0 if not knurl else 25.0)
    K.place(o, loc=(at[0] - 0.0003, at[1], at[2]))   # (its back 0.3 mm into the plate: no shared plane)
    out = [o]
    if M is not None:
        # The pointer line: a white-ish fleck standing 0.2 mm off the cap, along +z.
        out.append(K.box(name + "_line", (0.0004, r * 0.08, r * 0.55), at=(at[0] + h * 1.0 + 0.0002, at[1], at[2] + r * 0.45), mat=M["zinc"]))
    return out


def toggle(name, at, M, up=True):
    """A bat-handle toggle on a front facing +x: the threaded bush, its nut, the lever up or down."""
    x, y, z = at
    parts = [K.cyl(name + "_bush", 0.0032, 0.007, 20, M["chrome"], axis="X", at=(x + 0.003, y, z)),
             K.lathe(name + "_nut", [(0.0045, 0.0), (0.0045, 0.0022), (0.0034, 0.0025)], 6, M["chrome"], axis="X", cap=True)]
    K.place(parts[1], loc=(x - 0.0003, y, z))
    K.flat(parts[1])
    lever = K.lathe(name + "_bat", [(0, 0), (0.0012, 0), (0.0014, 0.009), (0.0019, 0.012), (0.0016, 0.014), (0, 0.0142)], 16, M["chrome"])
    K.place(lever, rot=(0, 90 - (25 if up else -25), 0))
    K.place(lever, loc=(x + 0.006, y, z))
    parts.append(lever)
    return parts


def seven_segments(name, digits, x, y0, zc, height, mat):
    """Red LED figures on a window facing +x: each segment a sliver 0.2 mm proud of x."""
    out = []
    w = height * 0.55
    t = height * 0.12
    shapes = {"0": "abcdef", "1": "bc", "2": "abged", "3": "abgcd", "4": "fgbc", "5": "afgcd", "6": "afgedc", "7": "abc", "8": "abcdefg", "9": "abcdfg"}
    for i, d in enumerate(digits):
        cy = y0 + i * (w + height * 0.25)
        hz, hy = height / 2, w / 2
        pos = {"a": (cy, zc + hz, True), "g": (cy, zc, True), "d": (cy, zc - hz, True),
               "f": (cy - hy, zc + hz / 2, False), "b": (cy + hy, zc + hz / 2, False),
               "e": (cy - hy, zc - hz / 2, False), "c": (cy + hy, zc - hz / 2, False)}
        for s in shapes[d]:
            yy, zz, horiz = pos[s]
            size = (0.0004, w * 0.86, t) if horiz else (0.0004, t, hz * 0.86)
            out.append(K.box("%s_%s%d" % (name, s, i), size, at=(x + 0.0001, yy, zz), mat=mat))
    return out


def meter_face(w, h):
    """An S/RF meter's printed card: the arc of marks 1..9 and +20 dB, S and RF under them."""
    card, ink, red = (0.86, 0.80, 0.62), (0.08, 0.07, 0.06), (0.7, 0.08, 0.04)
    cx, cy = w / 2, -h * 0.55
    items = [("rect", (0, 0, w, h), card)]
    r0, r1 = h * 1.18, h * 1.30
    marks = ["1", "3", "5", "7", "9", "+20", "+40"]
    for k, m in enumerate(marks):
        a = 125 - k * (70 / (len(marks) - 1))
        col = red if m.startswith("+") else ink
        items.append(("tick", (cx, cy), r0, r1, a, w * 0.012, col))
        rr = r1 + h * 0.13
        items.append(("text", m, (cx + rr * math.cos(math.radians(a)), cy + rr * math.sin(math.radians(a))), h * 0.16, col, True))
    items.append(("ring", (cx, cy), r0 - h * 0.015, r0, ink))
    items.append(("text", "S", (w * 0.12, h * 0.16), h * 0.17, ink, True))
    items.append(("text", "RF", (w * 0.88, h * 0.16), h * 0.17, ink, True))
    return items


def front_labels(w, h, rows):
    """A faceplate's printed names: rows of (text, u m, v m, size m)."""
    items = [("rect", (0, 0, w, h), (0.70, 0.71, 0.72))]
    for (t, u, v, s) in rows:
        items.append(("text", t, (u, v), s, (0.06, 0.06, 0.065), True))
    return items


def coil_along(pts, r_coil, turns_per_m, n_per_turn=10):
    """Points of a curly cord's coil wound round a smooth path through pts (Catmull-Rom)."""
    P = [Vector(p) for p in pts]
    path = []
    for i in range(len(P) - 1):
        p0 = P[max(i - 1, 0)]
        p1, p2 = P[i], P[i + 1]
        p3 = P[min(i + 2, len(P) - 1)]
        for k in range(24):
            t = k / 24
            t2, t3 = t * t, t * t * t
            path.append(0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 + (-p0 + 3 * p1 - 3 * p2 + p3) * t3))
    path.append(P[-1])
    L = sum((b - a).length for a, b in zip(path, path[1:]))
    n = max(int(L * turns_per_m * n_per_turn), 8)
    # Resample evenly, then wind round it with a frame carried along the path.
    cum = [0.0]
    for a, b in zip(path, path[1:]):
        cum.append(cum[-1] + (b - a).length)
    out = []
    ref = Vector((0, 0, 1))
    j = 0
    for k in range(n + 1):
        s = L * k / n
        while j < len(cum) - 2 and cum[j + 1] < s:
            j += 1
        seg = max(cum[j + 1] - cum[j], 1e-9)
        f = (s - cum[j]) / seg
        c = path[j].lerp(path[j + 1], f)
        tan = (path[j + 1] - path[j]).normalized()
        if abs(tan.dot(ref)) > 0.95:
            ref = Vector((1, 0, 0))
        u = tan.cross(ref).normalized()
        v = tan.cross(u).normalized()
        a = 2 * math.pi * turns_per_m * s
        out.append(tuple(c + (u * math.cos(a) + v * math.sin(a)) * r_coil))
    return out


def plug_259(name, at, axis_dir, M):
    """A PL-259 coax plug (knurled chrome nut, body) with its cable's strain sleeve, pointing along
    axis_dir from at (the socket's face)."""
    o = K.lathe(name, [(0, 0), (0.0095, 0.0), (0.0095, 0.016), (0.0075, 0.018), (0.0062, 0.020), (0.0062, 0.032), (0.0048, 0.034), (0.0048, 0.05), (0, 0.05)],
                48, M["chrome"], rfunc=lambda t, h, r: r * (1.0 - 0.05 * max(0.0, math.cos(30 * t))) if 0.001 < h < 0.015 else r)
    d = Vector(axis_dir).normalized()
    K.transform_obj(o, Matrix.Translation(Vector(at)) @ d.to_track_quat("Z", "Y").to_matrix().to_4x4())
    return o


# ---------------------------------------------------------------------------------------------
# The cab's set: hung under the dash

def build_cab(M):
    parts = []
    W, D, H = 0.160, 0.185, 0.050      # the case: across (y), deep (x), high (z)
    top = -0.020                        # the case's top, 2 cm under the bracket
    zc = top - H / 2
    fx = 0.080                          # the case's front (the faceplate's back)
    bx = fx - D
    # The bracket: a zinc plate under the dash and its two arms, 1.5 mm steel, the thumb screws through.
    parts.append(K.box("plate", (0.075, 0.196, 0.0025), at=(-0.005, 0, -0.00125), mat=M["zinc"], bev=0.0006))
    for s in (1, -1):
        y = s * (W / 2 + 0.0024)
        parts.append(K.box("arm", (0.050, 0.0016, 0.064), at=(-0.005, y, -0.0335), mat=M["zinc"], bev=0.0004))
        parts.append(K.box("fold", (0.050, 0.006, 0.0025), at=(-0.005, s * (0.098 - 0.003 - 0.0002), -0.0016), mat=M["zinc"], bev=0.0005))
        kn = K.lathe("thumb", [(0, 0), (0.011, 0.0), (0.0125, 0.0015), (0.0125, 0.008), (0.011, 0.0095), (0.004, 0.011), (0, 0.011)], 40, M["blackplastic"],
                     rfunc=lambda t, h, r: r * (1.0 - 0.10 * max(0.0, math.cos(8 * t))) if 0.0016 < h < 0.0079 else r)
        K.place(kn, rot=(-90 * s, 0, 0))
        K.place(kn, loc=(-0.005, y + s * 0.0009, zc))
        parts.append(kn)
        parts.append(K.cyl("washer", 0.0068, 0.0012, 24, M["zinc"], axis="Y", at=(-0.005, y + s * 0.0013, zc)))
    for x in (-0.03, 0.02):
        for yy in (-0.07, 0.07):
            parts.append(K.cyl("screw", 0.0042, 0.0016, 20, M["zinc"], at=(x, yy, -0.0032)))
    # The case: black steel, a louvred top (grooves cut across it), the sides' screws.
    case = K.box("case", (D, W, H), at=((fx + bx) / 2, 0, zc), mat=M["blacksteel"], bev=0.0025, segs=3)
    for k in range(9):
        cut = K.box("louvre", (0.0035, W * 0.62, 0.006), at=(bx + 0.04 + k * 0.012, 0, top + 0.0015))
        K.boolean(case, cut)
    K.smooth_by_angle(case, 35)
    parts.append(case)
    for s in (1, -1):
        for x in (bx + 0.03, fx - 0.03):
            parts.append(K.cyl("csrew", 0.0028, 0.0012, 16, M["chrome"], axis="Y", at=(x, s * (W / 2 + 0.0004), zc - 0.012)))
    # The faceplate: brushed aluminium, its names printed on.
    fw, fh, ft = W + 0.004, H + 0.006, 0.0035
    face = K.box("face", (ft, fw, fh), at=(fx + ft / 2 - 0.0004, 0, zc), mat=M["alu"], bev=0.0012)
    ff = fx + ft - 0.0004                                 # the faceplate's front
    rows = [("VOL", 0.026, 0.006, 0.0032), ("SQ", 0.047, 0.006, 0.0032), ("CHANNEL", 0.140, 0.005, 0.0030),
            ("27/81  40 CH  FM", 0.104, 0.050, 0.0030), ("MIC", 0.012, 0.050, 0.0026)]
    img = K.label_image("cab_face", 1536, int(1536 * fh / fw), fw, fh, (0.70, 0.71, 0.72), front_labels(fw, fh, rows), os.path.join(LABELS, "cab_face.png"))
    mface = K.m_image("cabface", img, "Label", rough=0.35, metal=0.6)
    on_front = lambda c: c.x > ff - 0.0002
    K.paint_faces(face, mface, on_front)
    K.uv_planar(face, "Label", (ff, -fw / 2, zc - fh / 2), (0, 1, 0), (0, 0, 1), fw, fh, on_front)
    parts.append(face)
    # u along -y from the plate's left edge (+y), v up from its bottom: a point on it.
    P = lambda u, v, dx=0.0: (ff + dx, -fw / 2 + u, zc - fh / 2 + v)
    # The channel figures behind a smoked window, the meter beside them.
    win_u, win_v = 0.104, 0.030
    parts.append(K.box("window", (0.0012, 0.032, 0.016), at=P(win_u, win_v, 0.0004), mat=M["smoked"], bev=0.0004))
    parts += seven_segments("ch", "19", ff + 0.0010, -fw / 2 + win_u - 0.0042, zc - fh / 2 + win_v, 0.0105, M["led"])
    mu, mv, mw, mh = 0.069, 0.026, 0.024, 0.014
    bez = K.box("mbezel", (0.0016, mw + 0.003, mh + 0.003), at=P(mu, mv, 0.0006), mat=M["blackplastic"], bev=0.0005)
    parts.append(bez)
    card = K.box("mcard", (0.0006, mw, mh), at=P(mu, mv, 0.0013), mat=None)
    mimg = K.label_image("cab_meter", 768, int(768 * mh / mw), mw, mh, (0.86, 0.80, 0.62), meter_face(mw, mh), os.path.join(LABELS, "cab_meter.png"))
    K.set_mat(card, K.m_image("cabmeter", mimg, "Label", rough=0.6))
    K.uv_planar(card, "Label", (ff + 0.0016, -fw / 2 + mu - mw / 2, zc - fh / 2 + mv - mh / 2), (0, 1, 0), (0, 0, 1), mw, mh, lambda c: c.x > ff + 0.0014)
    parts.append(card)
    nd = K.box("mneedle", (0.0003, 0.0005, mh * 0.85), at=P(mu + 0.004, mv - 0.001, 0.0018), mat=M["needle"], rot=(-28, 0, 0))
    parts.append(nd)
    # Knobs: volume and squelch at the left, the big knurled channel knob at the right.
    for u in (0.026, 0.047):
        parts += knob("knob", 0.0065, 0.012, M["knob"], knurl=0, skirt=0.0012, at=P(u, 0.024), M=M)
    parts += knob("chknob", 0.0115, 0.017, M["knob"], knurl=24, skirt=0.0015, at=P(0.140, 0.027), M=M)
    # Toggles: PA/CB and the dimmer.
    parts += toggle("tg1", P(0.069, 0.010, 0.0), M, up=False)
    parts += toggle("tg2", P(0.084, 0.010, 0.0), M, up=True)
    # The mic socket at the far left, the mic's plug in it.
    sock = P(0.012, 0.032)
    parts.append(K.tube_ring("socket", 0.0075, 0.0058, 0.004, 40, M["chrome"], axis="X", at=(sock[0] + 0.0016, sock[1], sock[2])))
    parts.append(K.lathe("micplug", [(0, 0), (0.0057, 0.0), (0.0057, 0.004), (0.0068, 0.0045), (0.0068, 0.016), (0.0045, 0.020), (0.0035, 0.030), (0, 0.031)], 40, M["chrome"],
                         axis="X", rfunc=lambda t, h, r: r * (1.0 - 0.06 * max(0.0, math.cos(20 * t))) if 0.005 < h < 0.015 else r))
    K.place(parts[-1], loc=(sock[0] + 0.0001, sock[1], sock[2]))
    parts.append(K.cyl("relief", 0.0033, 0.016, 20, M["cable"], axis="X", at=(sock[0] + 0.036, sock[1], sock[2])))
    # The palm mic in its clip, beside the set on the dash's underside (+y), its grille to the front.
    my, mz = 0.132, -0.072
    mic_w, mic_t, mic_h = 0.056, 0.026, 0.090
    body = K.extrude_outline("mic", K.rounded_rect(mic_w, mic_h, 0.016), mic_t, M["blackplastic"], plane="YZ", at=(0.0, my, mz), bev=0.004, segs=3)
    parts.append(body)
    gr = K.extrude_outline("grille", K.rounded_rect(mic_w * 0.7, mic_h * 0.5, 0.008), 0.004, M["greyplastic"], plane="YZ", at=(mic_t / 2 - 0.0012, my, mz + 0.012), bev=0.0008)
    parts.append(gr)
    for k in range(7):
        parts.append(K.box("slot", (0.0008, mic_w * 0.6, 0.0016), at=(mic_t / 2 + 0.0010, my, mz - 0.006 + k * 0.0055), mat=M["blackplastic"]))
    parts.append(K.box("ptt", (0.014, 0.004, 0.038), at=(0.0, my + mic_w / 2 + 0.0012, mz + 0.004), mat=M["greyplastic"], bev=0.0015))
    parts.append(K.box("hang", (0.006, 0.014, 0.012), at=(-mic_t / 2 - 0.002, my, mz + mic_h / 2 - 0.016), mat=M["blackplastic"], bev=0.002))
    parts.append(K.extrude_outline("clip", [(-0.009, 0.0), (0.009, 0.0), (0.009, -0.026), (0.004, -0.032), (-0.004, -0.032), (-0.009, -0.026)], 0.0014, M["chrome"], plane="YZ",
                                   at=(-mic_t / 2 - 0.0058, my, -0.0004), bev=0.0003))
    parts.append(K.box("clipplate", (0.022, 0.026, 0.0016), at=(-mic_t / 2 - 0.006, my, -0.0008), mat=M["chrome"], bev=0.0004))
    parts.append(K.cyl("micrelief", 0.0035, 0.014, 20, M["cable"], at=(0.0, my, mz - mic_h / 2 - 0.006)))
    # The curly cord: from the plug's tail down in a loop under the set and up into the mic's foot.
    a = Vector((sock[0] + 0.044, sock[1], sock[2]))
    b = Vector((0.0, my, mz - mic_h / 2 - 0.013))
    path = [tuple(a), tuple(a + Vector((0.012, 0.0, -0.03))), (fx + 0.03, -0.02, -0.17), (0.04, 0.08, -0.20), (0.01, my, -0.15), tuple(b)]
    parts.append(K.pipe("cord", coil_along(path, 0.0055, 95.0, 10), 0.0016, M["cable"], res=8, segs_per=2))
    # Out of the back: the coax up behind the dash, the power lead (red, black, an inline fuse).
    parts.append(K.cyl("so239", 0.008, 0.006, 32, M["chrome"], axis="X", at=(bx - 0.0028, -0.04, zc + 0.006)))
    parts.append(plug_259("pl259", (bx - 0.005, -0.04, zc + 0.006), (-1, 0, 0), M))
    parts.append(K.pipe("coax", [(bx - 0.054, -0.04, zc + 0.006), (bx - 0.075, -0.04, zc + 0.012), (bx - 0.085, -0.045, -0.012), (bx - 0.09, -0.05, -0.004)], 0.0029, M["cable"], res=12))
    parts.append(K.box("grommet", (0.010, 0.012, 0.006), at=(bx - 0.016, 0.045, zc - 0.008), mat=M["rubber"], bev=0.002))
    for (dy, mat, run) in ((0.041, M["redwire"], 0.09), (0.049, M["cable"], 0.05)):
        pts = [(bx - 0.018, dy, zc - 0.008), (bx - 0.04, dy, zc - 0.006), (bx - 0.06, dy + 0.01, zc + 0.006), (bx - run, dy + 0.02, -0.010), (bx - run - 0.005, dy + 0.02, -0.0035)]
        parts.append(K.pipe("lead", pts, 0.0017, mat, res=8))
    parts.append(K.box("fuseholder", (0.03, 0.008, 0.008), at=(bx - 0.07, 0.052, zc + 0.002), mat=M["fuse"], bev=0.003, rot=(0, -20, 0)))
    info = {"name": "Cab CB set", "about": "a 40-channel mobile CB on a U-bracket under the dash, its palm mic in a clip beside it",
            "front": [1.0, 0.0, 0.0], "mount": [0.0, 0.0, 0.0],
            "use": [fx + 0.02, 0.0, zc]}
    return parts, info


# ---------------------------------------------------------------------------------------------
# The shed's base station, on its shelf

def build_shed(M):
    parts = []
    SW, SD, ST = 0.42, 0.28, 0.018                  # the shelf: along the wall (y), out (x), thick
    parts.append(K.box("shelf", (SD, SW, ST), at=(0.0035 + SD / 2, 0, -ST / 2), mat=M["plank"], bev=0.0025))
    # Two pressed steel brackets: a leg on the wall, an arm under the shelf, a brace between, screws.
    for s in (1, -1):
        y = s * 0.165
        outline = [(0.0, -0.215), (0.0035, -0.215), (0.0035, -0.04), (0.20, -0.0185), (0.24, -0.0185), (0.24, -0.0175), (0.0, -0.0175)]
        parts.append(K.extrude_outline("leg", [(0.0005, -0.215), (0.0035, -0.215), (0.0035, -0.0182), (0.0005, -0.0182)], 0.026, M["bracketpaint"], plane="XZ", at=(0, y, 0), bev=0.0004))
        parts.append(K.extrude_outline("arm", [(0.0028, -0.0215), (0.235, -0.0215), (0.235, -0.0182), (0.0028, -0.0182)], 0.026, M["bracketpaint"], plane="XZ", at=(0, y, 0), bev=0.0004))
        brace = K.pipe("brace", [(0.006, y, -0.19), (0.10, y, -0.10), (0.19, y, -0.024)], 0.0045, M["bracketpaint"], res=8)
        parts.append(brace)
        for z in (-0.06, -0.17):
            parts.append(K.cyl("wscrew", 0.0045, 0.002, 20, M["zinc"], axis="X", at=(0.0043, y, z)))
        parts.append(K.cyl("sscrew", 0.004, 0.0016, 20, M["zinc"], at=(0.17, y, -0.0222)))
        del outline
    # The base set: a woodgrain wrap, a brushed front, feet on the shelf.
    W, D, H = 0.265, 0.205, 0.088
    cy = -0.065
    bx, fx = 0.065, 0.065 + D
    zb = 0.0045                                    # the case's bottom (on its feet)
    zc = zb + H / 2
    case = K.box("basecase", (D, W, H), at=((bx + fx) / 2, cy, zc), mat=M["woodgrain"], bev=0.004, segs=3)
    parts.append(case)
    for x in (bx + 0.025, fx - 0.025):
        for yy in (cy - W / 2 + 0.025, cy + W / 2 - 0.025):
            parts.append(K.cyl("foot", 0.009, 0.0050, 24, M["rubber"], at=(x, yy, 0.0022), chamfer=0.0012))
    # Vents in the top: a grille of slots in a black insert.
    parts.append(K.box("vent", (0.07, W * 0.5, 0.0016), at=(bx + 0.06, cy, zb + H + 0.0003), mat=M["blackplastic"], bev=0.0004))
    for k in range(8):
        parts.append(K.box("ventbar", (0.004, W * 0.48, 0.0008), at=(bx + 0.033 + k * 0.0078, cy, zb + H + 0.0013), mat=M["blacksteel"]))
    fw, fh, ft = W - 0.006, H - 0.010, 0.003
    face = K.box("bface", (ft, fw, fh), at=(fx + ft / 2 - 0.0006, cy, zc), mat=M["alu"], bev=0.001)
    ff = fx + ft - 0.0006
    rows = [("VOLUME", 0.040, 0.010, 0.0036), ("SQUELCH", 0.070, 0.010, 0.0036), ("RF GAIN", 0.100, 0.010, 0.0036),
            ("MIC GAIN", 0.130, 0.010, 0.0036), ("CHANNEL", 0.214, 0.008, 0.0036), ("POWER", 0.013, 0.054, 0.0030),
            ("MIC", 0.246, 0.010, 0.0032), ("NB", 0.160, 0.050, 0.0030), ("PA", 0.177, 0.050, 0.0030),
            ("KINTYRE BASE 40", 0.094, 0.070, 0.0048), ("27/81 MHz FM", 0.200, 0.070, 0.0036)]
    img = K.label_image("shed_face", 2048, int(2048 * fh / fw), fw, fh, (0.70, 0.71, 0.72), front_labels(fw, fh, rows), os.path.join(LABELS, "shed_face.png"))
    mface = K.m_image("shedface", img, "Label", rough=0.35, metal=0.6)
    on_front = lambda c: c.x > ff - 0.0002
    K.paint_faces(face, mface, on_front)
    K.uv_planar(face, "Label", (ff, cy - fw / 2, zc - fh / 2), (0, 1, 0), (0, 0, 1), fw, fh, on_front)
    parts.append(face)
    P = lambda u, v, dx=0.0: (ff + dx, cy - fw / 2 + u, zc - fh / 2 + v)
    # The big meter, the channel figures beside it.
    mu, mv, mw, mh = 0.075, 0.042, 0.064, 0.030
    parts.append(K.box("bmbezel", (0.0024, mw + 0.006, mh + 0.006), at=P(mu, mv, 0.0010), mat=M["blackplastic"], bev=0.0008))
    card = K.box("bmcard", (0.0006, mw, mh), at=P(mu, mv, 0.0023), mat=None)
    mimg = K.label_image("shed_meter", 1024, int(1024 * mh / mw), mw, mh, (0.86, 0.80, 0.62), meter_face(mw, mh), os.path.join(LABELS, "shed_meter.png"))
    K.set_mat(card, K.m_image("shedmeter", mimg, "Label", rough=0.6))
    K.uv_planar(card, "Label", (ff + 0.0026, cy - fw / 2 + mu - mw / 2, zc - fh / 2 + mv - mh / 2), (0, 1, 0), (0, 0, 1), mw, mh, lambda c: c.x > ff + 0.0024)
    parts.append(card)
    parts.append(K.box("bmneedle", (0.0003, 0.0007, mh * 0.85), at=P(mu + 0.006, mv - 0.002, 0.0029), mat=M["needle"], rot=(-24, 0, 0)))
    win_u, win_v = 0.150, 0.038
    parts.append(K.box("bwindow", (0.0014, 0.040, 0.022), at=P(win_u, win_v, 0.0005), mat=M["smoked"], bev=0.0005))
    parts += seven_segments("bch", "19", ff + 0.0012, cy - fw / 2 + win_u - 0.0058, zc - fh / 2 + win_v, 0.0145, M["led"])
    for u in (0.040, 0.070, 0.100, 0.130):
        parts += knob("bknob", 0.0080, 0.014, M["knob"], knurl=0, skirt=0.0015, at=P(u, 0.022), M=M)
    parts += knob("bchknob", 0.0165, 0.022, M["knob"], knurl=30, skirt=0.002, at=P(0.214, 0.034), M=M)
    parts += toggle("btg1", P(0.160, 0.040), M, up=True)
    parts += toggle("btg2", P(0.177, 0.040), M, up=False)
    # Power: a red rocker with its bezel; the mic socket under it, the desk mic's plug in it.
    parts.append(K.box("prbezel", (0.0018, 0.014, 0.010), at=P(0.013, 0.040, 0.0006), mat=M["blackplastic"], bev=0.0005))
    parts.append(K.box("prock", (0.003, 0.010, 0.0075), at=P(0.013, 0.040, 0.0018), mat=M["redplastic"], bev=0.0012, rot=(0, 0, 0)))
    sock = P(0.246, 0.020)
    parts.append(K.tube_ring("bsocket", 0.0078, 0.0060, 0.004, 40, M["chrome"], axis="X", at=(sock[0] + 0.0016, sock[1], sock[2])))
    parts.append(K.lathe("bmicplug", [(0, 0), (0.0059, 0.0), (0.0059, 0.004), (0.007, 0.0045), (0.007, 0.016), (0.0046, 0.020), (0.0036, 0.030), (0, 0.031)], 40, M["chrome"],
                         axis="X", rfunc=lambda t, h, r: r * (1.0 - 0.06 * max(0.0, math.cos(20 * t))) if 0.005 < h < 0.015 else r))
    K.place(parts[-1], loc=(sock[0] + 0.0001, sock[1], sock[2]))
    # The power supply: a grey steel box behind the mic, its meter, rocker and terminals to the front.
    py, pW, pD, pH = 0.135, 0.115, 0.150, 0.078
    pbx = 0.012
    pfx = pbx + pD
    pzc = 0.0035 + pH / 2
    psu = K.box("psu", (pD, pW, pH), at=((pbx + pfx) / 2, py, pzc), mat=M["greypaint"], bev=0.003, segs=3)
    for s in (1, -1):
        for k in range(6):
            cut = K.box("pslot", (0.035, 0.008, 0.0035), at=(pbx + 0.05, py + s * pW / 2, pzc + 0.022 - k * 0.0075))
            K.boolean(psu, cut)
    K.smooth_by_angle(psu, 35)
    parts.append(psu)
    for x in (pbx + 0.02, pfx - 0.02):
        for yy in (py - pW / 2 + 0.02, py + pW / 2 - 0.02):
            parts.append(K.cyl("pfoot", 0.007, 0.0045, 20, M["rubber"], at=(x, yy, 0.0018), chamfer=0.001))
    pf = pfx + 0.0004
    parts.append(K.box("pmbezel", (0.002, 0.044, 0.030), at=(pf, py + 0.018, pzc + 0.012), mat=M["blackplastic"], bev=0.0006))
    pcard = K.box("pmcard", (0.0006, 0.038, 0.024), at=(pf + 0.0011, py + 0.018, pzc + 0.012), mat=None)
    vimg = K.label_image("psu_meter", 768, 480, 0.038, 0.024, (0.9, 0.88, 0.8),
                         [("rect", (0, 0, 0.038, 0.024), (0.9, 0.88, 0.8))] +
                         [("tick", (0.019, -0.012), 0.027, 0.030, 130 - k * 16, 0.0005, (0.08, 0.07, 0.06)) for k in range(6)] +
                         [("text", str(5 * k), (0.019 + 0.0335 * math.cos(math.radians(130 - k * 16)), -0.012 + 0.0335 * math.sin(math.radians(130 - k * 16))), 0.0028, (0.08, 0.07, 0.06), True) for k in range(6)] +
                         [("text", "DC VOLTS", (0.019, 0.004), 0.0032, (0.08, 0.07, 0.06), True)],
                         os.path.join(LABELS, "psu_meter.png"))
    K.set_mat(pcard, K.m_image("psumeter", vimg, "Label", rough=0.6))
    K.uv_planar(pcard, "Label", (pf + 0.0014, py + 0.018 - 0.019, pzc + 0.012 - 0.012), (0, 1, 0), (0, 0, 1), 0.038, 0.024, lambda c: c.x > pf + 0.0012)
    parts.append(pcard)
    parts.append(K.box("pmneedle", (0.0003, 0.0006, 0.019), at=(pf + 0.0017, py + 0.016, pzc + 0.010), mat=M["needle"], rot=(12, 0, 0)))
    parts.append(K.box("pbezel", (0.0018, 0.014, 0.020), at=(pf + 0.0004, py - 0.033, pzc + 0.012), mat=M["blackplastic"], bev=0.0005))
    parts.append(K.box("prock2", (0.0035, 0.010, 0.016), at=(pf + 0.0015, py - 0.033, pzc + 0.012), mat=M["redplastic"], bev=0.0012, rot=(0, 6, 0)))
    for (dy, mat) in ((-0.02, M["redplastic"]), (0.02, M["blackplastic"])):
        parts.append(K.lathe("post", [(0, 0), (0.0065, 0.0), (0.0065, 0.006), (0.0045, 0.007), (0.0045, 0.011), (0.0055, 0.012), (0.0055, 0.016), (0, 0.0165)], 6 if False else 32, mat, axis="X"))
        K.place(parts[-1], loc=(pf - 0.0002, py + dy, pzc - 0.020))
    # The leads from its terminals round to the set's back, the coax up the wall in clips.
    for (dy, mat) in ((-0.02, M["redwire"]), (0.02, M["cable"])):
        pts = [(pf + 0.016, py + dy, pzc - 0.020), (pf + 0.03, py + dy, pzc - 0.032), (pf + 0.02, py - 0.075 + dy * 0.3, 0.006), (bx - 0.006, cy + 0.08 + dy * 0.3, 0.006),
               (bx - 0.004, cy + 0.06 + dy * 0.4, zc - 0.02)]
        parts.append(K.pipe("plead", pts, 0.0019, mat, res=8))
    parts.append(K.cyl("bso239", 0.0085, 0.006, 32, M["chrome"], axis="X", at=(bx - 0.0028, cy - 0.06, zc + 0.012)))
    parts.append(plug_259("bpl259", (bx - 0.005, cy - 0.06, zc + 0.012), (-1, 0, 0), M))
    coax = [(bx - 0.054, cy - 0.06, zc + 0.012), (0.016, cy - 0.075, zc + 0.035), (0.0062, cy - 0.10, zc + 0.10), (0.0062, cy - 0.10, 0.25), (0.0062, cy - 0.10, 0.60), (0.0068, cy - 0.10, 0.634), (0.0035, cy - 0.10, 0.642)]
    parts.append(K.pipe("bcoax", coax, 0.0036, M["cable"], res=12))
    parts.append(K.cyl("grommet", 0.0085, 0.004, 32, M["rubber"], axis="X", at=(0.0021, cy - 0.10, 0.642), chamfer=0.001))
    for z in (0.20, 0.42, 0.58):
        # A nailed saddle clip over it: the front bar, its two sides, a flange on the wall each side.
        yc = cy - 0.10
        parts.append(K.box("clipfront", (0.002, 0.0128, 0.008), at=(0.0108, yc, z), mat=M["greyplastic"], bev=0.0004))
        for t in (1, -1):
            parts.append(K.box("clipside", (0.0094, 0.0016, 0.0076), at=(0.0069, yc + t * 0.006, z), mat=M["greyplastic"], bev=0.0003))
            parts.append(K.box("clipflange", (0.002, 0.0065, 0.008), at=(0.0012, yc + t * 0.0091, z), mat=M["greyplastic"], bev=0.0003))
            parts.append(K.cyl("clipnail", 0.0013, 0.0008, 12, M["steel"], axis="X", at=(0.0024, yc + t * 0.0095, z)))
    # The desk mic: a weighted base, the press bar, a chrome stem, the head on a swivel, its cord.
    mx, my = 0.222, 0.135
    base = K.lathe("micbase", [(0, 0.0), (0.050, 0.0), (0.052, 0.004), (0.048, 0.012), (0.030, 0.026), (0.012, 0.030), (0, 0.031)], 64, M["blacksteel"])
    K.place(base, loc=(mx, my, 0.0015))
    parts.append(base)
    parts.append(K.cyl("micbasefelt", 0.049, 0.0025, 48, M["rubber"], at=(mx, my, 0.0008)))
    parts.append(K.box("pttbar", (0.026, 0.034, 0.008), at=(mx + 0.035, my, 0.016), mat=M["greyplastic"], bev=0.003, rot=(0, -28, 0)))
    parts.append(K.cyl("stem", 0.0055, 0.150, 32, M["chrome"], at=(mx, my, 0.031 + 0.075 - 0.002)))
    parts.append(K.cyl("collar", 0.009, 0.012, 32, M["chrome"], at=(mx, my, 0.034)))
    piv = Vector((mx, my, 0.031 + 0.150))
    parts.append(K.box("yoke", (0.012, 0.040, 0.006), at=(piv.x, piv.y, piv.z - 0.002), mat=M["chrome"], bev=0.0015))
    for s in (1, -1):
        parts.append(K.box("yokearm", (0.010, 0.003, 0.026), at=(piv.x, piv.y + s * 0.0195, piv.z + 0.010), mat=M["chrome"], bev=0.0008))
    head = K.lathe("michead", [(0, -0.040), (0.010, -0.038), (0.016, -0.028), (0.0175, -0.010), (0.0175, 0.012), (0.015, 0.030), (0.008, 0.040), (0, 0.042)], 48, M["greyplastic"])
    gr = K.lathe("micgrille", [(0, 0.031), (0.0125, 0.031), (0.012, 0.036), (0.0065, 0.0425), (0, 0.044)], 48, M["blacksteel"],
                 rfunc=lambda t, h, r: r * (1.0 - 0.04 * max(0.0, math.cos(36 * t))))
    for o in (head, gr):
        K.place(o, rot=(0, 62, 0))
        K.place(o, loc=(piv.x + 0.004, piv.y, piv.z + 0.022))
    parts += [head, gr]
    parts.append(K.cyl("micpivot", 0.004, 0.044, 20, M["chrome"], axis="Y", at=(piv.x, piv.y, piv.z + 0.016)))
    cord = [(mx, my - 0.044, 0.008), (mx + 0.05, my - 0.065, 0.0055), (sock[0] + 0.045, sock[1] + 0.006, 0.010), (sock[0] + 0.040, sock[1], sock[2] - 0.006), (sock[0] + 0.031, sock[1], sock[2])]
    parts.append(K.pipe("deskcord", cord, 0.0024, M["cable"], res=8))
    info = {"name": "Shed CB set", "about": "a 40-channel base station, its power supply and desk mic, on a shelf by the noticeboard",
            "front": [1.0, 0.0, 0.0], "mount": [0.0, 0.0, 0.0],
            "use": [fx + 0.05, cy, zc]}
    return parts, info


SETS = {
    "shed": (build_shed, 2048),
    "cab": (build_cab, 2048),
}


# ---------------------------------------------------------------------------------------------

def bounds(objs):
    pts = [o.matrix_world @ Vector(c) for o in objs for c in o.bound_box]
    lo = Vector([min(p[i] for p in pts) for i in range(3)])
    hi = Vector([max(p[i] for p in pts) for i in range(3)])
    return lo, hi


def preview(objs, path, set_id):
    sc = bpy.context.scene
    K.studio(sc, RES, SAMPLES)
    lo, hi = bounds(objs)
    c = (lo + hi) / 2
    size = max((hi - lo).length, 0.1)
    if set_id == "shed":
        K.ground_plane(sc, lo.z - 0.002, size=10.0)
        d = Vector((1.0, -0.55, 0.45)).normalized()
    else:
        d = Vector((1.0, -0.6, -0.35)).normalized()
    K.camera(sc, c + d * size * 1.7, c, lens=50)
    e = size * size * 10
    K.light(sc, "AREA", c + Vector((0.8, -0.6, 1.0)) * size * 3, c, 22 * e, size * 2.5)
    K.light(sc, "AREA", c + Vector((0.6, 1.0, 0.2)) * size * 3, c, 8 * e, size * 3, (0.85, 0.9, 1.0))
    K.light(sc, "AREA", c + Vector((1.0, 0.1, -0.6)) * size * 3, c, 10 * e, size * 1.5)
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)


def make(set_id, quick=False, render=True):
    builder, tex = SETS[set_id]
    K.reset()
    t0 = time.time()
    M = materials()
    parts, info = builder(M)
    parts = [p for p in parts if p is not None]
    fights = K.z_fighting(parts)
    for f in {(f[0], f[1]): f for f in fights}.values():
        print("%s: z-fighting between %s and %s, %.2f mm2 near %s" % (set_id, f[0], f[1], f[2] * 1e6, f[3]))
    if fights:
        raise SystemExit("FAILED: the %s set has %d faces that would z-fight" % (set_id, len(fights)))
    ob = K.join(parts, "cb_%s" % set_id)
    K.cleanup(ob)
    K.triangulate(ob)
    lo, hi = bounds([ob])
    if set_id == "shed" and lo.x < -1e-4:
        raise SystemExit("FAILED: the shed set goes %.1f mm into the wall" % (-lo.x * 1000))
    if set_id == "cab" and hi.z > 1e-4:
        raise SystemExit("FAILED: the cab set comes %.1f mm up into the dash" % (hi.z * 1000))
    print("%s: %d triangles in %.1f s, %s to %s m" % (set_id, K.triangles(ob), time.time() - t0, [round(v, 3) for v in lo], [round(v, 3) for v in hi]))
    prev_dir = os.path.join(OUT, "Previews")
    os.makedirs(prev_dir, exist_ok=True)
    if quick:
        if render:
            preview([ob], os.path.join(prev_dir, "quick_%s.png" % set_id), set_id)
        return None
    K.unwrap(ob)
    cap = set_id[:1].upper() + set_id[1:]
    K.bake_tool(ob, tex, samples=16, tool_id="cb%s" % cap)
    l1 = K.lod(ob, 0.5, ob.name + "_LOD1")
    l2 = K.lod(ob, 0.2, ob.name + "_LOD2")
    K.export_glb([ob], os.path.join(OUT, "%s_LOD0.glb" % set_id), materials=True)
    K.export_glb([l1], os.path.join(OUT, "%s_LOD1.glb" % set_id), materials=False)
    K.export_glb([l2], os.path.join(OUT, "%s_LOD2.glb" % set_id), materials=False)
    rec = {"id": set_id, "name": info["name"], "about": info["about"],
           "lod0": "%s_LOD0.glb" % set_id, "lod1": "%s_LOD1.glb" % set_id, "lod2": "%s_LOD2.glb" % set_id,
           "images": "cb%s" % cap, "texture": tex,
           "triangles": [K.triangles(ob), K.triangles(l1), K.triangles(l2)],
           "bounds_m": {"min": [round(v, 4) for v in lo], "max": [round(v, 4) for v in hi]},
           "front": info["front"], "mount_m": info["mount"], "use_m": [round(v, 4) for v in info["use"]], "zFighting": 0}
    bpy.data.objects.remove(l1)
    bpy.data.objects.remove(l2)
    if render:
        preview([ob], os.path.join(prev_dir, "%s.png" % set_id), set_id)
    print("%s: done in %.1f s" % (set_id, time.time() - t0))
    return rec


def main(argv):
    global RES, SAMPLES
    quick = "--quick" in argv
    if quick:
        RES, SAMPLES = (900, 680), 16
    render = "--no-render" not in argv
    ids = [a for a in argv if not a.startswith("--")] or list(SETS)
    for i in ids:
        if i not in SETS:
            raise SystemExit("unknown set %s (have %s)" % (i, ", ".join(SETS)))
    index_path = os.path.join(OUT, "models.json")
    index = json.load(open(index_path)) if os.path.isfile(index_path) else {}
    index.setdefault("sets", {})
    for i in ids:
        rec = make(i, quick, render)
        if rec:
            index["sets"][i] = rec
    if not quick:
        index["about"] = ("CB sets made by Tools/radio/blender_cb_sets.py. Blender frame (m): z up, the front +x. shed: origin on "
                          "the wall (x = 0) at the middle of the shelf's back edge, level with its top. cab: origin at the middle of "
                          "the bracket's top face, screwed up under the dash; all of it below z = 0. use_m: where a player works it "
                          "(in front of its knobs). glTF files are y up. Tools/radio/ue_import_radio.py imports them to /Game/Radio.")
        index["sets"] = dict(sorted(index["sets"].items()))
        with open(index_path, "w") as f:
            json.dump(index, f, indent=1)
            f.write("\n")


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    main(args)
