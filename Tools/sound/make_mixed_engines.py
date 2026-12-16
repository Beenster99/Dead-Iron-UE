#!/usr/bin/env python3
"""Every truck's engine from the person's OWN MIXES (engine plan, 14 Dec 2026), for Sim/TruckSound/RecordedEngine.

The person trimmed and shaped every recording in the Engine clip mixer and saved each sound by name (render them first:
Tools/sound/render_mixed_clips.py -> build/sound_mixed/<id>.wav). Then (14 Dec 15:19): "there will be missing
data for high revving or for sustained revving at certain rpm but you will have to blend in to fill these gaps. please
remember the rules we talked about for increasing amplitude." So each engine FAMILY becomes a set:

  <set>_idle        their idle loop as they mixed it (its seam is theirs)
  <set>_rev1        their rev loop as they mixed it, at the revs measured through it
  <set>_rev2, _rev3 MADE from their rev loop to fill the gap to the top: played faster (rhythm and pitch rise
                    together), brighter as it goes (+2.5 and +5 dB over 2 kHz), and louder (the person's own way of
                    filling missing revs, 14 Dec 07:27: "take a slice, increase the rate/rhythm, bring up the tone
                    gently and the amplitude"); the top one with a touch of grit (07:16: "some distortion at its
                    loudest ... adds to the immersion")
  loudness          idle at IDLE_DB, rev1 +5 dB, rev2 +9, rev3 +13: the rule, louder with the revs, well over 6 dB
  <set>_crank_<s>   the starter turning over at five speeds, from the cranking in their starts and failed starts
  <set>_catch_*     only the moment it fires (FIRES), from their starts (cold = their cold start where there is one),
                    fading into the idle: none of the recording's own revs after it (15 Dec)
  <set>_stop/_stall run down from their idle

    python3 Tools/sound/render_mixed_clips.py && python3 Tools/sound/make_mixed_engines.py
    python3 Tools/sound/make_mixed_engines.py --report     measure, change nothing
It rewrites the sets it makes in Data/Sounds/Engines/engines.json and the kinds that use them (see KINDS); the old
lr101/scout sets stay as they are.
"""
import json
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import engine_extract as E  # noqa: E402
import make_recorded_engines as RE  # noqa: E402  (crank_loops, run_down, fade, loud, at_level, fast_idle, warp, catch_level)
import make_elevenlabs as M  # noqa: E402

R = 48000
MIX = os.path.join(RE.ROOT, "build", "sound_mixed")
IDLE_DB = RE.IDLE_DB
STEPS = [(1.0, 5.0, 0.0, 0.0), (1.3, 9.0, 2.5, 0.0), (1.65, 13.0, 4.0, 0.0)]   # (no grit: the person, 15:52, "too much distortion on the high revs")   # rev loops: rate, dB over idle, treble dB, grit

# Each set: the cylinders (for measuring revs), the person's sounds it is made from (Mixed/<id>.wav), and their idle's
# revs as the engine runs them (their mixes are slowed or not: measured on the mix itself).
SETS = {
    "diesel4": dict(cyl=4, idle="diesel-4cyl-idle", rev="diesel-4cyl-rev-range",
                    starts=[("warm", "diesel-4cyl-startup")], fails=["diesel-4cyl-startup-fail", "diesel-4cyl-startup-fail2"]),
    "diesel6": dict(cyl=6, idle="diesel-6cyl-idle", rev="diesel-6cyl-rev-range",
                    starts=[("hot", "diesel-6cyl-startup"), ("warm", "diesel-6cyl-startup2")], fails=[],
                    borrow_fails=["diesel-8cyl-start-fail", "diesel-8cyl-start-fail2"]),
    "diesel8": dict(cyl=8, idle="diesel-8cyl-idle", rev="diesel-8cyl-revs",
                    starts=[("cold", "diesel-8cyl-cold-start2"), ("warm", "diesel-8cyl-cold-start")],
                    fails=["diesel-8cyl-start-fail", "diesel-8cyl-start-fail2"]),
    "petrol4": dict(cyl=4, idle="petrol-4cyl-idle", rev="petrol-4cyl-revs",
                    starts=[], fails=[], turn="petrol-4cyl-startup",
                    catch_from=("incoming/Petrol 4 cylinder/4 cyl startup.wav", 4.883), tight=8),
    "petrolv8": dict(cyl=8, idle="petrol-v8-idle", rev="petrol-v8-revs",
                     starts=[("cold", "petrol-v8-cold-startup2"), ("warm", "petrol-v8-cold-startup"), ("hot", "petrol-v8-startup")], fails=[],
                    turn="petrol-4cyl-startup"),
    "lr101v8": dict(cyl=8, idle="lr101-idle", rev="petrol-v8-revs",
                    starts=[("cold", "petrol-v8-cold-startup2"), ("warm", "petrol-v8-cold-startup"), ("hot", "petrol-v8-startup")], fails=[],
                    turn="petrol-4cyl-startup"),
}

# Kind -> set, how deep (pitch at its idle), how much octave-down body under it (the person shaped the bass themselves,
# so little), starter note, gear whine over the usual (whine_db: the military trucks' diff and gearbox whine, rising
# with road speed, "behind the main engine sound": the person, 14 Dec 15:19). Bigger engines of one family deeper.
KINDS = {
    "scout": dict(set="petrol4", pitch=1.0, body=0.0, crank_pitch=1.0, seed=169),
    "gunner": dict(set="lr101v8", pitch=1.0, body=0.1, crank_pitch=1.0, seed=101, whine_db=6),
    "wayfarer": dict(set="diesel8", pitch=1.0, body=0.15, crank_pitch=1.0, seed=211, whine_db=8),
    "colossus": dict(set="diesel8", pitch=0.88, body=0.3, crank_pitch=0.9, seed=307, whine_db=8),
    "ranger": dict(set="diesel6", pitch=1.0, body=0.15, crank_pitch=1.0, seed=401, whine_db=8),
    "carrier": dict(set="diesel6", pitch=0.97, body=0.2, crank_pitch=0.97, seed=503, whine_db=8),
    "surveyor": dict(set="diesel6", pitch=0.97, body=0.2, crank_pitch=0.97, seed=601, whine_db=8),
    "drover": dict(set="diesel6", pitch=0.94, body=0.25, crank_pitch=0.95, seed=709, whine_db=8),
}


def mix(name):
    return M.read(os.path.join(MIX, name + ".wav"), R)


def revs(x, cyl):
    t, r, c, _ = E.track(x, cyl, 300, 4500)
    good = c > 0.3
    rr = r[good] if good.sum() > 3 else r
    return float(np.median(rr))


def bright(x, db):
    if db <= 0:
        return x
    from scipy.signal import lfilter
    import render_mixed_clips as RC
    b, a = RC.biquad("highshelf", 2000, db)
    return lfilter(b, a, np.tile(x, 2))[len(x):]


def made(loop, rate, treble, grit):
    """Their rev loop played faster round and round (so it stays a seamless loop), brighter, with a touch of grit."""
    # (Band-limited: the loop is periodic, so a Fourier resample is exact and adds no aliasing. Straight-line
    # interpolation at 1.65x folded its top back down as a harsh fizz: the person heard it as distortion, 15:52.)
    from scipy.signal import resample
    y = resample(loop, int(round(len(loop) / rate)))
    y = bright(y, treble)
    if grit > 0:
        k = 1 + grit * 30
        pk = np.abs(y).max() + 1e-9
        y = np.tanh(k * y / pk) / math.tanh(k) * pk
    return y


def tighten(x, amount):
    """Less room in the sound (the person, 15:52: "a little too much reverb on the scout"): a downward expander that
    lowers what lies well under the firing peaks (the room's tail between them) by up to `amount` dB, quick to open on
    each firing and slower to close, so the firings themselves are untouched."""
    a = np.abs(x)
    n = len(a)
    fast = np.empty(n)
    k_att, k_rel = 1 - math.exp(-1 / (0.0005 * R)), 1 - math.exp(-1 / (0.012 * R))
    e = 0.0
    for i in range(n):   # (envelope: about 0.5 ms up, 12 ms down)
        v = a[i]
        e += (v - e) * (k_att if v > e else k_rel)
        fast[i] = e
    w = int(0.08 * R)
    peak = np.convolve(fast, np.ones(w) / w, mode="same")   # the local firing level
    below = 20 * np.log10((fast + 1e-9) / (np.maximum(peak, 1e-9)))   # dB under it
    g_db = np.clip(below + 6, -amount, 0)                    # nothing within 6 dB of the local level is touched
    g = 10 ** (g_db / 20)
    sm = int(0.002 * R)
    g = np.convolve(g, np.ones(sm) / sm, mode="same")
    return x * g


def env_db(x, w=0.03):
    n = int(w * R)
    k = len(x) // n
    return 20 * np.log10(np.sqrt((x[:k * n].reshape(k, n) ** 2).mean(1)) + 1e-9), n


def catch_at(x):
    """When a start fires: the level jumps 6 dB over the cranking's and holds for 0.4 s. None: it never does."""
    d, n = env_db(x)
    if len(d) < 30:
        return None
    crank = np.median(d[3:int(0.8 * R / n)])
    hold = int(0.4 * R / n)
    for i in range(int(0.4 * R / n), len(d) - hold):
        if np.all(d[i:i + hold] > crank + 6):
            return i * n
    return None


# Where each of their starts FIRES (s into their mix, read off its level: the jump from the starter's turning to
# running). The person (15 Dec, 0.17.0 playtest): "as soon as the engine has caught please blend through to the idle -
# otherwise we get these ghost revs from the recording which we are not performing in the game". So a catch is only
# its firing: from just before it fires to CATCH_HOLD after, faded out over CATCH_FADE while the idle loop comes up
# under it (CatchShareOver: loops silent for its first half, full by its end). The cranking before it is the
# starter's loops' (the game plays the catch when the model catches), and the revs after it were the recording's own.
FIRES = {
    "diesel-4cyl-startup": 2.5,
    "diesel-6cyl-startup": 0.2,       # (a hot start: fires at once)
    "diesel-6cyl-startup2": 0.4,      # (its blip at 3.9 s is the ghost rev)
    "diesel-8cyl-cold-start2": 14.6,  # (14.5 s of cold cranking first)
    "diesel-8cyl-cold-start": 0.1,    # (running from its first moment)
    "petrol-v8-cold-startup2": 6.3,
    "petrol-v8-cold-startup": 3.0,
    "petrol-v8-startup": 0.2,         # (a hot start; its blip at 1.5 s is the ghost rev)
}
CATCH_LEAD, CATCH_HOLD, CATCH_FADE = 0.12, 0.55, 0.35


def catch_level(x, idle_a):
    """A catch's level: its firing as loud as the idle loop it blends into (no step up or down at the handover)."""
    body = x[int(CATCH_LEAD * R):int((CATCH_LEAD + CATCH_HOLD) * R)]
    return x * 10 ** ((idle_a - RE.loud(body)) / 20)


def only_catch(x, fires):
    """Just the firing: CATCH_LEAD before it to CATCH_HOLD + CATCH_FADE after, fading out (no recorded revs)."""
    a = max(0, int((fires - CATCH_LEAD) * R))
    y = x[a:a + int((CATCH_LEAD + CATCH_HOLD + CATCH_FADE) * R)].copy()
    b = min(len(y), int(CATCH_FADE * R))
    y[-b:] *= np.linspace(1, 0, b) ** 1.5
    return y


def make(name, spec, write, report, plan):
    cyl = spec["cyl"]
    idle = mix(spec["idle"])
    rev = mix(spec["rev"])
    idle_rpm = revs(idle, cyl)
    rev_rpm = max(revs(rev, cyl), idle_rpm * 1.2)   # (a rev loop is above the idle, whatever the reading)
    files = {}
    idle_l = RE.at_level(idle, IDLE_DB)
    idle_a = RE.loud(idle_l)
    files[name + "_idle"] = idle_l
    loops = [{"name": name + "_idle", "rpm": int(idle_rpm), "gain": 1.0, "seconds": round(len(idle_l) / R, 3), "two_heads": True}]
    for k, (rate, up, treble, grit) in enumerate(STEPS):
        y = made(rev, rate, treble, grit)
        y = RE.at_level(y, IDLE_DB + up)
        nm = "%s_rev%d" % (name, k + 1)
        files[nm] = y
        loops.append({"name": nm, "rpm": int(rev_rpm * rate), "gain": 1.0, "seconds": round(len(y) / R, 3), "two_heads": True})
        report.append("%-9s %s  %5d rpm  %+5.1f dB over idle%s" % (name, nm, rev_rpm * rate, RE.loud(y) - idle_a,
                                                                  "  (theirs)" if k == 0 else "  (made from theirs)"))
    report.insert(len(report) - 3, "%-9s idle %d rpm (their %s), rev %d rpm (their %s)" % (name, idle_rpm, spec["idle"], rev_rpm, spec["rev"]))
    # Starts: each of their starts is played whole as the catch (they trimmed them; the cranking and the catch can't be
    # told apart reliably by level or rhythm in these recordings). The starter's turning comes from their failed starts
    # (all cranking) or their own crank loop, borrowed from a family member's where an engine has none.
    turns, catches = [], []
    for when, sid in spec["starts"]:
        if sid not in FIRES:
            raise SystemExit("%s: where does start %s fire? Add it to FIRES" % (name, sid))
        catches.append((when, only_catch(mix(sid), FIRES[sid])))
    for sid in spec["fails"] + spec.get("borrow_fails", []):
        x = mix(sid)
        turns.append(x[int(0.1 * R):len(x) - int(0.2 * R)])
    for sid in [spec["turn"]] if spec.get("turn") else []:
        turns.append(mix(sid))
    if spec.get("catch_from"):   # (their crank loop's own recording, from where their loop ends: it fires there)
        src, t0 = spec["catch_from"]
        catches.append(("warm", only_catch(M.read(os.path.join(RE.SRC, src), R), t0)))
    turns = [t for t in turns if len(t) > int(0.5 * R)]
    if not turns:
        raise SystemExit(name + ": no cranking found in its starts")
    have = {w for w, _ in catches}
    base = [x for w, x in catches if w == "warm"] or [x for _, x in catches]
    if base:
        if "hot" not in have:
            catches.append(("hot", RE.warp(base[0], 1.04)))
        if "cold" not in have:
            catches.append(("cold", RE.fast_idle(base[0], 0.09, 1.8)))
    cr = RE.crank_loops(turns, 1.0)
    cranks = []
    for s in RE.SPEEDS:
        y = cr[s] * 10 ** ((M.whole(idle_l) - 5 - 3 * (1.05 - s) / 0.6 - M.whole(cr[s])) / 20)
        nm = "%s_crank_%03d" % (name, int(round(s * 100)))
        files[nm] = y
        cranks.append({"name": nm, "speed": s, "seconds": round(len(y) / R, 3)})
    cat = []
    for when, x in catches:
        y = RE.fade(catch_level(x, idle_a), out=0.02)   # (only_catch has faded its end)
        if np.abs(y).max() > 0.95:   # (scaled, never limited)
            y = y * 0.95 / np.abs(y).max()
        nm = "%s_catch_%s" % (name, when)
        files[nm] = y
        cat.append({"name": nm, "when": when, "seconds": round(len(y) / R, 3)})
    files[name + "_stop"] = RE.run_down(np.tile(idle_l, 4), 1.6, 0.3)
    files[name + "_stall"] = RE.run_down(np.tile(idle_l, 4), 0.9, 0.45)
    report.append("%-9s %d crank turns, catches %s" % (name, len(turns), ", ".join(w for w, _ in catches)))
    # Clean all through (the person, 15:52: too much distortion at the top): where the loudest loop would peak over
    # -0.5 dBFS the whole set comes down together, so the rise with the revs stays as it is.
    top = max(np.abs(files[l["name"]]).max() for l in loops)
    if top > 0.95:
        for nm in files:
            files[nm] = files[nm] * 0.95 / top
        report.append("%-9s whole set down %.1f dB to keep its top clean" % (name, 20 * math.log10(top / 0.95)))
    if spec.get("tight"):
        for nm in files:
            files[nm] = tighten(files[nm], spec["tight"])
    if write:
        for nm, y in files.items():
            M.write(os.path.join(RE.OUT, nm + ".wav"), np.clip(y, -1, 1), R)
    plan[name] = {"idle_rpm": int(idle_rpm), "top_rpm": loops[-1]["rpm"], "loops": loops, "cranks": cranks, "catches": cat,
                  "shots": {"stop": name + "_stop", "stall": name + "_stall"}, "wander_from": int(rev_rpm), "wander_depth": 0.004,
                  "from": "the person's own mixes (Tools/sound/clipmix/saved_clips.json): " + ", ".join(
                      [spec["idle"], spec["rev"]] + [s for _, s in spec["starts"]] + spec["fails"])}


def main():
    write = "--report" not in sys.argv
    report, sets = [], {}
    for name, spec in SETS.items():
        make(name, spec, write, report, sets)
    print("\n".join(report))
    if not write:
        return
    j = json.load(open(RE.PLAN))
    j["sets"].update(sets)
    for k, v in KINDS.items():
        old = j["kinds"].get(k, {})
        j["kinds"][k] = dict(v)   # (the grain banks are left out: the person's mixes play as loops)
        for keep in ("tap", "knock"):
            if keep in old:
                j["kinds"][k][keep] = old[keep]
    with open(RE.PLAN, "w") as f:
        json.dump(j, f, indent=1)
        f.write("\n")
    print("engines.json: sets", ", ".join(sets), "| kinds", ", ".join(KINDS))


if __name__ == "__main__":
    main()
