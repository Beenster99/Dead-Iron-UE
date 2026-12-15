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
- fixed: the static A-frame jib on her bed taken off; the hydraulic jib (upg_surveyorJib) is standard on the
  Surveyor III instead (upgrades.json `standard`, vehicle.json addon false; the person's card, 15 Dec 2026).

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
from baked_parts import read, accessor, write_raw  # noqa: E402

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


def drop_in_boxes(g, bin_, piv, boxes):
    """Drop every piece lying wholly inside one of the boxes (design frame), in place: the index list is
    rewritten without its triangles (their vertices stay in the buffer, unused). Returns how many."""
    dropped = 0
    for prim in g['meshes'][0]['primitives']:
        pos = accessor(g, bin_, prim['attributes']['POSITION']).astype(np.float64)
        ai = prim['indices']
        idx = accessor(g, bin_, ai)
        tri = idx.astype(np.int64).reshape(-1, 3)
        keep = np.ones(len(tri), bool)
        for ts in pieces(pos, tri):
            d = pos[np.unique(tri[ts].reshape(-1))] + piv
            if any((d >= np.array(lo)).all() and (d <= np.array(hi)).all() for lo, hi in boxes):
                keep[ts] = False
                dropped += 1
        if keep.all():
            continue
        a = g['accessors'][ai]
        v = g['bufferViews'][a['bufferView']]
        off = v.get('byteOffset', 0) + a.get('byteOffset', 0)
        new = tri[keep].reshape(-1).astype(idx.dtype)
        old_len = idx.nbytes
        bin_[off:off + old_len] = new.tobytes() + b'\0' * (old_len - new.nbytes)
        a['count'] = int(new.size)
    return dropped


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


def step_shell():
    g, bin_ = base_glb('shell')
    n = move_in_box(g, bin_, pivot('shell'), NECK_BOX, (0.0, 0.0, -NECK_BACK))
    assert n >= 1, "the filler neck wasn't found"
    k = drop_in_boxes(g, bin_, pivot('shell'), A_FRAME_SHELL)
    assert k == 3, 'the A-frame jib legs and braces were not found (%d)' % k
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
    return ok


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


# The static A-frame jib Dead Iron drew on her bed (mast, back stays to the locker roof, its rope and head
# sheave): the hydraulic jib (upg_surveyorJib) comes fitted instead (the person's card, 15 Dec 2026 17:21).
A_FRAME = [((-0.95, 2.29, -4.60), (0.95, 3.75, -1.43)),     # (fixed) back stays to the locker roof
           ((-0.02, 1.89, -4.57), (0.02, 3.86, -2.03)),     # (fixed) its rope
           ((-0.04, 3.58, -4.69), (0.04, 3.85, -4.41)),     # (fixed) head sheave
           ((-1.06, 1.46, -2.81), (-0.84, 1.58, -2.59)),    # (fixed) the legs' foot brackets on the bed
           ((0.84, 1.46, -2.81), (1.06, 1.58, -2.59))]
A_FRAME_SHELL = [((-1.01, 1.43, -4.60), (1.01, 3.76, -2.65)),   # (shell) its two legs to the head
                 ((-0.63, 2.22, -3.39), (0.63, 2.29, -3.31)),   # (shell) its cross braces
                 ((-0.31, 2.96, -4.00), (0.31, 3.04, -3.92))]


def step_fixed():
    g, bin_ = base_glb('fixed')
    n = drop_in_boxes(g, bin_, pivot('fixed'), A_FRAME)
    assert n == 5, 'the A-frame jib was not found (%d pieces)' % n
    print('fixed: %d pieces of the static A-frame jib taken off' % n)
    return {'fixed': compact(g, bin_)}


def a_frame_gone(g, bin_):
    return drop_in_boxes(g, bytearray(bin_), pivot('fixed'), A_FRAME) == 0


# Dead Iron's empty tool clamps hanging in the air over her bed (shovel and plank clamps: planks and shovels
# are bought now, not carried, so they held nothing) - the spare wheel's carrier stands where the right-hand
# ones were.
LOOSE_CLAMPS = [((-1.2, 1.55, -3.45), (-0.79, 1.86, -2.17)),
                ((0.34, 1.60, -3.42), (1.2, 1.74, -2.08))]


def step_fixtures():
    g, bin_ = base_glb('fixtures')
    n = drop_in_boxes(g, bin_, pivot('fixtures'), LOOSE_CLAMPS)
    print('fixtures: %d pieces of empty tool clamps taken off her bed' % n)
    return {'fixtures': compact(g, bin_)}


def clamps_gone(g, bin_):
    return drop_in_boxes(g, bytearray(bin_), pivot('fixtures'), LOOSE_CLAMPS) == 0


STEPS = [step_shell, step_fixed, step_fixtures]
CHECKS = {'shell': neck_moved, 'fixed': a_frame_gone, 'fixtures': clamps_gone}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true', help='fail if the parts or works.json differ from what this writes')
    a = ap.parse_args()
    bad = []
    for step in STEPS:
        for pid, (g, bin_) in (step() if not a.check else {k: (None, None) for k in CHECKS}).items():
            path = os.path.join(VDIR, 'parts', pid + '.glb')
            if a.check:
                # (The wear bake splits vertices along its seams after this writes, so the check looks at
                # where the moved pieces are, not at the bytes.)
                if not CHECKS[pid](*read(path)):
                    bad.append(pid)
            else:
                write_raw(path, g, bin_)
    if not set_filler(not a.check) and a.check:
        bad.append('works.json filler')
    if bad:
        sys.exit('surveyor3: out of date: ' + ', '.join(bad))
    print('surveyor3: ok' if a.check else 'surveyor3: written')


if __name__ == '__main__':
    main()
