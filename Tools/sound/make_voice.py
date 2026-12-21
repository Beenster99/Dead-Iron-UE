#!/usr/bin/env python3
"""The engine voice's sounds (15 Dec 2026, after the 0.17.0 playtest): Data/Sounds/Engines/voice, for
Sim/TruckSound/EngineVoice (played live from the engine model's numbers by the MetaSound node DI Engine Voice).

The person, 15 Dec: the recordings were simply played (a cold start ran its whole take, revving played the recorded
revving, the revs never matched the rev counter, too little bass, every start the same); they wanted them "blended into
the user input", an influence and not the only sound; and the synthesised engines in the game too, with a switch.

RECORDED sets (the person's own mixes, Tools/sound/render_mixed_clips.py -> build/sound_mixed): from each family's idle
take, its FIRINGS: the firing rate is found in the take (the strongest repeat of its loudness between the slowest and
fastest idle that cylinder count could have), and a mark is set on every firing (the loudest instant within a fifth of
a firing of where the last one says it is due). The game fires the take's firings one by one at the firing rate of the
revs asked (rpm x cylinders / 120, so it is on the rev counter exactly), each a window two firings long round its mark,
overlapped and added (time-domain pitch-synchronous overlap-add): the engine's own tone at any revs, nothing of the
recording's own rhythm or revving left. The starter's turning is the family's crank loops (made earlier from their
starts, Data/Sounds/Engines/<set>_crank_*.wav), played only while the model cranks.

SIMULATED sets (Engine Simulator, the EngineSoundSimulator pack 0.1.1 the person approved, 15 Dec 20:44): per truck its
steady loops (coast, part and full throttle, ten revs each from idle to the governed top), its idle, its three cranks (good,
weak, flat battery) and its catch. Not its long starts, sweeps, rev blip or effects (the game makes those happen live, or
has its own). Thane left the game; the Gunner's render is the Ranger's block until the sim gets its V8.

    python3 Tools/sound/render_mixed_clips.py
    python3 Tools/sound/make_voice.py --pack EngineSoundPack-0.1.0/     (the unzipped release asset)
    python3 Tools/sound/make_voice.py --report                          (measure, write nothing)
"""
import argparse
import json
import os
import shutil
import sys

import numpy as np
import scipy.signal as ss

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
import engine_extract as E  # noqa: E402  (read, write at 48 kHz)

R = 48000
MIXED = os.path.join(ROOT, "build", "sound_mixed")
ENGINES = os.path.join(ROOT, "Data", "Sounds", "Engines")
OUT = os.path.join(ENGINES, "voice")
VEHICLES = os.path.join(ROOT, "Data", "Sim", "Vehicles")
TAKE_DB = -20.0   # each take's loudness (rms dBFS) before the voice's own levels

# The person's idle mix for each family, its cylinders, and the idle revs it could have (the firing rate is looked for
# between them: a take's loudness also repeats at every half and double of it).
RECORDED = {
    "diesel4": dict(take="diesel-4cyl-idle", cyl=4, rpm=(500, 900)),
    "diesel6": dict(take="diesel-6cyl-idle", cyl=6, rpm=(450, 800)),
    "diesel8": dict(take="diesel-8cyl-idle", cyl=8, rpm=(550, 850)),
    "petrol4": dict(take="petrol-4cyl-idle", cyl=4, rpm=(550, 950)),
    "petrolv8": dict(take="petrol-v8-idle", cyl=8, rpm=(450, 1100)),
    "lr101v8": dict(take="lr101-idle", cyl=8, rpm=(550, 1000)),
}
SIM_KEEP = ("idle", "crank", "crank_weak", "crank_flat", "catch")
SIM_LAYERS = ("coast", "part", "full")

# Every truck with an engine: its recorded family (as engines.json had it, 14 Dec), Engine Simulator's render of it, how
# deep (the take's tone: under 1 a bigger engine), and its bass (sub level, and the thump's note in Hz: deeper for bigger).
KINDS = {
    "scout":    dict(recorded="petrol4",  simulated="scout",    pitch=1.0,  sub=0.35, sub_hz=62),
    "gunner":   dict(recorded="lr101v8",  simulated="gunner",   pitch=1.0,  sub=0.45, sub_hz=52, cylinders=8),
    # (0.18.0: "the kintail ... very quiet" revving) the 8-cylinder take is hollow at 120-400 Hz (8 dB under the 6's):
    # its body put back (recorded only), and more rise up the revs on both sources.
    "wayfarer": dict(recorded="diesel8",  simulated="wayfarer", pitch=1.0,  sub=0.5,  sub_hz=48, body_hz=210, body_db=8, rev_db=5, rev_pitch=0.35),
    "ranger":   dict(recorded="diesel6",  simulated="ranger",   pitch=1.0,  sub=0.5,  sub_hz=46),
    "carrier":  dict(recorded="diesel6",  simulated="carrier",  pitch=0.97, sub=0.55, sub_hz=44),
    "surveyor": dict(recorded="diesel6",  simulated="surveyor", pitch=0.97, sub=0.55, sub_hz=44),
    "drover":   dict(recorded="diesel6",  simulated="drover",   pitch=0.94, sub=0.6,  sub_hz=42),
    "colossus": dict(recorded="diesel8",  simulated="colossus", pitch=0.9,  sub=0.65, sub_hz=38, body_hz=170, body_db=8),
}


def firing_hz(x, cyl, lo_rpm, hi_rpm):
    """The take's firing rate: the strongest repeat of its loudness envelope between lo and hi revs."""
    b, a = ss.butter(2, [40 / (R / 2), 2000 / (R / 2)], "band")
    env = np.abs(ss.lfilter(b, a, x))
    b, a = ss.butter(2, 150 / (R / 2))
    env = ss.filtfilt(b, a, env)
    d = 8
    e = env[::d] - env[::d].mean()
    ac = np.correlate(e, e, "full")[len(e) - 1:]
    ac /= ac[0]
    hzs = np.arange(lo_rpm * cyl / 120, hi_rpm * cyl / 120, 0.05)
    v = np.array([ac[int(round(R / d / hz))] for hz in hzs])
    pk, _ = ss.find_peaks(v)   # (a true repeat is a peak, never the edge of the range)
    i = max(pk, key=lambda j: v[j]) if len(pk) else int(np.argmax(v))
    return hzs[i], v[i], env


def marks(env, period):
    """A mark on every firing: the loudest instant within a fifth of a firing of where it is due."""
    out = [int(np.argmax(env[:int(period)]))]
    while True:
        a, b = int(out[-1] + 0.8 * period), int(out[-1] + 1.2 * period)
        if b + int(period) >= len(env):
            return out
        out.append(a + int(np.argmax(env[a:b])))

# Motorbikes (Data/Bikes/<id>/ride.json): Engine Simulator only until the person's own recordings come in ("recorded"
# stays "" and the voice plays the simulated set on either setting). A single's firing is sharp and high: little sub.
BIKES = {
    "corvano_mx": dict(recorded="", simulated="corvano_mx", cylinders=1, pitch=1.0, sub=0.15, sub_hz=70),
    # The person's bought bikes (M4, Docs/Bikes.md): rides under Tools/bikes/bought, models on the PC only.
    "kawasaki_kle500": dict(recorded="", simulated="kawasaki_kle500", cylinders=2, pitch=1.0, sub=0.2, sub_hz=65),
    "kawasaki_klr650": dict(recorded="", simulated="kawasaki_klr650", cylinders=1, pitch=1.0, sub=0.3, sub_hz=50),
    "ducati_multistrada_v4": dict(recorded="", simulated="ducati_multistrada_v4", cylinders=4, pitch=1.0, sub=0.3, sub_hz=60),
    "ktm_1390sa": dict(recorded="", simulated="ktm_1390sa", cylinders=2, pitch=1.0, sub=0.4, sub_hz=45),
}


def bike_ride(k):
    """A bike's ride.json: the repo's own bikes in Data/Bikes, the bought ones' in Tools/bikes/bought."""
    own = os.path.join(ROOT, "Data", "Bikes", k, "ride.json")
    return own if os.path.exists(own) else os.path.join(ROOT, "Tools", "bikes", "bought", k, "ride.json")


def bike_kind(k, spec, sets):
    V = json.load(open(bike_ride(k)))["engine"]
    return {"recorded": spec["recorded"], "simulated": "sim_" + spec["simulated"] if "sim_" + spec["simulated"] in sets else "",
            "cylinders": spec["cylinders"], "idle_rpm": V["idleRpm"], "max_rpm": V["redline"],
            "pitch": spec["pitch"], "sub": spec["sub"], "sub_hz": spec["sub_hz"], "bike": True}


def recorded_set(name, spec, write, report):
    x = E.read(os.path.join(MIXED, spec["take"] + ".wav"))
    x = x * 10 ** ((TAKE_DB - 20 * np.log10(np.sqrt(np.mean(x ** 2)) + 1e-9)) / 20)
    hz, conf, env = firing_hz(x, spec["cyl"], *spec["rpm"])
    period = R / hz
    mk = marks(env, period)
    mk = [m for m in mk if m - period >= 0 and m + period < len(x)]   # (a whole window round every mark)
    report.append("%-9s %s: firing %.1f Hz = %d rpm (%d cyl), repeat %.2f, %d firings marked" % (
        name, spec["take"], hz, hz * 120 / spec["cyl"], spec["cyl"], conf, len(mk)))
    plan = json.load(open(os.path.join(ENGINES, "engines.json")))["sets"][name]
    cranks = [{"file": "../" + c["name"] + ".wav", "speed": c["speed"]} for c in plan["cranks"]]
    if write:
        E.write(os.path.join(OUT, name + "_take.wav"), x)
    return {"type": "recorded", "take": name + "_take.wav", "rate": R, "cylinders": spec["cyl"],
            "rpm": round(hz * 120 / spec["cyl"], 1), "period": round(period, 2), "marks": mk, "cranks": cranks,
            "crank_rpm": 165, "from": "the person's own mix " + spec["take"] + " (Tools/sound/clipmix/saved_clips.json)"}


def sim_set(eid, pack, write, report):
    src = os.path.join(pack, eid)
    J = json.load(open(os.path.join(src, "engine.json")))
    clips = []
    for c in J["clips"]:
        if c["name"] in SIM_KEEP or c.get("layer") in SIM_LAYERS:
            keep = {k: c[k] for k in ("name", "layer", "rpm", "seconds", "file") if k in c}
            if "loop" in c:
                keep["loop"] = c["loop"]
            if "events" in c:
                keep["events"] = c["events"]
            if "battery" in c:
                keep["battery"] = c["battery"]
            clips.append(keep)
            if write:
                os.makedirs(os.path.join(OUT, "sim", eid), exist_ok=True)
                shutil.copyfile(os.path.join(src, c["file"]), os.path.join(OUT, "sim", eid, c["file"]))
    report.append("sim %-9s %d clips (%s), %d-%d rpm" % (eid, len(clips), J.get("style", ""), J["idleRpm"], J["maxRpm"]))
    return {"type": "simulated", "dir": "sim/" + eid, "cylinders": J["cylinders"], "idle_rpm": J["idleRpm"],
            "max_rpm": J["maxRpm"], "starter_rpm": J.get("starterRpm", 170), "clips": clips,
            "from": "Engine Simulator (EngineSoundSimulator, " + os.path.basename(os.path.normpath(pack)) + "): " + J.get("label", eid)}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pack", help="the unzipped EngineSoundPack-0.1.0 folder (keeps the simulated sets as they are if left out)")
    ap.add_argument("--report", action="store_true")
    ap.add_argument("--bike", help="add or refresh only this bike's simulated set and kind (needs --pack); the rest of "
                                   "voice.json is kept as it is")
    a = ap.parse_args()
    write = not a.report
    if a.bike:
        if not a.pack or a.bike not in BIKES:
            sys.exit("--bike needs --pack and one of: " + ", ".join(BIKES))
        plan = json.load(open(os.path.join(OUT, "voice.json")))
        report, spec = [], BIKES[a.bike]
        plan["sets"]["sim_" + spec["simulated"]] = sim_set(spec["simulated"], a.pack, write, report)
        plan["kinds"][a.bike] = bike_kind(a.bike, spec, plan["sets"])
        if write:
            with open(os.path.join(OUT, "voice.json"), "w") as f:
                json.dump(plan, f, indent=1)
                f.write("\n")
        print("\n".join(report))
        return
    report, sets, kinds = [], {}, {}
    if write:
        os.makedirs(OUT, exist_ok=True)
    old = {}
    if os.path.exists(os.path.join(OUT, "voice.json")):
        old = json.load(open(os.path.join(OUT, "voice.json"))).get("sets", {})
    for name, spec in RECORDED.items():
        sets[name] = recorded_set(name, spec, write, report)
    for k, spec in KINDS.items():
        eid = spec["simulated"]
        if a.pack:
            sets["sim_" + eid] = sim_set(eid, a.pack, write, report)
        elif "sim_" + eid in old:
            sets["sim_" + eid] = old["sim_" + eid]
        V = json.load(open(os.path.join(VEHICLES, k + ".json")))["engine"]
        kinds[k] = {"recorded": spec["recorded"], "simulated": "sim_" + eid if "sim_" + eid in sets else "",
                    "cylinders": spec.get("cylinders", V["cylinders"]), "idle_rpm": V["idleRpm"], "max_rpm": V["maxRpm"],
                    "pitch": spec["pitch"], "sub": spec["sub"], "sub_hz": spec["sub_hz"],
                    **{key: spec[key] for key in ("body_hz", "body_db", "gain_db", "rev_db", "rev_pitch") if key in spec}}
    for k, spec in BIKES.items():
        eid = spec["simulated"]
        if a.pack and os.path.isdir(os.path.join(a.pack, eid)):
            sets["sim_" + eid] = sim_set(eid, a.pack, write, report)
        elif "sim_" + eid in old:
            sets["sim_" + eid] = old["sim_" + eid]
        kinds[k] = bike_kind(k, spec, sets)
    plan = {"_about": "The engine voice (Tools/sound/make_voice.py, Sim/TruckSound/EngineVoice): each kind's recorded family "
                      "(the person's own idle takes, fired firing by firing at the model's revs) and its Engine Simulator "
                      "render (steady loops by revs and load). Made live from the engine model: nothing here plays by itself.",
            "kinds": kinds, "sets": sets}
    if write:
        with open(os.path.join(OUT, "voice.json"), "w") as f:
            json.dump(plan, f, indent=1)
            f.write("\n")
    print("\n".join(report))
    print("voice.json: %d kinds, %d sets%s" % (len(kinds), len(sets), "" if write else " (report only)"))


if __name__ == "__main__":
    main()
