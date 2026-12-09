#!/usr/bin/env python3
"""
Only a truck's tail lamps light up red (the person, 0.13.0 playtest: "brake light inside cabin and on grille of
Surveyor III").

    python3 Tools/vehicles/red_lenses.py           # retag every red lens that isn't a tail lamp
    python3 Tools/vehicles/red_lenses.py --check   # fail if one is left (CI)

The game lights every `lamp_red` slot of every part but `fixtures` (her dash's warning lamps) as her tail and brake
lamps (Vehicle/DITruckLamps). Some red pieces carried over from Dead Iron's meshes were exported as red lens too:
a red knob in the Ranger-chassis cabs (Ranger, Carrier, Surveyor) and in the Scout's and Wayfarer's, a red cap
in the Surveyor's engine bay seen through its grille, the Drover's cab lamps. Lit with the brakes, they shone
inside the cab and through the grille.

A red piece is a tail lamp where it sits behind the middle of her axles (every real one is at her back); any
other is made `knob_red` (red plastic, not lit), its own slot in the part. Kept on purpose (KEEP): the
Surveyor's rear clearance lamps high on its cab back. Primitives are split by the piece, every vertex attribute
kept; vehicle.json's surfaces follow. A part changed here needs its wear baked again
(Tools/vehicles/wear/bake_wear.py <kind> --only <part>) and the truck imported again on the PC.
"""
import argparse, json, os, sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
VEH = os.path.join(ROOT, 'Data', 'Vehicles')
sys.path.insert(0, HERE)
import wipers as W  # noqa: E402  (its .glb reading and writing)

RED, KNOB = 'lamp_red', 'knob_red'
SKIP_PARTS = {'fixtures'}                  # (her dash's warning lamps: the game leaves that part's red alone)
KEEP = {('surveyor', 'cabBack')}           # (rear clearance lamps on the cab's back corners)
KNOB_LOOK = {'name': KNOB, 'pbrMetallicRoughness': {'baseColorFactor': [0.42, 0.02, 0.015, 1.0], 'metallicFactor': 0.0, 'roughnessFactor': 0.35}}


def tag_of(m):
    return m.get('name', '').split('.')[0]


def middle(v):
    zs = [p['pivot'][2] for p in v['parts'] if 'wheel' in p and not p.get('addon')]
    return (min(zs) + max(zs)) * 0.5 if zs else None


def plan_part(kind, v, e, mid):
    """The part's new .glb bytes (None if it has nothing to change) and how many red pieces it retags."""
    path = os.path.join(VEH, kind, e['file'])
    j, b = W.read_glb(path)
    if not any(tag_of(m) == RED for m in j.get('materials', [])):
        return None, 0
    prims, moved = [], 0
    knob = None
    for mi, m in enumerate(j['meshes']):
        for pj in m['primitives']:
            attrs = {n: (W.accessor(j, b, ai).copy(), j['accessors'][ai]) for n, ai in pj['attributes'].items()}
            idx = W.accessor(j, b, pj['indices']).reshape(-1).astype(np.int64)
            if 'material' not in pj or tag_of(j['materials'][pj['material']]) != RED:
                prims.append((mi, pj, attrs, idx))
                continue
            pos = attrs['POSITION'][0].astype(float) + np.array(e['pivot'])
            tri = idx.reshape(-1, 3)
            keep_t, knob_t = [], []
            for piece in W.pieces(idx, pos):
                z = pos[tri[piece].reshape(-1)][:, 2].mean()
                (keep_t if z < mid else knob_t).extend(piece)
            if not knob_t:
                prims.append((mi, pj, attrs, idx))
                continue
            moved += 1
            if knob is None:
                names = [tag_of(x) for x in j['materials']]
                if KNOB in names:
                    knob = names.index(KNOB)
                else:
                    j['materials'].append(dict(KNOB_LOOK))
                    knob = len(j['materials']) - 1
            if keep_t:
                prims.append((mi, pj, attrs, tri[sorted(keep_t)].reshape(-1)))
            prims.append((mi, dict(pj, material=knob), attrs, tri[sorted(knob_t)].reshape(-1)))
    if not moved:
        return None, 0
    # (Each primitive keeps every vertex; the unused ones cost nothing drawn and keep the attributes whole.)
    return W.write_glb(j, prims), moved


def surfaces(e, data, index):
    n = int.from_bytes(data[12:16], 'little')
    tags = {tag_of(m) for m in json.loads(data[20:20 + n])['materials']}
    out = [s for s in e['surfaces'] if s['tag'] in tags]
    if KNOB in tags and not any(s['tag'] == KNOB for s in out):
        out.append(dict(index[KNOB]))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    index = json.load(open(os.path.join(VEH, 'index.json')))
    index = index.get('surfaces', index)
    found = []
    for kind in sorted(os.listdir(VEH)):
        vpath = os.path.join(VEH, kind, 'vehicle.json')
        if not os.path.exists(vpath):
            continue
        v = json.load(open(vpath))
        mid = middle(v)
        if mid is None:
            continue
        changed = False
        for e in v['parts']:
            if e['id'] in SKIP_PARTS or (kind, e['id']) in KEEP or not any(s['tag'] == RED for s in e.get('surfaces', [])):
                continue
            data, moved = plan_part(kind, v, e, mid)
            if data is None:
                continue
            found.append('%s %s: %d red lens slot(s) not at its back' % (kind, e['id'], moved))
            if a.check:
                continue
            with open(os.path.join(VEH, kind, e['file']), 'wb') as f:
                f.write(data)
            e['surfaces'] = surfaces(e, data, index)
            changed = True
        if changed:
            with open(vpath, 'w') as f:
                f.write(json.dumps(v, indent=1) + '\n')
    for x in found:
        print('red_lenses:', x)
    if a.check:
        print('red_lenses: %s' % ('FAIL (run python3 Tools/vehicles/red_lenses.py)' if found else 'every red lens is a tail lamp'))
        sys.exit(1 if found else 0)
    print('red_lenses: %d part(s) retagged' % len(found))


if __name__ == '__main__':
    main()
