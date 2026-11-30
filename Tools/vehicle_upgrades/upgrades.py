#!/usr/bin/env python3
"""
Vehicle upgrades (Docs/VehicleUpgrades.md, plan stage V0): every kind's fitting points, each upgrade's
model, and each upgrade written into every vehicle.json whose points can take it.

    python3 Tools/vehicle_upgrades/upgrades.py [--out Data/Vehicles] [--check]

1. Fitting points. The named places on a vehicle an upgrade can bolt to: front bumper, roof, cab, bed
   (or deck), chassis rear, engine bay, underside, each axle and the power take-off. Each has a place
   (vehicle.json's frame: glTF, metres, y up, x her left, z forward), a size (the box, m, across x up
   y along z, that what bolts there must fit in) and a strength (kg it carries). They are worked out
   from her parts' own pivots and bounds (POINTS below says how much each kind's carries, and where
   her bed is) and written to Data/Vehicles/<kind>/points.json.
2. Her allowance: the kg of upgrades her engine can carry, kgPerKw (Data/VehicleUpgrades/upgrades.json)
   times her engine's best kW (Data/Sim/Vehicles/<kind>.json torque curve). A trailer has no engine:
   hers is trailerShare of her own mass. There is no cap on how many: only their weight.
3. Each upgrade (Data/VehicleUpgrades/upgrades.json) is checked against each kind's points: the point
   must be there, the upgrade must fit its size, weigh no more than it carries, and the kind must be
   one of its home kinds if it has any. Where it fits, it goes into vehicle.json as an add-on place
   "upg_<id>" (like the snorkel: not on her as she comes), with "upgrade": "<id>", its model at
   parts/upg_<id>.glb made for her (a helper spring pack sits on her own springs), its bolts, mass and
   paint surfaces (paint* slots, so blasting, primer and paint work on it). Where it does not, nothing
   is written: the game says why from the same rules (Sim/VehicleUpgrades, checked against this).

Run by Tools/vehicles/export_vehicles.py after running_gear.py; running it twice changes nothing.
--check (CI) fails if anything it writes would change.
"""
import argparse, json, math, os, struct, sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import cab_models   # noqa: E402  (V4: cab, lights and air)
import clearance    # noqa: E402
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))

# What each kind's points carry (kg), and where her bed is (y of its floor, z from front to back, its
# width), from her own meshes (the floor heights found by area of upward faces in her frame and shell).
# A point a kind does not have is left out (the Sixty has no cab, the box trailer no engine).
POINTS = {
    'ranger':     {'front': 120, 'roof': 80, 'cab': 25, 'bed': 1500, 'rear': 300, 'bay': 60, 'under': 150, 'axle': 400, 'pto': 50,
                   'bedAt': (1.47, -0.35, -3.30, 2.2)},
    'surveyor':   {'front': 150, 'roof': 80, 'cab': 25, 'bed': 2000, 'rear': 400, 'bay': 70, 'under': 200, 'axle': 450, 'pto': 60,
                   'bedAt': (1.47, -0.30, -4.50, 2.2)},
    'carrier':    {'front': 150, 'roof': 80, 'cab': 25, 'bed': 6000, 'rear': 600, 'bay': 70, 'under': 250, 'axle': 500, 'pto': 60,
                   'bedAt': (1.35, -0.50, -7.25, 2.3)},
    'drover':     {'front': 250, 'roof': 100, 'cab': 30, 'bed': 3000, 'rear': 1500, 'bay': 100, 'under': 300, 'axle': 700, 'pto': 80,
                   'bedAt': (1.50, 1.35, -4.75, 2.4)},
    'scout':      {'front': 60, 'roof': 50, 'cab': 15, 'bed': 250, 'rear': 120, 'bay': 30, 'under': 60, 'axle': 150, 'pto': 30,
                   'bedAt': (0.66, 0.05, -1.70, 1.3)},
    'wayfarer':   {'front': 70, 'roof': 90, 'cab': 20, 'bed': 300, 'rear': 150, 'bay': 35, 'under': 80, 'axle': 180, 'pto': 30,
                   'bedAt': (0.74, 0.00, -2.30, 1.5)},
    'colossus':   {'front': 300, 'roof': 120, 'cab': 30, 'bed': 8000, 'rear': 2000, 'bay': 120, 'under': 400, 'axle': 900, 'pto': 100,
                   'bedAt': (2.36, -0.85, -4.05, 2.4)},
    'thane':      {'front': 1500, 'roof': 300, 'cab': 30, 'bed': 1000, 'rear': 3000, 'bay': 150, 'under': 800, 'pto': 100,
                   'bedAt': (1.55, 2.85, -0.70, 2.9)},
    'sixty':      {'bed': 20000, 'rear': 500, 'under': 300, 'axle': 1500,
                   'bedAt': (1.15, 4.60, -4.95, 3.3)},
    'boxtrailer': {'front': 60, 'roof': 100, 'bed': 800, 'rear': 100, 'under': 100, 'axle': 250,
                   'bedAt': (0.64, 1.45, -1.45, 1.2)},
}
LABELS = {'front': 'front bumper', 'roof': 'roof', 'cab': 'cab', 'bed': 'bed', 'rear': 'chassis rear', 'bay': 'engine bay',
          'under': 'underside', 'axle': 'axle', 'pto': 'power take-off'}


def r4(v):
    return [round(float(x), 4) + 0.0 for x in v]


def part(m, pid):
    for p in m['parts']:
        if p['id'] == pid:
            return p
    return None


def bounds(p):
    return np.array(p['bounds']['min'], float), np.array(p['bounds']['max'], float)


def axle_label(i, n):
    if n == 1:
        return 'axle'
    if i == 0:
        return 'front axle'
    if i == n - 1:
        return 'rear axle'
    return 'middle axle' if n == 3 else 'axle %d' % (i + 1)


def points_of(m, out_dir=None, cabs=None):
    """Her fitting points, from her parts (see the top of this file)."""
    kind = m['kind']
    t = POINTS[kind]
    out = []

    def add(pid, typ, at, size, label):
        if typ in t:
            out.append({'id': pid, 'type': typ, 'label': label, 'at': r4(at), 'size': r4(size), 'strengthKg': t[typ]})

    fixed = part(m, 'fixed') or part(m, 'shell')
    flo, fhi = bounds(fixed)
    bumper = part(m, 'bumper') or part(m, 'drawbar')
    if bumper:
        lo, hi = bounds(bumper)
        add('front', 'front', ((lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, hi[2]), (hi[0] - lo[0], 0.8, 0.5), LABELS['front'])
    roof = part(m, 'roof')
    if roof:
        lo, hi = bounds(roof)
        add('roof', 'roof', ((lo[0] + hi[0]) / 2, hi[1], (lo[2] + hi[2]) / 2), (hi[0] - lo[0], 0.6, hi[2] - lo[2]), LABELS['roof'])
    elif kind == 'thane':
        add('roof', 'roof', (0, fhi[1], 0), (2.0, 0.6, 2.0), 'turret top')
    # (V4) Her cab's console: a place in her driver's sight ahead of the driver's eye, clear of all her meshes
    # (cab_models.console), where cab upgrades go. A kind with no seat has none.
    at = cab_models.console(m, kind, out_dir, cabs or {}) if out_dir else None
    if at is not None:
        add('cab', 'cab', at, cab_models.CONSOLE, 'cab console' if kind != 'thane' else 'hatch console')
        mount = cab_models.mount_of(m, kind, out_dir, at)
        if out and out[-1]['id'] == 'cab' and mount is not None:
            out[-1]['mount'] = mount
    y, z0, z1, w = t['bedAt']
    add('bed', 'bed', (0, y, (z0 + z1) / 2), (w, 2.0, abs(z0 - z1)), 'deck' if kind in ('carrier', 'sixty') else LABELS['bed'])
    add('rear', 'rear', (0, flo[1] + 0.35, flo[2]), (min(1.6, fhi[0] - flo[0]), 0.7, 0.6), LABELS['rear'])
    engine = part(m, 'engine')
    if engine:
        lo, hi = bounds(engine)
        add('bay', 'bay', (hi[0] + 0.15, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2), (0.3, 0.45, 0.7), LABELS['bay'])
    elif kind == 'thane':
        add('bay', 'bay', (0.6, 1.2, -2.0), (0.3, 0.45, 0.7), LABELS['bay'])
    axles = sorted((p for p in m['parts'] if p['id'].startswith('axle') and p['id'][4:].isdigit()), key=lambda p: int(p['id'][4:]))
    zs = [p['pivot'][2] for p in axles] or [flo[2] / 2, fhi[2] / 2]
    add('under', 'under', (0, flo[1] + 0.1, (max(zs) + min(zs)) / 2), (0.8, 0.3, 1.2), LABELS['under'])
    for i, a in enumerate(axles):
        springs = [part(m, s) for s in a.get('on', [])]
        springs = [s for s in springs if s]
        if springs:
            sx = max(abs(s['pivot'][0]) for s in springs)
            top = max(s['bounds']['max'][1] for s in springs)
            ln = max(s['bounds']['max'][2] - s['bounds']['min'][2] for s in springs)
        else:
            lo, hi = bounds(a)
            sx, top, ln = hi[0] * 0.7, hi[1], 0.6
        add('axle%d' % i, 'axle', (0, top, a['pivot'][2]), (2 * sx + 0.3, 0.3, ln + 0.1), axle_label(i, len(axles)))
    gearbox = part(m, 'gearbox')
    if gearbox:
        lo, hi = bounds(gearbox)
        add('pto', 'pto', ((lo[0] + hi[0]) / 2, lo[1], (lo[2] + hi[2]) / 2), (0.35, 0.3, 0.35), LABELS['pto'])
    return out


def peak_kw(sim):
    eng = sim.get('engine') or {}
    curve = eng.get('torqueCurve') or []
    most = eng.get('maxRpm', 0)
    best = 0.0
    for rpm, nm in curve:
        if rpm <= most:
            best = max(best, nm * rpm * 2 * math.pi / 60 / 1000)
    return best


def allowance(kind, m, sims, tune):
    """kg of upgrades she can carry: kgPerKw of her engine's best power; a trailer, a share of her mass.
    Sim/VehicleUpgrades Allowance is the same rule (SimTest checks they agree)."""
    sim = sims.get(kind)
    if sim and not sim.get('trailer') and peak_kw(sim) > 0:
        return round(tune['kgPerKw'] * peak_kw(sim))
    return round(tune['trailerShare'] * m['mass'])


def fits(u, kind, pts, has_engine):
    """The point it bolts to on her, or why not (Sim/VehicleUpgrades Fits says the same)."""
    if u.get('home') and kind not in u['home']:
        return None, 'only for ' + ', '.join(u['home'])
    if kind in (u.get('notOn') or {}).get('kinds', []):
        return None, u['notOn'].get('why', 'not for her')
    if u.get('needs') == 'engine' and not has_engine:
        return None, 'she has no engine to drive it'
    cands = [p for p in pts if p['type'] == u['point']]
    if u['point'] == 'axle' and cands:
        cands = [cands[-1]] if u.get('axle') == 'rear' else [cands[0]] if u.get('axle') == 'front' else cands
    if not cands:
        return None, 'she has no %s to bolt it to' % LABELS.get(u['point'], u['point'])
    p = cands[0]
    if any(a > b + 1e-6 for a, b in zip(u['size'], p['size'])):
        return None, 'too big for her %s' % p['label']
    if u['mass'] > p['strengthKg']:
        return None, 'too heavy for her %s (%d kg; it takes %d kg)' % (p['label'], u['mass'], p['strengthKg'])
    return p, ''


# ---- models -------------------------------------------------------------------------------------------

class Model:
    """Boxes as pieces, one primitive per surface, written as a part .glb as the vehicle export writes
    them: POSITION, NORMAL, box UVs in metres, each piece's rust box (TEXCOORD_1/2, Docs/Condition.md)
    and the surface colour (COLOR_0)."""

    def __init__(self):
        self.pieces = []   # (surface, [tri, ...]) with tri = 3 points

    def box(self, surface, lo, hi):
        x0, y0, z0 = lo
        x1, y1, z1 = hi
        q = [((x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)),
             ((x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)),
             ((x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)),
             ((x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)),
             ((x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)),
             ((x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1))]
        tris = []
        for a, b, c, d in q:
            tris += [(a, b, c), (a, c, d)]
        self.pieces.append((surface, tris))

    def triangles(self):
        return sum(len(t) for _, t in self.pieces)

    def write(self, path, kind, pid, colours):
        prims = {}
        for surface, tris in self.pieces:
            P = np.array(tris, float)   # n x 3 x 3
            lo, hi = P.reshape(-1, 3).min(0), P.reshape(-1, 3).max(0)
            size = hi - lo
            thin = 0 if size[0] <= size[1] and size[0] <= size[2] else 1 if size[1] <= size[2] else 2
            lying = thin == 1
            A, B = (0, 2) if lying else (1, 2 if thin == 0 else 0)
            pr = prims.setdefault(surface, {'P': [], 'N': [], 'U0': [], 'U1': [], 'U2': []})
            for t in P:
                n = np.cross(t[1] - t[0], t[2] - t[0])
                n = n / max(np.linalg.norm(n), 1e-12)
                main = int(np.abs(n).argmax())
                for v in t:
                    pr['P'].append(v)
                    pr['N'].append(n)
                    pr['U0'].append((v[2], v[1]) if main == 0 else (v[0], v[2]) if main == 1 else (v[0], v[1]))
                    bl = v[B] - lo[B]
                    pr['U1'].append((v[A] - lo[A], hi[A] - v[A]))
                    pr['U2'].append((-1 - bl if lying else bl, hi[B] - v[B]))
        blob = bytearray()
        views, accs, out, mats = [], [], [], []

        def add(arr, target, typ, minmax=False):
            while len(blob) % 4:
                blob.append(0)
            off = len(blob)
            blob.extend(arr.tobytes())
            views.append({'buffer': 0, 'byteOffset': off, 'byteLength': arr.nbytes, 'target': target})
            a = {'bufferView': len(views) - 1, 'componentType': 5126 if arr.dtype == np.float32 else 5125, 'count': int(arr.shape[0]), 'type': typ}
            if minmax:
                a['min'] = [round(float(x), 6) for x in arr.min(0)]
                a['max'] = [round(float(x), 6) for x in arr.max(0)]
            accs.append(a)
            return len(accs) - 1

        for k, surface in enumerate(sorted(prims)):
            pr = prims[surface]
            col, met, rough = colours[surface]
            n = len(pr['P'])
            C = np.tile(np.array(list(col) + [1.0], np.float32), (n, 1))
            mats.append({'name': surface, 'pbrMetallicRoughness': {'baseColorFactor': list(col) + [1], 'metallicFactor': met, 'roughnessFactor': rough}})
            out.append({'attributes': {
                'POSITION': add(np.round(np.array(pr['P'], np.float32), 5), 34962, 'VEC3', True),
                'NORMAL': add(np.array(pr['N'], np.float32), 34962, 'VEC3'),
                'TEXCOORD_0': add(np.round(np.array(pr['U0'], np.float32), 5), 34962, 'VEC2'),
                'TEXCOORD_1': add(np.round(np.array(pr['U1'], np.float32), 5), 34962, 'VEC2'),
                'TEXCOORD_2': add(np.round(np.array(pr['U2'], np.float32), 5), 34962, 'VEC2'),
                'COLOR_0': add(C, 34962, 'VEC4')},
                'indices': add(np.arange(n, dtype=np.uint32), 34963, 'SCALAR'), 'material': k, 'mode': 4})
        g = {'asset': {'version': '2.0', 'generator': 'Dead Iron UE vehicle upgrades (Tools/vehicle_upgrades)'},
             'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'name': pid, 'mesh': 0}],
             'meshes': [{'name': pid, 'primitives': out}], 'materials': mats, 'accessors': accs, 'bufferViews': views,
             'buffers': [{'byteLength': len(blob)}], 'extras': {'kind': kind, 'part': pid}}
        js = json.dumps(g, separators=(',', ':')).encode()
        js += b' ' * (-len(js) % 4)
        while len(blob) % 4:
            blob.append(0)
        data = struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob)) + struct.pack('<II', len(js), 0x4E4F534A) + js + \
            struct.pack('<II', len(blob), 0x004E4942) + bytes(blob)
        return data


def helper_springs(m, u, p):
    """A short pack of three leaves clamped on top of each of the axle's own springs by two U-bolts and a
    plate, in the part's frame (its pivot at the point: the springs' top, the axle's middle). Leaves stand
    2 mm apart and the clamp 2 mm clear, so no two faces share a plane (no z-fighting)."""
    axle = part(m, 'axle%d' % int(p['id'][4:]))
    springs = [part(m, s) for s in axle.get('on', [])]
    md = Model()
    bolts = []
    for s in springs:
        x = s['pivot'][0]
        w = s['bounds']['max'][0] - s['bounds']['min'][0] - 0.006
        ln = s['bounds']['max'][2] - s['bounds']['min'][2]
        zc = (s['bounds']['max'][2] + s['bounds']['min'][2]) / 2 - axle['pivot'][2]
        y = 0.004
        for share in (0.62, 0.48, 0.34):
            h = 0.011
            md.box('paint_frame', (x - w / 2, y, zc - ln * share / 2), (x + w / 2, y + h, zc + ln * share / 2))
            y += h + 0.002
        top = y + 0.002
        md.box('paint_frame', (x - w / 2 - 0.022, top, zc - 0.075), (x + w / 2 + 0.022, top + 0.012, zc + 0.075))
        for dz in (-0.055, 0.055):
            for dx in (-(w / 2 + 0.012), w / 2 + 0.012):
                md.box('raw_steel', (x + dx - 0.007, -0.09, zc + dz - 0.007), (x + dx + 0.007, top + 0.03, zc + dz + 0.007))
                md.box('raw_steel', (x + dx - 0.013, top + 0.0135, zc + dz - 0.013), (x + dx + 0.013, top + 0.026, zc + dz + 0.013))
                bolts.append(r4((x + dx, top + 0.02, zc + dz)))
    return md, bolts, [s['id'] for s in springs]


MODELS = {'helperSprings': helper_springs}
MODELS.update(cab_models.models(Model))

# Cuts known and left to the stage that owns the upgrade (clearance.py finds them): V0's helper springs'
# U-bolts pass through the chassis rails of the trucks whose rails sit low over the axle (stage V1's).
CUTS_KNOWN = {('helperSprings', 'fixed')}

# The surfaces upgrades are made of (paint ones take her own colours: see place_of).
SURFACES = {
    'raw_steel': ('cat_raw_steel', False, [0.2705, 0.2961, 0.3231], 1, 0.55),
    'black_metal': ('cat_black_metal', False, [0.0246, 0.0285, 0.0268], 0.6, 0.6),
    'lamp_lens': ('lens', False, [0.8148, 0.7682, 0.5841], 0, 0.1),
    'rubber': ('cat_rubber', False, [0.0137, 0.0144, 0.0152], 0, 0.9),
    'brass': ('brass', False, [0.3916, 0.2423, 0.0482], 1, 0.4),
    'paint_frame': ('paint', True, [0.0276, 0.0299, 0.0312], 0, 0.7),
    'paint_engine': ('paint', True, [0.1206, 0.1661, 0.1423], 0, 0.6),
    'paint_trim': ('paint', True, [0.5191, 0.3193, 0.0958], 0, 0.6),
}


def her_colour(m, tag, parts=('fixed', 'bumper', 'engine', 'fixtures')):
    """Her own colour for a paint surface, from the first of her parts that has it."""
    for pid in parts:
        p = part(m, pid)
        for f in (p or {}).get('surfaces', []):
            if f['tag'] == tag:
                return f['color']
    return None


def place_of(m, u, p, kind, out_dir, write, fam, variant=None):
    """Its add-on place on her (and its model, written when write), sitting as variant says
    (cab_models.variants: the model made for the point, then moved as a whole by its move)."""
    pid = 'upg_' + u['id']
    at = [a + b for a, b in zip(p['at'], u.get('offset', [0, 0, 0]))]
    cab_models.VARIANT = variant or {}
    if u['id'] == 'helperSprings':
        md, bolts, on = MODELS[u['id']](m, u, p)
    else:
        md, bolts, on = MODELS[u['id']](m, u, p, at)
    made_at = list(at)
    at = [round(a + b, 4) for a, b in zip(at, (variant or {}).get('move', (0, 0, 0)))]
    frame = None
    for s in on:
        sp = part(m, s)
        for f in sp.get('surfaces', []):
            if f['tag'] == 'paint_frame':
                frame = f['color']
    frame = frame or her_colour(m, 'paint_frame') or [0.0276, 0.0299, 0.0312]
    used = sorted({sf for sf, _ in md.pieces})
    colours, surfaces = {}, []
    for tag in used:
        finish, paintable, col, met, rough = SURFACES[tag]
        if tag == 'paint_frame':
            col = frame
        elif paintable:
            col = her_colour(m, tag) or col
        colours[tag] = (col, met, rough)
        surfaces.append({'tag': tag, 'finish': finish, 'paintable': paintable, 'color': col, 'metallic': met, 'roughness': rough})
    data = md.write(None, kind, pid, colours)
    f = os.path.join(out_dir, kind, 'parts', pid + '.glb')
    changed = not os.path.isfile(f) or open(f, 'rb').read() != data
    if changed and write:
        with open(f, 'wb') as fh:
            fh.write(data)
    pts = np.array([v for _, t in md.pieces for tri in t for v in tri])
    lo, hi = pts.min(0) + np.array(at), pts.max(0) + np.array(at)
    entry = {
        'id': pid, 'group': 'part', 'label': u['label'], 'file': 'parts/%s.glb' % pid, 'triangles': md.triangles(),
        'pivot': r4(at), 'pivotUE': r4((at[2] * 100, -at[0] * 100, at[1] * 100)),
        'bounds': {'min': r4(lo), 'max': r4(hi)}, 'surfaces': surfaces,
        'fixing': u.get('fixing', 'bolts'), 'drawn': 'body', 'mass': u['mass'], 'grip': [0, 0, 0], 'bolts': bolts,
        'on': on, 'under': [], 'open': False, 'addon': True,
        'upgrade': u['id'], 'point': p['id'], 'pointLabel': p['label'],
        # (What the parts book shows: Sim/Shop/Catalogue lists it once, in its Vehicle upgrades chapter.)
        'price': u['price'], 'family': u['family'], 'familyName': fam['name'], 'about': u.get('about', ''),
    }
    # (V4) Its lamps (each beam's place on her, vehicle.json's frame, and its light) and its cab controls.
    if u.get('beams'):
        places = cab_models.beams(m, u, p, made_at)
        if len(places) != len(u['beams']):
            sys.exit('%s on %s: %d lamps made, %d beams listed' % (u['id'], kind, len(places), len(u['beams'])))
        entry['beams'] = [dict(b, at=r4(np.array(a) + np.array(at))) for b, a in zip(u['beams'], places)]
    if u.get('controls'):
        places = cab_models.controls(m, u, p, made_at)
        entry['controls'] = [dict(c, at=r4(np.array(a) + np.array(at))) for c, a in zip(u['controls'], places)]
    if u.get('requires'):
        entry['requires'] = u['requires']
    cab_models.VARIANT = {}
    return entry, changed, md


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--out', default=os.path.join(ROOT, 'Data', 'Vehicles'))
    ap.add_argument('--check', action='store_true', help='change nothing: fail if anything would change')
    a = ap.parse_args()
    book = json.load(open(os.path.join(ROOT, 'Data', 'VehicleUpgrades', 'upgrades.json')))
    tune = book['tuning']
    sims = {}
    simdir = os.path.join(ROOT, 'Data', 'Sim', 'Vehicles')
    for f in os.listdir(simdir):
        if f.endswith('.json') and not f.startswith('_'):
            sims[f[:-5]] = json.load(open(os.path.join(simdir, f)))
    cabs = json.load(open(os.path.join(ROOT, 'Data', 'Vehicles', 'cabs.json')))
    stale, clashes = [], []
    for kind in sorted(os.listdir(a.out)):
        f = os.path.join(a.out, kind, 'vehicle.json')
        if not os.path.isfile(f) or kind not in POINTS:
            continue
        was = open(f).read()
        m = json.loads(was)
        pts = points_of(m, a.out, cabs)
        has_engine = part(m, 'engine') is not None or kind == 'thane'
        pf = os.path.join(a.out, kind, 'points.json')
        pwas = open(pf).read() if os.path.isfile(pf) else ''
        # Her upgrade places, made afresh: those that no longer fit go.
        m['parts'] = [p for p in m['parts'] if not p.get('upgrade')]
        notes = []
        models_changed = False
        hers = cab_models.her_parts(m, kind, a.out)
        made = []   # (upgrade, its triangles in her frame) to check against each other
        no_room = []
        for u in book['upgrades']:
            p, why = fits(u, kind, pts, has_engine)
            if not p:
                notes.append('%s: %s' % (u['id'], why))
                continue
            fam = next(f for f in book['families'] if f['id'] == u['family'])
            # The first way it can sit that cuts into nothing of her, nor into another upgrade that can be
            # on her with it; none: no room for it on her (the game says so: points.json "noRoom").
            found, why_not = None, ''
            built = {}   # (the model for each spread, made once: a move only moves it)
            for v in cab_models.variants(u['id']):
                key = v.get('spread', 0)
                if key not in built:
                    e0, _, md0 = place_of(m, u, p, kind, a.out, False, fam, {'spread': key})
                    built[key] = ([np.array(ts, float) for _, ts in md0.pieces], np.array(e0['pivot']))
                rel, piv0 = built[key]
                piv = piv0 + np.array(v.get('move', (0, 0, 0)))
                pieces = [P + piv for P in rel]
                tris = np.concatenate(pieces)
                lo, hi = tris.reshape(-1, 3).min(0) - 0.01, tris.reshape(-1, 3).max(0) + 0.01
                bad = []
                for pid, ptris in hers.items():
                    # (An axle upgrade clamps round her axle by its U-bolts: that is not a cut.)
                    if pid == p['id'] or (u['id'], pid) in CUTS_KNOWN:
                        continue
                    if not len(clearance._near(ptris, lo, hi)):
                        continue
                    n = clearance.piece_cuts(pieces, ptris)
                    if n:
                        bad.append('%d of its triangles cut into her %s' % (n, pid))
                        break
                for o, otris in made:
                    if u.get('slot') and u.get('slot') == o.get('slot'):
                        continue
                    n = clearance.piece_cuts(pieces, otris)
                    if n:
                        bad.append('it cuts into her %s (%d triangles)' % (o['id'], n))
                if not bad:
                    found = v
                    break
                why_not = why_not or '; '.join(bad)
            if found is None:
                if len(cab_models.variants(u['id'])) == 1:
                    clashes.append('%s on %s: %s' % (u['id'], kind, why_not))
                else:
                    no_room.append(u['id'])
                    notes.append('%s: no room on her %s (%s)' % (u['id'], p['label'], why_not))
                continue
            entry, ch, md = place_of(m, u, p, kind, a.out, not a.check, fam, found)
            tris = np.concatenate([np.array(ts, float) for _, ts in md.pieces]) + np.array(entry['pivot'])
            models_changed |= ch
            m['parts'].append(entry)
            made.append((u, tris))
            notes.append('%s on her %s' % (u['id'], p['label']))
        pdoc = {'kind': kind, 'source': 'Tools/vehicle_upgrades/upgrades.py', 'frame': m['frame'].split('.')[0] + '.',
                'allowanceKg': allowance(kind, m, sims, tune), 'points': pts}
        if no_room:
            pdoc['noRoom'] = no_room
        pjs = json.dumps(pdoc, indent=1) + '\n'
        m['upgradeAllowanceKg'] = allowance(kind, m, sims, tune)
        now = json.dumps(m, indent=1) + '\n'
        ids = {p['id'] for p in m['parts']}
        for g in os.listdir(os.path.join(a.out, kind, 'parts')):
            if g.startswith('upg_') and g[:-4] not in ids:
                models_changed = True
                if not a.check:
                    os.remove(os.path.join(a.out, kind, 'parts', g))
        changed = now != was or pjs != pwas or models_changed
        if changed:
            stale.append(kind)
            if not a.check:
                with open(f, 'w') as fh:
                    fh.write(now)
                with open(pf, 'w') as fh:
                    fh.write(pjs)
        print('%-10s %2d points, allowance %5d kg; %s%s' % (kind, len(pts), m['upgradeAllowanceKg'], '; '.join(notes), ' (changed)' if changed else ''))
    if clashes:
        sys.exit('vehicle upgrades cutting into what they sit by:\n  ' + '\n  '.join(clashes))
    if a.check and stale:
        sys.exit('vehicle upgrades not worked into: ' + ', '.join(stale) + ' (run Tools/vehicle_upgrades/upgrades.py)')


if __name__ == '__main__':
    main()
