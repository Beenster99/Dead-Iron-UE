#!/usr/bin/env python3
"""
Nothing in an engine bay pokes through the bonnet shut over it (the person, 0.13.0 playtest: "injectors poke
through the bonnet of the kintail").

    python3 Tools/vehicles/bonnet_clearance.py           # lower every engine part that stands into its bonnet
    python3 Tools/vehicles/bonnet_clearance.py --check   # fail if any does (CI)

For every kind, each part Tools/vehicles/engine_parts.py put on her engine (vehicle.json "maker":
"engine_parts": injectors, plug leads, filters, hoses...) and each spark or glow plug Tools/vehicles/plugs.py
stood on her head (`swap` "plug" or "glow"; the person, 15 Dec 2026: "the injectors on the kintail still stick
out above the bonnet": the pins through the Wayfarer's bonnet were its glow plugs, which this didn't look at)
is looked at from straight below its bonnet, lid or
bonnet halves as they are shut: the highest point of the part under each of its top's points must sit at least
CLEAR under the panel's underside there. One that doesn't is lowered (its pivot and box in vehicle.json, and its
entry in Data/Vehicles/engine_parts.json, which engine_parts.py --check keeps vehicle.json to) by as much as
it pokes in plus CLEAR. Its model is about its pivot, so the model goes with it; the game reads both files.

Pure Python and numpy (glb reading as Tools/vehicles/baked_parts.py). Running it twice changes nothing.
"""
import argparse, json, os, sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
VEH = os.path.join(ROOT, 'Data', 'Vehicles')
ENGINE_PARTS = os.path.join(VEH, 'engine_parts.json')
sys.path.insert(0, HERE)
from baked_parts import read, prims_of  # noqa: E402

CLEAR = 0.01     # m under the panel at least
LIDS = ('lid', 'bonnet', 'bonnetL', 'bonnetR', 'bonnetSideL', 'bonnetSideR')
TOP_BAND = 0.03  # m: the part's points this near its top are the ones looked up from


def tris_of(kind, e):
    """A part's triangles in her frame (n, 3, 3)."""
    g, b = read(os.path.join(VEH, kind, e['file']))
    out = []
    for m in range(len(g['meshes'])):
        for p in prims_of(g, b, m):
            pos = p['POSITION'].astype(np.float64) + np.array(e['pivot'], np.float64)
            out.append(pos[p['indices'].reshape(-1, 3)])
    return np.concatenate(out) if out else np.zeros((0, 3, 3))


def underside(tris, pts):
    """For each point, the height of the lowest triangle straight above it (inf where none)."""
    out = np.full(len(pts), np.inf)
    if not len(tris):
        return out
    a, b, c = tris[:, 0], tris[:, 1], tris[:, 2]
    # In plan (x, z): barycentric test of every point against every triangle, in chunks.
    ax, az, bx, bz, cx, cz = a[:, 0], a[:, 2], b[:, 0], b[:, 2], c[:, 0], c[:, 2]
    det = (bz - cz) * (ax - cx) + (cx - bx) * (az - cz)
    ok = np.abs(det) > 1e-12
    a, b, c, ax, az, bx, bz, cx, cz, det = (v[ok] for v in (a, b, c, ax, az, bx, bz, cx, cz, det))
    for i in range(0, len(pts), 256):
        P = pts[i:i + 256]
        px, pz = P[:, 0:1], P[:, 2:3]
        l1 = ((bz - cz) * (px - cx) + (cx - bx) * (pz - cz)) / det
        l2 = ((cz - az) * (px - cx) + (ax - cx) * (pz - cz)) / det
        l3 = 1 - l1 - l2
        inside = (l1 >= 0) & (l2 >= 0) & (l3 >= 0)
        y = l1 * a[:, 1] + l2 * b[:, 1] + l3 * c[:, 1]
        y = np.where(inside & (y > P[:, 1:2] - 0.2), y, np.inf)
        out[i:i + 256] = y.min(axis=1)
    return out


def poke(kind, v, lids):
    """{part id: how far (m) to lower it} for her engine parts that stand into a shut bonnet."""
    out = {}
    for e in v['parts']:
        if (e.get('maker') != 'engine_parts' and e.get('swap') not in ('plug', 'glow')) or e.get('addon'):
            continue
        t = tris_of(kind, e)
        if not len(t):
            continue
        pts = t.reshape(-1, 3)
        top = pts[pts[:, 1] > pts[:, 1].max() - TOP_BAND]
        worst = np.inf
        for lt in lids:
            u = underside(lt, top)
            hit = np.isfinite(u)
            if hit.any():
                worst = min(worst, float((u[hit] - top[hit, 1]).min()))
        if worst < CLEAR - 1e-4:
            out[e['id']] = round(CLEAR - worst, 4)
    return out


def shift(e, dy):
    e['pivot'][1] = round(e['pivot'][1] - dy, 4)
    if 'pivotUE' in e:
        e['pivotUE'][2] = round(e['pivot'][1] * 100, 2)
    for k in ('min', 'max'):
        e['bounds'][k][1] = round(e['bounds'][k][1] - dy, 4)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    ep = json.load(open(ENGINE_PARTS))
    bad = []
    for kind in sorted(os.listdir(VEH)):
        path = os.path.join(VEH, kind, 'vehicle.json')
        if not os.path.exists(path):
            continue
        v = json.load(open(path))
        lids = [tris_of(kind, e) for e in v['parts'] if e['id'] in LIDS and not e.get('addon')]
        if not lids:
            continue
        low = poke(kind, v, lids)
        for pid, dy in sorted(low.items()):
            bad.append('%s %s stands %.0f mm into its bonnet' % (kind, pid, (dy - CLEAR) * 1000))
            if a.check:
                continue
            for e in v['parts']:
                if e['id'] == pid:
                    shift(e, dy)
            for e in ep['kinds'].get(kind, []):
                if e['id'] == pid:
                    e['pivot'][1] = round(e['pivot'][1] - dy, 4)
                    for k in ('min', 'max'):
                        e['bounds'][k][1] = round(e['bounds'][k][1] - dy, 4)
        if low and not a.check:
            with open(path, 'w') as f:
                json.dump(v, f, indent=1)
                f.write('\n')
    if a.check:
        for b in bad:
            print('bonnet_clearance:', b)
        print('bonnet_clearance: %s' % ('FAIL' if bad else 'every engine part clears its bonnet'))
        sys.exit(1 if bad else 0)
    if bad:
        with open(ENGINE_PARTS, 'w') as f:
            json.dump(ep, f, indent=1)
            f.write('\n')
    for b in bad:
        print('lowered:', b)
    print('bonnet_clearance: %d part(s) lowered' % len(bad))


if __name__ == '__main__':
    main()
