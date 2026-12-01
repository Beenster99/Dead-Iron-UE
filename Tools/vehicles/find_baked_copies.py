#!/usr/bin/env python3
"""
Finds the old copy of every part we drew again as a part of its own, still baked into the meshes Dead Iron
exported (the person, 1 Dec 2026: "brake drums need to be removed original model. Please go across all new
parts and check that the equivalent part has been removed from the original models. Across all vehicles and
all new parts").

    python3 Tools/vehicles/find_baked_copies.py --trace <dir>      # writes Data/Vehicles/baked_copies.json

Every new removable part (Tools/vehicles/running_parts.py, engine_parts.py, plugs.py, drains.py, and the
battery locker Unreal draws itself, Fix/UDIBatteryLocker) was modelled from scratch, but Dead Iron had
already drawn most of those things as part of a mesh that never comes off: a brake drum on each axle end,
a universal joint at each propeller shaft's end, the water pump, fan belt, hoses and injectors on the
engine, the air cleaner, the fuel pipe from the tank, a regulator box on the firewall, the spring
shackles, the steering box, and in her `fixtures` its own sump plug, oil filter can and batteries. With
the new part off, the old one stayed in sight.

Which of Dead Iron's pieces each one is comes from its own drawing, not from guessing at shapes: the
export can trace every triangle back to the line of src/view/truck/*.ts that drew it
(`python3 Tools/vehicles/export_vehicles.py --dead-iron <checkout> --trace <dir>` writes <kind>.trace.json).
DRAWN below names those lines at the pinned commit (64766a9). The three things Dead Iron's live parts draw
(view/truck/liveParts.ts: plain three.js meshes, so no line to trace) are told by their shape in `fixtures`:
its sump plug, its oil filter can, and everything in her battery locker's box (Data/Fix/works.json `locker`).

A copy is only taken out of a kind that has the new part it duplicates (NEEDS). This writes the list of
copies, each a connected island of one mesh (its triangle count and its box, in vehicle.json's frame), to
Data/Vehicles/baked_copies.json; Tools/vehicles/baked_parts.py takes them out of the part meshes and the
assembled model, and its --check (CI) fails if any is back. Re-run this only after re-exporting with a
trace; the json is what the rest reads.

Kept on purpose (judged by looking, 1 Dec 2026): each drum's backplate (it carries the shoes; a real one
stays on the axle with the drum off), the crankshaft's pulley, the steering arms and track rod, the swivel
balls, the bellhousing round the clutch, the wheel studs (Unreal's wheel nuts screw onto them,
Tools/workshop/wheel_nuts.py), the other end's universal joint (no new part there), and the fuel pipes from
lift pump to filter to injection pump (no new part for them).
"""
import argparse, json, os, sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
from ancillaries import islands  # noqa: E402
from baked_parts import read, prims_of, is_new  # noqa: E402

# family: (what it is, the new part(s) that replace it, Dead Iron's lines that drew the old one).
# A line is 'file:line' (every piece it drew) or 'file:line:col' (one call on a line of several).
DRAWN = {
    'drum': ('brake drum', ('drum',), ['running.ts:103']),
    'joint': ('universal joint at the axle end of the propeller shaft', ('joint',), ['running.ts:163', 'running.ts:164']),
    'waterPump': ('water pump and its pulley', ('waterPump',),
                  ['bonnet.ts:218', 'bonnet.ts:219', 'drover.ts:206:10', 'scout.ts:459:10', 'wayfarer.ts:342:10']),
    'fanBelt': ('fan belt', ('fanBelt',), ['bonnet.ts:223']),
    'hoses': ('radiator hoses and their clips', ('hoseTop', 'hoseBottom'),
              ['bonnet.ts:224', 'bonnet.ts:225', 'bonnet.ts:226', 'drover.ts:207', 'scout.ts:460', 'wayfarer.ts:358', 'colossus.ts:144']),
    'injector': ('injectors and their pipes', ('injector',),
                 ['bonnet.ts:240', 'bonnet.ts:241', 'drover.ts:215', 'drover.ts:216', 'scout.ts:465', 'scout.ts:466',
                  'wayfarer.ts:330', 'wayfarer.ts:364', 'colossus.ts:134']),
    'fuelLine': ('fuel pipe from the tank to the lift pump', ('fuelLine',),
                 ['bonnet.ts:257', 'drover.ts:223', 'scout.ts:472', 'wayfarer.ts:370']),
    'airFilter': ('air cleaner, its bracket and intake hose', ('airFilter', 'intakeHose'),
                  ['bonnet.ts:274', 'bonnet.ts:275', 'bonnet.ts:276', 'bonnet.ts:277', 'drover.ts:124', 'drover.ts:125',
                   'scout.ts:480', 'scout.ts:481', 'wayfarer.ts:337', 'wayfarer.ts:338', 'colossus.ts:151']),
    'regulator': ('control box on the firewall', ('regulator',), ['bonnet.ts:293']),
    'shackle': ('spring shackle plates', ('shackle',), ['chassis.ts:40']),
    'steeringBox': ('steering box, its drop arm and column', ('steeringBox',), ['chassis.ts:75', 'chassis.ts:76', 'chassis.ts:77']),
}
# Only the joints at the new joints' places (the shaft's other end keeps its own).
NEAR = {'joint': 0.12}

# Dead Iron's live parts in `fixtures` (liveParts.ts makeOil): its sump plug, a six-sided head 28 mm across,
# and its oil filter can, 96 mm across and 110 long. Sizes sorted, metres.
SUMP_PLUG = (24, (0.016, 0.024, 0.028))
FILTER_CAN = (40, (0.091, 0.096, 0.11))


def stem(pid):
    return pid.rstrip('0123456789')


def labeller(trace):
    """A function from a triangle's middle (vehicle.json's frame) to the Dead Iron line that drew it."""
    d = json.load(open(trace))
    T = np.array([t[1:] for t in d['tris']], dtype=np.float64)
    S = [d['src'][t[0]] for t in d['tris']]
    cell = 0.004
    grid = {}
    for i, k in enumerate(map(tuple, np.floor(T / cell).astype(np.int64))):
        grid.setdefault(k, []).append(i)

    def look(c):
        k = np.floor(c / cell).astype(np.int64)
        best, bd = None, 0.0045   # (the export pushes flickering faces up to 2.5 mm back)
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    for i in grid.get((k[0] + dx, k[1] + dy, k[2] + dz), ()):
                        dd = np.abs(T[i] - c).max()
                        if dd < bd:
                            bd, best = dd, S[i]
        return best
    return look


def line_of(label):
    """'bonnet.ts:218:10 < bonnet.ts:30:5' -> ('bonnet.ts:218', 'bonnet.ts:218:10')."""
    first = (label or '').split(' < ')[0]
    parts = first.split(':')
    return ':'.join(parts[:2]), ':'.join(parts[:3])


def sized(n, ext, want):
    return n == want[0] and np.allclose(np.sort(ext), want[1], atol=0.004)


def find(folder, kind, look, works):
    v = json.load(open(os.path.join(folder, 'vehicle.json')))
    has = {stem(e['id']) for e in v['parts']}
    new_boxes = {}
    for e in v['parts']:
        if is_new(e) and 'bounds' in e:
            new_boxes.setdefault(stem(e['id']), []).append((np.array(e['bounds']['min']), np.array(e['bounds']['max'])))
    wanted = {}
    for fam, (_, needs, lines) in DRAWN.items():
        if any(n in has for n in needs):
            for l in lines:
                wanted[l] = fam
    locker = None
    L = (works or {}).get('locker')
    if L:   # (works.json's frame is Dead Iron's: x her right, -z forward)
        locker = (np.array([-L['x1'], L['y0'], -L['z1']]) - 0.02, np.array([-L['x0'], L['y1'], -L['z0']]) + 0.02)
    out = []
    for e in v['parts']:
        if is_new(e) or e.get('group') not in ('part', 'fixed', 'fixtures', 'shell', 'running'):
            continue
        path = os.path.join(folder, e['file'])
        if not os.path.exists(path):
            continue
        g, bin_ = read(path)
        piv = np.array(e.get('pivot', [0, 0, 0]), dtype=np.float64)
        for p in prims_of(g, bin_):
            tri = p['indices'].reshape(-1, 3)
            if not len(tri):
                continue
            pos = p['POSITION'].astype(np.float64) + piv
            for isl in islands({'POSITION': p['POSITION'], 'indices': p['indices']}):
                v3 = pos[tri[isl]]
                lo, hi = v3.reshape(-1, 3).min(axis=0), v3.reshape(-1, 3).max(axis=0)
                fam = why = None
                if e['id'] == 'fixtures':
                    mid = (lo + hi) / 2
                    if 'sumpPlug' in has and sized(len(isl), hi - lo, SUMP_PLUG) and any(np.linalg.norm(mid - (a + b) / 2) < 0.15 for a, b in new_boxes.get('sumpPlug', [])):
                        fam, why = 'sumpPlug', "Dead Iron's sump plug (liveParts.ts)"
                    elif 'oilFilter' in has and sized(len(isl), hi - lo, FILTER_CAN):
                        fam, why = 'oilFilter', "Dead Iron's oil filter can (liveParts.ts)"
                if fam is None and locker is not None and (lo >= locker[0]).all() and (hi <= locker[1]).all():
                    fam, why = 'locker', "Dead Iron's battery locker and batteries (Unreal draws its own: Fix/UDIBatteryLocker)"
                if fam is None and look is not None:
                    labs = [look(c) for c in v3.mean(axis=1)[::max(1, len(isl) // 8)]]
                    labs = [l for l in labs if l]
                    if labs:
                        lab = max(set(labs), key=labs.count)
                        ln, lc = line_of(lab)
                        f = wanted.get(lc) or wanted.get(ln)
                        if f and f in NEAR:
                            mid = (lo + hi) / 2
                            if not any((mid >= a - NEAR[f]).all() and (mid <= b + NEAR[f]).all() for a, b in new_boxes.get(f, [])):
                                f = None
                        if f:
                            fam, why = f, "Dead Iron's %s (%s)" % (DRAWN[f][0], ln)
                if fam:
                    out.append({'mesh': e['id'], 'of': fam, 'what': why, 'tris': int(len(isl)),
                                'min': [round(float(x), 4) + 0.0 for x in lo], 'max': [round(float(x), 4) + 0.0 for x in hi]})
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--trace', required=True, help="the export's trace folder (<kind>.trace.json)")
    ap.add_argument('--out', default=os.path.join(ROOT, 'Data', 'Vehicles'))
    a = ap.parse_args()
    works = json.load(open(os.path.join(ROOT, 'Data', 'Fix', 'works.json')))
    res = {}
    for kind in sorted(os.listdir(a.out)):
        folder = os.path.join(a.out, kind)
        if not os.path.isfile(os.path.join(folder, 'vehicle.json')):
            continue
        tp = os.path.join(a.trace, kind + '.trace.json')
        look = labeller(tp) if os.path.exists(tp) else None
        found = find(folder, kind, look, works.get(kind))
        if found:
            res[kind] = found
        fams = {}
        for f in found:
            fams[f['of']] = fams.get(f['of'], 0) + 1
        print('%-10s %s%s' % (kind, ', '.join('%s %d' % kv for kv in sorted(fams.items())) or 'none', '' if look else ' (no trace)'))
    path = os.path.join(a.out, 'baked_copies.json')
    with open(path, 'w') as fh:
        json.dump({'about': 'Old copies of parts drawn again as parts of their own, baked into the meshes that stay on: '
                   'Tools/vehicles/find_baked_copies.py writes this, Tools/vehicles/baked_parts.py takes them out.',
                   'kinds': res}, fh, indent=1)
        fh.write('\n')
    print('wrote', os.path.relpath(path, ROOT))


if __name__ == '__main__':
    main()
