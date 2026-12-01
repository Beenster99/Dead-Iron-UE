"""A small mesh kit for the shed's own models (Tools/shed/make_shed_models.py): boxes, I-beams, tubes,
chain links, written as one glb with one primitive per material slot. Plain Python + numpy.

Frame: torque-shed-ue's prop frame, which Tools/shed/ue_shed.py places by: metres, y up, the model's
right +x and its front +z (glTF's own axes). UVs are box-projected in metres, as the torque-shed props'
are, so the scanned materials (Data/Env/TorqueShed/Props/materials.json) tile at their real size.
Slot names are materials.json keys.

Z-fighting: nothing here may put two faces in one plane facing the same way. The builders keep pieces
apart or overlapping by whole centimetres, and check_coplanar() (run by make_shed_models.py on every
model it writes) proves it.
"""
import json
import math
import struct

import numpy as np


class Mesh:
    def __init__(self):
        self.parts = {}   # slot -> (positions list, normals list, index list)

    def _slot(self, slot):
        return self.parts.setdefault(slot, ([], [], []))

    def quad(self, slot, a, b, c, d):
        """A flat quad a-b-c-d, counter-clockwise seen from its front."""
        p, n, i = self._slot(slot)
        a, b, c, d = (np.asarray(v, float) for v in (a, b, c, d))
        nn = np.cross(b - a, d - a)
        nn = nn / max(np.linalg.norm(nn), 1e-12)
        base = len(p)
        p.extend([a, b, c, d])
        n.extend([nn] * 4)
        i.extend([base, base + 1, base + 2, base, base + 2, base + 3])

    def tri(self, slot, a, b, c, normals=None):
        p, n, i = self._slot(slot)
        a, b, c = (np.asarray(v, float) for v in (a, b, c))
        if normals is None:
            nn = np.cross(b - a, c - a)
            nn = nn / max(np.linalg.norm(nn), 1e-12)
            normals = [nn] * 3
        base = len(p)
        p.extend([a, b, c])
        n.extend([np.asarray(v, float) for v in normals])
        i.extend([base, base + 1, base + 2])

    def box(self, slot, lo, hi, skip=()):
        """An axis-aligned box; skip names faces left out ('-x', '+y'...), e.g. one against a wall."""
        x0, y0, z0 = lo
        x1, y1, z1 = hi
        f = {
            "-x": ((x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)),
            "+x": ((x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)),
            "-y": ((x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)),
            "+y": ((x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)),
            "-z": ((x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)),
            "+z": ((x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)),
        }
        for k, q in f.items():
            if k not in skip:
                self.quad(slot, *q)

    def ibeam(self, slot, axis, start, end, centre, depth, width, flange=0.012, web=0.008, up="y"):
        """A rolled steel I-beam (UB) along axis ('x', 'y' or 'z') from start to end, its section centred
        at centre (the two other coordinates), depth along 'up', width across. Flanges and web are three
        boxes; the web stops 1 mm short of each flange and 1 mm short of the ends, so no faces meet in a plane."""
        ax = "xyz".index(axis)
        upi = "xyz".index(up)
        across = [k for k in range(3) if k not in (ax, upi)][0]

        def piece(u0, u1, a0, a1, inset=0.0):
            lo, hi = [0.0] * 3, [0.0] * 3
            lo[ax], hi[ax] = start + inset, end - inset
            lo[upi], hi[upi] = centre[upi] + u0, centre[upi] + u1
            lo[across], hi[across] = centre[across] + a0, centre[across] + a1
            self.box(slot, lo, hi)

        h, w = depth / 2.0, width / 2.0
        piece(h - flange, h, -w, w)
        piece(-h, -h + flange, -w, w)
        piece(-h + flange - 0.001, h - flange + 0.001, -web / 2.0, web / 2.0, inset=0.001)

    def cylinder(self, slot, a, b, r, segs=24, caps=True):
        a, b = np.asarray(a, float), np.asarray(b, float)
        ax = b - a
        ln = np.linalg.norm(ax)
        ax = ax / ln
        t = np.cross(ax, [0, 1, 0] if abs(ax[1]) < 0.9 else [1, 0, 0])
        t /= np.linalg.norm(t)
        s = np.cross(ax, t)
        p, n, i = self._slot(slot)
        ring = []
        for k in range(segs + 1):
            ang = 2 * math.pi * k / segs
            d = math.cos(ang) * t + math.sin(ang) * s
            ring.append(d)
        base = len(p)
        for d in ring:
            p.extend([a + d * r, b + d * r])
            n.extend([d, d])
        for k in range(segs):
            q = base + 2 * k
            i.extend([q, q + 2, q + 1, q + 1, q + 2, q + 3])
        if caps:
            for c, sign in ((a, -1.0), (b, 1.0)):
                base = len(p)
                p.append(c)
                n.append(ax * sign)
                for d in ring:
                    p.append(c + d * r)
                    n.append(ax * sign)
                for k in range(segs):
                    if sign > 0:
                        i.extend([base, base + 1 + k, base + 2 + k])
                    else:
                        i.extend([base, base + 2 + k, base + 1 + k])

    def sweep(self, slot, points, radii, segs=16, caps=True, squash=1.0, inward=False):
        """A smooth tube along a polyline (a forged hook, a bent rod): rings at each point, turned with
        the path (parallel transport, so it doesn't twist), radius radii[k] there; squash < 1 flattens
        its section across the path's bend (a hook's sides are flatter than its back). inward: its
        faces look in (a lamp shade's white inside), no caps."""
        P = [np.asarray(q, float) for q in points]
        n = len(P)
        tang = []
        for k in range(n):
            a = P[max(k - 1, 0)]
            b = P[min(k + 1, n - 1)]
            t = b - a
            tang.append(t / np.linalg.norm(t))
        ref = np.cross(tang[0], [0, 0, 1] if abs(tang[0][2]) < 0.9 else [1, 0, 0])
        ref /= np.linalg.norm(ref)
        frames = []
        u = ref
        for k in range(n):
            if k:
                u = u - np.dot(u, tang[k]) * tang[k]
                u /= np.linalg.norm(u)
            v = np.cross(tang[k], u)
            frames.append((u, v))
        p, nn, i = self._slot(slot)
        base = len(p)
        for k in range(n):
            u, v = frames[k]
            for j in range(segs + 1):
                a = 2 * math.pi * j / segs
                d = math.cos(a) * u * squash + math.sin(a) * v
                nd = math.cos(a) * u / max(squash, 1e-3) + math.sin(a) * v
                p.append(P[k] + d * radii[k])
                nn.append((-nd if inward else nd) / np.linalg.norm(nd))
        for k in range(n - 1):
            for j in range(segs):
                q = base + k * (segs + 1) + j
                q2 = q + segs + 1
                if inward:
                    i.extend([q, q2, q + 1, q + 1, q2, q2 + 1])
                else:
                    i.extend([q, q + 1, q2, q + 1, q2 + 1, q2])
        if caps and not inward:
            for k, sign in ((0, -1.0), (n - 1, 1.0)):
                c = len(p)
                p.append(P[k])
                nn.append(tang[k] * sign)
                for j in range(segs + 1):
                    p.append(p[base + k * (segs + 1) + j])
                    nn.append(tang[k] * sign)
                for j in range(segs):
                    if sign > 0:
                        i.extend([c, c + 1 + j, c + 2 + j])
                    else:
                        i.extend([c, c + 2 + j, c + 1 + j])

    def torus(self, slot, centre, axis_u, axis_v, R, r, stretch=0.0, segs=16, tube=8):
        """A ring (a chain link) in the plane of axis_u, axis_v: radius R, wire radius r, its straight
        sides stretch long along axis_u."""
        c = np.asarray(centre, float)
        u, v = np.asarray(axis_u, float), np.asarray(axis_v, float)
        w = np.cross(u, v)
        p, n, i = self._slot(slot)
        base = len(p)
        for a in range(segs + 1):
            th = 2 * math.pi * a / segs
            off = (stretch / 2.0) * (1 if math.cos(th) >= 0 else -1)
            ring_c = c + u * (R * math.cos(th) + off) + v * (R * math.sin(th))
            radial = u * math.cos(th) + v * math.sin(th)
            for b in range(tube + 1):
                ph = 2 * math.pi * b / tube
                d = radial * math.cos(ph) + w * math.sin(ph)
                p.append(ring_c + d * r)
                n.append(d)
        for a in range(segs):
            for b in range(tube):
                q = base + a * (tube + 1) + b
                q2 = q + tube + 1
                i.extend([q, q2, q + 1, q + 1, q2, q2 + 1])

    # --- output -------------------------------------------------------------------------------------

    def arrays(self):
        out = {}
        for slot, (p, n, i) in self.parts.items():
            P = np.array(p, np.float32)
            N = np.array(n, np.float32)
            I = np.array(i, np.uint32)
            # Box UVs in metres: each vertex projected along its normal's main axis.
            an = np.abs(N)
            main = an.argmax(axis=1)
            uv = np.where(main[:, None] == 0, P[:, [2, 1]], np.where(main[:, None] == 1, P[:, [0, 2]], P[:, [0, 1]]))
            out[slot] = (P, N, uv.astype(np.float32), I)
        return out

    def triangles(self):
        tris = []
        for slot, (P, N, UV, I) in self.arrays().items():
            tris.append(P[I.reshape(-1, 3)])
        return np.concatenate(tris).astype(np.float64)

    def write_glb(self, path, name):
        arrays = self.arrays()
        blob = bytearray()
        views, accs, prims, mats = [], [], [], []

        def add(arr, target, comp, typ, minmax=False):
            while len(blob) % 4:
                blob.append(0)
            off = len(blob)
            blob.extend(arr.tobytes())
            views.append({"buffer": 0, "byteOffset": off, "byteLength": arr.nbytes, "target": target})
            a = {"bufferView": len(views) - 1, "componentType": comp, "count": int(arr.shape[0]), "type": typ}
            if minmax:
                a["min"] = [float(x) for x in arr.min(axis=0)]
                a["max"] = [float(x) for x in arr.max(axis=0)]
            accs.append(a)
            return len(accs) - 1

        for k, (slot, (P, N, UV, I)) in enumerate(sorted(arrays.items())):
            mats.append({"name": slot, "pbrMetallicRoughness": {"baseColorFactor": [0.5, 0.5, 0.5, 1.0], "metallicFactor": 0.0, "roughnessFactor": 0.6}})
            prims.append({
                "attributes": {
                    "POSITION": add(P, 34962, 5126, "VEC3", True),
                    "NORMAL": add(N, 34962, 5126, "VEC3"),
                    "TEXCOORD_0": add(UV, 34962, 5126, "VEC2"),
                },
                "indices": add(I, 34963, 5125, "SCALAR"),
                "material": k,
            })
        g = {
            "asset": {"version": "2.0", "generator": "Dead Iron UE Tools/shed/meshkit.py"},
            "scene": 0, "scenes": [{"nodes": [0]}],
            "nodes": [{"name": name, "mesh": 0}],
            "meshes": [{"name": name, "primitives": prims}],
            "materials": mats, "accessors": accs, "bufferViews": views,
            "buffers": [{"byteLength": len(blob)}],
        }
        j = json.dumps(g, separators=(",", ":")).encode("utf-8")
        j += b" " * (-len(j) % 4)
        while len(blob) % 4:
            blob.append(0)
        with open(path, "wb") as f:
            f.write(b"glTF" + struct.pack("<II", 2, 12 + 8 + len(j) + 8 + len(blob)))
            f.write(struct.pack("<I", len(j)) + b"JSON" + j)
            f.write(struct.pack("<I", len(blob)) + b"BIN\x00" + bytes(blob))


def check_coplanar(tris, tol=0.0003, min_overlap=1e-6):
    """Pairs of triangles in one plane, facing the same way and overlapping: what z-fights. Returns
    how many such pairs (0 is the only good answer). Brute force on the axis-aligned faces (all this
    kit's flat faces are), grouped by plane."""
    a, b, c = tris[:, 0], tris[:, 1], tris[:, 2]
    n = np.cross(b - a, c - a)
    ln = np.linalg.norm(n, axis=1)
    ok = ln > 1e-12
    n[ok] /= ln[ok, None]
    bad = 0
    for axis in range(3):
        for sign in (1, -1):
            sel = np.where(ok & (n[:, axis] * sign > 0.999))[0]
            if len(sel) < 2:
                continue
            d = np.round(tris[sel, 0, axis] / tol).astype(np.int64)
            groups = {}
            for k, key in zip(sel, d):
                groups.setdefault(key, []).append(k)
            o = [k for k in range(3) if k != axis]
            for ks in groups.values():
                if len(ks) < 2:
                    continue
                lo = tris[ks][:, :, o].min(axis=1)
                hi = tris[ks][:, :, o].max(axis=1)
                for x in range(len(ks)):
                    ov = np.minimum(hi[x], hi[x + 1:]) - np.maximum(lo[x], lo[x + 1:])
                    area = np.clip(ov[:, 0], 0, None) * np.clip(ov[:, 1], 0, None)
                    for yk in np.where(area > min_overlap)[0] + x + 1:
                        if _overlap_area(tris[ks[x]][:, o], tris[ks[yk]][:, o]) > min_overlap:
                            bad += 1
    return bad


def _clip(poly, a, b):
    """The part of polygon poly on the left of the line a->b (Sutherland-Hodgman)."""
    out = []
    side = lambda p: (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])
    for k in range(len(poly)):
        p, q = poly[k], poly[(k + 1) % len(poly)]
        sp, sq = side(p), side(q)
        if sp >= 0:
            out.append(p)
        if (sp >= 0) != (sq >= 0):
            t = sp / (sp - sq)
            out.append(p + (q - p) * t)
    return out


def _area(poly):
    if len(poly) < 3:
        return 0.0
    s = 0.0
    for k in range(len(poly)):
        p, q = poly[k], poly[(k + 1) % len(poly)]
        s += p[0] * q[1] - q[0] * p[1]
    return s / 2.0


def _overlap_area(t1, t2):
    """Area two 2D triangles share."""
    t1 = [np.asarray(p, float) for p in t1]
    t2 = [np.asarray(p, float) for p in t2]
    if _area(t1) < 0:
        t1 = t1[::-1]
    if _area(t2) < 0:
        t2 = t2[::-1]
    poly = t1
    for k in range(3):
        poly = _clip(poly, t2[k], t2[(k + 1) % 3])
        if not poly:
            return 0.0
    return abs(_area(poly))
