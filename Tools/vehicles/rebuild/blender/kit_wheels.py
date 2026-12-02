"""Wheels and tyres for the vehicle rebuild (any truck): round where the real thing is round, with enough sectors
(96 by default) that the tyre and rim read as circles and shade smoothly (the person, 2 Dec 2026: "the wheels and
tyres need to be more realistic, more circular (not with edges)"). Pieces are added to a kit_shapes.Part.

All in the design frame (x left, y up, z forward). A wheel turns about x; `s` is +1 for a wheel on the truck's
left (its outer face towards +x) and -1 for one on the right. `a` is the distance along the axle from the wheel's
centre plane, outward positive.
"""
import math

from mathutils import Vector

N = 96   # sectors round a tyre or rim: 3.75 degrees, under the 35 degree hard-edge angle, so they shade round


def _ax(s):
    return Vector((s, 0, 0))


def _pt(c, s, r, t, a):
    """The point at radius r, angle t (0 = forward, pi/2 = up) and axle offset a."""
    return Vector((c.x + s * a, c.y + r * math.sin(t), c.z + r * math.cos(t)))


def ring(P, c, s, prof, tag, n=N):
    """A turned solid about the axle through c: prof is a closed list of (r, a) points."""
    P.sweep_ring(Vector((c.x, c.y, c.z)), _ax(s), [(r, a) for (r, a) in prof], tag, n=n)


def tyre_carcass(P, c, s, R, W, rb, tag="rubber", n=N):
    """The tyre's body: bead at rb, sidewalls bulged a little, square shoulders, a flat crown at R."""
    h = W / 2
    prof = [(rb, -h + 0.012), (rb + 0.012, -h), (rb + 0.06, -h - 0.004), (0.5 * (rb + R) + 0.03, -h - 0.008),
            (R - 0.07, -h - 0.004), (R - 0.03, -h + 0.006), (R - 0.008, -h + 0.025), (R, -h + 0.05),
            (R, h - 0.05), (R - 0.008, h - 0.025), (R - 0.03, h - 0.006), (R - 0.07, h + 0.004),
            (0.5 * (rb + R) + 0.03, h + 0.008), (rb + 0.06, h + 0.004), (rb + 0.012, h), (rb, h - 0.012)]
    prof = [(r, max(-h, min(h, a))) for (r, a) in prof]
    ring(P, c, s, prof, tag, n)
    # Rim-protector rib and a band of moulded ribs (the maker's lettering, as raised bars) on both walls.
    for sg in (-1, 1):
        ring(P, c, s, [(rb + 0.035, sg * (h - 0.002)), (rb + 0.05, sg * (h - 0.002)), (rb + 0.05, sg * (h - 0.0005)), (rb + 0.035, sg * (h - 0.0005))][::sg], tag, n)
        for k in range(48):
            if k % 12 in (10, 11):
                continue
            t = 2 * math.pi * k / 48
            r0, r1 = 0.5 * (rb + R) - 0.02, 0.5 * (rb + R) + 0.02
            w = 0.006
            d = Vector((0, math.sin(t), math.cos(t)))
            q = Vector((0, math.cos(t), -math.sin(t)))
            pts = []
            for r in (r0, r1):
                for ww in (-w, w):
                    for aa in (sg * (h + 0.0045), sg * (h + 0.0085)):
                        p = Vector((c.x + s * aa, c.y, c.z)) + d * r + q * ww
                        pts.append(p)
            P.hull(pts, tag, 0.0)


def tread(P, c, s, R, W, pattern, tag="rubber", lugs=None, depth=0.018):
    """Tread on the crown: 'mud' (deep chevron lugs running onto the shoulders), 'allTerrain' (staggered blocks),
    'road' (three ribs with sipes). Symmetric about the centre plane, so one mesh serves both sides."""
    h = W / 2
    if pattern == "road":
        for (a0, a1) in ((-h + 0.03, -h * 0.36), (-h * 0.26, h * 0.26), (h * 0.36, h - 0.03)):
            ring(P, c, s, [(R - 0.002, a0), (R + depth * 0.6, a0 + 0.004), (R + depth * 0.6, a1 - 0.004), (R - 0.002, a1)], tag)
        return
    nl = lugs or (34 if pattern == "mud" else 44)
    for k in range(nl):
        t0 = 2 * math.pi * k / nl
        for sg in (-1, 1):
            off = 0.0 if sg < 0 else math.pi / nl
            t = t0 + off
            if pattern == "mud":
                # A chevron lug: from near the centre out over the shoulder, swept back 30 degrees.
                a_in, a_out = sg * 0.02, sg * (h + 0.002)
                sweep = 0.10
                wide = 0.055
                pts = []
                for (a, tt) in ((a_in, t), (a_out, t + sweep)):
                    for dt in (0.0, wide / R):
                        for (r, shrink) in ((R - 0.004, 0.0), (R + depth, 0.004)):
                            pts.append(_pt(c, s, r, tt + dt + (shrink / R if dt == 0 else -shrink / R), a - sg * (shrink if abs(a) > 0.1 else 0)))
                P.hull(pts, tag, 0.0015)
                # The lug carried down the shoulder.
                pts = []
                for (r, a) in ((R - 0.004, sg * (h - 0.002)), (R - 0.06, sg * (h + 0.003)), (R - 0.004, sg * (h - 0.025)), (R - 0.06, sg * (h - 0.006))):
                    for dt in (0.0, wide / R):
                        pts.append(_pt(c, s, r, t + sweep + dt, a))
                P.hull(pts, tag, 0.0012)
            else:
                for (a0, a1, dt0) in ((sg * 0.015, sg * (h * 0.48), 0.0), (sg * (h * 0.55), sg * (h + 0.001), 0.5)):
                    tt = t + dt0 * 2 * math.pi / nl
                    wide = 0.045
                    pts = []
                    for a in (a0, a1):
                        for dt in (0.0, wide / R):
                            pts.append(_pt(c, s, R - 0.004, tt + dt, a))
                            pts.append(_pt(c, s, R + depth * 0.75, tt + dt + (0.003 if dt == 0 else -0.003) / R, a - math.copysign(0.003, a)))
                    P.hull(pts, tag, 0.0012)


def disc_rim(P, c, s, rr, W, disc_a, tag="paint", holes=8, n=N):
    """A pressed steel disc wheel: the rim (well, bead seats, flanges) and the disc with hand holes (the disc is
    built as rings and webs between the holes, no booleans)."""
    h = W / 2 - 0.02
    ring(P, c, s, [(rr - 0.01, -h), (rr + 0.022, -h - 0.004), (rr + 0.022, -h + 0.006), (rr, -h + 0.014), (rr, -h + 0.05),
                   (rr - 0.035, -h + 0.075), (rr - 0.035, h - 0.075), (rr, h - 0.05), (rr, h - 0.014), (rr + 0.022, h - 0.006),
                   (rr + 0.022, h + 0.004), (rr - 0.01, h), (rr - 0.012, h - 0.05), (rr - 0.047, h - 0.075), (rr - 0.047, -h + 0.075),
                   (rr - 0.012, -h + 0.05)], tag, n)
    da, t = disc_a, 0.008
    r_in, r_h0, r_h1, r_out = 0.12, 0.17, 0.235, rr - 0.04
    ring(P, c, s, [(r_in, da - t), (r_h0, da - t), (r_h0, da + t), (r_in, da + t)][::1], tag, 48)
    # The disc dished: a cone from the hole ring out to the rim's well.
    ring(P, c, s, [(r_h1, da - t), (r_out, da - 0.04 - t), (r_out, da - 0.04 + t), (r_h1, da + t)], tag, n)
    for k in range(holes):
        t0 = 2 * math.pi * (k + 0.5) / holes
        w = 0.35 * 2 * math.pi / holes
        pts = []
        for tt in (t0 - w / 2, t0 + w / 2):
            for r in (r_h0 - 0.001, r_h1 + 0.001):
                for a in (da - t, da + t):
                    pts.append(_pt(c, s, r, tt, a))
        P.hull(pts, tag, 0.001)
    return r_h0


def nut(P, c, n, tag, s=0.032, h=0.022, washer=True, stud=0.012):
    """A wheel nut (hex, across flats s) with its washer and the stud's end."""
    P.bolt(c, n, tag, s=s, h=h, washer=washer, stud=stud)


def valve(P, c, s, rr, a, t, tag="brass"):
    p = _pt(c, s, rr - 0.03, t, a)
    P.cyl(p + Vector((s * 0.012, 0, 0)), (s, 0, 0), 0.005, 0.03, tag, n=10)
    P.cyl(p + Vector((s * 0.03, 0, 0)), (s, 0, 0), 0.0065, 0.01, tag, n=10)
