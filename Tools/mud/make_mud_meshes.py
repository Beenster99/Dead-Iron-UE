"""The flung mud's two meshes, as OBJ files in Data/Mud (Docs/Mud.md). Plain Python, no Blender:

    python3 Tools/mud/make_mud_meshes.py

  glob.obj   a lumpy glob of mud: an icosphere (80 triangles) pushed in and out by smooth noise, flattened
             a little (wet mud sags), 100 cm across: ADIFlungMud scales it to each glob's size in metres
  fleck.obj  a fleck of spray: an icosahedron (20 triangles), 100 cm across, drawn as a short streak

Both are written in Unreal's units (cm) and axes (z up); Tools/ue_build_mud.py imports them. The output
is the same every run (fixed noise), so the files only change when this script does.
"""

import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "..", "Data", "Mud")


def icosahedron():
    t = (1 + 5 ** 0.5) / 2
    v = [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t), (0, 1, -t),
         (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]
    f = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6),
         (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7),
         (9, 8, 1)]
    return [unit(p) for p in v], f


def unit(p):
    n = math.sqrt(sum(c * c for c in p))
    return tuple(c / n for c in p)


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


def lumps(p):
    """Smooth, fixed noise over the sphere: a few broad bulges and some smaller knobs."""
    x, y, z = p
    n = 0.0
    for (ax, ay, az, k, w) in ((0.3, 0.8, 0.5, 2.1, 0.16), (0.9, -0.2, 0.4, 3.3, 0.09), (-0.5, 0.4, 0.8, 5.2, 0.05),
                               (0.2, -0.9, -0.3, 7.7, 0.03)):
        n += w * math.sin(k * (x * ax + y * ay + z * az) + 1.7 * k)
    return 1.0 + n


def write(name, v, f, shape):
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, name)
    with open(path, "w", encoding="utf-8", newline="\n") as o:
        o.write("# %s: made by Tools/mud/make_mud_meshes.py (cm, z up)\n" % name)
        for p in v:
            q = shape(p)
            o.write("v %.4f %.4f %.4f\n" % q)
        for a, b, c in f:
            # (OBJ counts from 1; wound for Unreal's front faces)
            o.write("f %d %d %d\n" % (a + 1, c + 1, b + 1))
    print("wrote %s: %d vertices, %d triangles" % (os.path.relpath(path), len(v), len(f)))


def main():
    v, f = icosahedron()
    write("fleck.obj", v, f, lambda p: tuple(50.0 * c for c in p))
    gv, gf = subdivide(v, f)
    write("glob.obj", gv, gf, lambda p: (50.0 * p[0] * lumps(p), 50.0 * p[1] * lumps(p), 42.0 * p[2] * lumps(p)))


if __name__ == "__main__":
    main()
