#!/usr/bin/env python3
"""
Every truck's door mirrors as parts of their own, each a Blender model bolted on (the person, 1 Dec 2026:
"mirrors should be bolted on" ... "and made as separate parts (3D blender asset needed)").

    python3 Tools/vehicles/mirrors.py [--out Data/Vehicles] [--check]

The models are made in Blender by Tools/vehicles/blender/mirrors.py into Data/Vehicles/_mirrors/
mirror_<kind>_<L|R>.glb, with mirrors.json beside them giving each one's pivot, bolts, style and what it hangs
on. For each kind there this writes:

  * parts/mirrorL.glb and parts/mirrorR.glb: her model, named as the place;
  * her `mirrorL` and `mirrorR` places in vehicle.json (where Dead Iron's own were, or before her vehicle
    upgrades for a kind Dead Iron gave none: the Colossus), marked "maker": "mirrors": bolted (the torque
    wrench, two bolts a foot plate), on the cab side, pillar or wing it stands on, with their weight;
  * Data/Shop/prices.json: the parts book's "Door mirror" family (lorry, screen and wing mirrors) and each
    kind's mirrorL/mirrorR slots. The parts book's "doors" group already takes mirror*.

Run after Tools/vehicles/export_vehicles.py (which runs it) and after the Blender script; running it twice
changes nothing. --check (CI) fails if any file is not as it would write it, a mirror has no model, or a
mirror is held by fewer than two bolts or by anything but bolts.
"""
import argparse, json, os, re, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'wear'))
import bake_wear  # noqa: E402  (its baked_from: a part's wear bake is still what this wrote)

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
MODELS = os.path.join(ROOT, 'Data', 'Vehicles', '_mirrors')
MAKER = 'mirrors'
SIDES = {'L': 'Left', 'R': 'Right'}
# The parts book: each style's name part, its weight (kg) and price (pounds, before the shop's `scale`).
STYLES = {
    'lorry': ('door mirror', 4.0, 45),
    'screen': ('door mirror', 1.5, 25),
    'wing': ('wing mirror', 1.2, 22),
}
FAMILY = 'mirror'


def r4(v):
    return [round(float(x), 4) + 0.0 for x in v]


def read_glb(path):
    data = open(path, 'rb').read()
    n = struct.unpack('<I', data[12:16])[0]
    return json.loads(data[20:20 + n]), data[20 + n:]


def write_glb(j, rest):
    js = json.dumps(j, separators=(',', ':')).encode()
    while len(js) % 4:
        js += b' '
    return struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(js) + len(rest)) + struct.pack('<II', len(js), 0x4E4F534A) + js + rest


def finishes(out_dir):
    with open(os.path.join(out_dir, 'index.json')) as f:
        return {tag: s['finish'] for tag, s in json.load(f).get('surfaces', {}).items()}


def model(name, pid, kind, finish):
    path = os.path.join(MODELS, name + '.glb')
    if not os.path.exists(path):
        raise SystemExit('mirrors.py: no model %s (run python3.11 Tools/vehicles/blender/mirrors.py)' % os.path.relpath(path, ROOT))
    j, rest = read_glb(path)
    lo, hi, tris = [1e9] * 3, [-1e9] * 3, 0
    for m in j['meshes']:
        for p in m['primitives']:
            a = j['accessors'][p['attributes']['POSITION']]
            lo = [min(lo[k], a['min'][k]) for k in range(3)]
            hi = [max(hi[k], a['max'][k]) for k in range(3)]
            tris += j['accessors'][p['indices']]['count'] // 3
    surfaces = []
    for mat in j.get('materials', []):
        pbr = mat.get('pbrMetallicRoughness', {})
        tag = mat['name']
        surfaces.append({'tag': tag, 'finish': finish.get(tag, tag), 'paintable': tag.startswith('paint'),
                         'color': r4(pbr.get('baseColorFactor', [0.5, 0.5, 0.5, 1])[:3]),
                         'metallic': round(pbr.get('metallicFactor', 0), 3), 'roughness': round(pbr.get('roughnessFactor', 0.7), 3)})
    j = json.loads(json.dumps(j))
    j['nodes'][0]['name'] = pid
    j['meshes'][0]['name'] = pid
    j['asset']['generator'] = 'Dead Iron UE Tools/vehicles/blender/mirrors.py (%s)' % name
    j['extras'] = {'kind': kind, 'part': pid}
    return write_glb(j, rest), lo, hi, tris, surfaces


def plan(out_dir):
    """{path: bytes} for every file this writes, as it should be."""
    finish = finishes(out_dir)
    with open(os.path.join(MODELS, 'mirrors.json')) as f:
        sheet = json.load(f)
    files, styles = {}, {}
    for kind in sorted({m['kind'] for m in sheet.values()}):
        kd = os.path.join(out_dir, kind)
        vpath = os.path.join(kd, 'vehicle.json')
        if not os.path.exists(vpath):
            continue
        with open(vpath) as f:
            v = json.load(f)
        ids = [p['id'] for p in v['parts']]
        for side in ('L', 'R'):
            name = 'mirror_%s_%s' % (kind, side)
            m = sheet[name]
            pid = 'mirror' + side
            data, lo, hi, tris, surfaces = model(name, pid, kind, finish)
            pv = m['pivot']
            what, kg, _ = STYLES[m['style']]
            on = m['on'] if m['on'] in ids else ''
            e = {
                'id': pid, 'group': 'part', 'label': '%s %s' % (SIDES[side], what), 'file': 'parts/%s.glb' % pid,
                'triangles': tris, 'pivot': r4(pv), 'pivotUE': [round(pv[2] * 100, 2), round(-pv[0] * 100, 2), round(pv[1] * 100, 2)],
                'bounds': {'min': r4([lo[k] + pv[k] for k in range(3)]), 'max': r4([hi[k] + pv[k] for k in range(3)])},
                'surfaces': surfaces, 'fixing': 'bolts', 'drawn': 'body', 'mass': kg, 'grip': [0, 0, 0],
                'bolts': [r4(b) for b in m['bolts']], 'boltOut': r4(m['boltOut']), 'on': [on] if on else [], 'under': [], 'open': False, 'addon': False,
                'maker': MAKER,
            }
            if pid in ids:
                # (A mirror on a tilt cab keeps riding it: Tools/vehicles/rebuild/drover_tilt_cab.py.)
                if v['parts'][ids.index(pid)].get('cab'):
                    e['cab'] = True
                v['parts'][ids.index(pid)] = e
            else:
                # (With her own parts, as Dead Iron's would be: before every tool's (engine_parts, running_parts),
                # her vehicle upgrades and a diesel conversion's parts, so each of those tools' runs leaves it put.)
                at = next((i for i, q in enumerate(v['parts']) if (q.get('maker') and q.get('maker') != MAKER) or 'upgrade' in q
                           or (q.get('addon') and q.get('fuel'))), len(v['parts']))
                v['parts'].insert(at, e)
                ids = [p['id'] for p in v['parts']]
            files[os.path.join(kd, 'parts', pid + '.glb')] = data
        files[vpath] = (json.dumps(v, indent=1) + '\n').encode()
        styles[kind] = sheet['mirror_%s_L' % kind]['style']
    # The parts book, edited as text so the file keeps its own layout (as Tools/vehicles/engine_parts.py does).
    sys.path.insert(0, HERE)
    import engine_parts
    from engine_parts import object_span

    def set_members(text, span, members, inner, drop):
        # (As engine_parts' own, but ours go in before engine_parts' members, which it takes out and puts back
        # at the end each run: so each tool's run leaves the other's where it was.)
        theirs = set(engine_parts.FAMILIES) | set(engine_parts.PLACE_FAMILY)
        a, b = span
        lines = [l for l in text[a:b].split('\n') if l.strip()]
        items, i = [], 0
        while i < len(lines):
            m = re.match(r'^\s*"([^"]+)":', lines[i])
            ind = len(lines[i]) - len(lines[i].lstrip())
            j = i + 1
            while j < len(lines) and (len(lines[j]) - len(lines[j].lstrip()) > ind or lines[j].lstrip()[:1] in ('}', ']')):
                j += 1
            items.append((m.group(1) if m else None, '\n'.join(lines[i:j]).rstrip(',')))
            i = j
        items = [it for it in items if it[0] not in drop]
        at = next((k for k, it in enumerate(items) if it[0] in theirs), len(items))
        items[at:at] = [(k, '%s"%s": %s' % (' ' * inner, k, v)) for k, v in members]
        return text[:a] + '\n' + ',\n'.join(t for _, t in items) + '\n' + text[b:]
    ppath = os.path.join(ROOT, 'Data', 'Shop', 'prices.json')
    text = open(ppath).read()
    var = ', '.join('"%s": {"kg": %s, "price": %d}' % (st, kg, price) for st, (_, kg, price) in STYLES.items())
    text = set_members(text, object_span(text, 'families', 1), [(FAMILY, '{"name": "Mirror", "variants": {%s}}' % var)], 2, {FAMILY})
    for kind, style in sorted(styles.items()):
        kspan = object_span(text, kind, 2)
        sub = object_span(text[kspan[0]:kspan[1]], 'slots', 3) if kspan else None
        if not sub:
            continue
        sspan = (sub[0] + kspan[0], sub[1] + kspan[0])
        members = [(pid, '"%s %s"' % (FAMILY, style)) for pid in ('mirrorL', 'mirrorR')]
        text = set_members(text, sspan, members, 4, {'mirrorL', 'mirrorR'})
    files[ppath] = text.encode()
    return files


def faults(files):
    out = []
    for path, data in files.items():
        if not path.endswith('vehicle.json'):
            continue
        v = json.loads(data)
        for p in v['parts']:
            if not p['id'].startswith('mirror'):
                continue
            of = '%s %s' % (v['kind'], p['id'])
            if p.get('fixing') != 'bolts' or len(p.get('bolts') or []) < 2:
                out.append('%s: held by %d %s, not bolted on' % (of, len(p.get('bolts') or []), p.get('fixing')))
            if p.get('maker') != MAKER:
                out.append('%s: not its Blender model (maker %s)' % (of, p.get('maker')))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', default=os.path.join(ROOT, 'Data', 'Vehicles'))
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    files = plan(a.out)
    stale = []
    for path, data in sorted(files.items()):
        old = open(path, 'rb').read() if os.path.exists(path) else None
        if old == data or (path.endswith('.json') and old is not None and json.loads(old) == json.loads(data)) \
                or (path.endswith('.glb') and bake_wear.baked_from(path, data)):
            continue
        stale.append(os.path.relpath(path, ROOT))
        if not a.check:
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, 'wb') as f:
                f.write(data)
    # Every kind's mirrors, after the files are as they should be: bolted, and the Blender model's.
    bad = faults(files)
    # A kind with mirrors this didn't make (Dead Iron's own, screwed on) fails too.
    for vpath in sorted(os.listdir(a.out)):
        vp = os.path.join(a.out, vpath, 'vehicle.json')
        if os.path.exists(vp) and vp not in files:
            v = json.load(open(vp))
            bad += faults({vp: json.dumps(v).encode()})
    if bad:
        print('mirrors.py:\n  ' + '\n  '.join(bad))
        sys.exit(1)
    if a.check:
        if stale:
            print('mirrors.py: not as it would write them (run python3 Tools/vehicles/mirrors.py):\n  ' + '\n  '.join(stale))
            sys.exit(1)
        print('mirrors.py: every truck\'s mirrors bolted on, each its Blender model')
        return
    print('mirrors.py: %d files written' % len(stale))


if __name__ == '__main__':
    main()
