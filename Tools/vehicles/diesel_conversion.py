#!/usr/bin/env python3
"""
The Scout's diesel conversion as parts (Docs/DieselConversion.md; the person, 2026-11-30: yes to a
petrol-to-diesel conversion of the Scout as a job in the game).

    python3 Tools/vehicles/diesel_conversion.py [--out Data/Vehicles] [--check]

For each kind whose tuning (Data/Sim/Vehicles/<kind>.json) has "engines" (another engine her bay takes:
the Scout's `engineDiesel`), it writes into her vehicle.json and parts/:

  * the engine itself: her own engine's block with the diesel's injectors and their pipes along its head
    and a fuel rail, in a darker grey (parts/engineDiesel.glb). It bolts in `instead` of her `engine`, is
    her `engine` to the truck sim (`as`), and is an add-on: not on her as she comes;
  * what only that fuel's engine takes, each an add-on hanging on it or on any engine, in instead of her
    petrol part in the same place: an in-line injection pump where her carburettor sits (parts/injection.glb),
    a glow plug in each cylinder where her spark plugs go (parts/glow<n>.glb, Tools/vehicles/plugs.py's
    model), and the diesel lift pump and fuel filter (parts/fuelPumpDiesel.glb, fuelFilterDiesel.glb: her
    petrol ones' shapes, larger, the filter with its sediment bowl);
  * `fuel` on her own petrol parts (engine, carburettor, lift pump, filter): Sim/Workshop/PartsRegister
    lets a part on only with an engine of its fuel in her (Tools/vehicles/plugs.py marks her plugs).

Entries go after her own parts, before her vehicle upgrades (the parts book numbers her parts in their order, so hers keep
their numbers). Pure Python (no Blender). Running it twice changes nothing; --check says whether every
kind is as this would write it (SimTest's CI runs it). Tools/vehicles/ue_import_vehicles.py imports the
meshes with the rest of her parts.

Frames: vehicle.json's (glTF: metres, y up, x her left, z forward); pivotUE as every part's: (z, -x, y) cm.
"""
import argparse, json, math, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
import plugs  # noqa: E402  (its turned shapes, glow plug and plug seats)

STEEL = {"tag": "raw_steel", "finish": "cat_raw_steel", "paintable": False, "color": [0.55, 0.56, 0.57], "metallic": 1, "roughness": 0.4}
# A diesel's paint: a darker, bluer grey than the petrol four's green, so the two are told apart at a glance.
DIESEL_PAINT = [0.072, 0.082, 0.098]

# Her petrol parts and what goes in instead of each on the diesel (id, label, file stem, scale of her
# shape: x, y, z).
PETROL = ['engine', 'carburettor', 'fuelPump', 'fuelFilter']
FUEL_SWAPS = [
    ('fuelPump', 'fuelPumpDiesel', 'Diesel lift pump', (1.15, 1.15, 1.15)),
    ('fuelFilter', 'fuelFilterDiesel', 'Diesel fuel filter', (1.1, 1.35, 1.1)),
]


def r4(v):
    return [round(x, 4) for x in v]


# ---- glTF in and out -----------------------------------------------------------------------------
def read_glb(path):
    """Its primitives as lists: [(material json, {attr: [tuples]}, [indices])], and its materials."""
    data = open(path, 'rb').read()
    n = struct.unpack('<I', data[12:16])[0]
    j = json.loads(data[20:20 + n])
    blob = data[20 + n + 8:]
    out = []
    for mesh in j['meshes']:
        for p in mesh['primitives']:
            attrs = {}
            for k, ai in p['attributes'].items():
                acc = j['accessors'][ai]
                bv = j['bufferViews'][acc['bufferView']]
                size = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}[acc['type']]
                fmt = {5126: 'f', 5125: 'I', 5123: 'H', 5121: 'B'}[acc['componentType']]
                step = struct.calcsize('<' + fmt) * size
                off = bv.get('byteOffset', 0) + acc.get('byteOffset', 0)
                attrs[k] = [struct.unpack_from('<%d%s' % (size, fmt), blob, off + i * step) for i in range(acc['count'])]
            acc = j['accessors'][p['indices']]
            bv = j['bufferViews'][acc['bufferView']]
            fmt = {5125: 'I', 5123: 'H', 5121: 'B'}[acc['componentType']]
            off = bv.get('byteOffset', 0) + acc.get('byteOffset', 0)
            idx = list(struct.unpack_from('<%d%s' % (acc['count'], fmt), blob, off))
            out.append((j['materials'][p['material']], attrs, idx))
    return out


def from_mesh(m, mat):
    """One of plugs.py's Meshes as a primitive (UV2 and UV3 zero, white vertex colour, as the exporter's)."""
    attrs = {'POSITION': [tuple(p) for p in m.p], 'NORMAL': [tuple(n) for n in m.n], 'TEXCOORD_0': [tuple(u) for u in m.uv],
             'TEXCOORD_1': [(0.0, 0.0)] * len(m.p), 'TEXCOORD_2': [(0.0, 0.0)] * len(m.p), 'COLOR_0': [(1.0, 1.0, 1.0)] * len(m.p)}
    return (mat, attrs, list(m.i))


def material(surf):
    return {'name': surf['tag'], 'pbrMetallicRoughness': {'baseColorFactor': list(surf['color']) + [1], 'metallicFactor': surf['metallic'], 'roughnessFactor': surf['roughness']}}


def merged(prims):
    """Primitives of one material put together (one primitive a surface, as the exporter has them)."""
    by = {}
    order = []
    for mat, attrs, idx in prims:
        k = mat['name']
        if k not in by:
            by[k] = [mat, {a: list(v) for a, v in attrs.items()}, list(idx)]
            order.append(k)
            continue
        have = by[k]
        base = len(have[1]['POSITION'])
        for a in have[1]:
            have[1][a] += attrs.get(a, [have[1][a][0]] * len(attrs['POSITION']))
        have[2] += [i + base for i in idx]
    return [tuple(by[k]) for k in order]


def write_glb(prims, name, kind):
    """The glb of the primitives, and its triangles, low and high corners."""
    blob = b''
    views, accessors, out_prims, mats = [], [], [], []

    def add(data, target):
        nonlocal blob
        off = len(blob)
        blob += data
        while len(blob) % 4:
            blob += b'\0'
        views.append({'buffer': 0, 'byteOffset': off, 'byteLength': len(data), 'target': target})
        return len(views) - 1

    lo_all, hi_all = [1e9] * 3, [-1e9] * 3
    tris = 0
    for mat, attrs, idx in prims:
        pos = attrs['POSITION']
        lo = [min(p[k] for p in pos) for k in range(3)]
        hi = [max(p[k] for p in pos) for k in range(3)]
        lo_all = [min(a, b) for a, b in zip(lo_all, lo)]
        hi_all = [max(a, b) for a, b in zip(hi_all, hi)]
        at = {}
        for k in ('POSITION', 'NORMAL', 'TEXCOORD_0', 'TEXCOORD_1', 'TEXCOORD_2', 'COLOR_0'):
            if k not in attrs:
                continue
            v = attrs[k]
            size = len(v[0])
            acc = {'bufferView': add(b''.join(struct.pack('<%df' % size, *e) for e in v), 34962), 'componentType': 5126, 'count': len(v),
                   'type': {2: 'VEC2', 3: 'VEC3', 4: 'VEC4'}[size]}
            if k == 'POSITION':
                acc['min'], acc['max'] = lo, hi
            accessors.append(acc)
            at[k] = len(accessors) - 1
        accessors.append({'bufferView': add(b''.join(struct.pack('<I', i) for i in idx), 34963), 'componentType': 5125, 'count': len(idx), 'type': 'SCALAR'})
        mats.append(mat)
        out_prims.append({'attributes': at, 'indices': len(accessors) - 1, 'material': len(mats) - 1, 'mode': 4})
        tris += len(idx) // 3
    gltf = {
        'asset': {'version': '2.0', 'generator': 'Dead Iron UE Tools/vehicles/diesel_conversion.py'},
        'scene': 0, 'scenes': [{'nodes': [0]}],
        'nodes': [{'name': name, 'mesh': 0}],
        'meshes': [{'name': name, 'primitives': out_prims}],
        'materials': mats,
        'buffers': [{'byteLength': len(blob)}],
        'bufferViews': views, 'accessors': accessors,
        'extras': {'kind': kind, 'part': name},
    }
    js = json.dumps(gltf, separators=(',', ':')).encode()
    while len(js) % 4:
        js += b' '
    data = struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob))
    data += struct.pack('<II', len(js), 0x4E4F534A) + js + struct.pack('<II', len(blob), 0x004E4942) + blob
    return data, tris, lo_all, hi_all


def scaled(prims, s, about):
    """Primitives stretched by s (x, y, z) about a point of their own frame (normals left: near enough)."""
    out = []
    for mat, attrs, idx in prims:
        a = dict(attrs)
        a['POSITION'] = [tuple(about[k] + (p[k] - about[k]) * s[k] for k in range(3)) for p in attrs['POSITION']]
        out.append((mat, a, idx))
    return out


def recoloured(prims, tag, colour):
    out = []
    for mat, attrs, idx in prims:
        m = json.loads(json.dumps(mat))
        if m['name'] == tag:
            m['pbrMetallicRoughness']['baseColorFactor'] = list(colour) + [1]
        out.append((m, attrs, idx))
    return out


# ---- shapes --------------------------------------------------------------------------------------
def box(m, lo, hi):
    """An axis-aligned box into a plugs.Mesh."""
    x0, y0, z0 = lo
    x1, y1, z1 = hi
    c = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    for f, out in (((0, 1, 2, 3), (0, 0, -1)), ((5, 4, 7, 6), (0, 0, 1)), ((4, 0, 3, 7), (-1, 0, 0)), ((1, 5, 6, 2), (1, 0, 0)),
                   ((3, 2, 6, 7), (0, 1, 0)), ((4, 5, 1, 0), (0, -1, 0))):
        m.quad(c[f[0]], c[f[1]], c[f[2]], c[f[3]], list(out))


def moved(m, d):
    """A plugs.Mesh's points shifted by d (a turned shape stood somewhere else)."""
    m.p = [[round(p[0] + d[0], 6), round(p[1] + d[1], 6), round(p[2] + d[2], 6)] for p in m.p]
    return m


def tube(a, b, r, seg=8):
    """A pipe from a to b (a straight run), radius r: a plugs.Mesh."""
    m = plugs.Mesh()
    d = [b[k] - a[k] for k in range(3)]
    L = math.sqrt(sum(x * x for x in d)) or 1.0
    w = [x / L for x in d]
    u = [0.0, 1.0, 0.0] if abs(w[1]) < 0.9 else [1.0, 0.0, 0.0]
    dot = sum(u[k] * w[k] for k in range(3))
    u = [u[k] - dot * w[k] for k in range(3)]
    ul = math.sqrt(sum(x * x for x in u))
    u = [x / ul for x in u]
    v = [w[1] * u[2] - w[2] * u[1], w[2] * u[0] - w[0] * u[2], w[0] * u[1] - w[1] * u[0]]
    ring = lambda c: [[c[k] + r * (math.cos(2 * math.pi * i / seg) * u[k] + math.sin(2 * math.pi * i / seg) * v[k]) for k in range(3)] for i in range(seg)]
    ra, rb = ring(a), ring(b)
    for i in range(seg):
        j = (i + 1) % seg
        mid = [(ra[i][k] + rb[j][k]) / 2 - (a[k] + b[k]) / 2 for k in range(3)]
        m.quad(ra[i], ra[j], rb[j], rb[i], mid)
    return m


def injector():
    """A pintle injector standing on the head: its nozzle body, the clamp and the union for its pipe."""
    m = plugs.Mesh()
    plugs.turn(m, [(0.0, -0.004, False), (0.011, -0.003, False), (0.011, 0.012, True), (0.009, 0.014, False), (0.008, 0.04, False),
                   (0.0095, 0.042, True), (0.0095, 0.05, True), (0.005, 0.052, False), (0.0045, 0.062, False), (0.0, 0.063, False)], 16)
    return m


def injection_pump(lo, hi):
    """An in-line four-element pump on its cradle: the body, the four delivery valve holders on top, the
    governor housing at the back and the drive coupling at the front. Its own frame, origin its middle."""
    paint, steel = plugs.Mesh(), plugs.Mesh()
    hx, hy, hz = [(hi[k] - lo[k]) / 2 for k in range(3)]
    box(paint, (-hx * 0.8, -hy, -hz * 0.75), (hx * 0.8, hy * 0.5, hz * 0.85))
    box(paint, (-hx * 0.9, -hy * 0.8, -hz), (hx * 0.9, hy * 0.35, -hz * 0.75))   # the governor
    box(steel, (-hx, -hy, -hz * 0.6), (hx, -hy * 0.85, hz * 0.7))                # the cradle
    for i in range(4):
        z = -hz * 0.55 + i * (hz * 1.3 / 3)
        dv = plugs.Mesh()
        plugs.turn(dv, [(0.0, hy * 0.5, False), (0.008, hy * 0.5, True), (0.008, hy * 0.5 + 0.018, True), (0.005, hy * 0.5 + 0.02, False),
                        (0.005, hy * 0.5 + 0.03, False), (0.0, hy * 0.5 + 0.031, False)], 12)
        moved(dv, (0, 0, z))
        steel.p += dv.p
        steel.n += dv.n
        steel.uv += dv.uv
        base = len(steel.p) - len(dv.p)
        steel.i += [k + base for k in dv.i]
    cp = plugs.Mesh()
    plugs.turn(cp, [(0.0, 0, False), (0.022, 0, False), (0.022, 0.02, False), (0.0, 0.021, False)], 16)
    # (stood along z: the drive coupling faces the engine's front)
    cp.p = [[p[0], p[2] - hy * 0.2, hz * 0.85 + p[1]] for p in cp.p]
    cp.n = [[n[0], n[2], n[1]] for n in cp.n]
    steel.p += cp.p
    steel.n += cp.n
    steel.uv += cp.uv
    base = len(steel.p) - len(cp.p)
    steel.i += [k + base for k in cp.i]
    return paint, steel


def joined(a, b):
    a.p += b.p
    a.n += b.n
    a.uv += b.uv
    base = len(a.p) - len(b.p)
    a.i += [k + base for k in b.i]
    return a


# ---- her entries ---------------------------------------------------------------------------------
def plan(out_dir):
    files = {}
    with open(os.path.join(out_dir, 'index.json')) as f:
        index = json.load(f)
    for kind in sorted(index['kinds']):
        kd = os.path.join(out_dir, kind)
        vpath = os.path.join(kd, 'vehicle.json')
        spath = os.path.join(ROOT, 'Data', 'Sim', 'Vehicles', kind + '.json')
        if not os.path.exists(vpath) or not os.path.exists(spath):
            continue
        sim = json.load(open(spath))
        engines = sim.get('engines') or {}
        if 'engineDiesel' not in engines:
            continue
        v = json.load(open(vpath))
        mine = {'engineDiesel', 'injection', 'fuelPumpDiesel', 'fuelFilterDiesel'} | {'glow%d' % c for c in range(16)}
        v['parts'] = [p for p in v['parts'] if not (p['id'] in mine and p.get('fuel') == 'diesel')]
        by = {p['id']: p for p in v['parts']}
        engine = by['engine']
        own_fuel = sim['engine'].get('fuel', 'diesel')
        for pid in PETROL:
            if pid in by:
                by[pid]['fuel'] = own_fuel
        diesel = engines['engineDiesel']['engine']
        cyl = int(diesel.get('cylinders', 4))
        prices = json.load(open(os.path.join(ROOT, 'Data', 'Shop', 'prices.json')))
        fam = lambda f, var: prices['families'][f]['variants'][var]['kg']

        def entry(src, pid, label, prims, extra):
            data, tris, lo, hi = write_glb(prims, pid, kind)
            files[os.path.join(kd, 'parts', pid + '.glb')] = data
            e = {k: val for k, val in src.items()}
            pv = extra.pop('pivot', src['pivot'])
            e.update({'id': pid, 'group': 'part', 'label': label, 'file': 'parts/%s.glb' % pid, 'triangles': tris, 'pivot': r4(pv),
                      'pivotUE': [round(pv[2] * 100, 2), round(-pv[0] * 100, 2), round(pv[1] * 100, 2)],
                      'bounds': {'min': r4([lo[k] + pv[k] for k in range(3)]), 'max': r4([hi[k] + pv[k] for k in range(3)])}})
            surf = {s['tag']: s for s in src.get('surfaces', [])}
            out = []
            for mat, _, _ in prims:
                s = dict(surf.get(mat['name'], STEEL if mat['name'] == 'raw_steel' else {'tag': mat['name'], 'finish': 'paint', 'paintable': True, 'metallic': 0, 'roughness': 0.6}))
                s['color'] = [round(c, 4) for c in mat['pbrMetallicRoughness']['baseColorFactor'][:3]]
                out.append(s)
            e['surfaces'] = out
            e.pop('swap', None)
            e.pop('wholeMass', None)
            e.pop('wholeBounds', None)
            e.update(extra)
            e['addon'] = True
            e['fuel'] = 'diesel'
            # (Before her vehicle upgrades: Tools/vehicle_upgrades/upgrades.py keeps them last.)
            at = next((i for i, q in enumerate(v['parts']) if q.get('upgrade')), len(v['parts']))
            v['parts'].insert(at, e)

        # The engine: her own block, darker, with its injectors, their pipes and the rail along the head.
        # (Dead Iron's whole engine: where her petrol engine is split into the pieces that leak oil,
        # Tools/vehicles/blender/engine_split.py keeps it as source/engine.glb. The diesel is one piece.)
        whole = os.path.join(kd, 'source', 'engine.glb')
        prims = recoloured(read_glb(whole if os.path.exists(whole) else os.path.join(kd, engine['file'])), 'paint_engine', DIESEL_PAINT)
        lo, hi = plugs.engine_box(kd, engine)
        seats = plugs.seats(lo, hi, cyl)
        steel = plugs.Mesh()
        carb = by.get('carburettor')
        ep = engine['pivot']
        pump_at = [carb['pivot'][k] - ep[k] for k in range(3)] if carb else [hi[0] * 0.8, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2]
        for c, (x, y, z) in enumerate(seats):
            # (The injectors on her other side of the head to the glow plugs.)
            ix = (lo[0] + hi[0]) - x
            joined(steel, moved(injector(), (ix, y, z)))
            top = [ix, y + 0.055, z]
            up = [ix, y + 0.075, z]
            joined(steel, tube(top, up, 0.003))
            top = up
            bend = [pump_at[0], y + 0.075, z]
            joined(steel, tube(top, bend, 0.003))
            joined(steel, tube(bend, [pump_at[0], pump_at[1] + 0.06, pump_at[2] + (c - (cyl - 1) / 2) * 0.03], 0.003))
        # The leak-off rail along the injectors' tops.
        zs = [s[2] for s in seats]
        rx = (lo[0] + hi[0]) - seats[0][0]
        joined(steel, tube([rx, seats[0][1] + 0.068, max(zs) + 0.02], [rx, seats[0][1] + 0.068, min(zs) - 0.02], 0.0035))
        prims = merged(prims + [from_mesh(steel, material(STEEL))])
        entry(engine, 'engineDiesel', 'Diesel engine', prims,
              {'mass': fam('engine', 'diesel-light'), 'instead': ['engine'], 'as': 'engine'})

        # The injection pump where her carburettor is.
        if carb:
            clo = [carb['bounds']['min'][k] - carb['pivot'][k] for k in range(3)]
            chi = [carb['bounds']['max'][k] - carb['pivot'][k] for k in range(3)]
            paint, st = injection_pump([clo[0] * 1.1, clo[1] * 1.2, clo[2] * 1.1], [chi[0] * 1.1, chi[1] * 1.2, chi[2] * 1.1])
            pm = material({'tag': 'paint_engine', 'color': DIESEL_PAINT, 'metallic': 0, 'roughness': 0.6})
            entry(carb, 'injection', 'Injection pump', [from_mesh(paint, pm), from_mesh(st, material(STEEL))],
                  {'mass': fam('injection', 'diesel-light'), 'on': ['engineDiesel'], 'instead': ['carburettor'],
                   'bolts': [r4([chi[0] * 0.9, clo[1] * 0.5, z]) for z in (clo[2] * 0.6, 0.0, chi[2] * 0.6)]})

        # A glow plug in each cylinder, where her spark plugs go.
        gm, gbolt, ggrip = plugs.glow_plug()
        for c, (x, y, z) in enumerate(seats):
            pid = 'glow%d' % c
            pv = [ep[0] + x, ep[1] + y, ep[2] + z]
            src = by.get('plug%d' % c) or {'fixing': 'bolts', 'drawn': 'body', 'under': [], 'open': True}
            prims_g = [(material(s), {'POSITION': [tuple(p) for p in m.p], 'NORMAL': [tuple(n) for n in m.n], 'TEXCOORD_0': [tuple(u) for u in m.uv],
                                      'TEXCOORD_1': [(0.0, 0.0)] * len(m.p), 'TEXCOORD_2': [(0.0, 0.0)] * len(m.p), 'COLOR_0': [(1.0, 1.0, 1.0)] * len(m.p)}, list(m.i))
                       for m, s in gm]
            instead = ['plug%d' % c] if ('plug%d' % c) in by else []
            entry(src, pid, 'Glow plug %d' % (c + 1), prims_g,
                  {'pivot': pv, 'mass': plugs.WHAT['glow']['mass'], 'grip': ggrip, 'bolts': [gbolt], 'on': ['engineDiesel'],
                   'swap': 'glow', 'instead': instead})

        # The diesel lift pump and fuel filter, in instead of her petrol ones.
        for own, pid, label, s in FUEL_SWAPS:
            src = by.get(own)
            if not src:
                continue
            p = scaled(read_glb(os.path.join(kd, src['file'])), s, (0.0, 0.0, 0.0))
            p = recoloured(p, 'paint_engine', DIESEL_PAINT)
            entry(src, pid, label, p, {'mass': fam(own, 'diesel'), 'instead': [own], 'as': own,
                                        'bolts': [r4([b[k] * s[k] for k in range(3)]) for b in src.get('bolts', [])]})
        files[vpath] = (json.dumps(v, indent=1) + '\n').encode()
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
        if path.endswith('vehicle.json') and old is not None and json.loads(old) == json.loads(data):
            continue
        stale.append(os.path.relpath(path, ROOT))
        if not a.check:
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, 'wb') as f:
                f.write(data)
    if a.check:
        if stale:
            print('diesel_conversion.py: not as it would write them (run python3 Tools/vehicles/diesel_conversion.py):\n  ' + '\n  '.join(stale))
            sys.exit(1)
        print('diesel_conversion.py: every conversion is in')
        return
    print('diesel_conversion.py: %d files written' % len(stale))
    for s in stale:
        print('  ' + s)


if __name__ == '__main__':
    main()
