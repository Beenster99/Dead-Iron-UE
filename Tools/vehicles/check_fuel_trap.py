"""Her fuel line's tank end can be seen and reached: the sediment trap under her tank (tankGauze) and the fuel
line's bolt on it must each have open lines of sight out from under her, not be shut in by her tank or frame.

0.8.0, the person: "where are both bolts for surveyor fuel line". The trap was made 48 cm under the filler's
neck, which on the Ranger, Surveyor and Carrier (and others) is inside the tank: both bolts were hidden.
Tools/vehicles/blender/engine_parts.py then hung it under the tank, which the person thought daft ("the
sediment could be next to the tank, but not underneath it"): it now stands beside the tank on a bracket. This check looks out from
each of those bolts in 48 directions and fails a kind if fewer than MIN_CLEAR of them get 1.5 m clear of her
frame, body and parts (her wheels count as in the way), and if her frame or body is straight over the trap
within ABOVE m (it is under her tank, not beside it). Run: python3 Tools/vehicles/check_fuel_trap.py
"""
import json, math, os, struct, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
VEH = os.path.join(ROOT, 'Data', 'Vehicles')
MIN_CLEAR = 4
REACH = 1.5
ABOVE = 0.2
OWN = {'fuelLine', 'tankGauze', 'fuelPump'}


def turn(q, v):
    x, y, z, w = q
    tx, ty, tz = 2 * (y * v[2] - z * v[1]), 2 * (z * v[0] - x * v[2]), 2 * (x * v[1] - y * v[0])
    return (v[0] + w * tx + (y * tz - z * ty), v[1] + w * ty + (z * tx - x * tz), v[2] + w * tz + (x * ty - y * tx))


def assembled(kind):
    """Her assembled model's triangles by node name (vehicle.json's frame)."""
    data = open(os.path.join(VEH, kind, kind + '_assembled.glb'), 'rb').read()
    n = struct.unpack('<I', data[12:16])[0]
    j = json.loads(data[20:20 + n])
    off = 20 + n
    blob = data[off + 8:off + 8 + struct.unpack('<I', data[off:off + 4])[0]]
    out = {}

    def visit(i, at, q):
        nd = j['nodes'][i]
        t = turn(q, nd.get('translation', [0, 0, 0]))
        at2 = (at[0] + t[0], at[1] + t[1], at[2] + t[2])
        x1, y1, z1, w1 = q
        x2, y2, z2, w2 = nd.get('rotation', [0, 0, 0, 1])
        q2 = (w1 * x2 + x1 * w2 + y1 * z2 - z1 * y2, w1 * y2 - x1 * z2 + y1 * w2 + z1 * x2,
              w1 * z2 + x1 * y2 - y1 * x2 + z1 * w2, w1 * w2 - x1 * x2 - y1 * y2 - z1 * z2)
        if 'mesh' in nd:
            for pr in j['meshes'][nd['mesh']]['primitives']:
                a = j['accessors'][pr['attributes']['POSITION']]
                bv = j['bufferViews'][a['bufferView']]
                o, st = bv.get('byteOffset', 0) + a.get('byteOffset', 0), bv.get('byteStride', 12)
                vs = []
                for k in range(a['count']):
                    r = turn(q2, struct.unpack_from('<3f', blob, o + k * st))
                    vs.append((at2[0] + r[0], at2[1] + r[1], at2[2] + r[2]))
                ia = j['accessors'][pr['indices']]
                iv = j['bufferViews'][ia['bufferView']]
                io = iv.get('byteOffset', 0) + ia.get('byteOffset', 0)
                fmt, sz = {5121: ('B', 1), 5123: ('H', 2), 5125: ('I', 4)}[ia['componentType']]
                idx = [struct.unpack_from('<' + fmt, blob, io + k * sz)[0] for k in range(ia['count'])]
                out.setdefault(nd.get('name'), []).extend((vs[idx[k]], vs[idx[k + 1]], vs[idx[k + 2]]) for k in range(0, len(idx) - 2, 3))
        for c in nd.get('children', []):
            visit(c, at2, q2)

    for i in j['scenes'][0]['nodes']:
        visit(i, (0, 0, 0), (0, 0, 0, 1))
    return out


def hit(o, d, t):
    """How far along d from o the ray meets triangle t (None if not, or within 3 cm: the bolt's own seat)."""
    e1 = [t[1][k] - t[0][k] for k in range(3)]
    e2 = [t[2][k] - t[0][k] for k in range(3)]
    p = (d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0])
    det = e1[0] * p[0] + e1[1] * p[1] + e1[2] * p[2]
    if abs(det) < 1e-12:
        return None
    s = [o[k] - t[0][k] for k in range(3)]
    u = (s[0] * p[0] + s[1] * p[1] + s[2] * p[2]) / det
    if u < 0 or u > 1:
        return None
    q = (s[1] * e1[2] - s[2] * e1[1], s[2] * e1[0] - s[0] * e1[2], s[0] * e1[1] - s[1] * e1[0])
    v = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) / det
    if v < 0 or u + v > 1:
        return None
    h = (e2[0] * q[0] + e2[1] * q[1] + e2[2] * q[2]) / det
    return h if h > 0.03 else None


DIRS = [(math.cos(math.radians(e)) * math.cos(math.radians(a)), math.sin(math.radians(e)), math.cos(math.radians(e)) * math.sin(math.radians(a)))
        for a in range(0, 360, 30) for e in (-30, 0, 30, 60)]


def clear_ways(tris, p):
    near = [t for name, ts in tris.items() if name not in OWN for t in ts
            if min(min(abs(t[i][k] - p[k]) for i in range(3)) for k in range(3)) < REACH and all(min(x[k] for x in t) - REACH < p[k] < max(x[k] for x in t) + REACH for k in range(3))]
    n = 0
    for d in DIRS:
        if not any((lambda h: h is not None and h < REACH)(hit(p, d, t)) for t in near):
            n += 1
    return n


def main():
    bad = []
    count = 0
    for kind in sorted(os.listdir(VEH)):
        vp = os.path.join(VEH, kind, 'vehicle.json')
        if not os.path.isfile(vp) or not os.path.isfile(os.path.join(VEH, kind, kind + '_assembled.glb')):
            continue
        parts = {p['id']: p for p in json.load(open(vp))['parts']}
        if 'tankGauze' not in parts or 'fuelLine' not in parts:
            continue
        tris = assembled(kind)
        head = parts['tankGauze']['pivot']
        body = tris.get('fixed', []) + tris.get('shell', [])
        over = [h for t in body for h in [hit(head, (0, 1, 0), t)] if h is not None and h < ABOVE]
        line = '%-9s the trap at %s: %s' % (kind, [round(x, 2) for x in head], ('under her, %.2f m below her frame or body' % min(over)) if over else 'beside her tank, nothing of hers just over it')
        print(line)
        if over:
            bad.append(line)
        bolts = [('the tank gauze', parts['tankGauze'], 0), ("the fuel line's tank end", parts['fuelLine'], 0)]
        for what, p, i in bolts:
            at = [p['pivot'][k] + p['bolts'][i][k] for k in range(3)]
            n = clear_ways(tris, at)
            count += 1
            line = '%-9s %-26s bolt at %s: %2d of %d ways out clear' % (kind, what, [round(x, 2) for x in at], n, len(DIRS))
            print(line)
            if n < MIN_CLEAR:
                bad.append(line)
    if bad:
        print('FUEL TRAP: under her, or shut in (fewer than %d ways out):\n  ' % MIN_CLEAR + '\n  '.join(bad))
        sys.exit(1)
    print('FUEL TRAP: %d tank-end bolts checked: PASS' % count)


if __name__ == '__main__':
    main()
