#!/usr/bin/env python3
"""
A sump plug on every engine and a drain tap on every radiator (Docs/Fix.md "Oil changes and coolant
flushes"; the person, 2026-11-30: a removable sump plug and a radiator drain tap on every vehicle, a tub
to catch what comes out and a place to pour the waste).

    python3 Tools/vehicles/drains.py [--out Data/Vehicles] [--check]

For each kind with an engine (Data/Sim/Vehicles/<kind>.json, not a trailer) it writes:
  * parts/sumpPlug.glb: the plug drawn round its own origin, the face of its seat on the bottom of her
    sump, its hex head and copper washer below (seen from under her), its thread above (in the sump);
  * an entry `sumpPlug` in vehicle.json: hanging `on` her engine where her engine is a part (it comes off
    before the engine), got at from under her (no bonnet), one fixing (the plug itself, turned out with
    the torque wrench), `swap` "sumpPlug" (any sump plug fits any sump), at the low back corner of her
    sump (a kind whose engine is in her hull, not a part: at her hull's drain under her engine bay);
  * her points in Data/Fix/drains.json, in the design frame of Data/Fix/works.json (metres; x right, y up
    from the ground, -z forward): `sumpPlug` where her oil runs out, and `radiatorTap` where her radiator's
    drain tap is (the bottom of her radiator, on her left), where she has a radiator. The game draws the
    tap there (Fix/UDIDrainLook) and hands turn it.

Pure Python (no Blender): the plug is a turned shape (Tools/vehicles/plugs.py's). Running it twice changes
nothing. --check says whether every kind is as this would write it (SimTest's CI runs it). Run it after
plugs.py: the plug goes in after her spark or glow plugs.

Frames: vehicle.json's (glTF: metres, y up, x her left, z forward); pivotUE as every part's: (z, -x, y)
in cm; design (works.json) = (-x, y, -z).
"""
import argparse, json, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
import plugs  # noqa: E402  (the turned shapes and the glb writer)

STEEL = plugs.STEEL
# The copper washer: the bare brass material (Tools/ue_build_vehicle_materials.py has no copper of its own) in copper's colour.
COPPER = {"tag": "brass", "finish": "brass", "paintable": False, "color": [0.72, 0.42, 0.25], "metallic": 1, "roughness": 0.35}

# A kind whose engine is in her hull, not a part (none since the Thane went): her hull's drain under her engine bay (glTF frame).
HULL_SUMP = [0.15, 0.55, -2.4]


def sump_plug():
    """A 22 mm hex sump plug: an M20 thread above the seat (in the sump), a copper washer, the hex head
    below, its face dished. 28 mm long."""
    steel, copper = plugs.Mesh(), plugs.Mesh()
    thread = plugs.thread(0.016, 0.0155, 0.0095, 0.0015)
    plugs.turn(steel, [(0.004, 0.0, False), (0.0085, 0.0003, False)] + thread + [(0.006, 0.0165, False), (0.0, 0.017, False)], 20)
    plugs.turn(copper, [(0.0095, -0.002, False), (0.0135, -0.002, False), (0.0135, 0.0, False), (0.0095, 0.0, False)], 28)
    head = [(0.0, -0.0128, False), (0.007, -0.0128, False), (0.0095, -0.0122, True), (0.0095, -0.0028, True), (0.0105, -0.002, False), (0.0, -0.002, False)]
    plugs.turn(steel, head, 30)
    return [(steel, STEEL), (copper, COPPER)], [0, -0.008, 0], [0, -0.008, 0]


def design(p):
    return [round(-p[0], 4), round(p[1], 4), round(-p[2], 4)]


def plan(out_dir):
    """Every kind's sump plug files, vehicle.json and the drains' points, as they should be: {path: bytes}."""
    files, points = {}, {}
    with open(os.path.join(out_dir, 'index.json')) as f:
        index = json.load(f)
    for kind in sorted(index['kinds']):
        kd = os.path.join(out_dir, kind)
        vpath = os.path.join(kd, 'vehicle.json')
        spath = os.path.join(ROOT, 'Data', 'Sim', 'Vehicles', kind + '.json')
        if not os.path.exists(vpath) or not os.path.exists(spath):
            continue
        with open(vpath) as f:
            v = json.load(f)
        with open(spath) as f:
            sim = json.load(f)
        if sim.get('trailer') or 'engine' not in sim:
            continue
        # (Her own plug, as it was, out first: her engine may have moved.)
        v['parts'] = [p for p in v['parts'] if p.get('swap') != 'sumpPlug']
        ids = [p['id'] for p in v['parts']]
        engine = next((p for p in v['parts'] if p['id'] == 'engine'), None)
        if engine is not None:
            lo, hi = plugs.engine_box(kd, engine)
            ep = engine['pivot']
            # The low back corner of her sump, a little in from her right of the middle.
            pv = [ep[0] + (lo[0] + hi[0]) / 2 - 0.04, ep[1] + lo[1], ep[2] + lo[2] + 0.22 * (hi[2] - lo[2])]
            on = ['engine']
            # (After her engine's own plugs: plugs.py puts them straight after her engine.)
            at = ids.index('engine') + 1
            while at < len(v['parts']) and v['parts'][at].get('swap') in ('plug', 'glow'):
                at += 1
        else:
            pv = list(HULL_SUMP)
            on = []
            # (Before her upgrades: upgrades.py takes them out and adds them back at her end.)
            at = next((i for i, q in enumerate(v['parts']) if 'upgrade' in q), len(v['parts']))
        meshes, bolt, grip = sump_plug()
        data, tris, blo, bhi = plugs.glb_bytes(meshes, 'sumpPlug', kind)
        files[os.path.join(kd, 'parts', 'sumpPlug.glb')] = data
        entry = {
            'id': 'sumpPlug', 'group': 'part', 'label': 'Sump plug', 'file': 'parts/sumpPlug.glb',
            'triangles': tris, 'pivot': plugs.r4(pv), 'pivotUE': [round(pv[2] * 100, 2), round(-pv[0] * 100, 2), round(pv[1] * 100, 2)],
            'bounds': {'min': plugs.r4([blo[k] + pv[k] for k in range(3)]), 'max': plugs.r4([bhi[k] + pv[k] for k in range(3)])},
            'surfaces': [s for _, s in meshes],
            'fixing': 'bolts', 'drawn': 'body', 'mass': 0.08, 'grip': grip, 'bolts': [bolt],
            'on': on, 'under': [], 'open': False, 'addon': False, 'swap': 'sumpPlug',
        }
        v['parts'].insert(at, entry)
        files[vpath] = (json.dumps(v, indent=1) + '\n').encode()
        # Where the oil runs out (just under the plug's head), and the radiator's tap.
        mine = {'sumpPlug': design([pv[0], pv[1] - 0.015, pv[2]])}
        rad = next((p for p in v['parts'] if p['id'] == 'radiator'), None)
        if rad is not None:
            b = rad['bounds']
            mine['radiatorTap'] = design([b['max'][0] - 0.06, b['min'][1] + 0.03, (b['min'][2] + b['max'][2]) / 2])
        points[kind] = mine
    doc = {'_note': 'Where each kind\'s oil runs out of her sump (its plug out) and her radiator\'s drain tap is, in the design frame of works.json (metres; x right, y up from the ground, -z forward). Written by Tools/vehicles/drains.py; read by Fix/UDIFixSubsystem (Docs/Fix.md "Oil changes and coolant flushes").'}
    doc.update(points)
    files[os.path.join(ROOT, 'Data', 'Fix', 'drains.json')] = (json.dumps(doc, indent=1) + '\n').encode()
    return files


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', default=os.path.join(ROOT, 'Data', 'Vehicles'))
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    files = plan(a.out)
    stale = []
    for path, data in sorted(files.items()):
        old = open(path, 'rb').read() if os.path.exists(path) else None
        if old == data:
            continue
        if path.endswith('.json') and old is not None and json.loads(old) == json.loads(data):
            continue
        stale.append(os.path.relpath(path, ROOT))
        if not a.check:
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, 'wb') as f:
                f.write(data)
    if a.check:
        if stale:
            print('drains.py: not as it would write them (run python3 Tools/vehicles/drains.py):\n  ' + '\n  '.join(stale))
            sys.exit(1)
        print('drains.py: every kind has her sump plug and drain points')
        return
    print('drains.py: %d files written' % len(stale))
    for s in stale:
        print('  ' + s)


if __name__ == '__main__':
    main()
