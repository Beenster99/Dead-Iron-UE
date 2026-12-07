#!/usr/bin/env python3
"""
Where each truck's rear-view mirror glass is, for the working mirrors (the person, build 26 playtest, 7 Dec 2026:
"rear view mirrors on Scout should work"; Source/DeadIron/Vehicle/DITruckMirrors).

    python3 Tools/vehicles/mirror_glass.py            # write Data/Mirrors/glass.json
    python3 Tools/vehicles/mirror_glass.py --check    # fail if it is not as the meshes say (CI)

For every mirrorL / mirrorR of every kind, in Dead Iron's look (Data/Vehicles) and the rebuilt look
(Data/Vehicles): the glass is the biggest flat face of the mirror's mesh that looks back (glTF -z, the way
she doesn't face), the outermost of the big ones, and the faces in its plane beside it. Written in the part's own frame (vehicle.json's, about its
pivot, metres): its middle, the way it looks (out of the glass), its two edges' directions and half lengths.
"""
import argparse, glob, json, os, sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
from baked_parts import read, prims_of  # noqa: E402

OUT = os.path.join(ROOT, 'Data', 'Mirrors', 'glass.json')
LOOKS = {'rebuild': os.path.join(ROOT, 'Data', 'Vehicles')}   # (one look now: every truck is the rebuild, and the game asks for "rebuild")


def glass_of(path):
    g, b = read(path)
    tris = []
    for p in prims_of(g, b):
        pos = p['POSITION'].astype(np.float64)
        t = p['indices'].reshape(-1, 3)
        if len(t):
            tris.append(pos[t])
    if not tris:
        return None
    T = np.concatenate(tris)
    n = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0])
    area = np.linalg.norm(n, axis=1) / 2
    ok = area > 1e-9
    n[ok] /= (2 * area[ok])[:, None]
    back = ok & (n[:, 2] < -0.7)
    if not back.any():
        return None
    # (The outermost of the big ones: a shell's face behind the glass can be bigger than the glass.)
    big = back & (area > 0.3 * area[back].max())
    i = int(np.argmax(np.where(big, (T[:, 0] * n).sum(1), -1e9)))
    N, P0 = n[i], T[i, 0]
    same = back & (n @ N > 0.995) & (np.abs((T[:, 0] - P0) @ N) < 0.0005) & (area > 0.2 * area[i])
    pts = T[same].reshape(-1, 3)
    # Its edges: across (her left-right, in the plane) and up the plane.
    up = np.array([0.0, 1.0, 0.0])
    a = np.cross(up, N)
    a /= np.linalg.norm(a)
    u = np.cross(N, a)
    xa, xu = (pts - P0) @ a, (pts - P0) @ u
    mid = P0 + a * (xa.min() + xa.max()) / 2 + u * (xu.min() + xu.max()) / 2
    r = lambda v: [round(float(x), 4) for x in v]  # noqa: E731
    return {'mid': r(mid), 'out': r(N), 'across': r(a), 'up': r(u),
            'half': [round(float(xa.max() - xa.min()) / 2, 4), round(float(xu.max() - xu.min()) / 2, 4)]}


def make():
    out = {'_note': __doc__.strip().split('\n\n')[0] + ' Made by Tools/vehicles/mirror_glass.py.'}
    for look, root in LOOKS.items():
        kinds = {}
        for vp in sorted(glob.glob(os.path.join(root, '*', 'vehicle.json'))):
            v = json.load(open(vp))
            for e in v['parts']:
                if e['id'] not in ('mirrorL', 'mirrorR') or not e.get('file'):
                    continue
                path = os.path.join(os.path.dirname(vp), e['file'])
                if os.path.exists(path):
                    gl = glass_of(path)
                    if gl:
                        kinds.setdefault(v['kind'], {})[e['id']] = gl
        out[look] = kinds
    return json.dumps(out, indent=1) + '\n'


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    text = make()
    if a.check:
        if not os.path.exists(OUT) or open(OUT).read() != text:
            sys.exit('Data/Mirrors/glass.json is not as the mirror meshes say: run python3 Tools/vehicles/mirror_glass.py')
        print('mirror glass: as the meshes say')
        return
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    open(OUT, 'w').write(text)
    print('mirror glass: written', OUT)


if __name__ == '__main__':
    main()
