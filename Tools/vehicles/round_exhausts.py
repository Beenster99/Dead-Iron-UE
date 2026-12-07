#!/usr/bin/env python3
"""
Every exhaust pipe truly round (the person, build 26 playtest, 7 Dec 2026: "Exhausts on all vehicles should be
round not hexagonal!").

    python3 Tools/vehicles/round_exhausts.py [--out Data/VehiclesRebuild] [--out Data/Vehicles]
    python3 Tools/vehicles/round_exhausts.py --check      # fail if any exhaust piece is still 5 to 12-sided (CI)

Dead Iron drew its exhausts as three.js cylinders and balls of 5 to 8 sides (src/view/truck: pipe(), rod(),
drum()): the tail pipes, their bends, the silencers and the stacks. They come across in each truck's `fixed`
mesh, where the rebuild's kit_refine.py doesn't reach, and hollow_exhausts.py opened their mouths with lips and
bores of the same few sides. This finds, from each exhaust's mouth (hollow_exhausts.MOUTHS), the chain of round
pieces it is made of (each a solid of revolution about some axis, any way it points: a pipe's leg, a ball at a
bend, a silencer, the mouth's lip and bore) and turns each again through 32 to 64 segments, same profile, same
place. Nothing else moves. Running it twice changes nothing (a piece already round is left).

Frames as hollow_exhausts.py: vehicle.json's (glTF), a part's mesh about its pivot.
"""
import argparse, json, math, os, sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
import baked_parts  # noqa: E402
import ancillaries  # noqa: E402
from baked_parts import read, prims_of  # noqa: E402
from ancillaries import write_glb  # noqa: E402
# (The rebuilt trucks' parts carry more than Dead Iron's: their surface UVs and wear, Docs/Surfaces.md. Every
# one of them is read and written back.)
for _k in ('TEXCOORD_3', 'TEXCOORD_4', 'COLOR_1'):
    for _m in (baked_parts, ancillaries):
        if _k not in _m.ATTRS:
            _m.ATTRS.append(_k)
from hollow_exhausts import MOUTHS, to_here  # noqa: E402

PARTS = ('fixed',)          # where Dead Iron's exhausts are (every kind's)
FEW = 12                    # a piece of this many sides or fewer is "not round"
MAX_R = 0.14                # m: the biggest exhaust piece (the Drover's stack silencer 0.11)
NEAR = 0.12                 # m: a chain starts at pieces this near the mouth
CHAIN = 60                  # pieces at most in one exhaust
TOL = 3e-4                  # m: rings and nodes


def segments(r):
    return 32 if r < 0.05 else 48 if r < 0.15 else 64


def components(pos, tri):
    """Welded vertex ids and the pieces (lists of triangle numbers) sharing corners."""
    _, weld = np.unique(np.round(pos / 1e-4).astype(np.int64), axis=0, return_inverse=True)
    weld = weld.reshape(-1)
    parent = np.arange(weld.max() + 1)

    def find(a):
        r = a
        while parent[r] != r:
            r = parent[r]
        while parent[a] != r:
            parent[a], a = r, parent[a]
        return r
    for a, b, c in weld[tri]:
        ra, rb, rc = find(a), find(b), find(c)
        parent[rb] = ra
        parent[find(rc)] = ra
    root = np.array([find(w) for w in weld[tri[:, 0]]])
    out = {}
    for t, r in enumerate(root):
        out.setdefault(int(r), []).append(t)
    return weld, list(out.values())


def split_at_hubs(weld, tri, ts, hub=8):
    """A welded piece's triangles split where several solids share one corner (a corner with hub or more
    neighbours: two end caps' middles at a bend). One list of triangle numbers if it doesn't split."""
    T = weld[tri[ts]]
    nb = {}
    for a, b, c in T:
        for x, y in ((a, b), (b, c), (c, a)):
            nb.setdefault(x, set()).add(y)
            nb.setdefault(y, set()).add(x)
    hubs = {v for v, n in nb.items() if len(n) >= hub}
    if not hubs:
        return [ts]
    parent = {v: v for v in nb if v not in hubs}

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a
    for f in T:
        rest = [v for v in f if v not in hubs]
        for v in rest[1:]:
            ra, rb = find(rest[0]), find(v)
            if ra != rb:
                parent[ra] = rb
    groups = {}
    for t, f in zip(ts, T):
        rest = [v for v in f if v not in hubs]
        if not rest:
            return [ts]
        groups.setdefault(find(rest[0]), []).append(t)
    return list(groups.values())


def lathe(V, F):
    """If the piece (welded V, faces F into V) is a solid of revolution about some axis: (centre, axis, e1, e2,
    sides, profile [(r, t, node vertex ids)], node of each vertex). Else None."""
    c = V.mean(axis=0)
    cands = [np.eye(3)[i] for i in range(3)]
    if len(V) >= 3:
        w, vec = np.linalg.eigh(np.cov((V - c).T))
        cands += [vec[:, i] for i in range(3)]
    for a in cands:
        a = a / np.linalg.norm(a)
        t = (V - c) @ a
        d = (V - c) - np.outer(t, a)
        r = np.linalg.norm(d, axis=1)
        on = r < TOL
        if (~on).sum() < 10:
            continue
        e1 = np.cross(a, [1.0, 0, 0] if abs(a[0]) < 0.9 else [0, 1.0, 0])
        e1 /= np.linalg.norm(e1)
        e2 = np.cross(a, e1)
        key = np.stack([np.where(on, 0, np.round(r / TOL)), np.round(t / TOL)], 1).astype(np.int64)
        uk, node = np.unique(key, axis=0, return_inverse=True)
        node = node.reshape(-1)
        sides, good = None, True
        for k in range(len(uk)):
            ids = np.nonzero(node == k)[0]
            if uk[k, 0] == 0:
                if len(ids) != 1:
                    good = False
                    break
                continue
            n = len(ids)
            if n < 5 or n > 64 or (sides is not None and n != sides):
                good = False
                break
            sides = n
            ph = np.sort(np.arctan2(d[ids] @ e2, d[ids] @ e1))
            gaps = np.diff(np.concatenate([ph, [ph[0] + 2 * np.pi]]))
            if np.abs(gaps - 2 * np.pi / n).max() > 0.03 or np.ptp(r[ids]) > 2 * TOL:
                good = False
                break
        if not good or sides is None:
            continue
        # The profile: the nodes in order along the surface (a path through the node graph).
        nn = len(uk)
        adj = [set() for _ in range(nn)]
        for f in F:
            for i in range(3):
                x, y = node[f[i]], node[f[(i + 1) % 3]]
                if x != y:
                    adj[x].add(y)
                    adj[y].add(x)
        if any(len(s) > 2 for s in adj) or any(len(s) == 0 for s in adj):
            continue
        ends = [k for k in range(nn) if len(adj[k]) == 1]
        if len(ends) != 2:
            continue
        order, prev, cur = [ends[0]], -1, ends[0]
        while len(order) < nn:
            nxt = [k for k in adj[cur] if k != prev]
            if not nxt:
                break
            prev, cur = cur, nxt[0]
            order.append(cur)
        if len(order) != nn:
            continue
        prof = []
        for k in order:
            ids = np.nonzero(node == k)[0]
            prof.append((0.0 if uk[k, 0] == 0 else float(r[ids].mean()), float(t[ids].mean()), ids))
        return c, a, e1, e2, sides, prof, node
    return None


def sphere_of(prof):
    """A ball (Dead Iron's at a pipe's bend): its middle along the axis and radius, if every node is one radius
    from one point on the axis and both ends are poles."""
    if len(prof) < 5 or prof[0][0] != 0 or prof[-1][0] != 0:
        return None
    tm = (prof[0][1] + prof[-1][1]) / 2
    R = abs(prof[0][1] - prof[-1][1]) / 2
    if R < 1e-4:
        return None
    for r, t, _ in prof:
        if abs(math.hypot(r, t - tm) - R) > 0.06 * R:
            return None
    # (Round, not a capped rod whose rim lies near the circle through its ends: its widest is its radius.)
    if max(r for r, _, _ in prof) < 0.85 * R:
        return None
    return tm, R


def rebuild_piece(V, F, VA, lat, src_normals):
    """New vertices (dict of attribute arrays) and faces for the piece turned truly round."""
    c, a, e1, e2, sides, prof, node = lat
    rmax = max(p[0] for p in prof)
    N = segments(rmax)
    sph = sphere_of(prof)
    if sph:
        tm, R = sph
        s = 1 if prof[-1][1] > prof[0][1] else -1
        rings = max(8, N // 3)
        pts = []
        for i in range(rings + 1):
            th = math.pi * i / rings
            pts.append((R * math.sin(th) if 0 < i < rings else 0.0, tm - s * R * math.cos(th)))
        bands = [(pts[i], pts[i + 1], None) for i in range(rings)]
        smooth = (tm, R)
    else:
        bands = [((prof[i][0], prof[i][1]), (prof[i + 1][0], prof[i + 1][1]), (prof[i][2], prof[i + 1][2])) for i in range(len(prof) - 1)]
        smooth = None
    # Which way each band faces (out or in): from the old faces between its two nodes.
    Fn = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    piece_out = 1.0
    if smooth is None:
        pass
    else:
        cen = c + a * smooth[0]
        mids = V[F].mean(axis=1)
        piece_out = 1.0 if np.sum(np.einsum('ij,ij->i', Fn, mids - cen)) >= 0 else -1.0
    verts, faces, norms = [], [], []

    def at(r, t, ph):
        return c + a * t + (e1 * math.cos(ph) + e2 * math.sin(ph)) * r

    for (p0, p1, nodes) in bands:
        (r0, t0), (r1, t1) = p0, p1
        if r0 < TOL and r1 < TOL:
            continue
        if smooth is None:
            # The band's outward normal in its (r, t) plane, the way the old faces on it look.
            dr, dt = r1 - r0, t1 - t0
            n2 = np.array([dt, -dr])
            n2 /= np.linalg.norm(n2) + 1e-12
            ids0, ids1 = nodes
            sel = np.isin(node[F], np.concatenate([ids0, ids1])).all(axis=1)
            if sel.any():
                fn = Fn[sel].sum(axis=0)
                m = V[F[sel]].mean(axis=(0, 1))
                rho = (m - c) - a * ((m - c) @ a)
                rho = rho / (np.linalg.norm(rho) + 1e-12)
                if np.array([fn @ rho, fn @ a]) @ n2 < 0:
                    n2 = -n2
        base = len(verts)
        for j in range(N + 1):
            ph = 2 * math.pi * j / N
            for (r, t) in ((r0, t0), (r1, t1)):
                p = at(r, t, ph)
                verts.append(p)
                if smooth is None:
                    rad = e1 * math.cos(ph) + e2 * math.sin(ph)
                    norms.append(rad * n2[0] + a * n2[1])
                else:
                    q = p - (c + a * smooth[0])
                    norms.append(piece_out * q / (np.linalg.norm(q) + 1e-12))
        for j in range(N):
            i00, i01 = base + 2 * j, base + 2 * j + 1
            i10, i11 = base + 2 * (j + 1), base + 2 * (j + 1) + 1
            for tri in ((i00, i10, i11), (i00, i11, i01)):
                pa, pb, pc = (verts[k] for k in tri)
                if np.linalg.norm(np.cross(pb - pa, pc - pa)) < 1e-12:
                    continue
                want = norms[tri[0]] + norms[tri[1]] + norms[tri[2]]
                faces.append(tri if np.cross(pb - pa, pc - pa) @ want >= 0 else (tri[0], tri[2], tri[1]))
    if not faces:
        return None
    P = np.array(verts)
    out = {'POSITION': P, 'NORMAL': np.array(norms)}
    # UV0 in metres round and along it; the rest from the old piece's nearest corner.
    tt = (P - c) @ a
    ph = np.arctan2((P - c) @ e2, (P - c) @ e1)
    out['TEXCOORD_0'] = np.stack([ph * max(rmax, 1e-3), tt], 1)
    near = np.argmin(((P[:, None, :] - VA['POSITION'][None, :, :]) ** 2).sum(-1), axis=1)
    for k in VA:
        if k not in out:
            out[k] = VA[k][near]
    return out, np.array(faces, dtype=np.int64)


def work(folder, kind, write=True):
    vpath = os.path.join(folder, 'vehicle.json')
    if not os.path.exists(vpath) or kind not in MOUTHS:
        return []
    v = json.load(open(vpath))
    lines = []
    changed = False
    for e in v['parts']:
        if e['id'] not in PARTS or not e.get('file'):
            continue
        path = os.path.join(folder, e['file'])
        if not os.path.exists(path):
            continue
        g, b = read(path)
        prims = prims_of(g, b)
        piv = np.array(e.get('pivot', [0, 0, 0]), dtype=np.float64)
        mouths = [to_here(m) - piv for m in MOUTHS[kind]]
        # Every piece of every primitive, with its lathe if it is one.
        pieces = []
        for pi, p in enumerate(prims):
            tri = p['indices'].reshape(-1, 3).astype(np.int64)
            if not len(tri):
                continue
            pos = p['POSITION'].astype(np.float64)
            weld, comps = components(pos, tri)
            for ts in comps:
                vids = np.unique(tri[ts])
                if len(vids) > 3000:
                    continue
                # (Dead Iron's pipe(): a rod for each leg, their end caps' middles at each bend one point, so
                # the legs come welded into one piece. Split at those shared middles, each leg a piece.)
                subs = split_at_hubs(weld, tri, ts) if len(ts) > 8 else [ts]
                for ts2 in subs:
                    vids2 = np.unique(tri[ts2])
                    W = pos[vids2]
                    pieces.append({'prim': pi, 'tris': np.array(ts2), 'vids': vids2, 'lo': W.min(0), 'hi': W.max(0), 'lat': 'todo'})
                continue
                W = pos[vids]
                lo, hi = W.min(0), W.max(0)
                pieces.append({'prim': pi, 'tris': np.array(ts), 'vids': vids, 'lo': lo, 'hi': hi, 'lat': 'todo'})

        def lat_of(q):
            if q['lat'] == 'todo':
                p = prims[q['prim']]
                tri = p['indices'].reshape(-1, 3).astype(np.int64)[q['tris']]
                pos = p['POSITION'].astype(np.float64)
                # Welded corners of the piece.
                key = np.round(pos[q['vids']] / 1e-4).astype(np.int64)
                uk, inv = np.unique(key, axis=0, return_inverse=True)
                inv = inv.reshape(-1)
                Vw = np.zeros((len(uk), 3))
                Vw[inv] = pos[q['vids']]
                remap = {int(o): int(inv[i]) for i, o in enumerate(q['vids'])}
                Fw = np.array([[remap[int(x)] for x in f] for f in tri])
                L = lathe(Vw, Fw)
                q['lat'] = (L, Vw, Fw) if L is not None and max(pp[0] for pp in L[5]) <= MAX_R else None
            return q['lat']
        chosen = []
        seen = set()
        front = []
        for i, q in enumerate(pieces):
            if any(np.all(q['lo'] - NEAR <= m) and np.all(m <= q['hi'] + NEAR) for m in mouths):
                p = prims[q['prim']]
                W = p['POSITION'][q['vids']].astype(np.float64)
                if min(np.linalg.norm(W - m, axis=1).min() for m in mouths) <= NEAR and lat_of(q):
                    front.append(i)
                    seen.add(i)
        while front and len(chosen) < CHAIN:
            i = front.pop()
            chosen.append(i)
            q = pieces[i]
            L = q['lat'][0]
            r_here = max(pp[0] for pp in L[5])
            reach = max(0.012, 1.3 * r_here)
            Wq = prims[q['prim']]['POSITION'][q['vids']].astype(np.float64)
            for j, o in enumerate(pieces):
                if j in seen or np.any(o['lo'] > q['hi'] + reach) or np.any(o['hi'] < q['lo'] - reach):
                    continue
                Wo = prims[o['prim']]['POSITION'][o['vids']].astype(np.float64)
                if len(Wo) * len(Wq) > 4e6:
                    continue
                dmin = np.sqrt(((Wo[:, None, :] - Wq[None, :, :]) ** 2).sum(-1).min())
                # (A silencer round a pipe that runs through it: its corners are a whole radius off the pipe's.)
                inside = np.all(o['lo'] <= q['hi']) and np.all(q['lo'] <= o['hi'])
                if dmin > reach and not inside:
                    continue
                lo_ = lat_of(o)
                if not lo_:
                    continue
                r_o = max(pp[0] for pp in lo_[0][5])
                if dmin > reach:
                    # (Threaded on this pipe: its middle on the pipe's line, within the pipe's length.)
                    c, a = L[0], L[1]
                    m = Wo.mean(0) - c
                    tq = (Wq - c) @ a
                    if not (tq.min() <= m @ a <= tq.max() and np.linalg.norm(m - (m @ a) * a) <= reach):
                        continue
                if not (0.3 * r_here <= r_o <= 3.5 * r_here) and not (0.3 * r_o <= r_here <= 3.5 * r_o):
                    continue
                seen.add(j)
                front.append(j)
        few = [i for i in chosen if pieces[i]['lat'][0][4] <= FEW]
        if not few:
            continue
        lines.append('%s %s: %d exhaust pieces of %s sides' % (kind, e['id'], len(few), sorted({pieces[i]['lat'][0][4] for i in few})))
        if not write:
            continue
        # Out with the old pieces, in with the round ones (each in its own primitive).
        drop = {}
        for i in few:
            drop.setdefault(pieces[i]['prim'], []).append(pieces[i]['tris'])
        for i in few:
            q = pieces[i]
            p = prims[q['prim']]
            L, Vw, Fw = q['lat']
            VA = {k: p[k][q['vids']].astype(np.float64) for k in p if k not in ('material', 'indices', 'NORMAL', 'TEXCOORD_0', '_new')}
            got = rebuild_piece(Vw, Fw, VA, L, None)
            if not got:
                continue
            att, faces = got
            base = len(p['POSITION'])
            for k in [k for k in p if k not in ('material', 'indices', '_new')]:
                if k in p:
                    add = att[k] if k in att else np.zeros((len(att['POSITION']), p[k].shape[1]))
                    p[k] = np.vstack([p[k], add.astype(p[k].dtype)])
            p['_new'] = p.get('_new', []) + [faces.reshape(-1) + base]
        for pi, p in enumerate(prims):
            tri = p['indices'].reshape(-1, 3)
            keep = np.ones(len(tri), bool)
            for ts in drop.get(pi, []):
                keep[ts] = False
            idx = [tri[keep].reshape(-1)] + p.pop('_new', [])
            p['indices'] = np.concatenate(idx).astype(np.uint32)
            # (Corners no face uses any more go.)
            used, inv = np.unique(p['indices'], return_inverse=True)
            for k in list(p):
                if k not in ('material', 'indices'):
                    p[k] = p[k][used]
            p['indices'] = inv.reshape(-1).astype(np.uint32)
        write_glb(path, e['id'], prims, g)
        e['triangles'] = int(sum(len(q['indices']) // 3 for q in prims))
        changed = True
    if changed:
        v['triangles'] = int(sum(x.get('triangles', 0) * max(1, len((x.get('instances') or {}).get('matrices', []))) for x in v['parts']))
        with open(vpath, 'w') as fh:
            json.dump(v, fh, indent=1)
            fh.write('\n')
    return lines


STACK = 'upg_stackExhaust'
STACK_SURFACES = ('black_metal', 'raw_steel')   # its pipe, collar and clamp band; its foot plate stays


def square_stack(prims):
    """Whether a stack-exhaust upgrade's pipe is still Dead Iron's square tube: its black pipe's corners stand
    at the square's corners (x and z both a half-width off its middle), which a round pipe has none of."""
    for p in prims:
        if p['material'].get('name') != 'black_metal':
            continue
        P = p['POSITION'].astype(np.float64)
        mid = (P.min(0) + P.max(0)) / 2
        d = np.abs(P - mid)
        half = d[:, 0].max()
        return bool(np.any((np.abs(d[:, 0] - half) < 1e-3) & (np.abs(d[:, 2] - half) < 1e-3) & (half > 0.02)))
    return False


def round_stack(folder, kind, write=True):
    """A truck's stack-exhaust upgrade with Dead Iron's square pipe (the rebuilt trucks' copies, refined from it):
    its pipe, collar and band taken from the round one Tools/vehicle_upgrades/upgrades.py makes for today's
    look (the same frame), its own foot plate kept."""
    path = os.path.join(folder, 'parts', STACK + '.glb')
    if not os.path.exists(path):
        return []
    g, b = read(path)
    prims = prims_of(g, b)
    if not square_stack(prims):
        return []
    line = '%s %s: a square pipe' % (kind, STACK)
    src = os.path.join(ROOT, 'Data', 'Vehicles', kind, 'parts', STACK + '.glb')
    if not write or os.path.abspath(src) == os.path.abspath(path) or not os.path.exists(src):
        return [line]
    sg, sb = read(src)
    new = [q for q in prims_of(sg, sb) if q['material'].get('name') in STACK_SURFACES]
    if square_stack(new) or not new:
        return [line]
    keep = [q for q in prims if q['material'].get('name') not in STACK_SURFACES]
    # (Where its old pipe stood: a rebuilt truck's copy may sit elsewhere on her than today's.)
    def pipe_box(ps):
        P = np.vstack([q['POSITION'] for q in ps if q['material'].get('name') == 'black_metal']).astype(np.float64)
        return P.min(0), P.max(0)
    olo, ohi = pipe_box(prims)
    nlo, nhi = pipe_box(new)
    shift = np.array([(olo[0] + ohi[0] - nlo[0] - nhi[0]) / 2, olo[1] - nlo[1], (olo[2] + ohi[2] - nlo[2] - nhi[2]) / 2])
    for q in new:
        q['POSITION'] = (q['POSITION'].astype(np.float64) + shift).astype(np.float32)
    # (The same attributes on every primitive of the part: what the rebuilt ones carry more, from the nearest
    # corner of their own old pipe.)
    olds = {q['material'].get('name'): q for q in prims}
    for q in new:
        o = olds.get(q['material'].get('name'))
        if o is None:
            continue
        near = np.argmin(((q['POSITION'][:, None, :].astype(np.float64) - o['POSITION'][None, :, :]) ** 2).sum(-1), axis=1)
        for k in o:
            if k not in q and k not in ('material', 'indices'):
                q[k] = o[k][near]
        q['material'] = o['material']
    write_glb(path, STACK, keep + new, g)
    vpath = os.path.join(folder, 'vehicle.json')
    v = json.load(open(vpath))
    for e in v['parts']:
        if e['id'] == STACK:
            e['triangles'] = int(sum(len(q['indices']) // 3 for q in keep + new))
    v['triangles'] = int(sum(x.get('triangles', 0) * max(1, len((x.get('instances') or {}).get('matrices', []))) for x in v['parts']))
    with open(vpath, 'w') as fh:
        json.dump(v, fh, indent=1)
        fh.write('\n')
    return [line]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--out', action='append')
    ap.add_argument('--kind', action='append')
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    outs = a.out or [os.path.join(ROOT, 'Data', 'VehiclesRebuild'), os.path.join(ROOT, 'Data', 'Vehicles')]
    bad = []
    for out in outs:
        for kind in a.kind or sorted(MOUTHS):
            lines = work(os.path.join(out, kind), kind, write=not a.check)
            lines += round_stack(os.path.join(out, kind), kind, write=not a.check)
            for line in lines:
                print(('NOT ROUND ' if a.check else '') + os.path.relpath(out, ROOT) + ' ' + line)
            bad += lines
    if a.check and bad:
        sys.exit('exhausts not round: run python3 Tools/vehicles/round_exhausts.py')
    if a.check:
        print('round exhausts: every exhaust piece is round')


if __name__ == '__main__':
    main()
