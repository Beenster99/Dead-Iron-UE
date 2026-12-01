#!/usr/bin/env python3
"""The shed's roof lamps look lit and light the floor as well as 0.7.1's did (Docs/Shed.md "The light switch").

0.8.0 (PR #322) swapped the hanging Poly Haven lamps (1.34 m drop, spots at 4.5 m) for high-bay fittings tight
under the roof, clear of the hoist's travelling bridge. Their lens was clear glass, so from the floor they read
as faint see-through discs, and the spots went up 1.25 m with the same 6,000 lm, so the floor under them got
about 40% less light. The person, 2026-12-01: "what happened to the lovely roof lights?"

For every shed in Data/Shed/placed.json (what Tools/shed/ue_shed.py builds), each "lamp" light up under the
roof must:
  - hang under a fitting tagged DIShedLampFitting (the switch lights and darkens its lens), centred on it,
    0 to 3 cm under the fitting's lowest face (so the fitting doesn't swallow its own light);
  - light the floor straight under it at least as brightly as 0.7.1's lamps did (6,000 lm at 4.45 m);
and each fitting's lowest, downward-facing faces must be a glowing (emissive) material, with no glass in it.

Plain Python + numpy, no Unreal: run by CI (.github/workflows/shed.yml).

    python3 Tools/shed/check_lamps.py
"""
import json
import math
import os
import re
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import make_shed_models  # noqa: E402

FITTING_TAG = "DIShedLampFitting"
GAP_MAX_CM = 3.0
ROOF_ZONE_CM = 100.0   # a lamp within this of the shed's roof underside is a roof lamp
# 0.7.1 (build 14): 6,000 lm spots 450 cm up, the floor at 5, the cone's outer half-angle 70 degrees.
REF_LUMENS, REF_DROP_CM = 6000.0, 445.0


def outer_cone():
    """The shed lights' outer cone half-angle as ue_shed.py sets it (degrees)."""
    src = open(os.path.join(HERE, "ue_shed.py")).read()
    block = src[src.index("Shed light %d"):]
    return float(re.search(r'"outer_cone_angle",\s*([0-9.]+)', block).group(1))


def floor_lux(lumens, drop_cm, half_angle):
    """Unreal's spot in lumens spreads them over its outer cone's solid angle: candela / distance squared."""
    candela = lumens / (2.0 * math.pi * (1.0 - math.cos(math.radians(half_angle))))
    return candela / (drop_cm / 100.0) ** 2


def lens_faces(pid, mats):
    """(the fitting's lowest point in m, the slots of its downward faces at that height, glass slots)."""
    m = make_shed_models.MODELS[pid]()
    lowest, low_slots, glass = 1e9, set(), set()
    for slot, (P, N, UV, I) in m.arrays().items():
        if mats.get(slot, {}).get("base") == "glass":
            glass.add(slot)
        lowest = min(lowest, float(P[:, 1].min()))
    for slot, (P, N, UV, I) in m.arrays().items():
        tri = I.reshape(-1, 3)
        down = (N[tri][:, :, 1] < -0.9).all(axis=1)
        at_bottom = (np.abs(P[tri][:, :, 1] - lowest) < 0.002).all(axis=1)
        if (down & at_bottom).any():
            low_slots.add(slot)
    return lowest, low_slots, glass


def main():
    placed = json.load(open(os.path.join(ROOT, "Data", "Shed", "placed.json")))
    mats = json.load(open(os.path.join(ROOT, "Data", "Env", "TorqueShed", "Props", "materials.json")))["materials"]
    cone = outer_cone()
    ref = floor_lux(REF_LUMENS, REF_DROP_CM, cone)
    bad, n = [], 0
    for name, shed in sorted(placed["sheds"].items()):
        # The roof lamps: the rooms' ceiling lamps (Data/Rooms, 3 m up under their own ceilings) are merged
        # into the same list by make_layout.py and aren't these.
        roof = shed["inside"][4] - ROOF_ZONE_CM
        lamps = [l for l in shed.get("lights", []) if l.get("kind") == "lamp" and l["at"][2] >= roof]
        fittings = [a for a in shed["actors"] if FITTING_TAG in a.get("tags", [])]
        if lamps and not fittings:
            bad.append("%s: %d lamps but no fitting tagged %s" % (name, len(lamps), FITTING_TAG))
        for f in fittings:
            if f["prop"] not in make_shed_models.MODELS:
                bad.append("%s %s: %s isn't one of make_shed_models.py's" % (name, f["label"], f["prop"]))
                continue
            lowest, low, glass = lens_faces(f["prop"], mats)
            if glass:
                bad.append("%s %s: %s has glass (%s): it reads as a see-through disc" % (name, f["label"], f["prop"], ", ".join(sorted(glass))))
            if not low or not all(mats.get(s, {}).get("base") == "emissive" and mats[s].get("emissive", 0) > 0 for s in low):
                bad.append("%s %s: %s's underside (%s) doesn't glow" % (name, f["label"], f["prop"], ", ".join(sorted(low)) or "nothing"))
            if make_shed_models.LAMP_LENS not in low:
                bad.append("%s %s: its underside isn't the lens slot %s (the switch lights that slot)" % (name, f["label"], make_shed_models.LAMP_LENS))
            f["_bottom"] = f["loc"][2] + lowest * 100.0
        for l in lamps:
            n += 1
            x, y, z = l["at"]
            under = [f for f in fittings if "_bottom" in f and math.hypot(f["loc"][0] - x, f["loc"][1] - y) < 1.0]
            where = "%s lamp at (%g, %g, %g)" % (name, x, y, z)
            if not under:
                bad.append("%s: no fitting over it" % where)
            else:
                gap = under[0]["_bottom"] - z
                if not 0.0 <= gap <= GAP_MAX_CM:
                    bad.append("%s: %.1f cm under its fitting's lens (want 0 to %g)" % (where, gap, GAP_MAX_CM))
            if "lumens" not in l:
                bad.append("%s: no lumens in layout.json" % where)
                continue
            lux = floor_lux(float(l["lumens"]), z - shed["floor"], cone)
            if lux < ref * 0.98:
                bad.append("%s: %.0f lux on the floor under it, 0.7.1's lamps gave %.0f" % (where, lux, ref))
    for b in bad:
        print(b)
    print("shed lamps: %d lamps checked, 0.7.1's floor %.0f lux; %s" % (n, ref, "FAILED" if bad or not n else "PASS"))
    sys.exit(1 if bad or not n else 0)


if __name__ == "__main__":
    main()
