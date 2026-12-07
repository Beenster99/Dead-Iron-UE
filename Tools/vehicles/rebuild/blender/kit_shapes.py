"""Blender modelling kit for the vehicle rebuild (Docs/ScoutRebuild.md): flat plate, folded sheet, box and
channel section, hard edges with a small chamfer, round only where the real thing is round (wheels, lamps,
pins, bolts, rivets, pipes).

Everything here is written in the design frame of Data/Vehicles/<kind>/vehicle.json (metres, glTF: x her left,
y up, z forward). Blender's frame is (x, -z, y); `D()` converts. A part is a `Part`: pieces are added to it,
each its own bmesh solid with its own surface tag; `Part.build()` makes one Blender object whose origin is the
part's pivot and whose material slots are named by tag, ready for the glTF exporter (+Y up gives the design
frame back).
"""
import math

import bpy  # (first: it makes bmesh and mathutils importable)
import bmesh  # noqa: E402
from mathutils import Matrix, Vector

SAFE_BEVEL = 0.0025   # default chamfer on a piece's edges (m): catches the light on every hard edge


def D(x, y, z):
    """Design frame (x left, y up, z forward) to Blender's (x, -z, y)."""
    return Vector((x, -z, y))


def V(p):
    return Vector(p)


def _frame(n):
    """Two unit axes square to the unit normal n (design frame)."""
    n = Vector(n).normalized()
    a = Vector((0, 1, 0)) if abs(n.y) < 0.9 else Vector((1, 0, 0))
    u = a.cross(n).normalized()
    v = n.cross(u).normalized()
    return u, v


class Piece:
    def __init__(self, bm, tag, bevel):
        self.bm, self.tag, self.bevel = bm, tag, bevel


class Part:
    """One part of the truck, named as in vehicle.json, in the design frame."""

    def __init__(self, pid, pivot, tags):
        self.id, self.pivot, self.tags = pid, Vector(pivot), list(tags)
        self.pieces = []

    # -- solids -----------------------------------------------------------------------------------------
    def _add(self, bm, tag, bevel):
        if tag not in self.tags:
            raise ValueError("%s: surface %s is not one of its tags %s" % (self.id, tag, self.tags))
        self.pieces.append(Piece(bm, tag, bevel))
        return bm

    def hull(self, pts, tag, bevel=SAFE_BEVEL):
        """The convex solid of the given design points."""
        bm = bmesh.new()
        for p in pts:
            bm.verts.new(V(p))
        bmesh.ops.convex_hull(bm, input=bm.verts)
        bmesh.ops.dissolve_limit(bm, angle_limit=0.001, verts=bm.verts, edges=bm.edges)
        return self._add(bm, tag, bevel)

    def box(self, mn, mx, tag, bevel=SAFE_BEVEL):
        (x0, y0, z0), (x1, y1, z1) = mn, mx
        x0, x1 = min(x0, x1), max(x0, x1)
        y0, y1 = min(y0, y1), max(y0, y1)
        z0, z1 = min(z0, z1), max(z0, z1)
        return self.hull([(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)], tag, bevel)

    def obox(self, c, ax, ay, az, h, tag, bevel=SAFE_BEVEL):
        """Box centred at c with unit axes ax, ay, az and half sizes h."""
        c, ax, ay, az = V(c), V(ax).normalized(), V(ay).normalized(), V(az).normalized()
        pts = [c + ax * sx * h[0] + ay * sy * h[1] + az * sz * h[2] for sx in (-1, 1) for sy in (-1, 1) for sz in (-1, 1)]
        return self.hull(pts, tag, bevel)

    def beam(self, a, b, w, t, tag, up=(0, 1, 0), bevel=SAFE_BEVEL):
        """A bar of section w (across, square to `up`) by t (along `up`) from point a to point b."""
        a, b = V(a), V(b)
        d = (b - a)
        L = d.length
        dz = d.normalized()
        u = V(up)
        u = (u - dz * u.dot(dz)).normalized()
        x = dz.cross(u).normalized()
        return self.obox((a + b) / 2, x, u, dz, (w / 2, t / 2, L / 2), tag, bevel)

    def prism(self, poly, axis, a, b, tag, bevel=SAFE_BEVEL, convex=False):
        """A polygon in the plane square to `axis` ('x', 'y' or 'z'), extruded from a to b along it.
        poly: (u, v) points, where for axis x (u, v) = (z, y); for y (u, v) = (x, z); for z (u, v) = (x, y)."""
        def P(u, v, w):
            return {'x': (w, v, u), 'y': (u, w, v), 'z': (u, v, w)}[axis]
        if convex:
            return self.hull([P(u, v, w) for (u, v) in poly for w in (a, b)], tag, bevel)
        bm = bmesh.new()
        vs = [bm.verts.new(V(P(u, v, a))) for (u, v) in poly]
        f = bm.faces.new(vs)
        bmesh.ops.recalc_face_normals(bm, faces=[f])
        r = bmesh.ops.extrude_face_region(bm, geom=[f])
        nv = [e for e in r['geom'] if isinstance(e, bmesh.types.BMVert)]
        off = {'x': Vector((b - a, 0, 0)), 'y': Vector((0, b - a, 0)), 'z': Vector((0, 0, b - a))}[axis]
        bmesh.ops.translate(bm, verts=nv, vec=off)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        return self._add(bm, tag, bevel)

    def cyl(self, c, axis, r, h, tag, n=16, bevel=0.0015, r2=None, centred=True):
        """A round solid (a real round thing) of radius r (r2 at the far end), length h along axis."""
        c, ax = V(c), V(axis).normalized()
        u, v = _frame(ax)
        base = c - ax * (h / 2) if centred else c
        pts = []
        for i in range(n):
            t = 2 * math.pi * (i + 0.5) / n
            d = u * math.cos(t) + v * math.sin(t)
            pts.append(base + d * r)
            pts.append(base + ax * h + d * (r if r2 is None else r2))
        return self.hull(pts, tag, bevel)

    def tube(self, c, axis, ro, ri, h, tag, n=16, bevel=0.001):
        """A hollow round tube (ring), built as n wedge solids so it needs no boolean."""
        c, ax = V(c), V(axis).normalized()
        u, v = _frame(ax)
        base = c - ax * (h / 2)
        for i in range(n):
            t0, t1 = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
            pts = []
            for t in (t0, t1):
                d = u * math.cos(t) + v * math.sin(t)
                for r in (ro, ri):
                    pts += [base + d * r, base + ax * h + d * r]
            self.hull(pts, tag, bevel)

    def sweep_ring(self, c, axis, prof, tag, n=24, bevel=0.0):
        """A round thing made by turning a closed (r, along) profile about axis through c (tyres, lamp
        bezels): one solid per sector, so the profile may be concave in r."""
        c, ax = V(c), V(axis).normalized()
        u, v = _frame(ax)
        bm = bmesh.new()
        rings = []
        for i in range(n):
            t = 2 * math.pi * i / n
            d = u * math.cos(t) + v * math.sin(t)
            rings.append([bm.verts.new(c + d * r + ax * a) for (r, a) in prof])
        m = len(prof)
        for i in range(n):
            A, B = rings[i], rings[(i + 1) % n]
            for k in range(m):
                bm.faces.new((A[k], A[(k + 1) % m], B[(k + 1) % m], B[k]))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        return self._add(bm, tag, bevel)

    # -- small fittings ---------------------------------------------------------------------------------
    def rivet(self, c, n, tag, r=0.0045, h=0.003):
        """A snap-head rivet standing out of a plate face along n (faceted dome: three steps)."""
        c, n = V(c), V(n).normalized()
        u, v = _frame(n)
        pts = []
        for (rr, hh) in ((r, -0.0005), (r, h * 0.35), (r * 0.78, h * 0.75), (r * 0.42, h)):
            for i in range(8):
                t = 2 * math.pi * (i + 0.5) / 8
                pts.append(c + (u * math.cos(t) + v * math.sin(t)) * rr + n * hh)
        return self.hull(pts, tag, 0.0)

    def rivets(self, a, b, pitch, n, tag, r=0.0045, ends=True):
        a, b = V(a), V(b)
        L = (b - a).length
        k = max(1, int(round(L / pitch)))
        for i in range(0 if ends else 1, k + 1 if ends else k):
            self.rivet(a + (b - a) * (i / k), n, tag, r)

    def bolt(self, c, n, tag, s=0.013, h=0.007, washer=True, stud=0.004):
        """A hex bolt head (across flats s) with a washer under it, out of a face along n."""
        c, n = V(c), V(n).normalized()
        u, v = _frame(n)
        if washer:
            self.cyl(c + n * 0.0008, n, s * 0.85, 0.0018, tag, n=12, bevel=0.0003)
        rr = s / 2 / math.cos(math.pi / 6)
        base = c + n * 0.0017
        pts = []
        for i in range(6):
            t = 2 * math.pi * i / 6
            d = u * math.cos(t) + v * math.sin(t)
            pts += [base + d * rr, base + n * h + d * rr]
        self.hull(pts, tag, 0.0007)
        if stud:
            self.cyl(base + n * (h + stud / 2), n, s * 0.32, stud, tag, n=8, bevel=0.0004)

    def weld(self, a, b, tag, w=0.007, h=0.003, n=(0, 1, 0)):
        """A weld bead from a to b: overlapping ripples (low, faceted lenses) along the seam."""
        a, b = V(a), V(b)
        L = (b - a).length
        if L < 1e-4:
            return
        d = (b - a).normalized()
        nn = V(n)
        nn = (nn - d * nn.dot(d)).normalized()
        side = d.cross(nn).normalized()
        step = w * 0.55
        k = max(1, int(L / step))
        bm = bmesh.new()
        for i in range(k + 1):
            c = a + d * min(L, i * step)
            pts = []
            for j in range(6):
                t = math.pi * j / 5
                pts.append(c + side * math.cos(t) * w / 2 + nn * math.sin(t) * h - d * step * 0.9)
                pts.append(c + side * math.cos(t) * w / 2 * 0.92 + nn * math.sin(t) * h * 0.8 + d * step * 0.3)
            sub = bmesh.new()
            for p in pts:
                sub.verts.new(p)
            bmesh.ops.convex_hull(sub, input=sub.verts)
            me = bpy.data.meshes.new("w")
            sub.to_mesh(me)
            sub.free()
            bm.from_mesh(me)
            bpy.data.meshes.remove(me)
        return self._add(bm, tag, 0.0)

    def seam(self, a, b, tag, w=0.007, h=0.003, n=(0, 1, 0)):
        """A weld bead from a to b as one solid (the ripples pressed into its crown), so the floating check
        sees one piece, not one per ripple as weld() makes."""
        a, b = V(a), V(b)
        L = (b - a).length
        if L < 1e-4:
            return
        d = (b - a).normalized()
        nn = V(n)
        nn = (nn - d * nn.dot(d)).normalized()
        side = d.cross(nn).normalized()
        step = w * 0.6
        k = max(2, int(L / step) + 1)
        bm = bmesh.new()
        rings = []
        for i in range(k + 1):
            c = a + d * (L * i / k)
            ripple = 0.82 + 0.18 * abs(math.cos(math.pi * i / 2))
            end = min(1.0, 4.0 * min(i, k - i) / k + 0.35) if k < 8 else (0.55 if i in (0, k) else 1.0)
            ring = []
            for j in range(7):
                t = math.pi * j / 6
                ring.append(bm.verts.new(c + side * math.cos(t) * w / 2 * end + nn * (math.sin(t) * h * ripple * end - 0.0004)))
            rings.append(ring)
        for r0, r1 in zip(rings[:-1], rings[1:]):
            for j in range(6):
                bm.faces.new((r0[j], r0[j + 1], r1[j + 1], r1[j]))
            bm.faces.new((r0[6], r0[0], r1[0], r1[6]))
        bm.faces.new(list(reversed(rings[0])))
        bm.faces.new(rings[-1])
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        return self._add(bm, tag, 0.0)

    def mesh_grid(self, x0, x1, y0, y1, z, pitch, wire, tag, depth=0.0025):
        """Expanded / woven mesh in a plane square to z (design), x and y spans: crossing flat strips."""
        nx, ny = int((x1 - x0) / pitch), int((y1 - y0) / pitch)
        for i in range(nx + 1):
            x = x0 + (x1 - x0) * i / max(1, nx)
            self.box((x - wire / 2, y0, z), (x + wire / 2, y1, z + depth), tag, 0.0)
        for j in range(ny + 1):
            y = y0 + (y1 - y0) * j / max(1, ny)
            self.box((x0, y - wire / 2, z + depth * 0.5), (x1, y + wire / 2, z + depth * 1.5), tag, 0.0)

    # -- build ------------------------------------------------------------------------------------------
    def build(self, coll=None):
        """One Blender object: every piece chamfered on its hard edges, the design frame turned into
        Blender's, the origin at the pivot, one material slot per surface tag (in the part's tag order)."""
        used = [t for t in self.tags if any(p.tag == t for p in self.pieces)]
        me = bpy.data.meshes.new(self.id)
        out = bmesh.new()
        tagi = {t: i for i, t in enumerate(used)}
        conv = Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))   # (x, y, z) design -> (x, -z, y)
        for pc in self.pieces:
            bm = pc.bm
            bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
            if pc.bevel > 0:
                edges = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0) > math.radians(30)]
                if edges:
                    try:
                        bmesh.ops.bevel(bm, geom=edges, offset=pc.bevel, offset_type='OFFSET', segments=1, profile=0.5, affect='EDGES', clamp_overlap=True)
                    except Exception:
                        pass
            bmesh.ops.translate(bm, verts=bm.verts, vec=-self.pivot)
            bm.transform(conv)
            tmp = bpy.data.meshes.new("t")
            bm.to_mesh(tmp)
            for poly in tmp.polygons:
                poly.material_index = tagi[pc.tag]
            out.from_mesh(tmp)
            bpy.data.meshes.remove(tmp)
            bm.free()
        out.to_mesh(me)
        out.free()
        for t in used:
            m = bpy.data.materials.get(t) or bpy.data.materials.new(t)
            me.materials.append(m)
        ob = bpy.data.objects.new(self.id, me)
        (coll or bpy.context.scene.collection).objects.link(ob)
        p = self.pivot
        ob.location = D(p.x, p.y, p.z)
        # Flat shading with sharp chamfers: every face its own normal where the angle is hard.
        for poly in me.polygons:
            poly.use_smooth = False
        return ob
