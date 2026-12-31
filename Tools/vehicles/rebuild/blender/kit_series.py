"""Pressed short and long utility body details, in metres in the game's design frame."""

import math
import sys
from pathlib import Path

from mathutils import Vector
import kit_running

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import finish_vehicle  # noqa: E402

UP = (0, 1, 0)
FACE = (0, 0, 1)
BACK = (0, 0, -1)
RAKE = 0.105


def restore_materials(folder, vehicle):
    """Read the finishes before Blender replaces the in-place GLBs."""
    per, common = finish_vehicle.old_materials(folder, vehicle)
    # Some legacy exports contain Blender's default grey. For a new slot
    # copy the truck's actual in-game finish from a matching component.
    for part in vehicle["parts"]:
        if part["id"] not in ("lampL", "doorL"):
            continue
        for surface in part["surfaces"]:
            tag = surface["tag"]
            if tag in ("rubber", "raw_steel", "lamp_lens", "black_metal", "glass"):
                common[tag] = dict(
                    common[tag],
                    pbrMetallicRoughness={
                        "baseColorFactor": surface["color"] + [0.32 if tag == "glass" else 1],
                        "metallicFactor": surface["metallic"],
                        "roughnessFactor": surface["roughness"],
                    },
                )

    def restore(pid):
        finish_vehicle.same_materials(Path(folder) / "parts" / (pid + ".glb"), per[pid], common)

    return restore


def headlight(p, s, long):
    # On the Scout the lamp hangs on a folded carrier from the inboard
    # service bolts. Its pivot remains the centre of the original fixing pair.
    x, y, z = (0.620, 0.920, 2.091) if long else (0.616, 0.878, 1.750)
    if not long:
        p.box((s * 0.337, 0.845, 1.720), (s * 0.387, 1.071, 1.750), "raw_steel", 0.003)
        for h in (-1, 1):
            p.beam(
                (s * 0.362, 0.960 + h * 0.09, 1.724), (x * s, y + h * 0.068, 1.717), 0.028, 0.012, "raw_steel", up=FACE
            )
            p.bolt((s * 0.36, 0.96 + h * 0.09, 1.75), FACE, "raw_steel", s=0.013, h=0.005, stud=0)
    c = Vector((x * s, y, z))
    p.cyl(c - Vector(FACE) * 0.019, FACE, 0.068, 0.041, "raw_steel", n=80, r2=0.098)
    p.tube(c, FACE, 0.114, 0.094, 0.014, "rubber", n=96)
    p.sweep_ring(
        c,
        FACE,
        [
            (0.110, -0.005),
            (0.110, 0.007),
            (0.104, 0.016),
            (0.096, 0.020),
            (0.088, 0.020),
            (0.087, 0.016),
            (0.091, 0.012),
            (0.092, -0.005),
        ],
        "chrome",
        n=112,
    )
    p.cyl(c + Vector(FACE) * 0.009, FACE, 0.089, 0.016, "lamp_lens", n=112, bevel=0.002)
    for i in range(-11, 12):
        dx = i * 0.0074
        h = math.sqrt(0.086**2 - dx**2)
        p.box((c.x + dx - 0.0022, y - h, z + 0.0167), (c.x + dx + 0.0022, y + h, z + 0.0183), "lamp_lens", 0.00045)
    for a in (0.5, 2.6, 4.7):
        p.cyl((c.x + 0.099 * math.cos(a), y + 0.099 * math.sin(a), z + 0.018), FACE, 0.0035, 0.004, "raw_steel", n=20)


def marker(p, x, y, z, colour):
    p.cyl((x, y, z + 0.003), FACE, 0.042, 0.008, "rubber", n=56)
    p.cyl((x, y, z + 0.010), FACE, 0.039, 0.009, "chrome", n=56)
    p.cyl((x, y, z + 0.022), FACE, 0.034, 0.019, colour, n=64, r2=0.030, bevel=0.003)
    for i in range(-3, 4):
        d = i * 0.007
        w = math.sqrt(0.027**2 - d * d)
        p.box((x - w, y + d - 0.001, z + 0.031), (x + w, y + d + 0.001, z + 0.0325), colour, 0.00035)
    for dx in (-0.036, 0.036):
        p.cyl((x + dx, y, z + 0.015), FACE, 0.0022, 0.003, "chrome", n=12)


def grille(p, long):
    z = 2.066 if long else 1.714
    top = 1.079
    # Lower valance, four folded returns and recessed moulded lattice.
    half = 0.52 if long else 0.50
    p.box((-half, 0.620, z - 0.014), (half, 0.691, z + 0.009), "paint", 0.0025)
    p.box((-half, 1.036, z - 0.014), (half, top, z + 0.009), "paint", 0.0025)
    for s in (1, -1):
        p.box((s * 0.312, 0.688, z - 0.014), (s * half, 1.038, z + 0.009), "paint", 0.002)
        p.box((s * 0.303, 0.679, z - 0.036), (s * 0.317, 1.044, z + 0.016), "black_metal", 0.002)
        p.box((s * 0.473, 0.628, z + 0.009), (s * 0.481, 1.063, z + 0.012), "paint", 0.001)
        for y in (0.701, 0.832, 0.963, 1.046):
            p.bolt((s * 0.451, y, z + 0.009), FACE, "paint", s=0.011, h=0.004, stud=0)
        if long:
            # Keep the original grille's lamp seats and indicator circuits.
            p.box((s * 0.514, 0.632, z - 0.018), (s * 0.898, 1.117, z + 0.012), "paint", 0.002)
            p.box((s * 0.544, 0.802, z + 0.009), (s * 0.735, 1.038, z + 0.016), "raw_steel", 0.002)
            for y in (0.83, 1.01):
                p.cyl((s * 0.62, y, z + 0.021), FACE, 0.014, 0.030, "raw_steel", n=24)
            marker(p, s * 0.805, 0.825, z + 0.012, "lamp_amber")
            marker(p, s * 0.805, 0.959, z + 0.012, "lamp_lens")
    p.box((-0.304, 0.682, z - 0.037), (0.304, 1.043, z - 0.032), "black_metal", 0.001)
    for y in (0.682, 1.038):
        p.box((-0.318, y - 0.009, z - 0.026), (0.318, y + 0.009, z + 0.018), "black_metal", 0.002)
    for i in range(-10, 11):
        x = i * 0.0285
        w = 0.004 if i % 5 else 0.007
        p.box((x - w, 0.689, z - 0.032), (x + w, 1.034, z + 0.011), "black_metal", 0.0009)
    for i in range(1, 13):
        y = 0.685 + i * 0.027
        p.box((-0.305, y - 0.0035, z - 0.014), (0.305, y + 0.0035, z + 0.015), "black_metal", 0.001)
    p.box((-0.184, 1.048, z + 0.009), (0.184, 1.071, z + 0.012), "chrome", 0.001)
    for x in (-0.17, 0.17):
        p.rivet((x, 1.059, z + 0.012), FACE, "paint", r=0.003)


def spare(p, centre, rear=False):
    # This carrier travels with the opening panel. The Scout's separate
    # catalogue spare remains on the back door, with its original studs.
    axis = BACK if rear else UP
    c = Vector(centre)
    normal = Vector(axis)
    kit_running.build_wheel(
        p,
        c,
        1,
        0.398,
        0.205,
        rim_r=0.207,
        hub_r=0.103,
        axis=axis,
        hub_face=-0.110 if rear else -0.102,
        holes=5,
        nuts=5,
        hole_r=0.027,
        lugs=40,
        rim_tag="raw_steel",
        valve_tag="raw_steel",
    )
    # Keep 110 mm from bonnet skin to hub centre. This leaves the spare
    # below the height that would make Jump continue onto the cab roof.
    p.cyl(
        c - (0.121 if rear else 0.104) * normal, axis, 0.102, 0.028 if rear else 0.012, "raw_steel", n=64, bevel=0.002
    )
    for s in (-1, 1):
        if rear:
            p.box((s * 0.035, 0.762, -2.662), (s * 0.076, 1.109, -2.618), "raw_steel", 0.002)
            p.beam((s * 0.07, 0.791, -2.661), (s * 0.036, 0.995, -2.70), 0.022, 0.018, "raw_steel", up=BACK)
        else:
            p.box((s * 0.043, c.y - 0.110, c.z - 0.23), (s * 0.074, c.y - 0.101, c.z + 0.23), "raw_steel", 0.002)
        pad = (c.x + s * 0.294, c.y, c.z)
        p.cyl(Vector(pad) - normal * (0.120 if rear else 0.098), axis, 0.049, 0.035 if rear else 0.024, "rubber", n=48)
    if not rear:
        p.box((-0.095, c.y - 0.110, c.z - 0.043), (0.095, c.y - 0.099, c.z + 0.043), "raw_steel", 0.002)


def waist(p, s, x, y, z0, z1):
    # Rolled galvanised capping with hammer-set rivets on the flange.
    p.box((s * (x - 0.009), y - 0.016, z0), (s * (x + 0.005), y + 0.006, z1), "raw_steel", 0.0015)
    p.box((s * (x - 0.019), y + 0.004, z0), (s * (x + 0.008), y + 0.009, z1), "raw_steel", 0.001)
    p.rivets(
        (s * (x + 0.005), y - 0.008, z0 + 0.029),
        (s * (x + 0.005), y - 0.008, z1 - 0.029),
        0.097,
        (s, 0, 0),
        "raw_steel",
        r=0.0038,
    )


def handle(p, s, x, y, z, metal="paint_frame"):
    """Recess shadow, folded paddle, chrome lock and four peened fasteners."""
    p.box((s * (x - 0.002), y - 0.062, z - 0.052), (s * (x + 0.004), y + 0.062, z + 0.052), "rubber", 0.003)
    p.box((s * (x + 0.003), y - 0.054, z - 0.043), (s * (x + 0.006), y + 0.054, z + 0.043), metal, 0.0015)
    p.beam(
        (s * (x + 0.009), y, z - 0.032),
        (s * (x + 0.016), y - 0.025, z + 0.034),
        0.021,
        0.01,
        "rubber",
        up=(s, 0, 0),
        bevel=0.002,
    )
    p.cyl((s * (x + 0.012), y + 0.028, z - 0.023), (s, 0, 0), 0.015, 0.018, "chrome", n=40)
    p.box((s * (x + 0.020), y + 0.021, z - 0.0245), (s * (x + 0.022), y + 0.035, z - 0.0215), "rubber", 0)
    for dz in (-0.045, 0.045):
        for dy in (-0.054, 0.054):
            p.rivet((s * (x + 0.004), y + dy, z + dz), (s, 0, 0), "raw_steel", r=0.003)


def safari(p, hoops):
    # The inner skin has real openings between the four hoop stations.
    p.box((-0.64, 1.8175, -2.592), (0.64, 1.82, 0.619), "paint", 0.001)
    for s in (-1, 1):

        def edge(x, z, lift=0, side=s):
            return Vector((side * x, 1.820 - (x - 0.64) * 0.20 + lift, z))

        def strip(x0, x1, z0, z1, tag="paint", d=0, t=0.003):
            p.hull([edge(x, z, y) for x in (x0, x1) for z in (z0, z1) for y in (d - t, d)], tag, 0)

        strip(0.64, 0.686, -2.592, 0.619)
        strip(0.817, 0.848, -2.592, 0.619)
        last = -2.592
        for a, b in ((-2.332, -1.624), (-1.384, -0.769)):
            strip(0.686, 0.817, last, a)
            strip(0.686, 0.817, a, b, "glass")
            for x in (0.686, 0.817):
                strip(x - 0.009, x + 0.009, a - 0.008, b + 0.008, "rubber", 0.006, 0.011)
            for z in (a, b):
                strip(0.692, 0.811, z - 0.009, z + 0.009, "rubber", 0.006, 0.011)
            last = b
        strip(0.686, 0.817, last, 0.619)
        p.box((s * 0.844, 1.756, -2.625), (s * 0.848, 1.779, 0.649), "paint", 0.001)
        p.box((s * 0.841, 1.747, -2.628), (s * 0.882, 1.758, 0.649), "raw_steel", 0.0015)
        p.rivets((s * 0.848, 1.766, -2.568), (s * 0.848, 1.766, 0.616), 0.084, (s, 0, 0), "paint", r=0.0034)
        # Full-length cargo rails outside the footprint of the removable centre rack.
        p.box((s * 0.682, 1.854, -2.483), (s * 0.700, 1.871, 0.243), "paint_frame", 0.002)
        for z in hoops:
            p.box((s * 0.773, 1.863, z - 0.012), (s * 0.797, 1.927, z + 0.012), "paint_frame", 0.002)
            p.bolt((s * 0.797, 1.905, z), (s, 0, 0), "raw_steel", s=0.010, h=0.005, stud=0)
        p.box((s * 0.777, 1.916, -2.465), (s * 0.793, 1.935, 0.216), "paint_frame", 0.002)
    for z0, z1 in ((-2.625, -2.59), (0.617, 0.649)):
        p.prism(
            [(-0.848, 1.754), (0.848, 1.754), (0.848, 1.779), (0.64, 1.82), (-0.64, 1.82), (-0.848, 1.779)],
            "z",
            z0,
            z1,
            "paint",
            0.001,
        )
    # Ventilated cap on spacers below the crossbars, clear of the roof upgrade seats.
    # Notch the top sheet around the searchlight's original pressed seat.
    for z0, z1, right in ((-2.621, -1.005, 0.647), (-1.005, -0.765, 0.43), (-0.765, 0.665, 0.647)):
        p.box((-0.647, 1.833, z0), (right, 1.837, z1), "paint", 0.001)
        for x in (-0.637, right - 0.010):
            p.box((x - 0.008, 1.827, z0), (x + 0.008, 1.834, z1), "paint", 0.001)
    p.box((0.437, 1.819, -1.0), (0.643, 1.8255, -0.77), "paint", 0.001)
    for z in (-2.55, -2.012, -1.143, -0.214, 0.55):
        p.box((-0.60, 1.819, z - 0.010), (0.60, 1.834, z + 0.010), "paint", 0.001)
        for x in (-0.568, -0.285, 0.285, 0.568):
            p.rivet((x, 1.837, z), UP, "raw_steel", r=0.005)


def parked_arm(p, s):
    # Retain the Scout's high spindle. A dogleg arm reaches down to the
    # horizontal blade, clear of both seals, without moving its service nut.
    p.beam((s * 0.62, 1.784, 0.506), (s * 0.547, 1.416, 0.496), 0.012, 0.006, "chrome", up=FACE)
    p.box((s * 0.536, 1.405, 0.484), (s * 0.558, 1.427, 0.50), "chrome", 0.002)
    p.box((s * 0.402, 1.412, 0.482), (s * 0.692, 1.420, 0.490), "paint_frame", 0.001)
    p.box((s * 0.403, 1.414, 0.477), (s * 0.691, 1.418, 0.483), "rubber", 0.0004)
    for x in (0.434, 0.660):
        p.beam((s * x, 1.416, 0.488), (s * 0.547, 1.416, 0.497), 0.006, 0.004, "paint_frame", up=FACE)


def tail_posts(p, z, sill, top, half, outer):
    """Sealed quarter panes either side of the door glass."""
    for s in (-1, 1):
        for x in (half - 0.032, half + 0.032):
            p.box((s * (x - 0.007), sill, z - 0.006), (s * (x + 0.007), top, z + 0.012), "rubber", 0.001)
        p.box(
            (s * (half - 0.028), sill - 0.013, z - 0.009), (s * (half + 0.028), top + 0.01, z + 0.014), "paint", 0.002
        )
        p.rivets(
            (s * half, sill + 0.018, z - 0.009), (s * half, top - 0.018, z - 0.009), 0.103, BACK, "paint", r=0.0035
        )
        p.box((s * half, sill - 0.023, z - 0.009), (s * outer, sill - 0.013, z + 0.004), "paint", 0.001)


def opening_seam(p, z, half, y0, y1):
    for s in (-1, 1):
        p.box((s * (half - 0.006), y0, z - 0.005), (s * (half + 0.006), y1, z + 0.002), "rubber", 0.001)
        p.box((s * (half + 0.006), y0, z - 0.008), (s * (half + 0.021), y1, z + 0.003), "paint", 0.001)
        p.rivets(
            (s * (half + 0.014), y0 + 0.023, z - 0.008),
            (s * (half + 0.014), y1 - 0.023, z - 0.008),
            0.086,
            BACK,
            "paint",
            r=0.0032,
        )


def tow_eyes(p):
    for s in (-1, 1):
        x = s * 0.477
        p.box((x - 0.042, 0.507, 1.895), (x + 0.042, 0.593, 1.911), "paint_frame", 0.002)
        p.tube((x, 0.550, 1.941), (s, 0, 0), 0.044, 0.027, 0.024, "paint_frame", n=64)
        for dx in (-0.030, 0.030):
            for y in (0.521, 0.579):
                p.bolt((x + dx, y, 1.911), FACE, "chrome", s=0.011, h=0.005, stud=0)
