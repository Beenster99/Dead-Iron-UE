"""The yard's scrap skip and Mr Hughes's skip lorry, made in Blender from a script (Docs/Scrap.md; the person,
2026-12-16: "right click on the object we wish to scrap and say scrap ... it goes into the skip as a real 3D
object ... walk up to the skip and ask for the contents to be picked up at any time").

Our own generic designs in the shape every British builder's skip and 1970s skip loader share, with no
maker's shapes or badges. Mr Hughes (the game's scrap man) has his name on both.

  scrap_skip         a 6-yard builder's skip: a tapered steel box, its long sides lightly sloped and its ends
                     steeply, a box-section rim round the top, pressed stiffeners down its sides, a band
                     across each end, two skid runners under it and four lifting trunnions on gussets.
                     Yellow outside, rusted inside, HUGHES stencilled on both long sides.
  scrap_chains       the four lifting chains hooked on the trunnions, two up to each arm's tip ring: drawn
                     with the skip while the lorry has it (Source/DeadIron/Scrap/DIScrapSkip).
  skip_lorry         the lorry less its moving parts: a flat-fronted steel cab over the engine (two-piece
                     screen, round headlamps, rectangular mirrors on arms, a roof beacon, HUGHES on the
                     roof board), the chassis, the fuel tank and battery box, the exhaust stack, the
                     runners the skip sits on, the arm towers and the stabiliser leg housings, mudguards,
                     lamps and the under-run bar.
  skip_lorry_arms    the two lifting arms and their tip cross tube, pivoting at the origin (the towers' pin),
                     pointing straight back at theta 0.
  skip_lorry_leg     one stabiliser leg's inner tube and foot pad (slides down out of its housing).
  skip_lorry_wheel   one wheel: tyre, steel rim, hub and nuts, its axle along x, its outer face +x.
  skip_lorry_barrel  a lifting ram's barrel, from its pin at the origin along +z, 145 cm.
  skip_lorry_rod     the ram's chromed rod, from its pin at the origin along +z, 145 cm.

Frames (Blender's: metres, z up). Each model's front is -y (glTF +z: Unreal's mesh +Y), as every shed prop.
The skip's middle is at the origin, its long axis along y, its bottom (the skids') at z 0. The lorry's origin
is the middle of its rear axle on the ground, its front -y. Every number that matters to the game is read
from Data/Scrap/skip.json (lengths there in cm), so the game and the models agree.

Every material slot is a key of Data/Env/TorqueShed/Props/materials.json (the shed's scanned surfaces), with
box UVs in metres. No two faces share a plane: every piece laid on another stands proud of it or into it
(checked before export: Tools/tools/toolkit.py z_fighting, and again in CI by Tools/scrap/check_scrap_models.py).

    python3 -m pip install bpy        (once: Blender as a Python module; Python 3.11 for Blender 4.x, 3.13 for 5.x)
    python3 Tools/scrap/blender_scrap.py

Writes Data/Scrap/Models/<id>.glb and Data/Scrap/Models/models.json (committed; the PC never needs Blender).
Tools/shed/ue_shed.py imports them as /Game/Shed/Props/<id>/SM_<id>.
"""
import json
import math
import os
import sys

import bpy
import bmesh  # (after bpy)
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(ROOT, "Data", "Scrap", "Models")
sys.path.insert(0, os.path.join(ROOT, "Tools", "tools"))
from toolkit import z_fighting  # noqa: E402

SPEC = json.load(open(os.path.join(ROOT, "Data", "Scrap", "skip.json")))
SK = {k: v / 100.0 if isinstance(v, (int, float)) and k not in ("mostKg",) else v for k, v in SPEC["skip"].items()}
LO = SPEC["lorry"]
CM = lambda v: v / 100.0  # noqa: E731

# The lorry's paint (Mr Hughes's own: a green cab, black chassis, yellow arms).
CAB, CHASSIS, ARMS = "paint_green", "paint_black", "paint_yellow"


# ---- the scene and its pieces -----------------------------------------------------------------------------

def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def mat(name):
    return bpy.data.materials.get(name) or bpy.data.materials.new(name)


def link(name, bm, material, smooth=False):
    me = bpy.data.meshes.new(name)
    bm.normal_update()
    bm.to_mesh(me)
    bm.free()
    me.materials.append(mat(material))
    for p in me.polygons:
        p.use_smooth = smooth
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def box(name, material, lo, hi, bevel=0.0, seg=1):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co.x = lo[0] if v.co.x < 0 else hi[0]
        v.co.y = lo[1] if v.co.y < 0 else hi[1]
        v.co.z = lo[2] if v.co.z < 0 else hi[2]
    if bevel > 0:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel, segments=seg, affect="EDGES", profile=0.5)
    return link(name, bm, material)


def hexa(name, material, pts):
    """A six-faced solid from 8 corners: bottom (x0y0, x1y0, x1y1, x0y1) then the same on top."""
    bm = bmesh.new()
    v = [bm.verts.new(p) for p in pts]
    for f in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
        bm.faces.new([v[i] for i in f])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return link(name, bm, material)


def rod(name, material, a, b, r, verts=16, r2=None, caps=True, smooth=True):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=caps, cap_tris=False, segments=verts, radius1=r, radius2=r if r2 is None else r2, depth=1.0)
    ax = Vector(b) - Vector(a)
    L = ax.length
    q = Vector((0, 0, 1)).rotation_difference(ax.normalized())
    mid = (Vector(a) + Vector(b)) / 2
    for v in bm.verts:
        v.co.z *= L
        v.co = q @ v.co + mid
    return link(name, bm, material, smooth=smooth)


def torus(name, material, centre, axis_from, R, r, segs=12, tube=6, stretch=1.0, spin=0.0):
    """A ring (a chain link with stretch > 1) of radius R, wire r, its hole's axis along axis_from (a vector),
    stretched along its own long direction, turned `spin` about that axis."""
    bm = bmesh.new()
    rows = []
    for i in range(segs):
        a = 2 * math.pi * i / segs
        row = []
        for j in range(tube):
            b = 2 * math.pi * j / tube
            rr = R + r * math.cos(b)
            row.append(bm.verts.new((rr * math.cos(a), rr * math.sin(a) * stretch, r * math.sin(b))))
        rows.append(row)
    for i in range(segs):
        for j in range(tube):
            bm.faces.new((rows[i][j], rows[i][(j + 1) % tube], rows[(i + 1) % segs][(j + 1) % tube], rows[(i + 1) % segs][j]))
    q = Vector((0, 0, 1)).rotation_difference(Vector(axis_from).normalized())
    s = Matrix.Rotation(spin, 4, "Z")
    for v in bm.verts:
        v.co = q @ (s @ v.co) + Vector(centre)
    return link(name, bm, material, smooth=True)


def loft(name, material, sections, cap_top=True, cap_bottom=True, flip=False):
    """Rectangles stacked up z, each (z, x0, x1, y0, y1): a tapered box (no rounding)."""
    bm = bmesh.new()
    rings = []
    for z, x0, x1, y0, y1 in sections:
        rings.append([bm.verts.new(p) for p in ((x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z))])
    for r0, r1 in zip(rings, rings[1:]):
        for i in range(4):
            bm.faces.new((r0[i], r0[(i + 1) % 4], r1[(i + 1) % 4], r1[i]))
    if cap_bottom:
        bm.faces.new(list(reversed(rings[0])))
    if cap_top:
        bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    if flip:
        bmesh.ops.reverse_faces(bm, faces=bm.faces)
    return link(name, bm, material)


def lathe_x(name, material, profile, segs=28, at=(0, 0, 0), smooth=True):
    """A solid of revolution about the x axis through `at`: profile [(x, r), ...] from one end to the other."""
    bm = bmesh.new()
    rings = []
    for x, r in profile:
        ring_ = []
        for i in range(segs):
            a = 2 * math.pi * i / segs
            ring_.append(bm.verts.new((at[0] + x, at[1] + r * math.cos(a), at[2] + r * math.sin(a))))
        rings.append(ring_)
    for r0, r1 in zip(rings, rings[1:]):
        for i in range(segs):
            bm.faces.new((r0[i], r0[(i + 1) % segs], r1[(i + 1) % segs], r1[i]))
    bm.faces.new(list(reversed(rings[0])))
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return link(name, bm, material, smooth=smooth)


def words(name, material, text, size, centre, normal, up=(0, 0, 1), depth=0.003, proud=0.002):
    """Raised stencil letters, `size` m high, centred on `centre`, facing `normal`, standing `proud` off the face."""
    cu = bpy.data.curves.new(name, "FONT")
    cu.body = text
    cu.size = size
    cu.align_x = "CENTER"
    cu.align_y = "CENTER"
    cu.extrude = depth / 2
    ob = bpy.data.objects.new(name, cu)
    bpy.context.scene.collection.objects.link(ob)
    bpy.context.view_layer.objects.active = ob
    for o in bpy.context.scene.objects:
        o.select_set(o is ob)
    bpy.ops.object.convert(target="MESH")
    ob = bpy.context.view_layer.objects.active
    ob.data.materials.clear()
    ob.data.materials.append(mat(material))
    n = Vector(normal).normalized()
    u = Vector(up).normalized()
    u = (u - n * u.dot(n)).normalized()
    r = u.cross(n)
    # (The text's own frame: x along the line, y up, z out of its face.)
    m = Matrix((r, u, n)).transposed().to_4x4()
    m.translation = Vector(centre) + n * (proud + depth / 2)
    ob.data.transform(m)
    return ob


def box_uvs(ob):
    """UV0 in metres, projected along each face's main axis (the scanned surfaces tile by the metre)."""
    me = ob.data
    while me.uv_layers:
        me.uv_layers.remove(me.uv_layers[0])
    layer = me.uv_layers.new(name="UVMap")
    me.uv_layers.active = layer
    uv = layer.data
    for p in me.polygons:
        n = p.normal
        ax = max(range(3), key=lambda k: abs(n[k]))
        a, b = [k for k in range(3) if k != ax]
        for li in p.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            uv[li].uv = (co[a], co[b])


def export(name, info=None):
    obs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    bad = z_fighting(obs)
    if bad:
        for a, b, area, where in bad[:60]:
            print("  z-fight: %s / %s, %.6f m2 at %s" % (a, b, area, where))
        raise SystemExit("%s: %d pairs of faces in one plane" % (name, len(bad)))
    for o in obs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = obs[0]
    bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    ob.name = name
    box_uvs(ob)
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, name + ".glb")
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_yup=True,
                              export_apply=True, export_materials="EXPORT")
    tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
    lo = [min(v.co[k] for v in ob.data.vertices) for k in range(3)]
    hi = [max(v.co[k] for v in ob.data.vertices) for k in range(3)]
    print("wrote %s (%d triangles, %s to %s m)" % (os.path.relpath(path, ROOT), tris, [round(c, 3) for c in lo], [round(c, 3) for c in hi]))
    rec = {"triangles": tris, "min_m": [round(c, 4) for c in lo], "max_m": [round(c, 4) for c in hi],
           "slots": sorted({m.name for m in ob.data.materials})}
    rec.update(info or {})
    return rec


# ---- the skip ------------------------------------------------------------------------------------------------

def skip_half(z):
    """The skip's outer half-length and half-width (m) at height z over its bottom (its shell runs from the
    skids' top to the rim)."""
    z0, z1 = SK["skids"], SK["height"]
    t = min(1.0, max(0.0, (z - z0) / (z1 - z0)))
    return (SK["baseLength"] + (SK["length"] - SK["baseLength"]) * t) / 2, (SK["baseWidth"] + (SK["width"] - SK["baseWidth"]) * t) / 2


def side_x(z):
    return skip_half(z)[1]


def end_y(z):
    return skip_half(z)[0]


def scrap_skip():
    clear()
    z0, z1, t = SK["skids"], SK["height"], 0.006
    lb, wb = skip_half(z0)
    lt, wt = skip_half(z1)
    # The shell: outside (painted) and inside (rusted), the floor plate between them.
    loft("shell", "paint_yellow", [(z0, -wb, wb, -lb, lb), (z1, -wt, wt, -lt, lt)], cap_top=False)
    loft("inside", "rust", [(z0 + t, -wb + t, wb - t, -lb + t, lb - t), (z1 - 0.002, -wt + t, wt - t, -lt + t, lt - t)], cap_top=False, flip=True)
    # (The rim closes the shell's top edge: a box section round it, the long sides over the ends at the corners.)
    rw, rh = 0.045, 0.075
    box("rim side L", "paint_yellow", (-wt - rw, -lt - rw + 0.004, z1 - rh + 0.012), (-wt + 0.012, lt + rw - 0.004, z1 + 0.012))
    box("rim side R", "paint_yellow", (wt - 0.012, -lt - rw + 0.004, z1 - rh + 0.012), (wt + rw, lt + rw - 0.004, z1 + 0.012))
    for s, nm in ((-1, "front"), (1, "back")):
        y_in, y_out = s * (lt - 0.012), s * (lt + rw)
        box("rim end " + nm, "paint_yellow", (-wt - rw + 0.006, min(y_in, y_out), z1 - rh + 0.010), (wt + rw - 0.006, max(y_in, y_out), z1 + 0.010))
    # Pressed stiffeners down each long side, on its slope.
    for s in (-1, 1):
        for y in (-1.22, -0.76, 0.76, 1.22):
            a, b = z0 + 0.02, z1 - rh + 0.004
            xa, xb = s * side_x(a), s * side_x(b)
            d = 0.028
            pts = [(xa - s * 0.004, y - 0.04, a), (xa + s * d, y - 0.04, a), (xa + s * d, y + 0.04, a), (xa - s * 0.004, y + 0.04, a),
                   (xb - s * 0.004, y - 0.04, b), (xb + s * d, y - 0.04, b), (xb + s * d, y + 0.04, b), (xb - s * 0.004, y + 0.04, b)]
            if s < 0:
                pts = [pts[1], pts[0], pts[3], pts[2], pts[5], pts[4], pts[7], pts[6]]
            hexa("stiffener %d %.2f" % (s, y), "paint_yellow", pts)
    # A band across each sloped end at half height.
    for s, nm in ((-1, "front"), (1, "back")):
        a, b = 0.55, 0.66
        ya, yb = s * end_y(a), s * end_y(b)
        d = 0.03
        pts = [(-side_x(a) + 0.01, ya - s * 0.004, a), (side_x(a) - 0.01, ya - s * 0.004, a), (side_x(a) - 0.01, ya + s * d, a), (-side_x(a) + 0.01, ya + s * d, a),
               (-side_x(b) + 0.01, yb - s * 0.004, b), (side_x(b) - 0.01, yb - s * 0.004, b), (side_x(b) - 0.01, yb + s * d, b), (-side_x(b) + 0.01, yb + s * d, b)]
        hexa("end band " + nm, "paint_yellow", pts)
    # The skids under it (into the floor plate a little).
    for s in (-1, 1):
        x = s * 0.55
        box("skid %d" % s, "paint_black", (x - 0.05, -1.22, 0.0), (x + 0.05, 1.22, z0 + 0.003))
        for y in (-1.22, 1.22):
            box("skid end %d %.0f" % (s, y), "paint_black", (x - 0.052, y - 0.01 if y > 0 else y - 0.012, 0.004), (x + 0.052, y + 0.012 if y > 0 else y + 0.01, z0 - 0.004))
    # The four lifting trunnions: a gusset on the side, the round pin out of it, a collar on its end.
    for s in (-1, 1):
        for y in (-SK["lugAlong"], SK["lugAlong"]):
            zc = SK["lugUp"]
            xs = s * side_x(zc)
            gz0, gz1 = zc - 0.13, zc + 0.11
            pts = [(xs - s * 0.004, y - 0.09, gz0), (xs + s * 0.02, y - 0.09, gz0), (xs + s * 0.02, y + 0.09, gz0), (xs - s * 0.004, y + 0.09, gz0),
                   (s * side_x(gz1) - s * 0.004, y - 0.09, gz1), (s * side_x(gz1) + s * 0.02, y - 0.09, gz1), (s * side_x(gz1) + s * 0.02, y + 0.09, gz1), (s * side_x(gz1) - s * 0.004, y + 0.09, gz1)]
            if s < 0:
                pts = [pts[1], pts[0], pts[3], pts[2], pts[5], pts[4], pts[7], pts[6]]
            hexa("gusset %d %.1f" % (s, y), "paint_yellow", pts)
            x0 = xs + s * 0.012
            x1 = s * SK["lugOut"]
            rod("trunnion %d %.1f" % (s, y), "steel_dark", (x0, y, zc), (x1, y, zc), 0.028, verts=16)
            rod("collar %d %.1f" % (s, y), "steel_dark", (x1 - s * 0.004, y, zc), (x1 + s * 0.016, y, zc), 0.045, verts=16)
    # HUGHES stencilled on both long sides, and a smaller line under it.
    slope = Vector((0.0, 0.0, 1.0))
    for s in (-1, 1):
        zc, zl = 0.78, 0.52
        n = Vector((s * (z1 - z0), 0.0, -(wt - wb))).normalized()   # (out of the sloped side)
        up = Vector((-s * (wt - wb), 0.0, z1 - z0)).normalized()
        words("hughes %d" % s, "paint_black", "HUGHES", 0.26, (s * side_x(zc), 0.0, zc), n, up, depth=0.003, proud=0.0025)
        words("line %d" % s, "paint_black", "SCRAP METAL  -  CARRADALE 214", 0.058, (s * side_x(zl), 0.0, zl), n, up, depth=0.002, proud=0.0025)
    _ = slope
    return export("scrap_skip", {"kind": "skip"})


def tip_in_skip(side):
    """Where an arm's tip ring is while the lorry has the skip, in the skip's frame (m): over its middle along,
    out at armSide, chainDrop over the lugs."""
    return Vector((side * CM(LO["armSide"]), 0.0, SK["lugUp"] + CM(LO["chainDrop"])))


def chain(name, a, b, pitch=0.072, r=0.011):
    """A chain of links from a to b: each link a stretched ring, every other one turned a quarter."""
    a, b = Vector(a), Vector(b)
    d = b - a
    n = max(2, int(d.length / pitch))
    for k in range(n):
        c = a + d * ((k + 0.5) / n)
        torus("%s %d" % (name, k), "steel_dark", c, d, 0.022, r, segs=10, tube=5, stretch=1.0 + (pitch / 0.044 - 1.0) * 0.85,
              spin=0.0)
        ob = bpy.context.scene.objects["%s %d" % (name, k)]
        if k % 2:
            # Turn the link a quarter about the chain.
            q = Matrix.Rotation(math.pi / 2, 4, d.normalized())
            m = Matrix.Translation(c) @ q @ Matrix.Translation(-c)
            ob.data.transform(m)


def scrap_chains():
    """The four lifting chains, hooked on the trunnions, two up to each tip's ring: the skip's frame."""
    clear()
    for s in (-1, 1):
        tip = tip_in_skip(s)
        torus("ring %d" % s, "steel", tip, Vector((0, 1, 0)), 0.06, 0.014, segs=18, tube=6)
        for y in (-SK["lugAlong"], SK["lugAlong"]):
            lug = Vector((s * (SK["lugOut"] - 0.04), y, SK["lugUp"] + 0.03))
            top = tip + Vector((0, 0.04 if y > 0 else -0.04, -0.06))
            chain("chain %d %.1f" % (s, y), top, lug + Vector((0, 0, 0.06)))
            # The hook over the trunnion: a bent bar (three short rods) round the pin.
            h0 = lug + Vector((0, 0, 0.06))
            rod("hook %d %.1f a" % (s, y), "steel", h0, h0 + Vector((s * 0.03, 0, -0.035)), 0.012, verts=8)
            rod("hook %d %.1f b" % (s, y), "steel", h0 + Vector((s * 0.03, 0, -0.035)), h0 + Vector((s * 0.026, 0, -0.095)), 0.012, verts=8)
    return export("scrap_chains", {"kind": "chains", "tip_m": [round(c, 4) for c in tip_in_skip(1)]})


# ---- the lorry ---------------------------------------------------------------------------------------------
# Lorry numbers (m, the lorry's own frame: forward is -y here, so a point `f` m ahead of the rear axle is y = -f).

def F(f):
    return -CM(f) if not isinstance(f, float) else -f


def skip_lorry():
    clear()
    fa, wr, tr, W = CM(LO["frontAxle"]), CM(LO["wheelR"]), CM(LO["track"]) / 2, CM(LO["width"]) / 2
    front, rear, cab_back = CM(LO["front"]), CM(LO["rear"]), CM(LO["cabBack"])
    piv_f, piv_z = CM(LO["pivot"][0]), CM(LO["pivot"][1])
    bed, bed_rear = CM(LO["bedTop"]), CM(LO["bedRear"])
    # The chassis: two rails from behind the rear axle to under the cab's front, crossmembers between them.
    rail_lo, rail_hi = 0.66, 0.92
    for s in (-1, 1):
        box("rail %d" % s, CHASSIS, (s * 0.42 - 0.04, -(front - 0.35), rail_lo), (s * 0.42 + 0.04, -(rear + 0.05), rail_hi))
    for f in (-0.55, 0.6, 1.6, 2.6, 3.4, 4.2):   # (and the tower beam at the back)
        box("cross %.2f" % f, CHASSIS, (-0.379, -f - 0.04, rail_lo + 0.03), (0.379, -f + 0.04, rail_hi - 0.03))
    # The runners the skip sits on, over the rails (its skids land on them), and the guides at their ends.
    for s in (-1, 1):
        box("runner %d" % s, "steel_dark", (s * 0.55 - 0.07, -(cab_back - 0.12), rail_hi - 0.005), (s * 0.55 + 0.07, -bed_rear, bed))
        box("runner foot %d" % s, CHASSIS, (s * 0.55 - 0.09 if s > 0 else -0.64, -(cab_back - 0.14), rail_hi - 0.02), (0.64 if s > 0 else s * 0.55 + 0.09, -(cab_back - 0.2), rail_hi + 0.06))
        box("guide %d" % s, "steel_dark", (s * 0.70 - 0.03, -(cab_back - 0.12), bed - 0.08), (s * 0.70 + 0.03, -(cab_back - 0.3), bed + 0.22))
    for s in (-1, 1):
        box("brace %d" % s, CHASSIS, (s * 0.42 - 0.036 if s > 0 else s * 0.62, -(bed_rear - 0.05), rail_lo + 0.04), (s * 0.62 if s > 0 else s * 0.42 + 0.036, -(bed_rear + 0.05), bed - 0.02))
    # The arm towers at the back: a post each side up to the pivot pin, a cross beam low between them. (The pivot
    # is CM(pivot x) along the lorry, + forward: in Blender, whose front is -y, that is y = -piv_f, behind the axle.)
    pv = -piv_f
    for s in (-1, 1):
        x0, x1 = s * 0.88, s * 1.02
        lo_, hi_ = (min(x0, x1), max(x0, x1))
        pts = [(lo_, pv - 0.3, rail_lo), (hi_, pv - 0.3, rail_lo), (hi_, pv + 0.13, rail_lo), (lo_, pv + 0.13, rail_lo),
               (lo_, pv - 0.11, piv_z + 0.08), (hi_, pv - 0.11, piv_z + 0.08), (hi_, pv + 0.11, piv_z + 0.08), (lo_, pv + 0.11, piv_z + 0.08)]
        hexa("tower %d" % s, ARMS, pts)
        rod("pin boss %d" % s, "steel_dark", (s * 0.86, pv, piv_z), (s * 1.045, pv, piv_z), 0.07, verts=20)
        box("tower foot %d" % s, CHASSIS, (min(s * 0.455, s * 0.9), pv - 0.33, rail_lo - 0.02), (max(s * 0.455, s * 0.9), pv + 0.125, rail_lo + 0.06))
    box("tower beam", ARMS, (-0.879, pv - 0.06, rail_lo + 0.03), (0.879, pv + 0.06, rail_hi - 0.03))
    # The stabiliser legs' housings at the back corners, and the rear lamps and under-run bar.
    legf = CM(LO["legX"])
    for s in (-1, 1):
        box("leg housing %d" % s, CHASSIS, (s * 1.02 - 0.075, -legf - 0.075, 0.52), (s * 1.02 + 0.075, -legf + 0.075, 1.02))
        box("leg bracket %d" % s, CHASSIS, (min(s * 0.42, s * 0.95), -legf - 0.045, 0.86), (max(s * 0.42, s * 0.95), -legf + 0.045, 0.95))
        box("lamp bar %d" % s, CHASSIS, (min(s * 0.46, s * 0.9), -(rear - 0.02), 0.62), (max(s * 0.46, s * 0.9), -rear, 0.74))
        box("tail lamp %d" % s, "red_lens", (s * 0.72 - 0.08, -rear - 0.003, 0.64), (s * 0.72 + 0.08, -rear + 0.025, 0.72), bevel=0.006)
        box("indicator r %d" % s, "amber_lens", (s * 0.84 - 0.035, -rear - 0.003, 0.645), (s * 0.84 + 0.035, -rear + 0.025, 0.715), bevel=0.006)
    box("underrun", CHASSIS, (-0.95, -rear - 0.06, 0.42), (0.95, -rear + 0.04, 0.52))
    for s in (-1, 1):
        box("underrun leg %d" % s, CHASSIS, (s * 0.42 - 0.03, -rear - 0.03, 0.5), (s * 0.42 + 0.03, -rear + 0.01, rail_lo + 0.01))
    box("plate", "label_yellow", (-0.26, -rear - 0.012, 0.53), (0.26, -rear + 0.002, 0.63))
    # Mudguards over the rear twins and the front wheels.
    for s in (-1, 1):
        x0, x1 = s * (tr - 0.32), s * (tr + 0.22)
        lo_, hi_ = min(x0, x1), max(x0, x1)
        box("rear guard top %d" % s, CHASSIS, (lo_, -0.62, wr * 2 + 0.06), (hi_, 0.62, wr * 2 + 0.09))
        for y in (-0.62, 0.62):
            gl, gh = lo_ + 0.003, hi_ - 0.003   # (inside the top's sides, not in their planes)
            pts = [(gl, y - 0.015, wr * 2 + 0.061), (gh, y - 0.015, wr * 2 + 0.061), (gh, y + 0.015, wr * 2 + 0.061), (gl, y + 0.015, wr * 2 + 0.061),
                   (gl, y * 1.12 - 0.015, wr + 0.15), (gh, y * 1.12 - 0.015, wr + 0.15), (gh, y * 1.12 + 0.015, wr + 0.15), (gl, y * 1.12 + 0.015, wr + 0.15)]
            hexa("rear guard %d %.1f" % (s, y), CHASSIS, pts)
        box("guard stay %d" % s, CHASSIS, (min(s * 0.455, s * (tr - 0.32)), -0.03, rail_lo + 0.05), (max(s * 0.455, s * (tr - 0.32)), 0.03, wr * 2 + 0.065))
    # The fuel tank on the left rail, the battery box on the right, the exhaust stack behind the cab.
    lathe_x("fuel tank", "steel", [(0.0, 0.0), (0.0, 0.25), (0.01, 0.27), (0.69, 0.27), (0.7, 0.25), (0.7, 0.0)], segs=28, at=(-1.17, -(cab_back - 1.4), 0.68))
    rod("tank cap", "steel_dark", (-0.82, -(cab_back - 1.15), 0.68 + 0.262), (-0.82, -(cab_back - 1.15), 0.68 + 0.30), 0.04, verts=12)
    for f in (cab_back - 1.6, cab_back - 2.1):
        box("tank strap %.1f" % f, CHASSIS, (-1.18, -f - 0.02, 0.405), (-0.462, -f + 0.02, 0.418))
    box("battery box", CHASSIS, (0.47, -(cab_back - 1.1), 0.44), (1.08, -(cab_back - 1.75), 0.86), bevel=0.01)
    box("battery lid", "steel_dark", (0.462, -(cab_back - 1.08), 0.84), (1.088, -(cab_back - 1.77), 0.875))
    ex_y = -(cab_back + 0.12)
    rod("exhaust", "steel_dark", (0.8, ex_y, 0.6), (0.8, ex_y, 3.15), 0.055, verts=14)
    rod("exhaust guard", "steel", (0.8, ex_y, 1.9), (0.8, ex_y, 2.6), 0.075, verts=16, caps=False)
    rod("exhaust cap", "steel_dark", (0.8, ex_y, 3.15), (0.8, ex_y - 0.02, 3.2), 0.06, verts=14)
    # The cab: a flat-fronted steel box over the engine, its front's top edge rounded off.
    cz0, cz1 = 1.02, 2.92
    cf, cb = -front, -cab_back
    bm = bmesh.new()
    prof = [(cf + 0.06, cz0), (cf, cz0 + 0.1), (cf, cz1 - 0.28), (cf + 0.05, cz1 - 0.1), (cf + 0.16, cz1), (cb, cz1), (cb, cz0)]
    rows = []
    for x in (-W + 0.04, W - 0.04):
        rows.append([bm.verts.new((x, y, z)) for y, z in prof])
    n = len(prof)
    for i in range(n):
        bm.faces.new((rows[0][i], rows[0][(i + 1) % n], rows[1][(i + 1) % n], rows[1][i]))
    bm.faces.new(list(reversed(rows[0])))
    bm.faces.new(rows[1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    link("cab", bm, CAB)
    # The screen: two panes, framed, set back into the front; a centre pillar between them.
    gz0, gz1 = 1.98, cz1 - 0.34
    for s in (-1, 1):
        x0, x1 = s * 0.06, s * (W - 0.16)
        box("screen %d" % s, "glass_dirty", (min(x0, x1), cf - 0.004, gz0), (max(x0, x1), cf + 0.02, gz1))
        box("screen rubber %d" % s, "rubber", (min(x0, x1) - 0.02, cf - 0.012, gz0 - 0.02), (max(x0, x1) + 0.02, cf - 0.002, gz0 + 0.008))
        box("screen rubber top %d" % s, "rubber", (min(x0, x1) - 0.02, cf - 0.012, gz1 - 0.008), (max(x0, x1) + 0.02, cf - 0.002, gz1 + 0.02))
        rod("wiper %d" % s, "steel_dark", (s * 0.45, cf - 0.025, gz0 + 0.04), (s * 0.14, cf - 0.025, gz0 + 0.45), 0.008, verts=6)
    box("pillar", CAB, (-0.065, cf - 0.014, gz0 - 0.01), (0.065, cf + 0.01, gz1 + 0.01))
    # The doors' windows and outlines, handles, the steps under them.
    for s in (-1, 1):
        xo = s * (W - 0.04)
        xi = xo + s * 0.004
        box("side window %d" % s, "glass_dirty", (min(xo - s * 0.01, xi), cf + 0.35, 1.95), (max(xo - s * 0.01, xi), cb - 0.25, gz1 + 0.02))
        box("door seam f %d" % s, "rubber", (min(xo - s * 0.003, xi + s * 0.002), cf + 0.2, 1.08), (max(xo - s * 0.003, xi + s * 0.002), cf + 0.215, cz1 - 0.2))
        box("door seam b %d" % s, "rubber", (min(xo - s * 0.003, xi + s * 0.002), cb - 0.12, 1.08), (max(xo - s * 0.003, xi + s * 0.002), cb - 0.105, cz1 - 0.2))
        box("handle %d" % s, "steel", (min(xo - s * 0.003, xo + s * 0.035), cb - 0.36, 1.78), (max(xo - s * 0.003, xo + s * 0.035), cb - 0.22, 1.81))
        for k, z in enumerate((0.42, 0.78)):
            box("step %d %d" % (s, k), "steel_dark", (min(s * (W - 0.33), s * (W - 0.01)), cf + 0.28, z), (max(s * (W - 0.33), s * (W - 0.01)), cf + 0.62, z + 0.04))
        box("step hanger %d" % s, CHASSIS, (min(s * (W - 0.32), s * (W - 0.29)), cf + 0.4, 0.43), (max(s * (W - 0.32), s * (W - 0.29)), cf + 0.5, 1.03))
        # The mirror: a rectangular glass in a black case on a tube arm from the door's front edge.
        mx = s * (W + 0.30)
        rod("mirror arm a %d" % s, "steel_dark", (s * (W - 0.02), cf + 0.24, 2.4), (mx, cf + 0.12, 2.4), 0.012, verts=8)
        rod("mirror arm b %d" % s, "steel_dark", (s * (W - 0.02), cf + 0.24, 1.75), (mx, cf + 0.12, 2.12), 0.012, verts=8)
        box("mirror case %d" % s, "plastic_black", (mx - 0.11, cf + 0.08, 2.05), (mx + 0.11, cf + 0.13, 2.47), bevel=0.012)
        box("mirror glass %d" % s, "chrome", (mx - 0.095, cf + 0.127, 2.065), (mx + 0.095, cf + 0.137, 2.455))
    # The front: grille slats, round headlamps in the bumper's ends, sidelights, the bumper, the badge panel.
    for k in range(6):
        z = 1.18 + k * 0.1
        box("grille slat %d" % k, CHASSIS, (-0.62, cf - 0.025, z), (0.62, cf + 0.01, z + 0.05))
    box("grille surround", "steel", (-0.67, cf - 0.012, 1.12), (0.67, cf - 0.004, 1.79))
    box("bumper", CHASSIS, (-W + 0.02, cf - 0.14, 0.58), (W - 0.02, cf + 0.02, 0.88))
    box("bumper top", "steel_dark", (-W + 0.025, cf - 0.135, 0.875), (W - 0.025, cf + 0.015, 0.89))
    for s in (-1, 1):
        x = s * (W - 0.3)
        rod("headlamp rim %d" % s, "chrome", (x, cf - 0.137, 0.73), (x, cf - 0.18, 0.73), 0.115, verts=24)
        rod("headlamp %d" % s, "lamp_lens", (x, cf - 0.178, 0.73), (x, cf - 0.19, 0.73), 0.095, verts=24)
        box("sidelight %d" % s, "amber_lens", (s * (W - 0.12) - 0.05, cf - 0.145, 0.66), (s * (W - 0.12) + 0.05, cf - 0.125, 0.8), bevel=0.006)
        box("cab lamp %d" % s, "amber_lens", (s * (W - 0.12) - 0.06, cf - 0.02, cz1 - 0.2), (s * (W - 0.12) + 0.06, cf + 0.002, cz1 - 0.14), bevel=0.005)
    box("tow eye", "steel_dark", (-0.06, cf - 0.2, 0.62), (0.06, cf - 0.138, 0.7))
    # The roof: Mr Hughes's name board, the amber beacon.
    box("roof board", CAB, (-0.8, cf + 0.1, cz1 - 0.004), (0.8, cf + 0.14, cz1 + 0.26))
    box("roof board stays", CHASSIS, (-0.7, cf + 0.137, cz1 - 0.002), (0.7, cf + 0.4, cz1 + 0.03))
    words("roof name", "paint_white", "HUGHES  SCRAP", 0.15, (0.0, cf + 0.1, cz1 + 0.13), (0, -1, 0), (0, 0, 1), depth=0.003, proud=0.002)
    rod("beacon base", "plastic_black", (0.0, cb + 0.35, cz1 - 0.004), (0.0, cb + 0.35, cz1 + 0.05), 0.09, verts=16)
    rod("beacon", "amber_lens", (0.0, cb + 0.35, cz1 + 0.047), (0.0, cb + 0.35, cz1 + 0.21), 0.075, verts=16)
    for s in (-1, 1):
        words("door name %d" % s, "paint_white", "R. HUGHES & SON", 0.075, (s * (W - 0.04), (cf + cb) / 2 + 0.1, 1.5), (s, 0, 0), (0, 0, 1), depth=0.002, proud=0.002)
        words("door line %d" % s, "paint_white", "SCRAP METAL  -  CARRADALE 214", 0.045, (s * (W - 0.04), (cf + cb) / 2 + 0.1, 1.38), (s, 0, 0), (0, 0, 1), depth=0.002, proud=0.002)
    # The front mudguards (the cab is over the wheels: their arches under it) and the front axle beam.
    for s in (-1, 1):
        x0, x1 = s * (tr - 0.2), s * (tr + 0.2)
        box("front arch %d" % s, CHASSIS, (min(x0, x1), -fa - 0.62, cz0 - 0.03), (max(x0, x1), -fa + 0.62, cz0 + 0.002))
    box("front axle", CHASSIS, (-tr + 0.15, -fa - 0.06, wr - 0.06), (tr - 0.15, -fa + 0.06, wr + 0.06))
    box("rear axle", CHASSIS, (-tr + 0.2, -0.09, wr - 0.09), (tr - 0.2, 0.09, wr + 0.09))
    lathe_x("diff", CHASSIS, [(0.0, 0.0), (0.0, 0.15), (0.06, 0.22), (0.3, 0.22), (0.36, 0.15), (0.36, 0.0)], segs=20, at=(-0.18, 0.0, wr))
    for s in (-1, 1):
        for f, y_ in ((fa, 0.75), (0.0, 0.7)):
            box("spring %d %.1f" % (s, f), "steel_dark", (s * 0.42 - 0.035, -f - y_, wr + 0.1), (s * 0.42 + 0.035, -f + y_, rail_lo + 0.006))
    # The rams' anchors on the chassis (the barrel pivots on them).
    ra_f, ra_z = CM(LO["ramAnchor"][0]), CM(LO["ramAnchor"][1])
    for s in (-1, 1):
        box("ram anchor %d" % s, ARMS, (min(s * 0.462, s * 1.0), -ra_f - 0.1, rail_lo + 0.004), (max(s * 0.462, s * 1.0), -ra_f + 0.1, ra_z + 0.06))
    return export("skip_lorry", {"kind": "lorry"})


def skip_lorry_arms():
    """The two arms and the cross tube at their tips, pivoting at the origin: pointing straight back (+y here,
    the lorry's front being -y) at theta 0."""
    clear()
    L, side = CM(LO["arm"]), CM(LO["armSide"])
    for s in (-1, 1):
        x0, x1 = s * (side - 0.06), s * (side + 0.06)
        lo_, hi_ = min(x0, x1), max(x0, x1)
        # A tapered box beam, deep at the pivot, slimmer at the tip; a boss round the pin.
        pts = [(lo_, -0.02, -0.14), (hi_, -0.02, -0.14), (hi_, L - 0.05, -0.07), (lo_, L - 0.05, -0.07),
               (lo_, -0.02, 0.14), (hi_, -0.02, 0.14), (hi_, L - 0.05, 0.07), (lo_, L - 0.05, 0.07)]
        hexa("arm %d" % s, ARMS, [pts[0], pts[1], pts[2], pts[3], pts[4], pts[5], pts[6], pts[7]])
        rod("arm boss %d" % s, ARMS, (s * (side - 0.07), 0.0, 0.0), (s * (side + 0.07), 0.0, 0.0), 0.15, verts=24)
        rod("arm pin %d" % s, "steel", (s * (side + 0.069), 0.0, 0.0), (s * (side + 0.1), 0.0, 0.0), 0.05, verts=16)
        # The ram's lug on the arm's underside, where the ram's rod pins on.
        ro = CM(LO["ramOnArm"])
        box("ram lug %d" % s, ARMS, (lo_ - 0.01 if s < 0 else lo_ - 0.06, ro - 0.09, -0.24), (hi_ + 0.06 if s < 0 else hi_ + 0.01, ro + 0.09, -0.08))
        # The tip: a boss with the chain ring's shackle hanging under it.
        rod("tip boss %d" % s, ARMS, (s * (side - 0.07), L, 0.0), (s * (side + 0.07), L, 0.0), 0.09, verts=20)
        rod("shackle %d" % s, "steel", (s * side, L, -0.085), (s * side, L, -0.16), 0.016, verts=8)
    rod("tip tube", ARMS, (-(side - 0.069), L, 0.0), (side - 0.069, L, 0.0), 0.06, verts=20)
    rod("mid tube", ARMS, (-(side - 0.059), L * 0.45, 0.0), (side - 0.059, L * 0.45, 0.0), 0.05, verts=16)
    return export("skip_lorry_arms", {"kind": "arms"})


def skip_lorry_leg():
    clear()
    box("leg", "steel_dark", (-0.06, -0.06, 0.04), (0.06, 0.06, 0.62))
    box("foot", CHASSIS, (-0.16, -0.16, 0.0), (0.16, 0.16, 0.045), bevel=0.008)
    return export("skip_lorry_leg", {"kind": "leg"})


def skip_lorry_wheel():
    """One wheel: tyre with tread blocks, steel disc rim with its holes, hub and ten nuts; axle along x, its
    outer face +x, the middle at the origin."""
    clear()
    R, w = CM(LO["wheelR"]), 0.26
    lathe_x("tyre", "rubber", [(-w / 2, 0.29), (-w / 2, 0.44), (-w / 2 + 0.02, 0.48), (-w / 2 + 0.05, R - 0.012), (w / 2 - 0.05, R - 0.012),
                                (w / 2 - 0.02, 0.48), (w / 2, 0.44), (w / 2, 0.29)], segs=40)
    for k in range(24):
        a = 2 * math.pi * (k + 0.5) / 24
        c, s_ = math.cos(a), math.sin(a)
        for side in (-1, 1):
            x0 = side * 0.015
            x1 = side * (w / 2 - 0.035)
            r0, r1 = R - 0.016, R + 0.004
            t = 0.045
            pts = []
            for rr in (r0, r1):
                for xx in (min(x0, x1), max(x0, x1)):
                    pass
            bm = bmesh.new()
            vs = []
            for rr in (r0, r1):
                for xx in (min(x0, x1), max(x0, x1)):
                    for dt in (-t, t):
                        aa = a + dt / R + side * 0.06
                        vs.append(bm.verts.new((xx, rr * math.cos(aa), rr * math.sin(aa))))
            # (0..7: r0 xlo -t +t, r0 xhi -t +t, r1 xlo -t +t, r1 xhi -t +t)
            for f in ((0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)):
                bm.faces.new([vs[i] for i in f])
            bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
            link("tread %d %d" % (k, side), bm, "rubber")
            _ = (c, s_, pts)
    lathe_x("rim", "paint_grey", [(-w / 2 + 0.01, 0.0), (-w / 2 + 0.01, 0.3), (w / 2 - 0.01, 0.3), (w / 2 - 0.01, 0.0)], segs=40)
    lathe_x("disc", "paint_grey", [(w / 2 - 0.012, 0.0), (w / 2 - 0.012, 0.27), (w / 2 + 0.012, 0.25), (w / 2 + 0.012, 0.0)], segs=40)
    lathe_x("hub", "steel_dark", [(w / 2 + 0.011, 0.0), (w / 2 + 0.011, 0.13), (w / 2 + 0.07, 0.11), (w / 2 + 0.11, 0.06), (w / 2 + 0.11, 0.0)], segs=24)
    for k in range(10):
        a = 2 * math.pi * k / 10
        rod("nut %d" % k, "steel", (w / 2 + 0.011, 0.17 * math.cos(a), 0.17 * math.sin(a)), (w / 2 + 0.045, 0.17 * math.cos(a), 0.17 * math.sin(a)), 0.018, verts=6, smooth=False)
    for k in range(8):
        a = 2 * math.pi * (k + 0.5) / 8
        rod("vent %d" % k, "rust", (w / 2 + 0.0115, 0.225 * math.cos(a), 0.225 * math.sin(a)), (w / 2 + 0.0125, 0.225 * math.cos(a), 0.225 * math.sin(a)), 0.03, verts=12)
    return export("skip_lorry_wheel", {"kind": "wheel", "radius_m": R, "width_m": w})


def ram_part(name, r, material, extra):
    clear()
    L = 1.45
    rod(name, material, (0, 0, 0.06), (0, 0, L), r, verts=20)
    rod(name + " eye", "steel_dark", (-0.045, 0, 0), (0.045, 0, 0), 0.06, verts=16)
    rod(name + " neck", material, (0, 0, 0.0), (0, 0, 0.07), r * 0.7, verts=12)
    extra(L)
    return export(name, {"kind": "ram", "length_m": L})


def skip_lorry_barrel():
    def extra(L):
        rod("gland", "steel_dark", (0, 0, L - 0.002), (0, 0, L + 0.04), 0.07, verts=20)
        rod("port", "steel", (0.07, 0, 0.25), (0.11, 0, 0.25), 0.015, verts=8)
    return ram_part("skip_lorry_barrel", 0.065, ARMS, extra)


def skip_lorry_rod():
    def extra(L):
        pass
    return ram_part("skip_lorry_rod", 0.035, "chrome", extra)


MODELS = {
    "scrap_skip": scrap_skip,
    "scrap_chains": scrap_chains,
    "skip_lorry": skip_lorry,
    "skip_lorry_arms": skip_lorry_arms,
    "skip_lorry_leg": skip_lorry_leg,
    "skip_lorry_wheel": skip_lorry_wheel,
    "skip_lorry_barrel": skip_lorry_barrel,
    "skip_lorry_rod": skip_lorry_rod,
}


def main():
    want = [a for a in sys.argv[1:] if not a.startswith("-")] or list(MODELS)
    recs = {}
    mpath = os.path.join(OUT, "models.json")
    if os.path.exists(mpath):
        recs = json.load(open(mpath)).get("models", {})
    for name in want:
        recs[name] = MODELS[name]()
    json.dump({"about": "Made by Tools/scrap/blender_scrap.py: each model's triangles, bounds (m, Blender's frame: z up, front -y) and slots.",
               "models": recs}, open(mpath, "w"), indent=1, sort_keys=True)


if __name__ == "__main__":
    main()
