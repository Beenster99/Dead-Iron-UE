"""Every engine in pieces that leak oil (Docs/OilLeaks.md; the fault-finding plan's stage D3L, "Oil leaks you
can trace"), made in Blender from a script.

Dead Iron drew each engine as one part (parts/engine.glb), so "which part is wet with oil" could not be shown
or fixed. This splits the engine of every kind that has one into the pieces that leak, and builds the two
pieces Dead Iron never drew:

  engine        the block, as before (same id, pivot, eye and bolts: everything that hangs on it still does)
  cylinderHead  the head, between the block's deck and the rocker cover (lifted off with its own eye)
  rockerCover   the rocker cover on top, with its filler cap (and the engine's lifting eye where Dead Iron
                put it on the cover: the engine's own eye in vehicle.json is unchanged)
  sump          the oil pan under the block
  oilFilter     NEW: a spin-on filter canister on the block (on the Ranger, Carrier and Surveyor where Dead
                Iron drew one, in its place; theirs, a lamp lens material, is taken out of the block)
  rearSeal      NEW: the rear crankshaft oil seal, at the back of the block behind the gearbox's bellhousing

The pieces are Dead Iron's own faces: each triangle of the engine goes to the piece it is inside of
(its middle, nudged 3 mm into the solid, against each piece's region below). Where a piece of the block
runs through a joint (the Colossus's block and sump are one box, the Wayfarer's banks are block and head
in one), it is cut on the joint's plane (triangles clipped, every attribute carried across) and the cut is
capped on both sides, so each piece is closed and the two caps sit back to back inside her (nothing to see,
nothing to z-fight). The new filter and seal are modelled here in Blender (bmesh), in the trucks' style:
real sizes, flat facets, the surface tags paint_engine, raw_steel and rubber.

The engine as Dead Iron exported it is kept as Data/Vehicles/<kind>/source/engine.glb (copied there the
first time), so this runs from it each time and running it twice changes nothing. plugs.py and drains.py
read that whole engine's box (plugs.engine_box), so her spark and glow plugs and her sump plug stay put.

It also writes Data/Leaks/oil_sources.json: for each kind, the main box of each piece (design frame) and
where each of the six oil leaks starts, which the game traces down her pieces (Sim/Leak/OilRuns).

Run it (the `bpy` module from pip on Python 3.11, as box_trailer.py):

    python3.11 Tools/vehicles/blender/engine_split.py [--kind ranger] [--render out.png]

then python3 Tools/vehicles/drains.py --check and plugs.py --check must still pass. CI checks what it wrote
with Tools/vehicles/check_engine_split.py (no Blender there).

Frames: vehicle.json's (glTF: metres, y up, x her left, z forward); design (Dead Iron's, works.json) =
(-x, y, -z); Blender = (x, -z, y) of glTF.
"""
import json
import math
import os
import shutil
import struct
import sys

import bpy
import bmesh

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
VEH = os.path.join(ROOT, "Data", "Vehicles")

# ---------------------------------------------------------------------------------------------------
# Each engine's joints, from Dead Iron's own drawing of it (reference/dead-iron-64766a9/src/view/truck:
# bonnet.ts ENGINE for the Ranger, Carrier and Surveyor; scout.ts, drover.ts, colossus.ts, wayfarer.ts).
# Design frame, metres. A region: y [lo, hi], |x| <= x, z [lo, hi]; or an oriented box ("obox": a centre,
# an angle about z, and x/y limits in its own frame) for the Wayfarer's leaning banks.


def reg(y, x, z):
    return {"y": y, "x": x, "z": z}


RANGER = {
    "front": -2.74, "rear": -1.56, "half": 0.18, "sump": 1.0, "deck": 1.44, "cover": 1.6, "top": 1.68, "crank": 1.02,
    "pieces": [
        ("rockerCover", [reg([1.6, 9], 0.125, [-2.74, -1.56])]),
        ("cylinderHead", [reg([1.44, 1.6], 0.19, [-2.74, -1.56])]),
        ("sump", [reg([-9, 1.0], 0.18, [-2.64, -1.56])]),
    ],
    "drop": ["lamp_amber"],   # Dead Iron's filter can (a lens material): the new filter is drawn in its place
    "cuts": [],
    # The filter where Dead Iron drew hers: hanging under the bracket on her right, its seat at the top.
    "filter": {"at": [0.28, 1.23, -2.2], "axis": [0, -1, 0], "r": 0.058, "h": 0.2},
    "boxes": {"engine": [[-0.18, 1.0, -2.74], [0.18, 1.44, -1.56]], "cylinderHead": [[-0.165, 1.44, -2.72], [0.165, 1.6, -1.58]],
              "rockerCover": [[-0.11, 1.6, -2.70], [0.11, 1.68, -1.60]], "sump": [[-0.17, 0.8, -2.64], [0.17, 1.0, -1.56]]},
    "head_mass": 75, "cover_mass": 6, "sump_mass": 12,
}

SCOUT = {
    "front": -1.42, "rear": -0.74, "half": 0.13, "sump": 0.64, "deck": 0.9, "cover": 0.98, "top": 1.04, "crank": 0.66,
    "pieces": [
        ("rockerCover", [reg([0.98, 9], 0.1, [-1.42, -0.74])]),
        ("cylinderHead", [reg([0.9, 0.98], 0.13, [-1.42, -0.74])]),
        ("sump", [reg([-9, 0.64], 0.12, [-1.38, -0.74])]),
    ],
    "drop": [], "cuts": [],
    "filter": {"at": [-0.13, 0.76, -1.05], "axis": [-1, 0, 0], "r": 0.042, "h": 0.12},
    "boxes": {"engine": [[-0.13, 0.64, -1.42], [0.13, 0.9, -0.74]], "cylinderHead": [[-0.12, 0.9, -1.41], [0.12, 0.98, -0.75]],
              "rockerCover": [[-0.09, 0.98, -1.39], [0.09, 1.04, -0.77]], "sump": [[-0.11, 0.46, -1.38], [0.11, 0.64, -0.74]]},
    "head_mass": 30, "cover_mass": 3, "sump_mass": 6,
    "fuel": "petrol",   # (her petrol engine's: a diesel conversion brings its own whole engine, Docs/DieselConversion.md)
}

DROVER = {
    "front": -2.75, "rear": -1.42, "half": 0.21, "sump": 0.92, "deck": 1.3, "cover": 1.4, "top": 1.48, "crank": 0.95,
    "pieces": [
        ("rockerCover", [reg([1.4, 9], 0.14, [-2.75, -1.42])]),
        ("cylinderHead", [reg([1.3, 1.4], 0.21, [-2.75, -1.42])]),
        ("sump", [reg([-9, 0.92], 0.18, [-2.69, -1.42])]),
    ],
    "drop": [], "cuts": [],
    "filter": {"at": [-0.21, 1.08, -2.0], "axis": [-1, 0, 0], "r": 0.06, "h": 0.18},
    "boxes": {"engine": [[-0.21, 0.92, -2.75], [0.21, 1.3, -1.42]], "cylinderHead": [[-0.19, 1.3, -2.72], [0.19, 1.4, -1.45]],
              "rockerCover": [[-0.13, 1.4, -2.70], [0.13, 1.48, -1.47]], "sump": [[-0.17, 0.6, -2.69], [0.17, 0.92, -1.42]]},
    "head_mass": 95, "cover_mass": 9, "sump_mass": 16,
}

COLOSSUS = {
    "front": -3.3, "rear": -1.5, "half": 0.3, "sump": 1.3, "deck": 1.75, "cover": 1.9, "top": 1.95, "crank": 1.33,
    "pieces": [
        ("rockerCover", [reg([1.9, 9], 0.21, [-3.3, -1.5])]),
        ("cylinderHead", [reg([1.75, 1.9], 0.28, [-3.3, -1.5])]),
        ("sump", [reg([-9, 1.3], 0.3, [-3.3, -1.5])]),
    ],
    "drop": [],
    # Her block and sump are one box in Dead Iron's drawing (1.15 to 1.75): cut at the sump's joint.
    "cuts": [{"select": reg([1.14, 1.76], 0.31, [-3.31, -1.49]), "co": [0, 1.3, 0], "no": [0, 1, 0],
              "cap": [[-0.3, 1.3, -3.3], [0.3, 1.3, -3.3], [0.3, 1.3, -1.5], [-0.3, 1.3, -1.5]], "above": "engine", "below": "sump"}],
    "filter": {"at": [-0.3, 1.45, -2.2], "axis": [-1, 0, 0], "r": 0.07, "h": 0.22},
    "boxes": {"engine": [[-0.3, 1.3, -3.3], [0.3, 1.75, -1.5]], "cylinderHead": [[-0.27, 1.75, -3.28], [0.27, 1.9, -1.52]],
              "rockerCover": [[-0.2, 1.9, -3.25], [0.2, 1.95, -1.55]], "sump": [[-0.3, 1.15, -3.3], [0.3, 1.3, -1.5]]},
    "head_mass": 180, "cover_mass": 14, "sump_mass": 30,
}

# The Wayfarer's V8: a deep crankcase, two banks leaning out at 0.55 rad, each a box 0.2 wide and 0.26 tall
# (block and head in one) with its rocker cover on top. Her LEFT bank's head and cover come off (her right
# bank's stay with the block: one head and one cover a kind, as the truck sim has one slot of each).
_VEE, _WZ0, _WZ1 = 0.55, -1.72, -0.95


def _bank(s, ylo, yhi, xh):
    return {"obox": {"c": [s * 0.16, 0.8, 0], "ang": -s * _VEE, "x": xh, "y": [ylo, yhi]}, "z": [_WZ0, _WZ1]}


def _bank_pt(s, lx, ly, z):
    a = -s * _VEE
    return [s * 0.16 + lx * math.cos(a) - ly * math.sin(a), 0.8 + lx * math.sin(a) + ly * math.cos(a), z]


WAYFARER = {
    "front": _WZ0, "rear": _WZ1, "half": 0.2, "sump": 0.5, "deck": None, "cover": None, "top": None, "crank": 0.66,
    "pieces": [
        # (Her left is design x -: the bank at s = -1.)
        ("rockerCover", [_bank(-1, 0.255, 0.4, 0.1)]),
        ("cylinderHead", [_bank(-1, 0.18, 0.255, 0.105)]),
        ("sump", [reg([-9, 0.49], 0.14, [-1.5, -0.95])]),
    ],
    "drop": [],
    "cuts": [{"select": _bank(-1, -0.01, 0.27, 0.11), "co": _bank_pt(-1, 0, 0.18, 0),
              "no": [-math.sin(_VEE), math.cos(_VEE), 0],
              "cap": [_bank_pt(-1, -0.1, 0.18, _WZ0 + 0.02), _bank_pt(-1, 0.1, 0.18, _WZ0 + 0.02),
                      _bank_pt(-1, 0.1, 0.18, _WZ1 - 0.02), _bank_pt(-1, -0.1, 0.18, _WZ1 - 0.02)],
              "above": "cylinderHead", "below": "engine"}],
    # (The sump's own top lies inside the crankcase: a cap closes the pan as a tray.)
    "caps": [{"piece": "sump", "pts": [[-0.14, 0.515, -1.5], [0.14, 0.515, -1.5], [0.14, 0.515, -0.95], [-0.14, 0.515, -0.95]], "up": True}],
    "filter": {"at": [0.2, 0.62, -1.3], "axis": [1, 0, 0], "r": 0.045, "h": 0.13},
    "boxes": {"engine": [[-0.2, 0.5, -1.68], [0.2, 0.82, -0.95]], "sump": [[-0.14, 0.42, -1.5], [0.14, 0.52, -0.95]],
              # (Her left bank's head and cover lean out at the vee: the boxes round them, for her oil runs.)
              "cylinderHead": None, "rockerCover": None},
    "head_mass": 32, "cover_mass": 3, "sump_mass": 7,
}

def _bank_box(xh, ylo, yhi):
    pts = [_bank_pt(-1, lx, ly, 0) for lx in (-xh, xh) for ly in (ylo, yhi)]
    return [[min(p[0] for p in pts), min(p[1] for p in pts), _WZ0], [max(p[0] for p in pts), max(p[1] for p in pts), _WZ1]]


WAYFARER["boxes"]["cylinderHead"] = _bank_box(0.105, 0.18, 0.255)
WAYFARER["boxes"]["rockerCover"] = _bank_box(0.1, 0.255, 0.4)

SPEC = {"ranger": RANGER, "carrier": RANGER, "surveyor": RANGER, "scout": SCOUT, "drover": DROVER,
        "colossus": COLOSSUS, "wayfarer": WAYFARER}

LABELS = {"rockerCover": "Rocker cover", "cylinderHead": "Cylinder head", "sump": "Sump", "oilFilter": "Oil filter",
          "rearSeal": "Rear crankshaft seal"}

# ---------------------------------------------------------------------------------------------------
# Small vector helpers.


def add(a, b): return [a[0] + b[0], a[1] + b[1], a[2] + b[2]]
def sub(a, b): return [a[0] - b[0], a[1] - b[1], a[2] - b[2]]
def mul(a, s): return [a[0] * s, a[1] * s, a[2] * s]
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def norm(a):
    n = math.sqrt(dot(a, a))
    return [a[0] / n, a[1] / n, a[2] / n] if n > 1e-12 else [0, 0, 0]


def r4(v): return [round(x + 0.0, 4) for x in v]


def design_of(g, pivot):
    """A point in the engine's glTF frame (from its pivot) to the design frame."""
    return [-(g[0] + pivot[0]), g[1] + pivot[1], -(g[2] + pivot[2])]


def gltf_of(d):
    """A design point to the vehicle's glTF frame."""
    return [-d[0], d[1], -d[2]]


def inside(region, p):
    z = region["z"]
    if not (z[0] - 1e-6 <= p[2] <= z[1] + 1e-6):
        return False
    if "obox" in region:
        b = region["obox"]
        q = sub(p, b["c"])
        a = -b["ang"]
        lx = q[0] * math.cos(a) - q[1] * math.sin(a)
        ly = q[0] * math.sin(a) + q[1] * math.cos(a)
        return abs(lx) <= b["x"] + 1e-6 and b["y"][0] - 1e-6 <= ly <= b["y"][1] + 1e-6
    y = region["y"]
    return abs(p[0]) <= region["x"] + 1e-6 and y[0] - 1e-6 <= p[1] <= y[1] + 1e-6


# ---------------------------------------------------------------------------------------------------
# The glb: read every triangle with its attributes, and write each piece back through Blender.

COMP = {5126: ("f", 4), 5121: ("B", 1), 5123: ("H", 2), 5125: ("I", 4)}
NCOMP = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def read_glb(path):
    data = open(path, "rb").read()
    n = struct.unpack("<I", data[12:16])[0]
    j = json.loads(data[20:20 + n])
    off = 20 + n
    bn = struct.unpack("<I", data[off:off + 4])[0]
    blob = data[off + 8:off + 8 + bn]

    def acc(i):
        a = j["accessors"][i]
        v = j["bufferViews"][a["bufferView"]]
        fmt, size = COMP[a["componentType"]]
        k = NCOMP[a["type"]]
        start = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        stride = v.get("byteStride", size * k)
        out = []
        for c in range(a["count"]):
            o = start + c * stride
            vals = struct.unpack("<" + fmt * k, blob[o:o + size * k])
            if a.get("normalized") and fmt == "B":
                vals = tuple(x / 255.0 for x in vals)
            elif a.get("normalized") and fmt == "H":
                vals = tuple(x / 65535.0 for x in vals)
            out.append(list(vals))
        return out

    tris = []  # (tag, [corner...]); a corner = dict of attribute lists
    for prim in j["meshes"][0]["primitives"]:
        tag = j["materials"][prim["material"]]["name"]
        at = prim["attributes"]
        cols = {k: acc(v) for k, v in at.items()}
        idx = [i[0] for i in acc(prim["indices"])]
        for t in range(0, len(idx), 3):
            tris.append((tag, [{k: cols[k][idx[t + c]] for k in cols} for c in range(3)]))
    return j, tris


def lerp_corner(a, b, t):
    return {k: [a[k][i] + (b[k][i] - a[k][i]) * t for i in range(len(a[k]))] for k in a}


def clip_tri(corners, pivot, co, no):
    """A triangle cut by a plane (design frame): (above, below) as lists of polygons (corners)."""
    d = [dot(sub(design_of(c["POSITION"], pivot), co), no) for c in corners]
    above, below = [], []
    for i in range(3):
        a, b = corners[i], corners[(i + 1) % 3]
        da, db = d[i], d[(i + 1) % 3]
        if da >= 0:
            above.append(a)
        if da <= 0:
            below.append(a)
        if (da > 0 and db < 0) or (da < 0 and db > 0):
            m = lerp_corner(a, b, da / (da - db))
            above.append(m)
            below.append(m)
    return above, below


def fan(poly):
    return [[poly[0], poly[i], poly[i + 1]] for i in range(1, len(poly) - 1)]


def tri_normal(corners, pivot):
    p = [design_of(c["POSITION"], pivot) for c in corners]
    return norm(cross(sub(p[1], p[0]), sub(p[2], p[0])))


def split(kind, spec, engine):
    """Every piece's triangles: {piece: [(tag, corners)]}, corners in the engine's own glTF frame."""
    src = os.path.join(VEH, kind, "source", "engine.glb")
    _, tris = read_glb(src)
    pivot = engine["pivot"]
    for cut in spec["cuts"]:
        out = []
        for tag, cs in tris:
            mid = mul(add(add(design_of(cs[0]["POSITION"], pivot), design_of(cs[1]["POSITION"], pivot)), design_of(cs[2]["POSITION"], pivot)), 1 / 3)
            if not inside(cut["select"], mid):
                out.append((tag, cs))
                continue
            above, below = clip_tri(cs, pivot, cut["co"], cut["no"])
            for poly in (above, below):
                if len(poly) >= 3:
                    for t in fan(poly):
                        out.append((tag, t))
        tris = out
    pieces = {"engine": []}
    for name, _ in spec["pieces"]:
        pieces[name] = []
    # (Her lifting eye stays on her block, wherever Dead Iron put it: the crane lifts the engine by it.)
    eye = design_of(engine["eye"], pivot) if engine.get("eye") else None
    for tag, cs in tris:
        if tag in spec["drop"]:
            continue
        p = [design_of(c["POSITION"], pivot) for c in cs]
        n = tri_normal(cs, pivot)
        mid = mul(add(add(p[0], p[1]), p[2]), 1 / 3)
        probe = sub(mid, mul(n, 0.003))
        to = "engine"
        near_eye = eye is not None and math.dist(mid, eye) < 0.075
        for name, regions in ([] if near_eye else spec["pieces"]):
            if any(inside(r, probe) for r in regions):
                to = name
                break
        # (A face lying on a cut's plane goes to the side it faces away from: the solid it closes.)
        pieces[to].append((tag, cs))
    # The caps of each cut, and any extra caps: a quad each way, in the tag of the faces round it.
    sample = {}
    for tag, cs in tris:
        if tag.startswith("paint"):
            sample.setdefault(tag, cs[0])
    tag = "paint_engine" if "paint_engine" in sample else next(iter(sample))
    base = sample[tag]

    def quad(pts, up_no):
        corners = []
        for d in pts:
            g = sub(gltf_of(d), pivot)
            c = {k: list(v) for k, v in base.items()}
            c["POSITION"] = g
            c["NORMAL"] = gltf_of(up_no)
            c["TEXCOORD_0"] = [d[0], d[2]]
            corners.append(c)
        n = tri_normal(corners[:3], pivot)
        if dot(n, up_no) < 0:
            corners.reverse()
        return [(tag, t) for t in fan(corners)]

    for cut in spec["cuts"]:
        no = cut["no"]
        pieces[cut["above"]] += quad(cut["cap"], mul(no, -1))
        pieces[cut["below"]] += quad(cut["cap"], no)
    for cap in spec.get("caps", []):
        pieces[cap["piece"]] += quad(cap["pts"], [0, 1, 0] if cap["up"] else [0, -1, 0])
    return pieces


# ---------------------------------------------------------------------------------------------------
# Blender: a piece's mesh (Dead Iron's corners as they are: positions, normals, three uv sets, colour).

def material(tag, surf):
    m = bpy.data.materials.get(tag)
    if m:
        return m
    m = bpy.data.materials.new(tag)
    if not m.node_tree:
        m.use_nodes = True
    b = m.node_tree.nodes.get("Principled BSDF")
    col = surf.get("color", [0.5, 0.5, 0.5])
    b.inputs["Base Color"].default_value = (col[0], col[1], col[2], 1)
    b.inputs["Metallic"].default_value = surf.get("metallic", 0)
    b.inputs["Roughness"].default_value = surf.get("roughness", 0.6)
    return m


def to_blender(g):
    return (g[0], -g[2], g[1])


def object_from(name, tris, offset, surfs):
    """tris: [(tag, [corner x3])], positions in a frame `offset` is the new origin of (glTF)."""
    tags = sorted({t for t, _ in tris})
    verts, faces, mats, nors, uvs, cols = [], [], [], [], [[], [], []], []
    for tag, cs in tris:
        base = len(verts)
        for c in cs:
            verts.append(to_blender(sub(c["POSITION"], offset)))
            nors.append(to_blender(c["NORMAL"]))
            for k in range(3):
                uv = c.get("TEXCOORD_%d" % k, [0, 0])
                # (glTF's v runs down the image, Blender's up: the importer flips it, so the exporter flips it back.)
                uvs[k].append((uv[0], 1 - uv[1]))
            col = c.get("COLOR_0", [1, 1, 1])
            cols.append((col[0], col[1], col[2], col[3] if len(col) > 3 else 1.0))
        faces.append([base, base + 1, base + 2])
        mats.append(tags.index(tag))
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.update()
    for t in tags:
        me.materials.append(material(t, surfs.get(t, {})))
    me.polygons.foreach_set("material_index", mats)
    names = ["UVMap", "UVMap.001", "UVMap.002"]
    for n in names:
        me.uv_layers.new(name=n)
    for k, n in enumerate(names):
        layer = me.uv_layers[n]
        flat = []
        for poly in me.polygons:
            for li in poly.loop_indices:
                flat += uvs[k][me.loops[li].vertex_index]
        layer.data.foreach_set("uv", flat)
    me.color_attributes.new(name="Col", type="FLOAT_COLOR", domain="CORNER")
    ca = me.color_attributes["Col"]
    flat = []
    for poly in me.polygons:
        for li in poly.loop_indices:
            flat += cols[me.loops[li].vertex_index]
    ca.data.foreach_set("color", flat)
    me.color_attributes.active_color = ca
    loop_nors = [nors[me.loops[li].vertex_index] for poly in me.polygons for li in poly.loop_indices]
    me.normals_split_custom_set(loop_nors)
    me.validate()
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def export(ob, path):
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    kw = dict(filepath=path, export_format="GLB", use_selection=True, export_yup=True, export_apply=True,
              export_materials="EXPORT", export_texcoords=True, export_normals=True, export_cameras=False,
              export_lights=False, export_extras=False)
    try:
        bpy.ops.export_scene.gltf(export_vertex_color="ACTIVE", **kw)
    except TypeError:
        bpy.ops.export_scene.gltf(export_colors=True, **kw)


def canonical(path, kind, part):
    """The glb Blender wrote, rewritten as the vehicles' exporter writes every part (Tools/vehicles/exporter/glb.ts:
    one node, one mesh, a primitive a surface, POSITION, NORMAL, TEXCOORD_0..2 and COLOR_0 (rgb) as floats,
    32-bit indices), so every reader of parts (Sim/Workshop/Glb, ancillaries.py, the importer) reads it."""
    j, tris = read_glb(path)
    mats = {m["name"]: m for m in j["materials"]}
    by = {}
    for tag, cs in tris:
        by.setdefault(tag, []).append(cs)
    blob = b""
    views, accessors, prims, out_mats = [], [], [], []

    def put(data, target):
        nonlocal blob
        off = len(blob)
        blob += data
        while len(blob) % 4:
            blob += b"\0"
        views.append({"buffer": 0, "byteOffset": off, "byteLength": len(data), "target": target})
        return len(views) - 1

    for tag in sorted(by):
        corners = [c for cs in by[tag] for c in cs]
        pos = [c["POSITION"] for c in corners]
        lo = [min(p[k] for p in pos) for k in range(3)]
        hi = [max(p[k] for p in pos) for k in range(3)]
        a = len(accessors)
        accessors.append({"bufferView": put(b"".join(struct.pack("<3f", *p) for p in pos), 34962), "componentType": 5126, "count": len(pos), "type": "VEC3", "min": lo, "max": hi})
        accessors.append({"bufferView": put(b"".join(struct.pack("<3f", *norm(c["NORMAL"])) for c in corners), 34962), "componentType": 5126, "count": len(pos), "type": "VEC3"})
        attrs = {"POSITION": a, "NORMAL": a + 1}
        # (Dead Iron's faces carry their rust boxes in TEXCOORD_1/2 (Docs/Condition.md); the modelled pieces have
        # none, as plugs.py's parts.)
        sets = 3 if "TEXCOORD_2" in corners[0] else 1
        for k in range(sets):
            uv = [c.get("TEXCOORD_%d" % k, [0.0, 0.0]) for c in corners]
            attrs["TEXCOORD_%d" % k] = len(accessors)
            accessors.append({"bufferView": put(b"".join(struct.pack("<2f", *u[:2]) for u in uv), 34962), "componentType": 5126, "count": len(pos), "type": "VEC2"})
        col = [c.get("COLOR_0", [1, 1, 1])[:3] for c in corners]
        attrs["COLOR_0"] = len(accessors)
        accessors.append({"bufferView": put(b"".join(struct.pack("<3f", *x) for x in col), 34962), "componentType": 5126, "count": len(pos), "type": "VEC3"})
        ind = len(accessors)
        accessors.append({"bufferView": put(b"".join(struct.pack("<I", i) for i in range(len(pos))), 34963), "componentType": 5125, "count": len(pos), "type": "SCALAR"})
        m = mats.get(tag, {"name": tag})
        out_mats.append({"name": tag, "pbrMetallicRoughness": m.get("pbrMetallicRoughness", {})})
        prims.append({"attributes": attrs, "indices": ind, "material": len(out_mats) - 1, "mode": 4})
    gltf = {"asset": {"version": "2.0", "generator": "Dead Iron UE Tools/vehicles/blender/engine_split.py (Blender %s)" % bpy.app.version_string},
            "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"name": part, "mesh": 0}], "meshes": [{"name": part, "primitives": prims}],
            "materials": out_mats, "buffers": [{"byteLength": len(blob)}], "bufferViews": views, "accessors": accessors,
            "extras": {"kind": kind, "part": part}}
    js = json.dumps(gltf, separators=(",", ":")).encode()
    while len(js) % 4:
        js += b" "
    data = struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob)) + struct.pack("<II", len(js), 0x4E4F534A) + js + struct.pack("<II", len(blob), 0x004E4942) + blob
    with open(path, "wb") as f:
        f.write(data)


def mesh_stats(ob, offset):
    """(triangles, bounds min, max in the vehicle's glTF frame) of an object whose origin is at `offset`."""
    me = ob.data
    me.calc_loop_triangles()
    pts = [(v.co.x, v.co.z, -v.co.y) for v in me.vertices]
    lo = [min(p[k] for p in pts) + offset[k] for k in range(3)]
    hi = [max(p[k] for p in pts) + offset[k] for k in range(3)]
    return len(me.loop_triangles), lo, hi


# ---------------------------------------------------------------------------------------------------
# The new pieces, modelled: a spin-on oil filter and the rear crankshaft seal.

FILTER_PAINT = {"tag": "paint_engine", "finish": "paint", "paintable": True, "color": [0.55, 0.16, 0.03], "metallic": 0, "roughness": 0.45}
STEEL = {"tag": "raw_steel", "finish": "cat_raw_steel", "paintable": False, "color": [0.55, 0.56, 0.57], "metallic": 1, "roughness": 0.4}
RUBBER = {"tag": "rubber", "finish": "cat_rubber", "paintable": False, "color": [0.0137, 0.0144, 0.0152], "metallic": 0, "roughness": 0.9}


def ring(bm, r, y, n, phase=0.0):
    return [bm.verts.new((r * math.cos(phase + 2 * math.pi * i / n), r * math.sin(phase + 2 * math.pi * i / n), y)) for i in range(n)]


def bridge(bm, a, b, mat, flip=False):
    n = len(a)
    for i in range(n):
        q = [a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]]
        if flip:
            q.reverse()
        f = bm.faces.new(q)
        f.material_index = mat


def lathe(bm, profile, n, mat_of):
    """A turned shape about Blender z: profile = [(r, z), ...] from bottom to top; each band's material."""
    rings = []
    for r, z in profile:
        if r <= 1e-6:
            rings.append([bm.verts.new((0, 0, z))])
        else:
            rings.append(ring(bm, r, z, n))
    for k in range(len(rings) - 1):
        a, b = rings[k], rings[k + 1]
        m = mat_of(k)
        if len(a) == 1 and len(b) == 1:
            continue
        if len(a) == 1:
            for i in range(n):
                bm.faces.new([a[0], b[i], b[(i + 1) % n]][::-1]).material_index = m
        elif len(b) == 1:
            for i in range(n):
                bm.faces.new([a[i], a[(i + 1) % n], b[0]]).material_index = m
        else:
            bridge(bm, a, b, m)


def build_filter(r, h):
    """A spin-on canister along +z from its seat (z 0, against the block) to its domed end (z h): the base
    plate and rubber seal at the seat, a rolled seam, the painted can with sixteen wrench flutes at its end."""
    bm = bmesh.new()
    n = 32
    seat = [(0.0, 0.0), (r * 0.42, 0.0), (r * 0.45, 0.004), (r * 0.78, 0.004)]          # base plate (steel), the thread boss
    lathe(bm, [(0.0, 0.001)] + [(r * 0.42, 0.001), (r * 0.42, 0.006), (r * 0.72, 0.006)], n, lambda k: 1)
    # The rubber seal ring, proud of the plate.
    lathe(bm, [(r * 0.72, 0.006), (r * 0.72, 0.0), (r * 0.9, 0.0), (r * 0.9, 0.006)], n, lambda k: 2)
    # The plate's rim and the rolled seam, then the can.
    prof = [(r * 0.9, 0.006), (r * 0.98, 0.006), (r * 1.02, 0.012), (r * 1.02, 0.022), (r, 0.026),
            (r, h - 0.03), (r * 0.94, h - 0.012), (r * 0.8, h - 0.002), (r * 0.5, h), (0.0, h)]
    lathe(bm, prof, n, lambda k: 1 if k < 4 else 0)
    # Sixteen flutes for a filter wrench round its end: shallow ribs proud of the can.
    for i in range(16):
        a = 2 * math.pi * i / 16
        c, s = math.cos(a), math.sin(a)
        tc, ts = -s, c
        w, d = 0.004, 0.003
        z0, z1 = h - 0.05, h - 0.016
        pts = []
        for (u, dz) in ((-w, z0), (w, z0), (w, z1), (-w, z1)):
            pts.append((c * r + tc * u, s * r + ts * u, dz))
        out = [(x + c * d, y + s * d, z) for (x, y, z) in pts]
        vs = [bm.verts.new(p) for p in pts] + [bm.verts.new(p) for p in out]
        for q in ([4, 5, 6, 7], [0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7]):
            bm.faces.new([vs[j] for j in q]).material_index = 0
    del seat
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def build_seal(r):
    """A lip seal: a pressed steel case (its flange proud of the block's back face by 6 mm) and its rubber lip
    round the crank's flange, with the garter spring's bead. Along +z out of the block."""
    bm = bmesh.new()
    n = 40
    # (Steel case: outer face and flange; the rubber lip inside it.)
    lathe(bm, [(r * 0.62, 0.006), (r * 0.62, 0.002), (r * 0.8, 0.0)], n, lambda k: 1)
    lathe(bm, [(r * 0.8, 0.0), (r, 0.0), (r, 0.006), (r * 0.8, 0.006), (r * 0.62, 0.006)], n, lambda k: 0)
    lathe(bm, [(r * 0.62, 0.006), (r * 0.6, 0.004), (r * 0.58, 0.0005)], n, lambda k: 1)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def object_from_bm(name, bm, surfs, frame):
    """A modelled piece: bm built about Blender z as its axis; `frame` = (origin, axis) in the vehicle's glTF
    frame, the object's origin at `origin` with its z along `axis`."""
    me = bpy.data.meshes.new(name)
    origin, axis = frame
    # Rotate the model's +z (Blender) onto the axis (glTF -> Blender).
    ax = norm(list(to_blender(axis)))
    zb = [0, 0, 1]
    v = cross(zb, ax)
    c = dot(zb, ax)
    if math.sqrt(dot(v, v)) < 1e-9:
        rot = [[1, 0, 0], [0, 1, 0], [0, 0, 1]] if c > 0 else [[1, 0, 0], [0, -1, 0], [0, 0, -1]]
    else:
        k = 1 / (1 + c)
        vx = [[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]]
        vx2 = [[sum(vx[i][m] * vx[m][j] for m in range(3)) for j in range(3)] for i in range(3)]
        rot = [[(1 if i == j else 0) + vx[i][j] + vx2[i][j] * k for j in range(3)] for i in range(3)]
    for vtx in bm.verts:
        p = vtx.co
        vtx.co = (sum(rot[0][j] * p[j] for j in range(3)), sum(rot[1][j] * p[j] for j in range(3)), sum(rot[2][j] * p[j] for j in range(3)))
    bm.to_mesh(me)
    bm.free()
    for s in surfs:
        me.materials.append(material(s["tag"], s))
    # Flat facets, box uvs (1 m a unit), white vertex colour: as the trucks' parts.
    for p in me.polygons:
        p.use_smooth = False
    me.uv_layers.new(name="UVMap")
    flat = []
    for poly in me.polygons:
        nn = poly.normal
        axk = max(range(3), key=lambda q: abs(nn[q]))
        u, w = [q for q in range(3) if q != axk]
        for li in poly.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            flat += (co[u], co[w])
    me.uv_layers["UVMap"].data.foreach_set("uv", flat)
    me.color_attributes.new(name="Col", type="FLOAT_COLOR", domain="CORNER")
    ca = me.color_attributes["Col"]
    ca.data.foreach_set("color", [1.0] * (4 * len(me.loops)))
    me.color_attributes.active_color = ca
    me.validate()
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


# ---------------------------------------------------------------------------------------------------


def surface_list(tags, engine):
    own = {s["tag"]: s for s in engine["surfaces"]}
    return [own[t] for t in sorted(tags) if t in own]


def bolts_along(lo, hi, y, n_side, inset, pivot_g):
    """Bolts on a piece's flange: n_side along each long side (z), at height y, `inset` in from its sides.
    In the piece's own frame (glTF, from its pivot)."""
    out = []
    for s in (-1, 1):
        x = (hi[0] if s > 0 else lo[0]) - s * inset
        for i in range(n_side):
            z = lo[2] + (hi[2] - lo[2]) * (i + 0.5) / n_side
            out.append(r4(sub([x, y, z], pivot_g)))
    return out


def plan_kind(kind, spec):
    kd = os.path.join(VEH, kind)
    vpath = os.path.join(kd, "vehicle.json")
    v = json.load(open(vpath))
    engine = next(p for p in v["parts"] if p["id"] == "engine")
    src = os.path.join(kd, "source", "engine.glb")
    if not os.path.exists(src):
        os.makedirs(os.path.dirname(src), exist_ok=True)
        shutil.copyfile(os.path.join(kd, engine["file"]), src)
    # Her engine's surfaces: the block's and those its pieces took from it on an earlier run (not the new
    # filter's and seal's own).
    surfs_by_tag = {}
    for p in [engine] + [q for q in v["parts"] if q["id"] in ("rockerCover", "cylinderHead", "sump")]:
        for sf in p.get("surfaces", []):
            surfs_by_tag.setdefault(sf["tag"], sf)
    pieces = split(kind, spec, engine)
    pivot = engine["pivot"]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    entries, objs = {}, {}
    mine = ("rockerCover", "cylinderHead", "sump", "oilFilter", "rearSeal")
    v["parts"] = [p for p in v["parts"] if p["id"] not in mine]
    engine = next(p for p in v["parts"] if p["id"] == "engine")
    whole_mass = engine.get("wholeMass", engine["mass"])
    # Her own rubber (the first of her parts' rubber surfaces), so the new seals match her hoses and the
    # upgrades that take their rubber from her first rubber part (upgrades.py surface_of) don't change.
    rubber = dict(RUBBER)
    for p in v["parts"]:
        own = next((x for x in p.get("surfaces", []) if x["tag"] == "rubber"), None)
        if own:
            rubber["color"] = own["color"]
            break
    # The whole engine's box, as Dead Iron drew it: what the upgrades (her engine bay, her sump guard) still
    # place by (Tools/vehicle_upgrades/upgrades.py).
    whole_bounds = engine.get("wholeBounds", engine["bounds"])
    fuel = spec.get("fuel")
    # The block, in place of the whole engine (its pivot, eye, bolts and foot as they were).
    ob = object_from("engine", pieces["engine"], [0, 0, 0], surfs_by_tag)
    tris, lo, hi = mesh_stats(ob, pivot)
    export(ob, os.path.join(kd, engine["file"]))
    canonical(os.path.join(kd, engine["file"]), kind, "engine")
    engine["triangles"] = tris
    engine["bounds"] = {"min": r4(lo), "max": r4(hi)}
    engine["surfaces"] = surface_list({t for t, _ in pieces["engine"]}, {"surfaces": list(surfs_by_tag.values())})
    engine["wholeMass"] = whole_mass
    engine["wholeBounds"] = whole_bounds

    def piece_entry(pid, ob_, centre, tags_surfs, **kw):
        t, l, h = mesh_stats(ob_, centre)
        e = {"id": pid, "group": "part", "label": LABELS[pid], "file": "parts/%s.glb" % pid, "triangles": t,
             "pivot": r4(centre), "pivotUE": [round(centre[2] * 100, 2), round(-centre[0] * 100, 2), round(centre[1] * 100, 2)],
             "bounds": {"min": r4(l), "max": r4(h)}, "surfaces": tags_surfs}
        e.update(kw)
        if fuel:
            e["fuel"] = fuel
        export(ob_, os.path.join(kd, "parts", pid + ".glb"))
        canonical(os.path.join(kd, "parts", pid + ".glb"), kind, pid)
        return e, l, h

    def centre_of(trs):
        pts = [add(c["POSITION"], pivot) for _, cs in trs for c in cs]
        lo_ = [min(p[k] for p in pts) for k in range(3)]
        hi_ = [max(p[k] for p in pts) for k in range(3)]
        return r4([(lo_[0] + hi_[0]) / 2, lo_[1], (lo_[2] + hi_[2]) / 2]), lo_, hi_

    # Rocker cover, head, sump: Dead Iron's own faces, each about its own pivot (the middle of its foot).
    for pid, mass in (("rockerCover", spec["cover_mass"]), ("cylinderHead", spec["head_mass"]), ("sump", spec["sump_mass"])):
        trs = pieces[pid]
        if not trs:
            raise SystemExit("engine_split: %s has no %s faces (check its regions)" % (kind, pid))
        centre, plo, phi = centre_of(trs)
        moved = [(t, [dict(c, POSITION=sub(add(c["POSITION"], pivot), centre)) for c in cs]) for t, cs in trs]
        o = object_from(pid, moved, [0, 0, 0], surfs_by_tag)
        tag_surfs = surface_list({t for t, _ in trs}, {"surfaces": list(surfs_by_tag.values())})
        if pid == "rockerCover":
            # Its studs' nuts along the top of each side: 2 a side on a short cover, 3 or 4 on a long one.
            n = 2 if phi[2] - plo[2] < 0.5 else (3 if phi[2] - plo[2] < 1.2 else 4)
            bolts = bolts_along(plo, phi, phi[1] - 0.01, n, 0.015, centre)
            e, _, _ = piece_entry(pid, o, centre, tag_surfs, fixing="bolts", drawn="body", mass=mass, grip=r4([0, phi[1] - centre[1], 0]),
                                  bolts=bolts, on=["cylinderHead"], under=[], open=True, addon=False)
        elif pid == "cylinderHead":
            n = 3 if phi[2] - plo[2] < 0.5 else (5 if phi[2] - plo[2] < 1.2 else 6)
            bolts = bolts_along(plo, phi, phi[1] - 0.01, n, 0.03, centre)
            e, _, _ = piece_entry(pid, o, centre, tag_surfs, fixing="bolts", drawn="body", mass=mass, grip=r4([0, phi[1] - centre[1], 0]),
                                  bolts=bolts, on=["engine"], under=["rockerCover"], open=True, addon=False,
                                  eye=r4([0, phi[1] - centre[1] + 0.02, 0]))
        else:
            n = 3 if phi[2] - plo[2] < 0.6 else 4
            # (Round its flange, just under the block: seen and undone from under her.)
            bolts = bolts_along(plo, phi, phi[1] - 0.012, n, -0.008, centre)
            e, _, _ = piece_entry(pid, o, centre, tag_surfs, fixing="bolts", drawn="body", mass=mass, grip=r4([0, 0.02, 0]),
                                  bolts=bolts, on=["engine"], under=["sumpPlug"], open=False, addon=False)
        entries[pid] = e
    # The oil filter: on her block where her drawing has a place for it.
    f = spec["filter"]
    at_g, ax_g = gltf_of(f["at"]), gltf_of(f["axis"])
    bm = build_filter(f["r"], f["h"])
    o = object_from_bm("oilFilter", bm, [FILTER_PAINT, STEEL, rubber], (at_g, ax_g))
    e, _, _ = piece_entry("oilFilter", o, r4(at_g), [FILTER_PAINT, STEEL, rubber], fixing="hand", drawn="body", mass=round(0.6 + 8 * f["r"] * f["h"], 2),
                          grip=r4(mul(ax_g, f["h"] * 0.6)), bolts=[], on=["engine"], under=[], open=True, addon=False)
    entries["oilFilter"] = e
    # The rear seal: at the back of the block (her design rear), round the crank, inside the bellhousing.
    gear = next((p for p in v["parts"] if p["id"] == "gearbox"), None)
    seal_r = 0.05 if spec["head_mass"] < 50 else (0.075 if spec["head_mass"] < 120 else 0.09)
    # (On the back face of her flywheel housing, the back of her whole engine: in the gearbox's bellhousing.)
    back = min(add(c["POSITION"], pivot)[2] for trs in pieces.values() for _, cs in trs for c in cs)
    seal_at = [0.0, spec["crank"], back - 0.001]
    bm = build_seal(seal_r)
    o = object_from_bm("rearSeal", bm, [STEEL, rubber], (seal_at, [0, 0, -1]))
    e, _, _ = piece_entry("rearSeal", o, r4(seal_at), [STEEL, rubber], fixing="hand", drawn="body", mass=0.3, grip=[0, 0, -0.003],
                          bolts=[], on=[], under=["gearbox"] if gear else [], open=False, addon=False)
    # (Not "on" her engine: her gearbox is under her engine, so a seal on the engine and under the gearbox
    # would hold each other in. It comes out once her gearbox is out, as in the workshop manual.)
    entries["rearSeal"] = e
    engine["mass"] = round(whole_mass - sum(entries[k]["mass"] for k in ("rockerCover", "cylinderHead", "sump")), 2)
    # In her parts list straight after her sump plug (drains.py puts it after her engine and its plugs).
    at = next(i for i, p in enumerate(v["parts"]) if p["id"] == "sumpPlug") + 1
    for pid in ("sump", "oilFilter", "rearSeal", "cylinderHead", "rockerCover"):
        v["parts"].insert(at, entries[pid])
        at += 1
    with open(vpath, "w") as fh:
        fh.write(json.dumps(v, indent=1) + "\n")
    return sources(kind, spec, entries, -back)


def sources(kind, spec, entries, back_z):
    """Where each leak starts on her (design frame), and her pieces' main boxes, for Sim/Leak/OilRuns."""
    drains = json.load(open(os.path.join(ROOT, "Data", "Fix", "drains.json")))
    boxes = dict(spec["boxes"])
    f = spec["filter"]
    ax = f["axis"]
    # The filter's own box (its can): from its seat out along its axis.
    end = add(f["at"], mul(ax, f["h"]))
    r = f["r"]
    flo = [min(f["at"][k], end[k]) - (r if ax[k] == 0 else 0) for k in range(3)]
    fhi = [max(f["at"][k], end[k]) + (r if ax[k] == 0 else 0) for k in range(3)]
    boxes["oilFilter"] = [r4(flo), r4(fhi)]
    B = spec["boxes"]
    eng = B["engine"]
    out = {"boxes": {k: [r4(a), r4(b)] for k, (a, b) in boxes.items()}, "leaks": {}}
    plug = drains[kind]["sumpPlug"]
    out["leaks"]["sumpPlug"] = {"part": "sumpPlug", "kind": "spot", "at": r4(add(plug, [0, 0.012, 0])), "r": 0.03}
    # The filter weeps at its seal, the rim against the block: its lowest point.
    seal_pt = add(f["at"], mul(ax, 0.01))
    if ax[1] == 0:
        seal_pt = add(seal_pt, [0, -r, 0])
    out["leaks"]["oilFilter"] = {"part": "oilFilter", "kind": "run", "at": r4(seal_pt), "r": 0.035}
    if spec is not WAYFARER:
        c = B["rockerCover"]
        # The cover's foot at her back corner, on the side away from her filter.
        side = c[0][0] if f["at"][0] > 0 else c[1][0]
        out["leaks"]["rockerCover"] = {"part": "rockerCover", "kind": "run", "at": r4([side, c[0][1] + 0.005, c[1][2] - 0.06]), "r": 0.03}
        h = B["cylinderHead"]
        out["leaks"]["cylinderHead"] = {"part": "cylinderHead", "kind": "band", "y": h[0][1], "parts": ["cylinderHead", "engine"],
                                        "runs": [r4([h[0][0], h[0][1], (h[0][2] * 2 + h[1][2]) / 3]), r4([h[1][0], h[0][1], (h[0][2] + 2 * h[1][2]) / 3])], "r": 0.025}
    else:
        # (The Wayfarer: her left bank's cover foot and its head's joint, on the bank's outer face.)
        out["leaks"]["rockerCover"] = {"part": "rockerCover", "kind": "run", "at": r4(_bank_pt(-1, -0.1, 0.275, _WZ1 - 0.08)), "r": 0.03}
        out["leaks"]["cylinderHead"] = {"part": "cylinderHead", "kind": "run", "at": r4(_bank_pt(-1, -0.1, 0.195, (_WZ0 + _WZ1) / 2)), "r": 0.03}
    s = B["sump"]
    out["leaks"]["sump"] = {"part": "sump", "kind": "band", "y": s[1][1], "parts": ["sump", "engine"],
                            "runs": [r4([s[0][0], s[1][1], s[1][2] - 0.05]), r4([s[1][0], s[1][1], (s[0][2] + s[1][2]) / 2]), r4([s[0][0], s[1][1], s[0][2] + 0.08])], "r": 0.02}
    seal_r = 0.05 if spec["head_mass"] < 50 else (0.075 if spec["head_mass"] < 120 else 0.09)
    out["leaks"]["rearSeal"] = {"part": "rearSeal", "kind": "run", "at": r4([0, spec["crank"] - seal_r, back_z + 0.003]), "r": 0.03}
    return out


def main(argv):
    kinds = sorted(SPEC)
    if "--kind" in argv:
        kinds = [argv[argv.index("--kind") + 1]]
    path = os.path.join(ROOT, "Data", "Leaks", "oil_sources.json")
    doc = json.load(open(path)) if os.path.exists(path) else {}
    doc["_note"] = ("Where each kind's six oil leaks start and the main box of each engine piece, in the design frame of works.json "
                    "(metres; x right, y up from the ground, -z forward). Written by Tools/vehicles/blender/engine_split.py; "
                    "read by Sim/Leak/OilRuns (Docs/OilLeaks.md).")
    for kind in kinds:
        doc[kind] = plan_kind(kind, SPEC[kind])
        print("engine_split: %s done" % kind)
    with open(path, "w") as fh:
        fh.write(json.dumps(doc, indent=1, sort_keys=True) + "\n")


if __name__ == "__main__":
    main(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:])
