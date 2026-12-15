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


def roll_cage(P, lo, hi, foot_y, top_y, tube="paint", foot="black_metal", r=0.022, brace=True, main_z=None):
    """A roll cage of round tube (a real cage is round tube): four posts on foot plates bolted down (the plates
    from foot_y[0], sunk in the floor, to foot_y[1]), a hoop across at each end, side rails along the top,
    corner braces, and a cross brace. Posts at the old box's corners. With main_z, a main hoop stands across the
    cab there (behind the front seats) on two more posts, and the cross brace is in it, not in the rear hoop (the
    person, 15 Dec 2026: "the roll cage for the scout should not have a cross brace at the back of the vehicle,
    this should be behind the driver and passenger")."""
    x0, x1 = lo[0] + 0.05, hi[0] - 0.05
    z0, z1 = lo[2] + 0.05, hi[2] - 0.05
    yt = top_y - r
    bolt_tag = pick(P, "raw_steel", foot)
    zs = (z0, z1) if main_z is None else (z0, main_z, z1)
    for x in (x0, x1):
        sx = 1 if x > 0 else -1
        for z in zs:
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
            if z == main_z:
                for sz2 in (1, -1):         # the main hoop's posts are braced to the rail both ways
                    P.cyl((x, yt - 0.09, z - sz2 * 0.09), (0, 1, -sz2), r * 0.6, 0.255, tube, n=14, bevel=0.0)
            else:
                P.cyl((x, yt - 0.09, z - sz * 0.09), (0, 1, -sz), r * 0.6, 0.255, tube, n=14, bevel=0.0)
        P.cyl((x, yt, (z0 + z1) / 2), (0, 0, 1), r, z1 - z0, tube, n=24, bevel=0.0)                     # side rail
    for z in zs:
        P.cyl((0.0, yt, z), (1, 0, 0), r, x1 - x0, tube, n=24, bevel=0.0)                               # hoop
    if brace and main_z is not None:
        z0 = main_z                         # (the cross brace below goes in the main hoop)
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


# ---------------------------------------------------------------------------------------------------------
# More add-ons (asked for by the truck threads, 7 Dec 2026). Each is sized from the old part's box (lo, hi)
# and starts on the face it is fitted to; `d` is +1 or -1, the way the piece faces along its axis.
# ---------------------------------------------------------------------------------------------------------


def square_lamp(P, c, axis, w, h, depth, body="black_metal", lens="lamp_lens", rim="chrome", bracket=None, bolt="raw_steel"):
    """A square work lamp: a pressed box body, a bright bezel frame, the ribbed lens, and a U-bracket down
    to `bracket` (a point it stands on) with its pivot bolts."""
    c, ax = Vector(c), Vector(axis).normalized()
    up = Vector((0, 1, 0)) if abs(ax.y) < 0.9 else Vector((0, 0, 1))
    side = up.cross(ax).normalized()
    up = ax.cross(side).normalized()
    rim = rim if rim in P.tags else body
    P.obox(c - ax * (depth * 0.5), side, up, ax, (w / 2 - 0.004, h / 2 - 0.004, depth * 0.5), body, 0.004)
    P.obox(c - ax * (depth * 1.05), side, up, ax, (w * 0.22, h * 0.22, depth * 0.1), body, 0.002)
    t = 0.008
    for sgn in (-1, 1):
        P.obox(c + up * (sgn * (h / 2 - t / 2)) + ax * 0.003, side, up, ax, (w / 2, t / 2, 0.005), rim, 0.001)
        P.obox(c + side * (sgn * (w / 2 - t / 2)) + ax * 0.003, side, up, ax, (t / 2, h / 2 - t, 0.005), rim, 0.001)
    P.obox(c + ax * 0.001, side, up, ax, (w / 2 - t, h / 2 - t, 0.003), lens, 0.0)
    n = max(3, int(round((w - 2 * t) / 0.022)))
    for k in range(n):
        o = (k + 0.5) / n * (w - 2 * t) - (w / 2 - t)
        P.obox(c + side * o + ax * 0.0045, side, up, ax, (0.003, h / 2 - t - 0.002, 0.001), lens, 0.0)
    if bracket is not None:
        foot = Vector(bracket)
        back = c - ax * (depth * 0.5)
        for sgn in (-1, 1):
            p = back + side * (sgn * (w / 2 + 0.001))
            q = Vector((p.x, foot.y + 0.008, p.z))
            P.beam(tuple(p + up * 0.012), tuple(q), 0.024, 0.005, body, up=tuple(side))
            P.cyl(tuple(p), tuple(side), 0.009, 0.016, bolt, n=10)
        a = back - side * (w / 2 + 0.004)
        b = back + side * (w / 2 + 0.004)
        P.box((min(a.x, b.x) - 0.014, foot.y, min(a.z, b.z) - 0.014), (max(a.x, b.x) + 0.014, foot.y + 0.008, max(a.z, b.z) + 0.014), body, 0.0015)
        P.bolt((back.x, foot.y + 0.008, back.z), (0, 1, 0), bolt, s=0.013, h=0.006, washer=True, stud=0.004)


def air_horns(P, lo, hi, base_y, d=1, body="chrome", foot="black_metal", bolt="raw_steel"):
    """Twin air horns along z (bells facing d): a foot plate bolted to the top face at base_y (the roof), two
    saddles, the long and the short trumpet with rolled bell mouths, their diaphragm cans and the air pipe."""
    body = pick(P, body, "raw_steel", foot)
    foot = pick(P, foot, body)
    cx = (lo[0] + hi[0]) / 2
    z0, z1 = (lo[2], hi[2]) if d > 0 else (hi[2], lo[2])       # z0 the back, z1 the bells
    L = abs(z1 - z0)
    rb = min(0.06, (hi[0] - lo[0]) / 4 - 0.004, (hi[1] - base_y) / 2 - 0.012)
    cy = base_y + 0.022 + rb
    P.box((lo[0] + 0.01, base_y, min(z0, z1) + L * 0.2), (hi[0] - 0.01, base_y + 0.006, min(z0, z1) + L * 0.75), foot, 0.0015)
    for k, (sx, frac) in enumerate(((-1, 1.0), (1, 0.78))):
        x = cx + sx * (rb + 0.004)
        zb = z0 + d * L * (1 - frac) * 0.5
        can = min(rb * 0.75, 0.04)
        P.cyl((x, cy, zb + d * 0.02), (0, 0, d), can, 0.04, body, n=32, bevel=0.003)
        P.cyl((x, cy, zb + d * 0.001), (0, 0, d), can * 0.45, 0.012, bolt, n=6, bevel=0.001)
        zt = zb + d * 0.04
        Lt = abs(z1 - zt) - 0.012
        prof, m = [], 10
        for i in range(m + 1):
            t = i / m
            prof.append((rb * (0.2 + 0.8 * t ** 2.4), t * Lt))
        ring = [(r, a) for (r, a) in prof] + [(max(0.002, r - 0.003), a) for (r, a) in reversed(prof)]
        P.sweep_ring((x, cy, zt), (0, 0, d), ring, body, n=32)
        P.tube((x, cy, zt + d * (Lt + 0.004)), (0, 0, d), rb + 0.004, rb - 0.004, 0.01, body, n=32)
        for f in (0.25, 0.7):
            zs = min(z0, z1) + L * f
            P.box((x - 0.012, base_y + 0.006, zs - 0.008), (x + 0.012, cy - rb * (0.2 + 0.8 * 0.2), zs + 0.008), foot, 0.0015)
            P.box((x - rb * 0.6, cy - rb * 0.55, zs - 0.006), (x + rb * 0.6, cy - rb * 0.2, zs + 0.006), foot, 0.0015)
        P.bolt((x, base_y + 0.006, min(z0, z1) + L * 0.47), (0, 1, 0), bolt, s=0.011, h=0.005)
    # The air pipe joining the two cans, down through the plate.
    za = z0 + d * 0.02
    P.cyl((cx, cy, za), (1, 0, 0), 0.006, 2 * rb + 0.02, pick(P, "brass", bolt), n=12)
    P.cyl((cx, (cy + base_y) / 2, za), (0, 1, 0), 0.006, cy - base_y, pick(P, "brass", bolt), n=12)


def jerry_can(P, lo, hi, tag="paint", cap="raw_steel"):
    """A pressed-steel jerry can filling the box lo..hi (its broad faces along x): seamed body with the pressed
    X on each face, the three-bar handle, spout and cam cap."""
    x0, y0, z0 = lo
    x1, y1, z1 = hi
    hb = y0 + (y1 - y0) * 0.84
    P.box((x0, y0, z0), (x1, hb, z1), tag, 0.012)
    cz = (z0 + z1) / 2
    P.box((x0 - 0.002, y0 + 0.01, cz - 0.004), (x1 + 0.002, hb + 0.002, cz + 0.004), tag, 0.001)      # the seam
    for x, n in ((x0, -1), (x1, 1)):                                                                 # pressed X
        for (za, zb) in ((z0 + 0.03, z1 - 0.03), (z1 - 0.03, z0 + 0.03)):
            P.beam((x + n * 0.001, y0 + 0.05, za), (x + n * 0.001, hb - 0.05, zb), 0.02, 0.005, tag, up=(n, 0, 0), bevel=0.001)
    w = x1 - x0
    for k in (-1, 0, 1):                                                                             # handle bars
        x = (x0 + x1) / 2 + k * w * 0.27
        P.box((x - 0.008, y1 - 0.016, z0 + (z1 - z0) * 0.3), (x + 0.008, y1, z1 - 0.02), tag, 0.004)
        for z in (z0 + (z1 - z0) * 0.3 + 0.008, z1 - 0.028):
            P.box((x - 0.008, hb - 0.004, z - 0.008), (x + 0.008, y1 - 0.008, z + 0.008), tag, 0.002)
    sz = z0 + (z1 - z0) * 0.14
    P.cyl(((x0 + x1) / 2, hb + 0.012, sz), (0, 1, 0), 0.022, 0.03, tag, n=20, bevel=0.002)
    P.cyl(((x0 + x1) / 2, hb + 0.032, sz), (0, 1, 0), 0.026, 0.012, pick(P, cap, tag), n=20, bevel=0.002)
    P.box(((x0 + x1) / 2 - 0.006, hb + 0.036, sz - 0.03), ((x0 + x1) / 2 + 0.006, hb + 0.044, sz + 0.03), pick(P, cap, tag), 0.001)


def jerry_rack(P, lo, hi, face, axis="z", n=2, frame="paint_frame", can="paint", cap="raw_steel", strap="black_metal"):
    """A jerry can rack against a face: a flat-bar tray and back frame bolted to the face (the body side at
    x = face for axis "x", or the back or front at z = face for axis "z"), n cans side by side, a strap bar
    over them with its toggle. lo, hi: the old part's box."""
    frame = pick(P, frame, "black_metal")
    i = 0 if axis == "x" else 2          # the axis out of the face
    j = 2 if axis == "x" else 0          # the axis the cans stand along
    out = 1 if (lo[i] + hi[i]) / 2 > face else -1
    far = hi[i] if out > 0 else lo[i]

    def pt(a, y, b):
        """(along the face, up, out from the face) -> design point."""
        p = [0, y, 0]
        p[j] = a
        p[i] = b
        return tuple(p)

    a0, a1 = lo[j], hi[j]
    y0, y1 = lo[1], hi[1]
    t = 0.005
    # Back plate straps on the face, the tray, the front lip and end cheeks.
    for a in (a0 + 0.03, a1 - 0.03):
        P.box(pt(a - 0.02, y0, face), pt(a + 0.02, y1 - 0.03, face + out * t), frame, 0.001)
        for y in (y0 + 0.05, y1 - 0.08):
            P.bolt(pt(a, y, face + out * t), pt(0, 0, out), pick(P, cap, frame), s=0.013, h=0.006)
    P.box(pt(a0, y0, face), pt(a1, y0 + t, far), frame, 0.001)
    P.box(pt(a0, y0, far - out * t), pt(a1, y0 + 0.06, far), frame, 0.001)
    for a in (a0, a1 - t):
        P.box(pt(a, y0, face), pt(a + t, y0 + 0.12, far), frame, 0.001)
    P.box(pt(a0, y0 + (y1 - y0) * 0.55, face + out * t), pt(a1, y0 + (y1 - y0) * 0.55 + 0.03, face + out * 2 * t), frame, 0.001)
    # The cans.
    wa = (a1 - a0 - 2 * t - 0.004 * (n + 1)) / n
    b0, b1 = sorted((face + out * (2 * t + 0.002), far - out * (t + 0.002)))
    for k in range(n):
        ca = a0 + t + 0.004 + k * (wa + 0.004)
        cl, ch = pt(ca, y0 + t + 0.001, b0), pt(ca + wa, y1 - 0.012, b1)
        if axis == "x":
            # jerry_can's broad faces look along x: here the cans stand across z, so turn the box by building
            # it narrow in z.
            _can_z(P, cl, ch, pick(P, can, frame), cap)
        else:
            jerry_can(P, (min(cl[0], ch[0]), cl[1], min(cl[2], ch[2])), (max(cl[0], ch[0]), ch[1], max(cl[2], ch[2])), pick(P, can, frame), cap)
    # Strap bar over the cans, hinged at one cheek, toggled at the other.
    ys = y0 + (y1 - y0) * 0.62
    P.box(pt(a0 - 0.002, ys, far), pt(a1 + 0.002, ys + 0.03, far + out * 0.004), pick(P, strap, frame), 0.001)
    for a in (a0, a1 - t):
        P.box(pt(a, y0 + 0.1, far - out * 0.02), pt(a + t, ys + 0.03, far), frame, 0.001)
    P.bolt(pt(a1 - 0.02, ys + 0.015, far + out * 0.004), pt(0, 0, out), pick(P, cap, frame), s=0.014, h=0.008)


def _can_z(P, lo, hi, tag, cap):
    """jerry_can with its broad faces along z (a can standing against a body side)."""
    x0, x1 = sorted((lo[0], hi[0]))
    z0, z1 = sorted((lo[2], hi[2]))
    y0, y1 = lo[1], hi[1]
    hb = y0 + (y1 - y0) * 0.84
    P.box((x0, y0, z0), (x1, hb, z1), tag, 0.012)
    cx = (x0 + x1) / 2
    P.box((cx - 0.004, y0 + 0.01, z0 - 0.002), (cx + 0.004, hb + 0.002, z1 + 0.002), tag, 0.001)
    for z, n in ((z0, -1), (z1, 1)):
        for (xa, xb) in ((x0 + 0.03, x1 - 0.03), (x1 - 0.03, x0 + 0.03)):
            P.beam((xa, y0 + 0.05, z + n * 0.001), (xb, hb - 0.05, z + n * 0.001), 0.02, 0.005, tag, up=(0, 0, n), bevel=0.001)
    w = z1 - z0
    for k in (-1, 0, 1):
        z = (z0 + z1) / 2 + k * w * 0.27
        P.box((x0 + (x1 - x0) * 0.3, y1 - 0.016, z - 0.008), (x1 - 0.02, y1, z + 0.008), tag, 0.004)
        for x in (x0 + (x1 - x0) * 0.3 + 0.008, x1 - 0.028):
            P.box((x - 0.008, hb - 0.004, z - 0.008), (x + 0.008, y1 - 0.008, z + 0.008), tag, 0.002)
    sx = x0 + (x1 - x0) * 0.14
    P.cyl((sx, hb + 0.012, (z0 + z1) / 2), (0, 1, 0), 0.022, 0.03, tag, n=20, bevel=0.002)
    P.cyl((sx, hb + 0.032, (z0 + z1) / 2), (0, 1, 0), 0.026, 0.012, pick(P, cap, tag), n=20, bevel=0.002)
    P.box((sx - 0.03, hb + 0.036, (z0 + z1) / 2 - 0.006), (sx + 0.03, hb + 0.044, (z0 + z1) / 2 + 0.006), pick(P, cap, tag), 0.001)


def aerial(P, base, top_y, plate="black_metal", spring="raw_steel", whip="raw_steel", insul="rubber"):
    """A wireless aerial standing on `base` (a point on a top face): a bolted base plate, a ribbed insulator,
    the coil spring (turned rings), a tapering whip to top_y and its tip ball."""
    x, y, z = base
    plate = pick(P, plate, "paint_frame")
    whip = pick(P, whip, plate)
    spring = pick(P, spring, whip)
    insul = pick(P, insul, plate)
    P.box((x - 0.04, y, z - 0.04), (x + 0.04, y + 0.006, z + 0.04), plate, 0.0015)
    for dx in (-0.028, 0.028):
        for dz in (-0.028, 0.028):
            P.bolt((x + dx, y + 0.006, z + dz), (0, 1, 0), spring, s=0.01, h=0.005)
    P.cyl((x, y + 0.006, z), (0, 1, 0), 0.024, 0.04, insul, n=24, centred=False, bevel=0.002, r2=0.018)
    for k in range(3):
        P.cyl((x, y + 0.014 + k * 0.011, z), (0, 1, 0), 0.027 - k * 0.002, 0.004, insul, n=24, centred=False, bevel=0.001)
    ys = y + 0.046
    P.cyl((x, ys, z), (0, 1, 0), 0.008, 0.07, spring, n=12, centred=False, bevel=0.0)
    for k in range(9):
        P.sweep_ring((x, ys + 0.006 + k * 0.007, z), (0, 1, 0), [(0.009, -0.0025), (0.014, -0.0025), (0.016, 0.0), (0.014, 0.0025), (0.009, 0.0025)], spring, n=20)
    P.cyl((x, ys + 0.07, z), (0, 1, 0), 0.011, 0.02, spring, n=6, centred=False, bevel=0.001)
    yw = ys + 0.09
    h = max(0.05, top_y - 0.012 - yw)
    P.cyl((x, yw, z), (0, 1, 0), 0.005, h * 0.5, whip, n=12, centred=False, bevel=0.0, r2=0.0035)
    P.cyl((x, yw + h * 0.5, z), (0, 1, 0), 0.0035, h * 0.5, whip, n=12, centred=False, bevel=0.0, r2=0.002)
    P.cyl((x, yw + h, z), (0, 1, 0), 0.005, 0.012, whip, n=12, centred=False, bevel=0.002)


def wireless_set(P, lo, hi, base_y, case="black_metal", face="paint_trim", knob="raw_steel", dial="glass", foot="rubber"):
    """A wireless set on a shelf or floor at base_y: a pressed case on rubber feet, the front panel (facing
    -z, the driver's side of a dash shelf) with a round tuning dial behind glass, knobs, switches, a
    carrying handle and the cooling louvres."""
    case = pick(P, case, "paint_frame")
    face = pick(P, face, case)
    knob = pick(P, knob, case)
    x0, y0, z0 = lo[0], base_y + 0.008, lo[2]
    x1, y1, z1 = hi
    for x in (x0 + 0.03, x1 - 0.03):
        for z in (z0 + 0.03, z1 - 0.03):
            P.cyl((x, base_y, z), (0, 1, 0), 0.012, 0.009, pick(P, foot, case), n=14, centred=False, bevel=0.001)
    P.box((x0, y0, z0 + 0.004), (x1, y1 - 0.012, z1), case, 0.004)
    P.box((x0 + 0.006, y0 + 0.006, z0), (x1 - 0.006, y1 - 0.018, z0 + 0.005), face, 0.001)
    w, h = x1 - x0, y1 - 0.012 - y0
    r = min(h * 0.3, w * 0.16)
    c = (x0 + w * 0.3, y0 + h * 0.58, z0)
    P.tube(c, (0, 0, 1), r, r * 0.88, 0.006, knob, n=32)
    P.cyl((c[0], c[1], c[2] - 0.0005), (0, 0, 1), r * 0.88, 0.002, pick(P, dial, face), n=32, bevel=0.0)
    for k in range(4):
        x = x0 + w * (0.58 + 0.11 * k)
        P.cyl((x, y0 + h * 0.66, z0 - 0.009), (0, 0, 1), 0.012, 0.018, knob, n=20, bevel=0.002)
        P.box((x - 0.004, y0 + h * 0.3, z0 - 0.012), (x + 0.004, y0 + h * 0.42, z0), knob, 0.001)
    for sx in (x0 + w * 0.2, x1 - w * 0.2):
        P.box((sx - 0.006, y1 - 0.013, (z0 + z1) / 2 - 0.006), (sx + 0.006, y1, (z0 + z1) / 2 + 0.006), knob, 0.001)
    P.box((x0 + w * 0.2 - 0.006, y1 - 0.008, (z0 + z1) / 2 - 0.006), (x1 - w * 0.2 + 0.006, y1, (z0 + z1) / 2 + 0.006), knob, 0.003)
    for k in range(6):
        y = y0 + h * (0.2 + 0.1 * k)
        P.box((x1 - 0.001, y, z0 + (z1 - z0) * 0.25), (x1 + 0.002, y + 0.006, z1 - (z1 - z0) * 0.2), case, 0.0)


def tow_hitch(P, lo, hi, face_z, d=-1, frame="paint_frame", steel="raw_steel", bolts=None):
    """A tow pack on the chassis's end face at z = face_z (facing d, -1 the rear): a drilled drop plate bolted
    to the face with gussets, a pintle jaw with its drop pin and chain, and a tow ball under it."""
    frame = pick(P, frame, "black_metal")
    steel = pick(P, steel, frame)
    cx = (lo[0] + hi[0]) / 2
    y0, y1 = lo[1], hi[1]
    zf = face_z
    t = 0.012
    w = min(0.22, hi[0] - lo[0])
    P.box((cx - w / 2, y0, zf), (cx + w / 2, y1, zf + d * t), frame, 0.002)
    for (bx, by) in (bolts or [(cx + sx * (w / 2 - 0.025), y) for sx in (-1, 1) for y in (y0 + 0.03, y1 - 0.03)]):
        P.bolt((bx, by, zf + d * t), (0, 0, d), steel, s=0.019, h=0.01)
    far = (hi[2] if d > 0 else lo[2])
    reach = abs(far - zf)
    yj = y0 + (y1 - y0) * 0.68
    jz = zf + d * min(reach - 0.02, 0.11)
    # Pintle jaw: two lips out from the plate, the pin down through them.
    for y in (yj + 0.03, yj - 0.03):
        P.box((cx - 0.04, y - 0.009, zf + d * t), (cx + 0.04, y + 0.009, jz), frame, 0.004)
    P.box((cx - 0.04, yj - 0.03, zf + d * t), (cx + 0.04, yj + 0.03, zf + d * (t + 0.02)), frame, 0.002)
    pz = zf + d * (t + abs(jz - zf - d * t) * 0.62)
    P.cyl((cx, yj, pz), (0, 1, 0), 0.011, 0.1, steel, n=16, bevel=0.002)
    P.cyl((cx, yj + 0.052, pz), (0, 1, 0), 0.017, 0.008, steel, n=16, bevel=0.001)
    P.tube((cx + 0.02, yj + 0.058, pz), (0, 0, 1), 0.014, 0.009, 0.005, steel, n=14)
    # Tow ball on a tongue under the jaw.
    yb = y0 + (y1 - y0) * 0.22
    P.box((cx - 0.035, yb - 0.01, zf + d * t), (cx + 0.035, yb + 0.006, jz), frame, 0.003)
    bz = zf + d * (t + abs(jz - zf - d * t) * 0.6)
    P.cyl((cx, yb + 0.006, bz), (0, 1, 0), 0.016, 0.03, steel, n=20, centred=False, bevel=0.002, r2=0.012)
    P.sweep_ring((cx, yb + 0.055, bz), (0, 1, 0), [(0.0, -0.024), (0.012, -0.021), (0.021, -0.012), (0.025, 0.0), (0.021, 0.012), (0.012, 0.021), (0.0, 0.019)], steel, n=24)
    P.bolt((cx, yb - 0.01, bz), (0, -1, 0), steel, s=0.024, h=0.012)
    for sx in (-1, 1):
        x = cx + sx * (w / 2 - 0.006)
        P.hull([(x - 0.004, y0 + 0.01, zf + d * t), (x + 0.004, y0 + 0.01, zf + d * t), (x - 0.004, y1 - 0.01, zf + d * t), (x + 0.004, y1 - 0.01, zf + d * t),
                (x - 0.004, yj - 0.02, zf + d * (t + 0.06)), (x + 0.004, yj - 0.02, zf + d * (t + 0.06))], frame, 0.001)


def sump_guard(P, lo, hi, hang_y, d=1, plate="raw_steel", frame="paint_frame", bolt="raw_steel", hang_x=None):
    """A sump guard under the engine: a thick plate with pressed ribs and drain slots, its leading edge turned
    up (toward d), folded side flanges, and four hanger straps up to the chassis rails' underside at hang_y
    (at x = +-hang_x, default the plate's edges), each bolted."""
    plate = pick(P, plate, "black_metal")
    frame = pick(P, frame, plate)
    x0, x1 = lo[0], hi[0]
    y0 = lo[1]
    t = 0.008
    zb, zf = (lo[2], hi[2]) if d > 0 else (hi[2], lo[2])
    L = abs(zf - zb)
    zk = zf - d * min(0.12, L * 0.25)                    # where the plate turns up
    yk = min(hang_y - 0.02, y0 + 0.09)
    P.box((x0, y0, zb), (x1, y0 + t, zk), plate, 0.002)
    P.hull([(x, y, z) for x in (x0, x1) for (y, z) in ((y0, zk), (y0 + t, zk - d * 0.003), (yk, zf), (yk + t, zf - d * 0.006))], plate, 0.002)
    for x in (x0, x1 - t):
        P.box((x, y0, zb), (x + t, y0 + 0.035, zk), plate, 0.002)
    n = max(2, int((x1 - x0 - 0.1) / 0.11))
    for k in range(n):
        x = x0 + 0.05 + (k + 0.5) * (x1 - x0 - 0.1) / n
        P.box((x - 0.014, y0 - 0.004, zb + d * 0.04), (x + 0.014, y0 + 0.001, zk - d * 0.03), plate, 0.003)        # pressed ribs
    hx = hang_x if hang_x is not None else (x1 - x0) / 2 - 0.02
    cx = (x0 + x1) / 2
    for sx in (-1, 1):
        for z in (zb + d * 0.05, zk - d * 0.04):
            x = cx + sx * hx
            xa = min(max(x, x0 + 0.02), x1 - 0.02)
            P.box((xa - 0.02, y0 + t, z - 0.02), (xa + 0.02, y0 + t + 0.006, z + 0.02), frame, 0.001)
            P.beam((xa, y0 + t + 0.004, z), (x, hang_y - 0.006, z), 0.036, 0.006, frame, up=(0, 0, 1))
            P.box((x - 0.025, hang_y - 0.006, z - 0.025), (x + 0.025, hang_y, z + 0.025), frame, 0.001)
            P.bolt((x, hang_y - 0.006, z), (0, -1, 0), pick(P, bolt, plate), s=0.015, h=0.008)
            P.bolt((xa, y0, z), (0, -1, 0), pick(P, bolt, plate), s=0.015, h=0.006)


def rock_slider(P, lo, hi, rail_x, tube="paint_frame", tread="raw_steel", bolt="raw_steel", legs=3):
    """A rock slider down one side under the sill: a heavy square rail along z at the box's outer edge, a
    grip-tread top plate, kicked-up ends, and `legs` outrigger boxes in to the chassis rail's side at
    x = rail_x, each on a bolted foot plate. lo, hi: this side's box."""
    tube = pick(P, tube, "black_metal")
    tread = pick(P, tread, tube)
    s = 1 if (lo[0] + hi[0]) / 2 > rail_x else -1
    xo = hi[0] if s > 0 else lo[0]
    sq = min(0.07, hi[1] - lo[1] - 0.008)
    xa, xb = sorted((xo, xo - s * sq))
    y0, y1 = lo[1], lo[1] + sq
    z0, z1 = lo[2], hi[2]
    P.box((xa, y0, z0 + 0.06), (xb, y1, z1 - 0.06), tube, 0.004)
    for (za, zb) in ((z0 + 0.06, z0), (z1 - 0.06, z1)):                                       # kicked-up ends
        P.hull([(x, y, z) for x in (xa, xb) for (y, z) in ((y0, za), (y1, za), (y0 + sq * 0.5, zb), (y1, zb))], tube, 0.003)
    xi = xo - s * min(abs(xo - rail_x) * 0.6, sq + 0.07)
    ta, tb = sorted((xo - s * 0.004, xi))
    P.box((ta, y1, z0 + 0.08), (tb, y1 + 0.005, z1 - 0.08), tread, 0.001)
    nb = max(4, int((z1 - z0 - 0.2) / 0.05))
    for k in range(nb):                                                                       # grip bars
        z = z0 + 0.1 + k * (z1 - z0 - 0.2) / (nb - 1)
        P.box((ta + 0.008, y1 + 0.005, z - 0.004), (tb - 0.008, y1 + 0.008, z + 0.004), tread, 0.0)
    for k in range(legs):
        z = z0 + 0.14 + k * (z1 - z0 - 0.28) / max(1, legs - 1)
        la, lb = sorted((xo - s * sq * 0.5, rail_x + s * 0.008))
        P.box((la, y0 + 0.008, z - 0.025), (lb, y1 - 0.004, z + 0.025), tube, 0.003)
        fa, fb = sorted((rail_x, rail_x + s * 0.008))
        P.box((fa, y0 - 0.01, z - 0.05), (fb, y1 + 0.02, z + 0.05), tube, 0.001)
        for dz in (-0.036, 0.036):
            P.bolt((rail_x + s * 0.008, (y0 + y1) / 2 + 0.005, z + dz), (s, 0, 0), pick(P, bolt, tube), s=0.015, h=0.008)
