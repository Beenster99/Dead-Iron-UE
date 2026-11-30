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

    return {'deckWinch': deck_winch, 'hydraulicRamps': hydraulic_ramps, 'tiltBed': tilt_bed,
            'deckExtensions': deck_extensions, 'lashingPoints': lashing_points}
