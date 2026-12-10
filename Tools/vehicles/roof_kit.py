#!/usr/bin/env python3
"""
The searchlight and the amber beacons on every truck's roof (the person, 0.13.0 playtest, 9 Dec 2026: "add
searchlight and amber flashing lights as vehicle mods").

    python3 Tools/vehicles/roof_kit.py [--out Data/Vehicles]
    python3 Tools/vehicles/roof_kit.py --check      # fail if any truck's two places aren't as this writes them (CI)

The rebuilt trucks' parts are Blender's, so Tools/vehicle_upgrades/upgrades.py must not be run over them (it
would write every upgrade's old mesh back: Docs/VehicleRebuild.md). This runs only its model and place makers
for these two rows of Data/VehicleUpgrades/upgrades.json, on each kind whose points take them, and puts the
two places into her vehicle.json (in the book's order among her other upgrades; the Scout's old fixed
searchlight is replaced):

  upg_searchlight   a round lamp on a yoke on a post (Tools/vehicle_upgrades/role_models.py searchlight): the
                    post bolted down, the yoke and lamp `moving` meshes that turn to where her driver looks,
                    `search` saying which (Vehicle/DITruckLamps); its dash switch `searchlight`.
  upg_amberBeacons  two amber beacons on the roof's back corners (role_models amber_beacons), their beams going
                    round; their dash switch `beacons`.

Each foot stands on her roof's skin under it (role_models.top_under). Then re-bake their wear
(Tools/vehicles/wear/bake_wear.py <kind> --only upg_searchlight,...): --check takes a baked mesh as this
one (bake_wear.baked_from).
"""
import argparse, json, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'Tools', 'vehicle_upgrades'))
sys.path.insert(0, os.path.join(HERE, 'wear'))
import upgrades as U  # noqa: E402
import bake_wear  # noqa: E402

IDS = ('searchlight', 'amberBeacons')
NO_ENGINE = ('boxtrailer', 'cartrailer', 'sixty')


def made_for(kind, m, book, out):
    """{place id: entry} and {glb path: bytes} for the two on her (those she takes)."""
    pts = json.load(open(os.path.join(out, kind, 'points.json')))['points']
    simf = os.path.join(ROOT, 'Data', 'Sim', 'Vehicles', kind + '.json')
    sim = json.load(open(simf)) if os.path.isfile(simf) else None
    files = {}

    def collect(md, k, pid, colours, out_dir, write):
        files[os.path.join(out_dir, k, 'parts', pid + '.glb')] = md.write(None, k, pid, colours)
        return False
    U.write_glb = collect
    entries = {}
    for uid in IDS:
        u = next(x for x in book['upgrades'] if x['id'] == uid)
        p, why = U.fits(u, kind, pts, kind not in NO_ENGINE, sim)
        if not p:
            continue
        fam = next(f for f in book['families'] if f['id'] == u['family'])
        entry, _, _ = U.place_of(m, u, p, kind, out, False, fam)
        entries[entry['id']] = entry
    return entries, files


def put(m, entries, book):
    """Her parts with these places put in (or replaced), each before the first upgrade later in the book."""
    order = {u['id']: i for i, u in enumerate(book['upgrades'])}
    parts = [q for q in m['parts'] if q['id'] not in entries and not (q.get('upgrade') in IDS)]
    for pid, e in sorted(entries.items(), key=lambda kv: order[kv[1]['upgrade']]):
        at = len(parts)
        for i, q in enumerate(parts):
            if q.get('upgrade') in order and order[q['upgrade']] > order[e['upgrade']]:
                at = i
                break
        parts.insert(at, e)
    return dict(m, parts=parts)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', default=os.path.join(ROOT, 'Data', 'Vehicles'))
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    book = json.load(open(os.path.join(ROOT, 'Data', 'VehicleUpgrades', 'upgrades.json')))
    stale = []
    for kind in sorted(os.listdir(a.out)):
        f = os.path.join(a.out, kind, 'vehicle.json')
        if kind.startswith('_') or not os.path.isfile(f):
            continue
        was = open(f).read()
        m = json.loads(was)
        entries, files = made_for(kind, m, book, a.out)
        now = json.dumps(put(m, entries, book), indent=1) + '\n'
        bad = [] if now == was else ['vehicle.json']
        for path, data in files.items():
            if not (os.path.isfile(path) and (open(path, 'rb').read() == data or bake_wear.baked_from(path, data))):
                bad.append(os.path.basename(path))
                if not a.check:
                    with open(path, 'wb') as fh:
                        fh.write(data)
        if bad and not a.check and now != was:
            with open(f, 'w') as fh:
                fh.write(now)
        print('%-10s %s%s' % (kind, ', '.join(sorted(entries)) or 'takes neither', (' (changed: %s)' % ', '.join(bad)) if bad else ''))
        if bad:
            stale.append(kind)
    if a.check and stale:
        sys.exit('roof kit not as Tools/vehicles/roof_kit.py writes it on: %s (run it, then bake_wear.py on its parts)' % ', '.join(stale))


if __name__ == '__main__':
    main()
