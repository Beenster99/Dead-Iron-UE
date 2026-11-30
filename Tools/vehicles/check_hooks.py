"""
Checks that every exported vehicle's lifting eyes are real steel eyes and her towing hook a real hook
(the person, 0.5.0: "Make the hooks on the trucks into actual hooks", "make the lifting eyes into actual
steel eyes"; Tools/vehicles/exporter/hooks.ts and transform.ts make them). Reads Data/Vehicles as
committed, so it runs in CI with no Dead Iron checkout:

  * each part with a lifting eye (engines, gearboxes): round its eye point there is a ring of steel
    (points 2 to 4 cm from it) and a hole through it (no face crosses the line through its middle,
    across her: Dead Iron's old eye was a solid disc);
  * the Ranger's and the Colossus's towing hook at the tail: many points (a round forged bar, not
    Dead Iron's eight-sided bent ring or a block) round the tow point.

  python Tools/vehicles/check_hooks.py        exit 1 and say what is wrong if anything is
"""
import json, os, struct, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
VEH = os.path.join(ROOT, 'Data', 'Vehicles')


def points(path):
    """Every vertex position of a .glb (its own frame, metres)."""
    return [p for tri in triangles(path) for p in tri]


def triangles(path):
    """Every triangle of a .glb as three positions (its own frame, metres)."""
    b = open(path, 'rb').read()
    n = struct.unpack('<I', b[12:16])[0]
    j = json.loads(b[20:20 + n])
    off = 20 + n
    bl = struct.unpack('<I', b[off:off + 4])[0]
    data = b[off + 8:off + 8 + bl]
    out = []
    for m in j['meshes']:
        for pr in m['primitives']:
            a = j['accessors'][pr['attributes']['POSITION']]
            bv = j['bufferViews'][a['bufferView']]
            o = bv.get('byteOffset', 0) + a.get('byteOffset', 0)
            stride = bv.get('byteStride', 12)
            vs = [struct.unpack_from('<3f', data, o + i * stride) for i in range(a['count'])]
            if 'indices' in pr:
                ia = j['accessors'][pr['indices']]
                iv = j['bufferViews'][ia['bufferView']]
                io = iv.get('byteOffset', 0) + ia.get('byteOffset', 0)
                fmt, size = {5121: ('B', 1), 5123: ('H', 2), 5125: ('I', 4)}[ia['componentType']]
                idx = [struct.unpack_from('<' + fmt, data, io + i * size)[0] for i in range(ia['count'])]
            else:
                idx = list(range(len(vs)))
            for i in range(0, len(idx) - 2, 3):
                out.append((vs[idx[i]], vs[idx[i + 1]], vs[idx[i + 2]]))
    return out


def crossings(tris, at, half):
    """How many triangles the line along x through `at` passes through within `half` of it
    (an eye's hole runs along x, across her)."""
    n = 0
    for a, b, c in tris:
        # Where the line (y, z) = at's lies in the triangle's (y, z) shadow, by barycentric weights.
        d = (b[1] - a[1]) * (c[2] - a[2]) - (c[1] - a[1]) * (b[2] - a[2])
        if abs(d) < 1e-12:
            continue
        u = ((at[1] - a[1]) * (c[2] - a[2]) - (c[1] - a[1]) * (at[2] - a[2])) / d
        v = ((b[1] - a[1]) * (at[2] - a[2]) - (at[1] - a[1]) * (b[2] - a[2])) / d
        if u < 0 or v < 0 or u + v > 1:
            continue
        x = a[0] + u * (b[0] - a[0]) + v * (c[0] - a[0])
        if abs(x - at[0]) <= half:
            n += 1
    return n


def dist(p, q):
    return sum((a - b) ** 2 for a, b in zip(p, q)) ** 0.5


def main():
    bad = []
    eyes = 0
    for kind in sorted(os.listdir(VEH)):
        f = os.path.join(VEH, kind, 'vehicle.json')
        if not os.path.isfile(f):
            continue
        m = json.load(open(f))
        for p in m['parts']:
            if 'eye' not in p or p.get('id') not in ('engine', 'gearbox'):
                continue
            tris = triangles(os.path.join(VEH, kind, p['file']))
            e = p['eye']
            ring = sum(1 for t in tris for q in t if 0.018 <= dist(q, e) <= 0.04)
            hole = crossings(tris, e, 0.03)
            eyes += 1
            if ring < 100:
                bad.append(f"{kind} {p['id']}: only {ring} points of a ring round its lifting eye (want a steel ring)")
            if hole:
                bad.append(f"{kind} {p['id']}: its lifting eye is solid ({hole} faces across its middle): no hole for a hook")
    # The towing hooks at the tail (glTF's frame: design (x, y, z) is (-x, y, -z)).
    for kind, at in (('ranger', (0, 0.97, -3.45)), ('colossus', (0, 0.95, -4.26))):
        pts = points(os.path.join(VEH, kind, 'parts', 'fixed.glb'))
        n = sum(1 for q in pts if dist(q, at) < 0.12 * (1.4 if kind == 'colossus' else 1))
        if n < 150:
            bad.append(f'{kind}: only {n} points round her tail towing hook (want a forged hook, not a bent ring or a block)')
    for b in bad:
        print('HOOKS:', b)
    print(f'HOOKS: {eyes} lifting eyes and 2 towing hooks checked: ' + ('FAILED' if bad else 'PASS'))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
