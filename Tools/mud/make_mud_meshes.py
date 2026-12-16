"""The flung mud's meshes, as OBJ files in Data/Mud (Docs/Mud.md). Plain Python, no Blender:

    python3 Tools/mud/make_mud_meshes.py

  glob0.obj, glob1.obj, glob2.obj
             three wet globs of mud, each its own shape: an icosphere subdivided twice (320
             triangles) pushed in and out by smooth noise (a couple of broad bulges, smaller knobs), drawn out
             on one side (a torn tail) and sagged flat, about 100 cm across. Smooth vertex normals (from the shape itself), so a glob
             is round and glossy, never faceted. ADIFlungMud scales each to its glob's size in metres.
  fleck.obj  a droplet of spray: an icosphere subdivided once (80 triangles), smooth, 100 cm across,
             drawn as a short streak along its way

Written in Unreal's units (cm) and axes (z up), with normals ("vn") and a uv each ("vt"), so the import keeps them as they are;
Tools/ue_build_mud.py imports them. The same every run (fixed noise): the files only change with this script.
SimTest/Mud checks them (triangle counts, closed, smooth normals, the bulges' size).
"""

import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "..", "Data", "Mud")


def unit(p):
    n = math.sqrt(sum(c * c for c in p))
    return tuple(c / n for c in p)


def icosahedron():
    t = (1 + 5 ** 0.5) / 2
    v = [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t), (0, 1, -t),
         (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]
    f = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6),
         (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7),
         (9, 8, 1)]
    return [unit(p) for p in v], f


def subdivide(v, f):
    v = list(v)
    mid = {}

    def m(a, b):
        k = (min(a, b), max(a, b))
        if k not in mid:
            v.append(unit(tuple((v[a][i] + v[b][i]) / 2 for i in range(3))))
            mid[k] = len(v) - 1
        return mid[k]

    out = []
    for a, b, c in f:
        ab, bc, ca = m(a, b), m(b, c), m(c, a)
        out += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
    return v, out


def sphere(levels):
    v, f = icosahedron()
    for _ in range(levels):
        v, f = subdivide(v, f)
    return v, f


# Each glob's noise: (direction, frequency, weight) waves over the unit sphere. Broad ones make its bulges,
# fine ones its knobs; different directions and phases make each glob its own shape.
WAVES = [
    [((0.3, 0.8, 0.5), 2.1, 0.15), ((0.9, -0.2, 0.4), 3.3, 0.08), ((-0.5, 0.4, 0.8), 5.2, 0.045), ((0.2, -0.9, -0.3), 7.7, 0.025)],
    [((-0.7, 0.3, 0.6), 1.8, 0.17), ((0.1, 0.9, -0.4), 3.9, 0.07), ((0.8, 0.5, 0.2), 6.1, 0.04), ((-0.3, -0.6, 0.7), 8.9, 0.02)],
    [((0.5, -0.5, 0.7), 2.5, 0.13), ((-0.8, -0.1, -0.6), 2.9, 0.10), ((0.4, 0.7, -0.6), 5.7, 0.05), ((0.6, 0.2, 0.8), 9.3, 0.022)],
]


# Each glob's lobe: wet mud torn off a tread is drawn out on one side as it leaves (a tail, a smear), never a
# ball: the direction it is drawn out toward and how far.
LOBES = [((0.8, 0.5, 0.1), 0.38), ((-0.6, 0.7, -0.2), 0.32), ((0.2, -0.9, 0.3), 0.42)]


def lumpy(waves, phase, lobe=None):
    def r(p):
        n = 0.0
        for d, k, w in waves:
            n += 1.35 * w * math.sin(k * (p[0] * d[0] + p[1] * d[1] + p[2] * d[2]) + phase * k)
        if lobe:
            d, w = lobe
            dl = unit(d)
            n += w * max(0.0, p[0] * dl[0] + p[1] * dl[1] + p[2] * dl[2]) ** 3
        return 1.0 + n
    return r


def normals(v, f):
    """Smooth vertex normals: each vertex's faces' normals, weighted by their area, summed."""
    acc = [[0.0, 0.0, 0.0] for _ in v]
    for a, b, c in f:
        pa, pb, pc = v[a], v[b], v[c]
        e1 = [pb[i] - pa[i] for i in range(3)]
        e2 = [pc[i] - pa[i] for i in range(3)]
        n = (e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0])
        for i in (a, b, c):
            for k in range(3):
                acc[i][k] += n[k]
    return [unit(tuple(n)) for n in acc]


def write(name, v, f, note):
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, name)
    vn = normals(v, f)
    with open(path, "w", encoding="utf-8", newline="\n") as o:
        o.write("# %s: %s. Made by Tools/mud/make_mud_meshes.py (cm, z up)\n" % (name, note))
        for p in v:
            o.write("v %.4f %.4f %.4f\n" % p)
        for n in vn:
            o.write("vn %.5f %.5f %.5f\n" % n)
        # A uv for every vertex (its direction, flattened): the material doesn't use it, but Unreal's OBJ import
        # wants one (a face without vt trips an ensure in InterchangeOBJTranslator).
        for n in vn:
            o.write("vt %.5f %.5f\n" % (0.5 + 0.5 * n[0], 0.5 + 0.5 * n[1]))
        for a, b, c in f:
            # (OBJ counts from 1; the faces wind outward, counter-clockwise seen from outside)
            o.write("f %d/%d/%d %d/%d/%d %d/%d/%d\n" % (a + 1, a + 1, a + 1, b + 1, b + 1, b + 1, c + 1, c + 1, c + 1))
    print("wrote %s: %d vertices, %d triangles" % (os.path.relpath(path), len(v), len(f)))


def main():
    v, f = sphere(1)
    write("fleck.obj", [tuple(50.0 * c for c in p) for p in v], f, "a droplet of spray")
    v, f = sphere(2)
    for i, waves in enumerate(WAVES):
        r = lumpy(waves, 0.7 + 1.9 * i, LOBES[i])
        # 46 cm round, bulging by the noise and drawn out on one side, sagged flat (wet mud slumps and
        # spreads): 0.7 as tall as wide.
        pts = [(46.0 * p[0] * r(p), 46.0 * p[1] * r(p), 32.2 * p[2] * r(p)) for p in v]
        write("glob%d.obj" % i, pts, f, "a glob of wet mud, shape %d" % i)
    # The lumps that gather (Mud/DIMudClumps: packed in a tread, caked in an arch): squeezed and torn, not
    # rounded by flight. Ridged folds (|sin|) and fine knobs over the broad bulges, a flattened face where it sits.
    # (Si-Beast round 24: the flight globs read as smooth river stones stuck under her.)
    for i, waves in enumerate(WAVES):
        base = lumpy(waves, 2.3 + 1.3 * i)
        fine = [(unit(d), k * 2.2, w * 0.9) for d, k, w in waves]

        def r(p, base=base, fine=fine, i=i):
            n = base(p)
            for d, k, w in fine:
                n -= w * abs(math.sin(k * (p[0] * d[0] + p[1] * d[1] + p[2] * d[2]) + 0.9 * i))
            return n

        pts = []
        for p in v:
            q = (46.0 * p[0] * r(p), 46.0 * p[1] * r(p), 30.0 * p[2] * r(p))
            # (Its foot pressed flat on what it sits on.)
            pts.append((q[0], q[1], max(q[2], -12.0)))
        write("clump%d.obj" % i, pts, f, "a lump of packed mud, shape %d" % i)
    # The mud caked on her arches and flaps (Mud/DIMudClumps::DrawArches): flat pats of a layer, not lumps (the person,
    # 16 Dec 2026: "when they make impact with a surface they become a thick layer which grows in thickness the more mud
    # is thrown at it"; round 38's torn clumps read as stones stuck on the flap). 100 cm across, its foot flat at
    # z -50, its face slumped up to z +50 in the middle and thinning to a ragged, rolled edge, low swells over it, so
    # neighbouring pats run together into one coat.
    for i in range(3):
        rings, segs = 14, 64
        ph = 0.9 + 1.7 * i
        v, f = [(0.0, 0.0, -50.0 + 100.0 * (0.8 + 0.08 * math.sin(ph)))], []
        for a in range(rings):
            u = (a + 1) / rings
            for b in range(segs):
                t = 2.0 * math.pi * b / segs
                edge = 1.0 + 0.06 * math.sin(2.0 * t + ph) + 0.03 * math.sin(5.0 * t + 2.0 * ph) + 0.015 * math.sin(11.0 * t + ph)  # (round 39: deeper scallops read as flowers)
                rr = 50.0 * edge * u
                # (A crust: level across most of it, falling away only in its outer quarter, rough with crumbs.
                # Round 46's dome read as a row of bread rolls.)
                h = min(1.0, (1.0 - u) / 0.28) ** 0.6
                sw = 0.8 + 0.12 * math.sin(3.0 * t + 5.0 * u + ph) + 0.06 * math.sin(8.0 * t - 7.0 * u) + 0.10 * math.sin(17.0 * t + 23.0 * u + 2.0 * ph) * math.sin(11.0 * t - 19.0 * u)
                v.append((rr * math.cos(t), rr * math.sin(t), -50.0 + 100.0 * h * sw if a < rings - 1 else -50.0))
        for b in range(segs):
            b2 = (b + 1) % segs
            f.append((0, 1 + b, 1 + b2))
        for a in range(rings - 1):
            for b in range(segs):
                b2 = (b + 1) % segs
                i0, i1 = 1 + a * segs + b, 1 + a * segs + b2
                j0, j1 = i0 + segs, i1 + segs
                f.append((i0, j0, j1))
                f.append((i0, j1, i1))
        # (its foot: a flat fan under the rim, looking down)
        foot = len(v)
        v.append((0.0, 0.0, -50.0))
        rim = 1 + (rings - 1) * segs
        for b in range(segs):
            b2 = (b + 1) % segs
            f.append((foot, rim + b2, rim + b))
        write("pat%d.obj" % i, v, f, "a pat of mud caked on a face, shape %d" % i)
    # The mud packed round a tyre's tread (Mud/DIMudClumps::Tread): one smooth band, not lumps (the person, 16 Dec 2026:
    # "the tyre tread gaps would fill with mud not globs ... slowly filling with layers of mud to the point where the
    # tyre starts to resemble a slick tyre"). A hoop round the X axis, 100 cm across and 100 cm wide, its shoulders
    # rolled in and its face slumped in broad, low swells; open inside (hidden in the tyre). Drawn at the mud's level:
    # under the lugs' tops only the grooves show it, over them a slick of mud.
    # (Rough, crumbly field mud, not a smooth mousse: the person, 16 Dec 2026, "too smooth a surface ... less like
    # chocolate mousse", their picture a tractor tread packed with crumbly mud. Crumbs and clods over the swells.)
    round_n, across_n = 320, 30

    def hash3(i, j, k):
        return (math.sin(i * 127.1 + j * 311.7 + k * 74.7) * 43758.5453) % 1.0

    def vnoise(x, y, z):
        i, j, k = math.floor(x), math.floor(y), math.floor(z)
        fx, fy, fz = x - i, y - j, z - k
        fx, fy, fz = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy), fz * fz * (3 - 2 * fz)
        def l(a, b, t):
            return a + (b - a) * t
        return l(l(l(hash3(i, j, k), hash3(i + 1, j, k), fx), l(hash3(i, j + 1, k), hash3(i + 1, j + 1, k), fx), fy),
                 l(l(hash3(i, j, k + 1), hash3(i + 1, j, k + 1), fx), l(hash3(i, j + 1, k + 1), hash3(i + 1, j + 1, k + 1), fx), fy), fz)

    v, f = [], []
    for a in range(round_n):
        t = 2.0 * math.pi * a / round_n
        for b in range(across_n + 1):
            x = -50.0 + 100.0 * b / across_n
            swell = 0.010 * math.sin(3.0 * t + 0.04 * x) + 0.006 * math.sin(7.0 * t - 0.09 * x + 1.3) + 0.004 * math.sin(13.0 * t + 0.2 * x + 0.4)
            p = (x, 50.0 * math.sin(t), 50.0 * math.cos(t))
            # (clods 6-10 cm, crumbs 2-3 cm, in the hoop's own cm: about two thirds of that on a tyre)
            rough = 0.9 * (vnoise(p[0] * 0.12, p[1] * 0.12, p[2] * 0.12) - 0.5) + 0.45 * (vnoise(p[0] * 0.4 + 7, p[1] * 0.4, p[2] * 0.4) - 0.5) + 0.25 * (vnoise(p[0] * 1.1, p[1] * 1.1 + 3, p[2] * 1.1) - 0.5)
            r = 50.0 * (1.0 + swell) + 1.1 * rough - 0.11 * max(0.0, abs(x) - 40.0) ** 2
            v.append((x, r * math.sin(t), r * math.cos(t)))
    for a in range(round_n):
        a2 = (a + 1) % round_n
        for b in range(across_n):
            i0, i1 = a * (across_n + 1) + b, a2 * (across_n + 1) + b
            # (outward: round from +Z toward +Y, across toward +X)
            f.append((i0, i0 + 1, i1))
            f.append((i0 + 1, i1 + 1, i1))
    write("band.obj", v, f, "the mud packed round a tyre's tread")
    old = os.path.join(OUT, "glob.obj")
    if os.path.exists(old):
        os.remove(old)


if __name__ == "__main__":
    main()
