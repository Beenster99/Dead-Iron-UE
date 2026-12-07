"""Refine an old part's mesh for the rebuild without remodelling it (stage B2; Docs/VehicleRebuild.md).

The person, 2 Dec 2026 17:49 UK: "more circular (not with edges) ... more details in everything". The old
game's mechanical parts (drums, hubs, shafts, pulleys, pipes, filters, bolts) are already the right shape, in
the right place, with the right fixings, but their round pieces are 8 to 24-sided and their plates have
razor edges. `refine(P, mesh)` takes the old mesh piece by piece and adds to the Part:

  * a piece that is a solid of revolution about x, y or z (every ring a regular polygon of 8 or more sides):
    the same profile turned through 24 to 64 segments, so it is truly round and shades smooth;
  * a convex piece (a plate, a block, a wedge): the same solid with a small chamfer on its edges;
  * anything else (hex heads, bent or hollow shapes): as it was.

Nothing moves: pivots, bolts, boxes (to a few millimetres) and what touches what stay as the old truck had
them. Use it for every part a truck's script does not model anew:

    import kit_refine as kf
    P = Part(pid, pivot, tags)
    kf.refine(P, old_glb_path)          # then P.build() as usual
"""
import math
import os
import sys

import numpy as np

import bmesh
from mathutils import Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import floating  # noqa: E402
import meshes  # noqa: E402

AXES = (Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)))


def segments(r):
    """Segments round a turned piece of radius r (m): enough that it reads round at its size."""
    return 16 if r < 0.006 else 24 if r < 0.02 else 32 if r < 0.05 else 48 if r < 0.15 else 64


def _weld(V, F):
    key = np.round(V / 1e-4).astype(np.int64)
    uniq, inv = np.unique(key, axis=0, return_inverse=True)
    inv = inv.ravel()
    W = np.zeros((len(uniq), 3))
    W[inv] = V
    return W, inv[F]


def _volume(V, F):
    a, b, c = V[F[:, 0]], V[F[:, 1]], V[F[:, 2]]
    return abs(float((a * np.cross(b, c)).sum() / 6.0))


def lathe_profile(V, F):
    """If the piece (welded V, F) is a solid of revolution about x, y or z, its (axis index, centre, profile)
    with the profile a list of (r, t) along one meridian, closed through the axis where it is a solid; else
    None."""
    for ai in range(3):
        o = [i for i in range(3) if i != ai]
        t = V[:, ai]
        c = np.array([(V[:, o[0]].min() + V[:, o[0]].max()) / 2, (V[:, o[1]].min() + V[:, o[1]].max()) / 2])
        d = V[:, o] - c
        r = np.hypot(d[:, 0], d[:, 1])
        on = r < 2e-4
        if (~on).sum() < 16:
            continue
        az = np.round(np.degrees(np.arctan2(d[~on, 1], d[~on, 0])) * 2) / 2 % 360
        uaz = np.unique(az)
        if len(uaz) > 1 and uaz[-1] - uaz[0] > 359.4:
            uaz = uaz[:-1]
        n = len(uaz)
        if n < 8 or n > 40:
            continue
        gaps = np.diff(np.concatenate([uaz, [uaz[0] + 360]]))
        if np.abs(gaps - 360.0 / n).max() > 1.5:
            continue
        # Nodes: (r, t) clusters; each must hold n verts (a full ring).
        key = np.round(np.stack([np.where(on, 0, r), t], 1) / 2e-4).astype(np.int64)
        uk, node = np.unique(key, axis=0, return_inverse=True)
        node = node.ravel()
        ok = True
        for k in range(len(uk)):
            m = (node == k)
            if uk[k][0] == 0:
                continue
            if m.sum() != n:
                ok = False
                break
        if not ok:
            continue
        # Meridian adjacency: mesh edges between verts of the same azimuth (or touching an axis vert).
        azf = np.full(len(V), -1.0)
        azf[~on] = az % 360
        azf[np.isclose(azf, 360.0)] = 0.0
        E = np.vstack([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]])
        same = on[E[:, 0]] | on[E[:, 1]] | (np.abs((azf[E[:, 0]] - azf[E[:, 1]] + 180) % 360 - 180) < 0.6)
        adj = {}
        for a, b in E[same]:
            na, nb = int(node[a]), int(node[b])
            if na != nb:
                adj.setdefault(na, set()).add(nb)
                adj.setdefault(nb, set()).add(na)
        nodes = [k for k in range(len(uk))]
        if any(k not in adj for k in nodes) or any(len(adj[k]) > 2 for k in nodes):
            continue
        ends = [k for k in nodes if len(adj[k]) == 1]
        if len(ends) not in (0, 2):
            continue
        start = ends[0] if ends else nodes[0]
        path, prev, cur = [start], None, start
        while True:
            nxt = [k for k in adj[cur] if k != prev and k not in path]
            if not nxt:
                break
            prev, cur = cur, nxt[0]
            path.append(cur)
        if len(path) != len(nodes):
            continue
        scale = (math.cos(math.pi / n) + 1) / 2 if n <= 16 else 1.0     # between the polygon's flats and its corners
        prof = [(uk[k][0] * 2e-4 * scale, uk[k][1] * 2e-4) for k in path]
        if ends:
            if prof[0][0] > 0:
                prof.insert(0, (0.0, prof[0][1]))
            if prof[-1][0] > 0:
                prof.append((0.0, prof[-1][1]))
        if len(prof) < 3:
            continue
        centre = np.zeros(3)
        centre[o[0]], centre[o[1]] = c
        return ai, centre, prof
    return None


def _lathe(P, ai, centre, prof, tag):
    rmax = max(p[0] for p in prof)
    n = segments(rmax)
    ax = AXES[ai]
    o = [i for i in range(3) if i != ai]
    u, v = AXES[o[0]], AXES[o[1]]
    c = Vector(centre)
    bm = bmesh.new()
    rings = []
    for (r, t) in prof:
        if r <= 0:
            rings.append([bm.verts.new(c + ax * t)])
        else:
            rings.append([bm.verts.new(c + ax * t + (u * math.cos(2 * math.pi * i / n) + v * math.sin(2 * math.pi * i / n)) * r) for i in range(n)])
    m = len(prof)
    closed = prof[0][0] > 0 or prof[-1][0] > 0      # a ring (tube): the profile is a loop
    for k in range(m if closed else m - 1):
        A, B = rings[k], rings[(k + 1) % m]
        for i in range(n):
            j = (i + 1) % n
            a0, a1 = A[i % len(A)], A[j % len(A)]
            b0, b1 = B[i % len(B)], B[j % len(B)]
            vs = []
            for x in (a0, a1, b1, b0):
                if x not in vs:
                    vs.append(x)
            if len(vs) >= 3:
                try:
                    bm.faces.new(vs)
                except ValueError:
                    pass
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return P._add(bm, tag, 0.0)


def _raw(P, V, F, tag):
    bm = bmesh.new()
    vs = [bm.verts.new(Vector(p)) for p in V]
    for f in F:
        if len({int(f[0]), int(f[1]), int(f[2])}) == 3:
            try:
                bm.faces.new((vs[f[0]], vs[f[1]], vs[f[2]]))
            except ValueError:
                pass
    bmesh.ops.dissolve_limit(bm, angle_limit=0.002, verts=bm.verts, edges=bm.edges)
    return P._add(bm, tag, 0.0)


def refine(P, path, stats=None):
    """Add the old mesh at `path` to the Part, piece by piece, refined (see the module's words). The mesh is in
    the part's own frame (its origin the pivot), as the old truck's .glb files are."""
    m = meshes.load_mesh(path)
    piv = np.array(P.pivot)
    stats = stats if stats is not None else {}
    lab = floating.pieces(m.V, m.F)
    for k in range(int(lab.max()) + 1 if len(lab) else 0):
        sel = lab == k
        for tag in sorted(set(m.tags[sel])):
            F0 = m.F[sel & (m.tags == tag)]
            ids, inv = np.unique(F0, return_inverse=True)
            V, F = _weld(m.V[ids] + piv, inv.reshape(-1, 3))
            whole = len(set(m.tags[sel])) == 1
            prof = lathe_profile(V, F) if whole else None
            if prof:
                _lathe(P, prof[0], prof[1], prof[2], tag)
                stats["round"] = stats.get("round", 0) + 1
                continue
            if whole and len(V) <= 24:
                bm = bmesh.new()
                for p in V:
                    bm.verts.new(Vector(p))
                bmesh.ops.convex_hull(bm, input=bm.verts)
                hv = bm.calc_volume()
                bm.free()
                mv = _volume(V, F)
                ext = V.max(0) - V.min(0)
                if hv > 1e-12 and mv / hv > 0.985 and ext.min() > 0.002:
                    P.hull([tuple(p) for p in V], tag, min(0.002, 0.12 * float(ext.min())))
                    stats["chamfered"] = stats.get("chamfered", 0) + 1
                    continue
            _raw(P, V, F, tag)
            stats["kept"] = stats.get("kept", 0) + 1
    return stats
