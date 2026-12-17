#!/usr/bin/env python3
"""Move a new vehicle off its stand-in donor's layout onto its own (Docs/NewVehicles.md N3a).

A kind made by new_vehicle.py --like <donor> has the donor's size and shape: every part's pivot, box and
fixings, its levers, wheels and seats, the cab's controls, the engine's work points, its oil leaks and
drains, the driving sim's axles and body. Its own layout (Data/Vehicles/<kind>/layout.json) says how
each of those moves: groups of parts, each with a map (an anchor, a scale per axis or a piecewise map),
and region boxes for points that belong to no one part. This rewrites every one of those places, and
writes a plan (Data/Vehicles/<kind>/layout_plan.json) that relayout_meshes.py (in Blender) uses to move
each part's mesh the same way, so the truck stays whole while its own model is built over it.

    python3 Tools/vehicles/kit/relayout.py gunner            apply (once: layout.json records it)
    python3 Tools/vehicles/kit/relayout.py gunner --dry      print where the main places go

Then: Blender relayout_meshes.py, finish_vehicle.py, part_collision.py, upgrades.py, bake_wear.py,
check_rebuild.py --lock (the kind's own lock: its old one was the donor's), the manual, SimTest.
Frames: vehicle files are glTF (x its left, y up, z forward); the sim's files face -z with x to its right
(a point (x, y, z) there is (-x, y, -z) here).
"""
import argparse
import json
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))


def rd(path):
    with open(os.path.join(ROOT, path), encoding='utf-8') as f:
        return json.load(f)


def wr(path, data, indent=1):
    with open(os.path.join(ROOT, path), 'w', encoding='utf-8') as f:
        json.dump(data, f, indent=indent, ensure_ascii=False)
        f.write('\n')


def r4(v):
    return round(float(v), 4)


def piece(pairs, v):
    """A piecewise-linear map of [old, new] pairs, extended past its ends with the end slopes."""
    if v <= pairs[0][0]:
        (a0, b0), (a1, b1) = pairs[0], pairs[1]
    elif v >= pairs[-1][0]:
        (a0, b0), (a1, b1) = pairs[-2], pairs[-1]
    else:
        for (a0, b0), (a1, b1) in zip(pairs, pairs[1:]):
            if a0 <= v <= a1:
                break
    return b0 + (b1 - b0) * (v - a0) / (a1 - a0)


class Layout:
    def __init__(self, kind):
        self.kind = kind
        self.path = 'Data/Vehicles/%s/layout.json' % kind
        self.L = rd(self.path)
        self.of_part = {}
        self.rigid = set(self.L.get('rigid', []))
        self.rigid_scale = self.L.get('rigidScale', {})
        for g, G in self.L['groups'].items():
            for p in G.get('parts', []):
                self.of_part[p] = g

    def region(self, p):
        for R in self.L['regions']:
            q = [abs(p[0]) if R.get('mirror') else p[0], p[1], p[2]]
            if all(R['min'][i] <= q[i] <= R['max'][i] for i in range(3)):
                return R['group']
        return self.L['default']

    def group(self, part=None, p=None):
        if part is not None and part in self.of_part:
            return self.of_part[part]
        return self.region(p)

    def map(self, p, group):
        G = self.L['groups'][group]
        f, t, s = G['from'], G['to'], G['scale']
        out = [t[i] + s[i] * (p[i] - f[i]) for i in range(3)]
        if 'xPiece' in G:
            out[0] = (1 if p[0] >= 0 else -1) * piece(G['xPiece'], abs(p[0]))
        if 'yPiece' in G:
            out[1] = piece(G['yPiece'], p[1])
        if 'zPiece' in G:
            out[2] = piece(G['zPiece'], p[2])
        return out

    def at(self, p, part=None):
        """Where a point goes: by its part's group, else by its region."""
        return self.map(p, self.group(part, p))

    def box(self, mn, mx, group):
        cs = [self.map([x, y, z], group) for x in (mn[0], mx[0]) for y in (mn[1], mx[1]) for z in (mn[2], mx[2])]
        return [r4(min(c[i] for c in cs)) for i in range(3)], [r4(max(c[i] for c in cs)) for i in range(3)]


def ue(p):
    return [round(p[2] * 100, 2), round(-p[0] * 100, 2), round(p[1] * 100, 2)]


def sim_to_gl(p):
    return [-p[0], p[1], -p[2]]


def move_part(L, P, plan):
    pid = P['id']
    g = L.group(pid, P['pivot'])
    old = list(P['pivot'])
    new = [r4(v) for v in L.map(old, g)]

    def rel(v):
        a = L.map([old[i] + v[i] for i in range(3)], g)
        return [r4(a[i] - new[i]) for i in range(3)]

    P['pivot'] = new
    P['pivotUE'] = ue(new)
    if pid in L.rigid:
        # (A rigid part, layout.json `rigid`: mirrors, wipers, lamps. It moves whole with its pivot and keeps its
        # shape, so its box shifts and its bolts, grip and eye, which are about its pivot, stay as they are.)
        # (`rigidScale` shrinks one evenly about its pivot: a wiper to its smaller screen.)
        k = L.rigid_scale.get(pid, 1.0)

        def mv(v):
            return [r4(new[i] + k * (v[i] - old[i])) for i in range(3)]
        for key in ('bounds', 'wholeBounds'):
            if key in P:
                P[key] = {m: mv(P[key][m]) for m in ('min', 'max')}
        if k != 1.0:
            if 'bolts' in P:
                P['bolts'] = [[r4(k * x) for x in b] for b in P['bolts']]
            for key in ('grip', 'eye'):
                if key in P and any(P[key]):
                    P[key] = [r4(k * x) for x in P[key]]
        for m in P.get('moving', []):
            m['pivot'] = mv(m['pivot'])
            if 'pivotUE' in m:
                m['pivotUE'] = ue(m['pivot'])
        for key in ('beams', 'gauges', 'controls'):
            for b in P.get(key, []):
                b['at'] = mv(b['at'])
        plan[pid] = {'group': g, 'from': old, 'to': new, 'rigid': True, 'scale': k}
        return
    for key in ('bounds', 'wholeBounds'):
        if key in P:
            mn, mx = L.box(P[key]['min'], P[key]['max'], g)
            P[key] = {'min': mn, 'max': mx}
    if 'bolts' in P:
        P['bolts'] = [rel(b) for b in P['bolts']]
    for key in ('grip', 'eye'):
        if key in P and any(P[key]):
            P[key] = rel(P[key])
    for m in P.get('moving', []):
        m['pivot'] = [r4(v) for v in L.map(m['pivot'], g)]
        if 'pivotUE' in m:
            m['pivotUE'] = ue(m['pivot'])
    for key in ('beams', 'gauges', 'controls'):
        for b in P.get(key, []):
            b['at'] = [r4(v) for v in L.map(b['at'], g)]
    whole = pid in ('fixed', 'fixtures', 'shell')
    plan[pid] = {'group': None if whole else g, 'from': old, 'to': new}


def relayout(kind, dry=False):
    L = Layout(kind)
    if L.L.get('applied') and not dry:
        sys.exit('relayout: %s already moved onto its own layout (layout.json "applied")' % kind)
    plan = {}
    # ---- the parts and levers (vehicle.json) ----
    vp = 'Data/Vehicles/%s/vehicle.json' % kind
    V = rd(vp)
    for P in V['parts']:
        if P['id'].startswith('upg_'):
            continue   # (upgrades.py writes them again from the moved parts)
        move_part(L, P, plan)
    # (A lever goes with the cab, or with its own group in layout.json `leverGroups`: the Gunner's floor levers
    # stand on its engine cover, between the seats.)
    lever_group = lambda lid: L.L.get('leverGroups', {}).get(lid, 'cab')   # noqa: E731
    for Lv in V.get('levers', []):
        old = list(Lv['pivot'])
        g = lever_group(Lv['id'])
        Lv['pivot'] = [r4(v) for v in L.map(old, g)]
        Lv['pivotUE'] = ue(Lv['pivot'])
        mn, mx = L.box(Lv['bounds']['min'], Lv['bounds']['max'], g)
        Lv['bounds'] = {'min': mn, 'max': mx}
        plan['lever:' + Lv['id']] = {'group': g, 'from': old, 'to': Lv['pivot'], 'file': Lv.get('file')}
    byid = {P['id']: P for P in V['parts']}
    V['wheels'] = [[r4(byid['wheel%d' % i]['pivot'][0]), r4(L.at([0, y, 0], 'wheel%d' % i)[1]), r4(byid['wheel%d' % i]['pivot'][2])]
                   for i, (_, y, _) in enumerate(V['wheels'])]
    V['wheelRadius'] = L.L['wheels']['radius']
    V['wheelWidth'] = L.L['wheels']['width']

    # ---- the driving sim (its frame faces -z) ----
    sp = 'Data/Sim/Vehicles/%s.json' % kind
    S = rd(sp)
    fa, ra = byid['wheel0']['pivot'], byid['wheel2']['pivot']
    S['axles']['front'] = {'z': r4(-fa[2]), 'halfTrack': r4(abs(fa[0]))}
    S['axles']['rear'] = {'z': r4(-ra[2]), 'halfTrack': r4(abs(ra[0]))}
    S['wheel']['radius'] = L.L['wheels']['radius']
    S['wheel']['width'] = L.L['wheels']['width']

    def sim_pt(p):
        return [r4(v) for v in sim_to_gl(L.at(sim_to_gl(p)))]

    def sim_pt_in(p, g):
        return [r4(v) for v in sim_to_gl(L.map(sim_to_gl(p), g))]

    S['com'] = sim_pt_in(S['com'], 'chassis')
    cz = lambda z: r4(-L.map([0, 0, -z], 'chassis')[2])   # noqa: E731  (a sim z along the chassis)
    sx, sy = L.L['groups']['chassis']['scale'][0], L.L['groups']['chassis']['scale'][1]
    B = S.get('body') or {}
    if 'rub' in B:
        R = B['rub']
        R['ends'] = [cz(z) for z in R['ends']]
        for k in ('half', 'sides'):
            R[k] = r4(R[k] * sx)
        R['length'] = r4(R['length'] * 1.2825 / 1.95)
        R['y'] = r4(R['y'] * sy)
        R['mid'] = cz(R.get('mid', 0))
    if 'posts' in B:
        B['posts'] = [cz(z) for z in B['posts']]
        B['postRadius'] = r4(B['postRadius'] * sx)
    if 'footVR' in B:
        B['footVR'] = [cz(z) for z in B['footVR']]
    if 'footEngine' in B:
        B['footEngine']['z'] = [r4(-L.map([0, 1.2, -z], 'engine')[2]) for z in B['footEngine']['z']]
        B['footEngine']['r'] = r4(B['footEngine']['r'] * 0.8)
    if 'footRadius' in B:
        B['footRadius'] = r4(B['footRadius'] * sx)
    if 'points' in B:
        B['points'] = [sim_pt(p) for p in B['points']]
    for k, p in list((S.get('towPoints') or {}).items()):
        S['towPoints'][k] = sim_pt(p)
    for w in ('winch', 'rearWinch'):
        if S.get(w):
            for k in ('fairlead', 'hookRest'):
                if k in S[w]:
                    S[w][k] = sim_pt(S[w][k])
    if S.get('intake'):
        S['intake'] = sim_pt_in(S['intake'], 'engine')
    if S.get('snorkel') and 'head' in S['snorkel']:
        S['snorkel']['head'] = sim_pt_in(S['snorkel']['head'], 'cab')
    if S.get('loadFloor'):
        F = S['loadFloor']
        bz = lambda z: r4(-L.map([0, 1.5, -z], 'bed')[2])   # noqa: E731
        F['x'] = r4(F['x'] * L.L['groups']['bed']['scale'][0])
        F['z'] = sorted(bz(z) for z in F['z'])
        F['y'] = r4(L.map([0, F['y'], -1.5], 'bed')[1])
        for fx in F.get('fixed', []):
            fx['x'] = [r4(x * L.L['groups']['bed']['scale'][0]) for x in fx['x']]
            fx['z'] = sorted(bz(z) for z in fx['z'])
    if S.get('roofLoad'):
        F = S['roofLoad']
        F['x'] = r4(F['x'] * 0.79)
        F['z'] = sorted(r4(-L.map([0, 2.6, -z], 'cab')[2]) for z in F['z'])
        F['y'] = r4(L.map([0, F['y'], 0.6], 'cab')[1])
    if S.get('water'):
        W = S['water']
        for k in ('exhaust', 'float', 'bottom', 'top'):
            if k in W:
                W[k] = r4(W[k] * sy)

    # ---- the cab (cabs.json, sim frame), its seats (cm, by the cab's height scale), light and CB set ----
    C = rd('Data/Vehicles/cabs.json')
    Cg = C[kind] if kind in C else C['kinds'][kind]
    cab = lambda p: sim_pt_in(p, 'cab')   # noqa: E731
    eye0 = list(Cg['eye'])
    Ycab = lambda y: L.map([0.5, y, -eye0[2]], 'cab')[1]   # noqa: E731  (a height in the cab, by the driver)
    for k in ('eye', 'passengerEye'):
        Cg[k] = cab(Cg[k])
    st = Cg['steering']
    st['centre'] = cab(st['centre'])
    st['radius'] = r4(st['radius'] * L.L['groups']['cab'].get('wheelScale', 1.0))
    d = cab([0, Cg['dash']['y'], Cg['dash']['z']])
    Cg['dash']['y'], Cg['dash']['z'] = d[1], d[2]
    # (The dash's face leans back by its tilt: along it z changes tan(tilt) as fast as y, so a stretch of the
    # cab's height (and length) leans it by as much, the dials' places in works.json too.)
    Sc = L.L['groups']['cab']['scale']
    d0 = rd('Data/Vehicles/cabs.json')
    d0 = (d0[kind] if kind in d0 else d0['kinds'][kind])['dash']['y']
    sy_dash = (Ycab(d0 + 0.01) - Ycab(d0 - 0.01)) / 0.02
    lean = lambda t: r4(math.atan(Sc[2] / sy_dash * math.tan(t)))   # noqa: E731
    Cg['dash']['tilt'] = lean(Cg['dash']['tilt'])
    for c in Cg['controls']:
        c['at'] = sim_pt_in(c['at'], lever_group(c['id']))
    seats_txt = open(os.path.join(ROOT, 'Data/Avatar/seats.json'), encoding='utf-8').read()
    # (Floors and cushions are cm under the eye and scale with the cab's height; "eyeUp" is the eye's own
    # raise for the player's size, which doesn't.)
    eye_up = seats_txt.find('"eyeUp"')
    eye_end = seats_txt.find('}', eye_up) if eye_up >= 0 else -1
    up = re.search(r'"%s":\s*([0-9.]+)' % kind, seats_txt[eye_up:eye_end]) if eye_up >= 0 else None
    eye_r = eye0[1] + (float(up.group(1)) / 100 if up else 0.0)       # (the raised eye, before the move)

    def under(m):     # (cm under the raised eye, through the cab's height map: it needn't be one scale)
        if eye_up <= m.start() <= eye_end:
            return m.group(0)
        v = float(m.group(2)) / 100
        return m.group(1) + str(round((Ycab(eye_r) - Ycab(eye_r - v)) * 100, 1))
    seats_txt = re.sub(r'("%s":\s*)([0-9.]+)' % kind, under, seats_txt)
    CL = rd('Data/Vehicles/cab_lights.json')
    CLg = CL[kind] if kind in CL else CL['kinds'][kind]
    CLg['at'] = cab(CLg['at'])
    CLg['face'] = r4(cab([0, CLg['face'], 0])[1])
    CS = rd('Data/Radio/cab_sets.json')
    CSg = CS[kind] if kind in CS else CS['kinds'][kind]
    CSg['mount'] = cab(CSg['mount'])

    # ---- the engine's work points, drains, oil leaks (sim frame) and its split parts (glTF) ----
    eng = lambda p: sim_pt_in(p, 'engine')   # noqa: E731
    Wk = rd('Data/Fix/works.json')
    Wg = Wk[kind]
    for k, p in Wg['engine'].items():
        Wg['engine'][k] = eng(p) if k != 'radiatorCap' else sim_pt_in(p, 'front')
    if 'filler' in Wg:
        Wg['filler'] = sim_pt(Wg['filler'])
    if 'locker' in Wg:
        # (The battery locker keeps its size, two batteries don't shrink: its middle moves, its outboard face
        # (the door) goes to where the body's side now is.)
        K = Wg['locker']
        size = [K['x1'] - K['x0'], K['y1'] - K['y0'], K['z1'] - K['z0']]
        out = 'x1' if abs(K['x1']) >= abs(K['x0']) else 'x0'
        mid = sim_pt([(K['x0'] + K['x1']) / 2, (K['y0'] + K['y1']) / 2, (K['z0'] + K['z1']) / 2])
        face = sim_pt([K[out], (K['y0'] + K['y1']) / 2, (K['z0'] + K['z1']) / 2])[0]
        x0, x1 = (face - size[0], face) if out == 'x1' else (face, face + size[0])
        K.update({'x0': r4(x0), 'x1': r4(x1), 'y0': r4(mid[1] - size[1] / 2), 'y1': r4(mid[1] + size[1] / 2),
                  'z0': r4(mid[2] - size[2] / 2), 'z1': r4(mid[2] + size[2] / 2)})
    if 'exhaust' in Wg:
        Wg['exhaust'] = sim_pt(Wg['exhaust'])
    if 'dash' in Wg:
        # (The dials stay the same distance apart, as the dash panel they sit in keeps its size: they move by
        # where their middle goes.)
        pts = {k: p for k, p in Wg['dash'].items() if isinstance(p, list)}
        if pts and not L.L.get('dashRigid', True):
            for k, p in pts.items():
                Wg['dash'][k] = cab(p)
        elif pts:
            mid = [sum(p[i] for p in pts.values()) / len(pts) for i in range(3)]
            to = cab(mid)
            for k, p in pts.items():
                Wg['dash'][k] = [r4(p[i] + to[i] - mid[i]) for i in range(3)]
        if 'tilt' in Wg['dash']:
            Wg['dash']['tilt'] = lean(Wg['dash']['tilt'])
    if 'winchBox' in Wg:
        Wg['winchBox']['at'] = sim_pt(Wg['winchBox']['at'])
    Dr = rd('Data/Fix/drains.json')
    Dg = Dr[kind] if kind in Dr else Dr['kinds'][kind]
    for k, p in Dg.items():
        Dg[k] = eng(p) if k == 'sumpPlug' else sim_pt_in(p, 'front')
    Oi = rd('Data/Leaks/oil_sources.json')
    Og = Oi[kind] if kind in Oi else Oi['kinds'][kind]
    for k, (a, b) in Og['boxes'].items():
        A, Bx = eng(a), eng(b)
        Og['boxes'][k] = [[min(A[i], Bx[i]) for i in range(3)], [max(A[i], Bx[i]) for i in range(3)]]
    for k, lk in Og['leaks'].items():
        if 'at' in lk:
            lk['at'] = eng(lk['at'])
        if 'runs' in lk:
            lk['runs'] = [eng(p) for p in lk['runs']]
        if 'y' in lk:
            lk['y'] = r4(eng([0, lk['y'], -2.15])[1])
    Wa = rd('Data/Sim/Vehicles/_water.json')
    Wag = Wa[kind] if kind in Wa else Wa['kinds'][kind]
    if 'filler' in Wag:
        Wag['filler'] = sim_pt(Wag['filler'])
    EP = rd('Data/Vehicles/engine_parts.json')
    EPg = EP[kind] if kind in EP else EP['kinds'][kind]
    for e in EPg:
        g = L.group(e['id'], e['pivot'])
        e['pivot'] = [r4(v) for v in L.map(e['pivot'], g)]
        mn, mx = L.box(e['bounds']['min'], e['bounds']['max'], g)
        e['bounds'] = {'min': mn, 'max': mx}

    if dry:
        for k in ('wheel0', 'wheel2', 'engine', 'doorL', 'grille', 'bonnetTop', 'tailgate', 'gearbox'):
            print('%-10s %s' % (k, plan[k]['to']))
        print('eye', Cg['eye'], 'steering', st['centre'], 'com', S['com'])
        return
    wr(vp, V)
    wr(sp, S)
    for path, data in (('Data/Vehicles/cabs.json', C), ('Data/Vehicles/cab_lights.json', CL), ('Data/Radio/cab_sets.json', CS),
                       ('Data/Fix/works.json', Wk), ('Data/Fix/drains.json', Dr), ('Data/Leaks/oil_sources.json', Oi),
                       ('Data/Sim/Vehicles/_water.json', Wa), ('Data/Vehicles/engine_parts.json', EP)):
        keep_format(path, data)
    with open(os.path.join(ROOT, 'Data/Avatar/seats.json'), 'w', encoding='utf-8') as f:
        f.write(seats_txt)
    wr('Data/Vehicles/%s/layout_plan.json' % kind, {'kind': kind, 'layout': L.path, 'parts': plan})
    L.L['applied'] = True
    wr(L.path, L.L)
    print('relayout: %s moved onto its own layout; now relayout_meshes.py in Blender' % kind)


def keep_format(path, data):
    """Write a shared file back in the indent it came in (so only the kind's own lines change)."""
    txt = open(os.path.join(ROOT, path), encoding='utf-8').read()
    m = re.match(r'[\[{]\n( +)', txt)
    indent = len(m.group(1)) if m else None
    with open(os.path.join(ROOT, path), 'w', encoding='utf-8') as f:
        json.dump(data, f, indent=indent, ensure_ascii=False)
        f.write('\n')


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('kind')
    ap.add_argument('--dry', action='store_true')
    a = ap.parse_args()
    relayout(a.kind, a.dry)
