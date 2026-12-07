"""
The Drover's own crane works out of the box (build 26 feedback, 7 Dec 2026): Dead Iron draws it baked into
her `fixtures`, the turret over her tail with its boom folded forward over her bed. This takes its pieces
out of `fixtures` into moving meshes of their own (column, boom, stage1, head; Docs/VehicleUpgrades.md
"Cranes and lifting"), and writes them on `fixtures` in vehicle.json as `moving` and `crane` (with `own`,
its numbers: no upgrade row). The game (VehicleUpgrades/DITruckCrane) mounts it on every Drover with its
remote, as a crane upgrade's.

The rope along the boom is left off: the hoist draws its own falls from the head.

Run by export_vehicles.py after round_exhausts.py; CI runs --check (nothing of the crane left in fixtures,
its meshes there). Both looks: Data/Vehicles and Data/VehiclesRebuild.
  python3 Tools/vehicles/drover_crane.py [--check] [--out Data/Vehicles]
"""
import argparse, json, math, os, sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
import baked_parts  # noqa: E402
import ancillaries  # noqa: E402
for _k in ('TEXCOORD_3', 'TEXCOORD_4', 'COLOR_1'):
    for _m in (baked_parts, ancillaries):
        if _k not in _m.ATTRS:
            _m.ATTRS.append(_k)
from baked_parts import read, prims_of  # noqa: E402
from ancillaries import write_glb  # noqa: E402
from round_exhausts import components  # noqa: E402

KIND = 'drover'
PART = 'fixtures'
# Its slewing ring's middle (glTF: x her left, y up, z forward): under the turret.
PIVOT = [0.0, 1.76, -3.5]
# The head's sheave (its middle 0.755 forward, 3.25 up): the hook's falls start just under it.
SHEAVE = (0.755, 3.25)
PITCH = 7.8          # degrees the boom rises toward its head
RUN = 1.5            # m the stage runs back into the boom (along it)
OWN = {'label': 'Drover crane', 'slew': 180, 'stow': 180, 'stages': 1, 'momentKgm': 8000, 'maxKg': 2500,
       'noLegs': 0.6, 'rigs': True}


def r4(v):
    return [round(float(x), 4) for x in v]


def which(mat, lo, hi):
    """Which piece of the crane a welded piece of fixtures is (None: not the crane's); 'rope' is left off."""
    if not (abs(lo[0]) < 0.4 and abs(hi[0]) < 0.4 and lo[1] > 1.7 and hi[2] < 1.0 and lo[2] > -4.5):
        return None
    if lo[2] > 0.45:
        return 'head'
    if mat == 'paint_frame' and lo[2] < -3.0 and hi[2] > 0.5:
        return 'rope'
    if lo[2] > -1.2 and hi[2] > 0.5:
        return 'stage1'
    if hi[2] > -3.15 or (mat == 'raw_steel' and abs(lo[0]) < 0.1):
        return 'boom'
    return 'column'


def split(prims):
    """fixtures' prims without the crane, and the crane's pieces by name (prims each, about PIVOT)."""
    keep, pieces = [], {}
    piv = np.array(PIVOT, np.float32)
    for p in prims:
        V, T = p['POSITION'], p['indices'].reshape(-1, 3)
        mat = p['material'].get('name', '')
        _, comps = components(V, T)
        mine = np.zeros(len(T), bool)
        for c in comps:
            vs = V[np.unique(T[c])]
            w = which(mat, vs.min(0), vs.max(0))
            if w is None:
                continue
            mine[c] = True
            if w == 'rope':
                continue
            q = {k: v for k, v in p.items() if k not in ('indices',)}
            used = np.unique(T[c])
            remap = np.full(len(V), -1, np.int64)
            remap[used] = np.arange(len(used))
            out = {'material': p['material'], 'indices': remap[T[c]].reshape(-1).astype(np.uint32)}
            for k, a in q.items():
                if k != 'material':
                    out[k] = a[used]
            out['POSITION'] = out['POSITION'] - piv
            pieces.setdefault(w, []).append(out)
        if mine.any():
            rest = T[~mine]
            used = np.unique(rest)
            remap = np.full(len(V), -1, np.int64)
            remap[used] = np.arange(len(used))
            q = {'material': p['material'], 'indices': remap[rest].reshape(-1).astype(np.uint32)}
            for k, a in p.items():
                if k not in ('material', 'indices'):
                    q[k] = a[used]
            keep.append(q)
        else:
            keep.append(p)
    # (One prim per material in each piece.)
    for w, ps in pieces.items():
        by = {}
        for p in ps:
            by.setdefault(p['material'].get('name', ''), []).append(p)
        merged = []
        for _, same in by.items():
            out, n = {'material': same[0]['material']}, 0
            idx = []
            for p in same:
                idx.append(p['indices'] + n)
                n += len(p['POSITION'])
            out['indices'] = np.concatenate(idx)
            for k in same[0]:
                if k not in ('material', 'indices') and all(k in p for p in same):
                    out[k] = np.concatenate([p[k] for p in same])
            merged.append(out)
        pieces[w] = merged
    return keep, pieces


def crane_block():
    t = math.tan(math.radians(PITCH))
    reach_max = SHEAVE[0] - PIVOT[2]
    run_h = RUN * math.cos(math.radians(PITCH))
    pin = SHEAVE[1] - PIVOT[1]
    return {'pivot': PIVOT, 'pinHeight': round(pin, 4), 'drop': 0.08, 'reach': [round(reach_max - run_h, 3), round(reach_max, 3)],
            'pitch': PITCH, 'modelOut': True, 'own': OWN, 'travel': round(run_h, 3),
            'post': round(pin, 3), 'note': 'stowed folded forward over her bed (stow 180); rises %.3f m per m out' % t}


def work(folder, write=True):
    vj = os.path.join(folder, KIND, 'vehicle.json')
    if not os.path.exists(vj):
        return []
    man = json.load(open(vj))
    part = next(p for p in man['parts'] if p['id'] == PART)
    path = os.path.join(folder, KIND, part['file'])
    g, b = read(path)
    prims = prims_of(g, b)
    keep, pieces = split(prims)
    problems = []
    if not write:
        if pieces:
            problems.append('%s: %s still has the crane baked in (%s): run Tools/vehicles/drover_crane.py' % (folder, PART, ', '.join(sorted(pieces))))
        for m in part.get('moving', []):
            if not os.path.exists(os.path.join(folder, KIND, m['file'])):
                problems.append('%s: %s missing' % (folder, m['file']))
        if not part.get('moving') or 'own' not in part.get('crane', {}):
            problems.append('%s: %s has no moving crane in vehicle.json' % (folder, PART))
        return problems
    if not pieces:
        print('%s: crane already out of %s' % (folder, PART))
        return []
    want = ('column', 'boom', 'stage1', 'head')
    missing = [w for w in want if w not in pieces]
    if missing:
        return ['%s: crane pieces not found in %s: %s' % (folder, PART, missing)]
    write_glb(path, PART, keep, g)
    V = np.concatenate([p['POSITION'] for p in keep])
    part['triangles'] = int(sum(len(p['indices']) // 3 for p in keep))
    part['bounds'] = {'min': r4(V.min(0)), 'max': r4(V.max(0))}
    surf = {s['tag']: s for s in part.get('surfaces', [])}
    left = {p['material'].get('name', '') for p in keep}
    part['surfaces'] = [s for s in part.get('surfaces', []) if s['tag'] in left]
    moving = []
    for w in want:
        f = 'parts/crane_%s.glb' % w
        write_glb(os.path.join(folder, KIND, f), 'crane_' + w, pieces[w], g)
        tags = [p['material'].get('name', '') for p in pieces[w]]
        moving.append({'name': w, 'mesh': 'crane_' + w, 'file': f, 'triangles': int(sum(len(p['indices']) // 3 for p in pieces[w])),
                       'pivot': PIVOT, 'pivotUE': r4([PIVOT[2] * 100, -PIVOT[0] * 100, PIVOT[1] * 100]),
                       'surfaces': [surf[t] for t in tags if t in surf]})
    part['moving'] = moving
    part['crane'] = crane_block()
    with open(vj, 'w') as fh:
        fh.write(json.dumps(man, indent=1) + '\n')
    print('%s: crane out of %s (%s), %d triangles left' % (folder, PART, ', '.join('%s %d' % (m['name'], m['triangles']) for m in moving), part['triangles']))
    return []


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true')
    ap.add_argument('--out', action='append')
    a = ap.parse_args()
    folders = a.out or [os.path.join(ROOT, 'Data', 'Vehicles'), os.path.join(ROOT, 'Data', 'VehiclesRebuild')]
    problems = []
    for f in folders:
        problems += work(f, not a.check)
    for p in problems:
        print('FAIL', p)
    sys.exit(1 if problems else 0)


if __name__ == '__main__':
    main()
