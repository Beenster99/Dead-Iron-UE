#!/usr/bin/env python3
"""
The Scout's spare wheel comes off its tail door and goes on as a road wheel (the person, build 26 playtest,
7 Dec 2026: "The rear wheel on the back door of the Lochaber Scout should be removable and fit to the wheels in
case of a puncture").

    python3 Tools/vehicles/spare_wheel.py [--out Data/Vehicles]

Dead Iron drew the spare as part of the tail door. This makes it a part of its own, `spareWheel`, bolted on the
door's carrier (on: tailgate, so it comes off before the door does), and gives it and the four road wheels the
same `swap` group, "wheel_scout": any of the five goes in any empty one of the five places (the way a spark plug
goes in any empty hole, Docs/SparkPlugs.md). The game carries the tyre's air with the wheel
(DITeardownComponent: a loose wheel's "airLost" record), so a flat comes off with its wheel and the spare goes
on full.

In the old look's tail door the spare's pieces (everything wholly behind the door's skin, z < -1.83) are taken out,
and the spare's own mesh is the old right-hand road wheel turned to face back. The rebuilt look's
(Data/VehiclesRebuild/scout) is modelled by Tools/vehicles/rebuild/blender/scout.py.

Running it twice changes nothing. Frames as vehicle.json's (glTF: x her left, y up, z forward).
"""
import argparse, json, math, os, sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
from baked_parts import read, prims_of  # noqa: E402
from ancillaries import write_glb  # noqa: E402

KIND = 'scout'
SWAP = 'wheel_scout'
ROAD = ('wheel0', 'wheel1', 'wheel2', 'wheel3')
PIVOT = [-0.30, 1.00, -1.995]      # the spare's centre: on the door's carrier, its inner face on the hub plate
STUD_R, STUD_OUT = 0.0756, 0.09     # as the road wheels' studs: radius, and how far out (back, -z) of its middle
BEHIND = -1.83                      # the old door's pieces wholly behind this are the old spare


def bolts():
    out = []
    for k in range(5):
        t = 2 * math.pi * k / 5
        out.append([round(STUD_R * math.sin(t), 4), round(STUD_R * math.cos(t), 4), -STUD_OUT])
    return out


def entry(like):
    lo = [PIVOT[0] - 0.4, PIVOT[1] - 0.4, PIVOT[2] - 0.137]
    hi = [PIVOT[0] + 0.4, PIVOT[1] + 0.4, PIVOT[2] + 0.137]
    return {
        'id': 'spareWheel', 'group': 'part', 'label': 'Spare wheel', 'file': 'parts/spareWheel.glb',
        'triangles': 0, 'pivot': PIVOT, 'pivotUE': [round(PIVOT[2] * 100, 2), round(-PIVOT[0] * 100, 2), round(PIVOT[1] * 100, 2)],
        'bounds': {'min': [round(x, 4) for x in lo], 'max': [round(x, 4) for x in hi]},
        'surfaces': [dict(s) for s in like['surfaces']],
        'fixing': 'bolts', 'drawn': 'body', 'mass': like.get('mass', 25), 'grip': [0, 0, 0],
        'bolts': bolts(), 'boltOut': [0, 0, -1],
        'on': ['tailgate'], 'under': [], 'open': False, 'addon': False, 'swap': SWAP,
    }


def turned_wheel(src, dst):
    """The old right-hand wheel (outer face -x) turned to face back (-z), about its own middle."""
    g, b = read(src)
    prims = prims_of(g, b)
    # A quarter turn about y taking +x to +z (so its outer face, -x, looks back along -z).
    R = np.array([[0, 0, -1], [0, 1, 0], [1, 0, 0]], dtype=np.float64)
    for p in prims:
        for k in ('POSITION', 'NORMAL'):
            if k in p:
                p[k] = (p[k].astype(np.float64) @ R.T).astype(p[k].dtype)
    write_glb(dst, 'spareWheel', prims, g)
    return int(sum(len(p['indices']) // 3 for p in prims))


def strip_old_spare(path, pivot):
    """Take the old spare out of the old door's mesh: every piece (connected by shared corners) wholly behind
    BEHIND. Returns the triangles taken (0 once it is gone)."""
    g, b = read(path)
    prims = prims_of(g, b)
    gone = 0
    for p in prims:
        pos = p['POSITION'].astype(np.float64) + np.asarray(pivot)
        tri = p['indices'].reshape(-1, 3)
        if not len(tri):
            continue
        _, weld = np.unique(np.round(pos, 4), axis=0, return_inverse=True)
        weld = weld.reshape(-1)
        parent = list(range(weld.max() + 1))

        def find(a):
            while parent[a] != a:
                parent[a] = parent[parent[a]]
                a = parent[a]
            return a
        for a, c, d in weld[tri]:
            for x, y in ((a, c), (c, d)):
                ra, rb = find(x), find(y)
                if ra != rb:
                    parent[ra] = rb
        root = np.array([find(w) for w in weld])
        front = {r for r, z in zip(root, pos[:, 2]) if z >= BEHIND}
        keep = np.array([root[t[0]] in front for t in tri])
        gone += int((~keep).sum())
        used, idx = np.unique(tri[keep].reshape(-1), return_inverse=True)
        for k in list(p):
            if k not in ('material', 'indices'):
                p[k] = p[k][used]
        p['indices'] = idx.reshape(-1).astype(np.uint32)
    if gone:
        write_glb(path, 'tailgate', prims, g)
    return gone


def work(out):
    folder = os.path.join(out, KIND)
    vpath = os.path.join(folder, 'vehicle.json')
    v = json.load(open(vpath))
    parts = {p['id']: p for p in v['parts']}
    lines = []
    for pid in ROAD:
        if parts[pid].get('swap') != SWAP:
            parts[pid]['swap'] = SWAP
            lines.append('%s: swap %s' % (pid, SWAP))
    if 'spareWheel' not in parts:
        e = entry(parts['wheel1'])
        v['parts'].insert(v['parts'].index(parts['tailgate']) + 1, e)
        parts['spareWheel'] = e
        lines.append('spareWheel: added on the tail door')
    e = parts['spareWheel']
    mesh = os.path.join(folder, e['file'])
    if not os.path.exists(mesh):
        e['triangles'] = turned_wheel(os.path.join(folder, parts['wheel1']['file']), mesh)
        lines.append('spareWheel: mesh from wheel1, turned to face back')
    tg = parts['tailgate']
    n = strip_old_spare(os.path.join(folder, tg['file']), tg['pivot'])
    if n:
        tg['triangles'] = max(0, tg.get('triangles', 0) - n)
        lines.append('tailgate: the old spare taken out of its mesh (%d triangles)' % n)
    # (Its box and surfaces as its mesh now has them: the importer re-imports by box.)
    if os.path.exists(os.path.join(folder, tg['file'])):
        tg_g, tg_b = read(os.path.join(folder, tg['file']))
        P = np.vstack([q['POSITION'] for q in prims_of(tg_g, tg_b)]).astype(np.float64) + np.array(tg['pivot'])
        box = {'min': [round(float(x), 4) for x in P.min(0)], 'max': [round(float(x), 4) for x in P.max(0)]}
        if any(abs(a - b) > 1e-4 for k in ('min', 'max') for a, b in zip(box[k], tg['bounds'][k])):
            tg['bounds'] = box
            lines.append('tailgate: bounds as its mesh has them')
    # (Its surfaces as its mesh now has them: the old spare's rubber and steel went with it.)
    if os.path.exists(os.path.join(folder, tg['file'])):
        tg_g, _ = read(os.path.join(folder, tg['file']))
        has = {m.get('name') for m in tg_g.get('materials', [])}
        keep = [x for x in tg.get('surfaces', []) if x.get('tag') in has]
        if len(keep) != len(tg.get('surfaces', [])):
            tg['surfaces'] = keep
            lines.append('tailgate: surfaces as its mesh has them')
    if lines:
        v['triangles'] = int(sum(x.get('triangles', 0) for x in v['parts']))
        with open(vpath, 'w') as fh:
            json.dump(v, fh, indent=1)
            fh.write('\n')
    return lines


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--out', default=os.path.join(ROOT, 'Data', 'Vehicles'))
    a = ap.parse_args()
    for line in work(a.out) or ['scout: spare wheel already a part of its own']:
        print(line)


if __name__ == '__main__':
    main()
