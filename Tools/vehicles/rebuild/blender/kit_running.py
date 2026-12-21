"""Shared running gear for the Blender rebuild (stage B2; Docs/VehicleRebuild.md): the wheel and tyre every truck
uses.

The person, 2 Dec 2026 17:49 UK: "the wheels and tyres need to be more realistic, more circular (not with edges)".
So the tyre is truly round: its carcass is turned through 96 segments with a rounded section (smooth shading: the
finish pass marks only edges over 35 degrees sharp, so the carcass reads round and only the lugs have hard
edges), chunky chevron (NDT) lugs on the crown running over the shoulders, sidewall ribs and raised lettering
blocks; the rim is a steel well with its flanges and split lock ring, a dished disc with pressed hand holes, a flat
centre with nuts on studs, a hub cap and a brass valve.

    import kit_running as kr
    P = T.part("wheel0")                                   # tags: rubber, paint, raw_steel, black_metal, brass
    kr.build_wheel(P, centre=(0.95, 0.493, 1.95), side=+1, tyre_r=0.598, width=0.372)

`studs`: the wheel's bolt points from vehicle.json (design frame, absolute). The game draws the wheel nuts on
them (Sim/Workshop/PartsRegister.h WheelNuts), so the wheel has only the studs there and its centre face just
behind them; without `studs`, `nuts` nuts are drawn on a circle. `hub_face`: how far along the axle (outward from
the centre, so usually negative) the brake drum's or hub's face is; the wheel then carries a hub barrel back to it,
so it sits on the truck and does not hang in the air. rim_r defaults to 0.52 tyre_r and hub_r to 0.55 rim_r. `side` is +1 when the wheel's outer face looks along +x (her left), -1 for her right. Sizes are in metres.
Everything stays inside the old wheel's box: the lug tops are at tyre_r, the tyre's walls at +-width/2.
"""
import math

from mathutils import Vector

SEG = 96          # segments round the tyre and rim


def _frame(axis):
    ax = Vector(axis).normalized()
    a = Vector((0, 1, 0)) if abs(ax.y) < 0.9 else Vector((1, 0, 0))
    u = a.cross(ax).normalized()
    v = ax.cross(u).normalized()
    return ax, u, v


def tyre_section(R, rb, W, n=30):
    """The tyre's section (radius, along the axle) as a closed loop: a squarish ellipse from bead to bead over the
    crown (R: the carcass crown, under the lugs; rb: the bead seat on the rim; W: half the width)."""
    rc, h = (R + rb) / 2, (R - rb) / 2
    pts = []
    for i in range(n):
        t = -math.pi / 2 + math.pi * 2 * i / n
        c, s = math.cos(t), math.sin(t)
        a = W * math.copysign(abs(c) ** 0.55, c)
        r = rc + h * math.copysign(abs(s) ** 0.45, s)
        pts.append((max(rb, r), a))
    return pts


def wall_along(R, rb, W, r, outer=True):
    """Where the tyre's wall is (along the axle) at radius r, on its outer (or inner) side."""
    best = None
    for (rr, a) in tyre_section(R, rb, W, n=400):
        if (a > 0) == outer and (best is None or abs(rr - r) < abs(best[0] - r)):
            best = (rr, a)
    return best[1]


def build_wheel(P, centre, side, tyre_r, width, rim_r=None, hub_r=None, studs=None, nuts=8, holes=5, lugs=None,
                hub_face=None, tyre_tag="rubber", rim_tag="paint", nut_tag="raw_steel", hole_tag="black_metal", valve_tag="brass",
                ring_tag="raw_steel", hole_r=0.034, axis=None):
    rim_r = rim_r or 0.52 * tyre_r
    hub_r = hub_r or 0.55 * rim_r
    c = Vector(centre)
    ax, u, v = _frame(axis or (side, 0, 0))     # (axis: the outer face's way when it isn't along x: a spare on a door)
    W = width / 2 - 0.0105            # the carcass's walls: the sidewall ribs and lettering stand out to width / 2
    lug_h = max(0.018, 0.04 * tyre_r)
    R = tyre_r - lug_h                 # the carcass crown
    rb = rim_r + 0.012                 # the bead seat

    def at(r, a, phi):
        return c + ax * a + (u * math.cos(phi) + v * math.sin(phi)) * r

    # Carcass: one turned solid, rounded section, smooth.
    P.sweep_ring(c, ax, tyre_section(R, rb, W), tyre_tag, n=SEG)
    # Lugs: chevrons in two staggered rows meeting near the centre, each running over its shoulder.
    # A directional tyre is fitted so the chevrons' points face the front on top of the tyre (looking down on
    # it, a "^" towards the bonnet: the point meets the ground first rolling forward), on BOTH sides of the
    # truck: so the left and right tyres are mirror images, not one tyre turned round (the person, 20 Dec 2026:
    # "the tyre treads are the wrong way round": the left side's had their points to the back). +phi runs
    # forward over the top for a wheel facing -x and back over it for one facing +x, so the sweep's sign
    # follows the side. (A wheel whose axle isn't along x is a spare that doesn't roll: as before.)
    nl = lugs or int(round(2 * math.pi * R / 0.095))
    wl = 0.42 * 2 * math.pi / nl                       # a lug's width (angle)
    sk = 0.9 * 2 * math.pi / nl                        # how far it sweeps round across the tread
    if abs(ax.x) > 0.9 and ax.x > 0:
        sk = -sk                                       # (the shoulders behind the middle on top, both sides)
    for i in range(nl):
        for sgn in (1, -1):
            phi = 2 * math.pi * i / nl + (math.pi / nl if sgn < 0 else 0.0)
            a0, a1 = sgn * 0.02, sgn * W * 0.93
            pts = []
            for (a, ph) in ((a0, phi), (a1, phi + sk)):
                for dph in (0.0, wl):
                    pts += [at(R - 0.004, a, ph + dph), at(tyre_r, a * (0.985 if abs(a) > 0.05 else 1.0), ph + dph)]
            P.hull(pts, tyre_tag, 0.0025)
            # The shoulder block: the lug carried down over the tyre's shoulder.
            ash = wall_along(R, rb, W, R - 0.05, outer=sgn > 0)
            pts = []
            for dph in (0.0, wl):
                ph = phi + sk + dph
                pts += [at(R - 0.004, a1 * 0.97, ph), at(tyre_r - 0.004, a1 * 0.985, ph),
                        at(R - 0.05, ash * 0.99, ph), at(R - 0.05, ash + sgn * 0.006, ph)]
            P.hull(pts, tyre_tag, 0.002)
    # Sidewall: a rim-protector rib by the bead, a rib at the wall's widest, lettering blocks between, both sides.
    for outer in (True, False):
        sg = 1 if outer else -1
        for r in (rb + 0.03, R - 0.11):
            a = wall_along(R, rb, W, r, outer)
            P.sweep_ring(c, ax, [(r - 0.006, a - sg * 0.004), (r + 0.006, a - sg * 0.004), (r + 0.004, a + sg * 0.004), (r - 0.004, a + sg * 0.004)], tyre_tag, n=SEG)
        if outer:
            r0, r1 = rb + 0.05, R - 0.13
            for blk in range(2):
                for k in range(11):
                    phi = math.pi * blk + 0.5 + 0.06 * k
                    a = wall_along(R, rb, W, (r0 + r1) / 2, outer)
                    hgt = 0.6 if k % 4 == 3 else 1.0
                    pts = []
                    for (r, ph) in ((r0, phi), (r0 + (r1 - r0) * hgt, phi), (r0, phi + 0.035), (r0 + (r1 - r0) * hgt, phi + 0.035)):
                        aw = wall_along(R, rb, W, r, outer)
                        pts += [at(r, aw - 0.002, ph), at(r, aw + 0.0025, ph)]
                    P.hull(pts, tyre_tag, 0.0)
    # Rim: the well and flanges (turned), the split lock ring on the outer flange.
    ai, ao = -W * 0.70, W * 0.84
    P.sweep_ring(c, ax, [(rim_r - 0.014, ai), (rim_r + 0.022, ai), (rim_r + 0.022, ai + 0.010), (rim_r + 0.004, ai + 0.022),
                         (rim_r - 0.004, ai + 0.05), (rim_r - 0.004, ao - 0.05), (rim_r + 0.004, ao - 0.022),
                         (rim_r + 0.022, ao - 0.010), (rim_r + 0.022, ao), (rim_r - 0.014, ao), (rim_r - 0.014, ai + 0.01)], rim_tag, n=SEG)
    gap = 0.04
    nr = SEG
    for k in range(nr):
        t0, t1 = 2 * math.pi * k / nr, 2 * math.pi * (k + 1) / nr
        if t0 < gap:
            continue
        pts = []
        for t in (t0, t1):
            for (r, a) in ((rim_r + 0.006, ao - 0.004), (rim_r + 0.021, ao - 0.004), (rim_r + 0.006, ao + 0.005), (rim_r + 0.019, ao + 0.005)):
                pts.append(at(r, a, t))
        P.hull(pts, ring_tag, 0.0)
    # Disc: dished from the rim's well to the flat centre; pressed hand holes (dark, with a raised lip).
    ad, ac = ao * 0.25, ao * 0.55
    if studs:
        ac = max(ao * 0.3, min(ao, max((Vector(b) - c).dot(ax) for b in studs) - 0.016))
    P.sweep_ring(c, ax, [(rim_r - 0.012, ad - 0.006), (rim_r - 0.012, ad), (hub_r, ac), (hub_r, ac - 0.006)], rim_tag, n=SEG)
    P.cyl(c + ax * (ac - 0.006), ax, hub_r + 0.002, 0.008, rim_tag, n=SEG, centred=False, bevel=0.0015)
    rh = (rim_r - 0.012 + hub_r) / 2
    slope = (ac - ad) / (hub_r - (rim_r - 0.012))
    nrm = (ax - (u * slope)).normalized()
    for k in range(holes):
        phi = 2 * math.pi * (k + 0.5) / holes
        dr = u * math.cos(phi) + v * math.sin(phi)
        ah = ad + (rh - (rim_r - 0.012)) * slope
        nl_ = (ax - dr * slope).normalized()
        cc = c + ax * ah + dr * rh
        P.cyl(cc + nl_ * 0.0012, nl_, hole_r, 0.0015, hole_tag, n=32, centred=False, bevel=0.0)
        P.tube(cc + nl_ * 0.002, nl_, hole_r + 0.008, hole_r - 0.001, 0.005, rim_tag, n=32)
    # Studs and nuts on the centre, the hub cap, a raised ring round them.
    face = c + ax * (ac + 0.002)
    if studs:
        for b in studs:
            b = Vector(b)
            p = c + ax * (ac + 0.002) + (b - c - ax * (b - c).dot(ax))
            P.cyl(p, ax, 0.011, (b - p).dot(ax) + 0.02, nut_tag, n=16, centred=False, bevel=0.001)
            P.cyl(p, ax, 0.024, 0.003, nut_tag, n=24, centred=False, bevel=0.0005)
    else:
        for k in range(nuts):
            phi = 2 * math.pi * k / nuts
            p = face + (u * math.cos(phi) + v * math.sin(phi)) * (hub_r * 0.85)
            P.bolt(p, ax, nut_tag, s=0.028, h=0.022, washer=True, stud=0.014)
    if hub_face is not None and hub_face < ac - 0.01:
        # The disc's centre on the brake drum: a pressed hub barrel from the centre plate back to the drum's face.
        P.cyl(c + ax * hub_face, ax, hub_r * 0.82, ac - hub_face, rim_tag, n=SEG, centred=False, bevel=0.002)
        P.cyl(c + ax * hub_face, ax, hub_r * 0.92, 0.008, rim_tag, n=SEG, centred=False, bevel=0.0015)
    hc = min(0.065, hub_r * 0.45)
    P.cyl(face, ax, hc, 0.03, nut_tag, n=48, centred=False, bevel=0.002, r2=hc * 0.88)
    P.cyl(face + ax * 0.03, ax, hc * 0.5, 0.012, nut_tag, n=6, centred=False, bevel=0.0015)
    P.tube(face + ax * 0.002, ax, hub_r * 0.98, hub_r * 0.93, 0.004, rim_tag, n=SEG)
    # Valve: through the disc by a hand hole, angled out, its cap.
    phi = 2 * math.pi * 0.0
    dr = u * math.cos(phi) + v * math.sin(phi)
    rv = max(hub_r + 0.01, rim_r - 0.035)
    base = c + ax * (ad + (rv - (rim_r - 0.012)) * slope - 0.003) + dr * rv      # on the dished disc where it is
    tip = base + (ax * 0.9 - dr * 0.25).normalized() * 0.05
    P.cyl((base + tip) / 2, tip - base, 0.0045, (tip - base).length, valve_tag, n=12)
    P.cyl(tip, tip - base, 0.006, 0.012, valve_tag, n=12, centred=False)
    return P
