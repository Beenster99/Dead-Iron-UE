#!/usr/bin/env python3
"""
A spark plug in every cylinder of a petrol engine and a glow plug in every cylinder of a diesel, as
parts of their own (Docs/SparkPlugs.md; the person, 2026-11-30: "spark plugs need to be on all petrol
engines. Removable as parts, seen as 3D models, They should be purchasable from the shop and
installable", and glow plugs on the diesels).

    python3 Tools/vehicles/plugs.py [--out Data/Vehicles] [--check]

For each kind whose engine is a part (vehicle.json) it writes:
  * parts/plug<n>.glb (petrol: Data/Sim/Vehicles/<kind>.json engine.fuel) or parts/glow<n>.glb (a
    diesel), one per cylinder (engine.cylinders): the plug drawn round its own origin, the face of its
    seat on the cylinder head, standing up glTF +Y, its thread below the origin (in the head when fitted);
  * an entry per plug in vehicle.json (its `fuel`: Docs/DieselConversion.md): hanging `on` her engine, got at with her bonnet open, one fixing
    (the plug itself, turned out with the torque wrench), `swap` "plug" or "glow" (any plug of a kind goes
    in any of her holes for it), laid out along the top of her cylinder head (one row; a vee engine, a
    row down each bank).

Pure Python (no Blender): the models are turned shapes. Running it twice changes nothing. --check says
whether every kind is as this would write it (SimTest's CI runs it). Tools/vehicles/ue_import_vehicles.py
imports the meshes with the rest of her parts.

Frames: vehicle.json's (glTF: metres, y up, x her left, z forward); pivotUE as every part's:
(z, -x, y) in cm.
"""
import argparse, json, math, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))

# What each kind of plug is.
WHAT = {
    'plug': {'label': 'Spark plug', 'mass': 0.06, 'swap': 'plug'},
    'glow': {'label': 'Glow plug', 'mass': 0.04, 'swap': 'glow'},
}

# Her surfaces: the steel body and the white porcelain insulator (a bare look: Tools/ue_build_vehicle_materials.py
# draws "ceramic" with the rubber's material in this colour).
STEEL = {"tag": "raw_steel", "finish": "cat_raw_steel", "paintable": False, "color": [0.55, 0.56, 0.57], "metallic": 1, "roughness": 0.4}
CERAMIC = {"tag": "ceramic", "finish": "ceramic", "paintable": False, "color": [0.86, 0.85, 0.8], "metallic": 0, "roughness": 0.25}


# ---- the shapes ----------------------------------------------------------------------------------
class Mesh:
    def __init__(self):
        self.p, self.n, self.uv, self.i = [], [], [], []

    def tri(self, a, b, c, out):
        u = [b[k] - a[k] for k in range(3)]
        v = [c[k] - a[k] for k in range(3)]
        g = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
        if sum(g[k] * out[k] for k in range(3)) < 0:
            b, c = c, b
        L = math.sqrt(sum(x * x for x in out)) or 1.0
        nrm = [x / L for x in out]
        base = len(self.p)
        for q in (a, b, c):
            self.p.append([round(x, 6) for x in q])
            self.n.append(nrm)
            self.uv.append([math.atan2(q[2], q[0]) / (2 * math.pi) + 0.5, q[1] * 10])
        self.i += [base, base + 1, base + 2]

    def quad(self, a, b, c, d, out):
        self.tri(a, b, c, out)
        self.tri(a, c, d, out)


def outline(r, y, seg, hexa=False):
    """A ring of seg points at height y: round of radius r, or a hex r across the flats / 2."""
    pts = []
    for k in range(seg):
        t = 2 * math.pi * k / seg
        rr = r
        if hexa:
            off = ((t - math.pi / 6) % (math.pi / 3)) - math.pi / 6
            rr = r / math.cos(off)
        pts.append((rr * math.cos(t), y, rr * math.sin(t)))
    return pts


def turn(m, profile, seg=24):
    """A turned shape from its profile, bottom to top: (radius, y, hex?) points; ends closed."""
    rings = [outline(r, y, seg, h) for r, y, h in profile]
    # The bottom and top ends.
    for ring, y, up in ((rings[0], profile[0][1], False), (rings[-1], profile[-1][1], True)):
        if profile[0 if not up else -1][0] > 1e-6:
            c = (0.0, y, 0.0)
            for k in range(seg):
                m.tri(c, ring[k], ring[(k + 1) % seg], [0, 1 if up else -1, 0])
    for lo, hi in zip(rings, rings[1:]):
        for k in range(seg):
            a, b, c, d = lo[k], lo[(k + 1) % seg], hi[(k + 1) % seg], hi[k]
            mx, mz = (a[0] + b[0] + c[0] + d[0]) / 4, (a[2] + b[2] + c[2] + d[2]) / 4
            dy = (c[1] + d[1] - a[1] - b[1]) / 2
            dr = (math.hypot(c[0], c[2]) + math.hypot(d[0], d[2]) - math.hypot(a[0], a[2]) - math.hypot(b[0], b[2])) / 2
            if abs(dy) < 1e-9 and abs(dr) < 1e-9:
                continue
            L = math.hypot(mx, mz) or 1.0
            out = [mx / L * dy, -dr, mz / L * dy]
            if abs(dy) < 1e-9:
                out = [0, 1 if dr < 0 else -1, 0]
            m.quad(a, b, c, d, out)


def thread(top, length, r, pitch, steps=None):
    """A threaded shank's profile: rings in and out every half pitch (read as a thread at arm's length)."""
    pts, y, k = [], top, 0
    while y > top - length - 1e-9:
        pts.append((r if k % 2 == 0 else r * 0.88, y, False))
        y -= pitch / 2
        k += 1
    return list(reversed(pts))


def spark_plug():
    """A 14 mm spark plug of the 1950s: thread and its earth electrode below the seat, a 21 mm hex, the
    crimped shell, the white ribbed porcelain and the terminal nut on top. 87 mm long."""
    steel, ceramic = Mesh(), Mesh()
    # Below the seat (in the head when fitted): the thread, the earth electrode's stub.
    shank = [(0.0015, -0.0215, False), (0.004, -0.0205, False)] + thread(-0.001, 0.019, 0.007, 0.00125)
    shank += [(0.0082, -0.0005, False), (0.0105, 0.0, False)]
    # The seat washer, the hex, the crimp.
    body = [(0.0105, 0.0, False), (0.0105, 0.002, False), (0.0105, 0.0022, True), (0.0105, 0.0122, True),
            (0.0095, 0.0130, False), (0.0085, 0.0165, False), (0.0072, 0.0185, False)]
    turn(steel, shank, 20)
    turn(steel, body, 36)
    # The porcelain: five ribs, a smooth neck under the terminal.
    por = [(0.0072, 0.0185, False)]
    y = 0.021
    for _ in range(5):
        por += [(0.0074, y, False), (0.0066, y + 0.0035, False)]
        y += 0.0062
    por += [(0.0058, y + 0.006, False), (0.0048, y + 0.016, False), (0.0045, y + 0.023, False)]
    turn(ceramic, por, 24)
    tip = y + 0.023
    # The terminal nut.
    turn(steel, [(0.0025, tip, False), (0.0035, tip + 0.001, False), (0.0035, tip + 0.006, False), (0.0024, tip + 0.0085, False), (0.001, tip + 0.009, False)], 16)
    return [(steel, STEEL), (ceramic, CERAMIC)], [0, 0.007, 0], [0, 0.04, 0]


def glow_plug():
    """A pencil glow plug: the heater's sheath and the M12 thread below the seat, a 12 mm hex, the body,
    the terminal stud and its nut. 82 mm long, all steel."""
    steel = Mesh()
    under = [(0.0012, -0.040, False), (0.0025, -0.039, False), (0.0025, -0.020, False)] + thread(-0.002, 0.017, 0.006, 0.00125)
    under += [(0.0068, 0.0, False)]
    body = [(0.0068, 0.0, True), (0.0068, 0.009, True), (0.0058, 0.010, False), (0.0055, 0.018, False), (0.0042, 0.020, False),
            (0.0022, 0.021, False), (0.0022, 0.031, False), (0.0045, 0.032, True), (0.0045, 0.037, True), (0.0018, 0.038, False),
            (0.0018, 0.042, False), (0.0008, 0.0425, False)]
    turn(steel, under, 16)
    turn(steel, body, 30)
    return [(steel, STEEL)], [0, 0.005, 0], [0, 0.02, 0]


def glb_bytes(meshes, name, kind):
    """The glb of the meshes, a primitive per surface (named by its tag, as the exporter names them)."""
    blob = b''
    views, accessors, prims, mats = [], [], [], []

    def add(data, target):
        nonlocal blob
        off = len(blob)
        blob += data
        while len(blob) % 4:
            blob += b'\0'
        views.append({'buffer': 0, 'byteOffset': off, 'byteLength': len(data), 'target': target})
        return len(views) - 1

    lo_all, hi_all = [1e9] * 3, [-1e9] * 3
    for m, surf in meshes:
        lo = [min(p[k] for p in m.p) for k in range(3)]
        hi = [max(p[k] for p in m.p) for k in range(3)]
        lo_all = [min(a, b) for a, b in zip(lo_all, lo)]
        hi_all = [max(a, b) for a, b in zip(hi_all, hi)]
        a = len(accessors)
        accessors.append({'bufferView': add(b''.join(struct.pack('<3f', *p) for p in m.p), 34962), 'componentType': 5126, 'count': len(m.p), 'type': 'VEC3', 'min': lo, 'max': hi})
        accessors.append({'bufferView': add(b''.join(struct.pack('<3f', *n) for n in m.n), 34962), 'componentType': 5126, 'count': len(m.n), 'type': 'VEC3'})
        accessors.append({'bufferView': add(b''.join(struct.pack('<2f', *u) for u in m.uv), 34962), 'componentType': 5126, 'count': len(m.uv), 'type': 'VEC2'})
        accessors.append({'bufferView': add(b''.join(struct.pack('<3f', 1, 1, 1) for _ in m.p), 34962), 'componentType': 5126, 'count': len(m.p), 'type': 'VEC3'})
        accessors.append({'bufferView': add(b''.join(struct.pack('<I', i) for i in m.i), 34963), 'componentType': 5125, 'count': len(m.i), 'type': 'SCALAR'})
        mats.append({'name': surf['tag'], 'pbrMetallicRoughness': {'baseColorFactor': surf['color'] + [1], 'metallicFactor': surf['metallic'], 'roughnessFactor': surf['roughness']}})
        prims.append({'attributes': {'POSITION': a, 'NORMAL': a + 1, 'TEXCOORD_0': a + 2, 'COLOR_0': a + 3}, 'indices': a + 4, 'material': len(mats) - 1, 'mode': 4})
    gltf = {
        'asset': {'version': '2.0', 'generator': 'Dead Iron UE Tools/vehicles/plugs.py'},
        'scene': 0, 'scenes': [{'nodes': [0]}],
        'nodes': [{'name': name, 'mesh': 0}],
        'meshes': [{'name': name, 'primitives': prims}],
        'materials': mats,
        'buffers': [{'byteLength': len(blob)}],
        'bufferViews': views, 'accessors': accessors,
        'extras': {'kind': kind, 'part': name},
    }
    js = json.dumps(gltf, separators=(',', ':')).encode()
    while len(js) % 4:
        js += b' '
    out = struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob))
    out += struct.pack('<II', len(js), 0x4E4F534A) + js + struct.pack('<II', len(blob), 0x004E4942) + blob
    tris = sum(len(m.i) // 3 for m, _ in meshes)
    return out, tris, lo_all, hi_all


# ---- where they go -------------------------------------------------------------------------------
def engine_box(kind_dir, engine):
    """Her engine block's box in its own frame (its painted surfaces: not a lifting eye on top). The whole
    engine as Dead Iron drew it (source/engine.glb, kept by Tools/vehicles/blender/engine_split.py once her
    engine is in pieces), so her plugs sit on her head as before."""
    whole = os.path.join(kind_dir, 'source', 'engine.glb')
    with open(whole if os.path.exists(whole) else os.path.join(kind_dir, engine['file']), 'rb') as f:
        data = f.read()
    n = struct.unpack('<I', data[12:16])[0]
    j = json.loads(data[20:20 + n])
    lo, hi = [1e9] * 3, [-1e9] * 3
    for mesh in j['meshes']:
        for p in mesh['primitives']:
            mat = j['materials'][p['material']]['name'] if 'material' in p else ''
            if not mat.startswith('paint'):
                continue
            acc = j['accessors'][p['attributes']['POSITION']]
            lo = [min(a, b) for a, b in zip(lo, acc['min'])]
            hi = [max(a, b) for a, b in zip(hi, acc['max'])]
    return lo, hi


def seats(lo, hi, cylinders):
    """Where each cylinder's plug sits on her head (engine frame): one row along her right of the top
    for an in-line engine; a vee, a row down each side. Cylinder 0 at the front (+z)."""
    w = (hi[0] - lo[0]) / 2
    cx = (hi[0] + lo[0]) / 2
    top = hi[1]
    z0, z1 = lo[2] + 0.18 * (hi[2] - lo[2]), hi[2] - 0.18 * (hi[2] - lo[2])
    out = []
    if cylinders >= 8:
        per = cylinders // 2
        for c in range(cylinders):
            side, i = (c % 2, c // 2)
            z = z1 - (z1 - z0) * (i / max(1, per - 1))
            x = cx + (0.62 * w if side == 0 else -0.62 * w)
            out.append((x, top, z))
    else:
        for c in range(cylinders):
            z = z1 - (z1 - z0) * (c / max(1, cylinders - 1))
            out.append((cx - 0.55 * w, top, z))
    return out


def r4(v):
    return [round(x, 4) for x in v]


def plan(out_dir):
    """Every kind's plug files and vehicle.json, as they should be: {path: bytes}."""
    files = {}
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
        if sim.get('trailer'):
            continue
        engine = next((p for p in v['parts'] if p['id'] == 'engine'), None)
        # (Her own plugs, as they were, out first: the kind's engine may have changed. A converted engine's
        # plugs, hanging on that engine, are Tools/vehicles/diesel_conversion.py's.)
        v['parts'] = [p for p in v['parts'] if not (p.get('swap') in ('plug', 'glow') and p.get('on') == ['engine'])]
        if engine is None:
            files[vpath] = (json.dumps(v, indent=1) + '\n').encode()
            continue
        petrol = sim['engine'].get('fuel') == 'petrol'
        stem = 'plug' if petrol else 'glow'
        # A petrol engine has a carburettor, not an injection pump: the fitting Tools/vehicles/ancillaries.py
        # cut out of her engine as `injection` is hers under that name (the truck sim's slot).
        if petrol:
            for p in v['parts']:
                if p['id'] == 'injection' and not p.get('fuel'):
                    old_file = os.path.join(kd, p['file'])
                    p.update({'id': 'carburettor', 'label': 'Carburettor', 'file': 'parts/carburettor.glb', 'mass': 3})
                    if os.path.exists(old_file):
                        with open(old_file, 'rb') as f:
                            data = f.read()
                        n = struct.unpack('<I', data[12:16])[0]
                        j = json.loads(data[20:20 + n])
                        j['nodes'][0]['name'] = j['meshes'][0]['name'] = 'carburettor'
                        j.setdefault('extras', {})['part'] = 'carburettor'
                        js = json.dumps(j, separators=(',', ':')).encode()
                        while len(js) % 4:
                            js += b' '
                        rest = data[20 + n:]
                        files[os.path.join(kd, 'parts', 'carburettor.glb')] = struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(js) + len(rest)) + struct.pack('<II', len(js), 0x4E4F534A) + js + rest
                        files[old_file] = None
        what = WHAT[stem]
        meshes, bolt, grip = spark_plug() if petrol else glow_plug()
        lo, hi = engine_box(kd, engine)
        ep = engine['pivot']
        at = next(i for i, p in enumerate(v['parts']) if p['id'] == 'engine') + 1
        for c, (x, y, z) in enumerate(seats(lo, hi, int(sim['engine'].get('cylinders', 6)))):
            pid = '%s%d' % (stem, c)
            data, tris, blo, bhi = glb_bytes(meshes, pid, kind)
            files[os.path.join(kd, 'parts', pid + '.glb')] = data
            pv = [ep[0] + x, ep[1] + y, ep[2] + z]
            entry = {
                'id': pid, 'group': 'part', 'label': '%s %d' % (what['label'], c + 1), 'file': 'parts/%s.glb' % pid,
                'triangles': tris, 'pivot': r4(pv), 'pivotUE': [round(pv[2] * 100, 2), round(-pv[0] * 100, 2), round(pv[1] * 100, 2)],
                'bounds': {'min': r4([blo[k] + pv[k] for k in range(3)]), 'max': r4([bhi[k] + pv[k] for k in range(3)])},
                'surfaces': [s for _, s in meshes],
                'fixing': 'bolts', 'drawn': 'body', 'mass': what['mass'], 'grip': grip, 'bolts': [bolt],
                'on': ['engine'], 'under': [], 'open': True, 'addon': False, 'swap': what['swap'],
                'fuel': 'petrol' if petrol else 'diesel',
            }
            v['parts'].insert(at + c, entry)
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
        if data is None:
            # (A file renamed: the old one goes.)
            if old is not None:
                stale.append(os.path.relpath(path, ROOT))
                if not a.check:
                    os.remove(path)
            continue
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
            print('plugs.py: not as it would write them (run python3 Tools/vehicles/plugs.py):\n  ' + '\n  '.join(stale))
            sys.exit(1)
        print('plugs.py: every kind has her plugs')
        return
    print('plugs.py: %d files written' % len(stale))
    for s in stale:
        print('  ' + s)


if __name__ == '__main__':
    main()
