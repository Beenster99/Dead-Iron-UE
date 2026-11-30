"""The special machines' spare parts (fault-finding stage D5), made in Blender from a script.

Each fault on a tank's tracks, a winch and its power take-off, a crane and its legs, a trailer and the kit
bolted on as upgrades is mended by a new spare bought from the parts book and fitted where it goes
(Source/DeadIron/Sim/Fix/MachineRules.h "SPARES", Docs/Diagnosis.md "Special machines (D5)"). These are
those spares, each a kit item (Data/Kit/items.json, category "spare") the player carries to her:

    trackLink      a cast track link (shoe) with its grouser, its pin pushed half home
    tensioner      a track tensioner: the grease ram, its nipple, clevis and adjusting nut
    sprocketRing   a bolt-on toothed sprocket ring, carried by a lifting bar bolted across it
    shearPin       a tube of two brass winch shear pins and their split pins
    winchClutch    a winch's safety clutch: a lined plate pack on its splined spigot
    winchCable     a coil of steel wire rope on a timber spool with a carrying bar, its hook loop
    winchSolenoid  an electric winch's solenoid pack: a black box, copper studs, a lead
    ptoSelector    a power take-off selector fork on its rod
    ramSeals       a crane ram seal kit: a printed tin, one O-ring tied on
    cranePump      a gear pump: cast body, mounting flange, splined shaft, two ports
    legValve       a leg control valve: a spool valve block with its lever
    trailerPlug    a seven-pin trailer plug on a tail of cable
    towEye         a forged drawbar towing eye on its shank and bolt plate
    airCoupling    an air line palm coupling (gladhand) on a short red hose
    kitFuse        a lamp kit's in-line fuse holder on its loom

Every one is built by the hand tools' own machinery (Tools/tools/blender_hand_tools.py: its materials,
z-fighting check, bake, LODs, previews and Data/Tools/tools.json record), so they draw, are held and are
imported exactly as the tools are; each is held round a round handle at the origin along +x with the palm
on its right, as the hammer is (its HOLDS entry, checked by SimTest/Avatar/grip_test), with nothing else of
it within a hand's reach of the grip.

Run it (Blender 4.2 or later, or the `bpy` module from pip on Python 3.11):

    blender -b --python Tools/tools/blender_machine_spares.py -- [ids...] [--quick] [--no-render]
    python3.11 Tools/tools/blender_machine_spares.py [ids...] [--quick] [--no-render]

With no ids, every spare. It writes Data/Tools/<id>/ and adds (or replaces) only its own entries in
Data/Tools/tools.json. Tools/tools/ue_import_tools.py imports them with the tools.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import blender_hand_tools as H  # noqa: E402
import toolkit as K  # noqa: E402

RIGHT = H.RIGHT


def hold(r):
    """A round handle of radius r at the origin along +x, the palm on its right (the hammer's way)."""
    return {"mid": (0.0, 0.0, 0.0), "along": (1.0, 0.0, 0.0), "palm": RIGHT, "half": r, "wide": r, "round": r}


def grip_bar(name, r, x0, x1, mat, segs=48):
    """A plain round bar along x from x0 to x1 (the handle)."""
    return K.cyl(name, r, x1 - x0, segs, mat, axis="X", at=((x0 + x1) / 2, 0, 0), chamfer=r * 0.2)


# ---------------------------------------------------------------------------------------------
# Tracks

def build_track_link(M):
    """A cast steel track link (shoe) for the Thane: a 0.61 m plate with a grouser across it, two pin
    bosses along one edge and one along the other, its pin pushed half home and standing out of the
    link's end, where it is carried. The link lies along +x beyond the pin's end."""
    objs = []
    r = 0.016
    # The pin: through the link's bosses (x 0.10 .. 0.71) and standing out 0.20 to the hand.
    objs.append(grip_bar("pin", r, -0.10, 0.688, M["blacksteel"]))
    head = K.cyl("pinHead", r * 1.45, 0.012, 32, M["blacksteel"], axis="X", at=(-0.104, 0, 0), chamfer=0.003)
    objs.append(head)
    # The plate: across x (the track's width), along y (its pitch), the pin's line on its edge.
    W, P, T = 0.61, 0.165, 0.022
    x0 = 0.10
    plate = K.box("plate", (W, P - 0.05, T), at=(x0 + W / 2, -P / 2 + 0.005, -0.028), mat=M["castiron"], bev=0.004)
    objs.append(plate)
    grouser = K.box("grouser", (W - 0.02, 0.034, 0.038), at=(x0 + W / 2, -P / 2 + 0.005, -0.055), mat=M["castiron"], bev=0.005)
    objs.append(grouser)
    # Bosses round the pin (two at the ends, one in the middle) and the other edge's two.
    for bx in (x0 + 0.06, x0 + W / 2, x0 + W - 0.06):
        objs.append(K.cyl("boss", 0.034, 0.10, 40, M["castiron"], axis="X", at=(bx, 0, 0), chamfer=0.004))
    for bx in (x0 + 0.17, x0 + W - 0.17):
        objs.append(K.cyl("boss2", 0.034, 0.10, 40, M["castiron"], axis="X", at=(bx, -P + 0.01, 0), chamfer=0.004))
        objs.append(K.box("web", (0.08, P - 0.06, 0.03), at=(bx, -P / 2 + 0.005, -0.012), mat=M["castiron"], bev=0.004))
    # The guide horn in the middle, standing up (the road wheels run either side of it).
    horn = K.extrude_outline("horn", [(-0.05, 0.0), (0.05, 0.0), (0.03, 0.09), (-0.03, 0.09)], 0.05, M["castiron"], plane="XZ",
                             at=(x0 + W / 2, -P / 2 + 0.005, 0.012), bev=0.006)
    objs.append(horn)
    return objs, {"name": "Track link and pin", "grip": "its pin", "lying": "on its plate", "zoom": 1.6}


def build_tensioner(M):
    """A track tensioner: the grease ram that pushes the idler's arm out, held by its body. A clevis at
    the rod's end, a forked eye at the other, the grease nipple and the hex adjusting nut on its side."""
    objs = []
    R = 0.034
    body = K.lathe("body", [(0, -0.17), (R - 0.004, -0.17), (R, -0.166), (R, 0.15), (R - 0.004, 0.154), (0, 0.154)], 48, M["black"], axis="X")
    objs.append(body)
    # Collars at both ends.
    for cx in (-0.17, 0.15):
        objs.append(K.tube_ring("collar", R + 0.006, R - 0.01, 0.018, 48, M["blacksteel"], axis="X", at=(cx, 0, 0)))
    # The rod and its clevis (+x).
    objs.append(K.cyl("rod", 0.018, 0.16, 40, M["chrome"], axis="X", at=(0.235, 0, 0), chamfer=0.002))
    objs.append(K.box("clevis", (0.05, 0.06, 0.05), at=(0.335, 0, 0), mat=M["blacksteel"], bev=0.006))
    objs.append(K.cyl("clevisPin", 0.011, 0.085, 24, M["steel"], axis="Y", at=(0.345, 0, 0), chamfer=0.002))
    # The eye (-x).
    objs.append(K.box("eyeBlock", (0.05, 0.05, 0.06), at=(-0.205, 0, 0), mat=M["blacksteel"], bev=0.006))
    objs.append(K.tube_ring("eye", 0.03, 0.014, 0.044, 32, M["blacksteel"], axis="Y", at=(-0.245, 0, 0)))
    # The grease valve: a hex adjuster and a nipple standing off the body's top, behind the hand (+x end).
    objs.append(K.cyl("valveBoss", 0.016, 0.03, 6, M["steel"], axis="Z", at=(0.118, 0, R + 0.01)))
    objs.append(K.cyl("nipple", 0.005, 0.02, 16, M["brass"], axis="Z", at=(0.118, 0, R + 0.034)))
    objs.append(K.lathe("nippleHead", [(0, R + 0.042), (0.0065, R + 0.042), (0.0065, R + 0.05), (0, R + 0.054)], 16, M["brass"]))
    K.place(objs[-1], loc=(0.118, 0, 0))
    return objs, {"name": "Track tensioner", "grip": "its ram's body", "lying": "on its side", "zoom": 1.5}


def build_sprocket_ring(M):
    """A bolt-on sprocket ring: thirteen teeth round a flat ring with its bolt holes, carried by a lifting
    bar bolted across it on two stand-off lugs. The ring lies in the x-z plane... no: flat, in x-y, below
    the bar, the bar along x through the hand."""
    objs = []
    rb = 0.016
    objs.append(grip_bar("bar", rb, -0.30, 0.30, M["blacksteel"]))
    # The ring, flat under the bar (its face in x-y), 0.09 below it.
    zc = -0.09
    Ro, Ri, T = 0.29, 0.20, 0.035
    n = 13
    pts = []
    for k in range(n):
        a0 = 2 * math.pi * k / n
        for (da, rr) in ((0.0, Ro - 0.035), (0.10, Ro - 0.01), (0.17, Ro + 0.035), (0.30, Ro + 0.035), (0.37, Ro - 0.01), (0.48, Ro - 0.035)):
            a = a0 + da * 2 * math.pi / n
            pts.append((rr * math.cos(a), rr * math.sin(a)))
    ring = K.extrude_outline("teeth", pts, T, M["castiron"], plane="XY", at=(0, 0, zc), bev=0.003)
    inner = K.cyl("bore", Ri, T + 0.01, 64, None, axis="Z", at=(0, 0, zc))
    K.boolean(ring, inner)
    objs.append(ring)
    # Bolt holes round the ring (bright countersinks: fitted bolts are the truck's).
    for k in range(10):
        a = 2 * math.pi * (k + 0.5) / 10
        h = K.cyl("hole", 0.011, T + 0.02, 16, None, axis="Z", at=(0.245 * math.cos(a), 0.245 * math.sin(a), zc))
        K.boolean(ring, h)
    # The lugs: two blocks bolted to the ring standing up to the bar, out beyond the hand.
    for sx in (-1, 1):
        objs.append(K.box("lug", (0.04, 0.05, 0.085), at=(sx * 0.245, 0, zc + T / 2 + 0.035), mat=M["orange"], bev=0.004))
        objs.append(K.cyl("lugBolt", 0.008, 0.06, 6, M["steel"], axis="Y", at=(sx * 0.245, 0, 0)))
    return objs, {"name": "Sprocket ring", "grip": "its lifting bar", "lying": "flat", "zoom": 1.5}


# ---------------------------------------------------------------------------------------------
# Winch and power take-off

def build_shear_pin(M):
    """Two brass shear pins and their split pins in a clear-topped tube with a printed band."""
    objs = []
    r = 0.015
    tube = K.lathe("tube", [(0, -0.075), (r - 0.002, -0.075), (r, -0.072), (r, 0.07), (r - 0.002, 0.073), (0, 0.073)], 48, M["redplastic"], axis="X")
    objs.append(tube)
    cap = K.lathe("cap", [(0, 0.069), (r + 0.002, 0.069), (r + 0.003, 0.072), (r + 0.003, 0.088), (r + 0.001, 0.091), (0, 0.091)], 48, M["plastic"], axis="X")
    objs.append(cap)
    # One pin out on a short chain, beyond the cap: the brass pin with its groove, and its split pin.
    pin = K.lathe("pin", [(0, 0.10), (0.0068, 0.10), (0.008, 0.102), (0.008, 0.124), (0.0062, 0.126), (0.0062, 0.130), (0.008, 0.132),
                          (0.008, 0.162), (0.0068, 0.164), (0, 0.164)], 32, M["brass"], axis="X")
    objs.append(pin)
    split = K.pipe("splitPin", [(0.152, -0.012, 0.0), (0.152, 0.0, 0.0), (0.152, 0.012, 0.0), (0.158, 0.016, 0.002)], 0.0013, M["steel"])
    objs.append(split)
    return objs, {"name": "Winch shear pins", "grip": "its tube", "lying": "on its side", "zoom": 1.4}


def build_winch_clutch(M):
    """A winch's safety clutch: three lined friction plates and steel plates on a splined spigot, between
    two pressure plates, with its spring cup; carried by the spigot's long end."""
    objs = []
    r = 0.019
    spigot = K.lathe("spigot", [(0, -0.10), (r - 0.002, -0.10), (r, -0.097), (r, 0.09), (0, 0.09)], 40, M["steel"], axis="X",
                     rfunc=lambda t, h, rr: rr * (1.0 - 0.06 * (0.5 + 0.5 * math.cos(16 * t))) if h > 0.06 else rr)
    objs.append(spigot)
    x = 0.10
    for k, (mat, th, rr) in enumerate([("blacksteel", 0.012, 0.11), ("primer", 0.008, 0.105), ("satin", 0.004, 0.105), ("primer", 0.008, 0.105),
                                        ("satin", 0.004, 0.105), ("primer", 0.008, 0.105), ("blacksteel", 0.012, 0.11)]):
        objs.append(K.tube_ring("plate%d" % k, rr, 0.03, th + 0.0004, 64, M[mat], axis="X", at=(x + th / 2, 0, 0)))
        x += th
    objs.append(K.cyl("hub", 0.035, x - 0.095 + 0.006, 48, M["steel"], axis="X", at=((x + 0.095 + 0.006) / 2, 0, 0)))
    cup = K.lathe("cup", [(0.032, x), (0.075, x), (0.08, x + 0.006), (0.08, x + 0.03), (0.07, x + 0.035), (0.032, x + 0.035)], 64, M["blacksteel"], axis="X")
    objs.append(cup)
    objs.append(K.tube_ring("nut", 0.042, 0.02, 0.02, 6, M["steel"], axis="X", at=(x + 0.044, 0, 0)))
    return objs, {"name": "Winch safety clutch", "grip": "its spigot", "lying": "on its plates", "zoom": 1.6}


def build_winch_cable(M):
    """A coil of steel wire rope on a timber spool, a carrying bar through it, the rope's end a hard eye."""
    objs = []
    rb = 0.016
    objs.append(grip_bar("bar", rb, -0.09, 0.42, M["blacksteel"]))
    objs.append(K.cyl("barEnd", rb * 1.5, 0.014, 32, M["blacksteel"], axis="X", at=(0.426, 0, 0), chamfer=0.003))
    # The spool along x beyond the hand: two cheeks and the drum, the rope laid on it in turns.
    xa, xb = 0.11, 0.37
    for cx in (xa, xb):
        objs.append(K.cyl("cheek", 0.17, 0.02, 64, M["timber"], axis="X", at=(cx, 0, 0), chamfer=0.003))
    objs.append(K.cyl("drum", 0.07, xb - xa - 0.012, 48, M["darktimber"], axis="X", at=((xa + xb) / 2, 0, 0)))
    # The rope: the two outer layers of turns (a helix each); the layers under them, never seen, are one
    # greasy wound mass on the drum (60 fps: a solid coil of every turn was 67k triangles).
    wr = 0.0065
    rc3 = 0.07 + wr + 3 * 2 * wr * 0.92
    objs.append(K.cyl("woundRope", rc3 - wr * 0.6, xb - xa - 0.024, 48, M["steel"], axis="X", at=((xa + xb) / 2, 0, 0)))
    for layer in (3, 4):
        rc = 0.07 + wr + layer * 2 * wr * 0.92
        coil = K.helix("rope%d" % layer, rc, wr, xb - xa - 0.026, (xb - xa - 0.026) / (2 * wr), M["steel"], axis="X", at=((xa + xb) / 2, 0, 0), n=12)
        objs.append(coil)
    # The free end with its eye, hanging off the outer layer.
    rc = 0.07 + wr + 5 * 2 * wr * 0.92
    objs.append(K.pipe("tail", [(xb - 0.02, 0.0, rc), (xb + 0.02, 0.03, rc + 0.01), (xb + 0.07, 0.08, rc - 0.02), (xb + 0.10, 0.12, rc - 0.07)], wr, M["steel"]))
    objs.append(K.tube_ring("eye", 0.03, 0.019, 0.013, 32, M["steel"], axis="Y", at=(xb + 0.12, 0.14, rc - 0.10)))
    objs.append(K.cyl("ferrule", 0.011, 0.04, 24, M["alu"], axis="Z", at=(xb + 0.105, 0.125, rc - 0.075)))
    return objs, {"name": "Winch cable", "grip": "its spool's carrying bar", "lying": "on its cheeks", "zoom": 1.5}


def build_winch_solenoid(M):
    """An electric winch's solenoid pack: a black box with four copper studs and their nuts on its end,
    held by the lead's moulded grip coming out of its other end."""
    objs = []
    r = 0.015
    objs.append(K.lathe("grip", [(0, -0.08), (r - 0.003, -0.08), (r, -0.076), (r, 0.06), (r + 0.004, 0.066), (r + 0.004, 0.085), (0, 0.085)], 40, M["rubber"], axis="X"))
    objs.append(K.box("box", (0.13, 0.10, 0.085), at=(0.145, 0, 0), mat=M["batterycase"], bev=0.006))
    objs.append(K.box("lid", (0.12, 0.09, 0.012), at=(0.145, 0, 0.046), mat=M["black"], bev=0.003))
    for (sy, sz) in ((-0.025, -0.02), (0.025, -0.02), (-0.025, 0.02), (0.025, 0.02)):
        objs.append(K.cyl("stud", 0.0045, 0.03, 16, M["copper"], axis="X", at=(0.222, sy, sz)))
        objs.append(K.tube_ring("studNut", 0.009, 0.0046, 0.006, 6, M["brass"], axis="X", at=(0.214, sy, sz)))
    objs.append(K.box("label", (0.08, 0.0006, 0.04), at=(0.145, -0.0505, 0.0), mat=M["white"]))
    return objs, {"name": "Winch solenoid pack", "grip": "its lead's moulded grip", "lying": "on its base", "zoom": 1.5}


def build_pto_selector(M):
    """A power take-off selector fork: a forged fork with bronze pads on its rod, a detent groove."""
    objs = []
    r = 0.012
    rod = K.lathe("rod", [(0, -0.14), (r - 0.002, -0.14), (r, -0.137), (r, 0.20), (0, 0.20)], 32, M["satin"], axis="X",
                  rfunc=lambda t, h, rr: rr * (0.8 if -0.125 < h < -0.112 else 1.0))
    objs.append(rod)
    objs.append(K.box("boss", (0.04, 0.034, 0.034), at=(0.16, 0, 0), mat=M["oxide"], bev=0.004))
    # The fork: a flat C below the rod, its arms ending in bronze pads.
    # (An arch over the gear's collar, hanging under the rod: its two arms reach down either side.)
    zc = -0.088
    pts = []
    for k in range(33):
        a = math.radians(-20 + 220 * k / 32)
        pts.append((0.06 * math.cos(a), 0.06 * math.sin(a) + zc))
    for k in range(33):
        a = math.radians(200 - 220 * k / 32)
        pts.append((0.042 * math.cos(a), 0.042 * math.sin(a) + zc))
    fork = K.extrude_outline("fork", pts, 0.012, M["oxide"], plane="YZ", at=(0.16, 0, 0), bev=0.002)
    objs.append(fork)
    objs.append(K.box("arm", (0.014, 0.018, 0.024), at=(0.16, 0, -0.022), mat=M["oxide"], bev=0.002))
    for s in (-1, 1):
        a = math.radians(90 + s * 108)
        objs.append(K.box("pad", (0.016, 0.012, 0.012), at=(0.16, 0.051 * math.cos(a), 0.051 * math.sin(a) + zc), mat=M["brass"], bev=0.002))
    return objs, {"name": "PTO selector fork", "grip": "its rod", "lying": "on its side", "zoom": 1.6}


# ---------------------------------------------------------------------------------------------
# Cranes and legs

def build_ram_seals(M):
    """A crane ram seal kit: a tall printed tin, its lid on, an O-ring tied to it with string."""
    objs = []
    r = 0.034
    objs.append(K.lathe("tin", [(0, -0.075), (r - 0.003, -0.075), (r, -0.072), (r, 0.075), (0, 0.075)], 48, M["blue"], axis="X"))
    objs.append(K.lathe("lid", [(0, 0.071), (r + 0.002, 0.071), (r + 0.003, 0.074), (r + 0.003, 0.09), (r + 0.001, 0.093), (0, 0.093)], 48, M["satin"], axis="X"))
    objs.append(K.lathe("base", [(0, -0.079), (r + 0.002, -0.079), (r + 0.002, -0.07), (0, -0.07)], 48, M["satin"], axis="X"))
    # The O-ring on top of the lid, tied on.
    prof = [(0.024 + 0.004 * math.cos(2 * math.pi * k / 16), 0.004 * math.sin(2 * math.pi * k / 16)) for k in range(17)]
    torus = K.lathe("oring", prof, 48, M["rubber"], axis="X", cap=False, smooth=60.0)
    K.place(torus, loc=(0.099, 0, 0))
    objs.append(torus)
    objs.append(K.pipe("string", [(0.098, 0.0, -0.028), (0.09, 0.0, -0.036), (0.08, 0.0, -0.0375)], 0.0012, M["hemp"]))
    return objs, {"name": "Crane ram seal kit", "grip": "its tin", "lying": "on its side", "zoom": 1.5}


def build_crane_pump(M):
    """A crane's gear pump, carried by its inlet's hose tail: a cast aluminium body in two halves bolted
    through, a mounting flange with its splined shaft, and two ports."""
    objs = []
    r = 0.017
    objs.append(grip_bar("tail", r, -0.10, 0.10, M["rubber"]))
    objs.append(K.cyl("hoseClip", r + 0.003, 0.012, 32, M["steel"], axis="X", at=(0.085, 0, 0)))
    objs.append(K.cyl("barb", 0.012, 0.05, 24, M["brass"], axis="X", at=(0.114, 0, 0)))
    # The body beyond: its long axis across (y), the port facing the hand (-x).
    objs.append(K.box("body", (0.09, 0.15, 0.10), at=(0.185, 0, 0), mat=M["castalu"], bev=0.01))
    objs.append(K.box("seam", (0.094, 0.004, 0.104), at=(0.185, 0.02, 0), mat=M["castalu"], bev=0.001))
    objs.append(K.cyl("port", 0.02, 0.012, 32, M["castalu"], axis="X", at=(0.137, 0, 0)))
    objs.append(K.cyl("outPort", 0.016, 0.02, 32, M["castalu"], axis="Z", at=(0.185, 0.03, 0.055)))
    objs.append(K.box("flange", (0.10, 0.012, 0.12), at=(0.185, -0.08, 0), mat=M["castalu"], bev=0.004))
    objs.append(K.lathe("shaft", [(0, -0.125), (0.011, -0.125), (0.011, -0.088), (0, -0.088)], 24, M["steel"], axis="Y",
                        rfunc=lambda t, h, rr: rr * (1.0 - 0.08 * (0.5 + 0.5 * math.cos(12 * t)))))
    K.place(objs[-1], loc=(0.185, 0, 0))
    for (bx, bz) in ((0.15, 0.035), (0.22, 0.035), (0.15, -0.035), (0.22, -0.035)):
        objs.append(K.cyl("bolt", 0.0065, 0.008, 6, M["steel"], axis="Y", at=(bx, 0.078, bz)))
    return objs, {"name": "Crane hydraulic pump", "grip": "its inlet's hose tail", "lying": "on its flange", "zoom": 1.5}


def build_leg_valve(M):
    """A leg control valve: a spool valve block with its ports and lever, carried by the lever's handle."""
    objs = []
    r = 0.013
    objs.append(K.lathe("knob", [(0, -0.07), (r - 0.003, -0.07), (r, -0.066), (r, 0.05), (0, 0.05)], 32, M["redplastic"], axis="X"))
    objs.append(K.cyl("lever", 0.007, 0.16, 24, M["satin"], axis="X", at=(0.12, 0, 0)))
    objs.append(K.box("clevis", (0.03, 0.03, 0.028), at=(0.205, 0, 0), mat=M["steel"], bev=0.003))
    objs.append(K.box("block", (0.12, 0.07, 0.09), at=(0.27, 0, -0.03), mat=M["blacksteel"], bev=0.005))
    for (px, pz) in ((0.24, -0.03), (0.30, -0.03)):
        objs.append(K.cyl("port", 0.012, 0.02, 6, M["brass"], axis="Y", at=(px, 0.043, pz)))
    objs.append(K.cyl("spoolCap", 0.015, 0.02, 24, M["steel"], axis="X", at=(0.338, 0, -0.03)))
    return objs, {"name": "Leg control valve", "grip": "its lever's knob", "lying": "on its block", "zoom": 1.6}


# ---------------------------------------------------------------------------------------------
# Trailers and fitted upgrades

def build_trailer_plug(M):
    """A seven-pin trailer plug: its black body and hinged cover's catch, seven brass pins in the face,
    a tail of cable with its sleeve."""
    objs = []
    r = 0.021
    objs.append(K.lathe("body", [(0, -0.06), (r - 0.003, -0.06), (r, -0.056), (r, 0.06), (r + 0.006, 0.066), (r + 0.006, 0.085), (0, 0.085)], 48, M["plastic"], axis="X"))
    objs.append(K.box("key", (0.03, 0.006, 0.008), at=(0.07, 0, r + 0.008), mat=M["plastic"], bev=0.001))
    for k in range(7):
        if k == 6:
            py = pz = 0.0
        else:
            a = 2 * math.pi * k / 6
            py, pz = 0.014 * math.cos(a), 0.014 * math.sin(a)
        objs.append(K.cyl("pin%d" % k, 0.0022, 0.02, 12, M["brass"], axis="X", at=(0.092, py, pz)))
    objs.append(K.pipe("cable", [(-0.058, 0, 0), (-0.11, 0, -0.01), (-0.16, 0.02, -0.04), (-0.2, 0.06, -0.06)], 0.008, M["rubber"]))
    return objs, {"name": "Seven-pin trailer plug", "grip": "its body", "lying": "on its side", "zoom": 1.5}


def build_tow_eye(M):
    """A forged drawbar towing eye: a round shank, the eye with its hardened bush, and the bolt plate it
    fixes to the drawbar by."""
    objs = []
    r = 0.022
    objs.append(grip_bar("shank", r, -0.10, 0.10, M["oxide"]))
    objs.append(K.box("plate", (0.016, 0.12, 0.12), at=(-0.106, 0, 0), mat=M["oxide"], bev=0.003))
    for (sy, sz) in ((-0.04, -0.04), (0.04, -0.04), (-0.04, 0.04), (0.04, 0.04)):
        objs.append(K.cyl("hole", 0.008, 0.02, 16, M["blacksteel"], axis="X", at=(-0.118, sy, sz)))
    eye = K.lathe("eye", [(0.024, -0.025), (0.055, -0.025), (0.058, -0.02), (0.058, 0.02), (0.055, 0.025), (0.024, 0.025), (0.024, -0.025)], 48, M["oxide"],
                  axis="Y", cap=False)
    K.place(eye, loc=(0.165, 0, 0))
    objs.append(eye)
    objs.append(K.tube_ring("bush", 0.0245, 0.02, 0.046, 48, M["polished"], axis="Y", at=(0.165, 0, 0)))
    objs.append(K.cyl("neck", 0.026, 0.035, 32, M["oxide"], axis="X", at=(0.105, 0, 0)))
    return objs, {"name": "Towing eye", "grip": "its shank", "lying": "on its side", "zoom": 1.6}


def build_air_coupling(M):
    """An air line palm coupling (gladhand) on a short red hose: its flat cast body with the rubber seal
    in its face and its hook lip, the hose held."""
    objs = []
    r = 0.015
    objs.append(K.pipe("hose", [(-0.12, 0, 0), (0.0, 0, 0), (0.11, 0, 0)], r, M["redplastic"]))
    objs.append(K.cyl("crimp", r + 0.004, 0.03, 32, M["satin"], axis="X", at=(0.122, 0, 0)))
    body = K.extrude_outline("body", K.rounded_rect(0.12, 0.07, 0.03), 0.022, M["castalu"], plane="XY", at=(0.19, 0.0, 0.0), bev=0.003)
    objs.append(body)
    objs.append(K.tube_ring("seal", 0.022, 0.012, 0.006, 32, M["rubber"], axis="Z", at=(0.205, 0, 0.012)))
    objs.append(K.box("lip", (0.03, 0.06, 0.008), at=(0.245, 0, 0.014), mat=M["castalu"], bev=0.002))
    objs.append(K.tube_ring("tag", 0.012, 0.008, 0.003, 24, M["red"], axis="Z", at=(0.16, 0.025, 0.0135)))
    return objs, {"name": "Air line palm coupling", "grip": "its hose", "lying": "flat", "zoom": 1.5}


def build_kit_fuse(M):
    """A lamp kit's in-line fuse holder: a black two-part body with its glass fuse window, on a loom of
    two wires with their spade terminals."""
    objs = []
    r = 0.014
    objs.append(K.lathe("body", [(0, -0.07), (r - 0.003, -0.07), (r, -0.066), (r, 0.06), (0, 0.06)], 32, M["plastic"], axis="X",
                        rfunc=lambda t, h, rr: rr * (0.97 if abs(h + 0.004) < 0.003 else 1.0)))
    objs.append(K.box("window", (0.03, 0.0008, 0.012), at=(0.02, -r + 0.0002, 0.0), mat=M["glass"]))
    for s in (-1, 1):
        objs.append(K.pipe("wire%d" % s, [(0.058, s * 0.004, 0), (0.1, s * 0.012, -0.004), (0.15, s * 0.03, -0.016)], 0.0028,
                           M["redplastic"] if s > 0 else M["plastic"]))
        objs.append(K.box("spade%d" % s, (0.018, 0.006, 0.0012), at=(0.162, s * 0.034, -0.019), mat=M["brass"]))
    return objs, {"name": "In-line fuse holder", "grip": "its body", "lying": "on its side", "zoom": 1.4}


SPARES = {
    "trackLink": (build_track_link, 2048, 24.0, hold(0.016)),
    "tensioner": (build_tensioner, 1024, 9.0, hold(0.034)),
    "sprocketRing": (build_sprocket_ring, 2048, 32.0, hold(0.016)),
    "shearPin": (build_shear_pin, 1024, 0.2, hold(0.015)),
    "winchClutch": (build_winch_clutch, 1024, 4.5, hold(0.019)),
    "winchCable": (build_winch_cable, 2048, 28.0, hold(0.016)),
    "winchSolenoid": (build_winch_solenoid, 1024, 1.8, hold(0.015)),
    "ptoSelector": (build_pto_selector, 1024, 1.2, hold(0.012)),
    "ramSeals": (build_ram_seals, 1024, 0.5, hold(0.034)),
    "cranePump": (build_crane_pump, 1024, 11.0, hold(0.017)),
    "legValve": (build_leg_valve, 1024, 3.5, hold(0.013)),
    "trailerPlug": (build_trailer_plug, 1024, 0.4, hold(0.021)),
    "towEye": (build_tow_eye, 1024, 6.0, hold(0.022)),
    "airCoupling": (build_air_coupling, 1024, 0.6, hold(0.015)),
    "kitFuse": (build_kit_fuse, 1024, 0.05, hold(0.014)),
}


def main(argv):
    for k, (builder, tex, kg, h) in SPARES.items():
        H.TOOLS[k] = (builder, tex, kg)
        H.HOLDS[k] = h
    ids = [a for a in argv if not a.startswith("--")] or list(SPARES)
    for i in ids:
        if i not in SPARES:
            raise SystemExit("unknown spare %s (have %s)" % (i, ", ".join(SPARES)))
    flags = [a for a in argv if a.startswith("--")]
    H.main(ids + flags)


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    main(args)
