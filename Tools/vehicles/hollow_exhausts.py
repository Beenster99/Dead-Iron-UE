#!/usr/bin/env python3
"""
Every exhaust ends in an open pipe (the person, 2 Dec 2026 playtest: "engine exhausts need to be hollow").

    python3 Tools/vehicles/hollow_exhausts.py [--out Data/Vehicles]   # open the pipe ends
    python3 Tools/vehicles/hollow_exhausts.py --check                 # fail if any end is still shut (CI)

Dead Iron drew its exhausts with three.js cylinders, which close each end with a flat disc (a fan of
triangles round a middle point), so in Unreal the tailpipes and stacks looked solid. At every exhaust's
mouth this takes that disc out and puts in its place:

- a lip: a flat ring from the pipe's outside in to its bore (WALL of the radius thick), as the disc's metal;
- the bore: the pipe's inside, going down DEPTH radii (at least MIN_DEPTH) from the mouth, in soot black;
- a black floor at the bottom of the bore, so the eye sees down a dark pipe and never through the model.

Where an exhaust ends: Dead Iron's CONFIG.vehicles.<kind>.exhaust (design frame, the smoke's own point),
and the Thane's second pipe at her other side. (The stack-exhaust upgrade is made open, and round, in its own model,
Tools/vehicle_upgrades/upgrades.py stack_exhaust.) The disc taken is the cap fan nearest that point: triangles all facing one way, all round one middle
point, all their other corners one radius from it.

Frames as baked_parts.py: vehicle.json's (glTF: x her left, z forward); Dead Iron's design frame is x her
right, -z forward, so (x, y, z) there is (-x, y, -z) here. A part's mesh is about its pivot.

The export runs this after baked_parts.py; running it twice changes nothing (an opened mouth has no disc).
"""
import argparse, json, os, sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
from baked_parts import read, prims_of  # noqa: E402
from ancillaries import write_glb  # noqa: E402

# Where each kind's exhaust ends (Dead Iron's design frame, src/config.ts CONFIG.vehicles.<kind>.exhaust at
# 64766a9; the Surveyor and the Carrier are built on the Ranger's chassis and its stack).
MOUTHS = {
    'ranger': [(1.16, 3.03, -1.44)],
    'surveyor': [(1.16, 3.03, -1.44)],
    'carrier': [(1.16, 3.03, -1.44)],
    'drover': [(1.05, 3.32, -1.15)],
    'scout': [(0.6, 0.4, 1.86)],
    'wayfarer': [(0.62, 0.42, 2.62)],
    'colossus': [(1.1, 3.3, 0.9)],
    'thane': [(0.6, 1.3, 3.84), (-0.6, 1.3, 3.84)],   # (two pipes out of her tail plate)
}
NEAR = 0.12        # m: the disc's middle no further than this from where the exhaust ends
WALL = 0.18        # the lip, as a share of the pipe's radius
DEPTH = 4.0        # the bore's depth, in radii
MIN_DEPTH = 0.12   # m
SOOT = 'black_metal'


def to_here(p):
    return np.array([-p[0], p[1], -p[2]], dtype=np.float64)


def unit(v):
    n = np.linalg.norm(v)
    return v / n if n > 1e-12 else v


def cap_fans(pos, tri):
    """Every cylinder end disc in a primitive: [(triangle numbers, middle, normal, radius, ring vertex numbers)]."""
    out = []
    key = np.round(pos, 4)
    _, weld = np.unique(key, axis=0, return_inverse=True)
    weld = weld.reshape(-1)
    nrm = np.cross(pos[tri[:, 1]] - pos[tri[:, 0]], pos[tri[:, 2]] - pos[tri[:, 0]])
    area = np.linalg.norm(nrm, axis=1)
    ok = area > 1e-12
    nrm[ok] /= area[ok, None]
    # Triangles by the welded corners they touch.
    by = {}
    for t, (a, b, c) in enumerate(tri):
        if not ok[t]:
            continue
        for v in {weld[a], weld[b], weld[c]}:
            by.setdefault(v, []).append(t)
    for v, ts in by.items():
        if len(ts) < 5:
            continue
        ts = np.array(ts)
        n = nrm[ts[0]]
        if np.min(nrm[ts] @ n) < 0.995:
            continue
        mid = pos[np.nonzero(weld == v)[0][0]]
        ring = [i for t in ts for i in tri[t] if weld[i] != v]
        d = np.linalg.norm(pos[ring] - mid, axis=1)
        if d.min() < 1e-3 or d.max() - d.min() > 0.02 * d.max() + 1e-4:
            continue
        # Flat: every corner on the disc's plane.
        if np.max(np.abs((pos[ring] - mid) @ n)) > 1e-3:
            continue
        # The ring closes all the way round (a disc, not a slice of one).
        angs = 0.0
        for t in ts:
            a, b = [pos[i] - mid for i in tri[t] if weld[i] != v][:2]
            angs += np.arccos(np.clip(unit(a) @ unit(b), -1, 1))
        if abs(angs - 2 * np.pi) > 0.05:
            continue
        out.append((ts, mid, n, float(d.mean()), sorted(set(ring), key=lambda i: np.arctan2(*_plane(pos[i] - mid, n)))))
    return out


def _plane(v, n):
    a = unit(np.cross(n, [0.0, 1.0, 0.0] if abs(n[1]) < 0.9 else [1.0, 0.0, 0.0]))
    b = np.cross(n, a)
    return v @ b, v @ a


def ring_angles(n, sides):
    a = unit(np.cross(n, [0.0, 1.0, 0.0] if abs(n[1]) < 0.9 else [1.0, 0.0, 0.0]))
    b = np.cross(n, a)
    return [(np.cos(2 * np.pi * k / sides) * a + np.sin(2 * np.pi * k / sides) * b) for k in range(sides)]


def like_vertex(p, i):
    return {k: p[k][i] for k in ('NORMAL', 'TEXCOORD_0', 'TEXCOORD_1', 'TEXCOORD_2', 'COLOR_0') if k in p}


def append(p, verts, tris):
    """Add vertices ([dict of attributes]) and triangles (indices into verts) to a primitive."""
    base = len(p['POSITION'])
    for k in ('POSITION', 'NORMAL', 'TEXCOORD_0', 'TEXCOORD_1', 'TEXCOORD_2', 'COLOR_0'):
        if k in p:
            p[k] = np.vstack([p[k], np.array([v[k] for v in verts], dtype=p[k].dtype)])
    p['indices'] = np.concatenate([p['indices'], (np.array(tris, dtype=np.int64).reshape(-1) + base).astype(np.uint32)])


def blank(p, sample):
    """A vertex of primitive p's attributes, from a sample vertex (UVs kept: box-projected in metres)."""
    v = {}
    for k in ('TEXCOORD_0', 'TEXCOORD_1', 'TEXCOORD_2'):
        if k in p:
            v[k] = sample.get(k, np.zeros(2))
    if 'COLOR_0' in p:
        v['COLOR_0'] = np.ones(p['COLOR_0'].shape[1])
    return v


def open_mouth(p, soot, fan):
    """Take the disc out of p; the lip into p, the bore and its floor into soot (a primitive, maybe p)."""
    ts, mid, n, r, ring = fan
    sample = like_vertex(p, ring[0])
    sides = max(8, len(ring))
    dirs = [d * r for d in ring_angles(n, sides)]
    r = 1.0   # (dirs carry the radius)
    ri = r * (1.0 - WALL)
    depth = max(MIN_DEPTH, DEPTH * min(np.linalg.norm(d) for d in dirs))
    keep = np.setdiff1d(np.arange(len(p['indices']) // 3), ts)
    p['indices'] = p['indices'].reshape(-1, 3)[keep].reshape(-1)
    # The lip: outer ring at the pipe's own radius, inner at the bore's, facing out of the mouth.
    lip = []
    for d in dirs:
        for rad in (r, ri):
            v = blank(p, sample)
            v['POSITION'] = (mid + d * rad).astype(np.float32)
            v['NORMAL'] = n.astype(np.float32)
            if 'COLOR_0' in p:
                v['COLOR_0'] = np.array(sample['COLOR_0'], dtype=np.float64)
            lip.append(v)
    lt = []
    for k in range(sides):
        o0, i0, o1, i1 = 2 * k, 2 * k + 1, 2 * ((k + 1) % sides), 2 * ((k + 1) % sides) + 1
        lt += [o0, o1, i1, o0, i1, i0]
    lt = _facing(lt, [v['POSITION'] for v in lip], n)
    append(p, lip, lt)
    # The bore: its wall facing in, and a floor facing out of the mouth.
    bore, bt = [], []
    for d in dirs:
        for h in (0.0, depth):
            v = blank(soot, sample)
            v['POSITION'] = (mid + d * ri - n * h).astype(np.float32)
            v['NORMAL'] = (-unit(d)).astype(np.float32)
            bore.append(v)
    for k in range(sides):
        t0, b0, t1, b1 = 2 * k, 2 * k + 1, 2 * ((k + 1) % sides), 2 * ((k + 1) % sides) + 1
        quad = [t0, b0, b1, t0, b1, t1]
        bt += _facing(quad, [v['POSITION'] for v in bore], -unit(dirs[k]) - unit(dirs[(k + 1) % sides]))
    floor_mid = blank(soot, sample)
    floor_mid['POSITION'] = (mid - n * depth).astype(np.float32)
    floor_mid['NORMAL'] = n.astype(np.float32)
    floor = [floor_mid]
    for d in dirs:
        v = blank(soot, sample)
        v['POSITION'] = (mid + d * ri - n * depth).astype(np.float32)
        v['NORMAL'] = n.astype(np.float32)
        floor.append(v)
    ft = []
    for k in range(sides):
        ft += [0, 1 + k, 1 + (k + 1) % sides]
    ft = _facing(ft, [v['POSITION'] for v in floor], n)
    if soot is p:
        append(p, bore + floor, bt + [i + len(bore) for i in ft])
    else:
        append(soot, bore + floor, bt + [i + len(bore) for i in ft])
    return 2 * sides + 2 * sides + sides


def _facing(tris, P, want):
    """The triangles wound so each faces along `want` (counter-clockwise from that side, as glTF's front)."""
    out = []
    for k in range(0, len(tris), 3):
        a, b, c = tris[k:k + 3]
        f = np.cross(np.asarray(P[b], np.float64) - P[a], np.asarray(P[c], np.float64) - P[a])
        out += [a, b, c] if f @ want >= 0 else [a, c, b]
    return out


def soot_prim(prims, like_mats):
    for q in prims:
        if q['material'].get('name') == SOOT:
            return q
    mat = like_mats.get(SOOT, {'name': SOOT})
    q = {'material': mat, 'indices': np.zeros(0, np.uint32)}
    ref = prims[0]
    for k in ('POSITION', 'NORMAL', 'TEXCOORD_0', 'TEXCOORD_1', 'TEXCOORD_2', 'COLOR_0'):
        if k in ref:
            q[k] = np.zeros((0, ref[k].shape[1]), dtype=ref[k].dtype)
    prims.append(q)
    return q


def mouths_of(kind, v):
    """Where her exhausts end, in vehicle.json's frame."""
    return [to_here(m) for m in MOUTHS.get(kind, [])]


def work(folder, kind, write, index):
    vpath = os.path.join(folder, 'vehicle.json')
    v = json.load(open(vpath))
    lines = []
    loaded = {}
    for e in v['parts']:
        path = os.path.join(folder, e['file'])
        if os.path.exists(path):
            g, bin_ = read(path)
            loaded[e['id']] = (e, g, prims_of(g, bin_), np.array(e.get('pivot', [0, 0, 0]), dtype=np.float64), path)
    mats = {m['name']: m for (_, g, _, _, _) in loaded.values() for m in g.get('materials', [])}
    touched = set()
    for at in mouths_of(kind, v):
        best = None
        for pid, (e, g, prims, piv, _) in loaded.items():
            # (Not an upgrade's own model, and not her fixtures: the Ranger's stack has its rain-cap flap
            # there, a disc of its own lying on the mouth.)
            if pid.startswith('upg_') or pid == 'fixtures':
                continue
            for pi, p in enumerate(prims):
                # (Not the soot: an opened mouth's floor is a disc there, deep in the bore.)
                if not p['indices'].size or p['material'].get('name') == SOOT:
                    continue
                pos = p['POSITION'].astype(np.float64)
                tri = p['indices'].reshape(-1, 3)
                here = at - piv
                if np.min(np.linalg.norm(pos - here, axis=1)) > NEAR + 0.15:
                    continue
                for fan in cap_fans(pos, tri):
                    d = np.linalg.norm(fan[1] - here)
                    if d <= NEAR and (best is None or d < best[0]):
                        best = (d, pid, pi, fan)
        if best is None:
            continue
        d, pid, pi, fan = best
        lines.append('%s: exhaust mouth in %s shut (%d-triangle disc, %.0f mm across, %.0f mm from its end)' % (kind, pid, len(fan[0]), fan[3] * 2000, d * 1000))
        if write:
            e, g, prims, piv, path = loaded[pid]
            p = prims[pi]
            soot = soot_prim(prims, mats)
            open_mouth(p, soot, fan)
            touched.add(pid)
    if write and touched:
        for pid in touched:
            e, g, prims, piv, path = loaded[pid]
            write_glb(path, pid, prims, g)
            e['triangles'] = int(sum(len(q['indices']) // 3 for q in prims))
            tags = {f['tag'] for f in e.get('surfaces', [])}
            if SOOT not in tags and any(q['material'].get('name') == SOOT and q['indices'].size for q in prims):
                # (As her other parts list it: tag, finish, paintable, colour, metallic, roughness.)
                like = next((f for x in v['parts'] for f in x.get('surfaces', []) if f.get('tag') == SOOT), None)
                if like is None:
                    m = mats.get(SOOT, {}).get('pbrMetallicRoughness', {})
                    like = dict(index.get(SOOT, {}), tag=SOOT, color=[round(c, 4) for c in m.get('baseColorFactor', [0.022, 0.024, 0.021])[:3]],
                                metallic=m.get('metallicFactor', 0.6), roughness=m.get('roughnessFactor', 0.6))
                e.setdefault('surfaces', []).append(dict(like))
        v['triangles'] = int(sum(x.get('triangles', 0) for x in v['parts']))
        with open(vpath, 'w') as fh:
            json.dump(v, fh, indent=1)
            fh.write('\n')
    return lines


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--out', default=os.path.join(ROOT, 'Data', 'Vehicles'))
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    index = {}
    ipath = os.path.join(a.out, 'index.json')
    if os.path.exists(ipath):
        index = json.load(open(ipath)).get('surfaces', {})
    found = []
    for kind in sorted(os.listdir(a.out)):
        if os.path.exists(os.path.join(a.out, kind, 'vehicle.json')):
            found += work(os.path.join(a.out, kind), kind, not a.check, index)
    for line in found:
        print(line)
    if a.check:
        print('hollow_exhausts: %s' % ('every exhaust mouth is open' if not found else '%d exhaust mouths still shut' % len(found)))
        sys.exit(1 if found else 0)
    print('hollow_exhausts: opened %d exhaust mouths' % len(found))


if __name__ == '__main__':
    main()
