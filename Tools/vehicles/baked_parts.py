#!/usr/bin/env python3
"""
No part that comes off is also baked into a mesh that stays on (the person, 1 Dec 2026, after 0.7.1:
"when I remove the radiator cap the old one is still there - please remove this from the original
models. Same for petrol cap. Check for the oil filler on the engines too").

    python3 Tools/vehicles/baked_parts.py [--out Data/Vehicles]   # take the baked copies out
    python3 Tools/vehicles/baked_parts.py --check                 # fail if any is left (CI)

Three kinds of removable thing are looked for:

1. Her filler caps: the fuel tank's, the radiator's and the oil filler's. Unreal draws each one itself
   (Fix/UDIFillerLook on her, Fix/ADIFillerCap in a hand), unscrews it and puts it back, at her service
   points in Data/Fix/works.json (engine.radiatorCap, engine.oilFiller, filler). Dead Iron drew them as
   part of the truck (view/truck/liveParts.ts), so its export left a brass cap and its wing bar in her
   `fixtures` mesh at each: when the player unscrewed the real cap, that copy stayed. A cap's piece is
   a connected island of triangles standing over the filler point: no wider than a cap (CAP_HALF), its
   middle over the point, rising above the neck's mouth (RISE) and not much higher than a cap is tall.
   The necks the caps screw onto (the radiator's, the engine's, the tank's) are under the point and stay.
   This takes those islands out of every part mesh and out of <kind>_assembled.glb, and puts each mesh's
   new triangle count in vehicle.json (Tools/vehicles/ue_import_vehicles.py imports a mesh again when its
   count has changed).

2. Every part that has a model of its own (vehicle.json, group "part"): no other mesh of hers may hold
   the same triangles (a quarter or more of the part's, at least 8, matched to a millimetre). Parts that
   are never on her together are not compared: the same upgrade slot, one fitted `instead` of the other,
   or one for a petrol engine and the other for a diesel.

3. A deck lorry's ramps (the person, 1 Dec 2026: "there are two sets of ramps on the lomond and the
   wrong ones come down. The slatted ones should move"). Unreal draws her ramps itself, slatted, turning
   about their hinge as they are let down (Haul/UDITruckRamps); Dead Iron drew them stowed upright at her
   tail in her `fixtures` mesh, so they stood there while Unreal's came down. A ramp's piece is a
   connected island standing wholly in the box a stowed ramp takes behind her hinge: across her within
   the ramp's width of Data/Sim/Vehicles/<kind>.json deck.rampX, above the hinge's height and no further
   forward than it (that file's frame is Dead Iron's: z toward her tail; here z is forward).

The export runs this after itself (Tools/vehicles/export_vehicles.py), so a fresh export comes out
clean; running it twice changes nothing. --check changes nothing and fails on anything found.

Frames: vehicle.json's (glTF: metres, y up, x her left, z forward); a part's mesh is about her pivot.
works.json's points are Dead Iron's drawing frame (x her right, -z forward): (x, y, z) there is
(-x, y, -z) here.
"""
import argparse, json, os, struct, sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
from ancillaries import islands, take, write_glb  # noqa: E402

# A cap's piece (m, about her filler point; Dead Iron's caps are 4.5 to 5.8 cm across the body, 6.7 cm
# at the wing bar, about 3.4 to 4.6 cm tall).
CAP_HALF = 0.075    # no wider than this either side of the point
CAP_OFF = 0.02      # its middle no further than this from over the point
CAP_BELOW = 0.03    # its bottom no lower than this under the point
CAP_TOP = 0.07      # its top no higher than this over the point
RISE = 0.012        # its top above the neck's mouth by this at least (the necks stop at the point)
CAP_WIDE = 0.06     # and at least this wide (a neck's lip or a hose clip is smaller)
NEAR = 0.1          # only primitives with a triangle this near a point are looked at

# A dipstick's head (its ring and the stem under it) over her dipstick's tube (works.json engine.dipstick):
# Unreal draws the stick itself and lifts it out (Fix/UDIFillerLook), so the head Dead Iron left in her
# `fixtures` stayed on the tube, a second head (the person, 0.9.0: "The scout has two head to the
# dipstick!"). Narrower than a cap and standing on the tube's mouth; the tube's own flat mouth (at the
# point, no rise) stays.
DIP_HALF = 0.045    # no wider than this either side of the point
DIP_BELOW = 0.012   # its bottom no lower than this under the point
DIP_TOP = 0.08      # its top no higher than this over it

DUP_SHARE, DUP_MIN = 0.25, 8
# The pieces Dead Iron's engine was cut into (Tools/vehicles/ancillaries.py, blender/engine_split.py): the
# assembled model still has it whole.
ENGINE_PIECES = {'engine', 'engineDiesel', 'cylinderHead', 'rockerCover', 'sump', 'oilFilter', 'rearSeal', 'injection', 'fuelPump', 'fuelFilter', 'charging', 'carburettor'}
OVER_SLACK, OVER_SHARE = 0.01, 0.3
# Dead Iron's pieces that stand inside one of our parts and belong there (part stem, mesh stem, triangles),
# judged by looking, 1 Dec 2026: the spring's eye that the shackle's pin goes through, the fan on the water
# pump's pulley (it turns), the crankshaft's rear oil seal behind the clutch.
OVER_KEPT = {('shackle', 'spring', 32), ('waterPump', 'fan', 32), ('clutch', 'rearSeal', 320)}
# The Blender rebuild (7 Dec 2026) turned those pieces again with more sides (kit_refine: the spring's eye 92
# triangles, the fan's hub 128), and its wheels (kit_running build_wheel) carry their own 8 mm centre disc, flat
# against the brake drum's face where the wheel bolts on: the wheel's, and it comes off with it.
OVER_KEPT |= {('shackle', 'spring', 92), ('waterPump', 'fan', 128), ('drum', 'wheel', 764), ('drum', 'wheel', 380)}
# The Surveyor III's locker doors (15 Dec 2026, Tools/vehicles/surveyor3_parts.py) close into the locker body's
# folded frame round each opening: the frame is the body's and stays when a door comes off.
OVER_KEPT |= {('lockerDoorL', 'lockers', 176), ('lockerDoorR', 'lockers', 176)}
# The Morvern Gunner's fuel line (N3a relayout, 17 Dec 2026) runs along its frame's top flange from the trap
# beside its tank to the pump: that flange plate (a 12-triangle box) falls inside the long line's box but is the frame's.
OVER_KEPT |= {('fuelLine', 'fixed', 12)}
COPY_SLACK = 0.004  # m: a listed copy's island is found by its triangle count and its box to this


def is_new(e):
    """A part we made ourselves (not Dead Iron's mesh): its old copy, if Dead Iron drew one, must not stay."""
    return bool(e.get('maker')) or e['id'].rstrip('0123456789') in ('glow', 'plug', 'sumpPlug') or bool(e.get('addon'))


def cap_points(works):
    """Her filler caps' points, in vehicle.json's frame: {"fuelCap": (x, y, z), ...}."""
    eng = works.get('engine') or {}
    out = {}
    for name, d in (('radCap', eng.get('radiatorCap')), ('oilCap', eng.get('oilFiller')), ('fuelCap', works.get('filler')),
                    ('dipstick', eng.get('dipstick'))):
        if d:
            out[name] = np.array([-d[0], d[1], -d[2]], dtype=np.float64)
    return out


# ---- glb ----------------------------------------------------------------------------------------
TYPES = {5126: np.float32, 5125: np.uint32, 5123: np.uint16, 5121: np.uint8}
COMPS = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}
ATTRS = ['POSITION', 'NORMAL', 'TEXCOORD_0', 'TEXCOORD_1', 'TEXCOORD_2', 'COLOR_0']


def read(path):
    raw = open(path, 'rb').read()
    n = struct.unpack('<I', raw[12:16])[0]
    g = json.loads(raw[20:20 + n])
    rest = raw[20 + n:]
    blen = struct.unpack('<I', rest[0:4])[0]
    return g, bytearray(rest[8:8 + blen])


def accessor(g, bin_, i):
    a = g['accessors'][i]
    v = g['bufferViews'][a['bufferView']]
    c = COMPS[a['type']]
    arr = np.frombuffer(bytes(bin_), dtype=TYPES[a['componentType']], count=a['count'] * c,
                        offset=v.get('byteOffset', 0) + a.get('byteOffset', 0))
    return arr.reshape(-1, c).copy() if c > 1 else arr.copy()


def prims_of(g, bin_, mesh=0):
    """A mesh's primitives as ancillaries.py's (attributes and indices as arrays, the material itself)."""
    out = []
    for p in g['meshes'][mesh]['primitives']:
        d = {'material': g['materials'][p['material']] if 'material' in p else {'name': ''}}
        for k, i in p['attributes'].items():
            if k in ATTRS:
                d[k] = accessor(g, bin_, i)
        d['indices'] = accessor(g, bin_, p['indices']).astype(np.uint32).reshape(-1)
        out.append(d)
    return out


def write_raw(path, g, bin_):
    js = json.dumps(g, separators=(',', ':')).encode()
    js += b' ' * ((4 - len(js) % 4) % 4)
    body = bytes(bin_) + b'\0' * ((4 - len(bin_) % 4) % 4)
    with open(path, 'wb') as fh:
        fh.write(struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(body)))
        fh.write(struct.pack('<II', len(js), 0x4E4F534A) + js)
        fh.write(struct.pack('<II', len(body), 0x004E4942) + body)


# ---- finding ------------------------------------------------------------------------------------
def ramp_boxes(deck):
    """Where a stowed ramp stands, in vehicle.json's frame: [(lo, hi), ...] (none if she has no ramps)."""
    if not deck or not deck.get('hinge') or not deck.get('rampLength'):
        return []
    hz, hy = deck['hinge']
    rx, rw, rl = deck.get('rampX', 0.8), deck.get('rampWidth', 0.6), deck['rampLength']
    out = []
    for s in (-1, 1):
        lo = np.array([s * rx - rw / 2 - 0.02, hy - 0.05, -hz - rl * 0.5])
        hi = np.array([s * rx + rw / 2 + 0.02, hy + rl + 0.05, -hz + 0.02])
        out.append((np.minimum(lo, hi), np.maximum(lo, hi)))
    return out


def ramp_islands(pos, tri, boxes):
    """The triangles (numbers) of a primitive that are a stowed ramp: islands wholly in one of the boxes
    (its rails and its slats; the boxes are only the ramp's own width, above her deck, so nothing else of hers fits)."""
    if not len(tri) or not boxes:
        return np.zeros(0, np.int64)
    cen = pos[tri].mean(axis=1)
    if not any(((cen >= lo) & (cen <= hi)).all(axis=1).any() for lo, hi in boxes):
        return np.zeros(0, np.int64)
    out = []
    for isl in islands({'POSITION': pos, 'indices': tri.reshape(-1)}):
        v = pos[tri[isl]].reshape(-1, 3)
        lo, hi = v.min(axis=0), v.max(axis=0)
        for a, b in boxes:
            if (lo >= a).all() and (hi <= b).all():
                out.append(isl)
                break
    return np.concatenate(out) if out else np.zeros(0, np.int64)


def cap_islands(pos, tri, points):
    """The triangles (numbers) of a primitive that are a filler cap over one of the points, and which caps."""
    if not len(tri):
        return np.zeros(0, np.int64), []
    cen = pos[tri].mean(axis=1)
    near = [n for n, c in points.items() if (np.linalg.norm(cen - c, axis=1) < NEAR).any()]
    if not near:
        return np.zeros(0, np.int64), []
    out, which = [], []
    for isl in islands({'POSITION': pos, 'indices': tri.reshape(-1)}):
        v = pos[tri[isl]].reshape(-1, 3)
        lo, hi = v.min(axis=0), v.max(axis=0)
        for n in near:
            c = points[n]
            l, h = lo - c, hi - c
            mid = (l + h) / 2
            if n == 'dipstick':
                if (max(abs(l[0]), abs(h[0]), abs(l[2]), abs(h[2])) <= DIP_HALF and np.hypot(mid[0], mid[2]) <= CAP_OFF
                        and l[1] >= -DIP_BELOW and h[1] <= DIP_TOP and h[1] >= RISE):
                    out.append(isl)
                    which.append(n)
                    break
                continue
            if (max(abs(l[0]), abs(h[0]), abs(l[2]), abs(h[2])) <= CAP_HALF and np.hypot(mid[0], mid[2]) <= CAP_OFF
                    and l[1] >= -CAP_BELOW and h[1] <= CAP_TOP and h[1] >= RISE and max(h[0] - l[0], h[2] - l[2]) >= CAP_WIDE):
                out.append(isl)
                which.append(n)
                break
    return (np.concatenate(out) if out else np.zeros(0, np.int64)), which


def tri_keys(prims, pivot):
    keys = set()
    for p in prims:
        tri = p['indices'].reshape(-1, 3)
        if not len(tri):
            continue
        cen = p['POSITION'][tri].astype(np.float64).mean(axis=1) + pivot
        keys.update(map(tuple, np.round(cen * 1000).astype(np.int64)))
    return keys


def copy_islands(pos, tri, copies):
    """The triangles (numbers) of a primitive that are listed old copies (Data/Vehicles/baked_copies.json:
    an island with the listed triangle count whose box is the listed one), and what each was."""
    if not len(tri) or not copies:
        return np.zeros(0, np.int64), []
    out, which = [], []
    for isl in islands({'POSITION': pos, 'indices': tri.reshape(-1)}):
        v = pos[tri[isl]].reshape(-1, 3)
        lo, hi = v.min(axis=0), v.max(axis=0)
        for c in copies:
            if len(isl) == c['tris'] and (np.abs(lo - c['min']) <= COPY_SLACK).all() and (np.abs(hi - c['max']) <= COPY_SLACK).all():
                out.append(isl)
                which.append(c['of'])
                break
    return (np.concatenate(out) if out else np.zeros(0, np.int64)), which


def copy_islands_whole(pos, tri, copies):
    """As copy_islands, for the assembled model, whose engine is Dead Iron's whole one (not cut into head,
    cover, sump and the rest as the parts are): an island is an old copy when listed copies, cut from it,
    fill its box (each inside it, together reaching its every side)."""
    if not len(tri) or not copies:
        return np.zeros(0, np.int64), []
    out, which = [], []
    for isl in islands({'POSITION': pos, 'indices': tri.reshape(-1)}):
        v = pos[tri[isl]].reshape(-1, 3)
        lo, hi = v.min(axis=0), v.max(axis=0)
        inn = [c for c in copies if (c['min'] >= lo - COPY_SLACK).all() and (c['max'] <= hi + COPY_SLACK).all()]
        if not inn:
            continue
        exact = [c for c in inn if c['tris'] == len(isl) and (np.abs(c['min'] - lo) <= COPY_SLACK).all()
                 and (np.abs(c['max'] - hi) <= COPY_SLACK).all()]
        if exact:   # (the same piece, whole in both: a smaller copy beside it in its box is another island)
            out.append(isl)
            which.append(exact[0]['of'])
            continue
        if sum(c['tris'] for c in inn) < len(isl) / 2:   # (a big piece with a few copies' boxes inside it)
            continue
        ulo = np.min([c['min'] for c in inn], axis=0)
        uhi = np.max([c['max'] for c in inn], axis=0)
        if (np.abs(ulo - lo) <= COPY_SLACK).all() and (np.abs(uhi - hi) <= COPY_SLACK).all():
            out.append(isl)
            which.append(inn[0]['of'])
    return (np.concatenate(out) if out else np.zeros(0, np.int64)), which


def apart(a, b):
    """Two parts never on her at once."""
    if a.get('slot') and a.get('slot') == b.get('slot'):
        return True
    if a['id'] in (b.get('instead') or []) or b['id'] in (a.get('instead') or []):
        return True
    if a.get('fuel') and b.get('fuel') and a['fuel'] != b['fuel']:
        return True
    return False


def overlaps(kind, loaded):
    """Pieces of the meshes that stay on standing wholly inside a part we drew ourselves (its box, OVER_SLACK
    wider) and not small beside it (OVER_SHARE of its longest side at least), less those in OVER_KEPT."""
    base = []
    for oid, (o, prims, piv) in loaded.items():
        if is_new(o):
            continue
        for p in prims:
            tri = p['indices'].reshape(-1, 3)
            if not len(tri):
                continue
            pos = p['POSITION'].astype(np.float64) + piv
            for isl in islands({'POSITION': p['POSITION'], 'indices': p['indices']}):
                w = pos[tri[isl]].reshape(-1, 3)
                base.append((o, w.min(axis=0), w.max(axis=0), len(isl)))
    out = []
    for pid, (e, _, _) in loaded.items():
        # (An upgrade (addon) is fitted over the stock part on purpose: its tyres over the wheel, say.)
        if not is_new(e) or e.get('addon') or e.get('group') != 'part' or 'bounds' not in e:
            continue
        lo = np.array(e['bounds']['min']) - OVER_SLACK
        hi = np.array(e['bounds']['max']) + OVER_SLACK
        big = (hi - lo).max()
        for o, a, b, n in base:
            if apart(e, o) or (pid.rstrip('0123456789'), o['id'].rstrip('0123456789'), n) in OVER_KEPT:
                continue
            if (a >= lo).all() and (b <= hi).all() and (b - a).max() >= OVER_SHARE * big:
                out.append('%s: a piece of %s (%d triangles, %s m) stands inside part %s' % (
                    kind, o['id'], n, ' x '.join('%.3f' % x for x in b - a), pid))
    return out


# ---- work ---------------------------------------------------------------------------------------
def work(folder, kind, works, write, deck=None, copies=None):
    """What is (or was) baked in for one kind: a list of lines."""
    vpath = os.path.join(folder, 'vehicle.json')
    v = json.load(open(vpath))
    points = cap_points(works) if works else {}
    boxes = ramp_boxes(deck)
    found = []
    changed = False
    loaded = {}
    for e in v['parts']:
        path = os.path.join(folder, e['file'])
        if not os.path.exists(path):
            continue
        g, bin_ = read(path)
        prims = prims_of(g, bin_)
        piv = np.array(e.get('pivot', [0, 0, 0]), dtype=np.float64)
        loaded[e['id']] = (e, prims, piv)
        # (A surface whose every triangle was an old copy has gone from the model: so from its list.)
        tags = {q['material'].get('name') for q in prims if q['indices'].size}
        if e.get('surfaces') and not {f['tag'] for f in e['surfaces']} <= tags:
            if write:
                e['surfaces'] = [f for f in e['surfaces'] if f['tag'] in tags]
                changed = True
            else:
                found.append('%s: %s lists surfaces its model no longer has (%s)' % (kind, e['id'], ', '.join(sorted({f['tag'] for f in e['surfaces']} - tags))))
        mine = [dict(c, min=np.array(c['min']) - piv, max=np.array(c['max']) - piv) for c in (copies or []) if c['mesh'] == e['id']]
        if not points and not boxes and not mine:
            continue
        local = {n: c - piv for n, c in points.items()}
        lboxes = [(lo - piv, hi - piv) for lo, hi in boxes] if e.get('group') != 'part' else []
        kept, gone = [], 0
        for p in prims:
            tri = p['indices'].reshape(-1, 3)
            caps, which = cap_islands(p['POSITION'].astype(np.float64), tri, local)
            ramps = ramp_islands(p['POSITION'].astype(np.float64), tri, lboxes)
            olds, of = copy_islands(p['POSITION'].astype(np.float64), tri, mine)
            if len(ramps):
                found.append('%s: stowed ramps baked into %s (%d triangles, %s)' % (kind, e['id'], len(ramps), p['material']['name']))
                caps = np.union1d(caps, ramps).astype(np.int64)
            if which:
                found.append('%s: %s cap baked into %s (%d triangles, %s)' % (kind, '/'.join(sorted(set(which))), e['id'], len(caps) - len(ramps), p['material']['name']))
            for f in sorted(set(of)):
                found.append('%s: old %s baked into %s (%d pieces, %s)' % (kind, f, e['id'], of.count(f), p['material']['name']))
            caps = np.union1d(caps, olds).astype(np.int64)
            if len(caps):
                gone += len(caps)
                keep = np.setdiff1d(np.arange(len(tri)), caps)
                kept.append(take(p, keep) if len(keep) else {'material': p['material'], 'indices': np.zeros(0, np.uint32)})
            else:
                kept.append(p)
        if gone and write:
            write_glb(path, g['nodes'][0].get('name', e['id']), kept, g)
            e['triangles'] = int(sum(q['indices'].size for q in kept) // 3)
            # (A surface whose every triangle went is no longer in the mesh: the import matches the two lists.)
            left = {q['material']['name'] for q in kept if q['indices'].size}
            e['surfaces'] = [x for x in e.get('surfaces', []) if x.get('tag') in left]
            pts = np.concatenate([q['POSITION'] for q in kept if q['indices'].size])
            # (The box as Dead Iron drew it stays as wholeBounds: the tools that place our parts by it, a
            # universal joint at its shaft's end say, keep them where they were.)
            e.setdefault('wholeBounds', e['bounds'])
            e['bounds'] = {'min': [round(float(x), 4) + 0.0 for x in pts.min(axis=0) + piv], 'max': [round(float(x), 4) + 0.0 for x in pts.max(axis=0) + piv]}
            v['triangles'] = int(v.get('triangles', 0)) - gone
            loaded[e['id']] = (e, kept, piv)
            changed = True
    # The whole truck in one file (the cab-view tests and the radio's cab sets ray it): the same caps out.
    apath = os.path.join(folder, '%s_assembled.glb' % kind)
    if (points or boxes or copies) and os.path.exists(apath):
        g, bin_ = read(apath)
        dirty = False
        for node in g['nodes']:
            if 'mesh' not in node:
                continue
            t = np.array(node.get('translation', [0, 0, 0]), dtype=np.float64)
            local = {n: c - t for n, c in points.items()}
            # (Only the meshes that stay on her: a part's own model is never a stowed ramp.)
            part = next((q for q in v['parts'] if q['id'] == node.get('name')), None)
            nboxes = [(lo - t, hi - t) for lo, hi in boxes] if part is None or part.get('group') != 'part' else []
            for p in g['meshes'][node['mesh']]['primitives']:
                pos = accessor(g, bin_, p['attributes']['POSITION']).astype(np.float64)
                ia = g['accessors'][p['indices']]
                tri = accessor(g, bin_, p['indices']).reshape(-1, 3)
                caps, which = cap_islands(pos, tri, local)
                ramps = ramp_islands(pos, tri, nboxes)
                # (Her engine is whole here: its copies are listed against the pieces it was cut into.)
                inside = {node.get('name')} | (ENGINE_PIECES if node.get('name') == 'engine' else set())
                mine = [dict(c, min=np.array(c['min']) - t, max=np.array(c['max']) - t) for c in (copies or []) if c['mesh'] in inside]
                olds, of = copy_islands_whole(pos, tri, mine)
                if len(ramps):
                    caps = np.union1d(caps, ramps).astype(np.int64)
                if len(caps):
                    found.append('%s: %s baked into the assembled %s (%d triangles)' % (kind, ' and '.join(([('/'.join(sorted(set(which))) + ' cap')] if which else []) + (['stowed ramps'] if len(ramps) else [])), node.get('name'), len(caps)))
                if len(olds):
                    found.append('%s: old %s baked into the assembled %s (%d pieces)' % (kind, '/'.join(sorted(set(of))), node.get('name'), len(of)))
                    caps = np.union1d(caps, olds).astype(np.int64)
                if not len(caps):
                    continue
                if not write:
                    continue
                # The kept triangles written over the old index list, in its own place (it only gets shorter).
                keep = np.delete(tri, caps, axis=0).reshape(-1).astype(TYPES[ia['componentType']])
                bv = g['bufferViews'][ia['bufferView']]
                at = bv.get('byteOffset', 0) + ia.get('byteOffset', 0)
                b = keep.tobytes()
                bin_[at:at + len(b)] = b
                ia['count'] = int(keep.size)
                ia.pop('min', None)
                ia.pop('max', None)
                dirty = True
        if dirty:
            write_raw(apath, g, bin_)
    # Every part with a model of its own: not in another mesh of hers as well.
    keys = {pid: tri_keys(prims, piv) for pid, (e, prims, piv) in loaded.items()}
    for pid, (e, prims, piv) in loaded.items():
        if e.get('group') != 'part' or len(keys[pid]) < DUP_MIN:
            continue
        for oid, (o, _, _) in loaded.items():
            if oid == pid or apart(e, o):
                continue
            n = len(keys[pid] & keys[oid])
            if n >= DUP_MIN and n >= DUP_SHARE * len(keys[pid]):
                found.append('%s: part %s also baked into %s (%d of its %d triangles)' % (kind, pid, oid, n, len(keys[pid])))
    # Every part we drew ourselves: no piece of a mesh that stays on standing inside it.
    for line in overlaps(kind, loaded):
        if write:
            print('STILL OVER (list it in find_baked_copies.py, or in OVER_KEPT if it belongs): ' + line)
        else:
            found.append(line)
    if changed:
        with open(vpath, 'w') as fh:
            fh.write(json.dumps(v, indent=1) + '\n')
        ipath = os.path.join(os.path.dirname(folder), 'index.json')
        if os.path.exists(ipath):
            idx = json.load(open(ipath))
            if kind in idx.get('kinds', {}):
                idx['kinds'][kind]['triangles'] = v['triangles']
                with open(ipath, 'w') as fh:
                    json.dump(idx, fh, indent=1)
                    fh.write('\n')
    return found


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--out', default=os.path.join(ROOT, 'Data', 'Vehicles'))
    ap.add_argument('--check', action='store_true', help='change nothing; fail if any removable part is baked in')
    a = ap.parse_args()
    works = json.load(open(os.path.join(ROOT, 'Data', 'Fix', 'works.json')))
    cpath = os.path.join(a.out, 'baked_copies.json')
    copies = json.load(open(cpath))['kinds'] if os.path.exists(cpath) else {}
    found, kinds = [], 0
    for kind in sorted(os.listdir(a.out)):
        folder = os.path.join(a.out, kind)
        if not os.path.isfile(os.path.join(folder, 'vehicle.json')):
            continue
        kinds += 1
        spath = os.path.join(ROOT, 'Data', 'Sim', 'Vehicles', kind + '.json')
        deck = json.load(open(spath)).get('deck') if os.path.exists(spath) else None
        found += work(folder, kind, works.get(kind), not a.check, deck, copies.get(kind))
    for line in found:
        print(('BAKED IN: ' if a.check else 'taken out: ') + line)
    if a.check:
        if found:
            sys.exit('%d removable part(s) baked into a mesh that stays on: run python3 Tools/vehicles/baked_parts.py' % len(found))
        print('%d kinds: no filler cap, stowed ramp or removable part baked into another mesh' % kinds)


if __name__ == '__main__':
    main()
