"""The wheel nut (Data/Workshop/WheelNut/wheel_nut.glb), drawn on every bolt of every wheel (the person,
0.5.2: "Please add wheel nuts"). The game draws one on each wheel stud that is done up and takes it off
the wheel when the spanner undoes it (Workshop/DITeardownComponent: ShowNuts).

A flanged hex wheel nut, 27 mm across the flats at full size (the game scales it to each truck's wheel:
smaller on the trailer's and the little trucks' wheels), zinc-plated steel: a round washer face at the
bottom (on the wheel), a chamfered hex above, a domed top with the stud's end showing through. Its origin
is the middle of the face that sits on the wheel; it stands up along glTF +Y (Unreal's up). It is
shorter than it is wide on purpose: the game finds its axis as its shortest side.

No Blender needed: plain Python writes the glTF. Run:  python Tools/workshop/make_wheel_nut.py
Tools/ue_build_workshop.py imports it as /Game/Workshop/SM_WheelNut.
"""
import json
import math
import os
import struct

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "Data", "Workshop", "WheelNut", "wheel_nut.glb")

AF = 0.027                    # across the flats
R_HEX = AF / 2 / math.cos(math.pi / 6)   # across the corners / 2
R_FLANGE = 0.0185
H_FLANGE = 0.004
H_HEX = 0.016
CHAMFER = 0.0025
H_DOME = 0.004
R_STUD = 0.0075


class Mesh:
    def __init__(self):
        self.p, self.n, self.i = [], [], []

    def tri(self, a, b, c, out):
        """A triangle facing `out` (its normal; flat shading), wound counter-clockwise seen from there."""
        u = [b[k] - a[k] for k in range(3)]
        v = [c[k] - a[k] for k in range(3)]
        g = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
        if sum(g[k] * out[k] for k in range(3)) < 0:
            b, c = c, b
        L = math.sqrt(sum(x * x for x in out)) or 1.0
        nrm = [x / L for x in out]
        base = len(self.p)
        for q in (a, b, c):
            self.p.append(list(q))
            self.n.append(nrm)
        self.i += [base, base + 1, base + 2]

    def quad(self, a, b, c, d, out):
        self.tri(a, b, c, out)
        self.tri(a, c, d, out)


def ring(r, y, n, a0=0.0):
    return [(r * math.cos(a0 + 2 * math.pi * k / n), y, r * math.sin(a0 + 2 * math.pi * k / n)) for k in range(n)]


def side(m, lo, hi):
    """The wall between two rings of the same count, facing out from the axis."""
    n = len(lo)
    for k in range(n):
        a, b, c, d = lo[k], lo[(k + 1) % n], hi[(k + 1) % n], hi[k]
        mx, mz = (a[0] + b[0] + c[0] + d[0]) / 4, (a[2] + b[2] + c[2] + d[2]) / 4
        dy = (c[1] + d[1] - a[1] - b[1]) / 2
        dr = (math.hypot(c[0], c[2]) + math.hypot(d[0], d[2]) - math.hypot(a[0], a[2]) - math.hypot(b[0], b[2])) / 2
        L = math.hypot(mx, mz) or 1.0
        # Outward, tilted by the wall's slope (a chamfer leans in).
        out = [mx / L * dy, -dr, mz / L * dy]
        if abs(dy) < 1e-9:
            out = [0, 1 if dr < 0 else -1, 0]
        m.quad(a, b, c, d, out)


def flat(m, outer, inner, y, up):
    """A flat face between an outer ring and an inner ring (any counts), or a disc if inner is None."""
    nrm = [0, 1 if up else -1, 0]
    if inner is None:
        c = (0.0, y, 0.0)
        for k in range(len(outer)):
            m.tri(c, outer[k], outer[(k + 1) % len(outer)], nrm)
        return
    # Each outer edge to the nearest inner corner, then each inner edge to the outer point between.
    def ang(q):
        return math.atan2(q[2], q[0]) % (2 * math.pi)

    def nearest(ring_, q):
        return min(ring_, key=lambda r: abs((ang(r) - ang(q) + math.pi) % (2 * math.pi) - math.pi))

    for k in range(len(outer)):
        a, b = outer[k], outer[(k + 1) % len(outer)]
        mid = ((a[0] + b[0]) / 2, y, (a[2] + b[2]) / 2)
        m.tri(a, b, nearest(inner, mid), nrm)
    for k in range(len(inner)):
        a, b = inner[k], inner[(k + 1) % len(inner)]
        mid = ((a[0] + b[0]) / 2, y, (a[2] + b[2]) / 2)
        m.tri(a, b, nearest(outer, mid), nrm)


def hex36(r_corner, y, seg):
    """The hex's outline sampled at the same angles as a round ring (corners at 30 + 60k degrees, which
    the 10-degree steps hit), so the hex and a round edge are stitched without gaps."""
    r_flat = r_corner * math.cos(math.pi / 6)
    pts = []
    for k in range(seg):
        t = 2 * math.pi * k / seg
        off = ((t - math.pi / 6) % (math.pi / 3)) - math.pi / 6
        r = r_flat / math.cos(off)
        pts.append((r * math.cos(t), y, r * math.sin(t)))
    return pts


def build():
    m = Mesh()
    seg = 36
    hexa = math.pi / 6
    top = H_FLANGE + H_HEX
    r_top = R_HEX - CHAMFER * 1.4
    # The washer face: its underside on the wheel, its edge, a rounded top edge.
    f0 = ring(R_FLANGE, 0.0, seg)
    f1 = ring(R_FLANGE, H_FLANGE * 0.6, seg)
    f2 = ring(R_FLANGE - 0.0012, H_FLANGE, seg)
    flat(m, f0, None, 0.0, False)
    side(m, f0, f1)
    side(m, f1, f2)
    # The flange's top, from its edge in to the hex.
    side(m, f2, hex36(R_HEX, H_FLANGE, seg))
    # The hex's flats, a chamfer in at the top.
    h0 = ring(R_HEX, H_FLANGE, 6, hexa)
    h1 = ring(R_HEX, top - CHAMFER, 6, hexa)
    h2 = ring(r_top, top, 6, hexa)
    side(m, h0, h1)
    side(m, h1, h2)
    # A low dome from the hex's top up to the stud's end, and the stud's end itself.
    d0 = hex36(r_top, top, seg)
    d1 = ring(R_STUD + 0.003, top + H_DOME * 0.7, seg)
    s0 = ring(R_STUD, top + H_DOME * 0.7, seg)
    s1 = ring(R_STUD * 0.85, top + H_DOME, seg)
    side(m, d0, d1)
    side(m, d1, s0)
    side(m, s0, s1)
    flat(m, s1, None, top + H_DOME, True)
    return m


def write(m):
    pos = b"".join(struct.pack("<3f", *p) for p in m.p)
    nrm = b"".join(struct.pack("<3f", *n) for n in m.n)
    idx = b"".join(struct.pack("<I", i) for i in m.i)
    blob = pos + nrm + idx
    while len(blob) % 4:
        blob += b"\0"
    lo = [min(p[k] for p in m.p) for k in range(3)]
    hi = [max(p[k] for p in m.p) for k in range(3)]
    gltf = {
        "asset": {"version": "2.0", "generator": "Dead Iron UE make_wheel_nut.py"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"mesh": 0, "name": "wheel_nut"}],
        "materials": [{"name": "zinc_plated_steel", "pbrMetallicRoughness": {"baseColorFactor": [0.62, 0.62, 0.6, 1.0], "metallicFactor": 1.0, "roughnessFactor": 0.42}}],
        "meshes": [{"name": "wheel_nut", "primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1}, "indices": 2, "material": 0}]}],
        "buffers": [{"byteLength": len(blob)}],
        "bufferViews": [
            {"buffer": 0, "byteOffset": 0, "byteLength": len(pos), "target": 34962},
            {"buffer": 0, "byteOffset": len(pos), "byteLength": len(nrm), "target": 34962},
            {"buffer": 0, "byteOffset": len(pos) + len(nrm), "byteLength": len(idx), "target": 34963},
        ],
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": len(m.p), "type": "VEC3", "min": lo, "max": hi},
            {"bufferView": 1, "componentType": 5126, "count": len(m.n), "type": "VEC3"},
            {"bufferView": 2, "componentType": 5125, "count": len(m.i), "type": "SCALAR"},
        ],
    }
    js = json.dumps(gltf, separators=(",", ":")).encode()
    while len(js) % 4:
        js += b" "
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob)))
        f.write(struct.pack("<II", len(js), 0x4E4F534A) + js)
        f.write(struct.pack("<II", len(blob), 0x004E4942) + blob)
    return len(m.i) // 3, lo, hi


if __name__ == "__main__":
    tris, lo, hi = write(build())
    size = [round((hi[k] - lo[k]) * 1000, 1) for k in range(3)]
    print("wheel nut: %d triangles, %s mm, written to %s" % (tris, size, OUT))
