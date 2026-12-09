#!/usr/bin/env python3
"""The shed's roof lamps: hanging dome pendants that glow, light the floor as well as 0.7.1's did, and hang
clear above the overhead hoist's travelling bridge wherever it runs (Docs/Shed.md "The roof lamps").

0.8.0 (PR #322) swapped the hanging lamps for flat fittings tight under the roof, because the bridge's
run sweeps the whole shed just under it. The person, 2026-12-01: "these were the ceiling lamps I wanted
back!", then "lift the roof and walls a little to both accommodate the pendant lights and to allow for
the big trucks to be lifted". So the barn went up a metre and the runway half a metre
(Tools/shed/make_shed_models.py RAISE, HOIST_RAISE), and the pendants hang between the bridge and the
purlins.

For every shed in Data/Shed/placed.json (what Tools/shed/ue_shed.py builds):
  - each "lamp" light up under the roof hangs inside a fitting tagged DIShedLampFitting (the switch
    lights and darkens its bulb), within 3 cm of the fitting's light point (make_shed_models.PENDANT_LIGHT),
    and lights the floor under it at least as brightly as 0.7.1's lamps did (6,000 lm at 4.45 m);
  - each fitting has no glass and has a glowing bulb (LAMP_LENS, an emissive material) seen from under it;
  - every lamp of any kind (the fittings, the better-lamps fluorescents, the floodlights) that stands over
    the bridge's run hangs at least CLEAR_CM above the bridge's top;
and SimTest/Hoist's runway (RailY, which checks the trucks lift whole) is no higher than the shed's.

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
LIGHT_TOL_CM = 3.0
CLEAR_CM = 5.0
ROOF_ZONE_CM = 100.0   # a light within this of the shed's roof underside is a roof lamp
# Every lamp the bridge could meet: the roof lamps' fittings and the upgrades' lamps.
LAMP_PROPS = ("shed_pendant", "shed_tube", "yard_floodlight")
# 0.7.1 (build 14): 6,000 lm spots 450 cm up, the floor at 5, the cone's outer half-angle 70 degrees.
REF_LUMENS, REF_DROP_CM = 6000.0, 445.0


REF_HALF_ANGLE = 70.0   # 0.7.1's spots' outer cone


def floor_lux(lumens, drop_cm, half_angle):
    """0.7.1's: Unreal's spot in lumens spreads them over its outer cone's solid angle: candela / distance squared."""
    candela = lumens / (2.0 * math.pi * (1.0 - math.cos(math.radians(half_angle))))
    return candela / (drop_cm / 100.0) ** 2


def pendant_lux(lumens, drop_cm):
    """(Q2) Now each lamp is the dome_pendant fitting (ue_shed.py fit_fixture): its IES profile's candela straight
    down (its peak: Data/Lights/IES/index.json) for its lumens, over the drop squared."""
    fx = json.load(open(os.path.join(ROOT, "Data", "Lights", "photometry.json")))["fixtures"]["dome_pendant"]
    ix = json.load(open(os.path.join(ROOT, "Data", "Lights", "IES", "index.json")))["fixtures"]["dome_pendant"]
    src = open(os.path.join(HERE, "ue_shed.py")).read()
    if 'fit_fixture(lc, "dome_pendant"' not in src[src.index("Shed light %d"):]:
        raise SystemExit("shed lamps: ue_shed.py's lamps aren't the dome_pendant fitting any more: update check_lamps.py")
    return ix["peakCd"] * float(lumens) / fx["ratedLumens"] / (drop_cm / 100.0) ** 2


def bulb_seen_from_under(pid, mats):
    """(the emissive LAMP_LENS faces looking down exist, the glass slots)."""
    m = make_shed_models.MODELS[pid]()
    glass, seen = set(), False
    for slot, (P, N, UV, I) in m.arrays().items():
        if mats.get(slot, {}).get("base") == "glass":
            glass.add(slot)
        if slot == make_shed_models.LAMP_LENS and (N[:, 1] < -0.5).any():
            seen = True
    lens = mats.get(make_shed_models.LAMP_LENS, {})
    return seen and lens.get("base") == "emissive" and lens.get("emissive", 0) > 0, glass


def bridge_run(shed):
    """The box the travelling bridge sweeps (x0, y0, x1, y1, its top z), or None (no bridge in this shed)."""
    spots = {t: a for a in shed["actors"] for t in a.get("tags", [])}
    need = ("DIHoistWest", "DIHoistEast", "DIHoistBridgeSouth", "DIHoistBridgeNorth")
    if not all(t in spots for t in need):
        return None
    b = make_shed_models.MODELS["hoist_bridge"]().triangles().reshape(-1, 3)
    half_len, half_depth, top = float(b[:, 0].max()) * 100, float(b[:, 2].max()) * 100, float(b[:, 1].max()) * 100
    w, e = spots["DIHoistWest"]["loc"], spots["DIHoistEast"]["loc"]
    mid = (w[0] + e[0]) / 2.0
    ys = [spots[t]["loc"][1] for t in ("DIHoistBridgeSouth", "DIHoistBridgeNorth")]
    z = max(spots[t]["loc"][2] for t in need)
    return (mid - half_len, min(ys) - half_depth, mid + half_len, max(ys) + half_depth, z + top)


def main():
    placed = json.load(open(os.path.join(ROOT, "Data", "Shed", "placed.json")))
    meas = json.load(open(os.path.join(ROOT, "Data", "Shed", "measured.json")))["props"]
    mats = json.load(open(os.path.join(ROOT, "Data", "Env", "TorqueShed", "Props", "materials.json")))["materials"]
    ref = floor_lux(REF_LUMENS, REF_DROP_CM, REF_HALF_ANGLE)
    light_at = make_shed_models.PENDANT_LIGHT * 100.0
    bad, n, near = [], 0, None
    for name, shed in sorted(placed["sheds"].items()):
        roof = shed["inside"][4] - ROOF_ZONE_CM
        lamps = [l for l in shed.get("lights", []) if l.get("kind") == "lamp" and l["at"][2] >= roof]
        fittings = [a for a in shed["actors"] if FITTING_TAG in a.get("tags", [])]
        if lamps and not fittings:
            bad.append("%s: %d lamps but no fitting tagged %s" % (name, len(lamps), FITTING_TAG))
        for f in fittings:
            if f["prop"] not in make_shed_models.MODELS:
                bad.append("%s %s: %s isn't one of make_shed_models.py's" % (name, f["label"], f["prop"]))
                continue
            glows, glass = bulb_seen_from_under(f["prop"], mats)
            if glass:
                bad.append("%s %s: %s has glass (%s): it reads as a see-through disc" % (name, f["label"], f["prop"], ", ".join(sorted(glass))))
            if not glows:
                bad.append("%s %s: %s has no glowing %s seen from under it" % (name, f["label"], f["prop"], make_shed_models.LAMP_LENS))
        for l in lamps:
            n += 1
            x, y, z = l["at"]
            where = "%s lamp at (%g, %g, %g)" % (name, x, y, z)
            under = [f for f in fittings if math.hypot(f["loc"][0] - x, f["loc"][1] - y) < 1.0]
            if not under:
                bad.append("%s: no fitting over it" % where)
            elif abs(under[0]["loc"][2] + light_at - z) > LIGHT_TOL_CM:
                bad.append("%s: %.1f cm off its fitting's light point (z %.1f)" % (where, z - under[0]["loc"][2] - light_at, under[0]["loc"][2] + light_at))
            if "lumens" not in l:
                bad.append("%s: no lumens in layout.json" % where)
                continue
            lux = pendant_lux(float(l["lumens"]), z - shed["floor"])
            if lux < ref * 0.98:
                bad.append("%s: %.0f lux on the floor under it, 0.7.1's lamps gave %.0f" % (where, lux, ref))
        run = bridge_run(shed)
        if run is None:
            continue
        x0, y0, x1, y1, top = run
        for a in shed["actors"]:
            if a["prop"] not in LAMP_PROPS or a["prop"] not in meas:
                continue
            lo, hi = meas[a["prop"]]["min"], meas[a["prop"]]["max"]
            ax, ay, az = a["loc"]
            # Its footprint: its own +x is Unreal +x at yaw 0, its front (+z) north (+y), turned by its yaw.
            t = math.radians(a.get("yaw", 0.0))
            rx, ry, fx, fy = math.cos(t), math.sin(t), -math.sin(t), math.cos(t)
            xs, ys = [], []
            for lx in (lo[0], hi[0]):
                for lz in (lo[2], hi[2]):
                    xs.append(ax + 100.0 * (lx * rx + lz * fx))
                    ys.append(ay + 100.0 * (lx * ry + lz * fy))
            if max(xs) < x0 or min(xs) > x1 or max(ys) < y0 or min(ys) > y1:
                continue   # (not over the bridge's run)
            bottom = az + lo[1] * 100.0
            gap = bottom - top
            near = gap if near is None else min(near, gap)
            if gap < CLEAR_CM:
                bad.append("%s %s (%s): its bottom %.0f cm is %.0f cm over the hoist bridge's top (%.0f): the bridge would hit it (want %g)"
                           % (name, a["label"], a["prop"], bottom, gap, top, CLEAR_CM))
    # SimTest/Hoist lifts the trucks whole from its own runway: never higher than the shed's.
    sim = open(os.path.join(ROOT, "SimTest", "Hoist", "hoist_test.cpp")).read()
    rail_y = float(re.search(r"RailY = ([0-9.]+)", sim).group(1))
    yard = placed["sheds"]["yard"]
    spot = [a for a in yard["actors"] if "DIHoistWest" in a.get("tags", [])]
    if spot:
        real = (spot[0]["loc"][2] - yard["floor"]) / 100.0
        if rail_y > real + 0.05:
            bad.append("SimTest/Hoist's runway (RailY %.2f m) is higher than the shed's (%.2f m over the floor)" % (rail_y, real))
    for b in bad:
        print(b)
    print("shed lamps: %d lamps checked, 0.7.1's floor %.0f lux, nearest lamp %s over the hoist's bridge; %s"
          % (n, ref, "none" if near is None else "%.0f cm" % near, "FAILED" if bad or not n else "PASS"))
    sys.exit(1 if bad or not n else 0)


if __name__ == "__main__":
    main()
