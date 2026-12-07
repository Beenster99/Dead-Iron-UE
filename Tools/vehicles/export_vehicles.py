#!/usr/bin/env python3
"""
Exports Dead Iron's vehicles as part meshes for Unreal, and its sound settings.

    python3 Tools/vehicles/export_vehicles.py --dead-iron <checkout of tartanski-cpu/Dead-Iron at 64766a9>
        [--kinds ranger,scout,...] [--out Data/Vehicles] [--any-commit]

Dead Iron draws its vehicles in code (TypeScript, three.js). Rather than copy that code here, this runs
it where it is: the exporter (Tools/vehicles/exporter/*.ts) is copied into the checkout for the run
(tools/.ue-export/, removed afterwards, never committed anywhere) and run with the checkout's own
vitest, which builds each vehicle exactly as the game does and writes:

    Data/Vehicles/<kind>/parts/<part>.glb    one mesh per part, pivot at its hinge, hub or grip
    Data/Vehicles/<kind>/<kind>_assembled.glb every part in place, to look at
    Data/Vehicles/<kind>/vehicle.json        where each part goes and how it comes off
                                             (then Tools/vehicles/ancillaries.py cuts her engine's fittings
                                             out as parts, and running_gear.py works her axles, springs
                                             and propeller shafts in as parts: Dead Iron's stay on)
    Data/Vehicles/index.json                 the kinds, and every surface tag's finish
    Data/Sounds/DeadIron/dead_iron_audio_config.json   Dead Iron's CONFIG.audio, for the MetaSounds

The checkout needs its packages once: `npm install --legacy-peer-deps` in it. Needs Node 20+.
The checkout is only read: the copied exporter is the only thing put in it, and it is removed.
Docs/VEHICLES.md says what is in the files and how Unreal takes them.
"""
import argparse, json, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
PINNED = '64766a9'
# Every vehicle Dead Iron has, but the workshop's engine crane (drawn by a view of its own, view/truck/kelso.ts).
KINDS = ['ranger', 'surveyor', 'carrier', 'drover', 'scout', 'wayfarer', 'colossus', 'sixty', 'thane']
NAMES = {
    'ranger': 'Ranger: ex-army 4x4 cargo truck (the first truck)',
    'surveyor': 'Surveyor: six-wheeled Ranger with a jib',
    'carrier': 'Lomond Carrier: six-wheeled lorry with a deck and ramps',
    'drover': 'Wetherby Drover: six-wheeled forward-control wrecker with a crane',
    'scout': 'Lochaber Scout: short-wheelbase utility 4x4',
    'wayfarer': 'Kintail Wayfarer: four-door wagon, V8 diesel',
    'colossus': 'Strathmore Colossus: ballast tractor',
    'sixty': 'Cromarty Sixty: drawbar low trailer',
    'thane': 'Torridon Thane: tank (tracks as instanced road wheels and plates)',
}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--dead-iron', required=True)
    ap.add_argument('--kinds', default=','.join(KINDS))
    ap.add_argument('--out', default=os.path.join(ROOT, 'Data', 'Vehicles'))
    ap.add_argument('--sounds-out', default=os.path.join(ROOT, 'Data', 'Sounds', 'DeadIron'))
    ap.add_argument('--any-commit', action='store_true', help='run on a checkout that is not at the pinned commit')
    ap.add_argument('--trace', help="also write <kind>.trace.json here: the line of Dead Iron's src/view/truck/*.ts "
                    'that drew each triangle (for Tools/vehicles/find_baked_copies.py)')
    a = ap.parse_args()
    di = os.path.abspath(a.dead_iron)
    head = subprocess.run(['git', '-C', di, 'rev-parse', 'HEAD'], capture_output=True, text=True).stdout.strip()
    if not head.startswith(PINNED) and not a.any_commit:
        sys.exit(f'{di} is at {head[:7] or "?"}, not the pinned {PINNED} (git -C {di} checkout {PINNED}, or --any-commit)')
    if not os.path.isdir(os.path.join(di, 'node_modules', 'vitest')):
        sys.exit(f'run `npm install --legacy-peer-deps` in {di} first')
    kinds = [k for k in a.kinds.split(',') if k]
    out = os.path.abspath(a.out)
    tmp = os.path.join(di, 'tools', '.ue-export')
    if os.path.exists(tmp):
        shutil.rmtree(tmp)
    shutil.copytree(os.path.join(HERE, 'exporter'), tmp)
    with open(os.path.join(tmp, 'vitest.config.ts'), 'w') as fh:
        # (Real hooks and eyes swapped in for Dead Iron's cheap ones as its code loads: exporter/transform.ts.)
        fh.write("import { defineConfig } from 'vitest/config';\n"
                 "import { hooksPlugin } from './transform';\n"
                 "export default defineConfig({ plugins: [hooksPlugin()], test: { include: ['tools/.ue-export/**/*.test.ts'], environment: 'node', testTimeout: 600000 } });\n")
    for k in kinds:
        if os.path.isdir(os.path.join(out, k)):
            shutil.rmtree(os.path.join(out, k))
    env = dict(os.environ, DI_UE_OUT=out, DI_UE_KINDS=','.join(kinds), DI_UE_AUDIO_OUT=os.path.join(os.path.abspath(a.sounds_out), 'dead_iron_audio_config.json'))
    if a.trace:
        os.makedirs(a.trace, exist_ok=True)
        env['DI_TRACE_OUT'] = os.path.abspath(a.trace)
    npx = 'npx.cmd' if os.name == 'nt' else 'npx'
    try:
        r = subprocess.run([npx, 'vitest', 'run', '--config', 'tools/.ue-export/vitest.config.ts', '--disable-console-intercept'], cwd=di, env=env, capture_output=True, text=True)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    summary = [json.loads(line) for line in r.stdout.splitlines() if line.startswith('{"kind"')]
    # (Body panels drawn in a lamp's colour, given paint: export.test.ts lampsTold.)
    for line in r.stdout.splitlines():
        if 'lamp-coloured panel made paint' in line:
            print(line.strip())
    if r.returncode or len(summary) != len(kinds):
        sys.stdout.write(r.stdout[-4000:])
        sys.stderr.write(r.stderr[-4000:])
        sys.exit('export failed')
    # Her engine's fittings cut out of the meshes Dead Iron draws them in, and her axles, springs and propeller
    # shafts, as parts that come off (Dead Iron never takes them off).
    subprocess.run([sys.executable, os.path.join(HERE, 'ancillaries.py'), '--out', out], check=True)
    subprocess.run([sys.executable, os.path.join(HERE, 'running_gear.py'), '--out', out], check=True)
    # Her filler caps are Unreal's own (Fix/DIFillerLook): the copies Dead Iron drew into her fixtures taken out.
    subprocess.run([sys.executable, os.path.join(HERE, 'baked_parts.py'), '--out', out], check=True)
    # Her mirrors: Blender models of their own, bolted on (Tools/vehicles/blender/mirrors.py, mirrors.py).
    subprocess.run([sys.executable, os.path.join(HERE, 'mirrors.py'), '--out', out], check=True)
    # Its windscreen wipers: parts of their own, out of its screen frame (Tools/vehicles/wipers.py, Docs/CabLightsWipers.md;
    # it works on Data/Vehicles and Data/VehiclesRebuild themselves).
    if os.path.abspath(out) == os.path.abspath(os.path.join(HERE, '..', '..', 'Data', 'Vehicles')):
        subprocess.run([sys.executable, os.path.join(HERE, 'wipers.py')], check=True)
    # (Before the upgrades: her allowance counts it.) The Scout's spare wheel a part of its own that goes on as a road wheel (the person, 7 Dec 2026).
    subprocess.run([sys.executable, os.path.join(HERE, 'spare_wheel.py'), '--out', out], check=True)
    # Each kind's fitting points, and the vehicle upgrades her points take as add-on places (Docs/VehicleUpgrades.md).
    subprocess.run([sys.executable, os.path.join(HERE, '..', 'vehicle_upgrades', 'upgrades.py'), '--out', out], check=True)
    # Every exhaust ends in an open pipe, not Dead Iron's shut cylinder (the person, 2 Dec 2026).
    subprocess.run([sys.executable, os.path.join(HERE, 'hollow_exhausts.py'), '--out', out], check=True)
    # And round, not Dead Iron's six- and eight-sided pipes (the person, 7 Dec 2026).
    subprocess.run([sys.executable, os.path.join(HERE, 'round_exhausts.py'), '--out', out], check=True)
    # The Drover's own crane out of her fixtures into moving meshes, so it works from the start (the person, 7 Dec 2026).
    subprocess.run([sys.executable, os.path.join(HERE, 'drover_crane.py'), '--out', out], check=True)
    # The index: every kind there is now (not only those just made), and the surface tags.
    SURFACES = json.load(open(os.path.join(out, 'surfaces.json')))
    os.remove(os.path.join(out, 'surfaces.json'))
    index = {'source': f'tartanski-cpu/Dead-Iron @ {PINNED}', 'kinds': {}, 'surfaces': SURFACES}
    for k in sorted(os.listdir(out)):
        f = os.path.join(out, k, 'vehicle.json')
        if not os.path.isfile(f):
            continue
        m = json.load(open(f))
        index['kinds'][k] = {'name': NAMES.get(k, m.get('name') or k), 'manifest': f'{k}/vehicle.json', 'assembled': f'{k}/{k}_assembled.glb',
                             'parts': len(m['parts']), 'triangles': m['triangles'], 'zFighting': m['zFighting']}
    with open(os.path.join(out, 'index.json'), 'w') as fh:
        json.dump(index, fh, indent=1)
        fh.write('\n')
    for s in summary:
        z = s['zFighting']
        print(f"{s['kind']:9} {s['parts']:3} parts {s['triangles']:6} triangles   z-fighting: {z['found']} found, {z['afterFix']} left ({z['afterFixArea'] * 1e4:.1f} cm²)")


if __name__ == '__main__':
    main()
