#!/usr/bin/env python3
"""
The engine's smaller parts of fault-finding stage D3 (Docs/EngineFaults.md), put on every engined kind:
her air filter and intake hose, oil pump and relief valve, tank gauze and fuel line, a diesel's injectors,
thermostat, water pump, fan belt and top and bottom hoses, and a petrol engine's distributor, condenser,
points, rotor arm, distributor cap, coil and plug leads.

    python3 Tools/vehicles/engine_parts.py [--check]

Tools/vehicles/blender/engine_parts.py models them in Blender (Data/Vehicles/<kind>/parts/<id>.glb) and
writes what it made to Data/Vehicles/engine_parts.json. This puts them where the game reads them:
  * an entry per part in each kind's vehicle.json ("maker": "engine_parts"), before her addons;
  * the truck sim's slots (Data/Sim/Vehicles/<kind>.json), so the faults on them can be had
    (Sim/Fix/EngineFaults.inl): airFilter, intakeHose, oilFilter, oilPump, reliefValve, tankGauze,
    fuelLine, injectors, thermostat, waterPump, fanBelt, hoseTop, hoseBottom, cylinderHead, and on a
    petrol engine condenser, rotor, distCap, points, leads (her coil and distributor were there);
  * the parts book (Data/Shop/prices.json families and each kind's slots; Data/Shop/shop.json's groups).

Pure Python, no Blender. Running it twice changes nothing. --check says whether everything is as this
would write it (SimTest's CI runs it).
"""
import argparse, json, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
VEH = os.path.join(ROOT, 'Data', 'Vehicles')
SIM = os.path.join(ROOT, 'Data', 'Sim', 'Vehicles')
PRICES = os.path.join(ROOT, 'Data', 'Shop', 'prices.json')
SHOP = os.path.join(ROOT, 'Data', 'Shop', 'shop.json')
MAKER = 'engine_parts'

# The parts book: family -> (name, {variant: (kg, price)}).
FAMILIES = {
    'airFilter': ('Air filter', {'light': (2.0, 18), 'heavy': (3.5, 30)}),
    'intakeHose': ('Intake hose', {'any': (0.5, 6)}),
    'oilFilter': ('Oil filter', {'any': (0.8, 8)}),
    'oilPump': ('Oil pump', {'light': (3.5, 45), 'heavy': (4.5, 70)}),
    'reliefValve': ('Oil pressure relief valve', {'any': (0.3, 8)}),
    'tankGauze': ('Tank gauze', {'any': (0.6, 10)}),
    'fuelLine': ('Fuel line', {'any': (0.9, 8)}),
    'injector': ('Injector', {'diesel': (0.35, 30)}),
    'thermostat': ('Thermostat', {'any': (0.9, 9)}),
    'waterPump': ('Water pump', {'light': (3.0, 40), 'heavy': (3.5, 60)}),
    'fanBelt': ('Fan belt', {'light': (0.2, 6), 'heavy': (0.25, 9)}),
    'hose': ('Radiator hose', {'light': (0.5, 7), 'heavy': (0.7, 10)}),
    'cylinderHead': ('Cylinder head', {'light': (25, 300), 'heavy': (45, 450), 'tank': (60, 600)}),
    'distributor': ('Distributor', {'petrol': (1.6, 40)}),
    'condenser': ('Condenser', {'petrol': (0.06, 4)}),
    'points': ('Contact points', {'petrol': (0.03, 4)}),
    'rotor': ('Rotor arm', {'petrol': (0.02, 3)}),
    'distCap': ('Distributor cap', {'petrol': (0.18, 8)}),
    'coil': ('Ignition coil', {'petrol': (1.2, 18)}),
    'lead': ('Plug lead', {'petrol': (0.05, 2)}),
}

# Each part's place stem -> its family (a variant by her class, or the family's only one).
PLACE_FAMILY = {
    'airFilter': 'airFilter', 'intakeHose': 'intakeHose', 'oilPump': 'oilPump', 'reliefValve': 'reliefValve',
    'tankGauze': 'tankGauze', 'fuelLine': 'fuelLine', 'injector': 'injector', 'thermostat': 'thermostat',
    'waterPump': 'waterPump', 'fanBelt': 'fanBelt', 'hoseTop': 'hose', 'hoseBottom': 'hose', 'distributor': 'distributor',
    'condenser': 'condenser', 'points': 'points', 'rotor': 'rotor', 'distCap': 'distCap', 'coil': 'coil', 'lead': 'lead',
}

# The shop's groups each new place goes in.
GROUPS = {
    'engine': ['airFilter', 'intakeHose', 'oilFilter', 'oilPump', 'reliefValve', 'thermostat', 'waterPump', 'fanBelt', 'hose*', 'cylinderHead'],
    'fuel': ['tankGauze', 'injector'],
    'electrics': ['condenser', 'points', 'rotor', 'distCap', 'lead'],
}

# The truck sim's slots each engined kind gets (place -> family), and a petrol or diesel engine's own.
SLOTS = ['airFilter', 'intakeHose', 'oilFilter', 'oilPump', 'reliefValve', 'tankGauze', 'fuelLine', 'thermostat', 'waterPump',
         'fanBelt', 'hoseTop', 'hoseBottom', 'cylinderHead']
SLOTS_DIESEL = ['injectors']
SLOTS_PETROL = ['condenser', 'rotor', 'distCap', 'points', 'leads']
SLOT_FAMILY = {'hoseTop': 'hose', 'hoseBottom': 'hose', 'injectors': 'injector', 'leads': 'lead'}


def variant(fam, cls, fuel):
    vs = FAMILIES[fam][1]
    if len(vs) == 1:
        return next(iter(vs))
    if cls in vs:
        return cls
    return fuel if fuel in vs else 'heavy'


def r4(v):
    return [round(x, 4) for x in v]


def entry(e):
    pv = e['pivot']
    out = {
        'id': e['id'], 'group': 'part', 'label': e['label'], 'file': 'parts/%s.glb' % e['id'], 'triangles': e['triangles'],
        'pivot': r4(pv), 'pivotUE': [round(pv[2] * 100, 2), round(-pv[0] * 100, 2), round(pv[1] * 100, 2)],
        'bounds': e['bounds'], 'surfaces': e['surfaces'], 'fixing': e['fixing'], 'drawn': 'body', 'mass': e['mass'],
        'grip': e['grip'], 'bolts': e['bolts'], 'on': e['on'], 'under': e['under'], 'open': e['open'], 'addon': False,
    }
    if e.get('swap'):
        out['swap'] = e['swap']
    if e.get('fuel'):
        out['fuel'] = e['fuel']
    out['maker'] = MAKER
    return out


# ---- text edits that keep each file's own layout ------------------------------------------------
def object_span(text, key, indent):
    """The span of `"key": {` ... its closing brace, the key at this many spaces of indent."""
    m = re.search(r'^' + ' ' * indent + re.escape('"%s": {' % key) + r'\s*$', text, re.M)
    if not m:
        return None
    close = re.compile(r'^' + ' ' * indent + r'}', re.M).search(text, m.end())
    return m.end(), close.start()


def set_members(text, span, members, inner, drop):
    """Rewrite the object's members: those named in `drop` out, then `members` ([(key, json text)]) appended."""
    a, b = span
    body = text[a:b]
    lines = [l for l in body.split('\n') if l.strip()]
    keep = []
    i = 0
    while i < len(lines):
        l = lines[i]
        m = re.match(r'^\s*"([^"]+)":', l)
        # A member written over several lines runs until the next line at the same indent.
        j = i + 1
        ind = len(l) - len(l.lstrip())
        while j < len(lines) and (len(lines[j]) - len(lines[j].lstrip()) > ind or lines[j].lstrip()[:1] in ('}', ']')):
            j += 1
        if not (m and m.group(1) in drop):
            keep.append('\n'.join(lines[i:j]).rstrip(','))
        i = j
    keep += ['%s"%s": %s' % (' ' * inner, k, v) for k, v in members]
    return text[:a] + '\n' + ',\n'.join(keep) + '\n' + text[b:]


def plan():
    files = {}
    manifest = json.load(open(os.path.join(VEH, 'engine_parts.json')))
    prices_text = open(PRICES).read()
    prices = json.loads(prices_text)

    # The families, after the existing ones.
    span = object_span(prices_text, 'families', 1)
    fam_members = []
    for fid, (name, vs) in FAMILIES.items():
        var = ', '.join('"%s": {"kg": %s, "price": %d}' % (v, kg, pr) for v, (kg, pr) in vs.items())
        fam_members.append((fid, '{"name": "%s", "variants": {%s}}' % (name, var)))
    prices_text = set_members(prices_text, span, fam_members, 2, set(FAMILIES))

    for kind in sorted(manifest['kinds']):
        es = manifest['kinds'][kind]
        vpath = os.path.join(VEH, kind, 'vehicle.json')
        spath = os.path.join(SIM, kind + '.json')
        v = json.load(open(vpath))
        sim_text = open(spath).read()
        sim = json.loads(sim_text)
        fuel = sim['engine'].get('fuel', 'diesel')
        cls = prices['kinds'][kind].get('class', 'heavy')

        # vehicle.json: hers out, then in again before her addons (a diesel conversion's, her upgrades).
        v['parts'] = [p for p in v['parts'] if p.get('maker') != MAKER]
        # (Before the running gear's parts, which Tools/vehicles/running_parts.py puts back just before her
        # upgrades, so each tool's run leaves the other's where it was.)
        at = next((i for i, p in enumerate(v['parts']) if p.get('maker') == 'running_parts' or p.get('upgrade') or (p.get('addon') and p.get('fuel'))), len(v['parts']))
        v['parts'][at:at] = [entry(e) for e in es]
        files[vpath] = json.dumps(v, indent=1) + '\n'

        # The truck sim's slots.
        want = SLOTS + (SLOTS_PETROL if fuel == 'petrol' else SLOTS_DIESEL)
        members = []
        for s in want:
            fam = SLOT_FAMILY.get(s, s)
            members.append((s, '"%s %s"' % (fam, variant(fam, cls, fuel))))
        span = object_span(sim_text, 'slots', 1)
        sim_text = set_members(sim_text, span, members, 2, set(SLOTS + SLOTS_PETROL + SLOTS_DIESEL))
        # An engine she can be converted to of the other fuel (Docs/DieselConversion.md) has none of her own
        # fuel's places: a diesel no distributor; a petrol engine no injectors.
        for eid, eng in (sim.get('engines') or {}).items():
            efuel = eng.get('engine', {}).get('fuel', 'diesel')
            if efuel == fuel:
                continue
            espan = object_span(sim_text, eid, 3)
            sub = object_span(sim_text[espan[0]:espan[1]], 'slots', 4)
            if not sub:
                continue
            sspan = (sub[0] + espan[0], sub[1] + espan[0])
            gone = SLOTS_PETROL if fuel == 'petrol' else SLOTS_DIESEL
            sim_text = set_members(sim_text, sspan, [(g, 'null') for g in gone], 5, set(SLOTS_PETROL + SLOTS_DIESEL))
        files[spath] = sim_text

        # The parts book: this kind's places.
        stems = []
        for e in es:
            st = re.sub(r'\d+$', '', e['id'])
            if st not in stems:
                stems.append(st)
        kspan = object_span(prices_text, kind, 2)
        sub = object_span(prices_text[kspan[0]:kspan[1]], 'slots', 3)
        sspan = (sub[0] + kspan[0], sub[1] + kspan[0])
        members = [(st, '"%s %s"' % (PLACE_FAMILY[st], variant(PLACE_FAMILY[st], cls, fuel))) for st in stems]
        prices_text = set_members(prices_text, sspan, members, 4, set(PLACE_FAMILY))
    files[PRICES] = prices_text

    shop_text = open(SHOP).read()
    for gid, extra in GROUPS.items():
        m = re.search(r'(\{"id": "%s", "name": "[^"]*", "match": \[)([^\]]*)(\])' % gid, shop_text)
        have = [x.strip().strip('"') for x in m.group(2).split(',') if x.strip()]
        have = [h for h in have if h not in extra] + extra
        shop_text = shop_text[:m.start(2)] + ', '.join('"%s"' % h for h in have) + shop_text[m.end(2):]
    files[SHOP] = shop_text
    return files


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    stale = []
    for path, text in sorted(plan().items()):
        old = open(path).read() if os.path.exists(path) else None
        if old == text:
            continue
        json.loads(text)
        stale.append(os.path.relpath(path, ROOT))
        if not a.check:
            with open(path, 'w') as f:
                f.write(text)
    # Every model the entries name is there.
    manifest = json.load(open(os.path.join(VEH, 'engine_parts.json')))
    missing = [os.path.join(k, 'parts', e['id'] + '.glb') for k, es in manifest['kinds'].items() for e in es
               if not os.path.exists(os.path.join(VEH, k, 'parts', e['id'] + '.glb'))]
    if missing:
        print('engine_parts.py: models missing (run Tools/vehicles/blender/engine_parts.py):\n  ' + '\n  '.join(missing))
        sys.exit(1)
    if a.check:
        if stale:
            print('engine_parts.py: not as it would write them (run python3 Tools/vehicles/engine_parts.py):\n  ' + '\n  '.join(stale))
            sys.exit(1)
        print('engine_parts.py: every engined kind has her engine parts')
        return
    print('engine_parts.py: %d files written' % len(stale))
    for s in stale:
        print('  ' + s)


if __name__ == '__main__':
    main()
