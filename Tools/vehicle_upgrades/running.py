"""
Vehicle upgrades stage V1, wheels and running gear (Docs/VehicleUpgrades.md): the models, made by
Tools/vehicle_upgrades/upgrades.py for each kind that takes them, from her own parts.

Each model function takes (m, u, p) (her vehicle.json, the upgrade's row, the point it bolts to) and
gives a dict:
    model     the place's own Model (in the place's frame: its pivot at `pivot`)
    bolts     its fixings, in that frame
    on        the parts it hangs on (they come off after it)
    pivot     where its frame is on her (vehicle.json's frame); the point's place if not given
    wheels    for one that rides her wheels (tyres, chains, twin rears): [(wheel, Model)] for each wheel
              it is on, each made in that wheel's own frame (her wheel part's pivot: the hub). The first
              is the place's own model (pivot: that wheel's hub); the game draws a copy on each of the
              others (vehicle.json `onWheels`), and each turns, steers and rises with its wheel.
Surfaces are named as her own parts' (paint*, raw_steel, rubber, black_metal) and take their colours.
Nothing in one model shares a plane with another face, nor with her own parts' faces where they meet.
"""
import math

import numpy as np

Model = None   # (upgrades.py's, handed in when it loads this)

# The quads of a six-sided piece whose corners are numbered by bits (1: its far x, 2: its outer or
# upper side, 4: its far end), each corner order going round the face.
FACES = ((0, 2, 6, 4), (1, 3, 7, 5), (0, 1, 5, 4), (2, 3, 7, 6), (0, 1, 3, 2), (4, 5, 7, 6))
# (The faces of a ring's piece: 2 its inner side, 4 and 5 its ends.)
INNER, ENDS = 2, (4, 5)


def hexa(md, surface, c, skip=()):
    """A convex six-sided piece from its eight corners (numbered as FACES), its faces turned outward;
    `skip`: faces (by number in FACES) that are never seen, left out (inside her tyre, against the next piece)."""
    c = [np.array(v, float) for v in c]
    mid = sum(c) / 8.0
    tris = []
    for k, f in enumerate(FACES):
        if k in skip:
            continue
        q = [c[i] for i in f]
        for a, b, d in ((q[0], q[1], q[2]), (q[0], q[2], q[3])):
            if np.dot(np.cross(b - a, d - a), (a + b + d) / 3 - mid) < 0:
                b, d = d, b
            tris.append((tuple(a), tuple(b), tuple(d)))
    md.pieces.append((surface, tris))


def sector(md, surface, x0, x1, r0, r1, a0, a1, at=(0.0, 0.0, 0.0), axis='x', skip=()):
    """A piece of a ring: across x0..x1 along its axis, between radii r0 and r1, from angle a0 to a1
    (radians, from straight down, toward her front), about `at`. axis 'z': the ring turns about her
    length instead (a servo's drum)."""
    c = []
    for i in range(8):
        s = x1 if i & 1 else x0
        r = r1 if i & 2 else r0
        a = a1 if i & 4 else a0
        p, q = -r * math.cos(a), r * math.sin(a)
        c.append((at[0] + s, at[1] + p, at[2] + q) if axis == 'x' else (at[0] + q, at[1] + p, at[2] + s))
    hexa(md, surface, c, skip)


def ring(md, surface, x0, x1, r0, r1, n, at=(0.0, 0.0, 0.0), axis='x', inner=True):
    """A whole ring of n pieces (their ends against each other left out; its inner face too if not `inner`)."""
    for k in range(n):
        a = 2 * math.pi * k / n
        sector(md, surface, x0, x1, r0, r1, a, a + 2 * math.pi / n, at, axis, ENDS if inner else ENDS + (INNER,))


def part(m, pid):
    for p in m['parts']:
        if p['id'] == pid:
            return p
    return None


def box_of(p):
    return np.array(p['bounds']['min'], float), np.array(p['bounds']['max'], float)


def edit_value(u, path, op):
    for e in u.get('edits', []):
        if e['path'] == path and op in e:
            return e[op]
    return 0.0


def axles_of(m, u, p):
    """Her axles the upgrade's point stands for, first to last (its row's `axle`)."""
    axles = sorted((q for q in m['parts'] if q['id'].startswith('axle') and q['id'][4:].isdigit()), key=lambda q: int(q['id'][4:]))
    return {'all': axles, 'rears': axles[1:], 'rear': axles[-1:], 'front': axles[:1]}.get(u.get('axle', ''), axles[:1])


def wheels_on(m, u, p):
    """Her wheel parts on those axles, by their number."""
    ids = {a['id'] for a in axles_of(m, u, p)}
    ws = [q for q in m['parts'] if q.get('wheel') is not None and set(q.get('on', [])) & ids]
    return sorted(ws, key=lambda q: q['wheel'])


def tyre_size(m, w):
    """Her tyre's radius and half its tread's width, from her wheel's own model."""
    lo, hi = box_of(w)
    return (hi[1] - lo[1]) / 2, m.get('wheelWidth', hi[0] - lo[0]) / 2


def tread(style):
    """A tread laid over her own tyre, in a wheel's frame (axle along x, the hub at 0). Each piece's
    inner face is inside her tyre and left out."""
    def build(m, w, side):
        md = Model()
        R, hw = tyre_size(m, w)
        t = hw * 0.9
        if style == 'road':
            # Three smooth ribs round her tread, the grooves between them narrow.
            gap = 0.014
            wd = (2 * t - 2 * gap) / 3
            for k in range(3):
                x0 = -t + k * (wd + gap)
                ring(md, 'rubber', x0, x0 + wd, R - 0.02, R + 0.006, 32, inner=False)
        elif style == 'allTerrain':
            # Two rows of square blocks, staggered.
            n = 26
            for row, (x0, x1) in enumerate(((-t, -0.008), (0.008, t))):
                for k in range(n):
                    a = 2 * math.pi * (k + 0.5 * row) / n
                    sector(md, 'rubber', x0, x1, R - 0.02, R + 0.012, a, a + 0.6 * 2 * math.pi / n, skip=(INNER,))
        elif style == 'mud':
            # Big open lugs, each in two steps toward the middle (a chevron), left and right in turn. The
            # chevron's point faces the front on top of the tyre (the inner step ahead of the outer there: the
            # angle runs back over the top), on every wheel; it was the other way round until 20 Dec 2026.
            n = 16
            step = 2 * math.pi / n
            for k in range(n):
                for sgn, half in ((-1, 0.0), (1, 0.5)):
                    a = step * (k + half)
                    lo, hi = (0.03, t) if sgn > 0 else (-t, -0.03)
                    mid = (lo + hi) / 2
                    outer = (mid, hi) if sgn > 0 else (lo, mid)
                    inner = (lo, mid) if sgn > 0 else (mid, hi)
                    sector(md, 'rubber', inner[0], inner[1], R - 0.02, R + 0.026, a, a + 0.32 * step, skip=(INNER,))
                    sector(md, 'rubber', outer[0], outer[1], R - 0.02, R + 0.026, a + 0.18 * step, a + 0.5 * step, skip=(INNER,))
        elif style == 'chains':
            # Cross chains over the tread from side chains running round her tyre's walls.
            n = 10
            wall = hw + 0.004
            for k in range(n):
                a = 2 * math.pi * k / n
                sector(md, 'raw_steel', -wall - 0.012, wall + 0.012, R - 0.004, R + 0.012, a, a + 0.016 / R, skip=(INNER,))
            for sgn in (-1, 1):
                x0 = wall if sgn > 0 else -wall - 0.012
                ring(md, 'raw_steel', x0, x0 + 0.012, R - 0.07, R - 0.055, 24)
        return md, []
    return build


def twin(m, w, side):
    """A second wheel and tyre outside her own, on a spacer, its nuts on its outer face."""
    md = Model()
    R, hw = tyre_size(m, w)
    lo, hi = box_of(w)
    own = (hi[0] - lo[0]) / 2          # her wheel's half width, hub included
    W = 2 * hw
    xc = side * (own + 0.04 + W / 2)
    rim = 0.62 * R
    ring(md, 'rubber', xc - W / 2, xc + W / 2, rim, R, 28, inner=False)
    n = 18
    step = 2 * math.pi / n
    for k in range(n):
        a = step * k
        sector(md, 'rubber', xc - W * 0.45, xc - 0.01, R - 0.02, R + 0.014, a, a + 0.4 * step, skip=(INNER,))
        sector(md, 'rubber', xc + 0.01, xc + W * 0.45, R - 0.02, R + 0.014, a + 0.5 * step, a + 0.9 * step, skip=(INNER,))
    face = xc + side * W * 0.2
    disc = sorted((xc - side * W * 0.3, face))
    ring(md, 'paint', disc[0], disc[1], 0.02, rim + 0.012, 20, inner=False)
    sp = sorted((side * (own - 0.02), xc))
    ring(md, 'black_metal', sp[0], sp[1], 0.02, 0.2 * R, 12, inner=False)
    bolts = []
    nut = sorted((face, face + side * 0.02))
    for k in range(6):
        a = 2 * math.pi * k / 6
        y, z = -0.26 * R * math.cos(a), 0.26 * R * math.sin(a)
        hexa(md, 'raw_steel', [(nut[1] if i & 1 else nut[0], y + (0.012 if i & 2 else -0.012), z + (0.012 if i & 4 else -0.012)) for i in range(8)])
        bolts.append([round(face + side * 0.02, 4), round(y, 4), round(z, 4)])
    return md, bolts


def on_wheels(build):
    """An upgrade that rides her wheels: its model made for each, the place's own on the first."""
    def model(m, u, p):
        made = []
        for w in wheels_on(m, u, p):
            side = 1 if w['pivot'][0] > 0 else -1
            md, bolts = build(m, w, side)
            made.append((w, md, bolts, side))
        w0, md0, bolts, side = made[0]
        if not bolts:
            # Its fixings on the first wheel: a tyre's bead clamps, a chain's tensioner, on her outer side.
            R, hw = tyre_size(m, w0)
            bolts = [[round(side * (hw + 0.01), 4), round(-0.55 * R * math.cos(a), 4), round(0.55 * R * math.sin(a), 4)] for a in (0.6, 2.7, 4.8)]
        # (Not hung on her wheels: a wheel comes off with its tread or chains and goes back with them.)
        return {'model': md0, 'bolts': bolts, 'on': [], 'pivot': list(w0['pivot']),
                'wheels': [(w['wheel'], md) for w, md, _, _ in made]}
    return model


def springs_of(m, axle):
    """The springs her axle hangs on; where her register doesn't say (the Sixty's), those over it."""
    got = [s for s in (part(m, i) for i in axle.get('on', [])) if s]
    if got:
        return got
    lo, hi = box_of(axle)
    zc = (lo[2] + hi[2]) / 2
    return [s for s in m['parts'] if s['id'].startswith('spring') and s['bounds']['min'][2] <= zc <= s['bounds']['max'][2]]


def lift_blocks(m, u, p):
    """A steel block between each spring and her axle, as deep as the lift, with long U-bolts round
    both. The springs are drawn where they were; her axles hang the lift lower: the blocks fill it."""
    md = Model()
    lift = edit_value(u, 'suspension.lift', 'add') or 0.08
    piv = np.array(p['at'], float)
    bolts, on = [], []
    for axle in axles_of(m, u, p):
        for s in springs_of(m, axle):
            on.append(s['id'])
            lo, hi = box_of(s)
            x = s['pivot'][0]
            w = hi[0] - lo[0] - 0.006
            zc = (lo[2] + hi[2]) / 2
            y1 = lo[1] - 0.003
            y0 = y1 - lift + 0.006
            md.box('paint_frame', tuple(np.array((x - w / 2, y0, zc - 0.08)) - piv), tuple(np.array((x + w / 2, y1, zc + 0.08)) - piv))
            for dz in (-0.1, 0.1):
                for dx in (-(w / 2 + 0.014), w / 2 + 0.014):
                    md.box('raw_steel', tuple(np.array((x + dx - 0.007, y0 - 0.05, zc + dz - 0.007)) - piv), tuple(np.array((x + dx + 0.007, hi[1] + 0.025, zc + dz + 0.007)) - piv))
                    bolts.append([round(float(v), 4) for v in np.array((x + dx, hi[1] + 0.02, zc + dz)) - piv])
    return {'model': md, 'bolts': bolts, 'on': on}


def heavy_springs(m, u, p):
    """A four-leaf pack clamped on top of every spring she has, by two U-bolts and a plate each."""
    md = Model()
    piv = np.array(p['at'], float)
    bolts, on = [], []
    for axle in axles_of(m, u, p):
        for s in springs_of(m, axle):
            on.append(s['id'])
            lo, hi = box_of(s)
            x = s['pivot'][0]
            w = hi[0] - lo[0] - 0.006
            ln = hi[2] - lo[2]
            zc = (lo[2] + hi[2]) / 2
            y = hi[1] + 0.004
            for share in (0.7, 0.58, 0.46, 0.34):
                md.box('paint_frame', tuple(np.array((x - w / 2, y, zc - ln * share / 2)) - piv), tuple(np.array((x + w / 2, y + 0.013, zc + ln * share / 2)) - piv))
                y += 0.015
            top = y + 0.002
            md.box('paint_frame', tuple(np.array((x - w / 2 - 0.022, top, zc - 0.075)) - piv), tuple(np.array((x + w / 2 + 0.022, top + 0.012, zc + 0.075)) - piv))
            for dz in (-0.055, 0.055):
                for dx in (-(w / 2 + 0.012), w / 2 + 0.012):
                    md.box('raw_steel', tuple(np.array((x + dx - 0.007, lo[1] - 0.09, zc + dz - 0.007)) - piv), tuple(np.array((x + dx + 0.007, top + 0.03, zc + dz + 0.007)) - piv))
                    bolts.append([round(float(v), 4) for v in np.array((x + dx, top + 0.02, zc + dz)) - piv])
    return {'model': md, 'bolts': bolts, 'on': on}


def front_locker(m, u, p):
    """An air-worked locker in her front axle's differential: its actuator on the casing, its air line."""
    md = Model()
    piv = np.array(p['at'], float)
    axle = axles_of(m, u, p)[0]
    lo, hi = box_of(axle)
    ap = np.array(axle['pivot'], float)
    s = min(1.0, (hi[1] - lo[1]) / 0.5)
    x0, y0 = ap[0] + 0.1 * s, hi[1] + 0.004
    a0, a1 = np.array((x0, y0, ap[2] - 0.05 * s)), np.array((x0 + 0.1 * s, y0 + 0.07 * s, ap[2] + 0.05 * s))
    md.box('paint_frame', tuple(a0 - piv), tuple(a1 - piv))
    md.box('raw_steel', tuple(np.array((x0 + 0.04 * s, a1[1] + 0.002, ap[2] - 0.006)) - piv), tuple(np.array((x0 + 0.052 * s, a1[1] + 0.2 * s, ap[2] + 0.006)) - piv))
    bolts = [[round(float(v), 4) for v in np.array((bx, a1[1], bz)) - piv] for bx in (a0[0] + 0.012, a1[0] - 0.012) for bz in (a0[2] + 0.012, a1[2] - 0.012)]
    return {'model': md, 'bolts': bolts, 'on': [axle['id']]}


def in_its_box(pieces, bolts_at, on_gearbox):
    """A unit drawn about its own box's middle (the upgrade's offset in its point: V2's room rule keeps
    each upgrade at a point to its own box, so nothing draws through anything else on her)."""
    def model(m, u, p):
        md = Model()
        o = np.array(u.get('offset') or (0, 0, 0), float)
        for surface, lo, hi in pieces:
            md.box(surface, tuple(np.array(lo) + o), tuple(np.array(hi) + o))
        bolts = [[round(float(v), 4) for v in np.array(b) + o] for b in bolts_at]
        return {'model': md, 'bolts': bolts, 'on': ['gearbox'] if on_gearbox and part(m, 'gearbox') else []}
    return model


def corners(x, y, z):
    return [(sx * x, y, sz * z) for sx in (-1, 1) for sz in (-1, 1)]


# A crawler box: a reduction case bolted under her gearbox, its flange on top and its shift rod.
crawler_box = in_its_box([
    ('paint_engine', (-0.09, -0.12, -0.14), (0.09, 0.08, 0.14)),
    ('black_metal', (-0.1, 0.08, -0.15), (0.1, 0.1, 0.15)),
    ('raw_steel', (-0.012, -0.02, 0.14), (0.012, 0.012, 0.15)),
    ('raw_steel', (0.05, 0.1, -0.12), (0.07, 0.13, -0.08)),
], corners(0.085, 0.1, 0.135), True)

# An overdrive: a smaller case behind her gearbox with its switching solenoid on the side.
overdrive = in_its_box([
    ('paint_engine', (-0.08, -0.11, -0.13), (0.08, 0.06, 0.13)),
    ('black_metal', (-0.1, 0.06, -0.15), (0.1, 0.08, 0.15)),
    ('black_metal', (0.08, -0.07, -0.06), (0.1, -0.01, 0.06)),
    ('raw_steel', (-0.012, -0.03, 0.13), (0.012, 0.0, 0.15)),
], corners(0.085, 0.08, 0.135), True)

# An exhaust brake: a butterfly valve in her tailpipe's run, its air can and its hanger.
exhaust_brake = in_its_box([
    ('raw_steel', (-0.04, -0.04, -0.2), (0.04, 0.04, 0.2)),
    ('paint_engine', (-0.07, -0.07, -0.07), (0.07, 0.07, 0.07)),
    ('black_metal', (0.07, -0.03, -0.04), (0.12, 0.07, 0.04)),
    ('raw_steel', (-0.05, 0.07, -0.05), (0.05, 0.1, 0.05)),
], corners(0.035, 0.1, 0.035), False)


def brake_servo(m, u, p):
    """A vacuum servo in her engine bay: its drum, the master cylinder stub on its face, its bracket."""
    md = Model()
    o = np.array(u.get('offset') or (0, 0, 0), float)
    r = 0.088
    ring(md, 'paint_engine', -0.035, 0.025, 0.01, r, 16, at=tuple(o), axis='z', inner=False)
    md.box('raw_steel', tuple(o + (-0.03, -0.03, 0.025)), tuple(o + (0.03, 0.03, 0.045)))
    md.box('black_metal', tuple(o + (-r, -0.1, -0.045)), tuple(o + (r, -0.09, -0.035)))
    bolts = [[round(float(v), 4) for v in o + (sx * (r - 0.02), -0.09, -0.04)] for sx in (-1, 1)]
    return {'model': md, 'bolts': bolts, 'on': []}


def wide_tracks(m, u, p):
    """(V5) Wide tracks: a steel extension bolted to the outer end of every track plate, widening her
    tracks by its width each side. The model is one plate's extension, in that plate's own frame (glTF:
    the plate's x across her track, +x out on her left; its -y the ground side, as her plates are laid):
    the game draws a copy on every plate (vehicle.json `onPlates`), the right track's turned round. Its
    bolts are where her left track's lower run plates stand at rest."""
    plates = next(q for q in m['parts'] if q['id'] == 'trackPlate')
    edge = plates['bounds']['max'][0]           # (the plate's outer end, 0.305 m)
    lo_y = plates['bounds']['min'][1]           # (its ground side)
    half = plates['bounds']['max'][2] - 0.007   # (a little short of its fore and aft ends)
    out = u['size'][0]                           # (how far it reaches out: the track's widening each side)
    md = Model()
    x0, x1 = edge + 0.004, edge + out
    # The shoe: as thick as her plate's ground side, a grouser across it, a bracket over the plate's end.
    md.box('raw_steel', (x0, lo_y + 0.004, -half), (x1, lo_y + 0.034, half))
    md.box('raw_steel', (x0 + 0.01, lo_y - 0.022, -0.018), (x1 - 0.01, lo_y + 0.002, 0.018))
    md.box('paint', (x0, lo_y + 0.036, -half + 0.012), (x0 + 0.08, lo_y + 0.082, half - 0.012))
    # Its bolts: four, through the brackets of the left lower run's plates nearest her middle.
    ms = sorted((q for q in plates['instances']['matrices'] if q[12] > 0 and q[13] < 0.3), key=lambda q: abs(q[14]))[:4]
    bolts = []
    for q in ms:
        M = np.array(q, float).reshape(4, 4).T   # (glTF column-major)
        w = M @ np.array((x0 + 0.04, lo_y + 0.082, 0.0, 1.0))
        bolts.append([round(float(v - a), 4) + 0.0 for v, a in zip(w[:3], p['at'])])
    # (Where its copies lie at rest, both tracks: the right's turned round about the plate's y.)
    pts = np.array([v for _, ts in md.pieces for t in ts for v in t], float)
    seen = []
    for q in plates['instances']['matrices']:
        M = np.array(q, float).reshape(4, 4).T
        local = pts if q[12] > 0 else pts * np.array((-1.0, 1.0, -1.0))
        seen.append((M[:3, :3] @ local.T).T + M[:3, 3])
    seen = np.concatenate(seen)
    return {'model': md, 'bolts': bolts, 'on': [], 'onPlates': True, 'bounds': (seen.min(0), seen.max(0))}


MODELS = {
    'wideTracks': wide_tracks,
    'roadTyres': on_wheels(tread('road')),
    'allTerrainTyres': on_wheels(tread('allTerrain')),
    'mudTyres': on_wheels(tread('mud')),
    'tyreChains': on_wheels(tread('chains')),
    'twinRears': on_wheels(twin),
    'frontLocker': front_locker,
    'crawlerBox': crawler_box,
    'overdrive': overdrive,
    'liftBlocks': lift_blocks,
    'heavySprings': heavy_springs,
    'brakeServo': brake_servo,
    'exhaustBrake': exhaust_brake,
}
