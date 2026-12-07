#!/usr/bin/env python3
"""
Where each truck's cab light hangs (the person, 7 Dec 2026: "Please add internal cabin lights and a switch for
each vehicle"; Docs/CabLightsWipers.md): under her cab roof, over the middle of the two seats, found by looking
straight up from between the driver's and the passenger's eyes (Data/Vehicles/cabs.json) through every part of
her as modelled, today's look (Data/Vehicles) and the rebuilt one (Data/VehiclesRebuild) each.

    python3 Tools/vehicles/cab_lights.py [--check]

Writes Data/Vehicles/cab_lights.json: for each kind with a seat and each look, the lamp's place (cabs.json's
design frame: metres, x right, y up, -z forward) on the face of what is over it, and that face's height. A cab
with nothing over the seats close enough (the Thane's driver sits with his head out of the hatch) has it on the
hull's roof plate over his knees, looked for from lower down. --check (CI) fails if the file is not as this
would write it.
"""
import argparse
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
OUT = os.path.join(ROOT, 'Data', 'Vehicles', 'cab_lights.json')
LOOKS = {'today': os.path.join(ROOT, 'Data', 'Vehicles'), 'rebuild': os.path.join(ROOT, 'Data', 'VehiclesRebuild')}
REACH = 0.9          # m above the eyes a roof may be
LAMP_DROP = 0.022    # the lamp's middle under the roof's face (its housing is 4 cm deep)
sys.path.insert(0, HERE)
from wipers import accessor, read_glb  # noqa: E402


def triangles(path, pivot):
    j, b = read_glb(path)
    out = []
    for m in j['meshes']:
        for p in m['primitives']:
            mat = j['materials'][p['material']]['name'] if 'material' in p else ''
            if mat.split('.')[0] in ('glass', 'lamp_lens', 'lamp_red', 'lamp_amber'):
                continue
            pos = accessor(j, b, p['attributes']['POSITION']).astype(float) + pivot
            idx = accessor(j, b, p['indices']).reshape(-1, 3)
            out.append(pos[idx])
    return np.concatenate(out) if out else np.zeros((0, 3, 3))


def up_hit(tris, o):
    """The nearest height above o (glTF frame) at which a straight-up ray meets a triangle, or None."""
    a, b, c = tris[:, 0], tris[:, 1], tris[:, 2]
    # (Only triangles over the point: its x and z inside the triangle's, in plan.)
    def cross2(p, q, r):
        return (q[:, 0] - p[:, 0]) * (r[:, 2] - p[:, 2]) - (q[:, 2] - p[:, 2]) * (r[:, 0] - p[:, 0])
    O = np.broadcast_to(o, a.shape)
    d1, d2, d3 = cross2(a, b, O), cross2(b, c, O), cross2(c, a, O)
    inside = ((d1 >= 0) & (d2 >= 0) & (d3 >= 0)) | ((d1 <= 0) & (d2 <= 0) & (d3 <= 0))
    area = cross2(a, b, c)
    ok = inside & (np.abs(area) > 1e-12)
    if not ok.any():
        return None
    a, b, c, area = a[ok], b[ok], c[ok], area[ok]
    O = O[:len(a)]
    # Barycentric weights in plan give the height there.
    wa = cross2(b, c, O) / area
    wb = cross2(c, a, O) / area
    wc = 1 - wa - wb
    y = wa * a[:, 1] + wb * b[:, 1] + wc * c[:, 1]
    y = y[y > o[1] + 0.05]
    return float(y.min()) if len(y) else None


def plan():
    cabs = json.load(open(os.path.join(ROOT, 'Data', 'Vehicles', 'cabs.json')))
    out = {'_note': __doc__.strip().split('\n\n')[0].replace('\n', ' ')}
    for kind in sorted(k for k in cabs if not k.startswith('_')):
        seat = cabs[kind]
        e, pe = np.array(seat['eye']), np.array(seat.get('passengerEye', [-seat['eye'][0]] + seat['eye'][1:]))
        mid = (e + pe) / 2
        out[kind] = {}
        for look, d in LOOKS.items():
            vp = os.path.join(d, kind, 'vehicle.json')
            if not os.path.exists(vp):
                continue
            v = json.load(open(vp))
            tris = []
            for p in v['parts']:
                f = p.get('file')
                if not f or p.get('instances') or p['id'].startswith(('wheel', 'upg_')) or not os.path.exists(os.path.join(d, kind, f)):
                    continue
                tris.append(triangles(os.path.join(d, kind, f), np.array(p['pivot'])))
            tris = np.concatenate(tris)
            # glTF (x left, z forward) from the design frame (x right, -z forward).
            o = np.array([-mid[0], mid[1], -mid[2]])
            roof = up_hit(tris, o)
            how = 'roof'
            if roof is None or roof - o[1] > REACH:
                # (Head out of a hatch: the hull's plate over his knees, looked for from 60 cm lower and a little ahead.)
                o2 = o + np.array([0.0, -0.6, 0.25])
                roof = up_hit(tris, o2)
                o = o2
                how = 'plate'
            if roof is None:
                raise SystemExit('cab_lights.py: %s %s: nothing over the seats to hang a lamp from' % (kind, look))
            at = [round(-o[0], 4) + 0.0, round(roof - LAMP_DROP, 4), round(-o[2], 4) + 0.0]
            out[kind][look] = {'at': at, 'face': round(roof, 4), 'on': how}
    return (json.dumps(out, indent=1) + '\n').encode()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    data = plan()
    old = open(OUT, 'rb').read() if os.path.exists(OUT) else None
    if a.check:
        if old is None or json.loads(old) != json.loads(data):
            print('cab_lights.py: Data/Vehicles/cab_lights.json is not as it would write it (run python3 Tools/vehicles/cab_lights.py)')
            sys.exit(1)
        print('cab_lights.py: every cab light hangs under what is over the seats')
        return
    if old != data:
        open(OUT, 'wb').write(data)
    print(data.decode())


if __name__ == '__main__':
    main()
