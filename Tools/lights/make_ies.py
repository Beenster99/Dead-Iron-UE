#!/usr/bin/env python3
"""Writes every lamp's IES photometric file from Data/Lights/photometry.json (Docs/Lighting.md 'Lamps').

Each fixture's beam is a model in road angles round the lamp's aim (H right +, V up +): Gaussian lobes, an
optional cos^n downlight falloff, an optional dipped-beam cut-off with its kick-up towards the kerb. It is
sampled on a type C grid (vertical angle gamma from the light's own axis, horizontal angle C round it),
scaled so the whole fitting gives its ratedLumens, held to its test points ('checks': regulation or data
sheet figures), and written as IESNA LM-63-2002 to Data/Lights/IES/<id>.ies. Unreal reads a profile's 0
degree vertical angle as the light's own direction and C = 0 as its left, 90 down (IESLightProfilesCommon.ush),
so gamma here is measured from the beam's aim, turned down by the fixture's aimDown (the game turns the light down to match).

    python3 Tools/lights/make_ies.py           write the files
    python3 Tools/lights/make_ies.py --check   CI: the files are up to date and every test point holds
    python3 Tools/lights/make_ies.py --report  print each fixture's peak, lumens and test points

Ends "IES: PASS" or "IES: FAILED". Needs only the standard library.
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
DATA = os.path.join(ROOT, "Data", "Lights", "photometry.json")
OUT = os.path.join(ROOT, "Data", "Lights", "IES")

# The grid: fine near the axis (a dipped beam's cut-off sits a few degrees off it), coarser out to the back.
GAMMAS = ([round(0.5 * i, 2) for i in range(0, 61)]            # 0 .. 30 by 0.5
          + [float(g) for g in range(31, 61)]                  # 31 .. 60 by 1
          + [float(g) for g in range(62, 92, 2)]               # 62 .. 90 by 2
          + [float(g) for g in range(95, 181, 5)])             # 95 .. 180 by 5
CS = [round(2.5 * i, 2) for i in range(0, 145)]                # 0 .. 360 by 2.5


def smooth(x):
    x = min(max(x, 0.0), 1.0)
    return x * x * (3.0 - 2.0 * x)


def road_shape(beam, kerb, h, v):
    """The beam's relative intensity at road angles h (right +), v (up +), degrees."""
    val = 0.0
    for lobe in beam.get("lobes", []):
        dh = (h - lobe["h"]) / max(lobe["hw"], 1e-3)
        dv = (v - lobe["v"]) / max(lobe["vw"], 1e-3)
        val += lobe["share"] * math.exp(-math.log(2.0) * (dh * dh + dv * dv))   # (hw, vw: half width at half peak)
    c = beam.get("cos")
    if c:
        # A downlight's falloff: cos^n of the angle off its axis, gone by 'edge'.
        off = math.degrees(math.acos(max(-1.0, min(1.0, math.cos(math.radians(h)) * math.cos(math.radians(v))))))
        if off < c["edge"]:
            fade = 1.0 - smooth((off - (c["edge"] - 6.0)) / 6.0)
            val += math.cos(math.radians(off)) ** c["n"] * fade
    return val


def cutoff_at(beam, kerb, h):
    """A dipped beam's top edge (degrees up) at h: flat on the oncoming side, kicked up towards the kerb."""
    edge = beam["cutoffV"]
    kick = beam.get("kickDeg", 0.0)
    if kick > 0.0:
        towards = -h if kerb == "left" else h
        if towards > 0.0:
            edge += min(towards * math.tan(math.radians(kick)), beam.get("kickRiseDeg", 1.0))
    return edge


def road_cd(fx, h, v, scale):
    """Candela at road angles (h, v) after scaling."""
    beam = fx["beam"]
    kerb = fx.get("kerb", "left")
    val = road_shape(beam, kerb, h, v) * scale
    if "cutoffV" in beam:
        edge = cutoff_at(beam, kerb, h)
        soft = max(beam.get("cutoffSoft", 0.3), 1e-3)
        t = smooth((v - edge) / soft)            # 0 below the line, 1 a softness above it
        above = min(val, beam.get("aboveCd", 300.0) * math.exp(-max(v - edge, 0.0) / 6.0))
        val = val * (1.0 - t) + above * t
    return max(val, 0.0)


def to_road(gamma, c, aim_down):
    """A type C direction (gamma from the light's axis, C round it) to road angles, with the light turned
    aim_down degrees down. C as Unreal reads it (IESLightProfilesCommon.ush, read on Si-Beast 8 Dec): 0 the
    light's left, 90 down, 180 right, 270 up (anticlockwise seen from behind the lamp). Before, 0 was taken as
    right and 90 as up: every profile landed turned 180 degrees about its axis, and a dipped beam's hot spot
    and kick-up fell 6.6 degrees below the axis and to the right (a pool at the bonnet, 15 m of reach)."""
    g, cc = math.radians(gamma), math.radians(c)
    x, y, z = math.cos(g), -math.sin(g) * math.cos(cc), -math.sin(g) * math.sin(cc)   # forward, right, up
    a = math.radians(aim_down)
    xr = x * math.cos(a) + z * math.sin(a)     # (pitched down: forward dips, up leans forward)
    zr = -x * math.sin(a) + z * math.cos(a)
    if xr <= 1e-9:
        return None
    return math.degrees(math.atan2(y, xr)), math.degrees(math.asin(max(-1.0, min(1.0, zr))))


def grid(fx, scale, mirror):
    """Candela on the (C, gamma) grid: rows by C."""
    rows = []
    for c in CS:
        row = []
        for g in GAMMAS:
            hv = to_road(g, c, fx.get("aimDown", 0.0))
            if hv is None:
                row.append(0.0)
                continue
            h, v = hv
            row.append(road_cd(fx, -h if mirror else h, v, scale))
        rows.append(row)
    return rows


def flux(rows):
    """Lumens of a (C, gamma) candela grid: the sum of I dOmega."""
    total = 0.0
    nc = len(CS) - 1   # (360 repeats 0)
    dc = math.radians(360.0 / nc)
    for ci in range(nc):
        r = rows[ci]
        for gi in range(len(GAMMAS) - 1):
            g0, g1 = math.radians(GAMMAS[gi]), math.radians(GAMMAS[gi + 1])
            band = (math.cos(g0) - math.cos(g1)) * dc
            total += 0.5 * (r[gi] + r[gi + 1]) * band
    return total


def build(fx, mirror):
    rows = grid(fx, 1.0, mirror)
    lm = flux(rows)
    scale = fx["ratedLumens"] / lm if lm > 0 else 0.0
    rows = [[v * scale for v in r] for r in rows]
    return rows, scale


def ies_text(fid, fx, rows):
    peak = max(max(r) for r in rows)
    lines = [
        "IESNA:LM-63-2002",
        "[TEST] Dead Iron UE photometric model from Data/Lights/photometry.json (Tools/lights/make_ies.py)",
        "[TESTLAB] Dead Iron UE",
        "[MANUFAC] Dead Iron UE",
        "[LUMCAT] %s" % fid,
        "[LUMINAIRE] %s" % fx["name"],
        "[LAMP] %s K" % fx["tempK"],
        "[OTHER] %s" % fx.get("source", ""),
        "[OTHER] aimed %.1f degrees down inside the file; peak %.0f cd" % (fx.get("aimDown", 0.0), peak),
        "TILT=NONE",
        # lamps, lumens a lamp, multiplier, vertical angles, horizontal angles, type C, metres, w l h
        "1 %d 1 %d %d 1 2 %.3f %.3f 0.000" % (fx["ratedLumens"], len(GAMMAS), len(CS),
                                           2.0 * fx.get("sourceRadiusCm", 1.0) / 100.0,
                                           max(fx.get("sourceLengthCm", 0.0), 2.0 * fx.get("sourceRadiusCm", 1.0)) / 100.0),
        "1.0 1.0 0",
    ]

    def wrap(vals, fmt):
        out, cur = [], ""
        for v in vals:
            s = fmt % v
            if len(cur) + len(s) + 1 > 200:
                out.append(cur.rstrip())
                cur = ""
            cur += s + " "
        if cur:
            out.append(cur.rstrip())
        return out

    lines += wrap(GAMMAS, "%g")
    lines += wrap(CS, "%g")
    for r in rows:
        lines += wrap(r, "%.1f")
    return "\n".join(lines) + "\n"


def check_points(fid, fx, scale, report):
    bad = []
    for chk in fx.get("checks", []):
        h, v, lo, hi = chk[0], chk[1], chk[2], chk[3]
        what = chk[4] if len(chk) > 4 else ""
        cd = road_cd(fx, h, v, scale)
        ok = (lo is None or cd >= lo) and (hi is None or cd <= hi)
        if report or not ok:
            print("  %s %-22s %-40s H %6.2f V %6.2f: %8.0f cd (min %s, max %s)" % ("ok  " if ok else "MISS", fid, what, h, v, cd, lo, hi))
        if not ok:
            bad.append("%s %s" % (fid, what))
    return bad


def main(argv):
    check = "--check" in argv
    report = "--report" in argv or not check
    with open(DATA) as f:
        data = json.load(f)
    mirror = bool(data.get("ue", {}).get("mirror", False))
    os.makedirs(OUT, exist_ok=True)
    bad = []
    index = {"about": "Written by Tools/lights/make_ies.py, don't edit: each fixture's peak candela at its ratedLumens "
                      "and its spread (degrees off its axis where its light falls under 0.5% of the peak: a spot "
                      "light's outer cone). Lights/DILightProfiles.cpp reads it.", "fixtures": {}}
    for fid, fx in sorted(data["fixtures"].items()):
        rows, scale = build(fx, mirror)
        peak = max(max(r) for r in rows)
        spread = 0.0
        for ci in range(len(CS)):
            for gi, g in enumerate(GAMMAS):
                if rows[ci][gi] >= 0.005 * peak:
                    spread = max(spread, g)
        index["fixtures"][fid] = {"peakCd": round(peak, 1), "ratedLumens": fx["ratedLumens"], "spreadDeg": spread}
        if report:
            print("%-20s %6d lm  peak %8.0f cd  aimDown %.1f" % (fid, fx["ratedLumens"], peak, fx.get("aimDown", 0.0)))
        bad += check_points(fid, fx, scale, report)
        text = ies_text(fid, fx, rows)
        path = os.path.join(OUT, fid + ".ies")
        if check:
            old = open(path).read() if os.path.exists(path) else None
            if old != text:
                bad.append("%s.ies is out of date (run python3 Tools/lights/make_ies.py)" % fid)
        else:
            with open(path, "w", newline="\n") as f:
                f.write(text)
    itext = json.dumps(index, indent=1, sort_keys=True) + "\n"
    ipath = os.path.join(OUT, "index.json")
    if check:
        if not os.path.exists(ipath) or open(ipath).read() != itext:
            bad.append("IES/index.json is out of date (run python3 Tools/lights/make_ies.py)")
    else:
        with open(ipath, "w", newline="\n") as f:
            f.write(itext)
    if check:
        have = {n[:-4] for n in os.listdir(OUT) if n.endswith(".ies")}
        for extra in sorted(have - set(data["fixtures"])):
            bad.append("%s.ies has no fixture in photometry.json" % extra)
        for kind, fid in list(data.get("byModel", {}).items()) + [(str(c), f) for c, f in data.get("beamByCone", [])]:
            if fid not in data["fixtures"]:
                bad.append("%s names fixture %s, which isn't there" % (kind, fid))
    for b in bad:
        print("  " + b)
    print("IES: " + ("FAILED" if bad else "PASS"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
