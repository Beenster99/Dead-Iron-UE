"""Bolts and screws you can see (the person, 30 Nov 2026: "the bolts need to be easier to see and actually
animated as real bolts (like Dead Iron original). When we undo a bolt it should fall to the ground").

Four small models, written to Data/Workshop/Bolts/ as glTF binaries:

  bolt_head.glb    a flanged hex bolt head, 22 mm across the flats (a touch bigger than a real M14's, so it
                   reads from a step back), zinc-plated: drawn on every bolt of every part that is done up
                   (Workshop/DITeardownComponent ShowBolts) and turning out of its hole as it is undone
  bolt.glb         the same head with its threaded shank, 35 mm: the bolt once it is out, falling to the
                   ground and lying there (Workshop/DIFallenBolt)
  screw_head.glb   a pan-head cross-point screw, 18 mm across: drawn on every screw done up
  screw.glb        the screw with its 20 mm pointed shank: one out, on the ground

Each one's origin is the middle of the face that sits on the part; it stands up along glTF +Y (Unreal's
up), the shank (if any) going down -Y. A head alone is shorter than it is wide on purpose: the game finds
its axis as its shortest side (as it does the wheel nut's, make_wheel_nut.py).

No Blender needed: plain Python writes the glTF. Run:  python Tools/workshop/make_bolt_heads.py
Tools/ue_build_workshop.py imports them as /Game/Workshop/SM_BoltHead, SM_Bolt, SM_ScrewHead, SM_Screw.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_wheel_nut import Mesh, flat, hex36, ring, side  # noqa: E402
import make_wheel_nut  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT_DIR = os.path.join(ROOT, "Data", "Workshop", "Bolts")

# The bolt: a flange (washer face) under a chamfered hex, a shallow chamfered top.
B_AF = 0.022
B_R_HEX = B_AF / 2 / math.cos(math.pi / 6)
B_R_FLANGE = 0.0165
B_H_FLANGE = 0.0028
B_H_HEX = 0.0105
B_CHAMFER = 0.0018
B_R_SHANK = 0.007
B_L_SHANK = 0.035
B_PITCH = 0.002

# The screw: a domed pan head with a cross cut in it, a pointed shank.
S_R_HEAD = 0.009
S_H_HEAD = 0.0042
S_R_SHANK = 0.0028
S_L_SHANK = 0.020
S_SLOT_W = 0.0013
S_SLOT_D = 0.0018


def bolt_head(m):
    seg = 36
    hexa = math.pi / 6
    top = B_H_FLANGE + B_H_HEX
    r_top = B_R_HEX - B_CHAMFER * 1.4
    f0 = ring(B_R_FLANGE, 0.0, seg)
    f1 = ring(B_R_FLANGE, B_H_FLANGE * 0.6, seg)
    f2 = ring(B_R_FLANGE - 0.001, B_H_FLANGE, seg)
    flat(m, f0, None, 0.0, False)
    side(m, f0, f1)
    side(m, f1, f2)
    side(m, f2, hex36(B_R_HEX, B_H_FLANGE, seg))
    h0 = ring(B_R_HEX, B_H_FLANGE, 6, hexa)
    h1 = ring(B_R_HEX, top - B_CHAMFER, 6, hexa)
    h2 = ring(r_top, top, 6, hexa)
    side(m, h0, h1)
    side(m, h1, h2)
    # The top: flat, with the maker's ring stamped round its middle (a low step catches the light).
    t0 = hex36(r_top, top, seg)
    t1 = ring(r_top * 0.62, top, seg)
    t2 = ring(r_top * 0.58, top + 0.0004, seg)
    flat(m, t0, t1, top, True)
    side(m, t1, t2)
    flat(m, t2, None, top + 0.0004, True)


def thread(m, r, y0, y1, pitch, tip):
    """A threaded shank from y0 down to y1 (y1 < y0): alternating crests and roots, pointed or blunt."""
    seg = 16
    root = r * 0.86
    rings = [ring(r, y0, seg)]
    y = y0
    crest = False
    while y - pitch / 2 > y1 + (r * 1.2 if tip else pitch):
        y -= pitch / 2
        rings.append(ring(r if crest else root, y, seg))
        crest = not crest
    for k in range(len(rings) - 1):
        side(m, rings[k], rings[k + 1])
    last = rings[-1]
    if tip:
        # Down to a point.
        point = (0.0, y1, 0.0)
        for k in range(seg):
            a, b = last[k], last[(k + 1) % seg]
            mx, mz = (a[0] + b[0]) / 2, (a[2] + b[2]) / 2
            m.tri(a, b, point, [mx, -0.5 * math.hypot(mx, mz), mz])
    else:
        # A blunt end, chamfered in to the thread's root.
        c0 = ring(root * 0.9, last[0][1] - pitch * 0.4, seg)
        side(m, last, c0)
        flat(m, c0, None, c0[0][1], False)


def bolt(m):
    bolt_head(m)
    thread(m, B_R_SHANK, 0.0, -B_L_SHANK, B_PITCH, tip=False)


def screw_head(m):
    seg = 32
    # The dome, in rings from the rim up.
    steps = 6
    rings = []
    for k in range(steps + 1):
        t = k / steps
        r = S_R_HEAD * math.cos(t * math.pi / 2 * 0.92)
        y = S_H_HEAD * (0.35 + 0.65 * math.sin(t * math.pi / 2 * 0.92)) if k else 0.0
        rings.append(ring(max(r, 0.0006), y, seg))
    flat(m, rings[0], None, 0.0, False)
    for k in range(steps):
        side(m, rings[k], rings[k + 1])
    top_y = rings[-1][0][1]
    flat(m, rings[-1], None, top_y, True)
    # The cross cut: two dark-looking grooves, drawn as thin walls sunk into the dome (their floors
    # below the dome's surface, so nothing is coplanar with it).
    for ang in (0.0, math.pi / 2):
        ca, sa = math.cos(ang), math.sin(ang)
        L = S_R_HEAD * 0.62
        w = S_SLOT_W / 2
        y_top = S_H_HEAD * 1.02
        y_bot = S_H_HEAD - S_SLOT_D
        # The groove's floor and its two walls, facing up and in.
        def p(u, v, y):
            return (u * ca - v * sa, y, u * sa + v * ca)
        m.quad(p(-L, -w, y_bot), p(L, -w, y_bot), p(L, w, y_bot), p(-L, w, y_bot), [0, 1, 0])
        m.quad(p(-L, -w, y_bot), p(L, -w, y_bot), p(L, -w, y_top), p(-L, -w, y_top), [sa, 0, -ca])
        m.quad(p(-L, w, y_bot), p(L, w, y_bot), p(L, w, y_top), p(-L, w, y_top), [-sa, 0, ca])


def screw(m):
    screw_head(m)
    thread(m, S_R_SHANK, 0.0, -S_L_SHANK, 0.0012, tip=True)


def write(m, path):
    """The wheel nut's writer (zinc-plated steel, one material); Unreal names each asset from its import task."""
    make_wheel_nut.OUT = path
    return make_wheel_nut.write(m)


MODELS = (
    ("bolt_head", bolt_head),
    ("bolt", bolt),
    ("screw_head", screw_head),
    ("screw", screw),
)


def build_all():
    out = []
    for name, fn in MODELS:
        m = Mesh()
        fn(m)
        path = os.path.join(OUT_DIR, name + ".glb")
        tris, lo, hi = write(m, path)
        size = [round((hi[k] - lo[k]) * 1000, 1) for k in range(3)]
        out.append((name, tris, size, path))
    return out


if __name__ == "__main__":
    for name, tris, size, path in build_all():
        print("%s: %d triangles, %s mm, written to %s" % (name, tris, size, path))
