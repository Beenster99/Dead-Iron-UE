#!/usr/bin/env python3
"""Workshop manual data for one vehicle kind, from the game's own data.

Everything a page says comes from what the game runs on:
  Data/Vehicles/<kind>/vehicle.json   parts, fixings, bolts, mass, what is in the way (on/under), bonnet
  Sim/Workshop/PartsRegister          the torque rule (SpecTorque) and the tool rule (ToolFor), copied below
  Sim/Fix/Faults + Diagnosis          which faults it can have, what each does and how it is put right
                                      (read through Tools/manual/dump_faults.cpp, built with g++)
  Data/Diagnosis/*.json               the fault-finding board's symptoms, checks and suspects
  Data/VehicleUpgrades/upgrades.json  the upgrades its vehicle.json carries
  Data/Shop/prices.json               part families and variants (for the manifest's specifications; no prices are printed)
  Data/Kit/items.json                 tool names and hot bar keys

Usage: python3 Tools/manual/manual_data.py scout build/manual/scout/data.json
"""
import json, os, subprocess, sys

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))


def load(p):
    with open(os.path.join(REPO, p)) as f:
        return json.load(f)


def only_variant(kind):
    """The V3 variant that replaced its base kind (Data/V3/pilot.json "only": true, e.g. the Carrick Surveyor III
    is the only Surveyor since 15 Dec 2026): its book carries the variant's name and description, or None."""
    p = os.path.join(REPO, 'Data', 'V3', 'pilot.json')
    if not os.path.exists(p):
        return None
    for var in load('Data/V3/pilot.json').get('variants', {}).values():
        if var.get('kind') == kind and var.get('only'):
            return var
    return None


def book_name(kind, v):
    """(name, about) for a kind's book: the vehicle's own, or its only variant's."""
    about = load('Data/Vehicles/index.json')['kinds'][kind]['name']
    var = only_variant(kind)
    if var:
        about = var['name']
        return about.split(':', 1)[0].strip(), about
    return v['name'].split(':', 1)[0].strip(), about


# ---- The chapters: which of its parts each covers (body panels left out by the person's ask) ----------------
# A part list may end in '*': every part of that name with a number (plug0, plug1, ...). A job or chapter with
# none of its parts on a vehicle is left out of that vehicle's book. {engine} in a blurb becomes "the diesel six".
CHAPTERS = [
    ('engine', 'Engine', '{Engine}, its head, sump, oil pump and seals.', [
        ('engine', ['engine']), ('cylinderHead', ['cylinderHead']), ('rockerCover', ['rockerCover']),
        ('sump', ['sump']), ('sumpPlug', ['sumpPlug']), ('oilFilter', ['oilFilter']), ('oilPump', ['oilPump']),
        ('reliefValve', ['reliefValve']), ('rearSeal', ['rearSeal'])]),
    ('cooling', 'Cooling', 'Radiator, hoses, thermostat, water pump, fan and belt.', [
        ('radiator', ['radiator']), ('hoses', ['hoseTop', 'hoseBottom']), ('thermostat', ['thermostat']),
        ('waterPump', ['waterPump']), ('fan', ['fan']), ('fanBelt', ['fanBelt'])]),
    ('fuel', 'Fuel and air', '{fuelBlurb}', [
        ('carburettor', ['carburettor']), ('injection', ['injection']), ('injectors', ['injector*']),
        ('fuelPump', ['fuelPump']), ('fuelFilter', ['fuelFilter']),
        ('fuelLine', ['fuelLine']), ('tankGauze', ['tankGauze']), ('airFilter', ['airFilter']),
        ('intakeHose', ['intakeHose'])]),
    ('ignition', 'Ignition', 'Coil, distributor, cap, rotor, points, condenser, leads and plugs.', [
        ('coil', ['coil']), ('distributor', ['distributor']), ('distCap', ['distCap']), ('rotor', ['rotor']),
        ('points', ['points']), ('condenser', ['condenser']), ('leads', ['lead*']),
        ('plugs', ['plug*'])]),
    ('glow', 'Glow plugs', 'A diesel has no ignition: a glow plug in each cylinder warms it for a cold start.', [
        ('glowPlugs', ['glow*'])]),
    ('transmission', 'Clutch, gearbox and shafts', 'Gearbox, clutch, release bearing, propeller shafts and their joints.', [
        ('gearbox', ['gearbox']), ('clutch', ['clutch']), ('releaseBearing', ['releaseBearing']),
        ('shafts', ['shaft*']), ('joints', ['joint*'])]),
    ('axles', 'Axles, hubs and springs', '{axleBlurb}', [
        ('axles', ['axle*']), ('halfShafts', ['halfShaft*']),
        ('hubs', ['hub*']), ('springs', ['spring*']),
        ('shackles', ['shackle*']),
        ('dampers', ['damper*'])]),
    ('brakes', 'Brakes', 'Drums, shoes, hoses and the master cylinder.', [
        ('drums', ['drum*']), ('shoes', ['shoes*']),
        ('brakeHoses', ['brakeHose*']),
        ('masterCylinder', ['masterCylinder'])]),
    ('steering', 'Steering', 'The steering box and track rod ends.', [
        ('steeringBox', ['steeringBox']), ('trackRodEnds', ['trackRodEnd*'])]),
    ('hitch', 'Drawbar and hitch', 'What it is towed by: the drawbar, its hitch eye and the jockey wheel.', [
        ('drawbar', ['drawbar']), ('hitch', ['hitch']), ('jockey', ['jockey'])]),
    ('electrics', 'Electrics and lamps', 'Starter, dynamo, control box, fuses, earth strap, lamps and bulbs.', [
        ('starter', ['starter']), ('charging', ['charging']), ('regulator', ['regulator']),
        ('fuseBox', ['fuseBox']), ('fuses', ['fuse*']), ('earthStrap', ['earthStrap']),
        ('lamps', ['lampL', 'lampR']), ('bulbs', ['bulbL', 'bulbR'])]),
    ('wheels', 'Wheels and tyres', 'Taking a wheel off, and what can be wrong with one.', [
        ('wheels', ['wheel*'])]),
]
NUMBERS = {1: 'single', 2: 'twin', 3: 'three', 4: 'four', 5: 'five', 6: 'six', 8: 'eight'}

# Fault slots (Sim/Fix/Faults) to the job that mends them.
SLOT_JOB = {
    'battery': 'starter', 'starter': 'starter', 'fuelFilter': 'fuelFilter', 'engine': 'engine', 'coil': 'coil',
    'points': 'points', 'distCap': 'distCap', 'plugs': 'plugs', 'carburettor': 'carburettor', 'gearbox': 'gearbox',
    'axleRear': 'shoes', 'wheel0': 'wheels', 'wheel1': 'wheels', 'wheel2': 'wheels', 'wheel3': 'wheels',
    'sumpPlug': 'sumpPlug', 'oilFilter': 'oilFilter', 'rockerCover': 'rockerCover', 'sump': 'sump',
    'rearSeal': 'rearSeal', 'cylinderHead': 'cylinderHead', 'radiator': 'radiator', 'airFilter': 'airFilter',
    'intakeHose': 'intakeHose', 'oilPump': 'oilPump', 'reliefValve': 'reliefValve', 'fuelLine': 'fuelLine',
    'tankGauze': 'tankGauze', 'condenser': 'condenser', 'rotor': 'rotor', 'leads': 'leads',
    'distributor': 'distributor', 'thermostat': 'thermostat', 'waterPump': 'waterPump', 'fanBelt': 'fanBelt',
    'hoseTop': 'hoses', 'charging': 'charging', 'regulator': 'regulator', 'fuses': 'fuses', 'bulbs': 'bulbs',
    'earthStrap': 'earthStrap', 'clutch': 'clutch', 'releaseBearing': 'releaseBearing', 'joints': 'joints',
    'hubs': 'hubs', 'halfShafts': 'halfShafts', 'brakes': 'shoes', 'brakeHoses': 'brakeHoses',
    'masterCylinder': 'masterCylinder', 'trackRodEnds': 'trackRodEnds', 'steeringBox': 'steeringBox',
    'springs': 'springs', 'dampers': 'dampers', 'shackles': 'shackles', 'glowPlugs': 'glowPlugs',
}
# Faults in fitted kit (winch, crane, power take-off, trailer gear): told with the upgrades, not a job.
KIT_WORDS = ('Winch', 'Pto', 'Crane', 'Leg', 'AirLine', 'KitFuse', 'TowEye', 'TrailerPlug')
# Faults whose own slot is elsewhere but are best mended at another job.
FAULT_JOB = {'emptyTank': 'fuelFilter', 'airInLine': 'fuelFilter', 'waterInFilter': 'fuelFilter',
             'drownedEngine': 'plugs', 'fouledPlugs': 'plugs', 'stuckBrakes': 'shoes', 'slackHandbrake': 'shoes',
             'lowAxleOil': 'axles', 'weakLiftPump': 'fuelPump', 'perishedHose': 'hoses'}
# A diesel's faults in the same slots are mended at its own jobs.
DIESEL_SLOT_JOB = {'plugs': 'glowPlugs', 'glow': 'glowPlugs', 'carburettor': 'injection', 'injection': 'injection',
                   'injectors': 'injectors'}

# Supplies a part takes as it goes back on (Docs/OilLeaks.md).
SUPPLIES = {'sumpPlug': 'copperWasher', 'rockerCover': 'rockerGasket', 'sump': 'sumpGasket',
            'cylinderHead': 'headGasketSet'}

# A petrol engine: the shared fault text says diesel in a few places (it is written for every kind).
PETROL_WORDS = [("pour in diesel from a jerry can", "pour in petrol from a jerry can"),
                ("Take her fuel cap off and pour in diesel", "Take its fuel cap off and pour in petrol")]

# Body panels and the like: any part that no chapter takes (worked out per vehicle in main).


def spec_torque(p):
    """Sim/Workshop/PartsRegister.cpp SpecTorque."""
    if p.get('fixing') != 'bolts' or not p.get('bolts'):
        return 0
    if 'wheel' in p:
        return 350
    if 'eye' in p:
        return 120
    m = p.get('mass', 0)
    return 90 if m >= 40 else 50 if m >= 10 else 25


def dump_faults(kind, out_dir):
    exe = os.path.join(out_dir, 'dump_faults')
    d = os.path.join(REPO, 'Source', 'DeadIron')
    s = os.path.join(d, 'Sim')
    srcs = ['Vehicle/SimJson.cpp', 'Vehicle/VehicleSpec.cpp', 'Vehicle/Driveline.cpp', 'Vehicle/Engine.cpp',
            'Vehicle/Truck.cpp', 'Fix/FixSpec.cpp', 'Fix/Faults.cpp', 'Fix/Service.cpp', 'Fix/Diagnosis.cpp']
    if not os.path.exists(exe):
        subprocess.check_call(['g++', '-std=c++17', '-O1', '-I' + s, '-I' + d,
                               os.path.join(os.path.dirname(__file__), 'dump_faults.cpp')]
                              + [os.path.join(s, x) for x in srcs] + ['-o', exe])
    return json.loads(subprocess.check_output([exe, kind], cwd=REPO))


def dump_removal(kind, out_dir):
    """What comes off first for every part, by the game's own teardown rules (Sim/Manuals/Removal.h)."""
    exe = os.path.join(out_dir, 'dump_removal')
    d = os.path.join(REPO, 'Source', 'DeadIron')
    s = os.path.join(d, 'Sim')
    subprocess.check_call(['g++', '-std=c++17', '-O1', '-I' + s, '-I' + d,
                           os.path.join(os.path.dirname(__file__), 'dump_removal.cpp')]
                          + [os.path.join(s, x) for x in ('Manuals/Removal.cpp', 'Workshop/PartsRegister.cpp', 'Vehicle/SimJson.cpp')]
                          + ['-o', exe])
    return json.loads(subprocess.check_output([exe, kind], cwd=REPO))


def main(kind, out):
    out_dir = os.path.dirname(os.path.abspath(out))
    os.makedirs(out_dir, exist_ok=True)
    v = load(f'Data/Vehicles/{kind}/vehicle.json')
    parts = {p['id']: p for p in v['parts']}
    sim = load(f'Data/Sim/Vehicles/{kind}.json')
    prices = load('Data/Shop/prices.json')
    kit = {i['id']: i for i in load('Data/Kit/items.json')['items']}
    hotbar = load('Data/Kit/items.json')['hotbar']
    fd = dump_faults(kind, out_dir)
    removal = dump_removal(kind, out_dir)
    faults = {f['id']: f for f in fd['faults'] if f['applies'] and f['modelled']}
    diag = {g['fault']: g for g in fd['diagnoses']}

    charts = [load(f'Data/Diagnosis/{n}.json') for n in ('core', 'engine', 'leaks', 'running')]
    checks = {c['id']: c for ch in charts for c in ch['checks']}
    suspects = {s['fault']: s for ch in charts for s in ch['suspects']}
    symptoms = [s for ch in charts for s in ch['symptoms']]

    def key_of(tool):
        return str((hotbar.index(tool) + 1) % 10) if tool in hotbar else ''

    def tool_name(t):
        return kit[t]['name'] if t in kit else t


    # The vehicle's own working parts: not upgrades, not the parts of a conversion to the other fuel.
    sim = load(f'Data/Sim/Vehicles/{kind}.json')
    trailer = bool(sim.get('trailer'))
    tracked = any(p.get('id') in ('trackPlate', 'roadWheel') for p in v['parts'])
    fuel = '' if trailer else (parts.get('engine', {}).get('fuel') or (sim.get('engine') or {}).get('fuel', 'diesel'))
    own = {k: q for k, q in parts.items() if q.get('group') == 'part' and not q.get('upgrade')
           and not (q.get('addon') and q.get('fuel') and q.get('fuel') != fuel) and not q.get('instead')}

    def expand(names):
        out = []
        for n in names:
            if n.endswith('*'):
                stem = n[:-1]
                out += sorted((k for k in own if k.startswith(stem) and k[len(stem):].isdigit()), key=lambda k: int(k[len(stem):]))
            elif n in own:
                out.append(n)
        return out

    cyl = 0 if trailer else (len(expand(['plug*'])) or len(expand(['glow*'])) or len(expand(['injector*']))
                             or (sim.get('engine') or {}).get('cylinders', 0))
    engine_words = (f'the {fuel} {NUMBERS.get(cyl, str(cyl))}' if cyl else f'the {fuel} engine' if fuel else 'the engine').replace('  ', ' ')
    n_axles = len(expand(['axle*']))
    fill = {'Engine': engine_words[0].upper() + engine_words[1:], 'engine': engine_words,
            'fuelBlurb': ('Carburettor, lift pump, filter, fuel line, tank gauze and the air side.' if fuel == 'petrol' else
                          'Injection pump, injectors, lift pump, filter, fuel line, tank gauze and the air side.'),
            'axleBlurb': (f'{"Both" if n_axles == 2 else "All " + NUMBERS.get(n_axles, str(n_axles))} axles, '
                          'half shafts, wheel bearings, leaf springs, shackles and dampers.' if n_axles > 1 else
                          'The axle, wheel bearings, leaf springs, shackles and dampers.')}

    jobs, chapters, part_job = {}, [], {}
    ci = 0
    for cid, title, blurb, jl in CHAPTERS:
        listed = [(jid, expand(pids)) for jid, pids in jl]
        listed = [(jid, pids) for jid, pids in listed if pids]
        if not listed:
            continue
        ci += 1
        ids = []
        for ji, (jid, pids) in enumerate(listed, start=1):
            for p in pids:
                part_job[p] = jid
            ids.append(jid)
            jobs[jid] = dict(id=jid, chapter=cid, number=f'{ci}.{ji}', parts=pids)
        chapters.append(dict(id=cid, number=ci, title=title, blurb=blurb.format(**fill), jobs=ids, listed=len(jl)))
    BODY = {k for k in own if k not in part_job}

    def job_label(j):
        p = [parts[x] for x in j['parts']]
        if len(p) == 1:
            return p[0]['label']
        lab = p[0]['label']
        for cut in (', front left', ', rear left', ' left', ', left', ' 1', 'Left '):
            lab = lab.replace(cut, '')
        return {'hoses': 'Radiator hoses', 'leads': 'Plug leads', 'plugs': 'Spark plugs', 'shafts': 'Propeller shafts',
                'joints': 'Universal joints', 'axles': 'Axles', 'halfShafts': 'Half shafts',
                'hubs': 'Wheel bearings', 'springs': 'Leaf springs', 'shackles': 'Spring shackles',
                'dampers': 'Dampers', 'drums': 'Brake drums', 'shoes': 'Brake shoes', 'brakeHoses': 'Brake hoses',
                'trackRodEnds': 'Track rod ends', 'fuses': 'Fuses', 'lamps': 'Lamps' if trailer else 'Headlamps', 'bulbs': 'Headlamp bulbs',
                'wheels': 'Wheels and tyres', 'glowPlugs': 'Glow plugs', 'injectors': 'Injectors'}.get(j['id'], lab)

    for jid, j in jobs.items():
        p0 = parts[j['parts'][0]]
        fix = p0.get('fixing', 'hand')
        tool = {'bolts': 'spanner', 'screws': 'screwdriver'}.get(fix, '')
        # What comes off first, in the game's own order (Sim/Manuals/Removal.h), gathered job by job: every
        # part of one job together, at the place the first of them comes in the game's order.
        r = removal.get(j['parts'][0], {})
        if r.get('error'):
            raise SystemExit(f"{kind}: {j['parts'][0]}: {r['error']}")
        groups = {}
        for st in r.get('steps', []):
            how, pid = st.split(':', 1)
            if how == 'off' and pid in j['parts']:
                continue
            key = (how, part_job.get(pid, pid)) if how not in ('open', 'tip') else (how, pid)
            groups.setdefault(key, []).append(pid)
        remove_first, remove_steps = [], []
        for (how, key), pids in groups.items():
            remove_steps += [how + ':' + x for x in pids]
            q = parts.get(pids[0], {'label': 'Cab', 'id': pids[0]})
            remove_first.append(dict(how=how, parts=pids, job=part_job.get(pids[0]) if how == 'off' else None,
                                     label=q['label'], labels=[parts[x]['label'] if x in parts else x for x in pids],
                                     tool={'bolts': 'spanner', 'screws': 'screwdriver'}.get(q.get('fixing', 'hand'), ''),
                                     crane=q.get('mass', 0) > 150))
        before = [x for g in remove_first if g['how'] == 'off' for x in g['parts']]
        corner = [g['parts'][0] for g in remove_first if g['how'] == 'jack'] or ([p0['id']] if p0.get('wheel') is not None and 'wheel' in p0 else [])
        before_jobs = [dict(job=g['job'], part=g['parts'][0]) for g in remove_first if g['how'] == 'off' and g['job'] and g['job'] != jid]
        j.update(
            title=job_label(j),
            labels=[parts[x]['label'] for x in j['parts']],
            fixing=fix, tool=tool, toolName=tool_name(tool) if tool else 'Hands', toolKey=key_of(tool) if tool else '1',
            bolts=len(p0.get('bolts', [])), torque=spec_torque(p0), mass=p0.get('mass', 0),
            bonnet=bool(p0.get('open')), crane=p0.get('mass', 0) > 150, eye='eye' in p0,
            jack=bool(corner), twoHands=p0.get('mass', 0) > 20,
            seconds=round(len(p0.get('bolts', [])) * 1.5),
            before=before_jobs, beforeBody=[parts[b]['label'] for b in before if b in BODY],
            removeFirst=remove_first, removeSteps=remove_steps,
            supply=tool_name(SUPPLIES[p0['id']]) if p0['id'] in SUPPLIES else '',
            faults=[])

    def fuel_words(steps):
        steps = list(steps)
        if fuel == 'petrol':
            for a, b in PETROL_WORDS:
                steps = [x.replace(a, b) for x in steps]
        return steps

    def job_for(fid, f):
        if fuel == 'diesel' and f['slot'] in DIESEL_SLOT_JOB and DIESEL_SLOT_JOB[f['slot']] in jobs:
            return DIESEL_SLOT_JOB[f['slot']]
        j = FAULT_JOB.get(fid) or SLOT_JOB.get(f['slot'])
        if j == 'plugs' and 'plugs' not in jobs and 'glowPlugs' in jobs:
            return 'glowPlugs'
        return j

    # Faults onto jobs, with the board's checks that point at each.
    for fid, f in faults.items():
        jid = job_for(fid, f)
        if not jid or jid not in jobs or fid not in diag:
            continue
        g = diag[fid]
        steps = list(g['steps'])
        steps = fuel_words(steps)
        tests = []
        s = suspects.get(fid)
        if s:
            for cid, ans in s['expect'].items():
                if ans == ['*'] or cid not in checks:
                    continue
                c = checks[cid]
                said = [a['say'] for a in c['answers'] if a['id'] in ans]
                if not said:
                    continue
                tests.append(dict(ask=c['ask'], tool=tool_name(c['tool']) if c.get('tool') else '',
                                  toolKey=key_of(c.get('tool', '')), answer=' or '.join(said)))
        jobs[jid]['faults'].append(dict(id=fid, name=g['name'], symptom=g['symptom'], cheat=g['cheat'],
                                        steps=steps, needs=f['needs'], about=(s or {}).get('part', f['what']),
                                        system=f['system'], tests=tests))
    # A chapter with only a few of its usual jobs on this vehicle says what it does have.
    for c in chapters:
        if len(c['jobs']) < 0.6 * c.pop('listed'):
            t = [jobs[x]['title'] for x in c['jobs']]
            c['blurb'] = (', '.join(t[:-1]) + ' and ' + t[-1].lower() if len(t) > 1 else t[0]) + '.'
    for j in jobs.values():
        j['faults'].sort(key=lambda x: diag[x['id']]['order'])
        j['about'] = next((x['about'] for x in j['faults'] if x['about']), '')

    placed = {x['id'] for j in jobs.values() for x in j['faults']}
    loose = [dict(id=f, name=diag[f]['name'], symptom=diag[f]['symptom'],
                  steps=fuel_words(diag[f]['steps']),
                  kit=any(w.lower() in f.lower() for w in KIT_WORDS))
             for f in faults if f not in placed and f in diag]
    upgrade_faults = [x for x in loose if x['kit']]
    other_faults = [x for x in loose if not x['kit']]

    # Fault finding: the board's symptoms it can show, the checks asked and the suspects.
    ff = []
    for s in symptoms:
        sus = [x for x in suspects.values() if s['id'] in x['symptoms'] and x['fault'] in faults]
        if not sus:
            continue
        cids = []
        for x in sus:
            for cid, a in x['expect'].items():
                if cid in checks and a != ['*'] and cid not in cids:
                    cids.append(cid)
        cids.sort(key=lambda c: checks[c]['order'])
        ff.append(dict(id=s['id'], title=s['title'], say=s['say'],
                       checks=[dict(ask=checks[c]['ask'], why=checks[c]['why'],
                                    tool=tool_name(checks[c]['tool']) if checks[c].get('tool') else '',
                                    toolKey=key_of(checks[c].get('tool', ''))) for c in cids],
                       suspects=[dict(fault=x['fault'], name=diag[x['fault']]['name'] if x['fault'] in diag else x['fault'],
                                      job=job_for(x['fault'], faults[x['fault']]))
                                 for x in sus]))

    # Upgrades it takes.
    ups = {u['id']: u for u in load('Data/VehicleUpgrades/upgrades.json')['upgrades']}
    fams = load('Data/VehicleUpgrades/upgrades.json')['families']
    upgrades = []
    for p in v['parts']:
        if not p.get('upgrade'):
            continue
        u = ups.get(p['upgrade'], {})
        upgrades.append(dict(id=p['id'], upgrade=p['upgrade'], label=p['label'], family=p['family'],
                             familyName=p.get('familyName', ''), about=p.get('about', u.get('about', '')),
                             tier=p.get('tier'), mass=p.get('mass'), point=p.get('pointLabel', ''),
                             slot=p.get('slot', ''), fixing=p.get('fixing'), bolts=len(p.get('bolts', [])),
                             torque=spec_torque(p), requires=p.get('requires', [])))

    # Tools used anywhere in the book.
    used = {'spanner', 'screwdriver', 'jack'}
    for c in checks.values():
        if c.get('tool'):
            used.add(c['tool'])
    tools = [dict(id=t, name=tool_name(t), key=key_of(t))
             for t in kit if t in used]

    diesel = [dict(id=p['id'], label=p['label'], instead=[parts[i]['label'] for i in p['instead'] if i in parts],
                   bolts=len(p.get('bolts', [])), torque=spec_torque(p), mass=p.get('mass', 0),
                   fixing=p.get('fixing'))
              for p in v['parts'] if p.get('fuel') == 'diesel' and p.get('instead')]

    # The parts manifest at the back: every part, its weight, size and what it is.
    FINISH = {'cat_raw_steel': 'bare steel', 'paint': 'painted', 'cat_black_metal': 'black metal', 'cat_rubber': 'rubber',
              'brass': 'brass', 'glass': 'glass', 'lens': 'clear lens', 'ceramic': 'ceramic', 'lens_red': 'red lens',
              'lens_amber': 'amber lens', 'cat_fabric': 'fabric', 'bakelite': 'bakelite', 'alu': 'aluminium', 'label': 'label'}
    chap_of = {jid: j['chapter'] for jid, j in jobs.items()}
    chap_title = {c['id']: c['title'] for c in chapters}
    slots = prices['kinds'][kind]['slots']

    def variant(pid):
        for key in (pid, pid.rstrip('0123456789')):
            if key in slots:
                fam, var = slots[key].split()
                name = prices['families'].get(fam, {}).get('name', fam)
                words = {'light': 'light duty', 'heavy': 'heavy duty', 'tank': 'tank class'}
                return name + ('' if var == 'any' else ', ' + ', '.join(words.get(w, w) for w in var.split('-')))
        return ''

    manifest = []
    for q in v['parts']:
        if q.get('group') != 'part' or (q.get('addon') and not q.get('upgrade') and q.get('fuel') != 'diesel'):
            continue
        b = q['bounds']
        size = [round((b['max'][i] - b['min'][i]) * 1000) for i in (2, 0, 1)]
        if q.get('upgrade'):
            sec = 'Upgrades'
        elif q.get('fuel') == 'diesel' and (q.get('instead') or q.get('as')):
            sec = 'Diesel conversion'
        elif q['id'] in part_job:
            sec = chap_title[chap_of[part_job[q['id']]]]
        elif q['id'] in BODY:
            sec = 'Body and cab'
        else:
            sec = 'Frame and fittings'
        n = len(q.get('bolts', []))
        fx = q.get('fixing')
        fixing = (f'{n} bolt' + ('s' if n != 1 else '')) if fx == 'bolts' and n else \
                 (f'{n} screw' + ('s' if n != 1 else '')) if fx == 'screws' and n else 'by hand'
        fin = []
        for sf in q['surfaces']:
            f = FINISH.get(sf['finish'], sf['finish'].replace('cat_', '').replace('_', ' '))
            if f not in fin:
                fin.append(f)
        spec = variant(q['id']) or variant(q.get('as') or '')
        if q.get('fuel') in ('petrol', 'diesel') and q['fuel'] not in spec.lower():
            spec = (spec + ', ' if spec else '') + q['fuel']
        if q.get('upgrade'):
            spec = q.get('familyName', '') + (f', tier {q["tier"]}' if q.get('tier') else '')
        manifest.append(dict(id=q['id'], label=q['label'], section=sec, mass=q.get('mass', 0), size=size,
                             fixing=fixing, torque=spec_torque(q), spec=spec, finish=', '.join(fin)))

    eng = sim.get('engine') or {}
    name, about = book_name(kind, v)
    data = dict(kind=kind, name=name, fuel=fuel, trailer=trailer, tracked=tracked, about=about, cylinders=cyl, engineWords=engine_words, axleCount=n_axles, mass=v['mass'], wheels=v['wheels'], wheelRadius=v['wheelRadius'],
                allowance=v.get('upgradeAllowanceKg'), engine=eng, chapters=chapters, jobs=jobs,
                faultFinding=ff, upgrades=upgrades, upgradeFaults=upgrade_faults, otherFaults=other_faults, diesel=diesel, sim=dict(gears=sim['gearbox'], fuel=sim['fuelSystem']['capacity'], steering=sim['steering'], volts=sim['electrics']['restVolts'], axles=sim['axles'], brakes=sim['brakes'], idle=eng.get('idleRpm'), maxRpm=eng.get('maxRpm'), torque=eng.get('torqueCurve'), winch=(sim.get('winch') or {}).get('pull')), families=fams, tools=tools, manifest=manifest,
                faultCount=len(faults), partCount=sum(1 for p in v['parts'] if p.get('group') == 'part'))
    with open(out, 'w') as f:
        json.dump(data, f, indent=1)
    print(f'{out}: {len(jobs)} jobs, {sum(len(j["faults"]) for j in jobs.values())} faults placed of {len(faults)}, '
          f'{len(ff)} symptoms, {len(upgrades)} upgrades, {len(tools)} tools')
    missing = [f for f in faults if not any(f == x['id'] for j in jobs.values() for x in j['faults'])]
    if missing:
        print('faults with no job:', missing)


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else 'scout', sys.argv[2] if len(sys.argv) > 2 else 'build/manual/scout/data.json')
