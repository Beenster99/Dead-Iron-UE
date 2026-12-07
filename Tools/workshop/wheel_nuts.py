#!/usr/bin/env python3
"""
Checks every road wheel of every machine has wheel nuts that the game draws and the torque wrench undoes
(the person, 1 Dec 2026: "please add bolts for all of the wheels"). SimTest's CI runs it:

    python3 Tools/workshop/wheel_nuts.py --check     (prints each kind's wheels; exit 1 on any fault)

What it checks:

  wheels     every part with a "wheel" index (Data/Vehicles/<kind>/vehicle.json) is fixed by bolts, drawn as
             a wheel, and has four or more studs on one circle about its axle.
  nuts       the size and torque of each kind's wheel nuts, from the game's own table (WheelNuts in
             Source/DeadIron/Sim/Workshop/PartsRegister.h): within the torque wrench's range
             (TorqueWrench.h Most), and the nut model (Tools/workshop/make_wheel_nut.py, drawn at that size
             by Workshop/DITeardownComponent ShowNuts) big enough to cover the stud Dead Iron's wheel model
             has at each bolt. Drawn smaller (scaled to the stud circle until 1 Dec 2026) it hid inside
             it, and 0.7.1's wheels showed studs but no nuts.
  names      no Unreal code hands a part's FName to the rules by its own spelling (FName::ToString): a
             packaged game spells "wheel0" as "Wheel0" (the FName first made so: the engine crane's
             castor wheels) and the rules then found no wheel ("The Wheel1: nothing to undo there"). Such
             code goes through Vehicle/DIPartIds (DIPartIds::Std), which gives the data's own spelling.
"""
import argparse, glob, json, math, os, re, struct, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
REGISTER_H = os.path.join(ROOT, 'Source', 'DeadIron', 'Sim', 'Workshop', 'PartsRegister.h')
WRENCH_H = os.path.join(ROOT, 'Source', 'DeadIron', 'Sim', 'Workshop', 'TorqueWrench.h')
NUT_PY = os.path.join(ROOT, 'Tools', 'workshop', 'make_wheel_nut.py')
# Kinds that have no road wheels of their own to take off: the Thane runs on tracks (its road wheels are
# copies along the track frame) and the Sixty's twin wheels are drawn (group `wheels`, made in the vehicle
# rebuild: Tools/vehicles/rebuild/sixty_wheels.py) but don't come off: nothing on the trailer does.
NO_WHEELS = {'thane': 'tracks', 'sixty': 'a trailer: its wheels are drawn, none of its parts come off'}
SLACK = 0.0005   # m: the nut's corners may fall this short of the stud's own edge
STUD_NEAR = 0.019   # m: the wheel model's points this near a stud's line are its stud (a heavy truck's is 17 mm across)


def nut_table():
    s = open(REGISTER_H, encoding='utf-8').read()
    m = re.search(r'// WHEEL_NUTS_BEGIN(.*?)// WHEEL_NUTS_END', s, re.S)
    if not m:
        raise SystemExit('wheel_nuts: no WHEEL_NUTS_BEGIN/END table in %s' % REGISTER_H)
    rows = re.findall(r'\{\s*([0-9.]+)\s*,\s*"([^"]+)"\s*,\s*([0-9.]+)\s*,\s*([0-9.]+)\s*\}', m.group(1))
    return [(float(a), t, float(af), float(nm)) for a, t, af, nm in rows]


def wrench_most():
    s = open(WRENCH_H, encoding='utf-8').read()
    return float(re.search(r'Most\s*=\s*([0-9.]+)', s).group(1))


def nut_model():
    s = open(NUT_PY, encoding='utf-8').read()
    v = {k: float(re.search(r'^%s\s*=\s*([0-9.]+)' % k, s, re.M).group(1)) for k in ('AF', 'H_FLANGE', 'H_HEX', 'H_DOME')}
    return v['AF'], v['H_FLANGE'] + v['H_HEX'] + v['H_DOME']


def glb_points(path):
    d = open(path, 'rb').read()
    n = struct.unpack('<I', d[12:16])[0]
    g = json.loads(d[20:20 + n])
    b = d[20 + n + 8:]
    pts = []
    for m in g['meshes']:
        for pr in m['primitives']:
            a = g['accessors'][pr['attributes']['POSITION']]
            bv = g['bufferViews'][a['bufferView']]
            o = bv.get('byteOffset', 0) + a.get('byteOffset', 0)
            stride = bv.get('byteStride', 12)
            for i in range(a['count']):
                pts.append(struct.unpack('<3f', b[o + i * stride:o + i * stride + 12]))
    return pts


def studs(bolts):
    """The axle's axis (least spread), which way is out along it, and the stud circle's radius (as the game's
    StudCircle and DITeardownComponent's WheelStuds)."""
    spread = [max(b[a] for b in bolts) - min(b[a] for b in bolts) for a in range(3)]
    ax = min(range(3), key=lambda a: (spread[a], a))
    radii = [math.sqrt(sum(b[k] ** 2 for k in range(3) if k != ax)) for b in bolts]
    sign = 1.0 if bolts[0][ax] >= 0 else -1.0
    return ax, sign, spread[ax], radii


def check(verbose=True):
    faults = []
    table = nut_table()
    most = wrench_most()
    model_af, model_h = nut_model()
    for af_row in table:
        if af_row[3] > most:
            faults.append('WheelNuts %s: %.0f Nm is over the torque wrench\'s %.0f' % (af_row[1], af_row[3], most))
    for path in sorted(glob.glob(os.path.join(ROOT, 'Data', 'Vehicles', '*', 'vehicle.json'))):
        v = json.load(open(path, encoding='utf-8'))
        kind = v['kind']
        wheels = [p for p in v['parts'] if p.get('group') == 'part' and isinstance(p.get('wheel'), int)]
        if not wheels:
            if kind in NO_WHEELS:
                if verbose:
                    print('%-10s no road wheels to take off (%s)' % (kind, NO_WHEELS[kind]))
                continue
            if v.get('wheels'):
                faults.append('%s: %d wheels on her, but no wheel parts' % (kind, len(v['wheels'])))
            continue
        lines = []
        for p in wheels:
            of = '%s %s' % (kind, p['id'])
            bolts = p.get('bolts') or []
            if p.get('fixing', 'bolts') != 'bolts':
                faults.append('%s: fixed by %s, not wheel nuts' % (of, p.get('fixing')))
            if p.get('drawn') != 'wheel':
                faults.append('%s: drawn "%s", not "wheel" (no nuts drawn on it)' % (of, p.get('drawn')))
            if len(bolts) < 4:
                faults.append('%s: %d studs (four or more)' % (of, len(bolts)))
                continue
            ax, sign, flat, radii = studs(bolts)
            r = sum(radii) / len(radii)
            if flat > 0.002 or max(radii) - min(radii) > 0.003:
                faults.append('%s: its studs are not on one circle about its axle (%.1f mm out of plane, radii %.1f-%.1f mm)'
                              % (of, flat * 1000, min(radii) * 1000, max(radii) * 1000))
            row = next((t for t in table if r <= t[0]), table[-1])
            upto, thread, af, nm = row
            scale = af / model_af
            corner = af / 2 / math.cos(math.pi / 6)
            height = model_h * scale
            # Dead Iron's stud at each bolt: the wheel model's points near it, out past the hub's face.
            worst_r, worst_out = 0.0, 0.0
            pts = glb_points(os.path.join(os.path.dirname(path), p['file']))
            for b in bolts:
                for q in pts:
                    out = (q[ax] - b[ax]) * sign
                    if out < -0.0005:   # (its cap on the hub face, and what stands out past it)
                        continue
                    d = math.sqrt(sum((q[k] - b[k]) ** 2 for k in range(3) if k != ax))
                    if d < STUD_NEAR:
                        worst_r = max(worst_r, d)
                        worst_out = max(worst_out, out)
            if worst_r > corner + SLACK:
                faults.append('%s: its %.0f mm nut (corners %.1f mm out) is smaller than the wheel model\'s stud (%.1f mm): it hides inside it'
                              % (of, af * 1000, corner * 1000, worst_r * 1000))
            lines.append('%s %d x %s, %.0f mm nuts, %.0f Nm (stud circle %.0f mm; model stud %.1f mm wide, %.1f mm proud; nut %.1f mm tall)'
                         % (p['id'], len(bolts), thread, af * 1000, nm, r * 2000, worst_r * 2000, worst_out * 1000, height * 1000))
        if verbose:
            print('%-10s %d wheels' % (kind, len(wheels)))
            for line in lines:
                print('           ' + line)
    # Names: every Std(FName) helper and register lookup goes through DIPartIds.
    bad = re.compile(r'std::string\s+Std\s*\(\s*FName\s+\w+\s*\)\s*\{[^}]*ToString\(\)|Find\(\s*(?:std::string\()?TCHAR_TO_UTF8\(\*(?:\w*Part\w*|Panel|N)\.ToString\(\)\)')
    for src in sorted(glob.glob(os.path.join(ROOT, 'Source', 'DeadIron', '**', '*.cpp'), recursive=True)):
        if os.sep + 'Sim' + os.sep in src:
            continue
        text = open(src, encoding='utf-8', errors='ignore').read()
        for m in bad.finditer(text):
            line = text.count('\n', 0, m.start()) + 1
            faults.append('%s:%d: a part\'s FName goes to the rules by its own spelling: use DIPartIds::Std (Vehicle/DIPartIds.h)'
                          % (os.path.relpath(src, ROOT), line))
    return faults


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[1] if __doc__ else None)
    ap.add_argument('--check', action='store_true', help='exit 1 on any fault (CI)')
    ap.add_argument('--quiet', action='store_true')
    a = ap.parse_args()
    faults = check(verbose=not a.quiet)
    for f in faults:
        print('FAULT ' + f)
    if faults:
        print('wheel_nuts: %d fault(s)' % len(faults))
        return 1 if a.check else 0
    print('wheel_nuts: every road wheel has its nuts')
    return 0


if __name__ == '__main__':
    sys.exit(main())
