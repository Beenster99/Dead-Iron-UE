"""
The hauling and towing kits' models (plan stage V5 part B, Docs/VehicleUpgrades.md "Hauling and towing"), for
Tools/vehicle_upgrades/upgrades.py. Boxes in her style about each upgrade's own box in its point (its row's
size about its offset, so check_room keeps them clear of everything else at that point), in the part's frame:
glTF metres, x her left, y up, z forward, the fitting point at the origin. Paint surfaces paint_frame, bare
steel raw_steel, hoses rubber. Touching boxes are set a few millimetres in or out: nothing coplanar.

The Carrier's deck kits sit UNDER her deck's floor (her bed point's middle is the floor; its box reaches a
metre below and above), so a truck home on her deck never stands in one: the deck winch slung under the
headboard, the tilt bed's rams under her middle, the deck extensions' channels just under her tail, the
lashing rings in her deck's edge rails. The hydraulic ramps' pump and tank stand at her tail, on her left.
"""


def models(Model, At):
    """The model functions, by upgrade id. Each takes (m, u, p) and returns (model, bolts, on)."""

    def offset(u):
        return u.get('offset') or [0, 0, 0]

    def deck_winch(m, u, p):
        """A drum between two end plates on a cradle hung from the deck's cross members, a gearbox on her
        right end and a hydraulic motor beyond it; four bolts up through the cradle's flanges."""
        md = Model()
        d = At(md, offset(u))
        d.box('paint_frame', (-0.44, 0.17, -0.29), (0.44, 0.19, 0.29))          # the cradle's top plate, under the floor
        for x0, x1 in ((-0.42, -0.36), (0.18, 0.24)):
            d.box('paint_frame', (x0, -0.17, -0.2), (x1, 0.168, 0.2))          # end plates
        d.box('raw_steel', (-0.355, -0.12, -0.13), (0.175, 0.12, 0.13))         # the drum
        d.box('raw_steel', (-0.33, -0.126, -0.1), (0.15, 0.126, 0.1))           # the cable wound on it
        d.box('black_metal', (0.245, -0.14, -0.16), (0.37, 0.12, 0.16))         # gearbox
        d.box('black_metal', (0.372, -0.08, -0.07), (0.43, 0.06, 0.07))         # hydraulic motor
        d.box('rubber', (0.39, 0.062, -0.03), (0.42, 0.165, 0.0))               # its hoses up to the deck
        d.box('rubber', (0.39, 0.062, 0.01), (0.42, 0.165, 0.04))
        for x in (-0.38, 0.38):
            for z in (-0.25, 0.25):
                d.box('raw_steel', (x - 0.011, 0.192, z - 0.011), (x + 0.011, 0.2, z + 0.011))
                d.bolt(x, 0.196, z)
        return md, d.bolts, []

    def hydraulic_ramps(m, u, p):
        """A power pack at her tail on her left: a tank, a pump on it, a valve block with a lever, and two
        hoses running back to the ramps' rams."""
        md = Model()
        d = At(md, offset(u))
        d.box('paint_frame', (-0.17, -0.27, -0.28), (0.17, -0.255, 0.28))      # base plate
        d.box('paint_frame', (-0.15, -0.252, -0.26), (0.15, 0.02, 0.1))        # tank
        d.box('black_metal', (-0.1, 0.022, -0.2), (0.08, 0.15, 0.04))          # pump
        d.box('raw_steel', (-0.14, -0.2, 0.104), (0.14, 0.08, 0.22))            # valve block
        d.box('black_metal', (0.02, 0.082, 0.15), (0.04, 0.26, 0.17))          # its lever
        d.box('rubber', (-0.12, -0.1, 0.222), (-0.08, -0.06, 0.29))            # hoses back to the rams
        d.box('rubber', (0.08, -0.1, 0.222), (0.12, -0.06, 0.29))
        for x in (-0.14, 0.14):
            for z in (-0.25, 0.25):
                d.box('raw_steel', (x - 0.011, -0.253, z - 0.011), (x + 0.011, -0.24, z + 0.011))
                d.bolt(x, -0.246, z)
        return md, d.bolts, []

    def tilt_bed(m, u, p):
        """Two rams under her deck, each a barrel and a polished rod from a trunnion on her frame to a
        bracket under the floor, with a cross tube between the brackets."""
        md = Model()
        d = At(md, offset(u))
        for x in (-0.36, 0.36):
            d.box('paint_frame', (x - 0.07, -0.25, -0.7), (x + 0.07, -0.15, -0.56))   # trunnion on her frame
            d.box('black_metal', (x - 0.06, -0.14, -0.55), (x + 0.06, -0.02, 0.05))   # barrel
            d.box('raw_steel', (x - 0.03, -0.11, 0.052), (x + 0.03, -0.05, 0.55))     # rod
            d.box('paint_frame', (x - 0.07, 0.15, 0.5), (x + 0.07, 0.235, 0.7))      # bracket under the floor
            d.box('paint_frame', (x - 0.04, -0.045, 0.555), (x + 0.04, 0.148, 0.62))
            d.box('rubber', (x + 0.062, -0.12, -0.4), (x + 0.09, -0.09, -0.1))       # its hose
        d.box('paint_frame', (-0.29, 0.165, 0.56), (0.29, 0.22, 0.64))             # cross tube
        for x in (-0.36, 0.36):
            for z in (0.54, 0.66):
                d.box('raw_steel', (x - 0.011, 0.237, z - 0.011), (x + 0.011, 0.245, z + 0.011))
                d.bolt(x, 0.241, z)
        return md, d.bolts, []

    def deck_extensions(m, u, p):
        """Two steel channels slid into her tail's bearers, each with a chequer-plate top and a prop
        folded under, and a pin through each bearer."""
        md = Model()
        d = At(md, offset(u))
        for s in (-1, 1):
            x0, x1 = (0.25, 0.98) if s > 0 else (-0.98, -0.25)
            d.box('paint_frame', (x0, -0.05, -0.34), (x1, -0.012, 0.34))        # channel
            d.box('raw_steel', (x0 + 0.02, -0.01, -0.32), (x1 - 0.02, 0.0, 0.32))  # chequer plate on it
            xm = (x0 + x1) / 2
            d.box('black_metal', (xm - 0.03, -0.049, -0.3), (xm + 0.03, -0.02, 0.1))  # prop folded under (inside)
            d.box('raw_steel', (x1 - 0.06 if s > 0 else x0 + 0.02, 0.002, 0.25), (x1 - 0.02 if s > 0 else x0 + 0.06, 0.04, 0.29))  # pin head
            d.bolt(x1 - 0.04 if s > 0 else x0 + 0.04, 0.03, 0.27)
            d.bolt(x1 - 0.04 if s > 0 else x0 + 0.04, 0.0, -0.27)
        return md, d.bolts, []

    def lashing_points(m, u, p):
        """Rated rings in two rails along her deck's edges, every 0.8 m, and a ratchet strap stowed on each
        rail's front end."""
        md = Model()
        d = At(md, offset(u))
        for s in (-1, 1):
            xo = s * 1.15
            xi = s * 1.09
            d.box('paint_frame', (min(xo, xi), -0.03, -2.45), (max(xo, xi), -0.004, 2.45))   # the rail
            for k in range(7):
                z = -2.4 + k * 0.8
                d.box('raw_steel', (min(xi, xi - s * 0.04), -0.028, z - 0.04), (max(xi, xi - s * 0.04), 0.028, z - 0.03))
                d.box('raw_steel', (min(xi, xi - s * 0.04), -0.028, z + 0.03), (max(xi, xi - s * 0.04), 0.028, z + 0.04))
                d.box('raw_steel', (min(xi, xi - s * 0.04), 0.0, z - 0.028), (max(xi, xi - s * 0.04), 0.012, z + 0.028))
                d.bolt(s * 1.12, -0.002, z)
            d.box('black_metal', (min(xi, xi - s * 0.05) - 0.0, -0.028, 2.2), (max(xi, xi - s * 0.05), 0.02, 2.29))  # stowed strap's ratchet
        return md, d.bolts, []

    # ---- towing (PR 2): in each row's box about its offset ----

    def underlift(m, u, p):
        """The underlift folded under her tail: a boom of two nested box sections on a hinge plate, a
        cross head on its end with two forks folded up, and a ram along its top."""
        md = Model()
        d = At(md, offset(u))
        d.box('paint_frame', (-0.34, 0.02, -0.02), (0.34, 0.038, 0.13))          # hinge plate up to her crossmember
        d.box('paint_frame', (-0.09, -0.035, -0.128), (0.09, 0.015, 0.12))       # outer boom
        d.box('black_metal', (-0.03, 0.016, -0.1), (0.03, 0.035, 0.1))           # its ram
        d.box('paint_frame', (-0.33, -0.032, -0.134), (0.33, -0.002, -0.092))     # cross head
        for x in (-0.28, 0.24):
            d.box('raw_steel', (x, 0.002, -0.13), (x + 0.04, 0.03, -0.095))      # forks folded up
        for x in (-0.3, 0.3):
            d.box('raw_steel', (x - 0.011, 0.04, 0.04), (x + 0.011, 0.042, 0.062))
            d.bolt(x, 0.039, 0.05)
        return md, d.bolts, []

    def tow_pack(m, u, p):
        """A rated tow bracket: a plate on her crossmember, a ball on a drop plate, a seven-pin socket and
        a brake line coupling beside it."""
        md = Model()
        d = At(md, offset(u))
        d.box('paint_frame', (-0.3, 0.0, 0.02), (0.3, 0.038, 0.12))              # bracket
        d.box('paint_frame', (-0.05, -0.035, -0.08), (0.05, 0.0, 0.1))           # drop plate
        d.box('raw_steel', (-0.03, -0.03, -0.13), (0.03, 0.02, -0.08))           # the ball
        d.box('black_metal', (0.12, -0.03, -0.03), (0.18, 0.0, 0.02))            # seven-pin socket
        d.box('rubber', (-0.18, -0.03, -0.03), (-0.13, 0.0, 0.02))               # brake line coupling
        for x in (-0.25, 0.25):
            d.box('raw_steel', (x - 0.011, 0.04, 0.06), (x + 0.011, 0.042, 0.082))
            d.bolt(x, 0.039, 0.07)
        return md, d.bolts, []

    def winch_bar(m, u, p):
        """The winch bar lying on her bed floor: two tubes from a towing eye spread to two pins, a cross
        tube, and the safety chains coiled beside it."""
        md = Model()
        d = At(md, offset(u))
        for s in (-1, 1):
            for k in range(6):
                z0 = -0.42 + k * 0.13
                x = s * (0.05 + (k + 0.5) / 6 * 0.45)
                d.box('paint_frame', (x - 0.025, -0.05, z0), (x + 0.025, -0.0, z0 + 0.13))   # the A's legs, stepped
            d.box('raw_steel', (s * 0.53 - 0.03, -0.05, 0.34), (s * 0.53 + 0.03, 0.02, 0.4))  # pins
        d.box('paint_frame', (-0.3, -0.045, 0.05), (0.3, -0.005, 0.09))           # cross tube
        d.box('raw_steel', (-0.06, -0.05, -0.45), (0.06, -0.01, -0.38))           # towing eye
        d.box('raw_steel', (0.36, -0.05, -0.3), (0.56, -0.02, -0.1))              # chains, coiled
        for x in (-0.4, 0.4):
            d.box('raw_steel', (x - 0.011, -0.05, -0.42), (x + 0.011, -0.04, -0.398))
            d.bolt(x, -0.045, -0.41)
        return md, d.bolts, []

    def ballast_blocks(m, u, p):
        """Cast iron blocks stacked two high in her ballast box, each with a lifting eye, and two chains
        over them to rings in her bed."""
        md = Model()
        d = At(md, offset(u))
        for i in range(4):
            x0 = -0.98 + i * 0.49
            for j in range(2):
                z0 = -0.58 + j * 0.58
                d.box('paint_frame', (x0 + 0.005, -0.35, z0 + 0.005), (x0 + 0.485, -0.02, z0 + 0.575))
                d.box('paint_frame', (x0 + 0.02, 0.0, z0 + 0.02), (x0 + 0.47, 0.3, z0 + 0.56))
                d.box('raw_steel', (x0 + 0.22, 0.302, z0 + 0.27), (x0 + 0.27, 0.34, z0 + 0.31))   # lifting eye
        for z in (-0.3, 0.3):
            d.box('raw_steel', (-0.99, 0.342, z - 0.015), (0.99, 0.35, z + 0.015))    # chains over
            for x in (-0.97, 0.97):
                d.box('raw_steel', (x - 0.02, -0.344, z - 0.02), (x + 0.02, 0.338, z + 0.02))
                d.bolt(x, -0.342, z)
        return md, d.bolts, []

    def heavy_drawbar(m, u, p):
        """A forged jaw on a deep crossmember: two cheeks, a pin through them with its handle, and the
        crossmember's flanges bolted to her frame."""
        md = Model()
        d = At(md, offset(u))
        d.box('paint_frame', (-0.34, -0.01, 0.0), (0.34, 0.038, 0.13))           # crossmember
        for x in (-0.09, 0.05):
            d.box('raw_steel', (x, -0.038, -0.13), (x + 0.04, 0.02, 0.0))         # cheeks
        d.box('raw_steel', (-0.11, -0.012, -0.09), (0.11, 0.008, -0.07))          # the pin
        d.box('paint', (0.11, -0.012, -0.09), (0.2, 0.004, -0.075))               # its handle
        for x in (-0.3, -0.2, 0.2, 0.3):
            d.box('raw_steel', (x - 0.011, 0.04, 0.05), (x + 0.011, 0.042, 0.072))
            d.bolt(x, 0.039, 0.06)
        return md, d.bolts, []

    def trailer_air_brakes(m, u, p):
        """Two air tanks along her sills, one each side, on straps, with a drain cock under each, and the
        red and yellow line couplings on her left."""
        md = Model()
        d = At(md, offset(u))
        for s in (-1, 1):
            x0, x1 = (0.95, 1.29) if s > 0 else (-1.29, -0.95)
            d.box('paint_frame', (x0, -0.085, -0.17), (x1, 0.085, 0.17))         # the tank
            for z in (-0.12, 0.12):
                d.box('black_metal', (x0 - 0.002, 0.087, z - 0.02), (x1 + 0.002, 0.098, z + 0.02))   # strap
                d.bolt(x0 + 0.17, 0.095, z)
            d.box('raw_steel', ((x0 + x1) / 2 - 0.01, -0.1, -0.01), ((x0 + x1) / 2 + 0.01, -0.087, 0.01))  # drain cock
        d.box('paint', (0.6, -0.05, -0.19), (0.66, 0.0, -0.13))                   # red coupling
        d.box('paint_frame', (0.7, -0.05, -0.19), (0.76, 0.0, -0.13))             # yellow coupling
        return md, d.bolts, []

    def extra_axle(m, u, p):
        """A third axle under her deck ahead of her bogie: a beam on two air bags from hangers under her
        floor, and twin wheels each end (each tyre a round of three boxes, its rim on the outside)."""
        md = Model()
        d = At(md, offset(u))
        d.box('black_metal', (-0.8, -0.05, -0.06), (0.8, 0.07, 0.06))             # the beam
        for s in (-1, 1):
            x0, x1 = (0.82, 1.58) if s > 0 else (-1.58, -0.82)
            d.box('rubber', (x0, -0.47, -0.2), (x1, 0.48, 0.2))                    # tyres: a round of boxes
            d.box('rubber', (x0 + 0.003, -0.19, -0.48), (x1 - 0.003, 0.2, 0.48))
            d.box('rubber', (x0 + 0.006, -0.39, -0.39), (x1 - 0.006, 0.4, 0.39))
            xr = x1 + 0.002 if s > 0 else x0 - 0.012
            d.box('raw_steel', (xr, -0.2, -0.2), (xr + 0.01, 0.21, 0.2))            # the rim's face
            hx = (0.802, 0.817) if s > 0 else (-0.817, -0.802)
            d.box('raw_steel', (hx[0], -0.08, -0.08), (hx[1], 0.09, 0.08))           # hub, inside the tyres
            d.box('rubber', (s * 0.55 - 0.1, 0.072, -0.1), (s * 0.55 + 0.1, 0.36, 0.1))         # air bag
            d.box('paint_frame', (s * 0.55 - 0.12, 0.362, -0.13), (s * 0.55 + 0.12, 0.47, 0.13))  # hanger
            for z in (-0.09, 0.09):
                d.box('raw_steel', (s * 0.55 - 0.011, 0.472, z - 0.011), (s * 0.55 + 0.011, 0.48, z + 0.011))
                d.bolt(s * 0.55, 0.476, z)
        return md, d.bolts, []

    def steering_dolly(m, u, p):
        """Her last axle's steering: an arm at each end, a track rod behind the axle between them, and a
        ram along her centre line (its rod forward to her turntable's link) on a plate bolted to the axle."""
        md = Model()
        d = At(md, offset(u))
        d.box('raw_steel', (-0.76, -0.11, -0.25), (0.76, -0.07, -0.21))           # track rod
        for s in (-1, 1):
            d.box('paint_frame', (s * 0.74 - 0.04, -0.12, -0.27), (s * 0.74 + 0.04, -0.06, 0.04))   # steering arm
        d.box('paint_frame', (-0.2, 0.1, -0.12), (0.2, 0.13, 0.12))               # plate on the axle
        d.box('black_metal', (0.04, 0.0, -0.28), (0.12, 0.08, 0.06))               # the ram
        d.box('raw_steel', (0.065, 0.02, 0.062), (0.095, 0.05, 0.29))              # its rod, forward
        d.box('black_metal', (0.06, 0.082, -0.1), (0.1, 0.098, -0.06))            # its mount to the plate
        for x in (-0.15, 0.15):
            for z in (-0.08, 0.08):
                d.box('raw_steel', (x - 0.011, 0.132, z - 0.011), (x + 0.011, 0.14, z + 0.011))
                d.bolt(x, 0.136, z)
        return md, d.bolts, []

    def loading_winch(m, u, p):
        """A small petrol engine under the front of her deck, beside a drum between two end plates, all on
        a cradle bolted up under her floor; its fuel tank on top of the engine, its exhaust out the side."""
        md = Model()
        d = At(md, offset(u))
        d.box('paint_frame', (-0.58, 0.24, -0.38), (0.58, 0.26, 0.38))            # cradle plate under the floor
        for x0, x1 in ((-0.56, -0.52), (0.52, 0.56)):
            d.box('paint_frame', (x0, -0.26, -0.36), (x1, 0.238, 0.36))            # cradle sides
        d.box('paint', (-0.5, -0.2, -0.3), (-0.08, 0.08, 0.22))                   # the engine
        d.box('paint', (-0.46, 0.082, -0.22), (-0.14, 0.2, 0.1))                  # its fuel tank
        d.box('raw_steel', (-0.5, -0.06, 0.222), (-0.42, 0.0, 0.34))              # exhaust
        d.box('black_metal', (-0.06, -0.12, -0.12), (0.04, 0.1, 0.12))            # gearbox between
        for x0, x1 in ((0.06, 0.1), (0.44, 0.48)):
            d.box('paint_frame', (x0, -0.22, -0.2), (x1, 0.2, 0.2))                # drum's end plates
        d.box('raw_steel', (0.102, -0.14, -0.14), (0.438, 0.14, 0.14))            # the drum
        d.box('raw_steel', (0.12, -0.146, -0.11), (0.42, 0.146, 0.11))            # the cable on it
        for x in (-0.5, 0.5):
            for z in (-0.33, 0.33):
                d.box('raw_steel', (x - 0.011, 0.262, z - 0.011), (x + 0.011, 0.27, z + 0.011))
                d.bolt(x, 0.266, z)
        return md, d.bolts, []

    return {'deckWinch': deck_winch, 'hydraulicRamps': hydraulic_ramps, 'tiltBed': tilt_bed,
            'deckExtensions': deck_extensions, 'lashingPoints': lashing_points,
            'underlift': underlift, 'towPack': tow_pack, 'winchBar': winch_bar, 'ballastBlocks': ballast_blocks,
            'heavyDrawbar': heavy_drawbar, 'trailerAirBrakes': trailer_air_brakes,
            'extraAxle': extra_axle, 'steeringDolly': steering_dolly, 'loadingWinch': loading_winch}
