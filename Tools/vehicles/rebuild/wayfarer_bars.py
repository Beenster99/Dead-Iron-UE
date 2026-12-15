#!/usr/bin/env python3
"""
The Wayfarer's black side carriers on its body, not its windows (the person, 15 Dec 2026: "The black
carrier bars should be mounted to the vehicle side not the windows").

    python3 Tools/vehicles/rebuild/wayfarer_bars.py [--check]

Dead Iron's export put the carriers (an arm out from the body, an upright at its end, a mount block and two
clamp plates at its root) in the `fixtures` mesh at window height: the left pair's arms at y 1.31, the right
front one at 1.25, both above the waist (BELT 1.218), so they stood out of the glass, and their mount blocks
sat inside the body. This lowers each such carrier until its upright's top is just under the waist (1.205)
and slides its block and clamp plates out through the skin (x 0.899-0.905), so each bolts to the panel
below the windows. The right rear carrier is already below the waist and is left alone.

`fixtures` can't be made again by its Blender script (carry_fixtures re-imports the current mesh), so this
edits the .glb in place: only vertex positions move (a straight shift, so normals and UVs stay). Running it
twice changes nothing: once moved, no carrier is left above the waist. --check fails if one is.
"""
import argparse
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'Tools', 'vehicles'))
from baked_parts import read, write_raw  # noqa: E402

KIND = 'wayfarer'
TOP = 1.205        # an upright's top, just under the waist
SKIN = 0.905       # the side skin's outer face (|x|)
# (side, z range, y range) of each carrier that stands at window height, in vehicle.json's frame.
CARRIERS = [(+1, (-2.36, -1.94), (1.29, 1.40)),
            (-1, (-1.58, -1.52), (1.24, 1.32))]


def islands(pos, tri):
    """Connected pieces of a primitive: each a list of its vertex indices (joined where positions meet)."""
    _, inv = np.unique(np.round(pos, 5), axis=0, return_inverse=True)
    inv = inv.reshape(-1)
    par = list(range(inv.max() + 1))

    def f(x):
        while par[x] != x:
            par[x] = par[par[x]]
            x = par[x]
        return x
    for a, b, c in inv[tri]:
        ra = f(a)
        par[f(b)] = ra
        par[f(c)] = ra
    root = np.array([f(x) for x in inv])
    return [np.nonzero(root == r)[0] for r in np.unique(root)]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true')
    args = ap.parse_args()
    folder = os.path.join(ROOT, 'Data', 'Vehicles', KIND)
    with open(os.path.join(folder, 'vehicle.json')) as f:
        e = next(p for p in json.load(f)['parts'] if p['id'] == 'fixtures')
    path = os.path.join(folder, e['file'])
    pivot = np.array(e['pivot'], dtype=np.float64)
    g, bin_ = read(path)
    found = []
    for mesh in g['meshes']:
        for p in mesh['primitives']:
            mat = g['materials'][p['material']].get('name', '') if 'material' in p else ''
            if mat != 'black_metal':
                continue
            pa = g['accessors'][p['attributes']['POSITION']]
            view = g['bufferViews'][pa['bufferView']]
            off = view.get('byteOffset', 0) + pa.get('byteOffset', 0)
            pos = np.frombuffer(bytes(bin_), np.float32, pa['count'] * 3, off).reshape(-1, 3).copy()
            ia = g['accessors'][p['indices']]
            iv = g['bufferViews'][ia['bufferView']]
            dt = {5125: np.uint32, 5123: np.uint16, 5121: np.uint8}[ia['componentType']]
            tri = np.frombuffer(bytes(bin_), dt, ia['count'],
                                iv.get('byteOffset', 0) + ia.get('byteOffset', 0)).astype(np.int64).reshape(-1, 3)
            world = pos + pivot
            pieces = islands(world, tri)
            moved = False
            for side, (z0, z1), (y0, y1) in CARRIERS:
                mine = []
                for vs in pieces:
                    lo, hi = world[vs].min(0), world[vs].max(0)
                    if lo[2] >= z0 and hi[2] <= z1 and lo[1] >= y0 and hi[1] <= y1 and min(side * lo[0], side * hi[0]) > 0.8:
                        mine.append(vs)
                if not mine:
                    continue
                found.append((side, z0, z1, len(mine)))
                top = max(world[vs][:, 1].max() for vs in mine)
                dy = TOP - top
                inside = [vs for vs in mine if (side * world[vs][:, 0]).max() < SKIN]    # block and clamps
                shift = SKIN - min((side * world[vs][:, 0]).min() for vs in inside) if inside else 0.0
                for vs in mine:
                    pos[vs, 1] += dy
                    if any(vs is w for w in inside):
                        pos[vs, 0] += side * shift
                moved = True
            if moved and not args.check:
                bin_[off:off + pos.nbytes] = pos.astype(np.float32).tobytes()
                pa['min'] = pos.min(0).astype(float).tolist()
                pa['max'] = pos.max(0).astype(float).tolist()
    if args.check:
        if found:
            for side, z0, z1, n in found:
                print('ABOVE THE WAIST: %s carrier at z %.2f..%.2f (%d pieces): run %s'
                      % ('left' if side > 0 else 'right', z0, z1, n, os.path.relpath(__file__, ROOT)))
            sys.exit(1)
        print('wayfarer_bars: every side carrier is on the body below the windows')
        return
    if found:
        write_raw(path, g, bin_)
        print('wayfarer_bars: lowered %d carrier(s) onto the body' % len(found))
    else:
        print('wayfarer_bars: nothing to do')


if __name__ == '__main__':
    main()
