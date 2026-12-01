#!/usr/bin/env python3
"""
The running gear's parts on every truck (Docs/RunningGear.md; fault-finding board stage D4): the parts its
faults live on, each a part of her own that comes off, is sold in the parts book and is drawn as a real model.

    python3 Tools/vehicles/running_parts.py [--out Data/Vehicles] [--check]

The models are made in Blender by Tools/vehicles/blender/running_parts.py, once for the big trucks (heavy)
and once for the Scout and the Wayfarer (light), into Data/Vehicles/_running/<family>_<size>[_L|_R].glb, each
about its own pivot in glTF's frame. For each kind whose truck sim takes them (Data/Sim/Vehicles/<kind>.json
`slots`: regulator, fuses, bulbs, ... ; not a trailer, not the Thane on her tracks) this writes:

  * parts/<place>.glb: the family's model for her size (and side), named as the place;
  * an entry in vehicle.json for each place, marked "maker": "running_parts" (its own, taken out and put back
    each run), before her vehicle upgrades (Tools/vehicle_upgrades/upgrades.py keeps those at her end):
      - the control box `regulator`, the `fuseBox` and its fuses `fuse0` (head and tail lamps) and `fuse1`
        (work lamps) on her left inner wing, the master cylinder `masterCylinder` on her right (got at with
        her bonnet open); a forward-control cab with no inner wings has them beside her engine;
      - the headlamp bulbs `bulbL`, `bulbR` in her lamps (on the lamp: out from behind it);
      - the engine's `earthStrap` at the back of her engine, low on her right;
      - the `clutch` and its `releaseBearing` between her engine and gearbox (the gearbox off first);
      - a universal joint `joint<n>` at the axle end of each propeller shaft `shaft<n>`;
      - at each wheel i: the brake `drum<i>` (the wheel off first), the wheel bearing `hub<i>` and the brake
        `shoes<i>` inside it (the drum off first), her driven rear wheels' half shafts `halfShaft<i>` (the
        wheel off first), the flexible `brakeHose<i>`, the `damper<i>` and the spring's `shackle<i>`;
      - the track rod ends `trackRodEnd0` (her left) and `trackRodEnd1`, and the `steeringBox` on her right
        frame rail ahead of her front axle.
    The drum, bearing, shoes, half shaft and track rod ends carry `corner`: the wheel they ride, so the game
    draws them up and down and turned with it (Vehicle/DITruck).
  * Data/Shop/prices.json: each family's price and weight, and each kind's `slots` for the places;
    Data/Shop/shop.json: the parts book's groups take them (electrics, drivetrain, brakes and steering,
    suspension).

Every part has a model: --check fails if any place has no glb, or a glb is not the Blender one (CI runs it).
Running it twice changes nothing.

Frames: vehicle.json's (glTF: metres, y up, x her left, z forward); pivotUE as every part's: (z, -x, y) in cm.
"""
import argparse, json, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
MODELS = os.path.join(ROOT, 'Data', 'Vehicles', '_running')
MAKER = 'running_parts'

# What each family is: the parts book's name, (kg, price) heavy and light (prices as the families' own,
# before the shop's `scale`), its fixing and whether its model is made for a side.
FAMILIES = {
    'regulator': ('Control box (voltage regulator)', (1.2, 40), (0.8, 30), 'screws', False),
    'fuseBox': ('Fuse box', (0.4, 12), (0.3, 10), 'screws', False),
    'fuse': ('Fuse', (0.01, 1), (0.01, 1), 'hand', False),
    'bulb': ('Headlamp bulb', (0.05, 3), (0.04, 3), 'hand', False),
    'earthStrap': ('Earth strap', (0.3, 6), (0.2, 5), 'bolts', False),
    'clutch': ('Clutch', (18, 160), (8, 90), 'bolts', False),
    'releaseBearing': ('Clutch release bearing', (1.2, 30), (0.6, 18), 'hand', False),
    'joint': ('Universal joint', (3, 35), (1.5, 22), 'bolts', False),
    'hub': ('Wheel bearing', (2.5, 40), (1.2, 25), 'bolts', True),
    'halfShaft': ('Half shaft', (14, 120), (6, 70), 'bolts', True),
    'drum': ('Brake drum', (24, 90), (10, 50), 'screws', True),
    'shoes': ('Brake shoes (pair)', (6, 45), (3, 28), 'hand', True),
    'brakeHose': ('Brake hose', (0.25, 12), (0.18, 9), 'bolts', False),
    'masterCylinder': ('Brake master cylinder', (2.5, 70), (1.5, 45), 'bolts', False),
    'trackRodEnd': ('Track rod end', (1.6, 28), (0.8, 18), 'bolts', True),
    'steeringBox': ('Steering box', (22, 300), (10, 170), 'bolts', False),
    'damper': ('Damper', (4, 50), (2.2, 30), 'bolts', False),
    'shackle': ('Spring shackle', (2, 20), (1, 12), 'bolts', False),
}
# Families every size shares in the parts book (one variant, "any").
ANY = ('fuseBox', 'fuse', 'bulb', 'earthStrap')
# The parts book's groups (Data/Shop/shop.json): which takes each place.
GROUPS = {
    'electrics': ['regulator', 'fuseBox', 'fuse*', 'bulb*', 'earthStrap'],
    'drivetrain': ['clutch', 'releaseBearing', 'joint*', 'halfShaft*', 'hub*'],
    'brakes': ['drum*', 'shoes*', 'brakeHose*', 'masterCylinder', 'trackRodEnd*', 'steeringBox'],
    'suspension': ['damper*', 'shackle*'],
}
BRAKES_GROUP = {'id': 'brakes', 'name': 'Brakes and steering'}


def r4(v):
    return [round(float(x), 4) for x in v]


def read_glb(path):
    """(gltf json, binary chunk) of a glb."""
    data = open(path, 'rb').read()
    n = struct.unpack('<I', data[12:16])[0]
    j = json.loads(data[20:20 + n])
    rest = data[20 + n:]
    return j, rest


def write_glb(j, rest):
    js = json.dumps(j, separators=(',', ':')).encode()
    while len(js) % 4:
        js += b' '
    return struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(js) + len(rest)) + struct.pack('<II', len(js), 0x4E4F534A) + js + rest


class Model:
    """A Blender-made model: its bounds, triangles, surfaces, and its bytes renamed as a place."""

    def __init__(self, fam, size, side):
        self.name = '%s_%s%s' % (fam, size, '_' + side if side else '')
        self.path = os.path.join(MODELS, self.name + '.glb')
        if not os.path.exists(self.path):
            raise SystemExit('running_parts.py: no model %s (run Tools/vehicles/blender/running_parts.py)' % os.path.relpath(self.path, ROOT))
        self.j, self.rest = read_glb(self.path)
        lo, hi, tris = [1e9] * 3, [-1e9] * 3, 0
        for m in self.j['meshes']:
            for p in m['primitives']:
                a = self.j['accessors'][p['attributes']['POSITION']]
                lo = [min(lo[k], a['min'][k]) for k in range(3)]
                hi = [max(hi[k], a['max'][k]) for k in range(3)]
                tris += self.j['accessors'][p['indices']]['count'] // 3
        if tris <= 0:
            raise SystemExit('running_parts.py: %s has no triangles' % self.name)
        self.lo, self.hi, self.tris = lo, hi, tris
        self.surfaces = []
        for mat in self.j.get('materials', []):
            pbr = mat.get('pbrMetallicRoughness', {})
            tag = mat['name']
            self.surfaces.append({
                'tag': tag, 'finish': SURFACE_FINISH.get(tag, tag), 'paintable': tag.startswith('paint'),
                'color': r4(pbr.get('baseColorFactor', [0.5, 0.5, 0.5, 1])[:3]),
                'metallic': round(pbr.get('metallicFactor', 0), 3), 'roughness': round(pbr.get('roughnessFactor', 0.7), 3)})

    def as_place(self, pid, kind):
        j = json.loads(json.dumps(self.j))
        j['nodes'][0]['name'] = pid
        j['meshes'][0]['name'] = pid
        j['asset']['generator'] = 'Dead Iron UE Tools/vehicles/blender/running_parts.py (%s)' % self.name
        j['extras'] = {'kind': kind, 'part': pid}
        return write_glb(j, self.rest)


SURFACE_FINISH = {}


def load_finishes(out_dir):
    with open(os.path.join(out_dir, 'index.json')) as f:
        idx = json.load(f)
    for tag, s in idx.get('surfaces', {}).items():
        SURFACE_FINISH[tag] = s['finish']


def by_id(v):
    return {p['id']: p for p in v['parts']}


def bnd(p):
    b = p.get('wholeBounds', p['bounds'])   # (the engine as a whole, its pieces split off: Docs/OilLeaks.md)
    return b['min'], b['max']


class Kind:
    """One kind's places for the running gear's parts, worked out from her own model's parts."""

    def __init__(self, kind, kd, v, sim):
        self.kind, self.kd, self.v, self.sim = kind, kd, v, sim
        self.parts = by_id(v)
        slots = sim.get('slots', {})
        self.size = 'light' if 'light' in str(slots.get('hubs', '')) else 'heavy'
        self.s = 1.0 if self.size == 'heavy' else 0.75
        self.models = {}
        self.entries = []
        self.files = {}

    def model(self, fam, side=''):
        key = (fam, side)
        if key not in self.models:
            self.models[key] = Model(fam, self.size, side if FAMILIES[fam][4] else '')
        return self.models[key]

    def add(self, pid, fam, label, pv, side='', bolts=None, on=None, under=None, open_=False, corner=None):
        m = self.model(fam, side)
        name, heavy, light, fixing, _ = FAMILIES[fam]
        kg = (heavy if self.size == 'heavy' else light)[0]
        swap = '%s_%s%s' % (fam, 'any' if fam in ANY else self.size, '_' + side if FAMILIES[fam][4] and side else '')
        e = {
            'id': pid, 'group': 'part', 'label': label, 'file': 'parts/%s.glb' % pid,
            'triangles': m.tris, 'pivot': r4(pv), 'pivotUE': [round(pv[2] * 100, 2), round(-pv[0] * 100, 2), round(pv[1] * 100, 2)],
            'bounds': {'min': r4([m.lo[k] + pv[k] for k in range(3)]), 'max': r4([m.hi[k] + pv[k] for k in range(3)])},
            'surfaces': m.surfaces,
            'fixing': fixing, 'drawn': 'body', 'mass': kg, 'grip': [0, 0, 0],
            'bolts': [r4([b * self.s for b in bolt]) for bolt in (bolts or [])] if fixing != 'hand' else [],
            'on': on or [], 'under': under or [], 'open': open_, 'addon': False, 'swap': swap, 'maker': MAKER,
        }
        if corner is not None:
            e['corner'] = corner
        self.entries.append(e)
        self.files[os.path.join(self.kd, 'parts', pid + '.glb')] = m.as_place(pid, self.kind)

    # ---- where each goes -----------------------------------------------------------------------------

    def plan(self):
        P, s = self.parts, self.s
        engine = P.get('engine')
        gearbox = P.get('gearbox')
        # Electrics: on her left inner wing (the control box behind the fuse box), the master cylinder on her
        # right, by her bulkhead; beside her engine where she has no inner wings.
        wl, wr = P.get('innerWingL'), P.get('innerWingR')
        elo, ehi = bnd(engine)
        if wl and wr:
            llo, lhi = bnd(wl)
            rlo, rhi = bnd(wr)
            lx, ly, lz = llo[0] - 0.002, lhi[1] - 0.15 * s, llo[2]
            rx, ry, rz = rhi[0] + 0.002, rhi[1] - 0.12 * s, rlo[2]
        else:
            lx, ly, lz = ehi[0] + 0.12, (elo[1] + ehi[1]) / 2 + 0.1, elo[2]
            rx, ry, rz = elo[0] - 0.12, (elo[1] + ehi[1]) / 2 + 0.1, elo[2]
        reg = self.model('regulator')
        self.add('regulator', 'regulator', 'Control box (voltage regulator)', [lx - reg.hi[0], ly, lz + 0.28 * s],
                 bolts=[[0.0, 0.0, 0.095], [0.0, 0.0, -0.095]], open_=True)
        fb = [lx, ly, lz + 0.52 * s]
        self.add('fuseBox', 'fuseBox', 'Fuse box', fb, bolts=[[-0.024, 0.0, 0.05], [-0.024, 0.0, -0.05]], open_=True)
        for k, (y, what) in enumerate(((0.018, 'head and tail lamps'), (-0.018, 'work lamps'))):
            self.add('fuse%d' % k, 'fuse', 'Fuse, %s' % what, [fb[0] - 0.03 * s, fb[1] + y * s, fb[2]], on=['fuseBox'], open_=True)
        mc = self.model('masterCylinder')
        self.add('masterCylinder', 'masterCylinder', 'Brake master cylinder', [rx - mc.lo[0], ry, rz + 0.2 * s],
                 bolts=[[0.0, 0.0, 0.06], [0.0, 0.0, -0.06]], open_=True)
        # Her headlamps' bulbs, in them (out from behind the lamp).
        for side, lamp in (('L', 'lampL'), ('R', 'lampR')):
            lp = P.get(lamp)
            if not lp:
                continue
            llo, lhi = bnd(lp)
            self.add('bulb' + side, 'bulb', 'Headlamp bulb, %s' % ('left' if side == 'L' else 'right'),
                     [lp['pivot'][0], (llo[1] + lhi[1]) / 2, lhi[2] - 0.05 * s], on=[lamp])
        # The earth strap: from the back of her engine, low on her right, to her frame.
        self.add('earthStrap', 'earthStrap', 'Earth strap', [elo[0] + 0.03, elo[1] + 0.25 * s, elo[2] + 0.08],
                 bolts=[[0, 0, 0], [0, -0.2, 0]])
        # The clutch and its release bearing, in her bellhousing (the gearbox off first).
        if gearbox:
            glo, ghi = bnd(gearbox)
            cz = ghi[2] - 0.05 * s
            gy = gearbox['pivot'][1]
            self.add('clutch', 'clutch', 'Clutch', [0, gy, cz],
                     bolts=[[0.17 * c, 0.17 * d, 0.0] for c, d in ((1, 0), (0, 1), (-1, 0), (0, -1))], under=['gearbox'])
            self.add('releaseBearing', 'releaseBearing', 'Clutch release bearing', [0, gy, cz - 0.08 * s], under=['gearbox'])
        # A universal joint at the axle end of each propeller shaft.
        n = 0
        while ('shaft%d' % n) in P:
            sh = P['shaft%d' % n]
            slo, shi = bnd(sh)
            axle = P.get((sh.get('on') or ['axle0'])[0])
            az = axle['pivot'][2] if axle else sh['pivot'][2]
            end = shi[2] if abs(shi[2] - az) < abs(slo[2] - az) else slo[2]
            inward = -1 if end == shi[2] else 1
            y = slo[1] + (shi[0] - slo[0]) / 2
            self.add('joint%d' % n, 'joint', 'Universal joint, %s propeller shaft' % sh['label'].split()[0].lower(),
                     [sh['pivot'][0], y, end + inward * 0.07 * s],
                     bolts=[[0.035, 0.035, 0.05], [-0.035, -0.035, 0.05], [0.035, -0.035, -0.05], [-0.035, 0.035, -0.05]])
            n += 1
        # At each wheel.
        sim = self.sim
        rear2 = bool(sim.get('slots', {}).get('axleRear2'))
        w = 0
        while ('wheel%d' % w) in P:
            self.corner(w, rear2)
            w += 1
        # The steering box on her right frame rail, ahead of her front axle.
        sp = P.get('spring1')
        ax = P.get('axle0')
        if sp and ax:
            slo, shi = bnd(sp)
            self.add('steeringBox', 'steeringBox', 'Steering box', [slo[0] - 0.06 * s, shi[1] + 0.15 * s, ax['pivot'][2] + 0.4 * s],
                     bolts=[[0.03, 0.06, 0.05], [0.03, 0.06, -0.05], [0.03, -0.06, 0.0]])

    def corner(self, w, rear2):
        P, s = self.parts, self.s
        wh = P['wheel%d' % w]
        wp = wh['pivot']
        wlo, whi = bnd(wh)
        sg = 1.0 if wp[0] > 0 else -1.0
        side = 'L' if sg > 0 else 'R'
        where = wh['label'].replace(' wheel', '').lower()
        xin = wlo[0] if sg > 0 else -whi[0]          # her wheel's inner face, from her middle
        drum = self.model('drum', side)
        dw = max(abs(drum.lo[0]), abs(drum.hi[0]))   # its outer face (towards the wheel)
        dx = sg * (xin - dw + 0.03 * s)
        c = [dx, wp[1], wp[2]]
        wid = 'wheel%d' % w
        self.add('drum%d' % w, 'drum', 'Brake drum, %s' % where, c, side=side,
                 bolts=[[sg * 0.07, 0.05, 0.05], [sg * 0.07, -0.05, -0.05]], under=[wid], corner=w)
        self.add('hub%d' % w, 'hub', 'Wheel bearing, %s' % where, [dx - sg * 0.01 * s, c[1], c[2]], side=side,
                 bolts=[[sg * 0.03, 0, 0]], under=['drum%d' % w], corner=w)
        self.add('shoes%d' % w, 'shoes', 'Brake shoes, %s' % where, [dx - sg * 0.02 * s, c[1], c[2]], side=side,
                 under=['drum%d' % w], corner=w)
        if w >= 2 and w < (6 if rear2 else 4):
            self.add('halfShaft%d' % w, 'halfShaft', 'Half shaft, %s' % where, [dx + sg * 0.04 * s, c[1], c[2]], side=side,
                     bolts=[[sg * 0.012, 0.06 * c_, 0.06 * d] for c_, d in ((1, 0), (-0.5, 0.866), (-0.5, -0.866))],
                     under=[wid], corner=w)
        sp = P.get('spring%d' % w)
        if sp:
            slo, shi = bnd(sp)
            sin = min(abs(slo[0]), abs(shi[0]))      # the spring's inner edge, from her middle
            smid = (slo[0] + shi[0]) / 2
            self.add('brakeHose%d' % w, 'brakeHose', 'Brake hose, %s' % where, [sg * (sin - 0.04 * s), shi[1] + 0.15 * s, wp[2] - 0.15 * s],
                     bolts=[[0, 0, 0], [0, -0.26, 0]])
            self.add('damper%d' % w, 'damper', 'Damper, %s' % where, [sg * (sin - 0.07 * s), slo[1], wp[2] + 0.2 * s],
                     bolts=[[0, 0, 0], [0, 0.42, 0]])
            self.add('shackle%d' % w, 'shackle', 'Spring shackle, %s' % where, [smid, shi[1] - 0.04 * s, slo[2] + 0.03],
                     bolts=[[0.06, 0.05, 0], [0.06, -0.05, 0]])
        if w < 2:
            self.add('trackRodEnd%d' % w, 'trackRodEnd', 'Track rod end, %s' % ('left' if sg > 0 else 'right'),
                     [sg * (xin - 0.12 * s), wp[1] - 0.02, wp[2] - 0.17 * s], side=side,
                     bolts=[[0, -0.09, 0]], corner=w)


def takes_them(sim):
    slots = sim.get('slots', {})
    return not sim.get('trailer') and not sim.get('tracked') and bool(slots.get('hubs'))


def plan(out_dir):
    """Every kind's parts files, vehicle.json, and the shop's prices and groups, as they should be: {path: bytes}."""
    load_finishes(out_dir)
    files = {}
    with open(os.path.join(out_dir, 'index.json')) as f:
        index = json.load(f)
    sizes = {}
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
        had = [p['id'] for p in v['parts'] if p.get('maker') == MAKER]
        v['parts'] = [p for p in v['parts'] if p.get('maker') != MAKER]
        if not takes_them(sim):
            if had:
                files[vpath] = (json.dumps(v, indent=1) + '\n').encode()
            continue
        k = Kind(kind, kd, v, sim)
        k.plan()
        # (Before her vehicle upgrades and a diesel conversion's parts: Tools/vehicle_upgrades/upgrades.py and
        # Tools/vehicles/diesel_conversion.py each put theirs back just before her upgrades.)
        at = next((i for i, q in enumerate(v['parts']) if 'upgrade' in q or (q.get('addon') and q.get('fuel') == 'diesel')), len(v['parts']))
        v['parts'][at:at] = k.entries
        files[vpath] = (json.dumps(v, indent=1) + '\n').encode()
        files.update(k.files)
        sizes[kind] = k.size
    # The shop: each family's weight and price, each kind's slots.
    ppath = os.path.join(ROOT, 'Data', 'Shop', 'prices.json')
    with open(ppath) as f:
        prices = json.load(f)
    for fam, (name, heavy, light, _, _) in FAMILIES.items():
        if fam in ANY:
            variants = {'any': {'kg': heavy[0], 'price': heavy[1]}}
        else:
            variants = {'heavy': {'kg': heavy[0], 'price': heavy[1]}, 'light': {'kg': light[0], 'price': light[1]}}
        prices['families'][fam] = {'name': name, 'variants': variants}
    for kind, size in sizes.items():
        slots = prices['kinds'].get(kind, {}).get('slots')
        if slots is None:
            continue
        for fam in FAMILIES:
            var = 'any' if fam in ANY else size
            if fam == 'bulb':
                slots['bulbL'] = slots['bulbR'] = 'bulb ' + var
            else:
                slots[fam] = '%s %s' % (fam, var)
    files[ppath] = (json.dumps(prices, indent=1) + '\n').encode()
    spath = os.path.join(ROOT, 'Data', 'Shop', 'shop.json')
    with open(spath) as f:
        shop = json.load(f)
    groups = shop['groups']
    if not any(g['id'] == BRAKES_GROUP['id'] for g in groups):
        at = next(i for i, g in enumerate(groups) if g['id'] == 'suspension')
        groups.insert(at, dict(BRAKES_GROUP, match=[]))
    for g in groups:
        for m in GROUPS.get(g['id'], []):
            if m not in g['match']:
                g['match'].append(m)
    files[spath] = (json.dumps(shop, indent=1) + '\n').encode()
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
    # Every place of hers this writes has its model (no grey box in the game).
    missing = []
    for path in files:
        if path.endswith('vehicle.json'):
            v = json.loads(files[path])
            for p in v['parts']:
                if p.get('maker') == MAKER and not (os.path.exists(os.path.join(os.path.dirname(path), p['file'])) or os.path.join(os.path.dirname(path), p['file']) in files):
                    missing.append('%s: %s' % (os.path.relpath(path, ROOT), p['id']))
    if missing:
        print('running_parts.py: places with no model:\n  ' + '\n  '.join(missing))
        sys.exit(1)
    if a.check:
        if stale:
            print('running_parts.py: not as it would write them (run python3 Tools/vehicles/running_parts.py):\n  ' + '\n  '.join(stale))
            sys.exit(1)
        print('running_parts.py: every kind has her running gear\'s parts, each with its Blender model')
        return
    print('running_parts.py: %d files written' % len(stale))


if __name__ == '__main__':
    main()
