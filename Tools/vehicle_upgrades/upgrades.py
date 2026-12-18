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
   "upg_<id>" (like the snorkel: not on her as she comes; on a kind in its row's "standard" list it is
   on her as she comes, "addon" false: the Carrier's lashing points), with "upgrade": "<id>", its model at
   parts/upg_<id>.glb made for her (a helper spring pack sits on her own springs), its bolts, mass and
   paint surfaces (paint* slots, so blasting, primer and paint work on it). Where it does not, nothing
   is written: the game says why from the same rules (Sim/VehicleUpgrades, checked against this).

Run by Tools/vehicles/export_vehicles.py after running_gear.py; running it twice changes nothing.
--check (CI) fails if anything it writes would change.
"""
import argparse, json, math, os, struct, sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'shed'))
from meshkit import check_coplanar  # noqa: E402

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
                   'cover': 400, 'cage': 80, 'bedAt': (1.47, -0.35, -3.30, 2.2)},
    # (The Morvern Gunner, a one-tonne forward control: Docs/NewVehicles.md N3a, its own layout.)
    'gunner':     {'front': 80, 'roof': 40, 'cab': 20, 'bed': 1000, 'rear': 200, 'bay': 40, 'under': 100, 'axle': 250, 'pto': 30,
                   'cover': 300, 'cage': 60, 'bedAt': (1.12, 0.14, -2.25, 1.62)},
    'surveyor':   {'front': 150, 'roof': 80, 'cab': 25, 'bed': 2000, 'rear': 400, 'bay': 70, 'under': 200, 'axle': 450, 'pto': 60,
                   'bedAt': (1.47, -0.30, -4.50, 2.2)},
    'carrier':    {'front': 150, 'roof': 80, 'cab': 25, 'bed': 6000, 'rear': 600, 'bay': 70, 'under': 250, 'axle': 500, 'pto': 60,
                   'bedAt': (1.35, -0.50, -7.25, 2.3)},
    'drover':     {'front': 250, 'roof': 100, 'cab': 30, 'bed': 3000, 'rear': 1500, 'bay': 100, 'under': 300, 'axle': 700, 'pto': 80,
                   'nose': 1200, 'tail': 1500, 'bedAt': (1.50, 1.35, -4.75, 2.4)},
    'scout':      {'front': 60, 'roof': 50, 'cab': 15, 'bed': 250, 'rear': 120, 'bay': 30, 'under': 60, 'axle': 150, 'pto': 30,
                   'cage': 60, 'bedAt': (0.66, 0.05, -1.70, 1.3)},
    'wayfarer':   {'front': 70, 'roof': 90, 'cab': 20, 'bed': 300, 'rear': 150, 'bay': 35, 'under': 80, 'axle': 180, 'pto': 30,
                   'bedAt': (0.74, 0.00, -2.30, 1.5)},
    'colossus':   {'front': 300, 'roof': 120, 'cab': 30, 'bed': 8000, 'rear': 2000, 'bay': 120, 'under': 400, 'axle': 900, 'pto': 100,
                   'nose': 1500, 'tail': 2000, 'bedAt': (2.36, -0.85, -4.05, 2.4)},
    'sixty':      {'bed': 20000, 'rear': 500, 'under': 300, 'axle': 1500,
                   'bedAt': (1.15, 4.60, -4.95, 3.3)},
    'boxtrailer': {'front': 60, 'roof': 100, 'bed': 800, 'rear': 100, 'under': 100, 'axle': 250,
                   'bedAt': (0.64, 1.45, -1.45, 1.2)},
}
LABELS = {'front': 'front bumper', 'roof': 'roof', 'cab': 'cab', 'bed': 'bed', 'rear': 'chassis rear', 'bay': 'engine bay',
          'under': 'underside', 'axle': 'axle', 'pto': 'power take-off', 'wheel': 'wheel', 'sills': 'sills',
          'sump': 'sump', 'nose': 'blade mounts', 'tail': 'spade mounts', 'cover': 'bed sides', 'cage': 'cab inside',
          'tracks': 'tracks'}


def r4(v):
    return [round(float(x), 4) + 0.0 for x in v]


def part(m, pid):
    for p in m['parts']:
        if p['id'] == pid:
            return p
    return None


def bounds(p):
    # (An engine split into the pieces that leak oil keeps the whole engine's box as wholeBounds:
    # Tools/vehicles/blender/engine_split.py. Her bay and sump guard go by the whole engine.)
    b = p.get('wholeBounds', p['bounds'])
    return np.array(b['min'], float), np.array(b['max'], float)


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
    if 'axle' in t:
        t = dict(t, wheel=t['axle'])   # (her wheels carry what her axles do)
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
    # (V4) Her cab's console: a place in her driver's sight ahead of the driver's eye, clear of all her meshes
    # (cab_models.console), where cab upgrades go. A kind with no seat has none.
    at = cab_models.console(m, kind, out_dir, cabs or {}) if out_dir else None
    if at is not None:
        add('cab', 'cab', at, cab_models.CONSOLE, 'cab console')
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
    axles = sorted((p for p in m['parts'] if p['id'].startswith('axle') and p['id'][4:].isdigit()), key=lambda p: int(p['id'][4:]))
    zs = [p['pivot'][2] for p in axles] or [flo[2] / 2, fhi[2] / 2]
    add('under', 'under', (0, flo[1] + 0.1, (max(zs) + min(zs)) / 2), (0.8, 0.3, 1.2), LABELS['under'])
    # Her sills (V3: rock sliders): along her sides under her doors, between her first two axles. Only a
    # truck with a cab and doors on at least two axles (not a trailer).
    door = part(m, 'doorL')
    if door and 'cab' in t and len(axles) >= 2 and 'under' in t:
        dlo, dhi = bounds(door)
        z0, z1 = axles[1]['pivot'][2] + 0.6, axles[0]['pivot'][2] - 0.6
        out.append({'id': 'sills', 'type': 'sills', 'label': LABELS['sills'], 'at': r4((0, dlo[1] - 0.1, (z0 + z1) / 2)),
                    'size': r4((2 * dhi[0] + 0.3, 0.3, z1 - z0)), 'strengthKg': t.get('sills', t['under'])})
    # Her sump (V3: the sump guard): under her engine's front, between her front axle and her bumper.
    bump = part(m, 'bumper')
    if engine and axles and 'under' in t:
        elo, ehi = bounds(engine)
        z0 = bounds(max(axles, key=lambda q: q['pivot'][2]))[1][2] + 0.03
        z1 = (bounds(bump)[0][2] - 0.03) if bump else ehi[2]
        if z1 - z0 < 0.3:
            z1 = z0 + 0.3
        out.append({'id': 'sump', 'type': 'sump', 'label': LABELS['sump'], 'at': r4((0, elo[1] - 0.08, (z0 + z1) / 2)),
                    'size': r4((0.9, 0.3, z1 - z0)), 'strengthKg': t.get('sump', t['under'])})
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
    # Her wheels on each axle (V1: tyres, chains, twin rears ride them): at her hubs' height over the
    # axle's middle, a box round one wheel with room outside it for a twin; they carry what the axle does.
    for i, a in enumerate(axles):
        ws = [w for w in m['parts'] if w.get('wheel') is not None and a['id'] in w.get('on', [])]
        if not ws:
            continue
        lo, hi = bounds(ws[0])
        hub = sum(w['pivot'][1] for w in ws) / len(ws)
        add('wheels%d' % i, 'wheel', (0, hub, a['pivot'][2]), (hi[0] - lo[0] + 0.35, hi[1] - lo[1] + 0.06, hi[2] - lo[2] + 0.06),
            axle_label(i, len(axles)).replace('axle', 'wheels'))
    # (V5, ground, crew and workshop kits) Her blade mounts ('nose': low ahead of her bumper, clear of what
    # her front point carries, or ahead of a hull) and spade mounts ('tail': low behind her tail), on the
    # heavy kinds strong enough for them (POINTS); her bed's sides ('cover': a tilt or a body over her bed,
    # from her floor up 1.6 m); her cab's inside ('cage': under her roof, 1 m down from it).
    if 'nose' in t or 'tail' in t:
        ws = [w for w in m['parts'] if w.get('wheel') is not None]
        ground = min(w['bounds']['min'][1] for w in ws) if ws else flo[1] - 0.39
        wide = fhi[0] - flo[0]
        if bumper:
            z = bounds(bumper)[1][2] + 0.57
        else:
            z = fhi[2] + 0.35
        add('nose', 'nose', (0, ground + 0.45, z), (wide, 0.9, 0.6), LABELS['nose'])
        add('tail', 'tail', (0, ground + 0.45, flo[2] - 0.62), (min(2.0, wide), 0.9, 0.6), LABELS['tail'])
    if 'cover' in t:
        by, bz0, bz1, bw = t['bedAt']
        add('cover', 'cover', (0, by + 0.8, (bz0 + bz1) / 2), (bw, 1.6, abs(bz0 - bz1)), LABELS['cover'])
    if 'cage' in t and roof and door:
        lo, hi = bounds(roof)
        add('cage', 'cage', (0, lo[1] - 0.5, (lo[2] + hi[2]) / 2), (hi[0] - lo[0] - 0.16, 1.0, hi[2] - lo[2] - 0.1), LABELS['cage'])
    # (V5) Her tracks ('tracks': a tracked kind's, from her track plates as her model lays them at rest): its
    # place beside her left track's outer edge, a box the height and length of the loop.
    plates = part(m, 'trackPlate')
    if 'tracks' in t and plates and plates.get('instances'):
        ms = [q for q in plates['instances']['matrices'] if q[12] > 0]
        if ms:
            edge = max(q[12] for q in ms) + plates['bounds']['max'][0]
            ys, zs = [q[13] for q in ms], [q[14] for q in ms]
            add('tracks', 'tracks', (edge + 0.25, (min(ys) + max(ys)) / 2, (min(zs) + max(zs)) / 2),
                (0.5, max(ys) - min(ys) + 0.3, max(zs) - min(zs) + 0.3), LABELS['tracks'])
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


def tuning_at(sim, path):
    """The value at a dotted path in her tuning (a list's element by number or 'last'), or None."""
    v = sim
    for k in path.split('.'):
        if isinstance(v, list):
            if not v:
                return None
            if k == 'last':
                v = v[-1]
            elif k.isdigit() and int(k) < len(v):
                v = v[int(k)]
            else:
                return None
        elif isinstance(v, dict) and k in v:
            v = v[k]
        else:
            return None
    return v


def offset(u):
    """Where in its point's box it sits (m: across, up, along, from the point's middle). Two upgrades at one
    point must not share any of it (check_room), so both can be on her with no faces fighting."""
    return u.get('offset') or [0, 0, 0]


def boxes(u):
    """The room it takes in its point: its own box, or its pieces' (its row's `boxes`, each an offset and size)."""
    return u.get('boxes') or [{'offset': offset(u), 'size': u['size']}]


def inside_rim(r, o):
    """Whether o lies wholly in the open middle of r, a ring round the rim of its box (its row's "rim":
    the band's width, m, across and along; the spotlight ring round a roof)."""
    rim = r.get('rim', 0)
    if rim <= 0:
        return False
    return all(abs(offset(o)[i] - offset(r)[i]) + o['size'][i] / 2 <= r['size'][i] / 2 - rim + 1e-6 for i in (0, 2))


def check_room(book, together=None):
    """Upgrades at the same point type whose boxes (size about offset) overlap: they would draw through
    each other on a truck with both. (The same rule is in SimTest.) together: (id, id) -> whether some kind
    takes both; two that no kind takes together (each home to another kind) never meet."""
    bad = []
    us = book['upgrades']
    for i, a in enumerate(us):
        for b in us[i + 1:]:
            if together is not None and not together(a['id'], b['id']):
                continue
            if a['point'] != b['point'] or (a['point'] == 'axle' and a.get('axle') != b.get('axle')):
                continue
            if a['point'] == 'wheel':
                continue   # (a tread, chains and twins ride her wheels, each made to go with the others)
            if a.get('slot') and a.get('slot') == b.get('slot'):
                continue   # (one or the other: never both on her)
            # (One in pieces apart, two beacons on a roof's corners, takes only its pieces' boxes: its row's `boxes`.)
            if any(all(abs(oa - ob) < (sa + sb) / 2 - 1e-6 for oa, ob, sa, sb in zip(ba['offset'], bb['offset'], ba['size'], bb['size']))
                   for ba in boxes(a) for bb in boxes(b)) and not inside_rim(a, b) and not inside_rim(b, a):
                bad.append('%s and %s overlap at her %s' % (a['id'], b['id'], LABELS.get(a['point'], a['point'])))
    return bad


def fits(u, kind, pts, has_engine, sim=None):
    """The point it bolts to on her, or why not (Sim/VehicleUpgrades Fits says the same)."""
    if u.get('home') and kind not in u['home']:
        return None, 'only for ' + ', '.join(u['home'])
    if kind in (u.get('notOn') or {}).get('kinds', []):
        return None, u['notOn'].get('why', 'not for her')
    if u.get('needs') == 'engine' and not has_engine:
        return None, 'she has no engine to drive it'
    cands = [p for p in pts if p['type'] == u['point']]
    axled = u['point'] in ('axle', 'wheel')
    which = u.get('axle', '')
    if axled and cands:
        cands = [cands[-1]] if which == 'rear' else [cands[0]] if which == 'front' else cands[1:] if which == 'rears' else cands if which == 'all' else [cands[0]]
    if not cands:
        name = LABELS.get(u['point'], u['point'])
        if axled and which == 'rears':
            name = 'rear ' + name
        if u['point'] == 'wheel':
            name += 's'
        return None, 'she has no %s to bolt it to' % name
    each = u['mass'] / len(cands) if axled and which in ('all', 'rears') else u['mass']
    for p in cands:
        if any(a > b + 1e-6 for a, b in zip(u['size'], p['size'])):
            return None, 'too big for her %s' % p['label']
        if any(abs(o) + a / 2 > b / 2 + 1e-6 for o, a, b in zip(offset(u), u['size'], p['size'])):
            return None, 'no room for it on her %s' % p['label']
        if each > p['strengthKg'] + 1e-6:
            return None, 'too heavy for her %s (%.0f kg; it takes %.0f kg)' % (p['label'], each, p['strengthKg'])
    # (One that only sets what she has already would do nothing on her.)
    if sim is not None and u.get('edits'):
        same = True
        for e in u['edits']:
            now = tuning_at(sim, e['path']) if 'set' in e else None
            same = same and isinstance(now, (bool, int, float)) and float(now) == float(e['set'])
        if same:
            return None, 'she has that already'
    return cands[0], ''


# ---- models -------------------------------------------------------------------------------------------

class Model:
    """Boxes as pieces, one primitive per surface, written as a part .glb as the vehicle export writes
    them: POSITION, NORMAL, box UVs in metres, each piece's rust box (TEXCOORD_1/2, Docs/Condition.md)
    and the surface colour (COLOR_0)."""

    def __init__(self):
        self.pieces = []   # (surface, [tri, ...]) with tri = 3 points
        self.normals = {}  # piece number: its corners' own normals (round pieces, smooth), else each face's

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

    def tube(self, surface, c, y0, y1, r_out, r_in, n=32):
        """A round pipe standing up (y) about c = (x, z), from y0 to y1, its wall r_in to r_out; r_in 0 is a
        solid rod. Walls smooth, ends flat (the person, 7 Dec 2026: "Exhausts on all vehicles should be round
        not hexagonal!")."""
        ring = [(math.cos(2 * math.pi * k / n), math.sin(2 * math.pi * k / n)) for k in range(n)]

        def at(r, y, k):
            return (c[0] + r * ring[k % n][0], y, c[1] + r * ring[k % n][1])
        walls = [(r_out, 1.0)] + ([(r_in, -1.0)] if r_in > 0 else [])
        for r, s in walls:
            tris, nrm = [], []
            for k in range(n):
                a, b = (k, k + 1) if s > 0 else (k + 1, k)
                q = (at(r, y0, a), at(r, y0, b), at(r, y1, b), at(r, y1, a))
                nq = [(s * ring[a % n][0], 0.0, s * ring[a % n][1]), (s * ring[b % n][0], 0.0, s * ring[b % n][1])]
                tris += [(q[0], q[2], q[1]), (q[0], q[3], q[2])]
                nrm += [(nq[0], nq[1], nq[1]), (nq[0], nq[0], nq[1])]
            self.normals[len(self.pieces)] = nrm
            self.pieces.append((surface, tris))
        for y, up in ((y1, 1), (y0, -1)):
            tris = []
            for k in range(n):
                a, b = (k, k + 1) if up > 0 else (k + 1, k)
                if r_in > 0:
                    q = (at(r_in, y, a), at(r_out, y, a), at(r_out, y, b), at(r_in, y, b))
                    tris += [(q[0], q[2], q[1]), (q[0], q[3], q[2])]
                else:
                    tris.append(((c[0], y, c[1]), at(r_out, y, b), at(r_out, y, a)))
            self.pieces.append((surface, tris))

    def triangles(self):
        return sum(len(t) for _, t in self.pieces)

    def write(self, path, kind, pid, colours):
        prims = {}
        for pn, (surface, tris) in enumerate(self.pieces):
            P = np.array(tris, float)   # n x 3 x 3
            own = self.normals.get(pn)
            lo, hi = P.reshape(-1, 3).min(0), P.reshape(-1, 3).max(0)
            size = hi - lo
            thin = 0 if size[0] <= size[1] and size[0] <= size[2] else 1 if size[1] <= size[2] else 2
            lying = thin == 1
            A, B = (0, 2) if lying else (1, 2 if thin == 0 else 0)
            pr = prims.setdefault(surface, {'P': [], 'N': [], 'U0': [], 'U1': [], 'U2': []})
            for ti, t in enumerate(P):
                n = np.cross(t[1] - t[0], t[2] - t[0])
                n = n / max(np.linalg.norm(n), 1e-12)
                main = int(np.abs(n).argmax())
                for vi, v in enumerate(t):
                    pr['P'].append(v)
                    pr['N'].append(np.array(own[ti][vi]) if own else n)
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


class At:
    """Draws into a Model about an upgrade's own place in its point's box (its offset), and keeps its bolts."""

    def __init__(self, md, o):
        self.md, self.o, self.bolts = md, o, []

    def box(self, surface, lo, hi):
        o = self.o
        self.md.box(surface, tuple(a + b for a, b in zip(lo, o)), tuple(a + b for a, b in zip(hi, o)))

    def tube(self, surface, x, z, y0, y1, r_out, r_in, n=32):
        o = self.o
        self.md.tube(surface, (x + o[0], z + o[2]), y0 + o[1], y1 + o[1], r_out, r_in, n)

    def bolt(self, x, y, z):
        self.bolts.append(r4((x + self.o[0], y + self.o[1], z + self.o[2])))


def corners(d, x, y, z):
    for sx in (-1, 1):
        for sz in (-1, 1):
            d.bolt(sx * x, y, sz * z)


# The V2 models (engine, fuel, electrics and the wading kit), each about its own box (size about offset,
# so nothing at one point draws through another). Faces 2 mm or more apart: nothing coplanar.

def pump_tune(m, u, p):
    md = Model()
    d = At(md, offset(u))
    d.box('raw_steel', (-0.09, -0.09, -0.09), (0.09, -0.078, 0.09))
    d.box('paint_engine', (-0.07, -0.076, -0.08), (0.07, 0.04, 0.08))
    for z in (-0.04, 0, 0.04):
        d.box('brass', (-0.008, 0.042, z - 0.008), (0.008, 0.07, z + 0.008))
    d.box('black_metal', (0.072, -0.03, -0.07), (0.084, -0.012, 0.07))
    corners(d, 0.075, -0.075, 0.075)
    return md, d.bolts, ['engine']


def turbo_kit(m, u, p):
    md = Model()
    d = At(md, offset(u))
    d.box('paint_engine', (-0.13, -0.098, -0.1), (0.13, -0.088, 0.1))
    d.box('black_metal', (-0.12, -0.084, -0.06), (-0.012, 0.05, 0.06))
    d.box('raw_steel', (-0.009, -0.04, -0.035), (0.031, 0.02, 0.035))
    d.box('raw_steel', (0.034, -0.07, -0.07), (0.13, 0.06, 0.07))
    d.box('rubber', (0.05, 0.064, -0.03), (0.11, 0.098, 0.105))
    d.box('black_metal', (-0.1, 0.054, -0.105), (-0.04, 0.09, -0.02))
    corners(d, 0.115, -0.085, 0.085)
    return md, d.bolts, ['engine']


def aux_radiator(m, u, p):
    md = Model()
    d = At(md, offset(u))
    d.box('brass', (-0.11, -0.17, -0.015), (0.11, 0.17, 0.015))
    d.box('paint_engine', (-0.125, 0.172, -0.02), (0.125, 0.19, 0.02))
    d.box('paint_engine', (-0.125, -0.19, -0.02), (0.125, -0.172, 0.02))
    d.box('paint_engine', (-0.125, -0.17, -0.02), (-0.112, 0.17, 0.02))
    d.box('paint_engine', (0.112, -0.17, -0.02), (0.125, 0.17, 0.02))
    d.box('black_metal', (-0.1, -0.15, -0.046), (0.1, 0.15, -0.022))
    d.box('raw_steel', (-0.03, -0.03, -0.05), (0.03, 0.03, -0.048))
    corners(d, 0.118, 0.181, 0.0)
    return md, d.bolts, []


def oil_cooler(m, u, p):
    md = Model()
    d = At(md, offset(u))
    d.box('brass', (-0.22, -0.11, -0.012), (0.22, 0.11, 0.012))
    d.box('paint_frame', (-0.24, 0.112, -0.016), (0.24, 0.13, 0.016))
    d.box('paint_frame', (-0.24, -0.13, -0.016), (0.24, -0.112, 0.016))
    d.box('paint_frame', (-0.24, -0.11, -0.016), (-0.222, 0.11, 0.016))
    d.box('paint_frame', (0.222, -0.11, -0.016), (0.24, 0.11, 0.016))
    for x in (-0.185, 0.185):
        d.box('raw_steel', (x - 0.015, -0.02, -0.04), (x + 0.015, 0.02, -0.018))
        d.bolt(x, 0, -0.035)
    d.box('rubber', (-0.2, -0.148, -0.03), (-0.17, -0.133, 0.0))
    d.box('rubber', (0.17, -0.148, -0.03), (0.2, -0.133, 0.0))
    return md, d.bolts, []


def long_range_tank(m, u, p):
    md = Model()
    d = At(md, offset(u))
    for x0, x1 in ((-0.39, -0.13), (0.13, 0.39)):
        d.box('paint_frame', (x0, -0.12, -0.4), (x1, 0.12, 0.4))
        for z in (-0.25, 0.25):
            d.box('raw_steel', (x0 - 0.004, -0.132, z - 0.02), (x1 + 0.004, -0.124, z + 0.02))
            d.box('raw_steel', (x0 + 0.02, 0.124, z - 0.02), (x0 + 0.04, 0.138, z + 0.02))
            d.box('raw_steel', (x1 - 0.04, 0.124, z - 0.02), (x1 - 0.02, 0.138, z + 0.02))
            d.bolt(x0 + 0.03, 0.134, z)
            d.bolt(x1 - 0.03, 0.134, z)
        xo = x0 if x0 < 0 else x1
        d.box('black_metal', (xo - 0.03 if xo > 0 else xo + 0.0, 0.122, 0.3), (xo if xo > 0 else xo + 0.03, 0.139, 0.34))
    d.box('rubber', (-0.128, -0.08, 0.3), (0.128, -0.062, 0.318))
    return md, d.bolts, []


def jerry_rack(m, u, p):
    md = Model()
    d = At(md, offset(u))
    d.box('paint_frame', (-0.37, -0.245, -0.115), (0.37, -0.226, 0.115))
    d.box('paint_frame', (-0.37, -0.224, 0.09), (-0.355, 0.2, 0.115))
    d.box('paint_frame', (0.355, -0.224, 0.09), (0.37, 0.2, 0.115))
    d.box('paint_frame', (-0.37, 0.202, 0.09), (0.37, 0.222, 0.115))
    for x0, x1 in ((-0.33, -0.05), (0.05, 0.33)):
        d.box('paint', (x0, -0.222, -0.075), (x1, 0.17, 0.085))
        xc = (x0 + x1) / 2
        d.box('raw_steel', (xc - 0.06, 0.172, -0.02), (xc + 0.06, 0.19, 0.02))
    d.box('raw_steel', (-0.02, -0.15, -0.02), (0.02, 0.12, 0.02))
    d.box('rubber', (-0.012, 0.122, -0.012), (0.012, 0.16, 0.012))
    for x in (-0.3, 0.3):
        d.bolt(x, -0.236, 0.1)
    return md, d.bolts, []


def second_battery(m, u, p):
    md = Model()
    d = At(md, offset(u))
    d.box('paint_frame', (-0.14, -0.13, -0.14), (0.14, -0.115, 0.14))
    d.box('paint_frame', (-0.14, -0.115, -0.14), (-0.128, 0.0, 0.14))
    d.box('paint_frame', (0.128, -0.115, -0.14), (0.14, 0.0, 0.14))
    d.box('paint_frame', (-0.128, -0.115, -0.14), (0.128, 0.0, -0.128))
    d.box('paint_frame', (-0.128, -0.115, 0.128), (0.128, 0.0, 0.14))
    d.box('black_metal', (-0.12, -0.113, -0.12), (0.12, 0.09, 0.12))
    d.box('brass', (-0.08, 0.092, 0.07), (-0.05, 0.115, 0.1))
    d.box('brass', (0.05, 0.092, 0.07), (0.08, 0.115, 0.1))
    d.box('raw_steel', (-0.13, 0.092, -0.012), (0.13, 0.104, 0.012))
    d.box('rubber', (0.055, 0.117, 0.075), (0.075, 0.128, 0.13))
    corners(d, 0.12, -0.12, 0.12)
    return md, d.bolts, []


def big_dynamo(m, u, p):
    md = Model()
    d = At(md, offset(u))
    d.box('raw_steel', (-0.09, -0.1, -0.1), (0.09, -0.088, 0.1))
    d.box('paint_engine', (-0.07, -0.084, -0.085), (0.07, 0.056, 0.085))
    d.box('black_metal', (-0.06, -0.074, 0.087), (0.06, 0.046, 0.098))
    d.box('raw_steel', (-0.045, -0.059, 0.1), (0.045, 0.031, 0.108))
    d.box('black_metal', (-0.04, 0.058, -0.06), (0.04, 0.095, 0.0))
    corners(d, 0.08, -0.09, 0.09)
    return md, d.bolts, ['engine']


def cold_start(m, u, p):
    md = Model()
    d = At(md, offset(u))
    d.box('paint_engine', (-0.068, -0.068, -0.048), (0.068, -0.054, 0.048))
    d.box('raw_steel', (-0.05, -0.052, -0.04), (0.05, 0.03, 0.04))
    d.box('brass', (-0.008, 0.032, -0.008), (0.008, 0.068, 0.008))
    d.box('rubber', (0.032, 0.032, -0.006), (0.046, 0.06, 0.006))
    corners(d, 0.06, -0.058, 0.04)
    return md, d.bolts, ['engine']


def water_trap(m, u, p):
    md = Model()
    d = At(md, offset(u))
    d.box('paint_frame', (-0.058, 0.0, -0.039), (0.058, 0.098, -0.032))
    d.box('raw_steel', (-0.05, 0.04, -0.03), (0.05, 0.09, 0.03))
    d.box('glass', (-0.035, -0.07, -0.025), (0.035, 0.038, 0.025))
    d.box('brass', (-0.008, -0.098, -0.008), (0.008, -0.072, 0.008))
    for x in (-0.048, 0.048):
        d.bolt(x, 0.02, -0.036)
    return md, d.bolts, []


def breathers(m, u, p):
    md = Model()
    d = At(md, offset(u))
    d.box('paint_engine', (-0.06, 0.03, -0.04), (0.06, 0.09, 0.04))
    for x in (-0.04, 0.0, 0.04):
        d.box('rubber', (x - 0.01, -0.098, -0.01), (x + 0.01, 0.028, 0.01))
        d.box('black_metal', (x - 0.012, 0.092, -0.012), (x + 0.012, 0.099, 0.012))
    for x in (-0.05, 0.05):
        d.bolt(x, 0.06, 0)
    return md, d.bolts, []


def stack_exhaust(m, u, p):
    md = Model()
    d = At(md, offset(u))
    d.box('paint_frame', (-0.065, -0.14, -0.065), (0.065, -0.128, 0.065))
    # The pipe: a round tube, open at its top (the person, 2 Dec 2026: "engine exhausts need to be hollow";
    # 7 Dec: "Exhausts on all vehicles should be round not hexagonal!"), its bore 60 mm across down to a sooty
    # floor out of sight; a collar round its mouth and a clamp band lower down.
    d.tube('black_metal', 0, 0, -0.126, 0.12, 0.035, 0.03, 32)
    d.tube('black_metal', 0, 0, -0.03, -0.022, 0.0302, 0, 32)
    d.tube('raw_steel', 0, 0, 0.122, 0.138, 0.045, 0.0302, 32)
    d.tube('raw_steel', 0, 0, -0.06, -0.04, 0.041, 0.0352, 32)
    corners(d, 0.052, -0.134, 0.052)
    return md, d.bolts, []


MODELS = {'helperSprings': helper_springs, 'pumpTune': pump_tune, 'turboKit': turbo_kit, 'auxRadiator': aux_radiator,
          'oilCooler': oil_cooler, 'longRangeTank': long_range_tank, 'jerryRack': jerry_rack, 'secondBattery': second_battery,
          'bigDynamo': big_dynamo, 'coldStart': cold_start, 'waterTrap': water_trap, 'breathers': breathers,
          'stackExhaust': stack_exhaust}
# V3 recovery gear's models live in their own file (winch drums, line, bullbar, guards, mounts, PTO).
from recovery_models import models as recovery_models  # noqa: E402
MODELS.update(recovery_models(Model, part, bounds, r4))

# What each surface is (vehicle.json surfaces: finish, paintable, colour, metallic, roughness). paint* ones
# take their colour from her own (her frame's, her engine's), so an upgrade arrives in her colours.
FINISHES = {
    'paint_frame': ('paint', True, None, 0, 0.7),
    'paint_engine': ('paint', True, None, 0, 0.6),
    'paint': ('paint', True, [0.078, 0.093, 0.053], 0, 0.75),
    'raw_steel': ('cat_raw_steel', False, [0.2705, 0.2961, 0.3231], 1, 0.55),
    'black_metal': ('cat_black_metal', False, [0.016, 0.018, 0.022], 0.6, 0.6),
    'rubber': ('cat_rubber', False, [0.016, 0.017, 0.017], 0, 0.9),
    'brass': ('brass', False, [0.392, 0.242, 0.048], 1, 0.4),
    'glass': ('glass', False, [0.5, 0.5, 0.5], 0, 0.05),
    'lamp_lens': ('lens', False, [0.8148, 0.7682, 0.5841], 0, 0.1),
    'paint_trim': ('paint', True, None, 0, 0.6),
}


# A colour a kind's own model no longer carries, by (kind, tag): none now (the Thane's orange trim went with her).
KEPT_COLOURS = {}


def her_colour(m, parts, tag, fallback):
    kept = KEPT_COLOURS.get((m.get('kind', ''), tag))
    if kept:
        return kept
    for pid in parts:
        sp = part(m, pid)
        for f in (sp or {}).get('surfaces', []):
            if f['tag'] == tag:
                return f['color']
    return fallback

# V1, wheels and running gear (Tools/vehicle_upgrades/running.py).
sys.path.insert(0, HERE)
import running  # noqa: E402
running.Model = Model
MODELS.update(running.MODELS)

# V4, cab, lights and air (Tools/vehicle_upgrades/cab_models.py): made about where they sit (the point and
# their offset), each tried in the ways cab_models.variants gives until it cuts into nothing of hers.
CAB_MODELS = cab_models.models(Model)
MODELS.update(CAB_MODELS)

# V5 part B, hauling and towing kits (Tools/vehicle_upgrades/haul_models.py).
from haul_models import models as haul_models  # noqa: E402
MODELS.update(haul_models(Model, At))
# V5, cranes and lifting (Tools/vehicle_upgrades/crane_models.py): a base that is bolted on, and the moving
# meshes the game turns and runs out (column, boom, stages, head; legs and feet).
import crane_models  # noqa: E402
CRANE_MODELS = crane_models.models(Model, part, bounds, r4)
MODELS.update(CRANE_MODELS)
# V5 part C, ground, crew and workshop kits (Tools/vehicle_upgrades/role_models.py).
import role_models  # noqa: E402
role_models.Model = Model
ROLE_MODELS = {k: (lambda f: (lambda m, u, p: dict(f(m, u, p), check=True)))(f) for k, f in role_models.MODELS.items()}
MODELS.update(ROLE_MODELS)


def surface_of(m, tag):
    """Her own parts' surface of this tag (its colour, finish, whether it takes paint), for an upgrade's.
    (Amber glass is always the amber lens's: some trucks' own amber pieces carry no colour, or grey.)"""
    if tag == 'lamp_amber':
        return {'tag': tag, 'finish': 'lens_amber', 'paintable': False, 'color': [0.5841, 0.2346, 0.016], 'metallic': 0, 'roughness': 0.1}
    for p in m['parts']:
        for f in p.get('surfaces', []):
            if f['tag'] == tag and 'color' in f:
                return dict(f)
    known = {'raw_steel': ('cat_raw_steel', False, [0.2705, 0.2961, 0.3231], 1, 0.55), 'rubber': ('cat_rubber', False, [0.0137, 0.0144, 0.0152], 0, 0.9),
             'black_metal': ('cat_black_metal', False, [0.0075, 0.008, 0.0086], 0.6, 0.6)}
    fin, pt, col, met, rough = known.get(tag, ('paint', True, [0.0276, 0.0299, 0.0312], 0, 0.7))
    return {'tag': tag, 'finish': fin, 'paintable': pt, 'color': col, 'metallic': met, 'roughness': rough}


def write_glb(md, kind, pid, colours, out_dir, write):
    data = md.write(None, kind, pid, colours)
    f = os.path.join(out_dir, kind, 'parts', pid + '.glb')
    changed = not os.path.isfile(f) or open(f, 'rb').read() != data
    if changed and write:
        with open(f, 'wb') as fh:
            fh.write(data)
    return changed


def place_from(m, u, p, kind, out_dir, write, fam, made):
    """A place from a model function that gives a dict (running.py says what it holds)."""
    pid = 'upg_' + u['id']
    md = made['model']
    tags = sorted({sf for sf, _ in md.pieces} | {sf for _, w in made.get('wheels', [])[1:] for sf, _ in w.pieces})
    surfaces = [surface_of(m, t) for t in tags]
    # (A crane's moving meshes carry their own surfaces, on their own entries: the place's are its glb's.)
    moving_tags = sorted({sf for _, w, _ in made.get('moving', []) for sf, _ in w.pieces})
    colours = {f['tag']: (f['color'], f['metallic'], f['roughness']) for f in surfaces + [surface_of(m, t) for t in moving_tags]}
    changed = write_glb(md, kind, pid, colours, out_dir, write)
    at = made.get('pivot') or p['at']
    pts = np.array([v for _, t in md.pieces for tri in t for v in tri])
    lo, hi = pts.min(0) + np.array(at), pts.max(0) + np.array(at)
    entry = {
        'id': pid, 'group': 'part', 'label': u['label'], 'file': 'parts/%s.glb' % pid, 'triangles': md.triangles(),
        'pivot': r4(at), 'pivotUE': r4((at[2] * 100, -at[0] * 100, at[1] * 100)),
        'bounds': {'min': r4(lo), 'max': r4(hi)}, 'surfaces': surfaces,
        'fixing': u.get('fixing', 'bolts'), 'drawn': 'body', 'mass': u['mass'], 'grip': [0, 0, 0], 'bolts': made['bolts'],
        'on': made.get('on', []), 'under': [], 'open': False, 'addon': kind not in u.get('standard', []),
        'upgrade': u['id'], 'point': p['id'], 'pointLabel': p['label'],
        'price': u['price'], 'tier': u.get('tier', 1), 'family': u['family'], 'familyName': fam['name'], 'about': u.get('about', ''),
    }
    if made.get('wheels'):
        # It rides her wheels: its own model on the first, a copy made for each of the others (the game
        # draws each on its wheel, turning with it: ADITruck, vehicle.json `onWheels`).
        # (A copy the same as one made already, a tread on a wheel the size of the first, is that one's mesh.)
        rides, seen = [], {}
        for k, (w, wmd) in enumerate(made['wheels']):
            key = repr(wmd.pieces)
            mesh = seen.get(key) or (pid if k == 0 else '%s_w%d' % (pid, w))
            if mesh not in seen.values():
                if k:
                    changed |= write_glb(wmd, kind, mesh, colours, out_dir, write)
                seen[key] = mesh
            rides.append({'wheel': w, 'mesh': mesh, 'file': 'parts/%s.glb' % mesh, 'triangles': wmd.triangles()})
        entry['onWheels'] = rides
    if made.get('moving'):
        # (V5) Its moving meshes (a crane's column, boom, stages and head; legs and feet), each about its own
        # pivot as it stands stowed: the game places them (VehicleUpgrades/DITruckCrane).
        moves = []
        for name, wmd, piv in made['moving']:
            mesh = '%s_%s' % (pid, name)
            changed |= write_glb(wmd, kind, mesh, colours, out_dir, write)
            moves.append({'name': name, 'mesh': mesh, 'file': 'parts/%s.glb' % mesh, 'triangles': wmd.triangles(),
                          'surfaces': [surface_of(m, t) for t in sorted({sf for sf, _ in wmd.pieces})],
                          'pivot': r4(piv), 'pivotUE': r4((piv[2] * 100, -piv[0] * 100, piv[1] * 100))})
        entry['moving'] = moves
        for key in ('crane', 'legs'):
            if made.get(key):
                block = dict(made[key])
                names = block.pop('meshes')
                block['meshes'] = {k: (['%s_%s' % (pid, x) for x in v] if isinstance(v, list) else '%s_%s' % (pid, v)) for k, v in names.items()}
                entry[key] = block
    if made.get('search'):
        # (An aimed lamp's turning meshes: the yoke about the upright, the lamp about its trunnions as well,
        # tipping no further than `tilt` degrees, down and up: Vehicle/DITruckLamps.)
        sb = dict(made['search'])
        entry['search'] = {'yoke': '%s_%s' % (pid, sb['yoke']), 'head': '%s_%s' % (pid, sb['head']), 'tilt': sb['tilt']}
    if made.get('onPlates'):
        # (V5, wide tracks) Its model is one plate's piece, in that plate's frame: the game draws a copy on
        # every one of her track plates, going round with it (ADITruck, vehicle.json `onPlates`).
        entry['onPlates'] = True
        if made.get('bounds'):
            entry['bounds'] = {'min': r4(made['bounds'][0]), 'max': r4(made['bounds'][1])}
    if made.get('craneMoment'):
        entry['craneMoment'] = made['craneMoment']
    if u.get('craneMoment'):
        entry['craneMoment'] = u['craneMoment']
    # (V5) Lamps, cab switches, what it works through, and a field press it carries.
    if made.get('check'):
        bad = check_coplanar(np.array([t for _, ts in md.pieces for t in ts], float))
        if bad:
            sys.exit('%s: %s has %d pairs of coplanar faces (they would z-fight)' % (kind, pid, bad))
    if u.get('beams'):
        places = made.get('beams', [])
        if len(places) != len(u['beams']):
            sys.exit('%s on %s: %d lamps made, %d beams listed' % (u['id'], kind, len(places), len(u['beams'])))
        entry['beams'] = [dict(b, at=r4(np.array(a) + np.array(at))) for b, a in zip(u['beams'], places)]
    if u.get('controls'):
        places = made.get('controls', [])
        if len(places) != len(u['controls']):
            sys.exit('%s on %s: no room on her dash for its switch' % (u['id'], kind))
        entry['controls'] = [dict(c, at=r4(a)) for c, a in zip(u['controls'], places)]
    if made.get('press'):
        entry['press'] = r4(np.array(made['press']) + np.array(at))
    if made.get('generator'):
        entry['generator'] = r4(np.array(made['generator']) + np.array(at))
    if u.get('requires'):
        entry['requires'] = u['requires']
    if u.get('slot'):
        entry['slot'] = u['slot']
    if u.get('ballast'):
        # Ballast (V5): its weight doesn't count against her allowance (Sim/Workshop Register::UpgradeMass).
        entry['ballast'] = True
    return entry, changed


def crane_room(m, u, entry, made, hers, others):
    """(V5) A crane or legs stowed, and a crane's boom swung to each end of its slew and run out, must cut
    nothing of hers (but the floor it stands on) nor any upgrade that can be on her with it; and no two of
    its own pieces may share a plane. '' or why not."""
    moving = made.get('moving', [])
    piv = np.array(entry['pivot'])
    pieces = [np.array(ts, float) + piv for _, ts in made['model'].pieces] + crane_models.stowed(entry, moving)
    bad = check_coplanar(np.concatenate(pieces))
    if bad:
        sys.exit('%s: %s stowed has %d pairs of coplanar faces (they would z-fight)' % (m['kind'], entry['id'], bad))
    pieces += crane_models.swept(entry, moving)
    for pid, ptris in hers.items():
        if pid == entry['point']:
            continue
        lo = np.concatenate(pieces).reshape(-1, 3).min(0) - 0.01
        hi = np.concatenate(pieces).reshape(-1, 3).max(0) + 0.01
        if not len(clearance._near(ptris, lo, hi)):
            continue
        n = clearance.piece_cuts(pieces, ptris)
        if n:
            return 'it would cut into her %s' % pid
    for o, otris in others:
        if u.get('slot') and u.get('slot') == o.get('slot'):
            continue
        n = clearance.piece_cuts(pieces, otris)
        if n:
            return 'it would cut into her %s' % o['label'].lower()
    return ''


def place_of(m, u, p, kind, out_dir, write, fam, variant=None):
    """Its add-on place on her, its model (written when write) and the model: (entry, changed, md). A V4
    one sits as variant says (cab_models.variants: made for the point, then moved as a whole by its move)."""
    if u['id'] in CAB_MODELS:
        return place_cab(m, u, p, kind, out_dir, write, fam, variant)
    pid = 'upg_' + u['id']
    made = MODELS[u['id']](m, u, p)
    if isinstance(made, dict):
        entry, changed = place_from(m, u, p, kind, out_dir, write, fam, made)
        return entry, changed, made['model']
    md, bolts, on = made
    # Nothing in its model z-fights: no two faces in one plane, facing the same way, overlapping.
    bad = check_coplanar(np.array([t for _, ts in md.pieces for t in ts], float))
    if bad:
        sys.exit('%s: %s has %d pairs of coplanar faces (they would z-fight)' % (kind, pid, bad))
    on = [s for s in on if part(m, s)]
    # (Her frame's colour from what it hangs on, as the helper springs always took it; else her frame's own.)
    frame = her_colour(m, on if on else ['fixed', 'shell'], 'paint_frame', [0.0276, 0.0299, 0.0312])
    engine = her_colour(m, ['engine'], 'paint_engine', [0.059, 0.065, 0.069])
    used = sorted({sf for sf, _ in md.pieces})
    surfaces, colours = [], {}
    for tag in used:
        finish, paintable, col, met, rough = FINISHES[tag]
        col = frame if tag == 'paint_frame' else engine if tag == 'paint_engine' else col
        colours[tag] = (col, met, rough)
        surfaces.append({'tag': tag, 'finish': finish, 'paintable': paintable, 'color': col, 'metallic': met, 'roughness': rough})
    data = md.write(None, kind, pid, colours)
    f = os.path.join(out_dir, kind, 'parts', pid + '.glb')
    changed = not os.path.isfile(f) or open(f, 'rb').read() != data
    if changed and write:
        with open(f, 'wb') as fh:
            fh.write(data)
    at = p['at']
    pts = np.array([v for _, t in md.pieces for tri in t for v in tri])
    lo, hi = pts.min(0) + np.array(at), pts.max(0) + np.array(at)
    entry = {
        'id': pid, 'group': 'part', 'label': u['label'], 'file': 'parts/%s.glb' % pid, 'triangles': md.triangles(),
        'pivot': r4(at), 'pivotUE': r4((at[2] * 100, -at[0] * 100, at[1] * 100)),
        'bounds': {'min': r4(lo), 'max': r4(hi)}, 'surfaces': surfaces,
        'fixing': u.get('fixing', 'bolts'), 'drawn': 'body', 'mass': u['mass'], 'grip': [0, 0, 0], 'bolts': bolts,
        'on': on, 'under': [], 'open': bool(u.get('open', False)), 'addon': kind not in u.get('standard', []),
        'upgrade': u['id'], 'point': p['id'], 'pointLabel': p['label'],
        # (What the parts book shows: Sim/Shop/Catalogue lists it once, in its Vehicle upgrades chapter.)
        'price': u['price'], 'tier': u.get('tier', 1), 'family': u['family'], 'familyName': fam['name'], 'about': u.get('about', ''),
    }
    if u.get('slot'):
        # One upgrade of a slot on her at a time (Sim/Workshop Teardown::CanFit, ERefusal::SlotTaken).
        entry['slot'] = u['slot']
    if u.get('ballast'):
        # Ballast (V5): its weight doesn't count against her allowance (Sim/Workshop Register::UpgradeMass).
        entry['ballast'] = True
    return entry, changed, md


def place_cab(m, u, p, kind, out_dir, write, fam, variant=None):
    """(V4) A cab, lights and air upgrade's place: its pivot where it sits (the point and its offset, then
    the variant's move), its lamps' beams and its cab controls placed on her, and what it works through."""
    pid = 'upg_' + u['id']
    # (Its row's offset is the lane it keeps to at the point, for check_room; the model is made about its
    # point, or where cab_models.shift puts it, and kept off her own parts by the variant search.)
    at = [a + b for a, b in zip(p['at'], cab_models.shift(m, u, p))]
    cab_models.VARIANT = variant or {}
    md, bolts, on = MODELS[u['id']](m, u, p, at)
    on = [s for s in on if part(m, s)]
    made_at = list(at)
    at = [round(a + b, 4) for a, b in zip(at, (variant or {}).get('move', (0, 0, 0)))]
    frame = her_colour(m, on + ['fixed', 'shell'], 'paint_frame', [0.0276, 0.0299, 0.0312])
    paints = {'paint_frame': frame,
              'paint_engine': her_colour(m, ['engine'], 'paint_engine', [0.1206, 0.1661, 0.1423]),
              'paint_trim': her_colour(m, ['fixed', 'bumper', 'fixtures', 'shell'], 'paint_trim', [0.5191, 0.3193, 0.0958])}
    used = sorted({sf for sf, _ in md.pieces})
    surfaces, colours = [], {}
    for tag in used:
        finish, paintable, col, met, rough = FINISHES[tag]
        col = paints.get(tag, col)
        colours[tag] = (col, met, rough)
        surfaces.append({'tag': tag, 'finish': finish, 'paintable': paintable, 'color': col, 'metallic': met, 'roughness': rough})
    changed = write_glb(md, kind, pid, colours, out_dir, write)
    pts = np.array([v for _, t in md.pieces for tri in t for v in tri])
    lo, hi = pts.min(0) + np.array(at), pts.max(0) + np.array(at)
    entry = {
        'id': pid, 'group': 'part', 'label': u['label'], 'file': 'parts/%s.glb' % pid, 'triangles': md.triangles(),
        'pivot': r4(at), 'pivotUE': r4((at[2] * 100, -at[0] * 100, at[1] * 100)),
        'bounds': {'min': r4(lo), 'max': r4(hi)}, 'surfaces': surfaces,
        'fixing': u.get('fixing', 'bolts'), 'drawn': 'body', 'mass': u['mass'], 'grip': [0, 0, 0], 'bolts': bolts,
        'on': on, 'under': [], 'open': False, 'addon': kind not in u.get('standard', []),
        'upgrade': u['id'], 'point': p['id'], 'pointLabel': p['label'],
        'price': u['price'], 'tier': u.get('tier', 1), 'family': u['family'], 'familyName': fam['name'], 'about': u.get('about', ''),
    }
    # Its lamps (each beam's place on her, vehicle.json's frame, and its light) and its cab controls.
    if u.get('beams'):
        places = cab_models.beams(m, u, p, made_at)
        if len(places) != len(u['beams']):
            sys.exit('%s on %s: %d lamps made, %d beams listed' % (u['id'], kind, len(places), len(u['beams'])))
        entry['beams'] = [dict(b, at=r4(np.array(a) + np.array(at))) for b, a in zip(u['beams'], places)]
    if u.get('controls'):
        places = cab_models.controls(m, u, p, made_at)
        entry['controls'] = [dict(c, at=r4(np.array(a) + np.array(at))) for c, a in zip(u['controls'], places)]
    gs = cab_models.gauges(m, u, p, made_at)
    if gs:
        entry['gauges'] = [{'dial': d, 'at': r4(np.array(a) + np.array(at)), 'radius': r} for d, a, r in gs]
    if u.get('requires'):
        entry['requires'] = u['requires']
    if u.get('slot'):
        entry['slot'] = u['slot']
    cab_models.VARIANT = {}
    return entry, changed, md


def fit_clear(m, u, p, kind, out_dir, fam, hers, made):
    """(V4) The first way (cab_models.variants) it can sit that cuts into nothing of hers, nor into another
    upgrade that can be on her with it: (variant, ''), or (None, why) when none does (no room for it on her:
    points.json "noRoom", which the game says)."""
    why_not = ''
    floor = None
    built = {}   # (the model for each spread, made once: a move only moves it)
    for v in cab_models.variants(u['id']):
        key = v.get('spread', 0)
        if key not in built:
            e0, _, md0 = place_of(m, u, p, kind, out_dir, False, fam, {'spread': key})
            built[key] = ([np.array(ts, float) for _, ts in md0.pieces], np.array(e0['pivot']))
        rel, piv0 = built[key]
        piv = piv0 + np.array(v.get('move', (0, 0, 0)))
        if u['id'] in cab_models.STANDS:
            # (It stands on her floor where it is: looking down from 0.6 m over its point, the highest of her
            # under its base, so it never sits inside her bed's frame under the boards.)
            if floor is None:
                floor = np.concatenate(list(hers.values()))
                c, h = np.array(p['at']), np.array(p['size']) / 2 + 0.6
                flo, fhi = floor.min(1), floor.max(1)
                floor = floor[(fhi[:, 0] > c[0] - h[0]) & (flo[:, 0] < c[0] + h[0]) & (fhi[:, 2] > c[2] - h[2]) & (flo[:, 2] < c[2] + h[2])]
            y = cab_models.floor_under(floor, piv[0], p['at'][1] + 0.6, piv[2], cab_models.STANDS[u['id']])
            if y is None:
                continue
            v = dict(v, move=(v['move'][0], round(y + 0.002 - piv0[1], 4), v['move'][2]))
            piv = piv0 + np.array(v['move'])
        pieces = [P + piv for P in rel]
        tris = np.concatenate(pieces)
        lo, hi = tris.reshape(-1, 3).min(0) - 0.01, tris.reshape(-1, 3).max(0) + 0.01
        bad = []
        for pid, ptris in hers.items():
            if pid == p['id']:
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
            return v, ''
        why_not = why_not or '; '.join(bad)
    return None, why_not


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--out', default=os.path.join(ROOT, 'Data', 'Vehicles'))
    ap.add_argument('--check', action='store_true', help='change nothing: fail if anything would change')
    ap.add_argument('--kind', help='only this kind (a new vehicle after its layout moved; the room check then sees only it)')
    a = ap.parse_args()
    book = json.load(open(os.path.join(ROOT, 'Data', 'VehicleUpgrades', 'upgrades.json')))
    tune = book['tuning']
    # (Upgrades at one point must keep to their own boxes on any kind that takes both: checked below, once
    # every kind's places are known.)
    takes = {}
    sims = {}
    simdir = os.path.join(ROOT, 'Data', 'Sim', 'Vehicles')
    for f in os.listdir(simdir):
        if f.endswith('.json') and not f.startswith('_'):
            sims[f[:-5]] = json.load(open(os.path.join(simdir, f)))
    cabs = json.load(open(os.path.join(ROOT, 'Data', 'Vehicles', 'cabs.json')))
    stale, clashes = [], []
    for kind in sorted(os.listdir(a.out)):
        f = os.path.join(a.out, kind, 'vehicle.json')
        if not os.path.isfile(f) or kind not in POINTS or (a.kind and kind != a.kind):
            continue
        was = open(f).read()
        m = json.loads(was)
        pts = points_of(m, a.out, cabs)
        has_engine = part(m, 'engine') is not None
        pf = os.path.join(a.out, kind, 'points.json')
        pwas = open(pf).read() if os.path.isfile(pf) else ''
        # Her upgrade places, made afresh: those that no longer fit go.
        m['parts'] = [p for p in m['parts'] if not p.get('upgrade')]
        notes = []
        models_changed = False
        hers = cab_models.her_parts(m, kind, a.out)
        made = []   # (upgrade, its triangles in her frame), for the V4 ones to keep clear of
        no_room = []
        for u in book['upgrades']:
            p, why = fits(u, kind, pts, has_engine, sims.get(kind))
            if not p:
                notes.append('%s: %s' % (u['id'], why))
                continue
            fam = next(f for f in book['families'] if f['id'] == u['family'])
            found = {}
            if u['id'] in CAB_MODELS:
                found, why_not = fit_clear(m, u, p, kind, a.out, fam, hers, made)
                if found is None:
                    if len(cab_models.variants(u['id'])) == 1:
                        clashes.append('%s on %s: %s' % (u['id'], kind, why_not))
                    else:
                        no_room.append(u['id'])
                        notes.append('%s: no room on her %s (%s)' % (u['id'], p['label'], why_not))
                    continue
            if u['id'] in CRANE_MODELS:
                crane_models.HERS, crane_models.MADE = hers, [(o, t) for o, t in made if not (u.get('slot') and o.get('slot') == u['slot'])]
                made_c = CRANE_MODELS[u['id']](m, u, p)
                e0, _ = place_from(m, u, p, kind, a.out, False, fam, made_c)
                why_not = crane_room(m, u, e0, made_c, hers, made)
                if why_not:
                    no_room.append(u['id'])
                    notes.append('%s: no room on her %s (%s)' % (u['id'], p['label'], why_not))
                    continue
            takes.setdefault(u['id'], set()).add(kind)
            entry, ch, md = place_of(m, u, p, kind, a.out, not a.check, fam, found)
            models_changed |= ch
            m['parts'].append(entry)
            if p['type'] != 'wheel':
                tris = np.concatenate([np.array(ts, float) for _, ts in md.pieces]) + np.array(entry['pivot'])
                if u['id'] in CRANE_MODELS and made_c.get('moving'):
                    tris = np.concatenate([tris] + crane_models.stowed(entry, made_c['moving']))
                made.append((u, tris))
            notes.append('%s on her %s' % (u['id'], p['label']))
        pdoc = {'kind': kind, 'source': 'Tools/vehicle_upgrades/upgrades.py', 'frame': m['frame'].split('.')[0] + '.',
                'allowanceKg': allowance(kind, m, sims, tune), 'points': pts}
        if no_room:
            pdoc['noRoom'] = no_room
        pjs = json.dumps(pdoc, indent=1) + '\n'
        m['upgradeAllowanceKg'] = allowance(kind, m, sims, tune)
        now = json.dumps(m, indent=1) + '\n'
        ids = {p['id'] for p in m['parts']} | {r['mesh'] for p in m['parts'] for r in p.get('onWheels', []) + p.get('moving', [])}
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
    crowded = check_room(book, lambda x, y: bool(takes.get(x, set()) & takes.get(y, set())))
    if crowded:
        sys.exit('vehicle upgrades: ' + '; '.join(crowded) + ' (give each its own offset in its point)')
    if clashes:
        sys.exit('vehicle upgrades cutting into what they sit by:\n  ' + '\n  '.join(clashes))
    if a.check and stale:
        sys.exit('vehicle upgrades not worked into: ' + ', '.join(stale) + ' (run Tools/vehicle_upgrades/upgrades.py)')


if __name__ == '__main__':
    main()
