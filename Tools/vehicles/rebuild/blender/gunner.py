"""Morvern Gunner GS exterior. Build with Blender 5.2, see Docs/MorvernGunner.md.
All design points use the game's glTF frame in metres. Each mesh stays on its catalogue pivot.
The GS tilt uses the existing hoops part and preserves leftOff and the load rules.
"""

import shutil
import sys
from itertools import pairwise
from math import cos, exp, pi, sin
from pathlib import Path

import bpy
import bmesh
from mathutils import Vector as V

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent))
import finish_vehicle as finish  # noqa: E402
import gunner_body as base  # noqa: E402
from gunner_body import SCREEN_RAKE as ANGLE, screen_z as plane  # noqa: E402
import kit_vehicle as kv  # noqa: E402
import kit_running as kr  # noqa: E402

T = base.T
# Only the five composite parts read donor meshes. Their unmodified inputs are build
# inputs under source/parts, alongside the original engine in source/.
dirv = Path(T.out)
T.old_dir = str(dirv / "source")
Y = (0, 1, 0)
Z = (0, 0, 1)
X = (1, 0, 0)
green = "paint"
dark = "paint_frame"
black = "black_metal"
silver = "raw_steel"
rub = "rubber"
cloth = "canvas"
allparts = {}


def rod(p, a, b, r, tag, n=12):
    a, b = V(a), V(b)
    p.cyl((a + b) * 0.5, b - a, r, (b - a).length, tag, n=n, bevel=min(0.0006, r * 0.12))


def ring(p, o, n, ri, ro, d, t, N=32):
    p.sweep_ring(o, n, [(ri, -d / 2), (ro, -d / 2), (ro, d / 2), (ri, d / 2)], t, n=N)


def bevelrect(x, y, w, h, c):
    return [
        (x + a, y + b)
        for a, b in [
            (-w + c, -h),
            (w - c, -h),
            (w, -h + c),
            (w, h - c),
            (w - c, h),
            (-w + c, h),
            (-w, h - c),
            (-w, -h + c),
        ]
    ]


def plaque(p, x, y, z, word, h, tag="label_white", back=False):
    # Cast stroke lettering with no font dependency.
    glyph = {
        "M": "0600336066",
        "O": "10150656656010",
        "R": "06005061635203 3366",
        "V": "003660",
        "E": "60000666 0353",
        "N": "06006660",
        "G": "60100666536333",
        "U": "000516566560",
        "3": "005061523354655606",
        "S": "6010010253645606",
        "1": "203036 1656",
        "0": "100105165665615010",
        "T": "0060 3036",
        "2": "0010506162530666",
        "7": "006026",
        "4": "5056 400464",
        "8": "100102135362615010 1304151656656453",
        " ": "",
        "-": "1353",
    }
    for i, c in enumerate(word):
        for path in glyph[c].split():

            def pos(j, path=path, i=i):
                u, v = map(int, path[j : j + 2])
                return (
                    x + (-1 if back else 1) * (i * 9 + u - 3 - (len(word) - 1) * 4.5) * h / 6,
                    y + (3 - v) * h / 6,
                    z,
                )

            for j in range(0, len(path) - 2, 2):
                a, b = V(pos(j)), V(pos(j + 2))
                d = (b - a).normalized() * 0.00065
                p.beam(a - d, b + d, h * 0.144, 0.0024, tag, up=Z, bevel=0)


def put(p):
    allparts[p.id] = p.build()


def overlay(p, fn=None):
    ob = T.import_old(p.id)
    # The donor has already been unwrapped for wear. Rebuild its UV sets once at export.
    for uv in list(ob.data.uv_layers):
        ob.data.uv_layers.remove(uv)
    while len(ob.data.color_attributes):
        ob.data.color_attributes.remove(ob.data.color_attributes[0])
    if fn:
        fn(ob)
    ob.location = kv.kit.D(*T.pivot(p.id))
    allparts[p.id] = kv.join([p.build(), ob])


def nose():
    p = base.build_scuttle()[0]
    for sign in (-1, 1):
        x = sign * 0.626
        # Black corner lamp wells. Square opening stays clear of the original removable lamp.
        for xa, xb, ya, yb in [
            (0.391, 0.92, 0.81, 0.915),
            (0.391, 0.495, 0.915, 1.175),
            (0.757, 0.92, 0.915, 1.175),
            (0.391, 0.92, 1.175, 1.201),
        ]:
            p.box((sign * xa, ya, 1.803), (sign * xb, yb, 1.809), dark, 0.0012)
        for dx in (-0.158, 0.158):
            for yy in (0.896, 1.189):
                p.bolt((x + dx, yy, 1.809), Z, silver, s=0.011, h=0.004, stud=0)
        # The front is kicked back between the tool shelf and the screen.
        p.prism(
            [(1.803, 1.20), (1.847, 1.20), (1.847, 1.423), (1.809, 1.549), (1.803, 1.549)],
            "x",
            sign * 0.39,
            sign * 0.92,
            green,
            0.002,
        )
        p.box((sign * 0.391, 1.202, 1.846), (sign * 0.913, 1.215, 1.852), green, 0.001)
        p.rivets((sign * 0.904, 1.224, 1.847), (sign * 0.904, 1.41, 1.847), 0.06, Z, silver, r=0.0035)
        # Separate fluted amber and clear sidelight pods on a rubber pad.
        mx = sign * 0.727
        for j, tag in enumerate(("lamp_lens", "lamp_amber")):
            y = 1.344 + j * 0.102
            foot = 1.847 - j * 0.009
            p.cyl((mx, y, foot - 0.019), Z, 0.047, 0.026, rub, 32, centred=False)
            ring(p, (mx, y, foot + 0.008), Z, 0.034, 0.043, 0.009, "chrome")
            p.cyl((mx, y, foot + 0.004), Z, 0.035, 0.027, tag, 32, 0.003, 0.030, False)
            p.cyl((mx, y, foot + 0.030), Z, 0.030, 0.007, tag, 32, 0.002, 0.021, False)
            for k in range(12):
                t = k * pi / 6
                rod(
                    p,
                    (mx + 0.0345 * cos(t), y + 0.0345 * sin(t), foot + 0.010),
                    (mx + 0.029 * cos(t), y + 0.029 * sin(t), foot + 0.031),
                    0.00145,
                    tag,
                    6,
                )
        for y in (1.28, 1.391):
            p.bolt((sign * 0.42, y, 1.847), Z, dark, 0.014, 0.005, stud=0)
        x = sign * 0.442
        p.box((x - 0.022, 1.376, 1.846), (x + 0.022, 1.431, 1.855), dark, 0.001)
        rod(p, (x - 0.028, 1.42, 1.86), (x + 0.028, 1.42, 1.86), 0.008, silver)
        p.box((x - 0.011, 1.39, 1.855), (x + 0.011, 1.454, 1.867), silver, 0.002)
    # Bridge classification disc and Gunner designation.
    p.cyl((-0.548, 1.317, 1.851), Z, 0.105, 0.008, dark, 48)
    p.cyl((-0.548, 1.317, 1.856), Z, 0.098, 0.004, "paint_yellow", 48)
    plaque(p, -0.548, 1.317, 1.859, "3", 0.098, black)
    p.prism(bevelrect(0.636, 1.262, 0.215, 0.046, 0.007), "z", 1.849, 1.858, "label_white", 0.001)
    p.box((0.424, 1.219, 1.858), (0.848, 1.305, 1.860), black, 0)
    plaque(p, 0.626, 1.262, 1.861, "GUNNER", 0.044)
    for x in (0.435, 0.836):
        p.rivet((x, 1.262, 1.86), Z, "chrome")
    # Shovel retained by two over-centre clips, with socket, wood D grip and dished steel blade.
    p.prism(
        [(1.802, 1.413), (1.849, 1.413), (1.849, 1.425), (1.81, 1.547), (1.802, 1.547)], "x", -0.39, 0.39, green, 0.002
    )
    y, z = 1.493, 1.862
    rod(p, (-0.48, y, z), (0.286, y, z), 0.018, "wood", 20)
    for x in (-0.318, 0.198):
        p.box((x - 0.024, y - 0.047, 1.821), (x + 0.024, y + 0.034, z - 0.015), dark, 0.0018)
        ring(p, (x, y, z), X, 0.017, 0.023, 0.035, black)
        p.box((x - 0.013, y - 0.03, z + 0.012), (x + 0.013, y + 0.015, z + 0.025), silver, 0.002)
        p.bolt((x, y - 0.017, z + 0.025), Z, black, 0.009, 0.004, stud=0)
    for s in (-1, 1):
        rod(p, (-0.449, y + s * 0.009, z), (-0.556, y + s * 0.061, z), 0.009, dark)
    rod(p, (-0.556, y - 0.066, z), (-0.556, y + 0.066, z), 0.015, "wood")
    rod(p, (0.226, y, z), (0.367, y, z), 0.021, dark)
    for s in (-1, 1):
        kv.slab(
            p,
            [(0.33, y, z), (0.604, y, z), (0.57, y + s * 0.077, z + 0.025), (0.343, y + s * 0.075, z + 0.025)],
            Z,
            0.005,
            dark,
            0.001,
        )
    rod(p, (0.334, y, z), (0.514, y, z + 0.005), 0.009, silver)
    put(p)
    p = T.part("grille")
    p.box((-0.378, 0.914, 1.777), (0.378, 1.414, 1.781), black, 0.001)
    p.box((-0.374, 1.177, 1.804), (0.374, 1.415, 1.81), black, 0.001)
    # Two levels of mesh: fine radiator fins and a heavier welded stone guard.
    for i in range(-31, 32):
        x = i * 0.0115
        p.box((x - 0.002, 0.917, 1.81), (x + 0.002, 1.401, 1.816), black, 0)
    for x in (-0.378, 0.378):
        p.box((x - 0.012, 0.626, 1.782), (x + 0.012, 1.426, 1.85), green, 0.002)
        p.box((x - 0.007, 0.645, 1.85), (x + 0.007, 1.418, 1.856), silver, 0.001)
    for y in (0.917, 1.417):
        p.box((-0.39, y - 0.011, 1.807), (0.39, y + 0.011, 1.851), green, 0.002)
        p.box((-0.38, y - 0.006, 1.851), (0.38, y + 0.006, 1.856), silver, 0.0015)
    p.mesh_grid(-0.375, 0.375, 0.924, 1.416, 1.847, 0.033, 0.0045, silver, 0.004)
    for b in T.bolts("grille"):
        p.box((b.x - 0.014, b.y - 0.017, b.z), (b.x + 0.014, b.y + 0.017, 1.849), green, 0.001)
        p.bolt((b.x, b.y, 1.85), Z, green, 0.019, 0.007, stud=0)
    p.prism(bevelrect(0, 1.297, 0.156, 0.044, 0.022), "z", 1.848, 1.863, "chrome", 0.001)
    p.prism(bevelrect(0, 1.297, 0.151, 0.039, 0.020), "z", 1.863, 1.866, black, 0.001)
    plaque(p, 0, 1.297, 1.867, "MORVERN", 0.026)
    put(p)
    p = base.build_bumper()[0]
    for pc in p.pieces:
        pc.tag = black
    for b in T.bolts("bumper"):
        p.bolt((b.x, b.y, 1.999), Z, silver, 0.023, 0.007, stud=0.004)
    for x in (-0.805, 0.805):
        p.box((x - 0.043, 0.604, 1.994), (x + 0.043, 0.757, 2.002), black, 0.003)
        for y in (0.628, 0.739):
            p.bolt((x, y, 2.002), Z, silver, 0.019, 0.006, stud=0.004)
    for s in (-1, 1):
        p.box((s * 0.74, 0.778, 1.884), (s * 0.82, 0.81, 1.943), green, 0.003)
    rod(p, (-0.082, 0.685, 2.039), (0.082, 0.685, 2.039), 0.016, silver)
    ring(p, (0, 0.635, 2.04), X, 0.041, 0.056, 0.031, "knob_red")
    p.cyl((0.081, 0.685, 2.039), X, 0.021, 0.019, "knob_red", 8)
    put(p)


def cab():
    # Narrower roof lip and no unsupported projection over the canted screen.
    p = base.build_roof()[0]
    for pc in p.pieces:
        for v in pc.bm.verts:
            if v.co.z > 1.62:
                v.co.z = 1.62 + (v.co.z - 1.62) * 0.43
    for s in (-1, 1):
        p.box((s * 0.914, 2.13, 0.239), (s * 0.921, 2.162, 1.68), cloth, 0.002)
        for z in (0.28, 0.49, 0.84, 1.24, 1.59):
            p.box((s * 0.917, 2.115, z - 0.016), (s * 0.925, 2.153, z + 0.016), cloth, 0.001)
            p.rivet((s * 0.925, 2.129, z), (s, 0, 0), dark, 0.006)
    put(p)
    p = base.build_screen_frame()[0]
    for s in (-1, 1):
        # Overhanging ears carry the original top-rail bolt heads.
        x = s * 0.8688
        p.box((x - 0.016, 2.081, 1.643), (x + 0.016, 2.12, 1.697), green, 0.002)
        p.bolt((x, 2.106, 1.697), Z, green, 0.012, 0.005, stud=0)
        base.slope_box(p, *sorted((s * 0.018, s * 0.024)), 1.64, 2.09, 0.029, 0.034, rub)
        for yy in (1.689, 2.036):
            p.bolt((s * 0.034, yy, plane(yy) + 0.030), (0, sin(ANGLE), cos(ANGLE)), green, 0.012, 0.004, stud=0)
    put(p)
    for side, s in [("L", 1), ("R", -1)]:
        p = T.part("screen" + side)
        base.slope_box(p, *sorted([s * 0.048, s * 0.87]), 1.6363, 2.0926, -0.004, 0, "glass", 0.0004)
        put(p)
        p = T.part("wiper" + side)
        pivot = V(T.pivot(p.id))
        n = V((0, sin(ANGLE), cos(ANGLE)))
        park = V((s * cos(0.224), sin(0.224) * cos(ANGLE), -sin(0.224) * sin(ANGLE)))
        up = V((0, cos(ANGLE), -sin(ANGLE)))

        def blade(r, d=0, pivot=pivot, park=park, n=n):
            pt = pivot + r * park
            return pt + n * ((plane(pt.y) - pt.z) * cos(ANGLE) + d)

        rod(p, pivot - 0.011 * n, pivot + 0.025 * n, 0.017, dark, 20)
        p.bolt(pivot + 0.024 * n, n, black, 0.014, 0.005, stud=0)
        p.beam(pivot + 0.019 * n, blade(0.38, 0.024), 0.014, 0.008, black, up=n)
        p.beam(blade(0.177, 0.004), blade(0.587, 0.004), 0.008, 0.008, black, up=n, bevel=0.0006)
        p.beam(blade(0.176, 0.010), blade(0.588, 0.010), 0.011, 0.005, dark, up=n, bevel=0.0006)
        for a in (0.208, 0.551):
            p.beam(blade(a, 0.011), blade(0.38, 0.024), 0.009, 0.005, black, up=n, bevel=0.0006)
        rod(p, blade(0.38, 0.024) - 0.013 * up, blade(0.38, 0.024) + 0.013 * up, 0.008, dark)
        put(p)
        p = T.part("cabSide" + side)
        base.build_cab_side(p, s)
        # Taper the forward grab rail as the A post leans back.
        for pc in p.pieces:
            for v in pc.bm.verts:
                _, y, z = v.co
                if z > 1.635 and y > 1.57:
                    v.co.z -= max(0, (y - 1.57) / 0.53) * min(1, (z - 1.635) / 0.06) * 0.047
        for y in (1.0697, 1.3664):
            p.prism(
                [(1.617, y - 0.03), (1.74, y - 0.016), (1.74, y + 0.016), (1.617, y + 0.03)],
                "x",
                s * 0.919,
                s * 0.931,
                green,
                0.002,
            )
            for z in (1.64, 1.708):
                p.bolt((s * 0.931, y, z), (s, 0, 0), dark, 0.014, 0.006, stud=0)
        put(p)
        p = T.part("door" + side)
        base.build_door(p, s)
        # A pressed diagonal return around the arch in the door skin.
        p.prism(
            [
                (0.423, 1.002),
                (0.423, 1.108),
                (0.922, 1.108),
                (1.064, 1.003),
                (1.032, 1.003),
                (0.91, 1.086),
                (0.442, 1.086),
                (0.442, 1.002),
            ],
            "x",
            s * 0.913,
            s * 0.920,
            green,
            0.0015,
        )
        p.box((s * 0.913, 1.514, 0.406), (s * 0.921, 1.527, 1.605), green, 0.001)
        p.rivets((s * 0.914, 1.021, 0.457), (s * 0.914, 1.021, 0.913), 0.095, (s, 0, 0), green, 0.004)
        p.rivets((s * 0.914, 1.492, 0.46), (s * 0.914, 1.492, 1.497), 0.12, (s, 0, 0), green, 0.0038)
        for y in (1.0697, 1.3664):
            p.prism(
                [
                    (1.423, y - 0.009),
                    (1.454, y - 0.022),
                    (1.588, y - 0.032),
                    (1.588, y + 0.032),
                    (1.454, y + 0.022),
                    (1.423, y + 0.009),
                ],
                "x",
                s * 0.913,
                s * 0.919,
                silver,
                0.002,
            )
            for z in (1.525, 1.56):
                p.bolt((s * 0.919, y, z), (s, 0, 0), silver, 0.013, 0.005, stud=0)
            rod(p, (s * 0.926, y - 0.038, 1.603), (s * 0.926, y + 0.038, 1.603), 0.010, green)
        p.prism(bevelrect(0.525, 1.403, 0.094, 0.057, 0.015), "x", s * 0.913, s * 0.916, dark, 0.001)
        p.box((s * 0.916, 1.357, 0.452), (s * 0.92, 1.386, 0.59), black, 0.001)
        p.box((s * 0.911, 1.766, 0.986), (s * 0.922, 1.854, 1.005), rub, 0.002)
        p.box((s * 0.898, 1.772, 0.988), (s * 0.917, 1.847, 1.003), black, 0.001)
        put(p)
        p = T.part("wing" + side)
        base.build_wing(p, s)
        prof = [(0.802, 0.71), (0.916, 0.71), (1.054, 0.89), (1.506, 0.89), (1.644, 0.71), (1.785, 0.71)]
        for (z, y), (zz, yy) in pairwise(prof):
            p.beam((s * 0.924, y, z), (s * 0.924, yy, zz), 0.022, 0.012, green, up=X, bevel=0.002)
        p.prism(
            [(0.28, 0.94), (0.28, 0.88), (0.458, 0.697), (0.805, 0.697), (0.805, 0.947)],
            "x",
            s * 0.88,
            s * 0.918,
            green,
            0.002,
        )
        p.rivets((s * 0.918, 0.735, 0.489), (s * 0.918, 0.735, 0.777), 0.088, (s, 0, 0), green)
        p.box((s * 0.616, 0.379, 0.750), (s * 0.91, 0.891, 0.763), rub, 0.003)
        p.box((s * 0.613, 0.706, 0.76), (s * 0.911, 0.74, 0.777), dark, 0.001)
        for x in (0.64, 0.77, 0.884):
            p.bolt((s * x, 0.726, 0.777), Z, "chrome", 0.014, 0.004, stud=0)
        put(p)


def bed():
    for side, s in [("L", 1), ("R", -1)]:
        p = T.part("bedSide" + side)
        # Vertical hat sections with a dropped forward extension. All travel with the side.
        p.box((s * 0.859, 1.379, -2.269), (s * 0.885, 1.526, 0.17), green, 0.002)
        p.box((s * 0.855, 1.516, -2.282), (s * 0.903, 1.544, 0.182), green, 0.002)
        for z in (-2.246, -1.922, -1.581, -1.242, -0.908, -0.572, -0.237, 0.128):
            p.prism(
                [(0.884 * s, z - 0.032), (0.907 * s, z - 0.018), (0.907 * s, z + 0.018), (0.884 * s, z + 0.032)],
                "y",
                1.139,
                1.52,
                green,
                0.0012,
            )
            for y in (1.194, 1.484):
                p.rivet((s * 0.907, y, z), (s, 0, 0), green, 0.005)
        p.box((s * 0.886, 0.815, -0.686), (s * 0.9, 1.137, 0.15), green, 0.002)
        for z in (0.126, -0.245, -0.647):
            p.box((s * 0.90, 0.833, z - 0.022), (s * 0.912, 1.128, z + 0.022), green, 0.002)
        for a, b, c, d in [
            (-2.282, 0.166, 1.118, 1.157),
            (-0.678, 0.156, 0.808, 0.84),
            (-0.68, -0.641, 0.838, 1.12),
            (0.115, 0.154, 0.835, 1.51),
            (-2.273, -2.234, 1.138, 1.514),
        ]:
            p.box((s * 0.905, c, a), (s * 0.925, d, b), silver, 0.002)
        for z in (-2.24, -1.92, -1.57, -1.04, -0.66, -0.23, 0.138):
            p.bolt((s * 0.925, 1.139, z), (s, 0, 0), silver, 0.014, 0.005, stud=0)
        for z in (-2.134, -1.357, -0.527, 0.016):
            p.box((s * 0.889, 1.088, z - 0.047), (s * 0.928, 1.134, z + 0.047), green, 0.002)
            rod(p, (s * 0.931, 1.105, z - 0.068), (s * 0.931, 1.105, z + 0.068), 0.011, silver)
        overlay(p)
    p = T.part("tailgate")
    p.box((-0.207, 1.158, -2.319), (0.207, 1.287, -2.282), black, 0.003)
    plaque(p, 0, 1.224, -2.320, "MORVERN", 0.032, back=True)
    for x in (-0.191, 0.191):
        for y in (1.172, 1.274):
            p.bolt((x, y, -2.319), (0, 0, -1), silver, 0.011, 0.004, stud=0)
    for s in (-1, 1):
        for x in (0.26, 0.59, 0.784):
            p.box((s * (x - 0.019), 1.144, -2.296), (s * (x + 0.019), 1.377, -2.276), green, 0.002)
        p.box((s * 0.728, 1.229, -2.316), (s * 0.832, 1.329, -2.27), dark, 0.002)
        rod(p, (s * 0.776, 1.293, -2.316), (s * 0.776, 1.293, -2.349), 0.014, silver)
        ring(p, (s * 0.777, 1.259, -2.345), Z, 0.026, 0.033, 0.012, silver, 20)
    overlay(p)


def tilt():
    p = T.part("hoops")
    front, back = 0.175, -2.275
    span = front - back
    bows = [front - i * span / 3 for i in range(4)]
    for z in bows:
        # Box-section goalposts with flat, horizontal headers, square joints and gussets.
        for s in (-1, 1):
            p.box((s * 0.863, 1.30, z - 0.016), (s * 0.897, 2.166, z + 0.016), green, 0.002)
            p.box((s * 0.857, 1.34, z - 0.025), (s * 0.906, 1.565, z + 0.025), green, 0.002)
            p.prism(
                [(s * 0.861, 2.035), (s * 0.861, 2.154), (s * 0.739, 2.154)], "z", z - 0.003, z + 0.003, green, 0.001
            )
            for y in (1.406, 1.511):
                p.bolt((s * 0.906, y, z), (s, 0, 0), silver, 0.016, 0.006, stud=0)
        p.box((-0.897, 2.146, z - 0.018), (0.897, 2.181, z + 0.018), green, 0.002)
    for x in (-0.87, 0, 0.87):
        p.box((x - 0.015, 2.119, back), (x + 0.015, 2.147, front), green, 0.001)

    def steps(a, b, n):
        return [a + (b - a) * i / n for i in range(n + 1)]

    def spanpoints(a, b, div, extra=()):
        return sorted({round(u, 6) for u in steps(a, b, div) + list(extra)})

    def sheet(fn, us, vs, normal, tag=cloth, cut=None):
        # Two skins and a continuous turned hem, including the window openings.
        bm = bmesh.new()
        offset = V(normal) * (0.001 if tag == "glass" else 0.0023)
        vv = [[[bm.verts.new(V(fn(u, v)) - k * offset) for v in vs] for u in us] for k in (0, 1)]
        edges = {}
        for i in range(len(us) - 1):
            for j in range(len(vs) - 1):
                if cut and cut[0] <= us[i] and us[i + 1] <= cut[1] and cut[2] <= vs[j] and vs[j + 1] <= cut[3]:
                    continue
                ids = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
                for layer in vv:
                    bm.faces.new([layer[r][c] for r, c in ids])
                for a, b in zip(ids, ids[1:] + ids[:1]):
                    if (b, a) in edges:
                        del edges[b, a]
                    else:
                        edges[a, b] = 1
        for (i, j), (r, c) in edges:
            bm.faces.new([vv[0][i][j], vv[1][i][j], vv[1][r][c], vv[0][r][c]])
        bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        p._add(bm, tag, 0)

    def cord(fn, a, b, r, t=cloth, div=16):
        pts = [fn(a[0] + u * (b[0] - a[0]), a[1] + u * (b[1] - a[1])) for u in steps(0, 1, div)]
        # One continuous piping mesh per seam. Transport its section along the hem.
        bm = bmesh.new()
        axis = V(pts[-1]) - V(pts[0])
        u = axis.orthogonal().normalized()
        prev = None
        for i, pnt in enumerate(pts):
            tangent = (V(pts[min(div, i + 1)]) - V(pts[max(0, i - 1)])).normalized()
            v = tangent.cross(u).normalized()
            u = v.cross(tangent).normalized()
            row = [bm.verts.new(V(pnt) + r * (u * cos(j * pi / 3) + v * sin(j * pi / 3))) for j in range(6)]
            if prev:
                for j in range(6):
                    bm.faces.new((prev[j - 1], prev[j], row[j], row[j - 1]))
            else:
                bm.faces.new(row)
            prev = row
        bm.faces.new(row)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        p._add(bm, t, 0)

    def sag(z):
        return sin(3 * pi * (z - front) / span) ** 2

    def top(x, z):
        return (x, 2.19 - 0.025 * sag(z) + 0.0025 * sin(29 * x + 3 * z) * sag(z) + 0.004 * cos(3 * x), z)

    sheet(top, steps(-0.927, 0.927, 40), steps(-2.314, 0.218, 72), Y)
    for z in bows:
        cord(top, (-0.923, z), (0.923, z), 0.0055)

    def curtain(fn, normal, a, b, h, window, div):
        left, right, lo, hi = window
        us = spanpoints(a, b, div, [left, right])
        vs = spanpoints(h, 2.16, 32, [lo, hi])
        sheet(fn, us, vs, normal, cut=window)
        sheet(fn, [x for x in us if left <= x <= right], [y for y in vs if lo <= y <= hi], normal, "glass")
        corners = [(left, lo), (right, lo), (right, hi), (left, hi)]
        for aa, bb in zip(corners, corners[1:] + corners[:1]):
            cord(fn, aa, bb, 0.008, div=18)
        for u in (a + 0.018, b - 0.018):
            cord(fn, (u, h), (u, 2.16), 0.005, div=24)
        for y in (h + 0.013, h + 0.045, 2.113):
            cord(fn, (a, y), (b, y), 0.004, div=div)

    for s in (-1, 1):

        def side(z, y, s=s):
            u = (z - back) / span
            v = (y - 1.424) / 0.736
            ripples = sin(32 * z + 4 * y) + 0.56 * sin(54 * z - 10 * y) + 0.38 * sin(97 * z + 17 * y)
            f = 0.009 * sin(v * pi) * ripples + 0.008 * sin(55 * y + z * 6) * exp(-6 * v)
            for i in range(8):
                t = z - (-2.218 + i * 0.335)
                f += 0.015 * exp(-6 * v) * cos(44 * t) * sin(11 * v + abs(t) * 39)
            return (
                s * (0.929 + 0.006 * sag(z) + f * 0.82),
                y - 0.019 * sag(z) * v + 0.009 * cos(14 * pi * u) * (1 - v),
                z,
            )

        curtain(side, (s, 0, 0), -2.308, 0.207, 1.424, (-0.47, -0.129, 1.677, 2.031), 96)

        # Wide double-folded roof valance tucked over the side.
        def val(z, y, s=s):
            return (s * (0.944 + 0.004 * sin(z * 28 + y * 7)), y - 0.024 * sag(z) + 0.003 * sin(z * 16), z)

        sheet(val, steps(-2.312, 0.211, 84), [2.101, 2.134, 2.165, 2.186], (s, 0, 0))
        cord(val, (-2.312, 2.109), (0.211, 2.109), 0.005, div=72)
        for z in bows:
            p.box((s * 0.889, 2.137, z - 0.014), (s * 0.945, 2.179, z + 0.014), cloth, 0.002)
            p.rivet((s * 0.94, 2.147, z), (s, 0, 0), silver, 0.0055)
        for i in range(8):
            z = -2.217 + 0.335 * i
            x, y, _ = side(z, 1.457)
            ring(p, (x, y, z), (s, 0, 0), 0.007, 0.013, 0.01, "brass", 14)
            p.cyl((s * 0.913, 1.338, z), (s, 0, 0), 0.013, 0.06, black, 12)
            p.cyl((s * 0.94, 1.338, z), (s, 0, 0), 0.018, 0.008, silver, 16)
            # Two legs of cord round each mushroom stud.
            for d in (-1, 1):
                rod(p, (x, y, z), (s * 0.937, 1.338, z + 0.012 * d), 0.0046, cloth, 8)

    def rear(x, y):
        v = (y - 1.32) / 0.84
        return (
            x,
            y + 0.013 * sin(13 * x) * (1 - v),
            -2.312 - 0.012 * sin(23 * x + 3 * y) - 0.005 * sin(53 * x - 5 * y) - 0.006 * cos(35 * y + 6 * x),
        )

    curtain(rear, (0, 0, -1), -0.922, 0.922, 1.32, (-0.486, 0.486, 1.628, 1.971), 72)
    sheet(
        lambda x, y: (x, y, -2.334 + 0.006 * cos(7 * x)),
        steps(-0.925, 0.925, 40),
        [2.094, 2.133, 2.176, 2.19],
        (0, 0, -1),
    )
    rod(p, (-0.917, 2.19, -2.312), (0.917, 2.19, -2.312), 0.024, cloth, 12)
    for x in (-0.84, -0.525, -0.19, 0.19, 0.525, 0.84):
        a = V(rear(x, 1.351))
        ring(p, a, Z, 0.007, 0.013, 0.011, "brass", 16)
        for d in (-1, 1):
            rod(p, a, (x + d * 0.027, 1.283, -2.342), 0.004, cloth, 8)
        rod(p, (x - 0.027, 1.283, -2.342), (x + 0.027, 1.283, -2.342), 0.004, cloth, 8)
    for s in (-1, 1):
        for z in (-2.309, 0.209):
            p.box((s * 0.89, 1.444, z - 0.022), (s * 0.945, 2.176, z + 0.022), cloth, 0.006)
            rod(p, (s * 0.946, 1.45, z), (s * 0.946, 2.164, z), 0.004, cloth)
    # Front wall with a clear sightline through the cab back.
    curtain(lambda x, y: (x, y, 0.213 + 0.004 * cos(29 * x)), Z, -0.919, 0.919, 1.49, (-0.502, 0.502, 1.626, 2.015), 42)
    rod(p, (-0.918, 2.18, 0.21), (0.918, 2.18, 0.21), 0.024, cloth, 14)
    put(p)


def chassis():
    p = T.part("fixed")

    def clear(ob):
        # Donor silencer is spread across the driver's door. Compress its jacket around
        # the riser at the A post. Keep the pipe exit and cap at the game's smoke point.
        for v in ob.data.vertices:
            x, z, y = v.co.x, -v.co.y, v.co.z
            if x < -0.834 and 0.96 < z < 1.84 and 0.88 < y < 1.663:
                t = max(0, min(1, (-x - 0.834) / 0.072))
                if y < 0.99:
                    t *= max(0, (y - 0.88) / 0.11)
                v.co.y -= t * (1.84 - z) * 0.816

    for s in (-1, 1):
        # Gusseted steps, supporting the donor treads from the sill.
        for z in (0.196, 0.59):
            p.box((s * 0.865, 0.532, z - 0.021), (s * 0.887, 0.981, z + 0.021), dark, 0.003)
            p.beam((s * 0.878, 0.806, z), (s * 1.058, 0.536, z), 0.029, 0.026, dark, up=Z)
            p.box((s * 0.868, 0.516, z - 0.019), (s * 1.071, 0.546, z + 0.019), dark, 0.002)
            p.bolt((s * 0.887, 0.682, z), (s, 0, 0), silver, 0.017, 0.007, stud=0)
        p.box((s * 0.984, 0.476, 0.258), (s * 1.007, 0.532, 0.532), dark, 0.002)
        for i in range(9):
            z = 0.285 + i * 0.028
            p.box((s * 0.967, 0.313, z - 0.004), (s * 1.084, 0.319, z + 0.004), dark, 0.001)
        # Return to the frame, behind the original bumper.
        p.box((s * 0.322, 0.642, 1.744), (s * 0.403, 0.731, 1.921), dark, 0.004)
    for y in (1.81, 2.117):
        p.beam((-0.914, y, 1.839), (-0.909, y, plane(y) - 0.006), 0.021, 0.015, dark, up=Y)
    p.box((-0.967, 0.951, 1.665), (-0.903, 1.655, 1.796), dark, 0.004)
    for i in range(13):
        y = 1.041 + i * 0.042
        p.box((-0.972, y, 1.684), (-0.966, y + 0.016, 1.779), black, 0.001)
    # Dash belly rail and the three switch-panel returns on the fixed bulkhead.
    p.box((-0.819, 1.316, 1.642), (0.73, 1.342, 1.678), black, 0.002)
    for x, y, z in [(-0.76, 1.479, 1.635), (-0.65, 1.374, 1.60), (0.427, 1.307, 1.575), (0.09, 1.41, 1.642)]:
        p.box((x - 0.018, y - 0.01, z), (x + 0.018, y + 0.01, 1.676), black, 0.002)
        p.box((x - 0.016, min(y, 1.328), 1.655), (x + 0.016, max(y, 1.338), 1.675), black, 0.002)
    p.box((0.71, 1.318, 1.647), (0.759, 1.59, 1.68), black, 0.002)
    # The under-dash tray hooks over the lower lip of the instrument panel.
    for x in (-0.471, 0.417):
        p.box((x - 0.015, 1.228, 1.548), (x + 0.015, 1.249, 1.605), black, 0.001)
    # Seat the rubber stops on the sloping underside of each frame rail at its local height.
    for s in (-1, 1):
        p.box((s * 0.308, 0.552, 0.574), (s * 0.358, 0.660, 0.626), dark, 0.003)
        p.box((s * 0.302, 0.603, -1.309), (s * 0.356, 0.629, -1.258), dark, 0.002)
    # Back the left rear latch against the sloping face of the under-bed locker.
    p.box((0.868, 0.664, -2.041), (0.924, 0.694, -2.008), dark, 0.001)
    overlay(p, clear)


def wheels():
    for i in range(4):
        p = T.part("wheel" + str(i))
        c = V(T.pivot(p.id))
        s = 1 if c.x > 0 else -1
        n = V((s, 0, 0))
        db = T.parts["drum" + str(i)]["bounds"]
        face = (db["max"][0] if s > 0 else -db["min"][0]) - 0.003 - s * c.x
        r = 0.4486
        w = 0.2846 if i < 2 else 0.2896
        # Retain the service studs and brake drum plane. Smaller dish, deep pneumatic carcass.
        kr.build_wheel(
            p,
            c,
            s,
            r,
            w,
            rim_r=0.204,
            hub_r=0.121,
            studs=T.bolts(p.id),
            holes=6,
            hole_r=0.019,
            hub_face=face,
            lugs=-1,
            ring_tag=green,
        )

        def pt(a, rad, th, c=c, s=s):
            return c + V((a * s, rad * sin(th), rad * cos(th)))

        for j in range(32):
            t = 2 * pi * j / 32
            for sign in (-1, 1):
                u = t + (pi / 32 if sign < 0 else 0)
                # Staggered shoulder blocks and alternating offset inner tread blocks.
                for x0, x1, lo, hi, ang, phase in [
                    (0.004, 0.067, 0.421, r, 0.058, 0),
                    (0.068, 0.115, 0.401, r - 0.003, -0.025, 0.065),
                ]:
                    p.hull(
                        [
                            pt(a * sign, b, u + phase + o + q)
                            for a, o in ((x0, 0), (x1, ang))
                            for q in (-0.056, 0.056)
                            for b in (lo, hi)
                        ],
                        rub,
                        0.003,
                    )
                p.hull(
                    [
                        pt(a * sign, b, u + o + q)
                        for a, b, o in [
                            (0.101, 0.435, 0.045),
                            (0.115, 0.439, 0.046),
                            (0.136, 0.389, 0.027),
                            (0.12, 0.377, 0.025),
                        ]
                        for q in (-0.046, 0.046)
                    ],
                    rub,
                    0.0023,
                )
        for rr in (0.239, 0.264, 0.347):
            a = kr.wall_along(r - 0.018, 0.216, w / 2 - 0.0105, rr)
            ring(p, c + n * a, n, rr - 0.002, rr + 0.002, 0.005, rub, 72)
        for j in range(24):
            t = j * pi / 12
            p.cyl(pt(0.109, 0.211, t), n, 0.007, 0.010, silver, 6, 0.0007)
        # Pressed perforated step around the front nave with open centre and draining slots.
        if i < 2:
            ring(p, c + n * 0.075, n, 0.121, 0.133, 0.019, green, 64)
            ring(p, c + n * 0.141, n, 0.122, 0.136, 0.011, silver, 64)
            for j in range(26):
                t = j * pi / 13
                p.hull(
                    [pt(a, b, t + d) for a in (0.078, 0.142) for b in (0.123, 0.131) for d in (-0.063, 0.063)],
                    silver,
                    0.001,
                )
        put(p)


def bulkhead():
    p = T.part("shell")

    def clear(ob):
        # Remove the donor cross panel blanking the lamps. All other sill and floor
        # components keep their original vertices. Cutouts follow the scuttle pockets.
        def keep(tag, pts):
            return not (
                min(q.z for q in pts) > 1.748 and min(q.y for q in pts) > 0.975 and max(q.y for q in pts) < 1.576
            )

        # Split normals in the source GLB can make every face an island, so weld first.
        bm = bmesh.new()
        bm.from_mesh(ob.data)
        bmesh.ops.remove_doubles(bm, verts=list(bm.verts), dist=0.000001)
        bm.to_mesh(ob.data)
        bm.free()
        T.drop_pieces(ob, p.id, keep)

    p.box((-0.8993, 1.19, 1.750), (0.8993, 1.5725, 1.79), green, 0.0018)
    for s in (-1, 1):
        for a, b in ((0.365, 0.49), (0.762, 0.8993)):
            p.box((s * a, 0.981, 1.75), (s * b, 1.19, 1.79), green, 0.0012)
    for x in (-0.175, 0.185):
        p.box((x - 0.014, 1.4, 1.61), (x + 0.014, 1.422, 1.753), green, 0.0012)
        p.box((x - 0.039, 1.394, 1.739), (x + 0.039, 1.428, 1.752), green, 0.001)
    overlay(p, clear)


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    only = kv.only_arg()
    allparts.clear()
    groups = (
        ("scuttle grille bumper", nose),
        ("shell", bulkhead),
        ("roof screenFrame screenL screenR wiperL wiperR cabSideL cabSideR doorL doorR wingL wingR", cab),
        ("hoops", tilt),
        ("bedSideL bedSideR tailgate", bed),
        ("fixed", chassis),
        ("wheel0 wheel1 wheel2 wheel3", wheels),
    )
    for ids, build in groups:
        if not only or only.intersection(ids.split()):
            build()
    if not only or "cabBack" in only:
        put(base.build_cab_back()[0])
    if only and only.difference(allparts):
        raise ValueError(f"Not built by gunner.py: {sorted(only.difference(allparts))}")
    # Blender exports grey placeholders. Capture the authored finishes before
    # replacing the GLBs, including the transparent material on the split panes.
    mine, shared = finish.old_materials(T.out, T.v)
    T.write(allparts, only)
    for pid in allparts:
        if only and pid not in only:
            continue
        path = dirv / "parts" / (pid + ".glb")
        finish.same_materials(path, mine[pid], shared)
        if pid in ("wiperL", "wiperR"):
            # The fleet wiper tool takes these unbaked models as its source.
            shutil.copyfile(path, dirv.parent / "_wipers" / f"wiper_gunner_{pid[-1]}.glb")


if __name__ == "__main__":
    main()
