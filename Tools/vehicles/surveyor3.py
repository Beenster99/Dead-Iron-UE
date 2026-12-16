#!/usr/bin/env python3
"""
The Carrick Surveyor III's own changes to the rebuilt Surveyor (15 Dec 2026; the person: "the original Surveyor
can be removed from the game and the Carrick Surveyor 3 remain", Docs/V3.md). The Surveyor III is the only
Surveyor, so these change the `surveyor` kind's parts in Data/Vehicles/surveyor.

    python3 Tools/vehicles/surveyor3.py [--check]
    python3 Tools/vehicles/rebuild/finish_vehicle.py surveyor
    python3 Tools/vehicles/wear/bake_wear.py surveyor --only <the parts it changed>

Each step starts from the part as it was at BASE (git), so running it again gives the same parts. Every glb
attribute is kept (the wear bake's TEXCOORD_3 and the rest); a step only moves or adds geometry.

Steps:
- shell: the fuel tank's filler neck moved 0.28 m back along the tank, out from under the frame crossmember
  over the tank's front strap (the person: "the petrol cap ... is clipped by the frame of the bed").
  Data/Fix/works.json `surveyor.filler` moves with it (sim frame: +z is back).
- gantry_boom: the A-frame gantry on her bed (its two legs and cross braces from the shell, its head sheave from
  fixed) as one moving mesh about its foot hinge pin, so it tilts up and down (the person, 16 Dec 2026: "the
  original design for the rear mounted crane was good ... All we needed to do with the previous crane design was
  to allow the gantry to pivot about the hinge and go up and down"). Its back stays and winch rope come off
  fixed: Tools/vehicles/surveyor3_parts.py makes them again as movers that turn and run out as it tilts; the
  feet's brackets stay on the bed.

Frames as vehicle.json's (glTF: x her left, y up, z forward), a part's glb about its pivot.
"""
import argparse
import json
import os
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
from baked_parts import read, accessor, write_raw, TYPES as TYPES_  # noqa: E402

KIND = 'surveyor'
BASE = 'df9d128823'        # main before the Surveyor III changes (15 Dec 2026)
VDIR = os.path.join(ROOT, 'Data', 'Vehicles', KIND)

NECK_BACK = 0.28           # m the filler neck moves toward the tail
NECK_BOX = ((0.90, 1.00, -0.58), (1.06, 1.16, -0.46))   # the neck as it was (design frame)
FILLER = [-1.02, 1.1, 0.52 + NECK_BACK]                  # works.json, sim frame (x right, -z forward)


def base_glb(pid):
    rel = 'Data/Vehicles/%s/parts/%s.glb' % (KIND, pid)
    raw = subprocess.run(['git', 'show', '%s:%s' % (BASE, rel)], cwd=ROOT, check=True, capture_output=True).stdout
    tmp = os.path.join(ROOT, 'build', 'surveyor3_%s.glb' % pid)
    os.makedirs(os.path.dirname(tmp), exist_ok=True)
    open(tmp, 'wb').write(raw)
    g, bin_ = read(tmp)
    os.unlink(tmp)
    return g, bin_


def pivot(pid):
    v = json.load(open(os.path.join(VDIR, 'vehicle.json')))
    return np.array(next(p for p in v['parts'] if p['id'] == pid)['pivot'], dtype=np.float64)


def pieces(pos, tri):
    """Connected pieces (triangle numbers), vertices at one place being one."""
    _, weld = np.unique(np.round(pos.astype(np.float64), 4), axis=0, return_inverse=True)
    weld = weld.reshape(-1)
    parent = np.arange(weld.max() + 1)

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a
    for t in tri:
        a = find(weld[t[0]])
        for i in t[1:]:
            b = find(weld[i])
            if b != a:
                parent[b] = a
    root = np.array([find(weld[t[0]]) for t in tri])
    return [np.nonzero(root == r)[0] for r in np.unique(root)]


def move_in_box(g, bin_, piv, box, by):
    """Move every piece wholly inside box (design frame) by `by`, in place in the glb's buffer."""
    lo, hi = np.array(box[0]), np.array(box[1])
    moved = 0
    for prim in g['meshes'][0]['primitives']:
        ai = prim['attributes']['POSITION']
        pos = accessor(g, bin_, ai).astype(np.float64)
        tri = accessor(g, bin_, prim['indices']).astype(np.int64).reshape(-1, 3)
        hit = np.zeros(len(pos), bool)
        for ts in pieces(pos, tri):
            vs = np.unique(tri[ts].reshape(-1))
            d = pos[vs] + piv
            if (d >= lo).all() and (d <= hi).all():
                hit[vs] = True
                moved += 1
        if not hit.any():
            continue
        pos[hit] += np.array(by)
        a = g['accessors'][ai]
        v = g['bufferViews'][a['bufferView']]
        off = v.get('byteOffset', 0) + a.get('byteOffset', 0)
        stride = v.get('byteStride', 12)
        assert stride == 12, 'interleaved positions'
        bin_[off:off + 12 * len(pos)] = pos.astype(np.float32).tobytes()
        a['min'] = [float(x) for x in pos.min(axis=0)]
        a['max'] = [float(x) for x in pos.max(axis=0)]
    return moved


def stretch_in_box(g, bin_, piv, box, by):
    """Move every vertex inside box (design frame) by `by`, in place: a piece crossing the box's side is
    stretched (a frame rail lengthened at its end). Returns how many vertices."""
    lo, hi = np.array(box[0]), np.array(box[1])
    n = 0
    for prim in g['meshes'][0]['primitives']:
        ai = prim['attributes']['POSITION']
        pos = accessor(g, bin_, ai).astype(np.float64)
        hit = ((pos + piv >= lo) & (pos + piv <= hi)).all(axis=1)
        if not hit.any():
            continue
        n += int(hit.sum())
        pos[hit] += np.array(by)
        a = g['accessors'][ai]
        v = g['bufferViews'][a['bufferView']]
        off = v.get('byteOffset', 0) + a.get('byteOffset', 0)
        assert v.get('byteStride', 12) == 12, 'interleaved positions'
        bin_[off:off + 12 * len(pos)] = pos.astype(np.float32).tobytes()
        a['min'] = [float(x) for x in pos.min(axis=0)]
        a['max'] = [float(x) for x in pos.max(axis=0)]
    return n


def drop_in_boxes(g, bin_, piv, boxes, taller=0.0, keep=False):
    """Drop every piece lying wholly inside one of the boxes (design frame), in place: the index list is
    rewritten without its triangles (their vertices stay in the buffer, unused). Returns how many. With keep,
    drop every other piece instead (and return how many were kept)."""
    dropped = 0
    for prim in g['meshes'][0]['primitives']:
        pos = accessor(g, bin_, prim['attributes']['POSITION']).astype(np.float64)
        ai = prim['indices']
        idx = accessor(g, bin_, ai)
        tri = idx.astype(np.int64).reshape(-1, 3)
        keep_ = np.ones(len(tri), bool)
        for ts in pieces(pos, tri):
            d = pos[np.unique(tri[ts].reshape(-1))] + piv
            if np.ptp(d[:, 1]) >= taller and any((d >= np.array(lo)).all() and (d <= np.array(hi)).all() for lo, hi in boxes):
                keep_[ts] = keep
                dropped += 1
            elif keep:
                keep_[ts] = False
        if keep_.all():
            continue
        a = g['accessors'][ai]
        v = g['bufferViews'][a['bufferView']]
        off = v.get('byteOffset', 0) + a.get('byteOffset', 0)
        new = tri[keep_].reshape(-1).astype(idx.dtype)
        old_len = idx.nbytes
        bin_[off:off + old_len] = new.tobytes() + b'\0' * (old_len - new.nbytes)
        a['count'] = int(new.size)
    return dropped


def shift(g, bin_, by):
    """Move every vertex by `by`, in place (a part's pieces made about another pivot)."""
    for prim in g['meshes'][0]['primitives']:
        ai = prim['attributes']['POSITION']
        pos = accessor(g, bin_, ai).astype(np.float64) + np.array(by)
        a = g['accessors'][ai]
        v = g['bufferViews'][a['bufferView']]
        off = v.get('byteOffset', 0) + a.get('byteOffset', 0)
        assert v.get('byteStride', 12) == 12, 'interleaved positions'
        bin_[off:off + 12 * len(pos)] = pos.astype(np.float32).tobytes()
        a['min'] = [float(x) for x in pos.min(axis=0)]
        a['max'] = [float(x) for x in pos.max(axis=0)]


def compact(g, bin_):
    """The glb rebuilt with only the vertices its triangles use (every attribute kept, in its own type)."""
    views, chunks, accs = [], [], []
    off = 0

    def add(arr, a0, target):
        nonlocal off
        raw = np.ascontiguousarray(arr).tobytes()
        pad = (4 - len(raw) % 4) % 4
        views.append({'buffer': 0, 'byteOffset': off, 'byteLength': len(raw), 'target': target})
        chunks.append(raw + b'\0' * pad)
        off += len(raw) + pad
        a = {k: v for k, v in a0.items() if k not in ('bufferView', 'byteOffset', 'min', 'max', 'count')}
        a['bufferView'] = len(views) - 1
        a['count'] = int(arr.shape[0])
        if a0.get('min') is not None:
            m = arr.reshape(arr.shape[0], -1)
            a['min'] = [float(x) for x in m.min(axis=0)]
            a['max'] = [float(x) for x in m.max(axis=0)]
        accs.append(a)
        return len(accs) - 1

    g['meshes'][0]['primitives'] = [p for p in g['meshes'][0]['primitives'] if g['accessors'][p['indices']]['count']]
    # (and only the materials they use: a tag left with no triangles is no surface of the part's)
    used_m = sorted({p['material'] for p in g['meshes'][0]['primitives'] if 'material' in p})
    remap = {m: i for i, m in enumerate(used_m)}
    g['materials'] = [g['materials'][m] for m in used_m]
    for p in g['meshes'][0]['primitives']:
        if 'material' in p:
            p['material'] = remap[p['material']]
    for prim in g['meshes'][0]['primitives']:
        idx = accessor(g, bin_, prim['indices']).reshape(-1)
        used, inv = np.unique(idx, return_inverse=True)
        at = {}
        for k, ai in prim['attributes'].items():
            at[k] = add(accessor(g, bin_, ai)[used], g['accessors'][ai], 34962)
        ia = dict(g['accessors'][prim['indices']])
        prim['indices'] = add(inv.astype(idx.dtype), ia, 34963)
        prim['attributes'] = at
    g['accessors'] = accs
    g['bufferViews'] = views
    g['buffers'] = [{'byteLength': off}]
    return g, bytearray(b''.join(chunks))


def append_glb(g, bin_, g2, b2):
    """Append glb (g2, b2)'s triangles to (g, bin_), each into the primitive of the same material (a new one if
    it has none), every attribute in the target's own type; one the new geometry lacks is zero (the wear bake
    rewrites TEXCOORD_3 after). Returns the merged glb, compacted."""
    def as_float(a, acc):
        arr = a.astype(np.float64)
        if acc.get('normalized'):
            arr /= float(np.iinfo(a.dtype).max)
        return arr

    def store(arr, acc):
        dt = TYPES_[acc['componentType']]
        if acc.get('normalized'):
            return np.round(np.clip(arr, 0, 1) * np.iinfo(dt).max).astype(dt)
        return arr.astype(dt)
    # Everything as plain arrays first.
    prims = []
    for prim in g['meshes'][0]['primitives']:
        prims.append({'mat': prim['material'], 'idx': accessor(g, bin_, prim['indices']).astype(np.uint32).reshape(-1),
                      'att': {k: (accessor(g, bin_, i), g['accessors'][i]) for k, i in prim['attributes'].items()}})
    names = [m['name'] for m in g['materials']]
    for prim in g2['meshes'][0]['primitives']:
        name = g2['materials'][prim['material']]['name']
        idx = accessor(g2, b2, prim['indices']).astype(np.uint32).reshape(-1)
        src = {k: (accessor(g2, b2, i), g2['accessors'][i]) for k, i in prim['attributes'].items()}
        n = len(src['POSITION'][0])
        if name not in names:
            g['materials'].append(g2['materials'][prim['material']])
            names.append(name)
            prims.append({'mat': len(names) - 1, 'idx': idx, 'att': src})
            continue
        t = next(q for q in prims if q['mat'] == names.index(name))
        base = len(t['att']['POSITION'][0])
        for k, (arr, acc) in list(t['att'].items()):
            comps = arr.shape[1] if arr.ndim > 1 else 1
            if k in src:
                add = as_float(src[k][0], src[k][1])
                if add.shape[1] < comps:
                    add = np.hstack([add, np.ones((n, comps - add.shape[1]))])
                add = add[:, :comps]
            else:
                add = np.zeros((n, comps))
            t['att'][k] = (np.vstack([arr, store(add, acc)]), acc)
        t['idx'] = np.concatenate([t['idx'], idx + base])
    # Written back as one buffer.
    views, chunks, accs, out = [], [], [], []
    off = 0

    def put(arr, a0, target):
        nonlocal off
        raw = np.ascontiguousarray(arr).tobytes()
        pad = (4 - len(raw) % 4) % 4
        views.append({'buffer': 0, 'byteOffset': off, 'byteLength': len(raw), 'target': target})
        chunks.append(raw + b'\0' * pad)
        off += len(raw) + pad
        a = {k: v for k, v in a0.items() if k not in ('bufferView', 'byteOffset', 'min', 'max', 'count')}
        a['bufferView'] = len(views) - 1
        a['count'] = int(arr.shape[0])
        if a0.get('min') is not None:
            m = arr.reshape(arr.shape[0], -1)
            a['min'] = [float(x) for x in m.min(axis=0)]
            a['max'] = [float(x) for x in m.max(axis=0)]
        accs.append(a)
        return len(accs) - 1
    for q in prims:
        at = {k: put(arr, acc, 34962) for k, (arr, acc) in q['att'].items()}
        out.append({'attributes': at, 'indices': put(q['idx'], {'componentType': 5125, 'type': 'SCALAR'}, 34963),
                    'material': q['mat'], 'mode': 4})
    g['meshes'][0]['primitives'] = out
    g['accessors'], g['bufferViews'], g['buffers'] = accs, views, [{'byteLength': off}]
    return g, bytearray(b''.join(chunks))


def step_shell():
    g, bin_ = base_glb('shell')
    n = move_in_box(g, bin_, pivot('shell'), NECK_BOX, (0.0, 0.0, -NECK_BACK))
    assert n >= 1, "the filler neck wasn't found"
    k = drop_in_boxes(g, bin_, pivot('shell'), A_FRAME_SHELL)
    assert k == 3, 'the A-frame gantry legs and braces were not found (%d)' % k
    print('shell: %d pieces of the filler neck moved %.2f m back' % (n, NECK_BACK))
    return {'shell': compact(g, bin_)}


def set_filler(write):
    p = os.path.join(ROOT, 'Data', 'Fix', 'works.json')
    w = json.load(open(p))
    ok = w[KIND]['filler'] == FILLER
    if write and not ok:
        w[KIND]['filler'] = FILLER
        json.dump(w, open(p, 'w'), indent=1)
        open(p, 'a').write('\n')
    # (Its filler for water getting in when she fords, Data/Sim/Vehicles/_water.json, is the same place.)
    wp = os.path.join(ROOT, 'Data', 'Sim', 'Vehicles', '_water.json')
    return ok and json.load(open(wp))['kinds'][KIND]['filler'] == FILLER


def neck_moved(g, bin_):
    piv = pivot('shell')
    lo, hi = np.array(NECK_BOX[0]), np.array(NECK_BOX[1])
    back = np.array((0.0, 0.0, -NECK_BACK))
    n_old = n_new = 0
    for prim in g['meshes'][0]['primitives']:
        d = accessor(g, bin_, prim['attributes']['POSITION']).astype(np.float64) + piv
        n_old += int(((d >= lo) & (d <= hi)).all(axis=1).sum())
        n_new += int(((d >= lo + back) & (d <= hi + back)).all(axis=1).sum())
    return n_new > 20 and n_old < n_new // 4 and drop_in_boxes(g, bytearray(bin_), piv, A_FRAME_SHELL) == 0


# Dead Iron's A-frame gantry on her bed: two legs from hinge brackets on the deck to a head sheave over her
# tail, two cross braces, two back stays from the head to lugs on the locker body's back, and the bed winch's
# rope up to the sheave. The legs, braces and sheave move as one (gantry_boom, about its foot pin GANTRY_PIN);
# the stays and rope are made again as movers (surveyor3_parts.py); the brackets stay.
GANTRY_PIN = (0.0, 1.53, -2.72)
A_FRAME = [((-0.95, 2.29, -4.60), (0.95, 3.75, -1.43)),     # (fixed) back stays to the locker body
           ((-0.02, 1.89, -4.57), (0.02, 3.86, -2.03)),     # (fixed) its rope
           ((-0.04, 3.58, -4.69), (0.04, 3.85, -4.41))]     # (fixed) head sheave
SHEAVE = A_FRAME[2:]
A_FRAME_SHELL = [((-1.01, 1.43, -4.60), (1.01, 3.76, -2.65)),   # (shell) its two legs to the head
                 ((-0.63, 2.22, -3.39), (0.63, 2.29, -3.31)),   # (shell) its cross braces
                 ((-0.31, 2.96, -4.00), (0.31, 3.04, -3.92))]


def step_gantry():
    g, bin_ = base_glb('shell')
    k = drop_in_boxes(g, bin_, pivot('shell'), A_FRAME_SHELL, keep=True)
    g2, b2 = base_glb('fixed')
    s = drop_in_boxes(g2, b2, pivot('fixed'), SHEAVE, keep=True)
    assert k == 3 and s == 1, 'the A-frame gantry was not found (%d, %d)' % (k, s)
    shift(g, bin_, pivot('shell') - np.array(GANTRY_PIN))
    shift(g2, b2, pivot('fixed') - np.array(GANTRY_PIN))
    g, bin_ = compact(g, bin_)
    g2, b2 = compact(g2, b2)
    print('gantry_boom: its legs, braces and head sheave (%d pieces) as one, about its foot pin' % (k + s))
    return {'gantry_boom': append_glb(g, bin_, g2, b2)}


def step_fixed():
    g, bin_ = base_glb('fixed')
    n = drop_in_boxes(g, bin_, pivot('fixed'), A_FRAME)
    assert n == 3, 'the A-frame gantry\'s stays, rope and sheave were not found (%d pieces)' % n
    print('fixed: the A-frame gantry\'s stays, rope and sheave (%d pieces) taken off (they move now)' % n)
    piv = pivot('fixed')
    k = move_in_box(g, bin_, piv, BUMPER_FITTINGS, (0.0, 0.0, FRONT_OUT))
    w = move_in_box(g, bin_, piv, WINCH_BOX, (0.0, 0.0, WINCH_OUT))
    r = sum(stretch_in_box(g, bin_, piv, b, (0.0, 0.0, FRONT_OUT)) for b in RAIL_ENDS)
    s = stretch_in_box(g, bin_, piv, SHAFT_END, (0.0, 0.0, WINCH_OUT))
    assert k >= 10 and w >= 13 and r >= 24 and s >= 4, (k, w, r, s)
    print('fixed: front winch (%d pieces) %.3f m out, in front of the grille; the fairlead and tow eyes (%d pieces) '
          '%.2f m out with the bumper on lengthened frame horns' % (w, WINCH_OUT, k, FRONT_OUT))
    return {'fixed': compact(g, bin_)}


# The front winch (the person: "The front winch needs the cable reel to be mounted in front of the grill not
# clipped through it"). Dead Iron's drum (0.4 m flanges round z 3.02) stood through the grille (its face at
# z 3.13) with 10 cm to the bumper. As on the real winch trucks, the bumper goes out on lengthened frame horns
# and the winch sits between it and the grille: the bumper and what is fitted ahead of it (fairlead, tow
# eyes, the front upgrades: surveyor3_parts.py moves their places) FRONT_OUT forward, the winch (drum, gearbox,
# lever, its mounting plates and cross member) WINCH_OUT, the frame rails' ends and the winch's drive shaft
# stretched to meet them.
FRONT_OUT = 0.35
WINCH_OUT = 0.34
BUMPER_FITTINGS = ((-1.0, 0.6, 3.30), (1.0, 1.2, 3.60))
WINCH_BOX = ((-0.46, 0.75, 2.79), (0.46, 1.37, 3.27))
RAIL_ENDS = [((-0.46, 0.83, 3.2), (-0.34, 1.07, 3.25)), ((0.34, 0.83, 3.2), (0.46, 1.07, 3.25))]
SHAFT_END = ((-0.38, 0.90, 2.80), (-0.32, 1.14, 2.86))
GRILLE_FACE = 3.1305


def winch_clear(g, bin_):
    """Nothing of hers in fixed inside the grille's box (x +-0.5, y 0.72-1.88, z 2.96 to its face) but the
    frame rails beside it."""
    piv = pivot('fixed')
    for prim in g['meshes'][0]['primitives']:
        pos = accessor(g, bin_, prim['attributes']['POSITION']).astype(np.float64) + piv
        tri = accessor(g, bin_, prim['indices']).astype(np.int64).reshape(-1)
        d = pos[np.unique(tri)]
        if (((np.abs(d[:, 0]) < 0.34) & (d[:, 1] > 0.72) & (d[:, 1] < 1.88) & (d[:, 2] > 2.96) & (d[:, 2] < GRILLE_FACE))).any():
            return False
    return True


def a_frame_gone(g, bin_):
    return drop_in_boxes(g, bytearray(bin_), pivot('fixed'), A_FRAME, taller=0.05) == 0


def gantry_whole(g, bin_):
    """Its legs (the tallest piece, from the hinges to the head) in gantry_boom, about its pin."""
    tall = 0.0
    for prim in g['meshes'][0]['primitives']:
        pos = accessor(g, bin_, prim['attributes']['POSITION']).astype(np.float64)
        tall = max(tall, float(np.ptp(pos[:, 1])))
    return tall > 2.2


# Dead Iron's empty tool clamps hanging in the air over her bed (shovel and plank clamps: planks and shovels
# are bought now, not carried, so they held nothing) - the spare wheel's carrier stands where the right-hand
# ones were.
LOOSE_CLAMPS = [((-1.2, 1.55, -3.45), (-0.79, 1.86, -2.17)),
                ((0.34, 1.60, -3.42), (1.2, 1.74, -2.08)),
                # and the locker body's two side doors Dead Iron drew as plates, with their handles: each is a
                # hinged part of its own now (lockerDoorL/R, Tools/vehicles/surveyor3_parts.py).
                ((1.14, 1.49, -1.53), (1.19, 2.27, -0.38)),
                ((-1.19, 1.49, -1.53), (-1.14, 2.27, -0.38))]


def step_fixtures():
    g, bin_ = base_glb('fixtures')
    n = drop_in_boxes(g, bin_, pivot('fixtures'), LOOSE_CLAMPS)
    print('fixtures: %d pieces of empty tool clamps and the old locker door plates taken off' % n)
    return {'fixtures': compact(g, bin_)}


def clamps_gone(g, bin_):
    return drop_in_boxes(g, bytearray(bin_), pivot('fixtures'), LOOSE_CLAMPS) == 0


def step_bumper():
    # (Dead Iron's bumper as it was: Tools/vehicles/surveyor3_parts.py adds the step plate over the winch to it.)
    return {'bumper': base_glb('bumper')}


STEPS = [step_shell, step_fixed, step_gantry, step_fixtures, step_bumper]
CHECKS = {'shell': neck_moved, 'gantry_boom': gantry_whole, 'fixed': lambda g, b: a_frame_gone(g, b) and winch_clear(g, b), 'fixtures': clamps_gone}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true', help='fail if the parts or works.json differ from what this writes')
    a = ap.parse_args()
    bad = []
    if a.check:
        # (The wear bake splits vertices along its seams after this writes, so the check looks at where the
        # moved and taken-off pieces are, not at the bytes.)
        bad = [pid for pid, ok in CHECKS.items() if not ok(*read(os.path.join(VDIR, 'parts', pid + '.glb')))]
    else:
        for step in STEPS:
            for pid, (g, bin_) in step().items():
                write_raw(os.path.join(VDIR, 'parts', pid + '.glb'), g, bin_)
    if not set_filler(not a.check) and a.check:
        bad.append('works.json filler')
    if bad:
        sys.exit('surveyor3: out of date: ' + ', '.join(bad))
    print('surveyor3: ok' if a.check else 'surveyor3: written')


if __name__ == '__main__':
    main()
