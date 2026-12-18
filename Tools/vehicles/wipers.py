#!/usr/bin/env python3
"""
Windscreen wipers as parts of their own on every truck with a windscreen (the person, 7 Dec 2026: "Add rain
effects on the windscreen and working windscreen wipers (add them as a new part to the catalog for each
vehicle)"). Docs/CabLightsWipers.md.

    python3 Tools/vehicles/wipers.py [--check]

The rebuilt trucks' Blender scripts (Tools/vehicles/rebuild/blender/<kind>.py) model each wiper parked on its
screen: spindle, arm, blade and rubber, baked into the screen frame's mesh. This takes those pieces out of the
frame (each a separate connected piece of the .glb, picked by the boxes in SPEC) and makes each wiper a part:

  * Data/Vehicles/_wipers/wiper_<kind>_<L|R>.glb: the wiper's model, its origin at the spindle (its pivot);
  * Data/Vehicles/_wipers/wipers.json: each wiper's pivot, the spindle's axis, the way it lies parked and how
    far it sweeps (the game's Vehicle/DITruckCab reads it to work them, and the windscreen rain to clear the
    glass where they pass);
  * parts/wiperL.glb and parts/wiperR.glb in Data/Vehicles/<kind> and Data/Vehicles/<kind>;
  * their places in Data/Vehicles/<kind>/vehicle.json ("maker": "wipers"): one nut on the spindle (the
    torque wrench), on the screen pane it wipes (so the pane comes out only with the wiper off it), and in
    Data/Vehicles/<kind>/vehicle.json, with the frame's new bounds and triangles;
  * Data/Shop/prices.json: the parts book's "Wiper arm and blade" family and each kind's wiperL / wiperR
    slots. The parts book's "doors" group (Doors and glass) takes wiper* (Data/Shop/shop.json).

Running it twice changes nothing: once the pieces are out of a frame there is nothing left there to take, and
the models in _wipers are used as they are. If a truck's Blender script is run again (and bakes its wipers
back into its frame), run this again: it takes them out again and refreshes the models. --check (CI) fails if
any file is not as this would write it, or a frame still has a wiper baked in.

Trailers have no cab, so no wipers.
"""
import argparse
import json
import math
import os
import re
import struct
import sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'wear'))
import bake_wear  # noqa: E402  (its baked_from: a part's wear bake is still what this wrote)

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
OLD = os.path.join(ROOT, 'Data', 'Vehicles')
NEW = os.path.join(ROOT, 'Data', 'Vehicles')
MODELS = os.path.join(OLD, '_wipers')
MAKER = 'wipers'
FAMILY = 'wiper'
SIDES = {'L': 'Left', 'R': 'Right'}
# Never a wiper: the frame's own paint, and glass.
NOT_WIPER = ('paint', 'glass')
# The parts book: a wiper reaching up to 45 cm is "short", longer is "long" (kg, pounds before the shop's scale).
STYLES = {'short': (0.5, 16), 'long': (0.8, 22)}
SWEEP_DEG = 95.0      # how far each wiper swings from parked
CYCLE_S = 1.4         # one sweep up and back (about 43 a minute: an old two-speed motor's slow speed)


def screen_z(y0, z0, y1, z1):
    return lambda y: z0 + (y - y0) * (z1 - z0) / (y1 - y0)


def norm(v):
    v = np.array(v, dtype=float)
    return v / np.linalg.norm(v)


# Each truck: the part its wipers are baked into, the screen panes and each wiper (glTF frame: metres, +x her
# left, +y up, +z forward). pivot: the spindle's middle; axis: out of the glass along the spindle; box: the
# region (lo, hi) a wiper's pieces lie wholly inside; keep: boxes of pieces in there that stay on the frame (a
# motor's housing, the frame's screws); claws: x of each blade claw where two wipers' boxes overlap; pane: the
# screen part it wipes. Coordinates as the Blender scripts lay them (see each script's wiper lines).
_WAY = screen_z(1.27, 0.652, 1.27 + 1.0, 0.652 - 0.754)   # the Wayfarer's raked glass (wayfarer.py scr)
_WAY_N = norm((0, 0.754, 1.0))
_CAR_Z = lambda y: 1.393 - 0.1656 * (y - 2.045)  # noqa: E731  (carrier.py zf_screen)


def _mirror(w):
    """The right wiper as the left's mirror image (x flipped)."""
    out = dict(w)
    out['side'] = 'R'
    out['pivot'] = [-w['pivot'][0], w['pivot'][1], w['pivot'][2]]
    out['axis'] = [-w['axis'][0], w['axis'][1], w['axis'][2]]
    lo, hi = w['box']
    out['box'] = ([-hi[0], lo[1], lo[2]], [-lo[0], hi[1], hi[2]])
    out['keep'] = [([-h[0], l[1], l[2]], [-l[0], h[1], h[2]]) for (l, h) in w.get('keep', [])]
    out['claws'] = [-x for x in w.get('claws', [])]
    out['pane'] = w['paneR']
    return out


def _pair(left):
    left = dict(left, side='L', pane=left['paneL'])
    return [left, _mirror(left)]


SPEC = {
    # Separate GS blades follow the 14 degree screen. The existing mounting nut
    # stays on the original shaft, behind the angled head of the arm.
    'gunner': {'host': 'screenFrame', 'wipers': _pair({
        'pivot': [0.256, 1.6265, 1.784], 'axis': [0.0, math.sin(math.radians(14)), math.cos(math.radians(14))],
        'mount': ([0.0, 0.155, 0.9879], 0.0244), 'maxSweep': 34.0,
        'box': ([0.23, 1.60, 1.72], [0.84, 1.76, 1.82]), 'paneL': 'screenL', 'paneR': 'screenR'})},
    'ranger': {'host': 'screenFrame', 'wipers': _pair({
        'pivot': [0.16, 2.105, 1.384], 'axis': list(norm((0, 0.155, 0.988))),
        'box': ([0.13, 2.07, 1.34], [0.89, 2.19, 1.42]), 'paneL': 'screenL', 'paneR': 'screenR'})},
    'carrier': {'host': 'screenFrame', 'wipers': _pair({
        'pivot': [0.16, 2.12, _CAR_Z(2.12) + 0.006], 'axis': list(norm((0, 0.1656, 1))),
        'box': ([0.145, 2.105, 1.37], [0.87, 2.19, 1.40]), 'paneL': 'screenL', 'paneR': 'screenR'})},
    'surveyor': {'host': 'screenFrame', 'wipers': _pair({
        'pivot': [0.16, 2.100, 1.396], 'axis': list(norm((0, 0.163, 0.987))),
        'box': ([0.13, 2.07, 1.34], [0.85, 2.17, 1.43]), 'paneL': 'screenL', 'paneR': 'screenR'})},
    'drover': {'host': 'screenFrame', 'wipers': _pair({
        'pivot': [0.5, 2.48, 3.238], 'axis': list(norm((0, 0.224, 0.975))),
        'box': ([0.48, 2.46, 3.18], [0.93, 2.57, 3.26]), 'paneL': 'screenL', 'paneR': 'screenR'})},
    'scout': {'host': 'screenFrame', 'wipers': _pair({
        # (Hung from the top rail: the motor's housing and its bolts stay on the frame. Its arm's root rides over the
        # rail as it swings, as a top-hung wiper's does: only the blade must stay on the glass. 0.13.0 playtest,
        # "windscreen wipers need to clear more of the windscreen": blades lengthened to reach the glass's foot.)
        'pivot': [0.62, 1.80, 0.493], 'axis': [0.0, 0.0, 1.0], 'overRail': 0.15,
        'box': ([0.605, 1.44, 0.475], [0.66, 1.812, 0.52]), 'paneL': 'screen', 'paneR': 'screen'})},
    'wayfarer': {'host': 'screenFrame', 'wipers': _pair({
        # (A post splits her screen: each wipes its own half. Until 14 Dec 2026 the right one, its spindle by the post,
        # lay parked across it and swung through it: "one windscreen wiper appears to be on the inside of the cabin".)
        'pivot': list(np.array([0.14, 1.262, _WAY(1.262)]) + _WAY_N * 0.018), 'axis': list(_WAY_N),
        'box': ([0.12, 1.25, 0.63], [0.51, 1.33, 0.70]), 'claws': [0.18 + k * 0.075 for k in range(5)],
        'paneL': 'screen', 'paneR': 'screen'})},
    'colossus': {'host': 'screen', 'wipers': _pair({
        # (The frame's screws along the bottom rail stay.)
        'pivot': [0.62, 2.272, 1.222], 'axis': [0.0, 0.0, 1.0],
        'box': ([-0.11, 2.25, 1.215], [0.64, 2.33, 1.235]), 'keep': [([0.33, 2.26, 1.215], [0.35, 2.29, 1.235])],
        'claws': [-0.0175, 0.1475, 0.3125, 0.4775], 'paneL': 'screen', 'paneR': 'screen'})},
}
# (A new vehicle started from the new-vehicle kit, Docs/NewVehicles.md, wipes with its donor's wipers until N3
# gives it its own: Data/Vehicles/kinds.json standInFrom.)
def _stand_ins():
    try:
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Data', 'Vehicles', 'kinds.json')) as f:
            kinds = json.load(f)['kinds']
    except (OSError, ValueError, KeyError):
        return
    for k, v in kinds.items():
        if k not in SPEC and v.get('standInFrom') in SPEC and 'wipers' in v.get('standIns', []):
            SPEC[k] = _laid_out(k, SPEC[v['standInFrom']])


def _laid_out(kind, spec):
    """The donor's wipers moved onto a new vehicle's own layout (Data/Vehicles/<kind>/layout.json, written for
    N3a by Tools/vehicles/kit/relayout.py), if it has one: each spindle goes where its wiper part's group sends it,
    and its axis (the glass's normal) turns with that group's stretch; the wiper models keep their shape."""
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
    if not os.path.exists(os.path.join(root, 'Data', 'Vehicles', kind, 'layout.json')):
        return spec
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'kit'))
    from relayout import Layout
    cwd = os.getcwd()
    os.chdir(root)
    try:
        L = Layout(kind)
    finally:
        os.chdir(cwd)
    out = []
    for w in spec['wipers']:
        g = L.group('wiper' + w['side'], w['pivot'])
        S = L.L['groups'][g]['scale']
        lo, hi = L.box(w['box'][0], w['box'][1], g)
        e = dict(w, pivot=[round(v, 4) for v in L.map(w['pivot'], g)], box=(lo, hi),
                 axis=list(norm([w['axis'][i] / S[i] for i in range(3)])))
        if w.get('keep'):
            e['keep'] = [L.box(a, b, g) for a, b in w['keep']]
        if w.get('claws'):
            e['claws'] = [L.map([c, w['pivot'][1], w['pivot'][2]], g)[0] for c in w['claws']]
        out.append(e)
    return dict(spec, wipers=out)


_stand_ins()
KINDS = sorted(SPEC)

# ---- .glb reading and writing ------------------------------------------------------------------------------
CT = {5126: (np.float32, 4), 5123: (np.uint16, 2), 5125: (np.uint32, 4), 5121: (np.uint8, 1), 5122: (np.int16, 2), 5120: (np.int8, 1)}
NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}


def read_glb(path):
    d = open(path, 'rb').read()
    n = struct.unpack('<I', d[12:16])[0]
    return json.loads(d[20:20 + n]), d[28 + n:]


def accessor(j, b, i):
    a = j['accessors'][i]
    bv = j['bufferViews'][a['bufferView']]
    off = bv.get('byteOffset', 0) + a.get('byteOffset', 0)
    dt, sz = CT[a['componentType']]
    nc = NC[a['type']]
    st = bv.get('byteStride', sz * nc)
    raw = np.frombuffer(b, dtype=np.uint8, count=st * (a['count'] - 1) + sz * nc, offset=off)
    rows = np.lib.stride_tricks.as_strided(raw, shape=(a['count'], sz * nc), strides=(st, 1))
    return np.ascontiguousarray(rows).view(dt).reshape(a['count'], nc)


def write_glb(j, prims, shift=None):
    """A .glb from glTF json j (its scene, nodes, materials) and prims: [(mesh index, primitive json, {attr:
    array}, indices)]. Positions moved by -shift if given."""
    out = json.loads(json.dumps({k: v for k, v in j.items() if k not in ('accessors', 'bufferViews', 'buffers', 'meshes')}))
    blob = bytearray()
    accs, views = [], []

    def add(arr, ctype, typ, target, normalized=False, minmax=False):
        while len(blob) % 4:
            blob.append(0)
        data = np.ascontiguousarray(arr).tobytes()
        views.append({'buffer': 0, 'byteLength': len(data), 'byteOffset': len(blob), 'target': target})
        blob.extend(data)
        a = {'bufferView': len(views) - 1, 'componentType': ctype, 'count': int(len(arr)), 'type': typ}
        if normalized:
            a['normalized'] = True
        if minmax:
            a['max'] = [float(x) for x in arr.max(0)]
            a['min'] = [float(x) for x in arr.min(0)]
        accs.append(a)
        return len(accs) - 1

    # (Only the materials still drawn, in their order: a frame whose wipers were all its black metal has none left.)
    used = sorted({pj['material'] for _, pj, _, _ in prims if 'material' in pj})
    out['materials'] = [j['materials'][k] for k in used]
    meshes = {}
    for mi, pj, attrs, idx in prims:
        p = {'attributes': {}, 'material': used.index(pj['material'])}
        for name, (arr, src) in attrs.items():
            if name == 'POSITION' and shift is not None:
                arr = (arr - np.array(shift, dtype=np.float32)).astype(np.float32)
            p['attributes'][name] = add(arr, src['componentType'], src['type'], 34962, src.get('normalized', False), name == 'POSITION')
        ctype = 5123 if len(attrs['POSITION'][0]) < 65536 else 5125
        p['indices'] = add(idx.astype(np.uint16 if ctype == 5123 else np.uint32), ctype, 'SCALAR', 34963)
        meshes.setdefault(mi, []).append(p)
    out['meshes'] = [{'name': j['meshes'][mi].get('name', 'mesh'), 'primitives': ps} for mi, ps in sorted(meshes.items())]
    remap = {mi: k for k, mi in enumerate(sorted(meshes))}
    for nd in out['nodes']:
        if 'mesh' in nd:
            nd['mesh'] = remap[nd['mesh']]
    out['accessors'], out['bufferViews'] = accs, views
    while len(blob) % 4:
        blob.append(0)
    out['buffers'] = [{'byteLength': len(blob)}]
    js = json.dumps(out, separators=(',', ':')).encode()
    while len(js) % 4:
        js += b' '
    return (struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob)) + struct.pack('<II', len(js), 0x4E4F534A) + js
            + struct.pack('<II', len(blob), 0x004E4942) + bytes(blob))


def pieces(idx, pos):
    """The connected pieces of a primitive: lists of triangle indices (triangles sharing a corner's place)."""
    q = np.round(pos * 2e4).astype(np.int64)
    _, vid = np.unique(q, axis=0, return_inverse=True)
    vid = vid.reshape(-1)
    par = list(range(int(vid.max()) + 1))

    def find(x):
        while par[x] != x:
            par[x] = par[par[x]]
            x = par[x]
        return x
    tri = vid[idx.reshape(-1, 3)]
    for a, b, c in tri:
        ra, rb, rc = find(int(a)), find(int(b)), find(int(c))
        par[rb] = ra
        par[find(rc)] = ra
    groups = {}
    for i, t in enumerate(tri):
        groups.setdefault(find(int(t[0])), []).append(i)
    return list(groups.values())


def inside(lo, hi, box):
    return all(box[0][k] <= lo[k] and hi[k] <= box[1][k] for k in range(3))


def split(kind, path, pivot_of_host):
    """The host part's .glb as (frame without the wipers, {side: wiper .glb bytes}) or None if no wiper is
    baked in it."""
    spec = SPEC[kind]
    j, b = read_glb(path)
    piv = np.array(pivot_of_host, dtype=np.float32)
    keep_prims, wiper_prims = [], {w['side']: [] for w in spec['wipers']}
    found = 0
    for mi, m in enumerate(j['meshes']):
        for pj in m['primitives']:
            mat = j['materials'][pj['material']]['name'] if 'material' in pj else ''
            attrs = {n: (accessor(j, b, a), j['accessors'][a]) for n, a in pj['attributes'].items()}
            pos = attrs['POSITION'][0] + piv
            idx = accessor(j, b, pj['indices']).reshape(-1)
            owner = np.full(len(idx) // 3, '', dtype=object)
            if not mat.split('.')[0] in NOT_WIPER:
                for tris in pieces(idx, pos):
                    v = pos[idx.reshape(-1, 3)[tris].reshape(-1)]
                    lo, hi = v.min(0), v.max(0)
                    c = (lo + hi) / 2
                    who = [w for w in spec['wipers'] if inside(lo, hi, w['box']) and not any(inside(lo, hi, k) for k in w.get('keep', []))]
                    if len(who) > 1:
                        # (Two wipers' boxes overlap: what is round a spindle goes with it, a blade's claw with its
                        # own blade, anything else with the nearer spindle.)
                        hub = [w for w in who if float(np.linalg.norm(np.clip(np.array(w['pivot']), lo, hi) - w['pivot'])) < 0.02]
                        claw = [w for w in who if any(abs(c[0] - x) < 0.004 for x in w.get('claws', []))]
                        who = hub if len(hub) == 1 else claw if len(claw) == 1 else sorted(who, key=lambda w: float(np.linalg.norm(np.clip(np.array(w['pivot']), lo, hi) - w['pivot'])))[:1]
                    if who:
                        owner[tris] = who[0]['side']
                        found += 1
            tri = idx.reshape(-1, 3)
            for side, dest in [('', keep_prims)] + [(s, wiper_prims[s]) for s in wiper_prims]:
                sel = tri[owner == side]
                if not len(sel):
                    continue
                used = np.unique(sel)
                remap = np.full(len(pos), -1, dtype=np.int64)
                remap[used] = np.arange(len(used))
                sub = {n: (arr[used], src) for n, (arr, src) in attrs.items()}
                dest.append((mi, pj, sub, remap[sel].reshape(-1)))
    if not found:
        return None
    frame = write_glb(j, keep_prims)
    models = {}
    for w in spec['wipers']:
        s = w['side']
        if not wiper_prims[s]:
            raise SystemExit('wipers.py: %s %s wiper: nothing of it found in %s' % (kind, s, os.path.relpath(path, ROOT)))
        # (The wiper's own frame: its spindle at the origin; the host's pivot first taken off, then the spindle's.)
        shift = np.array(w['pivot'], dtype=np.float32) - piv
        jj = json.loads(json.dumps(j))
        jj['nodes'] = [{'mesh': 0, 'name': 'wiper' + s}]
        jj['scenes'] = [{'name': 'Scene', 'nodes': [0]}]
        jj['asset']['generator'] = 'Dead Iron UE Tools/vehicles/wipers.py (from %s %s)' % (kind, spec['host'])
        jj['extras'] = {'kind': kind, 'part': 'wiper' + s}
        models[s] = write_glb(jj, [(0, pj, a, i) for (_, pj, a, i) in wiper_prims[s]], shift=shift)
    return frame, models


def strip(path, pivot, regions):
    """The .glb without its pieces (not glass) lying wholly inside any of regions [(lo, hi)], or None if none do."""
    j, b = read_glb(path)
    piv = np.array(pivot, dtype=np.float32)
    keep, found = [], 0
    for mi, m in enumerate(j['meshes']):
        for pj in m['primitives']:
            mat = j['materials'][pj['material']]['name'] if 'material' in pj else ''
            attrs = {n: (accessor(j, b, a), j['accessors'][a]) for n, a in pj['attributes'].items()}
            pos = attrs['POSITION'][0] + piv
            idx = accessor(j, b, pj['indices']).reshape(-1)
            tri = idx.reshape(-1, 3)
            drop = np.zeros(len(tri), dtype=bool)
            if mat.split('.')[0] != 'glass':
                for tris in pieces(idx, pos):
                    v = pos[tri[tris].reshape(-1)]
                    if any((v.min(0) >= lo).all() and (v.max(0) <= hi).all() for lo, hi in regions):
                        drop[tris] = True
                        found += 1
            sel = tri[~drop]
            if not len(sel):
                continue
            used = np.unique(sel)
            remap = np.full(len(pos), -1, dtype=np.int64)
            remap[used] = np.arange(len(used))
            keep.append((mi, pj, {n: (arr[used], src) for n, (arr, src) in attrs.items()}, remap[sel].reshape(-1)))
    return write_glb(j, keep) if found else None


def model_stats(data):
    j, b = None, None
    n = struct.unpack('<I', data[12:16])[0]
    j = json.loads(data[20:20 + n])
    b = data[28 + n:]
    lo, hi, tris, far = [1e9] * 3, [-1e9] * 3, 0, 0.0
    for m in j['meshes']:
        for p in m['primitives']:
            pos = accessor(j, b, p['attributes']['POSITION'])
            lo = np.minimum(lo, pos.min(0))
            hi = np.maximum(hi, pos.max(0))
            far = max(far, float(np.linalg.norm(pos, axis=1).max()))
            tris += j['accessors'][p['indices']]['count'] // 3
    return j, lo, hi, tris, far


def park_dir(data, axis):
    """Which way the wiper lies parked from its spindle (unit, square to the axis): towards its far end."""
    n = struct.unpack('<I', data[12:16])[0]
    j = json.loads(data[20:20 + n])
    b = data[28 + n:]
    pts = np.concatenate([accessor(j, b, p['attributes']['POSITION']) for m in j['meshes'] for p in m['primitives']])
    ax = norm(axis)
    flat = pts - np.outer(pts @ ax, ax)
    far = flat[np.argmax(np.linalg.norm(flat, axis=1))]
    return norm(far), float(np.linalg.norm(far))


def glass_bounds(path, pivot):
    """The glass's box (design frame) in a screen part's .glb."""
    j, b = read_glb(path)
    pts = [accessor(j, b, p['attributes']['POSITION']) for m in j['meshes'] for p in m['primitives']
           if j['materials'][p['material']]['name'].split('.')[0] == 'glass']
    pts = np.concatenate(pts) + np.array(pivot)
    return {'min': pts.min(0), 'max': pts.max(0)}


def blade_from(data, axis):
    """How near the spindle the blade starts (m): the near end of the piece that reaches furthest out."""
    n = struct.unpack('<I', data[12:16])[0]
    j = json.loads(data[20:20 + n])
    b = data[28 + n:]
    ax = norm(axis)
    spans = []
    for m in j['meshes']:
        for p in m['primitives']:
            pos = accessor(j, b, p['attributes']['POSITION']).astype(float)
            idx = accessor(j, b, p['indices']).reshape(-1)
            for tris in pieces(idx, pos):
                v = pos[idx.reshape(-1, 3)[tris].reshape(-1)]
                r = np.linalg.norm(v - np.outer(v @ ax, ax), axis=1)
                spans.append((float(r.max()), float(r.min())))
    far = max(f for f, _ in spans)
    # (Of the pieces out at the tip, within 2 cm of it, the one that starts nearest: the blade, not a claw.)
    return min(n for f, n in spans if f > far - 0.02)


def r4(v):
    return [round(float(x), 4) + 0.0 for x in v]


def finishes():
    with open(os.path.join(OLD, 'index.json')) as f:
        return {tag: s['finish'] for tag, s in json.load(f).get('surfaces', {}).items()}


def place(kind, w, data, finish):
    """The wiper's place in vehicle.json."""
    j, lo, hi, tris, _ = model_stats(data)
    surfaces = []
    for mat in j.get('materials', []):
        pbr = mat.get('pbrMetallicRoughness', {})
        tag = mat['name']
        surfaces.append({'tag': tag, 'finish': finish.get(tag, tag), 'paintable': tag.startswith('paint'),
                         'color': r4(pbr.get('baseColorFactor', [0.5, 0.5, 0.5, 1])[:3]),
                         'metallic': round(pbr.get('metallicFactor', 0), 3), 'roughness': round(pbr.get('roughnessFactor', 0.7), 3)})
    pv = w['pivot']
    _, reach = park_dir(data, w['axis'])
    style = 'short' if reach <= 0.45 else 'long'
    pid = 'wiper' + w['side']
    if 'mount' in w:
        shaft, tip = w['mount']
    else:
        shaft = w['axis']
        tip = round(float(max(0.004, spindle_tip(data, shaft))), 4)
    return style, {
        'id': pid, 'group': 'part', 'label': '%s wiper arm and blade' % SIDES[w['side']], 'file': 'parts/%s.glb' % pid,
        'triangles': tris, 'pivot': r4(pv), 'pivotUE': [round(pv[2] * 100, 2), round(-pv[0] * 100, 2), round(pv[1] * 100, 2)],
        'bounds': {'min': r4([lo[k] + pv[k] for k in range(3)]), 'max': r4([hi[k] + pv[k] for k in range(3)])},
        'surfaces': surfaces, 'fixing': 'bolts', 'drawn': 'body', 'mass': STYLES[style][0], 'grip': [0, 0, 0],
        # (One nut on the spindle's end, on its axis: the spindle's tip is the model's furthest point along it.)
        'bolts': [r4(np.array(shaft) * tip)], 'boltOut': r4(shaft),
        'on': [w['pane']], 'under': [], 'open': False, 'addon': False, 'maker': MAKER,
    }


def spindle_tip(data, axis):
    """How far along its axis the spindle's nut stands out (the furthest point within 2 cm of the axis)."""
    n = struct.unpack('<I', data[12:16])[0]
    j = json.loads(data[20:20 + n])
    b = data[28 + n:]
    pts = np.concatenate([accessor(j, b, p['attributes']['POSITION']) for m in j['meshes'] for p in m['primitives']])
    ax = norm(axis)
    along = pts @ ax
    off = np.linalg.norm(pts - np.outer(along, ax), axis=1)
    near = along[off < 0.02]
    return float(near.max()) if len(near) else 0.0


def put_place(v, e):
    ids = [p['id'] for p in v['parts']]
    if e['id'] in ids:
        # (A wiper on a tilt cab keeps riding it: Tools/vehicles/rebuild/drover_tilt_cab.py.)
        if v['parts'][ids.index(e['id'])].get('cab'):
            e = dict(e, cab=True)
        v['parts'][ids.index(e['id'])] = e
        return
    # (With her own parts, before every tool's (engine_parts, running_parts), her vehicle upgrades and a diesel
    # conversion's parts, as Tools/vehicles/mirrors.py puts the mirrors; after the mirrors.)
    at = next((i for i, q in enumerate(v['parts']) if (q.get('maker') and q.get('maker') not in ('mirrors', MAKER)) or 'upgrade' in q
               or (q.get('addon') and q.get('fuel'))), len(v['parts']))
    v['parts'].insert(at, e)


def plan():
    """{path: bytes} for every file this writes, as it should be; and the frames that still had wipers."""
    files, baked, styles, sheet = {}, [], {}, {}
    finish = finishes()
    for kind in KINDS:
        spec = SPEC[kind]
        host = spec['host']
        nv = json.load(open(os.path.join(NEW, kind, 'vehicle.json')))
        hp = next(p for p in nv['parts'] if p['id'] == host)
        hpath = os.path.join(NEW, kind, 'parts', host + '.glb')
        got = split(kind, hpath, hp['pivot'])
        models = {}
        if got:
            frame, models = got
            files[hpath] = frame
            baked.append('%s %s' % (kind, host))
        for w in spec['wipers']:
            mpath = os.path.join(MODELS, 'wiper_%s_%s.glb' % (kind, w['side']))
            if w['side'] in models:
                files[mpath] = models[w['side']]
            elif os.path.exists(mpath):
                models[w['side']] = open(mpath, 'rb').read()
            else:
                raise SystemExit('wipers.py: no wiper model %s and none baked in %s' % (os.path.relpath(mpath, ROOT), os.path.relpath(hpath, ROOT)))
        for w in spec['wipers']:
            data = models[w['side']]
            style, e = place(kind, w, data, finish)
            styles[kind] = 'long' if 'long' in (styles.get(kind), style) else style
            put_place(nv, e)
            pid = e['id']
            files[os.path.join(NEW, kind, 'parts', pid + '.glb')] = data
            park, reach = park_dir(data, w['axis'])
            sense = sweep_sense(w, park)
            pane = next(p for p in nv['parts'] if p['id'] == w['pane'])
            gb = glass_bounds(os.path.join(NEW, kind, 'parts', w['pane'] + '.glb'), pane['pivot'])
            sheet['wiper_%s_%s' % (kind, w['side'])] = {
                'kind': kind, 'part': pid, 'pane': w['pane'], 'pivot': r4(w['pivot']), 'axis': r4(w['axis']),
                'park': r4(park), 'reach': round(reach, 3), 'bladeFrom': round(blade_from(data, w['axis']), 3), 'sweepDeg': sense * sweep_deg(w, data, gb, sense), 'cycle': CYCLE_S,
            }
        # The frame's measured box and triangles in the rebuild's vehicle.json (as finish_vehicle.py measures).
        frame = files.get(hpath) or open(hpath, 'rb').read()
        _, lo, hi, tris, _ = model_stats(frame)
        fj = json.loads(frame[20:20 + struct.unpack('<I', frame[12:16])[0]])
        left = {m['name'].split('.')[0] for m in fj['materials']}
        for p in nv['parts']:
            if p['id'] == host:
                p['surfaces'] = [x for x in p['surfaces'] if x['tag'] in left]
                p['triangles'] = tris
                p['bounds'] = {'min': r4([lo[k] + p['pivot'][k] for k in range(3)]), 'max': r4([hi[k] + p['pivot'][k] for k in range(3)])}
        files[os.path.join(NEW, kind, 'vehicle.json')] = (json.dumps(nv, indent=1) + '\n').encode()
    files[os.path.join(MODELS, 'wipers.json')] = (json.dumps(dict(sorted(sheet.items())), indent=1) + '\n').encode()
    files.update(prices(styles))
    return files, baked


def sweep_sense(w, park):
    """+1 if turning the parked wiper about its axis (right-handed) takes it up the glass first, else -1; a wiper
    hung from the top rail (parked pointing down: the Scout's) swings in towards her middle."""
    ax = norm(w['axis'])
    first = np.cross(ax, park)
    if abs(first[1]) > 0.3:
        return 1.0 if first[1] > 0 else -1.0
    return 1.0 if first[0] * w['pivot'][0] < 0 else -1.0


def rotate(pts, ax, ang):
    """pts turned by ang (radians) about the unit axis ax through the origin (Rodrigues)."""
    c, s = math.cos(ang), math.sin(ang)
    return pts * c + np.cross(ax, pts) * s + np.outer(pts @ ax, ax) * (1 - c)


def sweep_deg(w, data, pane, sense):
    """How far it swings (degrees, at most SWEEP_DEG): as far as every bit of it stays over its pane's glass
    (or no further out than it lies parked), so a long blade never sweeps through the frame's top rail."""
    n = struct.unpack('<I', data[12:16])[0]
    j = json.loads(data[20:20 + n])
    b = data[28 + n:]
    pts = np.concatenate([accessor(j, b, p['attributes']['POSITION']) for m in j['meshes'] for p in m['primitives']]).astype(float)
    pts = pts[np.linalg.norm(pts, axis=1) > max(0.08, w.get('overRail', 0.0))]   # (the arm and blade: what's round the spindle stays about it)
    ax = norm(w['axis'])
    piv = np.array(w['pivot'])
    rest = pts + piv
    lo = np.minimum(np.array(pane['min']) - [0.0, 0.0, 1.0], rest.min(0))
    hi = np.maximum(np.array(pane['max']) - [0.0, 0.01, -1.0], rest.max(0))
    best = 0.0
    for deg in np.arange(1.0, w.get('maxSweep', SWEEP_DEG) + 0.5, 1.0):
        at = rotate(pts, ax, math.radians(deg * sense)) + piv
        if (at < lo - 1e-4).any() or (at > hi + 1e-4).any():
            break
        best = float(deg)
    return best


def prices(styles):
    sys.path.insert(0, HERE)
    import engine_parts
    from engine_parts import object_span

    def set_members(text, span, members, inner, drop):
        # (As Tools/vehicles/mirrors.py's: ours before engine_parts' members, which it puts back at the end each run.)
        theirs = set(engine_parts.FAMILIES) | set(engine_parts.PLACE_FAMILY)
        a, b = span
        lines = [ln for ln in text[a:b].split('\n') if ln.strip()]
        items, i = [], 0
        while i < len(lines):
            m = re.match(r'^\s*"([^"]+)":', lines[i])
            ind = len(lines[i]) - len(lines[i].lstrip())
            k = i + 1
            while k < len(lines) and (len(lines[k]) - len(lines[k].lstrip()) > ind or lines[k].lstrip()[:1] in ('}', ']')):
                k += 1
            items.append((m.group(1) if m else None, '\n'.join(lines[i:k]).rstrip(',')))
            i = k
        items = [it for it in items if it[0] not in drop]
        at = next((k for k, it in enumerate(items) if it[0] in theirs), len(items))
        items[at:at] = [(k, '%s"%s": %s' % (' ' * inner, k, v)) for k, v in members]
        return text[:a] + '\n' + ',\n'.join(t for _, t in items) + '\n' + text[b:]
    ppath = os.path.join(ROOT, 'Data', 'Shop', 'prices.json')
    text = open(ppath).read()
    var = ', '.join('"%s": {"kg": %s, "price": %d}' % (st, kg, price) for st, (kg, price) in STYLES.items())
    text = set_members(text, object_span(text, 'families', 1), [(FAMILY, '{"name": "Wiper arm and blade", "variants": {%s}}' % var)], 2, {FAMILY})
    for kind, style in sorted(styles.items()):
        kspan = object_span(text, kind, 2)
        sub = object_span(text[kspan[0]:kspan[1]], 'slots', 3) if kspan else None
        if not sub:
            continue
        sspan = (sub[0] + kspan[0], sub[1] + kspan[0])
        members = [(pid, '"%s %s"' % (FAMILY, style)) for pid in ('wiperL', 'wiperR')]
        text = set_members(text, sspan, members, 4, {'wiperL', 'wiperR'})
    return {ppath: text.encode()}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    files, baked = plan()
    stale = []
    for path, data in sorted(files.items()):
        old = open(path, 'rb').read() if os.path.exists(path) else None
        if old == data or (path.endswith('.json') and old is not None and json.loads(old) == json.loads(data)) \
                or (path.endswith('.glb') and bake_wear.baked_from(path, data)):
            continue
        stale.append(os.path.relpath(path, ROOT))
        if not a.check:
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, 'wb') as f:
                f.write(data)
    if a.check:
        bad = ['%s: a wiper is still baked into it' % b for b in baked]
        bad += ['not as it would write it: %s' % s for s in stale if s not in bad]
        if bad:
            print('wipers.py (run python3 Tools/vehicles/wipers.py):\n  ' + '\n  '.join(bad))
            sys.exit(1)
        print("wipers.py: every windscreen's wipers are parts of their own (%d trucks)" % len(KINDS))
        return
    print('wipers.py: %d files written (wipers taken out of %s)' % (len(stale), ', '.join(baked) or 'nothing'))


if __name__ == '__main__':
    main()
