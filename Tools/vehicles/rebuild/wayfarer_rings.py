#!/usr/bin/env python3
"""
The Wayfarer's two towing rings at its dumb irons hang behind the bumper's face, not out past it (the person,
15 Dec 2026: "these sort of hooks (the circular ones) need to not overhang the bumper").

    python3 Tools/vehicles/rebuild/wayfarer_rings.py [--check]

Dead Iron's export left each ring in the `fixed` mesh lying flat through its lug at the dumb iron's end, so it
stuck 8.5 cm out in front of the bumper (z 2.125-2.215 against a face at 2.13). This turns each ring down
about its lug, as a ring hangs from its eye: upright across the truck, its top through the lug, its front
flush with the bumper's face and the dumb iron's end. (The bumper's own two towing eyes are in its Blender
script, detail_bumper.)

`fixed` can't be made again by its Blender script (carry_fixed re-imports the current mesh), so this edits
the .glb in place: each ring's vertices and normals are turned (a rotation, so UVs stay). Running it twice
changes nothing: once turned, no ring lies flat. --check fails if one does.
"""
import argparse
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'Tools', 'vehicles'))
sys.path.insert(0, HERE)
from baked_parts import read, write_raw  # noqa: E402
from wayfarer_bars import islands  # noqa: E402

KIND = 'wayfarer'
FACE = 2.13          # the bumper's front face and the dumb irons' ends (z)
LUG_Y = 0.451        # the lug's middle height: the ring's top passes through it
# Each ring as it lay: (x middle, the box it lies in).
RINGS = [(+0.42, ((0.37, 0.43, 2.12), (0.47, 0.47, 2.22))),
         (-0.42, ((-0.47, 0.43, 2.12), (-0.37, 0.47, 2.22)))]
# Turned a quarter about x: the ring's length along her (z) goes up (y), its thickness (y) goes back (-z).
R = np.array([[1.0, 0.0, 0.0], [0.0, 0.0, 1.0], [0.0, -1.0, 0.0]])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true')
    args = ap.parse_args()
    folder = os.path.join(ROOT, 'Data', 'Vehicles', KIND)
    with open(os.path.join(folder, 'vehicle.json')) as f:
        e = next(p for p in json.load(f)['parts'] if p['id'] == 'fixed')
    path = os.path.join(folder, e['file'])
    pivot = np.array(e['pivot'], dtype=np.float64)
    g, bin_ = read(path)
    found = 0
    for mesh in g['meshes']:
        for p in mesh['primitives']:
            mat = g['materials'][p['material']].get('name', '') if 'material' in p else ''
            if mat != 'raw_steel':
                continue
            acc = {}
            for k in ('POSITION', 'NORMAL'):
                a = g['accessors'][p['attributes'][k]]
                v = g['bufferViews'][a['bufferView']]
                off = v.get('byteOffset', 0) + a.get('byteOffset', 0)
                acc[k] = (a, off, np.frombuffer(bytes(bin_), np.float32, a['count'] * 3, off).reshape(-1, 3).astype(np.float64))
            pos, nrm = acc['POSITION'][2], acc['NORMAL'][2]
            ia = g['accessors'][p['indices']]
            iv = g['bufferViews'][ia['bufferView']]
            dt = {5125: np.uint32, 5123: np.uint16, 5121: np.uint8}[ia['componentType']]
            tri = np.frombuffer(bytes(bin_), dt, ia['count'],
                                iv.get('byteOffset', 0) + ia.get('byteOffset', 0)).astype(np.int64).reshape(-1, 3)
            world = pos + pivot
            changed = False
            for x, (lo, hi) in RINGS:
                for vs in islands(world, tri):
                    q = world[vs]
                    a, b = q.min(0), q.max(0)
                    if not (np.all(a >= lo) and np.all(b <= hi)):
                        continue
                    ext = b - a
                    if ext[1] > 0.5 * ext[2]:      # already upright
                        continue
                    found += 1
                    c = (a + b) / 2
                    major = (ext[2] - ext[1]) / 2   # the ring's middle radius (its width less its bar)
                    bar = ext[1] / 2
                    new_c = np.array([c[0], LUG_Y - major, FACE - bar])
                    world[vs] = (q - c) @ R.T + new_c
                    nrm[vs] = nrm[vs] @ R.T
                    changed = True
            if changed and not args.check:
                for k, arr in (('POSITION', world - pivot), ('NORMAL', nrm)):
                    a, off, _ = acc[k]
                    data = arr.astype(np.float32)
                    bin_[off:off + data.nbytes] = data.tobytes()
                    if k == 'POSITION':
                        a['min'] = data.min(0).astype(float).tolist()
                        a['max'] = data.max(0).astype(float).tolist()
    if args.check:
        if found:
            print('OVERHANG: %d towing ring(s) still lie flat out past the bumper: run %s'
                  % (found, os.path.relpath(__file__, ROOT)))
            sys.exit(1)
        print('wayfarer_rings: its towing rings hang behind the bumper face')
        return
    if found:
        write_raw(path, g, bin_)
        print('wayfarer_rings: hung %d towing ring(s) from their lugs' % found)
    else:
        print('wayfarer_rings: nothing to do')


if __name__ == '__main__':
    main()
