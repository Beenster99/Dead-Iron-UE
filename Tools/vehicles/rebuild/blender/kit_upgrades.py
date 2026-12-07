"""The vehicle rebuild's shared upgrade models (stage B2, Docs/VehicleRebuild.md): the add-ons the person named
(2 Dec 2026 17:49 UK: "roof bar mounting clamps, roof bar raised above roof, vertical parts of roof bar for
strapping onto ... winch with rolled up cable") and the lamps, bars and brackets every truck shares, each
built into a kit_shapes.Part and sized from the old upgrade's box (vehicle.json bounds) and the surface it
bolts to, so a truck's script only says where.

Nothing hangs in the air: every model starts from a foot, plate or clamp on the face it is fitted to (pass
that face: the roof's top, the bumper's front, the chassis rear's face). Round only where the real thing is
round (lamps, drums, cable, tube); the rest flat plate, box and channel. Tags: each function names the tags
it uses; a tag the old part didn't have (chrome on a lamp) needs changes.json "addSurfaces" (#476).

    import kit_upgrades as ku
    P = V.part("upg_roofRack")
    ku.roof_rack(P, lo, hi, roof_y=1.951)           # lo, hi: the old part's bounds (design frame, m)
"""
import math

from mathutils import Vector

def pick(P, *choices):
    """The first of these tags the part has (a model uses what its part's surfaces allow)."""
    for c in choices:
        if c in P.tags:
            return c
    return P.tags[0]


# ---------------------------------------------------------------------------------------------------------
# Small shared pieces
# ---------------------------------------------------------------------------------------------------------


def clamp_foot(P, x, z, y0, y1, tag="black_metal", pad="rubber", w=0.05, d=0.07, bolt="raw_steel"):
    """A roof clamp: a rubber pad on the roof (y0), the cast clamp body up to y1 with a gutter jaw, two bolts."""
    if pad and pad in P.tags:
        P.box((x - w / 2 - 0.004, y0, z - d / 2 - 0.004), (x + w / 2 + 0.004, y0 + 0.004, z + d / 2 + 0.004), pad, 0.001)
    P.box((x - w / 2, y0 + 0.004, z - d / 2), (x + w / 2, y0 + 0.018, z + d / 2), tag, 0.002)
    P.hull([(x - w / 2 + 0.006, y0 + 0.018, z - d / 2 + 0.008), (x + w / 2 - 0.006, y0 + 0.018, z - d / 2 + 0.008),
            (x - w / 2 + 0.006, y0 + 0.018, z + d / 2 - 0.008), (x + w / 2 - 0.006, y0 + 0.018, z + d / 2 - 0.008),
            (x - 0.012, y1, z - 0.016), (x + 0.012, y1, z - 0.016), (x - 0.012, y1, z + 0.016), (x + 0.012, y1, z + 0.016)], tag, 0.002)
    for dz in (-d / 2 + 0.014, d / 2 - 0.014):
        P.bolt((x, y0 + 0.018, z + dz), (0, 1, 0), bolt, s=0.011, h=0.005, washer=True, stud=0.006)


def square_tube(P, a, b, s, tag, bevel=0.002):
    """A square hollow section of side s from a to b (axis-aligned runs)."""
    a, b = Vector(a), Vector(b)
    mn = Vector([min(a[i], b[i]) for i in range(3)])
    mx = Vector([max(a[i], b[i]) for i in range(3)])
    for i in range(3):
        if mx[i] - mn[i] < 1e-6:
            mn[i] -= s / 2
            mx[i] += s / 2
    P.box(tuple(mn), tuple(mx), tag, bevel)


def round_lamp(P, c, axis, r, depth, body="black_metal", lens="lamp_lens", rim="chrome", n=40, bracket=None, bolt="raw_steel"):
    """A round lamp: a pressed bowl (body), a bright bezel ring (rim), the fluted lens inside it, a rear boss
    and a U-bracket down to `bracket` (a point it stands on), with its pivot bolt."""
    c, ax = Vector(c), Vector(axis).normalized()
    P.cyl(c - ax * (depth * 0.45), ax, r * 0.92, depth * 0.8, body, n=n, bevel=0.002, r2=r * 0.98)
    P.cyl(c - ax * (depth * 0.95), ax, r * 0.35, depth * 0.25, body, n=24)
    P.tube(c, ax, r, r * 0.86, depth * 0.18, rim if rim in P.tags else body, n=n)
    P.cyl(c - ax * (depth * 0.02), ax, r * 0.87, depth * 0.06, lens, n=n, bevel=0.0)
    # Flutes: shallow ribs across the lens.
    for k in (-2, -1, 0, 1, 2):
        u = Vector((1, 0, 0)) if abs(ax.x) < 0.9 else Vector((0, 1, 0))
        v = ax.cross(u).normalized()
        u = v.cross(ax).normalized()
        off = u * (k * r * 0.3)
        hl = math.sqrt(max(0.0, (r * 0.8) ** 2 - (k * r * 0.3) ** 2))
        a = c + ax * (depth * 0.012) + off - v * hl
        b = c + ax * (depth * 0.012) + off + v * hl
        P.hull([a - u * 0.003, a + u * 0.003, b - u * 0.003, b + u * 0.003,
                a + ax * 0.003, b + ax * 0.003], lens, 0.0)
    if bracket is not None:
        foot = Vector(bracket)
        back = c - ax * (depth * 0.5)
        # U-bracket: two side straps from the lamp's sides down to a base plate on the foot.
        side = Vector((0, 1, 0)).cross(ax)
        side = side.normalized() if side.length > 1e-6 else Vector((1, 0, 0))
        for sgn in (-1, 1):
            p = back + side * (r * 0.95 * sgn)
            P.beam(tuple(p), (p.x, foot.y + 0.008, p.z), 0.022, 0.005, body, up=tuple(ax))
            P.cyl(tuple(p), tuple(side), 0.009, 0.014, bolt, n=10)
        P.box((foot.x - r * 1.0, foot.y, foot.z - 0.025), (foot.x + r * 1.0, foot.y + 0.008, foot.z + 0.025), body, 0.0015)
        P.bolt((foot.x, foot.y + 0.008, foot.z), (0, 1, 0), bolt, s=0.013, h=0.006, washer=True, stud=0.004)


def cable_coil(P, c, axis, r_core, length, d, layers, tag="raw_steel", n=32):
    """Cable wound on a drum, `layers` deep: one turned solid whose outside is the top layer's turns (a
    scallop for each turn of cable of diameter d), so it is a few thousand triangles, not one ring a turn."""
    turns = max(1, int(length / d))
    R = r_core + d * (0.5 + (layers - 1) * 0.87)        # the top layer's centre line
    x0 = -turns * d / 2
    prof = [(r_core * 0.98, x0), (R - d * 0.1, x0)]
    for t in range(turns):
        x = x0 + d * t
        prof += [(R + d * 0.36, x + d * 0.2), (R + d * 0.5, x + d * 0.5), (R + d * 0.36, x + d * 0.8), (R + d * 0.05, x + d)]
    prof[-1] = (R - d * 0.1, x0 + turns * d)
    prof.append((r_core * 0.98, x0 + turns * d))
    P.sweep_ring(c, axis, prof, tag, n=n)


def rope_loop(P, c, axis, r, d, tag="raw_steel", n=48, m=8):
    """One loop of cable or rope: a ring of radius r with a round cross-section of diameter d."""
    prof = [(r + (d / 2) * math.cos(2 * math.pi * k / m), (d / 2) * math.sin(2 * math.pi * k / m)) for k in range(m)]
    P.sweep_ring(c, axis, prof, tag, n=n)


def hank(P, c, axis, r, d, loops=7, tag="raw_steel", tie="black_metal"):
    """A hank of cable or rope coiled loosely and tied: loops that wander a little in size and centre,
    stacked along axis, held by two ties."""
    c, ax = Vector(c), Vector(axis).normalized()
    u = Vector((1, 0, 0)) if abs(ax.x) < 0.9 else Vector((0, 1, 0))
    u = (u - ax * u.dot(ax)).normalized()
    v = ax.cross(u)
    for k in range(loops):
        a = 2.399 * k
        off = (u * math.cos(a) + v * math.sin(a)) * (d * 0.35)
        rk = r * (1.0 - 0.035 * ((k * 3) % 4))
        rope_loop(P, tuple(c + off + ax * ((k - (loops - 1) / 2) * d * 0.62)), tuple(ax), rk, d, tag)
    span = loops * d * 0.62 + d * 1.2
    for s in (1, -1):
        p = c + u * (s * r)
        P.cyl(tuple(p), tuple(ax), d * 1.1, span, tie if tie in P.tags else tag, n=16)


def hook(P, c, up, tag="raw_steel", size=0.06, latch="raw_steel"):
    """A forged hook hanging from c: shank, eye and the curved bill (segments), with its latch."""
    c, up = Vector(c), Vector(up).normalized()
    side = Vector((1, 0, 0)) if abs(up.x) < 0.9 else Vector((0, 0, 1))
    P.tube(tuple(c), tuple(side), size * 0.3, size * 0.16, size * 0.18, tag, n=14)
    P.box(tuple(c - up * (size * 0.95) - side * 0.008 - up.cross(side) * 0.008),
          tuple(c - up * (size * 0.25) + side * 0.008 + up.cross(side) * 0.008), tag, 0.002)
    fwd = up.cross(side).normalized()
    ctr = c - up * (size * 0.9) + fwd * (size * 0.35)     # the bill turns up from the shank's foot
    segs = 9
    for i in range(segs):
        a0 = math.pi * (0.05 + 1.15 * i / segs)
        a1 = math.pi * (0.05 + 1.15 * (i + 1) / segs)
        pts = []
        for a in (a0, a1):
            p = ctr + fwd * (math.cos(a) * size * 0.35) - up * (math.sin(a) * size * 0.35)
            for dv in (side * 0.008, -side * 0.008):
                for dr in (0.0, 0.012):
                    pts.append(p + dv + (p - ctr).normalized() * dr)
        P.hull(pts, tag, 0.0)
    P.box(tuple(ctr - fwd * (size * 0.36) - side * 0.003), tuple(ctr - fwd * (size * 0.33) + side * 0.003 + up * (size * 0.3)), latch, 0.0)


# ---------------------------------------------------------------------------------------------------------
# Upgrades
# ---------------------------------------------------------------------------------------------------------


def roof_rack(P, lo, hi, roof_y, frame="black_metal", slats="paint_trim", pad="black_metal", posts=True, feet_x=None, feet_z=None):
    """A roof rack raised on clamps: four (or more) clamp feet on the roof, a frame of square tube held clear
    of the roof, slats across, and upright tie-down posts round the edge with lashing eyes, for strapping to."""
    x0, x1, z0, z1, ytop = lo[0], hi[0], lo[2], hi[2], hi[1]
    rail_y = roof_y + 0.055                     # the frame's centre: raised over the roof on the clamps
    s = 0.025
    fx = feet_x or (x0 + 0.06, x1 - 0.06)
    fz = feet_z or (z0 + 0.08, (z0 + z1) / 2, z1 - 0.08)
    for x in fx:
        for z in fz:
            clamp_foot(P, x, z, roof_y, rail_y - s / 2, frame, pad)
    # Frame: two side rails, front and back rails, all square tube.
    for x in (x0 + s / 2, x1 - s / 2):
        square_tube(P, (x, rail_y, z0 + s / 2), (x, rail_y, z1 - s / 2), s, frame)
    for z in (z0 + s / 2, z1 - s / 2):
        square_tube(P, (x0, rail_y, z), (x1, rail_y, z), s, frame)
    # Bearers over the feet and slats along (wood-look trim slats on the scout's tag; flat strip).
    for z in fz:
        square_tube(P, (x0 + s, rail_y, z), (x1 - s, rail_y, z), s * 0.8, frame)
    nsl = max(3, int((x1 - x0) / 0.11))
    for i in range(nsl):
        x = x0 + s + (x1 - x0 - 2 * s) * (i + 0.5) / nsl
        P.box((x - 0.022, rail_y + s * 0.4, z0 + s), (x + 0.022, rail_y + s * 0.4 + 0.008, z1 - s), slats, 0.0015)
    # Upright tie-down posts at the corners and along the sides, each with a lashing eye at its top.
    if posts:
        post_top = max(ytop - 0.012, rail_y + 0.05)
        zs = [z0 + s / 2, z0 + (z1 - z0) / 3, z0 + 2 * (z1 - z0) / 3, z1 - s / 2]
        for x in (x0 + s / 2, x1 - s / 2):
            for z in zs:
                square_tube(P, (x, rail_y, z), (x, post_top, z), s * 0.8, frame)
                P.tube((x, post_top + 0.006, z), (0, 0, 1), 0.012, 0.006, 0.006, frame, n=14)
        # Top rail along each side, joining the posts.
        for x in (x0 + s / 2, x1 - s / 2):
            square_tube(P, (x, post_top - 0.012, z0 + s / 2), (x, post_top - 0.012, z1 - s / 2), s * 0.7, frame)
    # Welds where the side rails meet the cross rails.
    for x in (x0 + s, x1 - s):
        for z in (z0 + s, z1 - s):
            P.weld((x, rail_y + s / 2, z - 0.01), (x, rail_y + s / 2, z + 0.01), frame, w=0.005, h=0.002)


def lamp_bar(P, lo, hi, roof_y, n_lamps=4, frame="paint_frame", body="black_metal", lens="lamp_lens", rim="chrome", clamp="raw_steel"):
    """A roof lamp bar: a box-section bar on two clamp feet over the roof, the lamps along it facing forward
    (+z) on their own brackets, and the cable loom along the bar's back."""
    x0, x1, z0, z1, y1 = lo[0], hi[0], lo[2], hi[2], hi[1]
    r = min(0.07, (y1 - roof_y) * 0.32, (x1 - x0) / (2.6 * n_lamps))
    bar_y = roof_y + 0.07
    zc = z0 + 0.05
    for x in (x0 + 0.12, x1 - 0.12):
        clamp_foot(P, x, zc, roof_y, bar_y - 0.02, frame, "rubber", w=0.05, d=0.08, bolt=clamp)
    P.box((x0 + 0.02, bar_y - 0.02, zc - 0.02), (x1 - 0.02, bar_y + 0.02, zc + 0.02), frame, 0.003)
    for i in range(n_lamps):
        x = x0 + 0.08 + (x1 - x0 - 0.16) * (i + 0.5) / n_lamps
        c = (x, bar_y + 0.02 + r * 1.15, min(z1 - 0.01 - r * 0.2, zc + 0.06))
        round_lamp(P, c, (0, 0, 1), r, r * 0.9, body, lens, rim, bracket=(x, bar_y + 0.02, zc), bolt=clamp)
    P.cyl(((x0 + x1) / 2, bar_y, zc - 0.026), (1, 0, 0), 0.006, x1 - x0 - 0.1, pick(P, "black_metal", "rubber", frame), n=8)


def front_lamps(P, lo, hi, base_y, base_z, n=2, body="black_metal", lens="lamp_lens", rim="chrome", bolt="raw_steel", frame="paint_frame", reach=0.0):
    """A pair (or n) of round spot or flood lamps standing on the bumper's top (base_y at base_z), one near
    each end of the old box, facing forward. `reach` carries each lamp forward on a longer foot plate, for a
    truck whose grille is flush behind its bumper."""
    x0, x1, y1, z1 = lo[0], hi[0], hi[1], hi[2]
    r = min(0.075, (y1 - base_y) / 2.6, (z1 - lo[2]) / 1.4)
    xs = [x0 + r * 1.2, x1 - r * 1.2] if n == 2 else [x0 + r * 1.2 + (x1 - x0 - 2.4 * r) * i / (n - 1) for i in range(n)]
    for x in xs:
        c = (x, base_y + 0.008 + r * 1.35, min(z1 - r * 0.25, base_z + r * 0.6) + reach)
        round_lamp(P, c, (0, 0, 1), r, r * 0.9, body, lens, rim, bracket=(x, base_y, base_z + reach), bolt=bolt)
        if frame in P.tags:
            P.box((x - r * 0.7, base_y - 0.002, base_z - r * 0.45), (x + r * 0.7, base_y + 0.004, base_z + reach + r * 0.45), frame, 0.0015)


def oil_cooler(P, lo, hi, base_y, frame="paint_frame", core="raw_steel", hose="rubber", union="brass"):
    """An oil cooler: a finned core in a frame, standing on two legs bolted to a top face at base_y (the
    bumper's top), with its two hoses back."""
    z0, z1 = lo[2], hi[2]
    P.box((lo[0], lo[1] + 0.02, z0), (hi[0], hi[1], z0 + 0.008), frame, 0.002)
    P.box((lo[0] + 0.02, lo[1] + 0.04, z0 + 0.008), (hi[0] - 0.02, hi[1] - 0.02, z1 - 0.012), core, 0.001)
    for k in range(18):
        y = lo[1] + 0.045 + k * (hi[1] - lo[1] - 0.07) / 17
        P.box((lo[0] + 0.022, y, z1 - 0.012), (hi[0] - 0.022, y + 0.003, z1 - 0.004), core, 0.0)
    for x in (lo[0] + 0.02, hi[0] - 0.02):
        P.box((x - 0.012, base_y, z0 - 0.06), (x + 0.012, lo[1] + 0.03, z0 + 0.008), frame, 0.002)
        P.box((x - 0.025, base_y, z0 - 0.07), (x + 0.025, base_y + 0.006, z0 - 0.02), frame, 0.001)
        P.bolt((x, base_y + 0.006, z0 - 0.045), (0, 1, 0), core, s=0.011, h=0.005, washer=True, stud=0.004)
    for x in (lo[0] + 0.06, hi[0] - 0.06):
        P.cyl((x, hi[1] - 0.03, z0 - 0.02), (0, 0, 1), 0.012, 0.04, pick(P, hose, frame), n=14)
        P.cyl((x, hi[1] - 0.03, z0 - 0.002), (0, 0, 1), 0.015, 0.008, pick(P, union, core), n=14)


def winch(P, lo, hi, face_z, plate_y, cable="raw_steel", frame="paint_frame", steel="raw_steel", direction=1, coil=True, hook_out=True):
    """A drum winch on a mounting plate bolted to a face (z = face_z, the plate from plate_y[0] to plate_y[1]),
    built out along +z (direction 1, the front) or -z (-1, the rear): end frames, the drum with its cable wound
    on in layers, the motor (round) on one end and the gearbox on the other, the clutch lever, tie rods, a
    roller fairlead and the hook."""
    d = direction
    x0, x1 = lo[0], hi[0]
    y0, y1 = lo[1], hi[1]
    zf = face_z
    zb = hi[2] if d > 0 else lo[2]              # the far side of the old box
    depth = abs(zb - zf)
    # Mounting plate, bolted to the face.
    py0, py1 = min(plate_y[0], y0), max(plate_y[1], y0 + 0.05)
    P.box((x0 + 0.02, py0, min(zf, zf + d * 0.012)), (x1 - 0.02, py1, max(zf, zf + d * 0.012)), frame, 0.002)
    for x in (x0 + 0.06, x1 - 0.06):
        for y in (py0 + 0.025, py1 - 0.025):
            P.bolt((x, y, zf + d * 0.012), (0, 0, d), steel, s=0.016, h=0.008, washer=True, stud=0.006)
    # Drum, between end frames.
    yc = (y0 + y1) / 2
    zc = zf + d * (0.012 + depth * 0.45)
    r_drum = min((y1 - y0) * 0.22, depth * 0.22)
    xa, xb = x0 + (x1 - x0) * 0.3, x1 - (x1 - x0) * 0.3
    L = xb - xa
    zl = zc + d * (r_drum * 2.2)                    # the fairlead's face
    zs = sorted((zf, zl + d * 0.012))
    for x in (xa - 0.006, xb + 0.006):
        P.box((x - 0.006, y0 + 0.01, zs[0]), (x + 0.006, y1 - 0.01, zs[1]), frame, 0.002)
    P.cyl(((xa + xb) / 2, yc, zc), (1, 0, 0), r_drum, L, steel, n=36)
    for x in (xa + 0.004, xb - 0.004):
        P.cyl((x, yc, zc), (1, 0, 0), r_drum * 1.9, 0.006, steel, n=36)
    if coil:
        cable_coil(P, ((xa + xb) / 2, yc, zc), (1, 0, 0), r_drum, L - 0.014, 0.011, 3, cable)
    # Motor (round, finned) and gearbox (box) at the ends.
    rm = min((y1 - y0) * 0.36, depth * 0.36)
    xm0, xm1 = xb + 0.012, x1 - 0.01
    P.cyl(((xm0 + xm1) / 2, yc, zc), (1, 0, 0), rm, xm1 - xm0, frame, n=36, bevel=0.003)
    for k in range(5):
        x = xm0 + (xm1 - xm0) * (k + 0.5) / 5
        P.cyl((x, yc, zc), (1, 0, 0), rm * 1.06, 0.004, frame, n=36)
    P.cyl((xm1, yc, zc), (1, 0, 0), rm * 0.5, 0.01, steel, n=20)
    P.box((x0 + 0.01, yc - rm, zc - rm), (xa - 0.012, yc + rm, zc + rm), frame, 0.004)
    # Clutch lever on the gearbox.
    P.beam(((x0 + xa) / 2, yc + rm, zc), ((x0 + xa) / 2, yc + rm + 0.05, zc + d * 0.03), 0.012, 0.006, steel)
    P.cyl(((x0 + xa) / 2, yc + rm + 0.055, zc + d * 0.032), (0, 1, 0), 0.011, 0.02, pick(P, "black_metal", "rubber", steel), n=12)
    # Tie rods between the end frames.
    for y in (y0 + 0.02, y1 - 0.02):
        P.cyl(((xa + xb) / 2, y, zc + d * r_drum * 1.3), (1, 0, 0), 0.006, L + 0.03, steel, n=10)
    # Roller fairlead at the front of the frames and the cable out to the hook.
    fy0, fy1 = yc - 0.05, yc + 0.05
    # An open frame round the rollers, so the wound drum shows through and round it.
    zz = (min(zl, zl + d * 0.012), max(zl, zl + d * 0.012))
    for y in (fy0 - 0.02, fy1 + 0.005):
        P.box((xa - 0.02, y, zz[0]), (xb + 0.02, y + 0.015, zz[1]), frame, 0.002)
    for x in (xa - 0.02, xb + 0.005):
        P.box((x, fy0 - 0.02, zz[0]), (x + 0.015, fy1 + 0.02, zz[1]), frame, 0.002)
    for x in (xa - 0.0125, xb + 0.0125):
        for y in (fy0 - 0.0125, fy1 + 0.0125):
            P.bolt((x, y, zz[1] if d > 0 else zz[0]), (0, 0, d), steel, s=0.012, h=0.006)
    for y in (fy0, fy1):
        P.cyl(((xa + xb) / 2, y, zl + d * 0.02), (1, 0, 0), 0.013, 0.12, steel, n=16)
    for x in ((xa + xb) / 2 - 0.05, (xa + xb) / 2 + 0.05):
        P.cyl((x, yc, zl + d * 0.02), (0, 1, 0), 0.013, 0.1, steel, n=16)
    P.cyl(((xa + xb) / 2, yc + r_drum, (zc + zl) / 2), (0, 0, 1), 0.0055, abs(zl - zc), cable, n=10)
    if hook_out:
        # The cable on through the rollers to the hook's eye.
        P.cyl(((xa + xb) / 2, yc, zl + d * 0.0225), (0, 0, 1), 0.0055, 0.05, cable, n=10)
        hook(P, ((xa + xb) / 2, yc - 0.005, zl + d * 0.045), (0, 1, 0), steel, size=0.05)


def roll_cage(P, lo, hi, foot_y, top_y, tube="paint", foot="black_metal", r=0.022, brace=True):
    """A roll cage of round tube (a real cage is round tube): four posts on foot plates bolted down (the plates
    from foot_y[0], sunk in the floor, to foot_y[1]), a hoop across at each end, side rails along the top,
    corner braces, and a cross brace between the rear posts. Posts at the old box's corners."""
    x0, x1 = lo[0] + 0.05, hi[0] - 0.05
    z0, z1 = lo[2] + 0.05, hi[2] - 0.05
    yt = top_y - r
    bolt_tag = pick(P, "raw_steel", foot)
    for x in (x0, x1):
        sx = 1 if x > 0 else -1
        for z in (z0, z1):
            sz = 1 if z == z1 else -1
            P.box((x - 0.05, foot_y[0], z - 0.05), (x + 0.05, foot_y[1], z + 0.05), foot, 0.002)
            for dx in (-0.034, 0.034):
                for dz in (-0.034, 0.034):
                    P.bolt((x + dx, foot_y[1], z + dz), (0, 1, 0), bolt_tag, s=0.014, h=0.007, washer=True, stud=0.004)
            P.cyl((x, (foot_y[1] + yt) / 2, z), (0, 1, 0), r, yt - foot_y[1] + 0.002, tube, n=24, bevel=0.0)
            P.tube((x, foot_y[1] + 0.003, z), (0, 1, 0), r + 0.005, r - 0.002, 0.006, foot, n=24)      # the weld round its foot
            P.cyl((x, yt, z), (0, 1, 0), r, 2 * r * 0.98, tube, n=24, bevel=0.004)                      # the corner node
            # Corner braces: post to hoop, post to side rail.
            P.cyl((x - sx * 0.09, yt - 0.09, z), (-sx, 1, 0), r * 0.6, 0.255, tube, n=14, bevel=0.0)
            P.cyl((x, yt - 0.09, z - sz * 0.09), (0, 1, -sz), r * 0.6, 0.255, tube, n=14, bevel=0.0)
        P.cyl((x, yt, (z0 + z1) / 2), (0, 0, 1), r, z1 - z0, tube, n=24, bevel=0.0)                     # side rail
    for z in (z0, z1):
        P.cyl((0.0, yt, z), (1, 0, 0), r, x1 - x0, tube, n=24, bevel=0.0)                               # hoop
    if brace:
        ya, yb = foot_y[1] + 0.06, yt - 0.06
        L = math.hypot(x1 - x0, yb - ya)
        for sgn in (1, -1):
            P.cyl((0.0, (ya + yb) / 2, z0), (x1 - x0, sgn * (yb - ya), 0), r * 0.75, L, tube, n=18, bevel=0.0)
        P.box((-0.05, (ya + yb) / 2 - 0.05, z0 - 0.004), (0.05, (ya + yb) / 2 + 0.05, z0 + 0.004), foot, 0.002)   # the plate where they cross
        for dx in (-0.03, 0.03):
            for dy in (-0.03, 0.03):
                P.bolt((dx, (ya + yb) / 2 + dy, z0 - 0.004), (0, 0, -1), bolt_tag, s=0.011, h=0.005, washer=False, stud=0.0)


def bullbar(P, lo, hi, face_z, bolts, frame="paint_frame", steel="raw_steel", r=0.024, inner_x=0.38, gap_x=0.2):
    """A bull bar of round tube on two mounting plates bolted to the bumper's face (z = face_z; `bolts` are
    the fixing points, design frame): from each plate an arm with a gusset runs forward to an upright; a top
    hoop joins the uprights across the truck, with two inner uprights down to the lower bars, which stop
    either side of the middle (gap_x) so a winch can sit between them."""
    y0, y1 = lo[1], hi[1]
    zt = hi[2] - r                                  # the tubes' centre plane
    yt, yb = y1 - r, y0 + r + 0.006
    xs = sorted({round(abs(b[0]), 3) for b in bolts})
    xm = sum(xs) / len(xs) if xs else hi[0] - 0.07  # the mounting plate's centre
    ym = sum(b[1] for b in bolts) / len(bolts) if bolts else (y0 + 0.07)
    for sx in (1, -1):
        x = sx * xm
        P.box((x - 0.055, ym - 0.065, face_z), (x + 0.055, ym + 0.065, face_z + 0.01), frame, 0.002)
        for b in bolts:
            if b[0] * sx > 0:
                P.bolt((b[0], b[1], face_z + 0.01), (0, 0, 1), steel, s=0.019, h=0.01, washer=True, stud=0.006)
        # The arm (a box section, flat plate welded up) and its gusset up to the upright.
        P.box((x - 0.02, ym - 0.03, face_z + 0.01), (x + 0.02, ym + 0.03, zt), frame, 0.002)
        P.hull([(x - 0.004, ym + 0.03, face_z + 0.012), (x + 0.004, ym + 0.03, face_z + 0.012),
                (x - 0.004, ym + 0.03, zt - r), (x + 0.004, ym + 0.03, zt - r),
                (x - 0.004, ym + 0.16, zt - r), (x + 0.004, ym + 0.16, zt - r)], frame, 0.001)
        for xx in (x - 0.02, x + 0.02):
            P.weld((xx, ym - 0.03, face_z + 0.012), (xx, ym + 0.03, face_z + 0.012), frame, w=0.006, h=0.002, n=(0, 0, 1))
        # Outer upright, the corner into the top hoop, the inner upright.
        P.cyl((x, (yb + yt) / 2, zt), (0, 1, 0), r, yt - yb, frame, n=24, bevel=0.0)
        P.cyl((x, yt, zt), (0, 1, 0), r, 2 * r * 0.98, frame, n=24, bevel=0.006)
        P.cyl((sx * inner_x, (yb + yt) / 2, zt), (0, 1, 0), r * 0.8, yt - yb, frame, n=20, bevel=0.0)
        # Lower bar from the truck's side to the gap, capped at both ends.
        xa, xb = sorted((sx * gap_x, sx * (hi[0] - 0.004)))
        P.cyl(((xa + xb) / 2, yb, zt), (1, 0, 0), r, xb - xa, frame, n=24, bevel=0.004)
        for xe in (xa, xb):
            P.cyl((xe, yb, zt), (1, 0, 0), r * 0.55, 0.006, pick(P, "black_metal", "rubber", steel), n=16)
        # Lamp tab on the upright (a drilled plate, for the spot lamps or a number plate).
        P.box((x - 0.03, yt - 0.14, zt + r - 0.002), (x + 0.03, yt - 0.08, zt + r + 0.004), frame, 0.0015)
        P.bolt((x, yt - 0.11, zt + r + 0.004), (0, 0, 1), steel, s=0.011, h=0.005, washer=True, stud=0.0)
    P.cyl((0.0, yt, zt), (1, 0, 0), r, 2 * xm, frame, n=24, bevel=0.0)       # the top hoop
