"""
Recovery gear's models (plan stage V3, Docs/VehicleUpgrades.md "Recovery gear"), for
Tools/vehicle_upgrades/upgrades.py: winch drums, the winch's line, the bullbar, the sump guard, rock sliders,
plank mounts and the power take-off drive. Each is boxes in her style, built from her own parts' bounds, in
the part's frame: glTF metres, x her left, y up, z forward, with the fitting point at the origin. Paint
surfaces are paint_frame, bare steel raw_steel. No two faces share a plane (every touching box is set in or
out by a few millimetres), so nothing z-fights.

Where they sit on her front, inside her front point's box (0.25 m either side of her bumper face) and each
inside its own row's box (offset and size, so upgrades.py check_room keeps them clear of each other and of
the oil cooler above): a winch drum (slot winchDrum) low ahead of her bumper face, from 4 mm out to D; its
line (slot winchLine: a hawse or a roller fairlead) just ahead of the drum; the bullbar's rails from BAR
out, its low rail parted in the middle for the line. The bullbar's two legs back to her bumper sit at its
outer ends, clear of everything in the middle. The cab and lights upgrades' lamps stay clear on top of her
bumper.
"""
D = 0.17           # how far ahead of her bumper face a winch drum reaches
BAR = 0.2          # where the bullbar's rails start (to 0.25: the front of her front point)
Y0 = -0.285        # a winch's cradle floor, below the middle of her bumper (rows' boxes: -0.29 up)


def models(Model, part, bounds, r4):
    """The model functions, by upgrade id. Each takes (m, u, p) and returns (model, bolts, on)."""

    def front(m, p):
        """Her bumper's bottom and top relative to the front point (its face's middle)."""
        b = part(m, 'bumper') or part(m, 'drawbar')
        lo, hi = bounds(b)
        return lo[1] - p['at'][1], hi[1] - p['at'][1], (hi[0] - lo[0])

    def bolt(md, bolts, x, y, z, face):
        """A bolt head on a face looking forward (+z) at depth z (its head stands 12 mm proud)."""
        if face == 'z':
            md.box('raw_steel', (x - 0.011, y - 0.011, z), (x + 0.011, y + 0.011, z + 0.012))
            bolts.append(r4((x, y, z + 0.006)))
        elif face == 'y':
            md.box('raw_steel', (x - 0.011, y, z - 0.011), (x + 0.011, y + 0.012, z + 0.011))
            bolts.append(r4((x, y + 0.006, z)))
        else:   # 'x': on a face looking out along x (sign of x)
            s = 1 if x >= 0 else -1
            md.box('raw_steel', (min(x, x + 0.012 * s), y - 0.011, z - 0.011), (max(x, x + 0.012 * s), y + 0.011, z + 0.011))
            bolts.append(r4((x + 0.006 * s, y, z)))

    def drum_y(m, p):
        return Y0

    def drum(m, u, p, width, motor=False, twin=False):
        """A winch: a cradle plate, an end housing each side, the drum between (two drums and a middle
        housing when twin), a motor on her left end if electric; four bolts through the cradle's flanges."""
        md, bolts = Model(), []
        y0 = drum_y(m, p)
        w = width / 2
        md.box('paint_frame', (-w, y0, 0.004), (w, y0 + 0.012, D))
        for x0, x1 in ((-w, -w + 0.055), (w - 0.055, w)):
            md.box('paint_frame', (x0, y0 + 0.014, 0.012), (x1, y0 + 0.2, D - 0.008))
        spans = [(-w + 0.06, w - 0.06)]
        if twin:
            md.box('paint_frame', (-0.03, y0 + 0.014, 0.012), (0.03, y0 + 0.2, D - 0.008))
            spans = [(-w + 0.06, -0.035), (0.035, w - 0.06)]
        for a, b in spans:
            md.box('raw_steel', (a, y0 + 0.05, 0.05), (b, y0 + 0.17, D - 0.05))
            # the line wound on it, a little proud of the drum's middle
            md.box('raw_steel', (a + 0.03, y0 + 0.045, 0.06), (b - 0.03, y0 + 0.175, D - 0.06))
        if motor:
            md.box('paint_frame', (w + 0.004, y0 + 0.04, 0.04), (w + 0.16, y0 + 0.18, D - 0.04))
            md.box('raw_steel', (w + 0.162, y0 + 0.08, 0.08), (w + 0.18, y0 + 0.14, D - 0.08))
        for x in (-w * 0.6, w * 0.6):
            for y in (y0 + 0.06, y0 + 0.16):
                bolt(md, bolts, x, y, D - 0.008, 'z')
        return md, bolts, []

    def winch_uprated(m, u, p):
        return drum(m, u, p, 0.56)

    def winch_heavy(m, u, p):
        return drum(m, u, p, 0.68)

    def winch_electric(m, u, p):
        return drum(m, u, p, 0.5, motor=True)

    def twin_winch(m, u, p):
        return drum(m, u, p, 1.1, twin=True)

    def capstan(m, u, p):
        """A capstan: a base plate, a short drum standing up on it, a flange on top."""
        md, bolts = Model(), []
        y0 = drum_y(m, p)
        md.box('paint_frame', (-0.18, y0, 0.004), (0.18, y0 + 0.014, D))
        md.box('paint_frame', (-0.12, y0 + 0.016, 0.03), (0.12, y0 + 0.07, D - 0.03))
        md.box('raw_steel', (-0.07, y0 + 0.072, 0.07), (0.07, y0 + 0.26, D - 0.07))
        md.box('paint_frame', (-0.095, y0 + 0.262, 0.05), (0.095, y0 + 0.278, D - 0.05))
        for x in (-0.15, 0.15):
            for z in (0.03, D - 0.03):
                bolt(md, bolts, x, y0 + 0.014, z, 'y')
        return md, bolts, []

    def line_y(m, p):
        return drum_y(m, p) + 0.11

    def rope_synthetic(m, u, p):
        """A hawse: a smooth plate with a slot for the rope, on a painted bracket."""
        md, bolts = Model(), []
        y = line_y(m, p)
        md.box('paint_frame', (-0.17, y - 0.075, D + 0.004), (0.17, y + 0.075, D + 0.012))
        md.box('raw_steel', (-0.15, y - 0.06, D + 0.014), (-0.05, y + 0.06, D + 0.03))
        md.box('raw_steel', (0.05, y - 0.06, D + 0.014), (0.15, y + 0.06, D + 0.03))
        md.box('raw_steel', (-0.048, y - 0.06, D + 0.014), (0.048, y - 0.022, D + 0.03))
        md.box('raw_steel', (-0.048, y + 0.022, D + 0.014), (0.048, y + 0.06, D + 0.03))
        for x in (-0.1, 0.1):
            bolt(md, bolts, x, y, D + 0.03, 'z')
        return md, bolts, []

    def cable_long(m, u, p):
        """A roller fairlead: a frame, two rollers standing and two lying."""
        md, bolts = Model(), []
        y = line_y(m, p)
        md.box('paint_frame', (-0.17, y - 0.08, D + 0.004), (0.17, y + 0.08, D + 0.012))
        for s in (-1, 1):
            md.box('raw_steel', (s * 0.07 - 0.016, y - 0.064, D + 0.014), (s * 0.07 + 0.016, y + 0.064, D + 0.022))
            md.box('raw_steel', (-0.05, s * 0.048 + y - 0.014, D + 0.014), (0.05, s * 0.048 + y + 0.014, D + 0.021))
        for x in (-0.135, 0.135):
            bolt(md, bolts, x, y, D + 0.012, 'z')
        return md, bolts, []

    def bullbar(m, u, p):
        """Tube ahead of her bumper: a low rail, a hoop over her grille on two outer uprights, two middle
        uprights, and two legs back to flanges bolted on her bumper's face."""
        md, bolts = Model(), []
        by, ty, bw = front(m, p)
        W = min(bw, u['size'][0])
        a = W / 2 - 0.12
        z0, z1 = BAR, BAR + 0.05
        for s in (-1, 1):   # (parted in the middle, where the winch's line comes out)
            md.box('paint_frame', (min(s * 0.2, s * (W / 2 - 0.05)), by - 0.02, z0), (max(s * 0.2, s * (W / 2 - 0.05)), by + 0.04, z1))
        top = min(ty + 0.28, 0.345)
        md.box('paint_frame', (-(a + 0.025), top, z0), (a + 0.025, top + 0.05, z1))
        for x in (-a, a):
            md.box('paint_frame', (x - 0.03, by + 0.03, z0 + 0.005), (x + 0.03, top + 0.045, z1 - 0.005))
        for x in (-0.38, 0.38):
            if 0.38 + 0.03 < a - 0.03:
                md.box('paint_frame', (x - 0.022, by + 0.035, z0 + 0.008), (x + 0.022, top + 0.04, z1 - 0.008))
        mid = (by + ty) / 2
        for x in (-a, a):
            md.box('paint_frame', (x - 0.02, mid - 0.03, 0.016), (x + 0.02, mid + 0.03, z0 + 0.02))
            md.box('paint_frame', (x - 0.05, mid - 0.06, 0.004), (x + 0.05, mid + 0.06, 0.014))
            for dx in (-0.033, 0.033):
                for dy in (-0.04, 0.04):
                    bolt(md, bolts, x + dx, mid + dy, 0.014, 'z')
        return md, bolts, []

    def sump_guard(m, u, p):
        """A plate under her engine's front, ahead of her front axle (her sump point), turned up at its
        sides, on four brackets bolted up to her frame."""
        md, bolts = Model(), []
        z1 = p['size'][2] / 2
        z0, y = -z1, 0.0
        md.box('paint_frame', (-0.4, y, z0), (0.4, y + 0.008, z1))
        for s in (-1, 1):
            x0, x1 = (0.388, 0.396) if s > 0 else (-0.396, -0.388)
            md.box('paint_frame', (x0, y + 0.01, z0 + 0.01), (x1, y + 0.07, z1 - 0.01))
            for z in (z0 + 0.06, z1 - 0.06):
                md.box('paint_frame', (s * 0.3 - 0.02, y + 0.01, z - 0.02), (s * 0.3 + 0.02, y + 0.12, z + 0.02))
                md.box('raw_steel', (s * 0.3 - 0.011, y - 0.012, z - 0.011), (s * 0.3 + 0.011, y - 0.001, z + 0.011))
                bolts.append(r4((s * 0.3, y - 0.006, z)))
        return md, bolts, []

    def rock_sliders(m, u, p):
        """A rail along each sill, just out from her doors, on three legs each bolted under her frame."""
        md, bolts = Model(), []
        half = (p['size'][0] - 0.3) / 2
        L = p['size'][2] / 2
        for s in (-1, 1):
            x0, x1 = (half + 0.02, half + 0.08) if s > 0 else (-half - 0.08, -half - 0.02)
            md.box('paint_frame', (x0, -0.04, -L), (x1, 0.02, L))
            for z in (-L + 0.12, 0.0, L - 0.12):
                lx0, lx1 = (half - 0.22, half + 0.05) if s > 0 else (-half - 0.05, -half + 0.22)
                md.box('paint_frame', (lx0, -0.032, z - 0.025), (lx1, 0.012, z + 0.025))
                bx = s * (half - 0.17)
                md.box('raw_steel', (bx - 0.011, -0.044, z - 0.011), (bx + 0.011, -0.033, z + 0.011))
                bolts.append(r4((bx, -0.038, z)))
        return md, bolts, []

    def plank_mounts(m, u, p):
        """Two brackets at her tail, outboard of a reserve can rack, a rail across their tops and a clamp on
        each: her extra planks ride across the top, over the rack."""
        md, bolts = Model(), []
        for x in (-0.6, 0.6):
            md.box('paint_frame', (x - 0.02, -0.05, -0.12), (x + 0.02, 0.27, -0.004))
            md.box('paint_frame', (x - 0.05, 0.314, -0.135), (x + 0.05, 0.326, -0.01))
            md.box('raw_steel', (x - 0.035, 0.328, -0.1), (x + 0.035, 0.342, -0.03))
            s = 1 if x > 0 else -1
            for y in (0.0, 0.18):
                xb = x + 0.022 * s
                md.box('raw_steel', (min(xb, xb + 0.012 * s), y - 0.011, -0.08), (max(xb, xb + 0.012 * s), y + 0.011, -0.058))
                bolts.append(r4((x + 0.028 * s, y, -0.069)))
        md.box('paint_frame', (-0.66, 0.272, -0.105), (0.66, 0.312, -0.075))
        return md, bolts, []

    def rear_winch(m, u, p):
        """(V5) A second winch slung under her tail, inboard of her bumper face (z 0.01 to 0.25 m, y -0.35 to
        -0.12 m about the rear point's middle: clear of the reserve can rack and the tow hitch outboard of
        it): a cradle plate bolted up under her rear crossmember, an end housing each side, the drum and its
        wound line between, and a hawse plate at its back where the line leaves under her bumper (Data/Sim/
        Vehicles/<kind>.json rearWinch.fairlead, 0.2 m below the point's middle)."""
        md, bolts = Model(), []
        w = u['size'][0] / 2
        md.box('paint_frame', (-w, -0.136, 0.016), (w, -0.124, 0.244))
        for x0, x1 in ((-w + 0.004, -w + 0.06), (w - 0.06, w - 0.004)):
            md.box('paint_frame', (x0, -0.34, 0.024), (x1, -0.138, 0.236))
        md.box('raw_steel', (-w + 0.065, -0.31, 0.06), (w - 0.065, -0.17, 0.2))
        md.box('raw_steel', (-w + 0.095, -0.316, 0.07), (w - 0.095, -0.164, 0.19))
        md.box('paint_frame', (-0.12, -0.27, 0.012), (0.12, -0.15, 0.022))
        md.box('raw_steel', (-0.05, -0.226, 0.006), (0.05, -0.194, 0.0105))
        for x in (-w * 0.7, w * 0.7):
            for z in (0.06, 0.2):
                md.box('raw_steel', (x - 0.011, -0.123, z - 0.011), (x + 0.011, -0.112, z + 0.011))
                bolts.append(r4((x, -0.118, z)))
        return md, bolts, []

    def pto_drive(m, u, p):
        """A take-off box on her gearbox's left side, and a shaft running forward from it."""
        md, bolts = Model(), []
        gb = part(m, 'gearbox')
        gw = (bounds(gb)[1][0] - p['at'][0]) if gb else 0.2
        md.box('paint_frame', (gw + 0.004, 0.02, -0.1), (gw + 0.12, 0.2, 0.1))
        md.box('raw_steel', (gw + 0.04, 0.08, 0.102), (gw + 0.08, 0.12, 0.6))
        for y in (0.05, 0.17):
            for z in (-0.07, 0.07):
                md.box('raw_steel', (gw + 0.122, y - 0.011, z - 0.011), (gw + 0.134, y + 0.011, z + 0.011))
                bolts.append(r4((gw + 0.128, y, z)))
        return md, bolts, []

    return {'winchUprated': winch_uprated, 'winchHeavy': winch_heavy, 'winchElectric': winch_electric,
            'capstan': capstan, 'twinWinch': twin_winch, 'ropeSynthetic': rope_synthetic, 'cableLong': cable_long,
            'bullbar': bullbar, 'sumpGuard': sump_guard, 'rockSliders': rock_sliders, 'plankMounts': plank_mounts,
            'ptoDrive': pto_drive, 'rearWinch': rear_winch}
