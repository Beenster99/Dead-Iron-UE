"""
Cranes and lifting (plan stage V5, Docs/VehicleUpgrades.md "Cranes and lifting"), for
Tools/vehicle_upgrades/upgrades.py: the loading crane, the parts davit, the heavy deck crane, the Surveyor's
hydraulic jib, the wrecker booms, the A-frame, the stabiliser legs and outriggers, and the counterweight.

A crane is drawn in pieces, because it moves:
  * its part (upg_<id>.glb): what is bolted to her and never moves, the base plate and its slewing ring;
  * its moving meshes (upg_<id>_column, _boom, _stage1.., _head): the column turns about the slewing
    ring's upright axis; the boom, its telescopic stages and the head turn with it, the stages run out
    along it, the head rides the last stage's tip. The game (VehicleUpgrades/DITruckCrane) places each
    from vehicle.json's `crane` block and hangs the shed hoist's hook block and chain from the head.
Each is made in its own frame (glTF metres, x her left, y up, z forward) about its own pivot, as it
stands stowed: the column on the base's middle, the boom pointing straight back over her from the
column's top, every stage run in, the head at the last stage's tip. No two faces share a plane in the
stowed crane (stages are set in 14 mm and out 20 mm each), so nothing z-fights as they slide.

Legs (stabiliser legs, outriggers): the part is the box beam across her under her sills; each side's leg
(upg_<id>_legL/_legR) runs out of it and its foot (upg_<id>_footL/_footR, the jack's ram and pad) runs
out with it and down to the ground. The game puts them out when her crane's remote leaves its cradle.
"""
import math

import numpy as np

SURF = 'paint_frame'   # her frame's colour, as every upgrade
STEEL = 'raw_steel'    # slides, pins, sheaves
BLACK = 'black_metal'  # rams
PAD = 'rubber'

# Her drawn parts' triangles (vehicle.json's frame, by part), and the upgrades already made for her: set by
# upgrades.py before a model is made, so each is made to clear what she has where it stands.
HERS = {}
MADE = []


def _her_all():
    parts = list(HERS.values()) + [t for _, t in MADE]
    return np.concatenate(parts) if parts else np.zeros((0, 3, 3))


def _top_near(x, z, r, above):
    """The top of anything of hers within r (across the ground) of (x, z) and higher than `above`."""
    T = _her_all()
    if not len(T):
        return above
    c = T.mean(1)
    lo, hi = T.min(1), T.max(1)
    dx = np.maximum(np.maximum(lo[:, 0] - x, x - hi[:, 0]), 0)
    dz = np.maximum(np.maximum(lo[:, 2] - z, z - hi[:, 2]), 0)
    near = T[(np.hypot(dx, dz) < r) & (hi[:, 1] > above)]
    return float(near[:, :, 1].max()) if len(near) else above


def _free(lo, hi):
    """Whether nothing of hers cuts the box lo..hi."""
    import cab_models
    T = _her_all()
    return not len(T) or not cab_models._tri_box(T, np.array(lo, float), np.array(hi, float)).any()


def _first(o, d):
    """How far along d from o the first of hers is; None if nothing."""
    import cab_models
    T = _her_all()
    return cab_models._first_hit(T, o, d) if len(T) else None


def _floor(x, y, z, half):
    """The top of her floor under a footprint at (x, z), looking down from y; None if none within 1.5 m."""
    import cab_models
    T = _her_all()
    return cab_models.floor_under(T, x, y, z, half) if len(T) else None


def models(Model, part, bounds, r4):
    """The model functions, by upgrade id. Each takes (m, u, p) and returns a dict for upgrades.py
    place_from: model (the part), bolts, on, pivot, moving [(mesh suffix, model, pivot)], and the
    block for vehicle.json (crane or legs)."""

    def bolt(md, bolts, x, y, z):
        md.box(STEEL, (x - 0.012, y, z - 0.012), (x + 0.012, y + 0.014, z + 0.012))
        bolts.append(r4((x, y + 0.007, z)))

    def crane(m, u, p):
        c = u['crane']
        o = u.get('offset') or [0, 0, 0]
        base = c['base']
        bw, bh = c['boom']
        cw = c['column']
        h = base / 2
        twin = bool(c.get('twin'))
        aframe = bool(c.get('aFrame'))
        # (How far either side of its middle its column and cheeks reach, for its standing room.)
        wide = (0.42 + cw / 2 + 0.01) if aframe else max(h, (bw + 0.1 if twin else bw / 2) + 0.05)

        def room(x, y, z):
            return _free((x - wide, y + 0.005, z - h), (x + wide, y + c['post'] + 0.4, z + h))

        x = p['at'][0] + o[0]
        rails = None
        if p['type'] == 'bed':
            # On a bed: at its front, behind her cab, or as far forward as its base and column stand clear
            # of what's fixed there (a rack or lockers behind her cab), back to the middle of her bed; on
            # her floor there.
            z, at = p['at'][2] + p['size'][2] / 2 - h - 0.03, None
            while z > p['at'][2] - 0.01:
                y = _floor(x, p['at'][1] + 0.5, z, (h - 0.02, h - 0.02))
                if y is not None and room(x, y + 0.002, z):
                    at = [x, y + 0.002, z]
                    break
                z -= 0.05
            if at is None:
                at = [x, p['at'][1] + 0.002, p['at'][2] + p['size'][2] / 2 - h - 0.03]
        else:
            # On her chassis rear: its base on a bracket bolted to her back, run back from her rear point
            # until it and its column stand clear of her (her bumper, her tailgate, her own gear), at her
            # rear point's height. Two rails run from the bracket forward to her.
            y = p['at'][1] + o[1] - u['size'][1] / 2 + 0.002
            z, at = p['at'][2] + o[2], None
            while z > p['at'][2] + o[2] - 1.2:
                if room(x, y, z):
                    at = [x, y, z]
                    break
                z -= 0.05
            if at is None:
                at = [x, y, p['at'][2] + o[2]]
            rails = []
            for rx in (-h + 0.08, h - 0.08):
                hits = [_first(np.array([x + rx + ex, y + ey, at[2] + h + 0.001]), np.array([0.0, 0.0, 1.0]))
                        for ex in (-0.031, 0.0, 0.031) for ey in (0.002, 0.015, 0.028)]
                hits = [f for f in hits if f is not None]
                f = min(hits) if hits else None
                if f is not None and 0.01 < f < 1.3:
                    rails.append((rx, f - 0.004))
        at = [round(v, 4) for v in at]
        # Its column is tall enough that its boom swings clear over everything of hers it can turn over (her
        # cab, her bed's sides, what's on her roof): her highest within the boom's swing, then half the
        # boom's depth and its head's sheave under the pin, and 6 cm more.
        swing = c['reach'][0] + 0.3
        top = _top_near(at[0], at[2], swing, at[1] + 0.05)
        post = round(max(c['post'], top + bh / 2 + 0.12 + 0.06 - at[1]), 3)
        rmin, rmax = c['reach']
        n = max(1, int(c.get('stages', 1)))
        tail = 0.25
        lo = rmin - 0.12          # the outer boom's tip
        d = (rmax - rmin) / n     # each stage's travel
        if d > lo + tail - 0.35:
            raise SystemExit('%s: its stages (%d of %.2f m) are longer than its boom holds' % (u['id'], n, d))

        # The base: a plate on her floor (or its bracket), four bolts, and the slewing ring's housing on it.
        md, bolts = Model(), []
        ring = 0.16 if base >= 0.5 else 0.12
        md.box(SURF, (-h, 0.0, -h), (h, 0.03, h))
        for bx in (-h + 0.06, h - 0.06):
            for bz in (-h + 0.06, h - 0.06):
                bolt(md, bolts, bx, 0.03, bz)
        r = min(cw * 0.75 + 0.03, h - 0.02)
        md.box(SURF, (-r, 0.032, -r), (r, ring, r))
        for rx, f in (rails or []):
            md.box(STEEL, (rx - 0.03, 0.003, h + 0.002), (rx + 0.03, 0.027, h + f))

        # The column: up from the ring to under the boom, and the two cheeks either side of the boom that
        # carry its pin. The boom's pin is the crane's pivot up top (the boom hangs about it, half its
        # depth either side).
        col = Model()
        cy0 = ring + 0.004
        under = post - bh / 2 - 0.03
        xs = (-(bw / 2 + 0.05), bw / 2 + 0.05) if twin else (0.0,)
        span = (bw + 0.1 if twin else bw / 2)          # the boom's (booms') half width
        if aframe:
            # Two legs and a cross beam: the A-frame stands over her back, square to her; its boom hangs
            # from the beam's middle.
            for sx in (-1, 1):
                col.box(SURF, (sx * 0.42 - cw / 2, cy0, -cw / 2), (sx * 0.42 + cw / 2, under, cw / 2))
            col.box(SURF, (-0.42 - cw / 2 - 0.004, under + 0.002, -cw / 2 - 0.006), (-span - 0.006, post + bh / 2 + 0.02, cw / 2 + 0.006))
            col.box(SURF, (span + 0.006, under + 0.002, -cw / 2 - 0.006), (0.42 + cw / 2 + 0.004, post + bh / 2 + 0.02, cw / 2 + 0.006))
        else:
            col.box(SURF, (-cw / 2, cy0, -cw / 2), (cw / 2, under, cw / 2))
            col.box(SURF, (-span - 0.006 - 0.035, under + 0.002, -cw / 2 + 0.01), (-span - 0.006, post + bh / 2 + 0.02, cw / 2 - 0.01))
            col.box(SURF, (span + 0.006, under + 0.002, -cw / 2 + 0.01), (span + 0.006 + 0.035, post + bh / 2 + 0.02, cw / 2 - 0.01))
            # (its slewing ram on its side, black)
            col.box(BLACK, (cw / 2 + 0.002, cy0 + 0.05, -0.05), (cw / 2 + 0.07, cy0 + 0.13, 0.05))
        # The pin's ends, proud of the cheeks.
        for sx in (-1, 1):
            col.box(STEEL, (min(sx * (span + 0.043), sx * (span + 0.06)), post - 0.03, -0.03), (max(sx * (span + 0.043), sx * (span + 0.06)), post + 0.03, 0.03))

        # The boom (its pivot on the pin, pointing back along -z), its stages, its head.
        boom = Model()
        for x0 in xs:
            boom.box(SURF, (x0 - bw / 2, -bh / 2, -lo), (x0 + bw / 2, bh / 2, tail))
        stages = []
        for k in range(1, n + 1):
            st = Model()
            i = 0.014 * k
            ls = d + 0.35
            tip = -(lo + 0.02 * k)
            for x0 in xs:
                st.box(STEEL if k == n else SURF, (x0 - bw / 2 + i, -bh / 2 + i, tip), (x0 + bw / 2 - i, bh / 2 - i, tip + ls))
            stages.append(st)
        head = Model()
        tipz = -(lo + 0.02 * n)
        hw = span * 2
        hz0, hz1 = -(rmin + 0.1), tipz - 0.004
        head.box(SURF, (-hw / 2 - 0.02, -bh / 2 - 0.06, hz0), (hw / 2 + 0.02, bh / 2 + 0.03, hz1))
        # the sheave, its rim proud of the head
        head.box(STEEL, (-0.03, -bh / 2 - 0.12, hz0 + 0.02), (0.03, -bh / 2 - 0.058, hz1 - 0.02))

        pin = [at[0], at[1] + post, at[2]]
        moving = [('column', col, at), ('boom', boom, pin)]
        for k, st in enumerate(stages, 1):
            moving.append(('stage%d' % k, st, pin))
        moving.append(('head', head, pin))
        block = {
            'pivot': r4(at), 'post': post, 'reach': [rmin, rmax], 'stages': n, 'travel': round(d, 4),
            'slew': c['slew'], 'momentKgm': c['momentKgm'], 'maxKg': c['maxKg'], 'noLegs': c['noLegs'],
            'rigs': bool(c.get('rigs')),
            # (Where the chain leaves the head, under the boom's pin, m: the hoist's body drop.)
            'drop': round(bh / 2 + 0.12, 4),
            # (The pin's height over the ground she stands on, m: the hook's lowest is a hand's breadth over it.)
            'pinHeight': round(at[1] + post, 4),
            'meshes': {'column': 'column', 'boom': 'boom', 'head': 'head', 'stages': ['stage%d' % k for k in range(1, n + 1)]},
        }
        return {'model': md, 'bolts': bolts, 'on': [], 'pivot': at, 'moving': moving, 'crane': block}

    def legs(m, u, p):
        L = u['legs']
        o = u.get('offset') or [0, 0, 0]
        at = [p['at'][0] + o[0], p['at'][1] + o[1], p['at'][2] + o[2]]
        w, hgt, ln = u['size']
        # Hung under her frame either side, outboard of her chassis rails: the first place (its lane's
        # middle along her, then up to a metre either way), the first height down from her sills and the first
        # inner end (from 0.45 m out) where each side's housing, its leg run out and its jack cut nothing of
        # hers. Its pads stay 18 cm off the ground.
        reach = w / 2 + 0.2
        found = None
        for xi in (0.45, 0.55, 0.65, 0.75):
            for dz in [0] + [s * k / 20 for k in range(1, 21) for s in (-1, 1)]:
                y = at[1]
                while y - hgt / 2 - 0.16 > 0.18:
                    z = at[2] + dz
                    # (each side: its housing and leg, then its jack, whose barrel stands above the leg)
                    if all(_free((min(sx * xi, sx * reach), y - hgt / 2 - 0.16, z - ln / 2 - 0.04),
                                 (max(sx * xi, sx * reach), y + hgt / 2 + 0.02, z + ln / 2 + 0.04))
                           and _free((min(sx * (w / 2), sx * reach), y - hgt / 2 - 0.16, z - 0.24),
                                     (max(sx * (w / 2), sx * reach), y + hgt / 2 + 0.16, z + 0.24)) for sx in (-1, 1)):
                        found = (y, z, xi)
                        break
                    y -= 0.01
                if found:
                    break
            if found:
                break
        xi = 0.45
        if found:
            at[1], at[2], xi = round(found[0], 4), round(found[1], 4), found[2]
        md, bolts = Model(), []
        # Each side's housing, its mounting plate on top.
        for sx in (-1, 1):
            x0, x1 = sorted((sx * (xi + 0.01), sx * (w / 2 - 0.06)))
            md.box(SURF, (x0, -hgt / 2 + 0.03, -ln / 2 + 0.03), (x1, hgt / 2 - 0.03, ln / 2 - 0.03))
            px = sx * (xi + 0.15)
            md.box(SURF, (px - 0.12, hgt / 2 - 0.028, -ln / 2), (px + 0.12, hgt / 2 - 0.004, ln / 2))
            for z in (-ln / 2 + 0.05, ln / 2 - 0.05):
                bolt(md, bolts, px, hgt / 2 - 0.004, z)
        moving = []
        feet = []
        for s, side in ((1, 'L'), (-1, 'R')):
            leg = Model()
            # (the leg: a beam inside the box, its outer end a little proud of it, and the jack's barrel)
            x0, x1 = sorted((s * (xi + 0.04), s * (w / 2 + 0.03)))
            leg.box(SURF, (x0, -hgt / 2 + 0.045, -ln / 2 + 0.045), (x1, hgt / 2 - 0.045, ln / 2 - 0.045))
            jx = s * (w / 2 + 0.09)
            leg.box(SURF, (jx - 0.06, -hgt / 2 - 0.02, -0.06), (jx + 0.06, hgt / 2 + 0.14, 0.06))
            foot = Model()
            foot.box(STEEL, (jx - 0.04, -hgt / 2 - 0.12, -0.04), (jx + 0.04, -hgt / 2 - 0.016, 0.04))
            pad = 0.16 if L['share'] <= 1.0 else 0.22
            foot.box(PAD, (jx - pad, -hgt / 2 - 0.155, -pad), (jx + pad, -hgt / 2 - 0.122, pad))
            moving.append(('leg' + side, leg, at))
            moving.append(('foot' + side, foot, at))
            feet.append(r4((at[0] + jx, at[1] - hgt / 2 - 0.155, at[2])))
        # (Its jacks reach the ground from where she stands, and as much again for a slope.)
        drop = round(max(L['drop'], 2 * (at[1] - hgt / 2 - 0.155)), 3)
        block = {'pivot': r4(at), 'share': L['share'], 'out': L['out'], 'drop': drop, 'feet': feet,
                 'meshes': {'legL': 'legL', 'legR': 'legR', 'footL': 'footL', 'footR': 'footR'}}
        return {'model': md, 'bolts': bolts, 'on': [], 'pivot': at, 'moving': moving, 'legs': block}

    def counterweight(m, u, p):
        o = u.get('offset') or [0, 0, 0]
        w, hgt, ln = u['size']
        # (Low on her front, under her bumper and whatever is bolted to it.)
        at = [p['at'][0] + o[0], p['at'][1] + o[1] - hgt / 2 + 0.002, p['at'][2] + o[2]]
        md, bolts = Model(), []
        md.box(SURF, (-w / 2, 0.0, -ln / 2), (w / 2, 0.012, ln / 2))
        # the blocks, each standing 4 mm apart
        nb = 4
        bwid = (w - 0.1 - 0.004 * (nb - 1)) / nb
        for k in range(nb):
            x0 = -w / 2 + 0.05 + k * (bwid + 0.004)
            md.box(BLACK, (x0, 0.042, -ln / 2 + 0.04), (x0 + bwid, hgt - 0.03, ln / 2 - 0.04))
        md.box(STEEL, (-w / 2 + 0.02, hgt - 0.028, -0.03), (w / 2 - 0.02, hgt - 0.004, 0.03))
        for x in (-w / 2 + 0.03, w / 2 - 0.03):
            for z in (-ln / 2 + 0.03, ln / 2 - 0.03):
                bolt(md, bolts, x, 0.04, z)
        return {'model': md, 'bolts': bolts, 'on': [], 'pivot': at}

    out = {}
    for uid in ('loadingCrane', 'partsDavit', 'heavyCrane', 'surveyorJib', 'longBoom', 'twinBoom', 'aFrame'):
        out[uid] = crane
    out['stabiliserLegs'] = legs
    out['outriggers'] = legs
    out['counterweight'] = counterweight
    return out


def stowed(entry, moving):
    """Every piece of a crane or legs as it stands stowed, in vehicle.json's frame (each moving model about
    its own pivot), for the clearance and z-fighting checks."""
    out = []
    for _, md, piv in moving:
        out += [np.array(ts, float) + np.array(piv) for _, ts in md.pieces]
    return out


def swept(entry, moving):
    """A crane's boom, stages and head turned to each end of its slew and to its middle, and its stages run
    out: what must clear her cab and bodywork as it works (her bed's floor and what's on it is the
    operator's lookout, not the tool's)."""
    c = entry.get('crane')
    if not c:
        return []
    piv = np.array(c['pivot'], float)
    out = []
    for deg in sorted({-c['slew'], 0.0, c['slew']}):
        a = math.radians(deg)
        R = np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]])
        for name, md, mp in moving:
            if name == 'column':
                continue
            k = int(name[5:]) if name.startswith('stage') else (c['stages'] if name == 'head' else 0)
            run = np.array([0, 0, -c['travel'] * k])   # (run out, along -z: back)
            for _, ts in md.pieces:
                P = (np.array(ts, float) + run + np.array(mp) - piv) @ R.T + piv
                out.append(P)
    return out
