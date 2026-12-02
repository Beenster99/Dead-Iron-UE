"""Shared pieces for Tools/tools/blender_hand_tools.py: mesh builders, procedural PBR materials,
baking them into one texture set per tool, LODs, glTF export and preview renders.

Units are metres in Blender's own frame (z up). Every tool is modelled with its origin where the
hand holds it (the grip), its working end towards +x and its top towards +z.
"""
import math
import os

import bpy
import bmesh  # (after bpy: bpy provides it)
from mathutils import Matrix, Vector

# ---------------------------------------------------------------------------------------------
# Scene

def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.unit_settings.system = "METRIC"
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    return sc


def link(ob):
    bpy.context.scene.collection.objects.link(ob)
    return ob


def obj_from_bm(name, bm, mat=None, smooth_deg=None):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = link(bpy.data.objects.new(name, me))
    if mat is not None:
        me.materials.append(mat)
    if smooth_deg is not None:
        smooth_by_angle(ob, smooth_deg)
    return ob


def smooth_by_angle(ob, deg=35.0):
    """Smooth faces, sharp edges where neighbouring faces meet at more than deg."""
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    lim = math.radians(deg)
    for f in bm.faces:
        f.smooth = True
    for e in bm.edges:
        if len(e.link_faces) == 2:
            e.smooth = e.calc_face_angle(0.0) < lim
        else:
            e.smooth = False
    bm.to_mesh(me)
    bm.free()
    return ob


def flat(ob):
    for p in ob.data.polygons:
        p.use_smooth = False
    return ob


def bake_mods(ob):
    """Apply every modifier on ob (through the evaluated mesh: no operators, no context)."""
    if not ob.modifiers:
        return ob
    bpy.context.view_layer.update()
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(ob.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
    old = ob.data
    ob.modifiers.clear()
    ob.data = me
    bpy.data.meshes.remove(old)
    return ob


def bevel(ob, width, segments=2, angle=40.0, harden=False, clamp=True):
    m = ob.modifiers.new("bevel", "BEVEL")
    m.width = width
    m.segments = segments
    m.limit_method = "ANGLE"
    m.angle_limit = math.radians(angle)
    m.use_clamp_overlap = clamp
    m.harden_normals = harden
    m.profile = 0.5
    return ob


def boolean(ob, cutter, op="DIFFERENCE", apply=True, keep=False):
    m = ob.modifiers.new("bool", "BOOLEAN")
    m.operation = op
    m.solver = "EXACT"
    m.object = cutter
    if apply:
        bake_mods(ob)
        if not keep:
            bpy.data.objects.remove(cutter)
    return ob


def place(ob, loc=(0, 0, 0), rot=(0, 0, 0), scale=None):
    """Bake a transform into the mesh (rot: degrees, XYZ Euler)."""
    m = Matrix.Translation(Vector(loc)) @ Matrix.LocRotScale(None, _euler(rot), None)
    if scale is not None:
        m = m @ Matrix.Diagonal((scale[0], scale[1], scale[2], 1.0))
    ob.data.transform(m)
    ob.data.update()
    return ob


def _euler(rot):
    from mathutils import Euler
    return Euler([math.radians(a) for a in rot], "XYZ").to_quaternion()


def transform_obj(ob, m):
    ob.data.transform(m)
    ob.data.update()
    return ob


def set_mat(ob, mat):
    ob.data.materials.clear()
    ob.data.materials.append(mat)
    for p in ob.data.polygons:
        p.material_index = 0
    return ob


def add_mat(ob, mat):
    """Index of mat in ob's slots (added if needed)."""
    for i, m in enumerate(ob.data.materials):
        if m == mat:
            return i
    ob.data.materials.append(mat)
    return len(ob.data.materials) - 1


def paint_faces(ob, mat, test):
    """Give the faces whose centre passes test(centre) material mat."""
    i = add_mat(ob, mat)
    for p in ob.data.polygons:
        if test(p.center):
            p.material_index = i
    return ob


def z_fighting(objs, tol=2e-5, min_area=2e-7):
    """Faces of different pieces that lie in one plane and overlap: they would flicker (z-fight).
    Returns [(piece a, piece b, area m2, where)]. Checked on the pieces before they are joined."""
    from collections import defaultdict
    bucket = defaultdict(list)
    for oi, o in enumerate(objs):
        bake_mods(o)
        me = o.data
        mw = o.matrix_world
        for p in me.polygons:
            if p.area < min_area:
                continue
            n = (mw.to_3x3() @ p.normal).normalized()
            vs = [mw @ me.vertices[v].co for v in p.vertices]
            c = sum(vs, Vector()) / len(vs)
            # One key per plane, either facing: the unit normal made positive on its first non-zero axis.
            k = n.copy()
            for i in range(3):
                if abs(k[i]) > 1e-6:
                    if k[i] < 0:
                        k = -k
                    break
            dd = k.dot(c)
            key = (round(k.x, 3), round(k.y, 3), round(k.z, 3), round(dd / tol))
            bucket[key].append((oi, n, vs, c, p.area))
    found = []
    for key, faces in bucket.items():
        if len({f[0] for f in faces}) < 2:
            continue
        for i, a in enumerate(faces):
            for b in faces[i + 1:]:
                if a[0] == b[0]:
                    continue
                if _inside(b[3], a[2], a[1]) or _inside(a[3], b[2], b[1]):
                    found.append((objs[a[0]].name, objs[b[0]].name, min(a[4], b[4]), tuple(round(x, 4) for x in a[3])))
    return found


def _inside(pt, poly, n):
    """pt inside the convex-ish polygon poly (in its plane), with a 0.05 mm margin."""
    m = len(poly)
    sign = 0
    for i in range(m):
        e = poly[(i + 1) % m] - poly[i]
        c = e.cross(pt - poly[i]).dot(n)
        if abs(c) < 5e-5 * e.length:
            continue
        s = 1 if c > 0 else -1
        if sign == 0:
            sign = s
        elif s != sign:
            return False
    return sign != 0


def join(objs, name):
    """Join objects into one mesh (their materials kept as slots)."""
    objs = [o for o in objs if o is not None]
    bm = bmesh.new()
    mats = []
    for o in objs:
        bake_mods(o)
        me = o.data.copy()
        me.transform(o.matrix_world)
        remap = []
        for m in me.materials:
            if m not in mats:
                mats.append(m)
            remap.append(mats.index(m))
        if not remap:
            remap = [0]
        for p in me.polygons:
            p.material_index = remap[p.material_index] if p.material_index < len(remap) else 0
        bm.from_mesh(me)
        bpy.data.meshes.remove(me)
    for o in objs:
        bpy.data.objects.remove(o)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for m in mats:
        me.materials.append(m)
    return link(bpy.data.objects.new(name, me))


# ---------------------------------------------------------------------------------------------
# Mesh builders (each returns an object)

def lathe(name, profile, segs=32, mat=None, axis="Z", rfunc=None, smooth=35.0, cap=True):
    """A turned solid. profile: [(r, h), ...] from one end to the other along the axis. A point with
    r == 0 closes the end to a pole; otherwise cap closes open ends with an n-gon. rfunc(theta, h, r)
    may return a new radius (flutes, knurls, ribs)."""
    bm = bmesh.new()
    rings = []
    for (r, h) in profile:
        if r <= 1e-7:
            rings.append([bm.verts.new((0.0, 0.0, h))])
            continue
        ring = []
        for k in range(segs):
            t = 2 * math.pi * k / segs
            rr = rfunc(t, h, r) if rfunc else r
            ring.append(bm.verts.new((rr * math.cos(t), rr * math.sin(t), h)))
        rings.append(ring)
    for a, b in zip(rings, rings[1:]):
        if len(a) == 1 and len(b) == 1:
            continue
        if len(a) == 1:
            for k in range(segs):
                bm.faces.new((a[0], b[(k + 1) % segs], b[k]))
        elif len(b) == 1:
            for k in range(segs):
                bm.faces.new((a[k], a[(k + 1) % segs], b[0]))
        else:
            for k in range(segs):
                bm.faces.new((a[k], a[(k + 1) % segs], b[(k + 1) % segs], b[k]))
    if cap:
        if len(rings[0]) > 1:
            bm.faces.new(list(reversed(rings[0])))
        if len(rings[-1]) > 1:
            bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    ob = obj_from_bm(name, bm, mat)
    if axis == "X":
        place(ob, rot=(0, 90, 0))
    elif axis == "Y":
        place(ob, rot=(-90, 0, 0))
    if smooth is not None:
        smooth_by_angle(ob, smooth)
    return ob


def cyl(name, r, h, segs=32, mat=None, axis="Z", at=(0, 0, 0), chamfer=0.0, smooth=35.0):
    """A cylinder of length h centred on its axis' middle (optionally chamfered ends)."""
    c = min(chamfer, r * 0.4, h * 0.4)
    prof = [(0, -h / 2)]
    if c > 0:
        prof += [(r - c, -h / 2), (r, -h / 2 + c), (r, h / 2 - c), (r - c, h / 2)]
    else:
        prof += [(r, -h / 2), (r, h / 2)]
    prof += [(0, h / 2)]
    ob = lathe(name, prof, segs, mat, axis, smooth=smooth)
    place(ob, loc=at)
    return ob


def tube_ring(name, r_out, r_in, h, segs=32, mat=None, axis="Z", at=(0, 0, 0)):
    """A ring (washer, nut, bezel): an annulus of length h."""
    prof = [(r_in, -h / 2), (r_out, -h / 2), (r_out, h / 2), (r_in, h / 2), (r_in, -h / 2)]
    ob = lathe(name, prof, segs, mat, axis, cap=False, smooth=35.0)
    place(ob, loc=at)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-7)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(ob.data)
    bm.free()
    return ob


def box(name, size, at=(0, 0, 0), mat=None, bev=0.0, segs=2, rot=(0, 0, 0)):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    ob = obj_from_bm(name, bm, mat)
    place(ob, scale=size)
    if bev > 0:
        bevel(ob, bev, segs, angle=30.0)
        bake_mods(ob)
    place(ob, loc=at, rot=rot)
    smooth_by_angle(ob, 35.0)
    return ob


def extrude_outline(name, pts, depth, mat=None, plane="XY", at=(0, 0, 0), bev=0.0, segs=2, holes=None):
    """A 2D outline (anticlockwise, in the plane's two axes) extruded by depth along the third axis,
    centred on it. plane 'XY' extrudes along z, 'XZ' along y, 'YZ' along x."""
    bm = bmesh.new()
    vs = [bm.verts.new((p[0], p[1], -depth / 2)) for p in pts]
    f = bm.faces.new(vs)
    r = bmesh.ops.extrude_face_region(bm, geom=[f])
    top = [v for v in r["geom"] if isinstance(v, bmesh.types.BMVert)]
    bmesh.ops.translate(bm, verts=top, vec=(0, 0, depth))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    ob = obj_from_bm(name, bm, mat)
    if plane == "XZ":
        transform_obj(ob, Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1))))
    elif plane == "YZ":
        transform_obj(ob, Matrix(((0, 0, 1, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1))))
    if bev > 0:
        bevel(ob, bev, segs, angle=30.0)
        bake_mods(ob)
    place(ob, loc=at)
    smooth_by_angle(ob, 35.0)
    return ob


def rounded_rect(w, h, r, n=6, cx=0.0, cy=0.0):
    """Anticlockwise outline of a w x h rectangle with corner radius r."""
    pts = []
    r = min(r, w / 2 - 1e-5, h / 2 - 1e-5)
    for (qx, qy, a0) in ((w / 2 - r, h / 2 - r, 0), (-w / 2 + r, h / 2 - r, 90), (-w / 2 + r, -h / 2 + r, 180), (w / 2 - r, -h / 2 + r, 270)):
        for k in range(n + 1):
            a = math.radians(a0 + 90 * k / n)
            pts.append((cx + qx + r * math.cos(a), cy + qy + r * math.sin(a)))
    return pts


def circle_pts(r, n=32, cx=0.0, cy=0.0, a0=0.0, a1=360.0):
    full = abs(a1 - a0) >= 360
    m = n if full else n + 1
    return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * k / n)), cy + r * math.sin(math.radians(a0 + (a1 - a0) * k / n))) for k in range(m)]


def pipe(name, pts, r, mat=None, res=12, smooth=True, caps=True, twist=False, segs_per=8):
    """A tube of radius r along a smooth path through pts (a Bezier with auto handles)."""
    cu = bpy.data.curves.new(name, "CURVE")
    cu.dimensions = "3D"
    cu.bevel_depth = r
    cu.bevel_resolution = max(2, res // 4)
    cu.use_fill_caps = caps
    cu.resolution_u = segs_per
    cu.twist_mode = "MINIMUM"
    sp = cu.splines.new("BEZIER")
    sp.bezier_points.add(len(pts) - 1)
    for bp, p in zip(sp.bezier_points, pts):
        bp.co = p
        bp.handle_left_type = bp.handle_right_type = "AUTO"
    ob = link(bpy.data.objects.new(name + "_c", cu))
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(ob.evaluated_get(dg))
    bpy.data.objects.remove(ob)
    bpy.data.curves.remove(cu)
    out = link(bpy.data.objects.new(name, me))
    if mat is not None:
        set_mat(out, mat)
    if smooth:
        smooth_by_angle(out, 60.0)
    return out


def helix(name, r_coil, r_wire, h, turns, mat=None, at=(0, 0, 0), axis="Z", n=24):
    pts = []
    steps = int(turns * n)
    for k in range(steps + 1):
        t = 2 * math.pi * turns * k / steps
        pts.append((r_coil * math.cos(t), r_coil * math.sin(t), -h / 2 + h * k / steps))
    ob = pipe(name, pts, r_wire, mat, segs_per=2)
    if axis == "X":
        place(ob, rot=(0, 90, 0))
    elif axis == "Y":
        place(ob, rot=(-90, 0, 0))
    place(ob, loc=at)
    return ob


def deform(ob, fn):
    """Move every vertex: fn(Vector) -> Vector."""
    for v in ob.data.vertices:
        v.co = fn(v.co.copy())
    ob.data.update()
    return ob


# ---------------------------------------------------------------------------------------------
# Procedural PBR materials. Each has four channels (colour, roughness, metallic, normal) made by
# nodes; Principled BSDF shows them, and bake_tool() writes them into one texture set.

class N:
    """A tiny node-graph helper for one material."""

    def __init__(self, mat):
        self.mat = mat
        self.nt = mat.node_tree
        self.nodes = self.nt.nodes
        self.links = self.nt.links

    def new(self, kind, **props):
        n = self.nodes.new(kind)
        for k, v in props.items():
            setattr(n, k, v)
        return n

    def link(self, a, b):
        self.links.new(a, b)

    def val(self, v):
        n = self.new("ShaderNodeValue")
        n.outputs[0].default_value = v
        return n.outputs[0]

    def rgb(self, c):
        n = self.new("ShaderNodeRGB")
        n.outputs[0].default_value = (c[0], c[1], c[2], 1.0)
        return n.outputs[0]

    def math(self, op, a, b=None, clamp=False):
        n = self.new("ShaderNodeMath", operation=op, use_clamp=clamp)
        self._in(n.inputs[0], a)
        if b is not None:
            self._in(n.inputs[1], b)
        return n.outputs[0]

    def _in(self, sock, v):
        if isinstance(v, (int, float)):
            sock.default_value = v
        elif isinstance(v, tuple):
            sock.default_value = v if len(v) == 4 else (v[0], v[1], v[2], 1.0)
        else:
            self.link(v, sock)

    def mix(self, fac, a, b, kind="RGBA"):
        n = self.new("ShaderNodeMix", data_type=kind)
        ins = [s for s in n.inputs if s.type == ("RGBA" if kind == "RGBA" else "VALUE")]
        # (Factor is the first VALUE input; A and B are the typed pair after it.)
        fac_sock = [s for s in n.inputs if s.name == "Factor" and s.type == "VALUE"][0]
        pair = [s for s in ins if s.name in ("A", "B")]
        self._in(fac_sock, fac)
        self._in(pair[0], a)
        self._in(pair[1], b)
        out = [s for s in n.outputs if s.type == ("RGBA" if kind == "RGBA" else "VALUE")][0]
        return out

    def noise(self, scale, detail=4.0, rough=0.55, coord=None, dim="3D", out="Fac"):
        n = self.new("ShaderNodeTexNoise", noise_dimensions=dim)
        n.inputs["Scale"].default_value = scale
        n.inputs["Detail"].default_value = detail
        n.inputs["Roughness"].default_value = rough
        if coord is not None:
            self.link(coord, n.inputs["Vector"])
        return n.outputs[out]

    def ramp(self, x, a, b, lo=0.0, hi=1.0):
        """Map x from [lo, hi] onto [a, b] (clamped)."""
        n = self.new("ShaderNodeMapRange", clamp=True)
        self._in(n.inputs["Value"], x)
        n.inputs["From Min"].default_value = lo
        n.inputs["From Max"].default_value = hi
        n.inputs["To Min"].default_value = a
        n.inputs["To Max"].default_value = b
        return n.outputs["Result"]

    def coord(self, which="Object"):
        n = self.new("ShaderNodeTexCoord")
        return n.outputs[which]

    def scaled(self, vec, s):
        n = self.new("ShaderNodeVectorMath", operation="MULTIPLY")
        self.link(vec, n.inputs[0])
        n.inputs[1].default_value = s
        return n.outputs[0]

    def edge(self, radius=0.0015):
        """1 on sharp edges and rims, 0 on flat faces (the bevel-normal trick)."""
        bev = self.new("ShaderNodeBevel")
        bev.inputs["Radius"].default_value = radius
        bev.samples = 8
        geo = self.new("ShaderNodeNewGeometry")
        d = self.new("ShaderNodeVectorMath", operation="DOT_PRODUCT")
        self.link(bev.outputs[0], d.inputs[0])
        self.link(geo.outputs["Normal"], d.inputs[1])
        return self.ramp(d.outputs["Value"], 1.0, 0.0, 0.92, 0.995)

    def cavity(self, dist=0.006):
        ao = self.new("ShaderNodeAmbientOcclusion", samples=12)
        ao.inputs["Distance"].default_value = dist
        return ao.outputs["AO"]

    def bump(self, height, strength=0.2, dist=0.0005, normal=None):
        b = self.new("ShaderNodeBump")
        b.inputs["Strength"].default_value = strength
        b.inputs["Distance"].default_value = dist
        self._in(b.inputs["Height"], height)
        if normal is not None:
            self.link(normal, b.inputs["Normal"])
        return b.outputs["Normal"]

    def bevel_normal(self, radius):
        bev = self.new("ShaderNodeBevel")
        bev.inputs["Radius"].default_value = radius
        bev.samples = 8
        return bev.outputs[0]


def make_material(name, colour, rough, metal, normal=None, extra=None):
    """A material from four channel sockets built by a callback: fn(n) -> (colour, rough, metal, normal)."""
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    n = N(mat)
    out = n.new("ShaderNodeOutputMaterial")
    bsdf = n.new("ShaderNodeBsdfPrincipled")
    n._in(bsdf.inputs["Base Color"], colour)
    n._in(bsdf.inputs["Roughness"], rough)
    n._in(bsdf.inputs["Metallic"], metal)
    if normal is not None:
        n.link(normal, bsdf.inputs["Normal"])
    n.link(bsdf.outputs[0], out.inputs["Surface"])
    mat["channels"] = True
    return mat


def channels(mat):
    """The four channel sockets feeding a material's Principled BSDF (None where unlinked)."""
    bsdf = [x for x in mat.node_tree.nodes if x.type == "BSDF_PRINCIPLED"][0]
    def src(name):
        s = bsdf.inputs[name]
        return s.links[0].from_socket if s.is_linked else s.default_value
    return bsdf, {"colour": src("Base Color"), "rough": src("Roughness"), "metal": src("Metallic"),
                  "normal": bsdf.inputs["Normal"].links[0].from_socket if bsdf.inputs["Normal"].is_linked else None}


def MAT(name, fn):
    """Build a material from fn(n) -> (colour, rough, metal, normal)."""
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    n = N(mat)
    out = n.new("ShaderNodeOutputMaterial")
    bsdf = n.new("ShaderNodeBsdfPrincipled")
    c, r, m, nn = fn(n)
    n._in(bsdf.inputs["Base Color"], c)
    n._in(bsdf.inputs["Roughness"], r)
    n._in(bsdf.inputs["Metallic"], m)
    if nn is not None:
        n.link(nn, bsdf.inputs["Normal"])
    n.link(bsdf.outputs[0], out.inputs["Surface"])
    return mat


# The looks. Tints and roughness follow torque-shed's prop materials (Data/Env/TorqueShed/Props/
# materials.json: steel, chrome, cast_iron, paint_red, rubber, plastic_black, brass, aluminium), so
# the tools sit with the shed's props.

def m_metal(name, tint, rough, var=0.08, scale=60.0, brushed=None, grime=0.25, scratches=0.5, bump=0.04):
    def fn(n):
        co = n.coord("Object")
        if brushed is not None:
            s = [1.0, 1.0, 1.0]
            s["xyz".index(brushed)] = 0.02
            co_b = n.scaled(co, (s[0] * 900.0, s[1] * 900.0, s[2] * 900.0))
            streak = n.noise(1.0, 2.0, 0.5, co_b)
        else:
            streak = n.noise(scale * 8.0, 2.0, 0.6, co)
        smudge = n.noise(scale * 0.3, 5.0, 0.6, co)
        scr = n.noise(scale * 2.5, 8.0, 0.75, n.scaled(co, (1.0, 9.0, 1.0)))
        scr = n.ramp(scr, 0.0, 1.0, 0.62, 0.70)
        r = n.math("ADD", rough, n.math("MULTIPLY", n.math("SUBTRACT", smudge, 0.5), var * 2.0))
        r = n.math("ADD", r, n.math("MULTIPLY", n.math("SUBTRACT", streak, 0.5), var))
        r = n.math("ADD", r, n.math("MULTIPLY", scr, -rough * 0.5 * scratches))
        cav = n.cavity(0.004)
        dirt = n.math("MULTIPLY", n.ramp(cav, 1.0, 0.0, 0.55, 1.0), grime)
        col = n.mix(dirt, tint, (tint[0] * 0.35, tint[1] * 0.33, tint[2] * 0.3))
        r = n.math("ADD", r, n.math("MULTIPLY", dirt, 0.4), clamp=True)
        nn = n.bump(n.math("ADD", streak, n.math("MULTIPLY", smudge, 0.3)), bump, 0.0002, n.bevel_normal(0.0006))
        return col, r, 1.0, nn
    return MAT(name, fn)


def m_paint(name, tint, rough=0.42, wear=0.6, base=(0.45, 0.45, 0.46), grime=0.45, orange=0.06, chips=0.5):
    """Painted steel: worn through to bare metal on the edges, grime in the corners, a little orange peel."""
    def fn(n):
        co = n.coord("Object")
        e = n.edge(0.002)
        ns = n.noise(140.0, 6.0, 0.7, co)
        wearm = n.math("MULTIPLY", e, n.ramp(ns, 0.0, 1.6, 0.35, 0.7))
        chip = n.ramp(n.noise(55.0, 10.0, 0.75, co), 0.0, 1.0, 0.71, 0.74)
        wearm = n.math("ADD", n.math("MULTIPLY", wearm, wear), n.math("MULTIPLY", chip, chips * 0.6), clamp=True)
        wearm = n.ramp(wearm, 0.0, 1.0, 0.45, 0.55)
        cav = n.cavity(0.012)
        dirt = n.math("MULTIPLY", n.ramp(cav, 1.0, 0.0, 0.5, 1.0), grime)
        mottle = n.noise(25.0, 4.0, 0.6, co)
        paint = n.mix(n.ramp(mottle, 0.0, 0.25, 0.3, 0.7), tint, (tint[0] * 0.72, tint[1] * 0.72, tint[2] * 0.72))
        col = n.mix(wearm, paint, base)
        col = n.mix(dirt, col, (0.05, 0.045, 0.035))
        r = n.mix(wearm, rough + 0.0, 0.32, kind="FLOAT")
        r = n.math("ADD", r, n.math("MULTIPLY", dirt, 0.35), clamp=True)
        r = n.math("ADD", r, n.math("MULTIPLY", n.math("SUBTRACT", mottle, 0.5), 0.12))
        met = n.mix(wearm, 0.0, 1.0, kind="FLOAT")
        peel = n.noise(900.0, 2.0, 0.5, co)
        nn = n.bump(n.math("ADD", n.math("MULTIPLY", peel, orange), n.math("MULTIPLY", wearm, -0.6)), 0.25, 0.0003, n.bevel_normal(0.0008))
        return col, r, met, nn
    return MAT(name, fn)


def m_plastic(name, tint, rough=0.45, var=0.1, grime=0.3, texture=0.0, scale=800.0):
    def fn(n):
        co = n.coord("Object")
        sm = n.noise(40.0, 4.0, 0.6, co)
        cav = n.cavity(0.006)
        dirt = n.math("MULTIPLY", n.ramp(cav, 1.0, 0.0, 0.5, 1.0), grime)
        col = n.mix(dirt, tint, (tint[0] * 0.4 + 0.01, tint[1] * 0.4 + 0.01, tint[2] * 0.38 + 0.008))
        r = n.math("ADD", rough, n.math("MULTIPLY", n.math("SUBTRACT", sm, 0.5), var * 2.0))
        r = n.math("ADD", r, n.math("MULTIPLY", dirt, 0.25), clamp=True)
        grain = n.noise(scale, 2.0, 0.5, co)
        nn = n.bump(grain, texture, 0.0002, n.bevel_normal(0.0005)) if texture > 0 else n.bevel_normal(0.0005)
        return col, r, 0.0, nn
    return MAT(name, fn)


def m_rubber(name, tint=(0.025, 0.025, 0.025), rough=0.85, grime=0.35):
    def fn(n):
        co = n.coord("Object")
        sm = n.noise(30.0, 4.0, 0.6, co)
        cav = n.cavity(0.006)
        dirt = n.math("MULTIPLY", n.ramp(cav, 1.0, 0.0, 0.5, 1.0), grime)
        bloom = n.ramp(n.noise(12.0, 3.0, 0.5, co), 0.0, 0.35, 0.55, 0.8)
        col = n.mix(bloom, tint, (tint[0] * 1.6 + 0.015, tint[1] * 1.6 + 0.015, tint[2] * 1.6 + 0.014))
        col = n.mix(dirt, col, (0.035, 0.03, 0.025))
        r = n.math("ADD", rough, n.math("MULTIPLY", n.math("SUBTRACT", sm, 0.5), 0.12), clamp=True)
        nn = n.bump(n.noise(1500.0, 2.0, 0.5, co), 0.12, 0.0002, n.bevel_normal(0.0006))
        return col, r, 0.0, nn
    return MAT(name, fn)


def m_cast(name, tint, rough=0.5, metal=1.0, grime=0.4, pits=0.25):
    """Cast metal (aluminium or iron): sand-cast pitting, grime in the corners."""
    def fn(n):
        co = n.coord("Object")
        pit = n.noise(1800.0, 3.0, 0.6, co)
        sm = n.noise(35.0, 4.0, 0.6, co)
        cav = n.cavity(0.008)
        dirt = n.math("MULTIPLY", n.ramp(cav, 1.0, 0.0, 0.5, 1.0), grime)
        e = n.edge(0.0015)
        col = n.mix(n.math("MULTIPLY", e, 0.5), tint, (min(1, tint[0] * 1.2), min(1, tint[1] * 1.2), min(1, tint[2] * 1.2)))
        col = n.mix(dirt, col, (0.06, 0.055, 0.045))
        r = n.math("ADD", rough, n.math("MULTIPLY", n.math("SUBTRACT", sm, 0.5), 0.15))
        r = n.math("ADD", r, n.math("MULTIPLY", e, -0.2))
        r = n.math("ADD", r, n.math("MULTIPLY", dirt, 0.3), clamp=True)
        nn = n.bump(pit, pits, 0.0002, n.bevel_normal(0.0008))
        return col, r, metal, nn
    return MAT(name, fn)


def m_flat(name, tint, rough=0.5, metal=0.0):
    return MAT(name, lambda n: (tint, rough, metal, n.bevel_normal(0.0004)))


def m_image(name, image, uvmap, rough=0.4, metal=0.0, over=None, scuffs=0.35):
    """A printed label or dial face: an image on its own UV map, optionally grimed."""
    def fn(n):
        uv = n.new("ShaderNodeUVMap", uv_map=uvmap)
        tex = n.new("ShaderNodeTexImage", image=image, extension="CLIP", interpolation="Cubic")
        n.link(uv.outputs[0], tex.inputs[0])
        co = n.coord("Object")
        cav = n.cavity(0.006)
        dirt = n.math("MULTIPLY", n.ramp(cav, 1.0, 0.0, 0.5, 1.0), 0.3)
        scuff = n.ramp(n.noise(70.0, 8.0, 0.7, co), 0.0, scuffs, 0.66, 0.72)
        col = n.mix(dirt, tex.outputs["Color"], (0.06, 0.05, 0.04))
        col = n.mix(scuff, col, (0.55, 0.55, 0.55))
        r = n.math("ADD", rough, n.math("MULTIPLY", scuff, 0.3))
        return col, r, metal, n.bevel_normal(0.0004)
    return MAT(name, fn)


# ---------------------------------------------------------------------------------------------
# Labels: printed artwork drawn by rendering text and shapes in an orthographic shot.

def label_image(name, w_px, h_px, w_m, h_m, bg, items, path):
    """Render a flat label w_m x h_m (metres) to an image. items: ('text', str, (x, y) centre in m,
    size m, colour, bold) or ('rect', (x0, y0, x1, y1), colour) or ('ring', (cx, cy), r0, r1, colour)
    or ('tick', (cx, cy), r0, r1, angle deg, width m, colour). Returns the loaded image."""
    sc = bpy.data.scenes.new("label_" + name)
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 16
    sc.cycles.use_denoising = False
    sc.render.resolution_x, sc.render.resolution_y = w_px, h_px
    sc.render.film_transparent = False
    sc.view_settings.view_transform = "Standard"
    sc.view_settings.look = "None"
    sc.render.image_settings.file_format = "PNG"
    world = bpy.data.worlds.new("lw_" + name)
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (bg[0], bg[1], bg[2], 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 1.0
    sc.world = world
    cam = bpy.data.objects.new("lc", bpy.data.cameras.new("lc"))
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = max(w_m, h_m)
    cam.data.sensor_fit = "HORIZONTAL" if w_m >= h_m else "VERTICAL"
    cam.location = (w_m / 2, h_m / 2, 1.0)
    sc.collection.objects.link(cam)
    sc.camera = cam
    mats = {}

    def emit(c):
        key = tuple(round(x, 4) for x in c)
        if key not in mats:
            m = bpy.data.materials.new("le")
            m.use_nodes = True
            nt = m.node_tree
            nt.nodes.clear()
            o = nt.nodes.new("ShaderNodeOutputMaterial")
            e = nt.nodes.new("ShaderNodeEmission")
            e.inputs[0].default_value = (c[0], c[1], c[2], 1)
            nt.links.new(e.outputs[0], o.inputs[0])
            mats[key] = m
        return mats[key]

    z = 0.0
    for it in items:
        z += 0.0005
        if it[0] == "text":
            _, s, (x, y), size, col, bold = it[:6]
            cu = bpy.data.curves.new("t", "FONT")
            cu.body = s
            cu.size = size
            cu.align_x = "CENTER"
            cu.align_y = "CENTER"
            if bold:
                cu.offset = size * 0.025
            ob = bpy.data.objects.new("t", cu)
            ob.location = (x, y, z)
            if len(it) > 6:
                ob.rotation_euler = (0, 0, math.radians(it[6]))
            cu.materials.append(emit(col))
            sc.collection.objects.link(ob)
        else:
            bm = bmesh.new()
            if it[0] == "rect":
                _, (x0, y0, x1, y1), col = it
                vs = [bm.verts.new(p) for p in ((x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z))]
                bm.faces.new(vs)
            elif it[0] == "ring":
                _, (cx, cy), r0, r1, col = it[:5]
                a0, a1 = (it[5], it[6]) if len(it) > 5 else (0, 360)
                n = 96
                for k in range(n):
                    t0 = math.radians(a0 + (a1 - a0) * k / n)
                    t1 = math.radians(a0 + (a1 - a0) * (k + 1) / n)
                    vs = [bm.verts.new((cx + r * math.cos(t), cy + r * math.sin(t), z)) for (r, t) in ((r0, t0), (r1, t0), (r1, t1), (r0, t1))]
                    bm.faces.new(vs)
            elif it[0] == "tick":
                _, (cx, cy), r0, r1, ang, wd, col = it
                a = math.radians(ang)
                d = Vector((math.cos(a), math.sin(a), 0))
                p = Vector((-d.y, d.x, 0)) * (wd / 2)
                c0 = Vector((cx, cy, z)) + d * r0
                c1 = Vector((cx, cy, z)) + d * r1
                vs = [bm.verts.new(v) for v in (c0 - p, c1 - p, c1 + p, c0 + p)]
                bm.faces.new(vs)
            elif it[0] == "disc":
                _, (cx, cy), r, col = it
                vs = [bm.verts.new((cx + r * math.cos(2 * math.pi * k / 48), cy + r * math.sin(2 * math.pi * k / 48), z)) for k in range(48)]
                bm.faces.new(vs)
            me = bpy.data.meshes.new("s")
            bm.to_mesh(me)
            bm.free()
            me.materials.append(emit(col))
            ob = bpy.data.objects.new("s", me)
            sc.collection.objects.link(ob)
    cam.location.z = z + 0.5
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True, scene=sc.name)
    img = bpy.data.images.load(path, check_existing=False)
    img.name = name
    img.pack()
    for ob in list(sc.collection.objects):
        bpy.data.objects.remove(ob)
    bpy.data.scenes.remove(sc)
    return img


def uv_cylindrical(ob, uvname, axis_lo, axis_hi, test, a0=0.0, turns=1.0):
    """A UV map for a label round a z-axis cylinder: u = angle (a0 at 0), v = z from lo to hi; only
    faces passing test(centre) get it (others at a corner of the image, where it's blank)."""
    me = ob.data
    if uvname not in me.uv_layers:
        me.uv_layers.new(name=uvname)
    uv = me.uv_layers[uvname]
    for p in me.polygons:
        inside = test(p.center)
        cu = math.atan2(p.center.y, p.center.x)
        for li in p.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            if not inside:
                uv.data[li].uv = (-1.0, -1.0)
                continue
            a = math.atan2(co.y, co.x)
            # Keep a face's corners on the same side of the seam.
            if a - cu > math.pi:
                a -= 2 * math.pi
            elif cu - a > math.pi:
                a += 2 * math.pi
            u = ((a - math.radians(a0)) / (2 * math.pi * turns)) % 1.0 if False else (a - math.radians(a0)) / (2 * math.pi * turns)
            v = (co.z - axis_lo) / (axis_hi - axis_lo)
            uv.data[li].uv = (u + 0.5, v)


def uv_planar(ob, uvname, origin, u_axis, v_axis, w, h, test):
    """A UV map for a flat label: u along u_axis over w metres, v along v_axis over h, from origin
    (the label's lower left); only faces passing test(centre)."""
    me = ob.data
    if uvname not in me.uv_layers:
        me.uv_layers.new(name=uvname)
    uv = me.uv_layers[uvname]
    o = Vector(origin)
    U, V = Vector(u_axis), Vector(v_axis)
    for p in me.polygons:
        inside = test(p.center)
        for li in p.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            if not inside:
                uv.data[li].uv = (-1.0, -1.0)
                continue
            d = co - o
            uv.data[li].uv = (d.dot(U) / w, d.dot(V) / h)


# ---------------------------------------------------------------------------------------------
# Bake, LODs, export

def unwrap(ob, margin=0.004):
    """The bake UV map ('UVMap', first): smart projection, islands packed."""
    me = ob.data
    keep = [l.name for l in me.uv_layers]
    if "UVMap" not in keep:
        me.uv_layers.new(name="UVMap")
    # Make it the first and active map (glTF exports TEXCOORD_0 from the first one).
    me.uv_layers.active = me.uv_layers["UVMap"]
    for o in bpy.context.scene.objects:
        o.select_set(False)
    bpy.context.view_layer.objects.active = ob
    ob.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(55), island_margin=margin, area_weight=0.0, scale_to_bounds=False)
    bpy.ops.uv.pack_islands(rotate=True, margin=margin)
    bpy.ops.object.mode_set(mode="OBJECT")


def _image(name, size, data):
    img = bpy.data.images.new(name, size, size, alpha=False, float_buffer=False)
    img.colorspace_settings.name = "Non-Color" if data else "sRGB"
    return img


def bake_tool(ob, size, samples=16, margin=8, out_dir=None, tool_id="tool"):
    """Bake every material's colour, roughness, metallic and normal onto ob's UVMap, then give ob one
    material that uses those textures (glTF-ready: colour, metallicRoughness (G, B), normal)."""
    import numpy as np
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.samples = samples
    sc.cycles.use_denoising = False
    sc.render.bake.margin = margin
    sc.render.bake.use_clear = True
    for o in sc.objects:
        o.select_set(False)
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    imgs = {}
    for ch, data in (("colour", False), ("rough", True), ("metal", True), ("normal", True)):
        imgs[ch] = _image("%s_%s" % (tool_id, ch), size, data)
    mats = list(ob.data.materials)
    saved = []
    for m in mats:
        nt = m.node_tree
        t = nt.nodes.new("ShaderNodeTexImage")
        t.name = "__bake"
        nt.nodes.active = t
        out = [x for x in nt.nodes if x.type == "OUTPUT_MATERIAL"][0]
        saved.append((m, out.inputs["Surface"].links[0].from_socket))
    uv = ob.data.uv_layers["UVMap"]
    ob.data.uv_layers.active = uv
    for ch in ("colour", "rough", "metal"):
        for m in mats:
            nt = m.node_tree
            bsdf, chans = channels(m)
            em = nt.nodes.new("ShaderNodeEmission")
            em.name = "__em"
            src = chans[ch]
            if isinstance(src, (float, int)):
                em.inputs[0].default_value = (src, src, src, 1)
            elif hasattr(src, "__len__") and not hasattr(src, "node"):
                em.inputs[0].default_value = tuple(src)
            else:
                nt.links.new(src, em.inputs[0])
            out = [x for x in nt.nodes if x.type == "OUTPUT_MATERIAL"][0]
            nt.links.new(em.outputs[0], out.inputs["Surface"])
            nt.nodes["__bake"].image = imgs[ch]
            nt.nodes.active = nt.nodes["__bake"]
        bpy.ops.object.bake(type="EMIT", margin=margin, use_clear=True)
        for m, surf in saved:
            nt = m.node_tree
            nt.nodes.remove(nt.nodes["__em"])
            out = [x for x in nt.nodes if x.type == "OUTPUT_MATERIAL"][0]
            nt.links.new(surf, out.inputs["Surface"])
    for m in mats:
        m.node_tree.nodes["__bake"].image = imgs["normal"]
        m.node_tree.nodes.active = m.node_tree.nodes["__bake"]
    sc.cycles.samples = max(4, samples // 2)
    bpy.ops.object.bake(type="NORMAL", normal_space="TANGENT", margin=margin, use_clear=True)
    for m in mats:
        m.node_tree.nodes.remove(m.node_tree.nodes["__bake"])
    # Pack roughness (G) and metallic (B) as glTF wants them; R is 1 (no occlusion).
    px = size * size
    r = np.empty(px * 4, dtype=np.float32)
    imgs["rough"].pixels.foreach_get(r)
    mtl = np.empty(px * 4, dtype=np.float32)
    imgs["metal"].pixels.foreach_get(mtl)
    orm = np.ones(px * 4, dtype=np.float32)
    orm[1::4] = r[0::4]
    orm[2::4] = mtl[0::4]
    rm = _image("%s_orm" % tool_id, size, True)
    rm.pixels.foreach_set(orm)
    imgs["orm"] = rm
    for k in ("colour", "orm", "normal"):
        imgs[k].pack()
    if out_dir:
        os.makedirs(out_dir, exist_ok=True)
        for k in ("colour", "orm", "normal"):
            p = os.path.join(out_dir, "T_%s_%s.png" % (tool_id, {"colour": "BaseColor", "orm": "ORM", "normal": "Normal"}[k]))
            imgs[k].filepath_raw = p
            imgs[k].file_format = "PNG"
            imgs[k].save()
    baked = baked_material("MI_%s" % tool_id, imgs)
    ob.data.materials.clear()
    ob.data.materials.append(baked)
    for p in ob.data.polygons:
        p.material_index = 0
    # Only the bake map goes out.
    for l in [l for l in ob.data.uv_layers if l.name != "UVMap"]:
        ob.data.uv_layers.remove(l)
    return baked, imgs


def baked_material(name, imgs):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    mat.use_backface_culling = True  # (one-sided: glTF doubleSided false)
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs[0], out.inputs["Surface"])
    c = nt.nodes.new("ShaderNodeTexImage")
    c.image = imgs["colour"]
    nt.links.new(c.outputs["Color"], bsdf.inputs["Base Color"])
    o = nt.nodes.new("ShaderNodeTexImage")
    o.image = imgs["orm"]
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(o.outputs["Color"], sep.inputs[0])
    nt.links.new(sep.outputs[1], bsdf.inputs["Roughness"])
    nt.links.new(sep.outputs[2], bsdf.inputs["Metallic"])
    nm = nt.nodes.new("ShaderNodeTexImage")
    nm.image = imgs["normal"]
    nmap = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(nm.outputs["Color"], nmap.inputs["Color"])
    nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def cleanup(ob, dist=2e-6):
    """Merge coincident vertices and dissolve zero-area faces (bevels and booleans leave slivers that
    also stop the LOD decimation)."""
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=dist)
    bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=dist / 2)
    bm.to_mesh(ob.data)
    bm.free()
    ob.data.update()
    return ob


def triangulate(ob):
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.triangulate(bm, faces=bm.faces, quad_method="BEAUTY", ngon_method="BEAUTY")
    bm.to_mesh(ob.data)
    bm.free()
    ob.data.update()
    return ob


def triangles(ob):
    return sum(len(p.vertices) - 2 for p in ob.data.polygons)


def lod(ob, ratio, name):
    """A decimated copy (collapse, keeps the UVs and the material)."""
    me = ob.data.copy()
    cp = link(bpy.data.objects.new(name, me))
    m = cp.modifiers.new("dec", "DECIMATE")
    m.decimate_type = "COLLAPSE"
    m.ratio = ratio
    m.use_collapse_triangulate = True
    bake_mods(cp)
    return cp


def export_glb(objs, path, materials=True):
    for o in bpy.context.scene.objects:
        o.select_set(False)
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    os.makedirs(os.path.dirname(path), exist_ok=True)
    kw = dict(filepath=path, export_format="GLB", use_selection=True, export_yup=True, export_apply=True,
              export_texcoords=True, export_normals=True, export_cameras=False, export_lights=False,
              export_extras=False, export_tangents=True,
              export_materials="EXPORT" if materials else "PLACEHOLDER")
    if materials:
        kw.update(export_image_format="JPEG", export_jpeg_quality=92)
    bpy.ops.export_scene.gltf(**kw)


# ---------------------------------------------------------------------------------------------
# Preview renders

def studio(sc, size=(1400, 900), samples=64):
    sc.render.engine = "CYCLES"
    sc.cycles.samples = samples
    sc.cycles.use_denoising = True
    try:
        sc.cycles.denoiser = "OPENIMAGEDENOISE"
    except Exception:
        pass
    sc.render.resolution_x, sc.render.resolution_y = size
    sc.render.film_transparent = False
    sc.view_settings.view_transform = "AgX"
    for look in ("AgX - Medium High Contrast", "Medium High Contrast"):
        try:
            sc.view_settings.look = look
            break
        except Exception:
            pass
    sc.render.image_settings.file_format = "PNG"
    world = bpy.data.worlds.new("studio")
    world.use_nodes = True
    nt = world.node_tree
    bg = nt.nodes["Background"]
    sky = nt.nodes.new("ShaderNodeTexGradient")
    sky.gradient_type = "LINEAR"
    coord = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(coord.outputs["Generated"], sep.inputs[0])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (0.03, 0.03, 0.033, 1)
    ramp.color_ramp.elements[1].color = (0.25, 0.26, 0.28, 1)
    nt.links.new(sep.outputs["Z"], ramp.inputs[0])
    nt.links.new(ramp.outputs[0], bg.inputs[0])
    bg.inputs[1].default_value = 0.6
    sc.world = world
    return world


def light(sc, kind, loc, target, energy, size=0.5, colour=(1, 1, 1)):
    ld = bpy.data.lights.new("l", kind)
    ld.energy = energy
    ld.color = colour
    if kind == "AREA":
        ld.size = size
    lo = bpy.data.objects.new("l", ld)
    lo.location = loc
    d = Vector(target) - Vector(loc)
    lo.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    sc.collection.objects.link(lo)
    return lo


def camera(sc, loc, target, lens=60.0):
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    cam.data.lens = lens
    cam.data.clip_start = 0.01
    cam.location = loc
    d = Vector(target) - Vector(loc)
    cam.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    sc.collection.objects.link(cam)
    sc.camera = cam
    return cam


def ground_plane(sc, z, size=6.0, tint=(0.07, 0.055, 0.04)):
    """A worn workbench top (dark stained wood) to stand a tool on."""
    me = bpy.data.meshes.new("bench")
    s = size / 2
    me.from_pydata([(-s, -s, z), (s, -s, z), (s, s, z), (-s, s, z)], [], [(0, 1, 2, 3)])
    ob = link(bpy.data.objects.new("bench", me))
    def fn(n):
        co = n.coord("Object")
        grain = n.noise(5.0, 6.0, 0.55, n.scaled(co, (1.0, 3.0, 1.0)))
        col = n.mix(n.ramp(grain, 0.0, 1.0, 0.3, 0.7), tint, (tint[0] * 0.75, tint[1] * 0.75, tint[2] * 0.75))
        r = n.ramp(grain, 0.55, 0.8)
        return col, r, 0.0, None
    set_mat(ob, MAT("bench", fn))
    return ob
