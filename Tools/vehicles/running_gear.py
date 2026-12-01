#!/usr/bin/env python3
"""
Makes each vehicle's axles, leaf springs and propeller shafts parts that come off (Shed Shop, stage SP1).

    python3 Tools/vehicles/running_gear.py [--out Data/Vehicles] [--check]

Dead Iron draws them but never takes them off, so its export (export_vehicles.py) writes them as group
"running" with nothing but a mesh and a pivot. This gives each the rest of a part's entry in
vehicle.json, worked out from what the export does say (pivots and bounds), and is run by the export
after it, so a fresh export comes out the same. Running it twice changes nothing.

  axle<n>    bolted to its two springs by four U-bolts (eight nuts). Her wheels hang on it: they come
             off first, and go back on last. A heavy axle is over what hands lift: it has an eye for
             the crane's hook.
  spring<n>  a pin at each eye. Her axle hangs on it: the axle comes off first.
  shaft<n>   four bolts in the flange at each end. It hangs on the axle it drives, so the axle stays
             until it is off. `drives` says which wheels turn by it (the truck sim reads this: no
             shaft, no drive to them).

What stays as it was: her fan (it goes with the engine's own fittings, stage SP3), the Sixty's trailer
axles (she has no parts that come off at all), and the Thane's road wheels and track plates.
Weights are the shop's own (Data/Shop/prices.json families), so the parts book and the workshop agree.
"""
import argparse, json, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
SKIP = {'sixty', 'thane'}
NEAR = 0.5   # m along her: a wheel or spring this near an axle's line is that axle's


def r4(v):
    return [round(float(x), 4) + 0.0 for x in v]


def box(p):
    """Her part's box as Dead Iron drew it (Tools/vehicles/baked_parts.py keeps it as wholeBounds when it
    takes an old copy of one of our parts out of the mesh)."""
    return p.get('wholeBounds', p['bounds'])


def family_kg(prices, kind, stem, fallback):
    slot = prices.get('kinds', {}).get(kind, {}).get('slots', {}).get(stem)
    if not slot:
        return fallback
    fam, var = slot.split(' ', 1)
    return prices['families'][fam]['variants'][var]['kg']


def axle_names(n):
    if n == 1:
        return ['Axle']
    if n == 2:
        return ['Front axle', 'Rear axle']
    return ['Front axle'] + (['Middle axle'] if n == 3 else ['Axle %d' % (i + 1) for i in range(1, n - 1)]) + ['Rear axle']


def rework(m, prices):
    kind = m['kind']
    parts = m['parts']
    by = {p['id']: p for p in parts}
    axles = sorted((p for p in parts if p['id'].startswith('axle') and p['id'][4:].isdigit()), key=lambda p: int(p['id'][4:]))
    springs = [p for p in parts if p['id'].startswith('spring') and p['id'][6:].isdigit()]
    shafts = [p for p in parts if p['id'].startswith('shaft') and p['id'][5:].isdigit()]
    wheels = [p for p in parts if p.get('group') == 'part' and isinstance(p.get('wheel'), int)]
    if not axles:
        return 0
    trailer = not shafts
    names = axle_names(len(axles))
    light = family_kg(prices, kind, 'axle', 280) < 150
    done = 0

    def base(p, label, mass, bolts, **more):
        nonlocal done
        p.update({'group': 'part', 'label': label, 'fixing': 'bolts', 'drawn': 'body', 'mass': mass, 'grip': [0, 0, 0],
                  'bolts': [r4(b) for b in bolts], 'under': [], 'open': False, 'addon': False})
        p.setdefault('on', [])
        p.update(more)
        done += 1

    for n, a in enumerate(axles):
        az = a['pivot'][2]
        own = sorted((s for s in springs if abs(s['pivot'][2] - az) < NEAR), key=lambda s: s['id'])
        # Four nuts under the axle at each spring: the U-bolts' plate.
        dz, dy = (0.045, -0.06) if light else (0.06, -0.085)
        bolts = []
        for s in own:
            sx = s['pivot'][0] - a['pivot'][0]
            for ex in (-0.035, 0.035):
                for ez in (-dz, dz):
                    bolts.append([sx + ex, dy, ez])
        mass = family_kg(prices, kind, 'axle', 280)
        more = {'on': [s['id'] for s in own], 'axle': n}
        if mass > 150:
            more['eye'] = r4([0, (box(a)['max'][1] - a['pivot'][1]) * 0.6, 0])
        base(a, names[n] if not trailer or len(axles) > 1 else 'Axle', mass, bolts, **more)
        for w in wheels:
            if abs(w['pivot'][2] - az) < NEAR and a['id'] not in w.setdefault('on', []):
                w['on'].append(a['id'])
        for k, s in enumerate(own):
            side = 'left' if s['pivot'][0] > 0 else 'right'
            b, pv = box(s), s['pivot']
            y = b['max'][1] - pv[1] - 0.02
            base(s, '%s spring, %s' % (names[n].replace(' axle', ''), side), family_kg(prices, kind, 'spring', 45),
                 [[0, y, b['max'][2] - pv[2] - 0.03], [0, y, b['min'][2] - pv[2] + 0.03]], side=side)

    for s in shafts:
        b, pv = box(s), s['pivot']
        # The axle it drives: the one nearest either of its ends.
        ends = [b['max'][2], b['min'][2]]
        best = min(((abs(e - a['pivot'][2]), i, a) for a in axles for i, e in enumerate(ends)), key=lambda t: t[0])
        _, end, a = best
        az_end = ends[end] - pv[2]
        ay = a['pivot'][1] - pv[1]
        r = 0.04
        bolts = []
        for z, y in ((az_end - (0.03 if end == 0 else -0.03), ay * 0.9), (-az_end + (0.03 if end == 0 else -0.03), -ay * 0.9)):
            for ex, ey in ((r, 0), (0, r), (-r, 0), (0, -r)):
                bolts.append([ex, y + ey, z])
        front = a is axles[0]
        # Which wheels turn by it: the front pair, or every wheel behind (a six-wheeler's rear axles are geared together).
        drives = [w['wheel'] for w in wheels if (w['wheel'] < 2) == front]
        base(s, 'Front propeller shaft' if front else 'Rear propeller shaft', family_kg(prices, kind, 'shaft', 30), bolts,
             on=[a['id']], drives=sorted(drives))
    return done


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--out', default=os.path.join(ROOT, 'Data', 'Vehicles'))
    ap.add_argument('--check', action='store_true', help='change nothing: fail if any vehicle.json would change')
    a = ap.parse_args()
    prices = json.load(open(os.path.join(ROOT, 'Data', 'Shop', 'prices.json')))
    stale = []
    for kind in sorted(os.listdir(a.out)):
        f = os.path.join(a.out, kind, 'vehicle.json')
        if not os.path.isfile(f) or kind in SKIP:
            continue
        was = open(f).read()
        m = json.loads(was)
        n = rework(m, prices)
        now = json.dumps(m, indent=1) + '\n'
        if now != was:
            stale.append(kind)
            if not a.check:
                with open(f, 'w') as fh:
                    fh.write(now)
        print(f'{kind:10} {n:2} running gear parts' + (' (changed)' if now != was else ''))
    if a.check and stale:
        sys.exit('running gear not worked into: ' + ', '.join(stale) + ' (run Tools/vehicles/running_gear.py)')


if __name__ == '__main__':
    main()
