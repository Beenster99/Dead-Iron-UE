"""How the person's four bought bikes ride (motorbikes plan M4, Docs/Bikes.md "The bought bikes"): writes
Tools/bikes/bought/<id>/ride.json for each from the table below. The models themselves (CGTrader, bought) never
come into the repo: Tools/bikes/bought/install.py on the PC puts these ride files next to the split models in
Data/Bikes/Bought/<id>/ (ignored by git).

Figures: the makers' published specs where they give them (kerb weight with fuel, power, torque, travel, rake and
trail, tank; sources in each bike's "_note"), the wheel radii and swingarm pivot measured on the bought models
(G:/Dev/BoughtBikes-work/survey, 21 Dec 2026), and the rest scaled from the Corvano's tuning (springs by the weight
on them and the travel, damping by the square root of spring times mass, brakes to the grip the tyres can take).
Approximate, not measured on a real bike.

    python3 Tools/bikes/bought/make_rides.py          (writes all four; --check: fails if any differs)
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
RIDER = 75.0
G = 9.81
CHAIN_520 = 0.015875


def sprocket_radius(teeth):
    return CHAIN_520 / (2.0 * math.sin(math.pi / teeth))


# Each bike: the published and measured figures. pivot: the swingarm pivot measured on the model, (x forward of
# the rear axle, z up), m. curve: (rpm, N m).
BIKES = {
    "kawasaki_kle500": {
        "name": "Kawasaki KLE500", "wet": 194.0, "wheelbase": 1.524, "rake": 28.5, "trail": 0.126, "seat": 0.870,
        "rf": 0.340, "rr": 0.307, "pivot": (0.576, 0.437), "travel": (0.210, 0.196), "tank": 16.0,
        "cc": 451.0, "cylinders": 2, "idle": 1300.0, "redline": 10500.0,
        "curve": [(1500, 26), (2500, 31), (3500, 35), (4500, 38), (5500, 40), (6500, 42), (7500, 42.6), (8500, 38.5),
                  (9000, 35.4), (10000, 30), (10500, 26)],
        "primary": 2.029, "gears": [2.929, 2.056, 1.619, 1.333, 1.154, 1.037], "teeth": (14, 45), "shift": 0.09,
        "tyre": ("bias", 90, 130, 1.0, 0.85), "intake": 0.75, "bars": 880, "cda": 0.62, "lean": 48.0, "tc": False,
        "brakes": (1.05, 0.45), "flick": 1.05,
        "src": "Kawasaki 2026 KLE500 spec sheets (kawasaki.ca, kawasaki.com.au): 194 kg kerb, 33.4 kW (45 PS) at 9,000 rpm and 42.6 Nm at 7,500 rpm (the UK/EU A2 engine), 210/196 mm travel, 16 L, seat 870 mm. 21/18 in wheels, rake 28.5 deg and trail 126 mm measured on the model.",
    },
    "kawasaki_klr650": {
        "name": "Kawasaki KLR650", "wet": 207.0, "wheelbase": 1.539, "rake": 30.0, "trail": 0.122, "seat": 0.871,
        "rf": 0.347, "rr": 0.323, "pivot": (0.562, 0.411), "travel": (0.201, 0.203), "tank": 23.0,
        "cc": 652.0, "cylinders": 1, "idle": 1300.0, "redline": 7500.0,
        "curve": [(1500, 38), (2000, 44), (2500, 48), (3500, 52), (4500, 53), (5000, 52), (5500, 50), (6000, 46),
                  (6500, 41), (7500, 33)],
        "primary": 2.270, "gears": [2.333, 1.500, 1.136, 0.955, 0.826], "teeth": (15, 43), "shift": 0.1,
        "tyre": ("bias", 90, 130, 1.0, 0.85), "intake": 0.80, "bars": 900, "cda": 0.65, "lean": 46.0, "tc": False,
        "brakes": (1.0, 0.45), "flick": 1.0,
        "src": "Kawasaki 2023 KLR650 spec sheet: 207 kg kerb (non-ABS 456.2 lb, full tank), 53 Nm (39.1 lb-ft) at 4,500 rpm, about 40 hp, 7.9/8.0 in travel, wheelbase 60.6 in, rake 30 deg, trail 4.8 in, 23 L. 21/17 in wheels measured on the model.",
    },
    "ducati_multistrada_v4": {
        "name": "Ducati Multistrada V4 S", "wet": 240.0, "wheelbase": 1.567, "rake": 24.5, "trail": 0.108, "seat": 0.840,
        "rf": 0.322, "rr": 0.308, "pivot": (0.639, 0.451), "travel": (0.170, 0.180), "tank": 22.0,
        "cc": 1158.0, "cylinders": 4, "idle": 1300.0, "redline": 11500.0,
        "curve": [(1500, 68), (2500, 82), (3500, 92), (4500, 100), (5500, 106), (6500, 111), (7500, 116), (8500, 121),
                  (9000, 124), (9750, 122), (10750, 113), (11500, 102)],
        "primary": 1.80, "gears": [2.533, 1.938, 1.556, 1.320, 1.143, 1.000], "teeth": (15, 41), "shift": 0.05,
        "tyre": ("radial", 120, 170, 1.05, 0.75), "intake": 0.75, "bars": 860, "cda": 0.60, "lean": 50.0, "tc": True,
        "brakes": (1.3, 0.45), "flick": 0.95,
        "src": "Ducati 2024 Multistrada V4 S: 125 kW (170 hp) at 10,750 rpm, 124 Nm at 9,000 rpm, 243 kg wet (motorcycle.com; 240 here, a little fuel used), 170/180 mm travel, 22 L, 19/17 in. Rake 24.5 deg and trail 108 mm are approximate (the model measures about 25 deg).",
    },
    "ktm_1390sa": {
        "name": "KTM 1390 Super Adventure S", "wet": 245.0, "wheelbase": 1.558, "rake": 24.8, "trail": 0.110, "seat": 0.857,
        "rf": 0.325, "rr": 0.317, "pivot": (0.640, 0.406), "travel": (0.200, 0.200), "tank": 23.0,
        "cc": 1350.0, "cylinders": 2, "idle": 1400.0, "redline": 10000.0,
        "curve": [(1500, 85), (2500, 100), (3500, 112), (4500, 122), (5500, 130), (6500, 137), (7500, 143), (8000, 145),
                  (8500, 143), (9500, 128), (10000, 118)],
        "primary": 1.90, "gears": [2.583, 1.882, 1.428, 1.130, 0.960, 0.840], "teeth": (17, 42), "shift": 0.05,
        "tyre": ("radial", 120, 170, 1.05, 0.75), "intake": 0.80, "bars": 880, "cda": 0.62, "lean": 50.0, "tc": True,
        "brakes": (1.3, 0.45), "flick": 0.95,
        "src": "KTM 2025-26 1390 Super Adventure S (ktm.com): 127 kW at 9,500 rpm, 145 Nm at 8,000 rpm, 245 kg fully fuelled, 200/200 mm travel, head angle 65.2 deg (rake 24.8), trail 110 mm, wheelbase 1,558 mm, 23 L, 19/17 in.",
    },
}

CORVANO_TOTAL = 108.0 + RIDER


def ride(b):
    mt = b["wet"] + RIDER
    m = mt / CORVANO_TOTAL
    tf, tr = b["travel"]
    kf = 6000.0 * m * (0.310 / tf)
    kr = 7000.0 * m * (0.315 / tr)
    df = math.sqrt((kf / 6000.0) * m)
    dr = math.sqrt((kr / 7000.0) * m)
    rake = math.radians(b["rake"])
    offset = b["rf"] * math.sin(rake) - b["trail"] * math.cos(rake)
    px, pz = b["pivot"]
    kind, wf, wr, tarmac, gravel = b["tyre"]
    bias = kind == "bias"
    tyre = lambda w: {"construction": kind, "profile": 1.1 if bias else 1.0, "stiffness": 0.85 if bias else 1.0,
                      "slide": 0.88 if bias else 0.82, "widthMm": float(w), "gripTarmac": tarmac, "gripGravel": gravel,
                      "gripGrass": round(gravel - 0.08, 2)}
    # Wheel inertia: a spoked 21 in dual-sport wheel or a cast road one, scaled from the Corvano's by mass x r^2.
    wheel_kg = (11.0, 15.0) if bias else (12.0, 17.0)
    fi = round(0.45 * (wheel_kg[0] / 9.0) * (b["rf"] / 0.353) ** 2, 3)
    ri = round(0.60 * (wheel_kg[1] / 12.0) * (b["rr"] / 0.340) ** 2, 3)
    fb, rb = b["brakes"]
    out = {
        "_note": "How the %s rides (Sim/Bike/BikeData.h; Tools/bikes/bought/make_rides.py writes this). %s Springs, damping, inertias and brakes scaled from the Corvano's tuning: approximate. Lengths m, masses kg, forces N, rates N/m, damping N/(m/s), torques N m." % (b["name"], b["src"]),
        "name": b["name"],
        "bikeMass": b["wet"], "riderMass": RIDER, "wheelbase": b["wheelbase"], "comHeight": 0.78,
        "rakeDeg": b["rake"], "forkOffset": round(offset, 4), "seatHeight": b["seat"], "intakeHeight": b["intake"],
        "cdA": b["cda"], "leanClearanceDeg": b["lean"], "flick": b["flick"], "barWidthMm": float(b["bars"]),
        "steerMass": round(9.0 * math.sqrt(m) * 1.3, 1), "steerInertia": round(0.30 * m, 3),
        "front": {"travel": tf, "spring": round(kf), "bump": round(800.0 * df), "rebound": round(1200.0 * df),
                  "progression": 0.4, "preload": round(0.030 * tf / 0.310, 3)},
        "rear": {"travel": tr, "spring": round(kr), "bump": round(900.0 * dr), "rebound": round(1400.0 * dr),
                 "progression": 0.6, "preload": round(0.040 * tr / 0.315, 3)},
        "swingLength": round(math.hypot(px, pz - b["rr"]), 4), "swingDrop": round(pz - b["rr"], 4),
        "countershaft": [0.0, 0.02, -0.06],
        "sprocketFront": round(sprocket_radius(b["teeth"][0]), 4), "sprocketRear": round(sprocket_radius(b["teeth"][1]), 4),
        "frontRadius": b["rf"], "rearRadius": b["rr"], "frontInertia": fi, "rearInertia": ri, "rolling": 0.016,
        "tyreFront": tyre(wf), "tyreRear": tyre(wr),
        "tyreHeat": {"lo": -10.0, "hi": 120.0, "coldGrip": 0.95},
        # Brakes: the torque that stops it at that many g (bike and rider), at the tyre's radius.
        "frontBrakeTorque": round(fb * mt * G * b["rf"]), "rearBrakeTorque": round(rb * mt * G * b["rr"]),
        "abs": True, "tractionControl": b["tc"],
        "engine": {"displacement": b["cc"], "cylinders": b["cylinders"], "liquid": True, "rpm": [r for r, _ in b["curve"]], "nm": [n for _, n in b["curve"]],
                   "idleRpm": b["idle"], "redline": b["redline"], "primary": b["primary"],
                   "finalDrive": round(b["teeth"][1] / b["teeth"][0], 4), "gears": b["gears"], "shiftTime": b["shift"],
                   "efficiency": 0.92},
        "fuelLitres": b["tank"],
    }
    return out


def main(argv):
    check = "--check" in argv
    bad = 0
    for bid, b in BIKES.items():
        text = json.dumps(ride(b), indent=1) + "\n"
        path = os.path.join(HERE, bid, "ride.json")
        if check:
            if not os.path.exists(path) or open(path, encoding="utf-8").read() != text:
                print("STALE %s (run make_rides.py)" % path)
                bad += 1
            continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8") as f:
            f.write(text)
        print("wrote", path)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
