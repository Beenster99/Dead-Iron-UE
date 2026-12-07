"""Blender (pip bpy) modelling helpers for the workshop kit models (Tools/upgrades/blender_kit_models.py).

Every helper takes points in the shed's prop frame (metres, y up, the model's right +x, its front +z: the same
frame as Tools/shed/meshkit.py), builds the piece in Blender with bmesh (bevelled edges, revolved and swept
shapes), and keeps it in the material slot named by a Data/Env/TorqueShed/Props/materials.json key. Model.to_mesh()
hands the triangles, with Blender's smooth-by-angle normals, to a meshkit Mesh, so the .glb is written exactly
as every other shed prop's (one primitive per slot, box UVs in metres) and Tools/shed/ue_shed.py imports it as is.

Blender's own frame is z up, front -y: prop (x, y, z) is Blender (x, -z, y).
"""
import math
import os
import sys

import bpy  # noqa: F401  (before bmesh: bpy sets it up)
import bmesh
import numpy as np
from mathutils import Matrix, Vector
from mathutils.geometry import tessellate_polygon

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "Tools", "shed"))
from meshkit import Mesh  # noqa: E402


def B(p):
    """A prop-frame point as a Blender vector."""
    return Vector((p[0], -p[2], p[1]))


def P(v):
    """A Blender vector as a prop-frame point."""
    return (v[0], v[2], -v[1])


def _frame(d):
    """Two unit vectors at right angles to d (Blender space)."""
    d = d.normalized()
    up = Vector((0, 0, 1)) if abs(d.z) < 0.9 else Vector((1, 0, 0))
    u = d.cross(up).normalized()
    return u, d.cross(u).normalized()


class Model:
    def __init__(self, name):
        self.name = name
        self.bms = {}          # slot -> bmesh
        self.points = {}       # named points (cm, prop frame) the game can use

    def bm(self, slot):
        if slot not in self.bms:
            self.bms[slot] = bmesh.new()
        return self.bms[slot]

    def point(self, name, p):
        self.points[name] = [round(c * 100.0, 2) for c in p]

    # --- pieces ---------------------------------------------------------------------------------------

    def _bevel(self, bm, geom_edges, bevel, segs):
        if bevel > 0 and geom_edges:
            bmesh.ops.bevel(bm, geom=geom_edges, offset=bevel, offset_type='OFFSET', segments=segs,
                            profile=0.5, affect='EDGES', clamp_overlap=True)

    def _merge(self, slot, tmp, smooth=False):
        """Copy a finished temporary bmesh into the slot's."""
        for f in tmp.faces:
            f.smooth = smooth
        me = bpy.data.meshes.new("tmp")
        tmp.to_mesh(me)
        tmp.free()
        self.bm(slot).from_mesh(me)
        bpy.data.meshes.remove(me)

    def box(self, slot, lo, hi, bevel=0.0, segs=2):
        """An axis-aligned box from lo to hi (prop frame), its edges rounded by bevel."""
        lo, hi = np.minimum(lo, hi), np.maximum(lo, hi)
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1.0)
        c = B((lo + hi) / 2)
        s = (hi - lo)
        bmesh.ops.scale(bm, vec=Vector((s[0], s[2], s[1])), verts=bm.verts)
        bmesh.ops.translate(bm, vec=c, verts=bm.verts)
        bevel = min(bevel, 0.45 * float(min(s)))
        self._bevel(bm, list(bm.edges), bevel, segs)
        self._merge(slot, bm)

    def obox(self, slot, centre, half, rot_deg=(0, 0, 0), bevel=0.0, segs=2):
        """A box of half sizes half (prop frame axes) turned by rot_deg (degrees about prop x, y, z) at centre."""
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1.0)
        bmesh.ops.scale(bm, vec=Vector((2 * half[0], 2 * half[2], 2 * half[1])), verts=bm.verts)
        bevel = min(bevel, 0.9 * float(min(half)))
        self._bevel(bm, list(bm.edges), bevel, segs)
        rx, ry, rz = (math.radians(a) for a in rot_deg)
        R = Matrix.Rotation(ry, 4, 'Z') @ Matrix.Rotation(-rz, 4, 'Y') @ Matrix.Rotation(rx, 4, 'X')
        bmesh.ops.transform(bm, matrix=R, verts=bm.verts)
        bmesh.ops.translate(bm, vec=B(centre), verts=bm.verts)
        self._merge(slot, bm)

    def cyl(self, slot, a, b, r, segs=24, bevel=0.0, r2=None, caps=True):
        """A cylinder (or cone, r2) from a to b, its rims rounded by bevel."""
        a, b = B(a), B(b)
        d = b - a
        L = d.length
        bm = bmesh.new()
        bmesh.ops.create_cone(bm, cap_ends=caps, cap_tris=False, segments=segs, radius1=r,
                              radius2=r if r2 is None else r2, depth=L)
        rot = Vector((0, 0, 1)).rotation_difference(d.normalized()).to_matrix().to_4x4()
        bmesh.ops.transform(bm, matrix=rot, verts=bm.verts)
        bmesh.ops.translate(bm, vec=(a + b) / 2, verts=bm.verts)
        if bevel > 0 and caps:
            rims = [e for e in bm.edges if not e.is_manifold or (len(e.link_faces) == 2 and
                    e.link_faces[0].normal.dot(e.link_faces[1].normal) < 0.5)]
            self._bevel(bm, rims, min(bevel, 0.45 * min(r, L)), 2)
        self._merge(slot, bm, smooth=True)

    def lathe(self, slot, a, b, profile, segs=32, smooth=True):
        """A shape turned about the axis a->b: profile is [(t, r)], t from 0 at a to 1 at b. A profile that
        starts or ends at r 0 is closed there."""
        a, b = B(a), B(b)
        d = b - a
        u, v = _frame(d)
        bm = bmesh.new()
        rings = []
        for t, r in profile:
            c = a + d * t
            if r <= 1e-6:
                rings.append([bm.verts.new(c)])
            else:
                rings.append([bm.verts.new(c + (u * math.cos(2 * math.pi * k / segs) + v * math.sin(2 * math.pi * k / segs)) * r)
                              for k in range(segs)])
        for r0, r1 in zip(rings[:-1], rings[1:]):
            for k in range(segs):
                k1 = (k + 1) % segs
                if len(r0) == 1 and len(r1) == 1:
                    continue
                if len(r0) == 1:
                    bm.faces.new((r0[0], r1[k1], r1[k]))
                elif len(r1) == 1:
                    bm.faces.new((r0[k], r0[k1], r1[0]))
                else:
                    bm.faces.new((r0[k], r0[k1], r1[k1], r1[k]))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        self._merge(slot, bm, smooth=smooth)

    def tube(self, slot, pts, r, segs=12, caps=True, round_corners=0.0):
        """A round bar swept along the points (prop frame); corners optionally rounded with this radius."""
        pts = [B(p) for p in pts]
        if round_corners > 0 and len(pts) > 2:
            out = [pts[0]]
            for k in range(1, len(pts) - 1):
                p0, p1, p2 = pts[k - 1], pts[k], pts[k + 1]
                d0, d1 = (p1 - p0), (p2 - p1)
                rr = min(round_corners, d0.length * 0.45, d1.length * 0.45)
                q0, q1 = p1 - d0.normalized() * rr, p1 + d1.normalized() * rr
                for s in np.linspace(0, 1, 6):
                    out.append((q0 * (1 - s) ** 2) + p1 * (2 * s * (1 - s)) + q1 * s * s)
            out.append(pts[-1])
            pts = out
        bm = bmesh.new()
        u, v = _frame(pts[1] - pts[0])
        rings = []
        for k, p in enumerate(pts):
            if k == 0:
                t = pts[1] - pts[0]
            elif k == len(pts) - 1:
                t = pts[-1] - pts[-2]
            else:
                t = (pts[k + 1] - pts[k]).normalized() + (pts[k] - pts[k - 1]).normalized()
            t = t.normalized()
            u = (u - t * u.dot(t)).normalized()           # parallel transport
            v = t.cross(u).normalized()
            rings.append([bm.verts.new(p + (u * math.cos(2 * math.pi * j / segs) + v * math.sin(2 * math.pi * j / segs)) * r)
                          for j in range(segs)])
        for r0, r1 in zip(rings[:-1], rings[1:]):
            for j in range(segs):
                j1 = (j + 1) % segs
                bm.faces.new((r0[j], r0[j1], r1[j1], r1[j]))
        if caps:
            bm.faces.new(list(reversed(rings[0])))
            bm.faces.new(rings[-1])
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        self._merge(slot, bm, smooth=True)

    def prism(self, slot, outline, axis, a0, a1, holes=(), bevel=0.0, segs=2):
        """A flat plate: a 2D outline (and holes) in the plane across axis ('x', 'y' or 'z' of the prop frame),
        from a0 to a1 along it, its edges rounded by bevel. Outline points are (the other two axes in order:
        x -> (y, z), y -> (x, z), z -> (x, y))."""
        ax = "xyz".index(axis)
        oth = [k for k in range(3) if k != ax]

        def to3(q, a):
            p = [0.0, 0.0, 0.0]
            p[ax] = a
            p[oth[0]], p[oth[1]] = q[0], q[1]
            return B(p)

        loops = [list(outline)] + [list(h) for h in holes]
        flat = [Vector((q[0], q[1], 0.0)) for lp in loops for q in lp]
        tris = tessellate_polygon([[Vector((q[0], q[1], 0.0)) for q in lp] for lp in loops])
        bm = bmesh.new()
        lo = [bm.verts.new(to3(q, a0)) for q in flat]
        hi = [bm.verts.new(to3(q, a1)) for q in flat]
        for t in tris:
            try:
                bm.faces.new([lo[i] for i in t])
                bm.faces.new([hi[i] for i in reversed(t)])
            except ValueError:
                pass
        base = 0
        for lp in loops:
            n = len(lp)
            for k in range(n):
                i, j = base + k, base + (k + 1) % n
                bm.faces.new((lo[i], lo[j], hi[j], hi[i]))
            base += n
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        if bevel > 0:
            # Only the outline's edges: bevelling round a hole drags the cap's thin triangles over each other.
            outer = set(lo[:len(outline)] + hi[:len(outline)])
            sharp = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0) > 0.6
                     and (not holes or all(v in outer for v in e.verts))]
            self._bevel(bm, sharp, bevel, segs)
        self._merge(slot, bm)

    def rivet(self, slot, at, normal, r=0.006, h=0.003, segs=10):
        """A domed rivet head at a point on a surface facing normal (prop frame)."""
        n = np.asarray(normal, float)
        n = n / np.linalg.norm(n)
        a = np.asarray(at, float) - n * 0.001
        b = a + n * (h + 0.001)
        self.lathe(slot, a, b, [(0, r), (0.6, r * 0.85), (1.0, r * 0.35), (1.0, 0.0)], segs=segs)

    def bolt(self, slot, at, normal, r=0.008, h=0.006):
        """A hex bolt head with a washer, standing out of a surface along normal."""
        n = np.asarray(normal, float)
        n = n / np.linalg.norm(n)
        a = np.asarray(at, float) - n * 0.001
        self.cyl(slot, a, a + n * 0.0025, r * 1.45, segs=16)
        self.cyl(slot, a + n * 0.0025, a + n * (0.0025 + h), r, segs=6, bevel=0.0008)

    # --- output ---------------------------------------------------------------------------------------

    def to_mesh(self, sharp_deg=35.0):
        """The model as a meshkit Mesh (prop frame), with Blender's smooth-by-angle normals."""
        m = Mesh()
        for slot in sorted(self.bms):
            bm = self.bms[slot]
            bmesh.ops.triangulate(bm, faces=bm.faces)
            me = bpy.data.meshes.new(slot)
            bm.to_mesh(me)
            # Smooth where the pieces were made smooth, sharp over sharp_deg either way.
            me.set_sharp_from_angle(angle=math.radians(sharp_deg))
            me.calc_loop_triangles()
            co = np.array([P(v.co) for v in me.vertices])
            cn = [P(n.vector) for n in me.corner_normals]
            for t in me.loop_triangles:
                if t.area < 1e-10:
                    continue
                vs = [co[i] for i in t.vertices]
                if t.use_smooth:
                    ns = [cn[li] for li in t.loops]
                else:
                    ns = None
                m.tri(slot, vs[0], vs[1], vs[2], normals=ns)
            bpy.data.meshes.remove(me)
        return m
