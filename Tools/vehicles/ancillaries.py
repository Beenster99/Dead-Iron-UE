#!/usr/bin/env python3
"""
Cuts each engine's fittings out of the meshes Dead Iron draws them in, as parts of their own
(Shed Shop, stages SP2 and SP3).

    python3 Tools/vehicles/ancillaries.py [--out Data/Vehicles] [--check] [--islands <kind>]

Dead Iron draws an injection pump, a lift pump, a fuel filter and a dynamo or alternator on every
engine, but as pieces of two big meshes: the `engine` part and her `fixed` frame. Its catalogue has a
slot for each (injection, fuelPump, fuelFilter, charging) and the truck sim knows them, yet nothing
can be pointed at, unbolted or carried. This finds each fitting's pieces in those meshes (every
connected piece whose middle lies in a box round where Dead Iron's drawing puts the fitting: FITTINGS
below, from src/view/truck/*.ts at 64766a9), takes them out of the mesh they were in, and writes each
as `parts/<slot>.glb` with an entry in vehicle.json like any part's. Her fan becomes a part too.

Each hangs `on` her engine: it comes off before the engine does and goes back after it, and is got at
with her bonnet open. Run by the export after itself (and before running_gear.py); running it twice
changes nothing (a kind that already has the parts is left alone). The Thane's engine is not a part,
so hers stay as drawn.

Frames: vehicle.json's (glTF: metres, y up, x her left, z forward). Dead Iron's drawing frame is
x her right, -z forward: a point (x, y, z) there is (-x, y, -z) here.
"""
import argparse, json, os, struct, sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))


def di(x, y, z):
    """A point of Dead Iron's drawing frame, in vehicle.json's."""
    return (-x, y, -z)


def box(c, hx, hy, hz):
    return ([c[0] - hx, c[1] - hy, c[2] - hz], [c[0] + hx, c[1] + hy, c[2] + hz])


# What each fitting is, whatever the kind.
WHAT = {
    'injection': {'label': 'Injection pump', 'bolts': 3},
    'fuelPump': {'label': 'Fuel lift pump', 'bolts': 2},
    'fuelFilter': {'label': 'Fuel filter', 'bolts': 2},
    'charging': {'label': None, 'bolts': 2},   # "Dynamo" or "Alternator": the kind's own (Data/Sim/Vehicles slots)
    'fan': {'label': 'Cooling fan', 'bolts': 4},
}

# Per kind: where each fitting is drawn (boxes in vehicle.json's frame; a piece of the `engine` or
# `fixed` mesh whose middle is inside one is the fitting's).
def ranger_like():
    p, gen, lift, flt = di(-0.31, 1.26, -2.36), di(0.3, 1.3, -2.56), di(-0.24, 1.1, -2.02), di(-0.36, 1.52, -1.7)
    return {
        # The in-line pump, its governor behind it, its bracket to the block and its six delivery unions.
        'injection': [box(p, 0.08, 0.13, 0.22), box((p[0], p[1] - 0.01, p[2] - 0.24), 0.09, 0.1, 0.1), box((p[0] - 0.1, p[1] - 0.05, p[2]), 0.06, 0.05, 0.14)],
        'fuelPump': [box(lift, 0.07, 0.11, 0.07)],
        'fuelFilter': [box((flt[0], flt[1] - 0.01, flt[2]), 0.08, 0.13, 0.08)],
        # The dynamo, its pulley at the fan's belt and its strap to the block.
        'charging': [box(gen, 0.075, 0.075, 0.12), box((gen[0], gen[1], 2.73), 0.06, 0.06, 0.03), box((gen[0] + 0.06, gen[1] + 0.05, gen[2] - 0.02), 0.08, 0.04, 0.05)],
    }


def sp(x0, x1, y0, y1, z0, z1, pad=0.02):
    """A box given as Dead Iron's drawing gives a span (its frame), a little bigger."""
    xs, zs = sorted((-x0, -x1)), sorted((-z0, -z1))
    return ([xs[0] - pad, min(y0, y1) - pad, zs[0] - pad], [xs[1] + pad, max(y0, y1) + pad, zs[1] + pad])


def at(x, y, z, r, half_len=None, axis='z'):
    """A box round a ball of radius r at a point of Dead Iron's frame, or a drum along z (or y) of that half length."""
    h = [r, r, r]
    if half_len is not None:
        h['xyz'.index(axis)] = half_len
    return sp(x - h[0], x + h[0], y - h[1], y + h[1], z - h[2], z + h[2])


FITTINGS = {
    'ranger': ranger_like(), 'surveyor': ranger_like(), 'carrier': ranger_like(),
    # scout.ts scoutEngineParts: a rotary pump, the lift pump's ball, the filter on the bulkhead, the dynamo.
    'scout': {
        'injection': [at(-0.22, 0.8, -1.2, 0.065, 0.09), at(-0.22, 0.8, -1.07, 0.045, 0.03)],
        'fuelPump': [at(-0.18, 0.7, -1.0, 0.045)],
        'fuelFilter': [at(-0.3, 0.95, -0.58, 0.05, 0.08, 'y'), sp(-0.36, -0.24, 1.025, 1.063, -0.64, -0.5)],
        'charging': [at(0.22, 0.84, -1.36, 0.055, 0.085)],
    },
    # wayfarer.ts wayfarerEngineParts: the pump low on her left bank, the filter on the cowl, the alternator.
    'wayfarer': {
        'injection': [sp(-0.4, -0.3, 0.76, 0.94, -1.42, -1.04), at(-0.35, 0.86, -0.98, 0.06)],
        'fuelPump': [at(-0.30, 0.74, -1.12, 0.045)],
        'fuelFilter': [at(-0.42, 0.995, -0.66, 0.052, 0.08, 'y'), sp(-0.48, -0.36, 1.07, 1.108, -0.72, -0.6)],
        'charging': [at(0.28, 0.74, -1.66, 0.06, 0.075)],
    },
    # colossus.ts colossusEngineParts: the big in-line pump and the filter (no lift pump or dynamo is drawn on her).
    'colossus': {
        'injection': [sp(-0.5, -0.3, 1.25, 1.55, -2.9, -2.0)],
        'fuelFilter': [at(-0.5, 1.79, -1.7, 0.055, 0.07, 'y'), sp(-0.5, -0.3, 1.78, 1.82, -1.72, -1.68)],
    },
    # drover.ts droverEngineParts: pump and governor, the lift pump, twin filters, the alternator.
    'drover': {
        'injection': [sp(-0.41, -0.27, 1.0, 1.2, -2.38, -1.86), at(-0.34, 1.12, -1.8, 0.09)],
        'fuelPump': [at(-0.27, 0.98, -2.0, 0.065)],
        'fuelFilter': [sp(-0.49, -0.35, 1.19, 1.42, -1.65, -1.36)],
        'charging': [at(0.36, 0.98, -2.25, 0.08, 0.13)],
    },
}


# ---------------------------------------------------------------------------------------------
# .glb as the exporter writes it (Tools/vehicles/exporter/glb.ts): one node, one mesh, a primitive a
# surface; POSITION, NORMAL, TEXCOORD_0..2, COLOR_0 as floats, 32-bit indices.

def read_glb(path):
    raw = open(path, 'rb').read()
    n = struct.unpack('<I', raw[12:16])[0]
    g = json.loads(raw[20:20 + n])
    bin0 = raw[20 + n + 8:]
    prims = []
    for p in g['meshes'][0]['primitives']:
        d = {'material': g['materials'][p['material']]}
        for name, acc in list(p['attributes'].items()) + [('indices', p['indices'])]:
            a = g['accessors'][acc]
            v = g['bufferViews'][a['bufferView']]
            comps = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}[a['type']]
            dt = np.float32 if a['componentType'] == 5126 else np.uint32
            arr = np.frombuffer(bin0, dtype=dt, count=a['count'] * comps, offset=v.get('byteOffset', 0))
            d[name] = arr.reshape(-1, comps).copy() if comps > 1 else arr.copy()
        prims.append(d)
    return g, prims


ATTRS = ['POSITION', 'NORMAL', 'TEXCOORD_0', 'TEXCOORD_1', 'TEXCOORD_2', 'COLOR_0']


def write_glb(path, name, prims, like):
    """prims: as read_glb's. `like`: the glTF the pieces came from (asset, extras)."""
    chunks, views, accs, mats, out_prims = [], [], [], [], []
    off = 0

    def add(arr, target, kind, minmax=False):
        nonlocal off
        b = np.ascontiguousarray(arr).tobytes()
        pad = (4 - len(b) % 4) % 4
        views.append({'buffer': 0, 'byteOffset': off, 'byteLength': len(b), 'target': target})
        chunks.append(b + b'\0' * pad)
        off += len(b) + pad
        a = {'bufferView': len(views) - 1, 'componentType': 5126 if arr.dtype == np.float32 else 5125, 'count': int(arr.shape[0]), 'type': kind}
        if minmax:
            a['min'] = [float(x) for x in arr.min(axis=0)]
            a['max'] = [float(x) for x in arr.max(axis=0)]
        accs.append(a)
        return len(accs) - 1

    for p in prims:
        if p['indices'].size == 0:
            continue
        at = {}
        for k in ATTRS:
            if k in p:
                at[k] = add(p[k].astype(np.float32), 34962, {2: 'VEC2', 3: 'VEC3', 4: 'VEC4'}[p[k].shape[1]], k == 'POSITION')
        mats.append(p['material'])
        out_prims.append({'attributes': at, 'indices': add(p['indices'].astype(np.uint32), 34963, 'SCALAR'), 'material': len(mats) - 1, 'mode': 4})
    g = {'asset': like['asset'], 'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'name': name, 'mesh': 0}],
         'meshes': [{'name': name, 'primitives': out_prims}], 'materials': mats, 'accessors': accs, 'bufferViews': views, 'buffers': [{'byteLength': off}]}
    if 'extras' in like:
        g['extras'] = like['extras']
    js = json.dumps(g, separators=(',', ':')).encode()
    js += b' ' * ((4 - len(js) % 4) % 4)
    body = b''.join(chunks)
    with open(path, 'wb') as fh:
        fh.write(struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(body)))
        fh.write(struct.pack('<II', len(js), 0x4E4F534A) + js)
        fh.write(struct.pack('<II', len(body), 0x004E4942) + body)


def islands(p):
    """A primitive's connected pieces: a list of arrays of triangle numbers (vertices at one place are one)."""
    pos = p['POSITION']
    tri = p['indices'].reshape(-1, 3)
    _, weld = np.unique(np.round(pos.astype(np.float64), 4), axis=0, return_inverse=True)
    weld = weld.reshape(-1)
    parent = np.arange(weld.max() + 1)

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    for t in tri:
        a, b, c = (find(weld[i]) for i in t)
        parent[b] = a
        parent[find(c)] = a
    root = np.array([find(weld[t[0]]) for t in tri])
    return [np.nonzero(root == r)[0] for r in np.unique(root)]


def take(p, tris):
    """The primitive made of only these triangles (vertices not used dropped)."""
    idx = p['indices'].reshape(-1, 3)[tris].reshape(-1)
    used, inv = np.unique(idx, return_inverse=True)
    q = {'material': p['material'], 'indices': inv.astype(np.uint32)}
    for k in ATTRS:
        if k in p:
            q[k] = p[k][used]
    return q


GROW = 0.04   # m: a piece may stand this far out of a fitting's box and still be its
NOT = {'black_metal', 'rubber'}   # cables, belts and hoses pass through the boxes: never a fitting's


def inside(c, boxes, lo=None, hi=None):
    """The middle c in one of the boxes (and, given the piece's own box lo..hi, that box not far out of it)."""
    for a, b in boxes:
        if all(a[i] <= c[i] <= b[i] for i in range(3)) and (lo is None or all(lo[i] >= a[i] - GROW and hi[i] <= b[i] + GROW for i in range(3))):
            return True
    return False


def r4(v):
    return [round(float(x), 4) + 0.0 for x in v]


def entry_surfaces(prims, like):
    by = {s['tag']: s for s in like}
    out = []
    for p in prims:
        tag = p['material']['name']
        if p['indices'].size and tag in by and by[tag] not in out:
            out.append(by[tag])
    return sorted(out, key=lambda s: s['tag'])


def bounds_of(prims, pivot):
    pts = np.concatenate([p['POSITION'] for p in prims if p['indices'].size])
    return {'min': r4(pts.min(axis=0) + pivot), 'max': r4(pts.max(axis=0) + pivot)}


def tris_of(prims):
    return int(sum(p['indices'].size for p in prims) // 3)


def show_islands(folder, m, kind):
    eng = next((p for p in m['parts'] if p['id'] == 'engine'), None)
    lo = np.array(eng['bounds']['min']) - 0.35 if eng else None
    hi = np.array(eng['bounds']['max']) + 0.35 if eng else None
    for src in ('engine', 'fixed'):
        e = next((p for p in m['parts'] if p['id'] == src), None)
        if not e:
            continue
        _, prims = read_glb(os.path.join(folder, e['file']))
        piv = np.array(e['pivot'], dtype=np.float64)
        rows = []
        for p in prims:
            for t in islands(p):
                pts = p['POSITION'][np.unique(p['indices'].reshape(-1, 3)[t])] + piv
                a, b = pts.min(axis=0), pts.max(axis=0)
                c = (a + b) / 2
                if lo is not None and (np.any(c < lo) or np.any(c > hi)):
                    continue
                rows.append((p['material']['name'], len(t), r4(a), r4(b)))
        print(f'{kind} {src}: {len(rows)} pieces in the engine bay')
        for r in sorted(rows, key=lambda r: (r[2][0] > 0, r[2][2])):
            print('  %-13s %4d  %s .. %s' % r)


def work(folder, m, sims, prices, write):
    """Cuts the kind's fittings out. Returns how many parts were made (0: nothing to do, or done before)."""
    kind = m['kind']
    fits = FITTINGS.get(kind)
    by = {p['id']: p for p in m['parts']}
    if not fits or 'engine' not in by:
        return 0
    made = 0
    slots = sims.get(kind, {}).get('slots', {})
    pslots = prices.get('kinds', {}).get(kind, {}).get('slots', {})
    new_entries = []
    for src in ('engine', 'fixed'):
        e = by.get(src)
        if not e:
            continue
        path = os.path.join(folder, e['file'])
        like, prims = read_glb(path)
        piv = np.array(e['pivot'], dtype=np.float64)
        got = {}   # slot -> [prim]
        left = []
        for p in prims:
            keep = []
            mine = {}
            for t in islands(p):
                pts = p['POSITION'][np.unique(p['indices'].reshape(-1, 3)[t])] + piv
                lo, hi = pts.min(axis=0), pts.max(axis=0)
                c = (lo + hi) / 2
                slot = None if p['material']['name'] in NOT else next((s for s, boxes in fits.items() if s not in by and inside(c, boxes, lo, hi)), None)
                if slot:
                    mine.setdefault(slot, []).append(t)
                else:
                    keep.append(t)
            for slot, ts in mine.items():
                got.setdefault(slot, []).append(take(p, np.concatenate(ts)))
            left.append(take(p, np.concatenate(keep)) if keep else {'material': p['material'], 'indices': np.zeros(0, np.uint32)})
        if not got:
            continue
        for slot, ps in got.items():
            new_entries.append((slot, src, ps, piv, like, e))
        if write:
            write_glb(path, src, left, like)
        e['triangles'] = tris_of(left)
        e['bounds'] = bounds_of(left, piv)
        e['surfaces'] = entry_surfaces(left, e['surfaces'])
    # One part a slot (a fitting drawn partly in each mesh is put together).
    for slot in fits:
        pieces = [n for n in new_entries if n[0] == slot]
        if not pieces:
            continue
        pts = np.concatenate([p['POSITION'] + piv for _, _, ps, piv, _, _ in pieces for p in ps])
        lo, hi = pts.min(axis=0), pts.max(axis=0)
        pivot = np.array(r4((lo + hi) / 2))
        merged = {}
        surfaces = []
        for _, _, ps, piv, _, e in pieces:
            for p in ps:
                q = dict(p)
                q['POSITION'] = (p['POSITION'].astype(np.float64) + piv - pivot).astype(np.float32)
                tag = q['material']['name']
                if tag in merged:
                    a = merged[tag]
                    n0 = a['POSITION'].shape[0]
                    for k in ATTRS:
                        if k in a:
                            a[k] = np.concatenate([a[k], q[k]])
                    a['indices'] = np.concatenate([a['indices'], q['indices'] + n0])
                else:
                    merged[tag] = q
        ps = [merged[k] for k in sorted(merged)]
        all_surfaces = {s['tag']: s for _, _, _, _, _, e in pieces for s in e.get('_surfaces0', [])}
        surfaces = [all_surfaces[p['material']['name']] for p in ps if p['material']['name'] in all_surfaces]
        if write:
            write_glb(os.path.join(folder, 'parts', slot + '.glb'), slot, ps, pieces[0][4])
        label = WHAT[slot]['label'] or ('Alternator' if 'alternator' in str(slots.get('charging')) else 'Dynamo')
        fam = pslots.get(slot)
        mass = prices['families'][fam.split(' ', 1)[0]]['variants'][fam.split(' ', 1)[1]]['kg'] if fam else None
        half = (hi - lo) / 2
        # Its fixings: along its longest side, on the face towards the block.
        long = int(np.argmax(half))
        side = -1.0 if pivot[0] > 0 else 1.0
        nb = WHAT[slot]['bolts']
        bolts = []
        for i in range(nb):
            b = [side * half[0] * 0.9, -half[1] * 0.5, 0.0]
            b[long if long != 0 else 2] = half[long if long != 0 else 2] * 0.7 * (2 * i / max(1, nb - 1) - 1)
            bolts.append(r4(b))
        ent = {'id': slot, 'group': 'part', 'label': label, 'file': 'parts/%s.glb' % slot, 'triangles': tris_of(ps),
               'pivot': r4(pivot), 'pivotUE': r4([pivot[2] * 100, -pivot[0] * 100, pivot[1] * 100]), 'bounds': {'min': r4(lo), 'max': r4(hi)},
               'surfaces': surfaces, 'fixing': 'bolts', 'drawn': 'body', 'mass': mass, 'grip': [0, 0, 0], 'bolts': bolts,
               'on': ['engine'], 'under': [], 'open': True, 'addon': False}
        at = next(i for i, p in enumerate(m['parts']) if p['id'] == 'engine') + 1 + made
        m['parts'].insert(at, ent)
        made += 1
    # Her fan: drawn as a thing of its own already (it turns), now a part bolted to her engine's pulley.
    fan = by.get('fan')
    if fan and fan.get('group') == 'running':
        fam = pslots.get('fan')
        r = 0.04
        fan.update({'group': 'part', 'label': WHAT['fan']['label'], 'fixing': 'bolts', 'drawn': 'body',
                    'mass': prices['families']['fan']['variants'][fam.split(' ', 1)[1]]['kg'] if fam else 3, 'grip': [0, 0, 0],
                    'bolts': [r4(b) for b in ([r, 0, 0], [0, r, 0], [-r, 0, 0], [0, -r, 0])], 'on': ['engine'], 'under': [], 'open': True, 'addon': False})
        made += 1
    return made


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--out', default=os.path.join(ROOT, 'Data', 'Vehicles'))
    ap.add_argument('--check', action='store_true', help='change nothing: fail if any kind still has fittings to cut out')
    ap.add_argument('--islands', help="print a kind's connected pieces in her engine bay (to write FITTINGS from)")
    a = ap.parse_args()
    prices = json.load(open(os.path.join(ROOT, 'Data', 'Shop', 'prices.json')))
    sims = {}
    for f in os.listdir(os.path.join(ROOT, 'Data', 'Sim', 'Vehicles')):
        if f.endswith('.json'):
            j = json.load(open(os.path.join(ROOT, 'Data', 'Sim', 'Vehicles', f)))
            sims[j.get('id', f[:-5])] = j
    stale = []
    for kind in sorted(os.listdir(a.out)):
        f = os.path.join(a.out, kind, 'vehicle.json')
        if not os.path.isfile(f):
            continue
        m = json.load(open(f))
        if a.islands:
            if kind == a.islands:
                show_islands(os.path.join(a.out, kind), m, kind)
            continue
        for p in m['parts']:
            p['_surfaces0'] = list(p.get('surfaces', []))
        n = work(os.path.join(a.out, kind), m, sims, prices, not a.check)
        for p in m['parts']:
            p.pop('_surfaces0', None)
        if n:
            stale.append(kind)
            if not a.check:
                with open(f, 'w') as fh:
                    fh.write(json.dumps(m, indent=1) + '\n')
        print(f'{kind:10} {n} fittings cut out' if n else f'{kind:10} nothing to do')
    if a.check and stale:
        sys.exit('fittings not cut out of: ' + ', '.join(stale) + ' (run Tools/vehicles/ancillaries.py)')


if __name__ == '__main__':
    main()
