"""Every truck's engine from the person's OWN recordings (11 Dec 2026), for Fix/DIEngineAudio (Sim/TruckSound/RecordedEngine).

The person recorded a Land Rover 101 (V8 petrol: Tools/sound/recordings/lr101) and their own Scout (four-cylinder diesel:
Tools/sound/recordings/scout) themselves, and said (11 Dec 16:45): "many of these starting sounds could be used across the
board now for all vehicles - the battery phase through to catch can continue to have more variations to keep each vehicle
sounding different. Then the general rule of thumb is that higher revs equals higher amplitude of sound, deeper notes for
larger engines and tapping and knocking which sits 'behind' the engine noise."

So this makes two SETS of engine sounds, one per recorded engine, and every kind of truck plays one of them
(Data/Sounds/Engines/engines.json "kinds": the set, how deep it sounds, how much low note under it):

  <set>_idle               the WHOLE idle recording, looped at its best seam (a short loop of a real recording is heard
                           repeating: the person heard it on the Scout); played two-headed in the game
  <set>_rev1..3            steady loops at higher revs, built from slices of the real revving recording measured to be at
                           those revs (each slice nudged to the exact speed, EQ'd to the idle's own tone, getting a little
                           brighter up the revs), and each LOUDER than the one below: about 10 dB (A-weighted) from idle to
                           the top, as the real revving clip does
  <set>_crank_<speed>      the starter turning the engine over at five speeds (45 % .. 105 % of a healthy crank), each a
                           loop made by repeating the real starter-turn with small random changes. Slower is mostly a
                           time-stretch (only a quarter of the change goes into pitch: the person found a rising note too
                           obvious) and a little quieter: a weak battery's labouring crank. The game picks the speeds by
                           the engine model's own cranking revs, so a flat battery, a cold morning or a worn starter is
                           heard as the model makes it
  <set>_catch_hot/_warm/_cold   the moment it fires and settles, from the recorded starts (Startup 1 and 2 only, the person:
                           not Startup 3); the cold one runs a fast idle easing down. The game picks by coolant temperature.
  <set>_stop, <set>_stall  the engine running down from its idle (shut off), and quicker (stalled)

and two shared layers kept well behind the engine (ElevenLabs takes, the sound board's):
  mech_knock, mech_tap     a diesel's injector knock and the valve gear's tapping, pitched 0.78 and de-rattled as the
                           person asked on the board; the game plays them about 16 and 20 dB under the engine

    python3 Tools/sound/make_recorded_engines.py            remake every file and engines.json
    python3 Tools/sound/make_recorded_engines.py --report   measure what is there (revs, levels) and change nothing
Needs ffmpeg. Deterministic (seeded). The mech layers need the board's raw takes (--raw DIR, default the project's
soundscape/board/raw); without them the files already there are kept.
"""
import json
import os
import subprocess
import sys

import numpy as np
from numpy.fft import irfft, rfft

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
import make_elevenlabs as M  # noqa: E402  (read, write, seam_loop, whole)

R = 48000
SRC = os.path.join(HERE, "recordings")
OUT = os.path.join(ROOT, "Data", "Sounds", "Engines")
PLAN = os.path.join(OUT, "engines.json")
RAW = "/mnt/project-files/soundscape/board/raw"
SPEEDS = [0.45, 0.6, 0.75, 0.9, 1.05]   # crank speeds baked, of a healthy crank
CRANK_RPM = 165                          # a healthy crank in the engine model (Sim/Vehicle/Engine: 155-175 on every kind)
IDLE_DB = -30.0                          # the idle loops' level (loud(): the V8's idle about -21 dBFS RMS, the old loops' -20.5); the revs rise from here
REV_DB = 10.0                            # idle -> top rev loop
rng = np.random.default_rng(1980)


# ---- measuring --------------------------------------------------------------------------------------------------
def a_weight(f):
    f2 = f * f
    ra = (12194 ** 2 * f2 ** 2) / ((f2 + 20.6 ** 2) * np.sqrt((f2 + 107.7 ** 2) * (f2 + 737.9 ** 2)) * (f2 + 12194 ** 2))
    return ra ** 2 * 10 ** (2.0 / 10)


def aw(s):
    """A-weighted level, dB (how loud it sounds, not how much bass it has)."""
    X = np.abs(rfft(s)) ** 2
    f = np.fft.rfftfreq(len(s), 1 / R)
    return 10 * np.log10((X * a_weight(f)).sum() / len(s) ** 2 + 1e-20)


def f0_hps(s):
    """The firing rate (Hz) by harmonic product: steady on the V8."""
    X = np.abs(rfft(s * np.hanning(len(s)), n=R)) ** 2
    f = np.fft.rfftfreq(R, 1 / R)
    N = len(X)
    h = np.log(X + 1e-12).copy()
    for k in (2, 3, 4):
        h[:N // k] += np.log(X[::k][:N // k] + 1e-12)
    m = (f > 40) & (f < 220)
    return float(f[m][np.argmax(h[m])])


def env_rate(s):
    """The firing rate (Hz) from the envelope's autocorrelation, and how sure (0..1): steadier on the four-cylinder."""
    k = R // 400
    e = np.convolve(np.abs(s), np.ones(k) / k, "same")[::k]
    e = e - e.mean()
    ac = irfft(np.abs(rfft(e, n=2 * len(e))) ** 2)[:len(e)]
    ac /= ac[0] + 1e-12
    lo, hi = 400 // 80, 400 // 8
    i = lo + int(np.argmax(ac[lo:hi]))
    return 400.0 / i, float(ac[i])


def firing_rpm4(x):
    """A four-cylinder's revs from its firing (Hz x 30): the strongest comb of harmonics between 15 and 75 Hz."""
    N = R * 4
    X = np.abs(rfft(x * np.hanning(len(x)), n=N))
    fr = np.fft.rfftfreq(N, 1 / R)
    best = (-1e9, 0)
    for c in np.arange(15, 75, 0.25):
        on = (np.arange(1, 7) * c / fr[1]).astype(int)
        off = (np.arange(1, 7) * c / fr[1] + c / 2 / fr[1]).astype(int)
        sc = np.mean(np.log(X[on] + 1e-9)) - np.mean(np.log(X[off] + 1e-9))
        if sc > best[0]:
            best = (sc, c)
    return best[1] * 30


BANDS = 60 * 2 ** (np.arange(0, 28) / 3)


def bandcurve(x):
    X = np.abs(rfft(x * np.hanning(len(x)))) ** 2
    f = np.fft.rfftfreq(len(x), 1 / R)
    v = []
    for fc in BANDS:
        m = (f >= fc / 2 ** (1 / 6)) & (f < fc * 2 ** (1 / 6))
        v.append(10 * np.log10((X[m].mean() if m.any() else X[np.argmin(abs(f - fc))]) + 1e-20))
    v = np.array(v)
    return v - v.mean()


def eq_to(seg, target):
    g = np.clip(target - bandcurve(seg), -10, 10)
    g[BANDS > 8000] = 0   # (the LR101's idle take has a faint 15 kHz whine: never copied onto the revs)
    g = np.convolve(g, [0.25, 0.5, 0.25], "same")
    f = np.fft.rfftfreq(len(seg), 1 / R)
    return irfft(rfft(seg) * 10 ** (np.interp(np.log2(np.maximum(f, 1)), np.log2(BANDS), g) / 20), n=len(seg))


# ---- shaping ----------------------------------------------------------------------------------------------------
def ff(x, filt):
    w = "/tmp/_rec_eng.wav"
    M.write(w, np.clip(x, -1, 1), R)
    pcm = subprocess.run(["ffmpeg", "-loglevel", "error", "-i", w, "-af", filt, "-ac", "1", "-ar", str(R), "-f", "s16le", "-"],
                         capture_output=True, check=True).stdout
    return np.frombuffer(pcm, dtype=np.int16).astype(np.float64) / 32768.0


def slow_keep_pitch(x, r):
    """Played at speed r with only a quarter of the change in pitch (the rest a time-stretch)."""
    p = 1 - 0.25 * (1 - r)
    t = r / p
    filt = "asetrate=%d,aresample=%d" % (int(R * p), R)
    while t < 0.5:   # (atempo takes 0.5..2 a stage)
        filt += ",atempo=0.5"
        t /= 0.5
    return ff(x, filt + ",atempo=%.4f" % t)


def warp(x, rate):
    """Variable-speed playback (speed and pitch together). rate: a number, or one per output sample."""
    if np.isscalar(rate):
        idx = np.arange(0, len(x) - 1, rate)
    else:
        ph = np.cumsum(rate)
        idx = ph[ph < len(x) - 1]
    return np.interp(idx, np.arange(len(x)), x)


def join(a, b, xf=0.025):
    n = min(int(xf * R), len(a), len(b))
    t = np.linspace(0, 1, n)
    return np.concatenate([a[:-n], a[-n:] * np.cos(t * np.pi / 2) + b[:n] * np.sin(t * np.pi / 2), b[n:]])


def fade(x, inn=0.008, out=0.3):
    x = x.copy()
    a, b = int(inn * R), min(len(x), int(out * R))
    x[:a] *= np.linspace(0, 1, a)
    x[-b:] *= np.linspace(1, 0, b) ** 1.5
    return x


def circular(x, xf=0.12):
    """A loop of x: its last xf seconds crossfaded into its start, so it plays round without a seam."""
    n = int(xf * R)
    t = np.linspace(0, 1, n)
    y = x[:-n].copy()
    y[:n] = x[-n:] * np.cos(t * np.pi / 2) + y[:n] * np.sin(t * np.pi / 2)
    return y


def loud(x):
    """How loud, for levelling: halfway between the plain RMS and the A-weighted level. A-weighting alone leaves a bassy
    V8 far louder on headphones than a thinner four-cylinder at the same reading; plain RMS the other way round."""
    return 0.5 * (M.whole(x) + aw(x))


def at_level(x, db):
    return x * 10 ** ((db - loud(x)) / 20)


def peak_ok(x, name):
    pk = np.abs(x).max()
    if pk > 0.98:
        print("  %s peaks at %.2f: limited" % (name, pk))
        x = np.tanh(x / pk * 1.6) / np.tanh(1.6) * 0.98
    return x


# ---- the parts of a set -----------------------------------------------------------------------------------------
def rev_loop(slices, target, idle_curve, u, measure=None, secs=6.0, grain=0.24, own=False):
    """A steady loop at `target` rpm from (signal, rpm) slices: each nudged to the exact speed, EQ'd to the idle's tone
    (up to +4 dB over 1 kHz at the top) or, own=True, to a blend going from the idle's tone at idle to the real revving's
    own tone at the top, overlap-added in random order with Hann windows half overlapped."""
    n = int(grain * R)
    hop = n // 2
    total = int(secs * R) + n
    out = np.zeros(total + n)
    win = np.hanning(n)
    target_curve = idle_curve + 4 * u * np.clip(np.log2(BANDS / 1000), 0, 1)
    if own:
        # (Measured 11 Dec against the person's real LR101 revving at 1,900 rpm: EQ'd to the idle's tone, the top loop
        # came out 8-12 dB short at 400-600 Hz. The revving's own tone at the top, the idle's at idle.)
        mine = np.mean([bandcurve(s[:n]) for s, _ in slices if len(s) >= n], axis=0)
        target_curve = (1 - u) * idle_curve + u * mine
    ready = []
    for s, r in slices:
        seg = warp(s, r / target)
        if len(seg) < n:
            continue
        # (Measured again once nudged: a slice whose firing isn't at the target within 6 % is a slip of the first
        # measure, a gear-change gap or a blip, and would blur the loop's note.)
        if measure is not None and abs(measure(seg[:n]) - target) / target > 0.06:
            continue
        ready.append(eq_to(seg[:n], target_curve))
    if len(ready) < 4:
        raise SystemExit("only %d slices near %d rpm" % (len(ready), target))
    print("  %d rpm: %d of %d slices at it" % (target, len(ready), len(slices)))
    pos = 0
    last = -1
    while pos < total:
        k = int(rng.integers(len(ready)))
        if k == last and len(ready) > 1:
            k = (k + 1) % len(ready)
        last = k
        g = ready[k] / (np.sqrt(np.mean(ready[k] ** 2)) + 1e-9)
        out[pos:pos + n] += g * win
        pos += hop
    return circular(out[n:total], 0.12)


def crank_loops(turns, base_speed, secs=4.0):
    """The starter turning it over at each of SPEEDS: the recorded turn(s) repeated, each repeat +-3 % speed and +-1 dB,
    played slower with the pitch mostly kept, quieter as it labours."""
    out = {}
    for s in SPEEDS:
        r = s / base_speed
        y = np.zeros(0)
        while len(y) < int((secs + 0.2) * R):
            t = turns[int(rng.integers(len(turns)))]
            piece = slow_keep_pitch(t, r * (1 + rng.uniform(-0.03, 0.03))) * 10 ** (rng.uniform(-1, 1) / 20)
            y = piece if not len(y) else join(y, piece)
        y = circular(y[:int((secs + 0.2) * R)], 0.08)
        out[s] = y
    return out


def fast_idle(run, extra, secs):
    """A cold engine's fast idle easing down: its speed a little high at first, settling."""
    n = len(run)
    r = np.ones(n)
    k = min(n, int(secs * R))
    r[:k] = 1 + extra * np.linspace(1, 0, k) ** 1.5
    return warp(run, r)


def run_down(idle, secs, to):
    seg = idle[int(1.0 * R):int((1.0 + secs * 1.6) * R)]
    y = warp(seg, np.linspace(1.0, to, int(secs * R)))
    y = y * np.linspace(1, 0, len(y)) ** 1.6
    return fade(y, 0.005, 0.05)


def catch_level(x, idle_a):
    """A catch's level: its last half second as loud as the idle loop, so the loops take over under it unheard."""
    tail = x[-int(0.8 * R):-int(0.3 * R)]
    return x * 10 ** ((idle_a - loud(tail)) / 20)


def make_set(name, idle, idle_rpm, slices, targets, turns, base_speed, catches, write, report, measure=None, own=False):
    files, plan = {}, {"idle_rpm": int(idle_rpm), "loops": [], "cranks": [], "catches": []}
    idle_loop, _ = M.seam_loop(idle[int(0.3 * R):-int(0.3 * R)], R)
    idle_loop = at_level(idle_loop, IDLE_DB)
    idle_a = loud(idle_loop)
    files[name + "_idle"] = idle_loop
    plan["loops"].append({"name": name + "_idle", "rpm": int(idle_rpm), "gain": 1.0, "seconds": round(len(idle_loop) / R, 3), "two_heads": True})
    idle_curve = np.mean([bandcurve(idle_loop[i:i + int(0.24 * R)]) for i in range(0, len(idle_loop) - int(0.24 * R), int(0.12 * R))], axis=0)
    top = targets[-1]
    for i, t in enumerate(targets):
        near = [(s, r) for s, r in slices if abs(r - t) / t < 0.1]
        u = np.log(t / idle_rpm) / np.log(top / idle_rpm)
        y = rev_loop(near, t, idle_curve, u, measure, own=own)
        y = peak_ok(at_level(y, IDLE_DB + REV_DB * u), "%s_rev%d" % (name, i + 1))
        files["%s_rev%d" % (name, i + 1)] = y
        plan["loops"].append({"name": "%s_rev%d" % (name, i + 1), "rpm": int(t), "gain": 1.0, "seconds": round(len(y) / R, 3), "two_heads": True,
                              })
        report.append("%s_rev%d  %4d rpm  %2d slices  %+.1f dB over idle" % (name, i + 1, t, len(near), loud(y) - idle_a))
    plan["top_rpm"] = int(top)
    cr = crank_loops(turns, base_speed)
    for s in SPEEDS:
        # (A starter is loud: in the person's Startup 2 the turn is 3-5 dB under the running engine, by plain RMS; the
        # person found a crank 15 dB under "very quiet". 5 dB under the idle loop healthy, 3 more as it labours.)
        y = cr[s] * 10 ** ((M.whole(idle_loop) - 5 - 3 * (1.05 - s) / 0.6 - M.whole(cr[s])) / 20)
        nm = "%s_crank_%03d" % (name, int(round(s * 100)))
        files[nm] = y
        plan["cranks"].append({"name": nm, "speed": s, "seconds": round(len(y) / R, 3)})
    for when, x in catches:
        y = peak_ok(fade(catch_level(x, idle_a)), name + "_catch_" + when)
        nm = "%s_catch_%s" % (name, when)
        files[nm] = y
        plan["catches"].append({"name": nm, "when": when, "seconds": round(len(y) / R, 3)})
    files[name + "_stop"] = run_down(idle_loop, 1.6, 0.3)
    files[name + "_stall"] = run_down(idle_loop, 0.9, 0.45)
    plan["shots"] = {"stop": name + "_stop", "stall": name + "_stall"}
    if write:
        for nm, y in files.items():
            M.write(os.path.join(OUT, nm + ".wav"), np.clip(y, -1, 1), R)
    return plan


def lr101(write, report):
    d = os.path.join(SRC, "lr101")
    idle = M.read(os.path.join(d, "LR101_Idle.wav"), R)
    rv = M.read(os.path.join(d, "LR101_Revving.wav"), R)[:int(9.4 * R)]
    s1 = M.read(os.path.join(d, "LR101_Startup1.m4a"), R)
    s2 = M.read(os.path.join(d, "LR101_Startup2.m4a"), R)
    win, hop = int(0.24 * R), int(0.1 * R)
    idle_rpm = float(np.median([f0_hps(idle[i:i + win]) * 15 for i in range(R, len(idle) - win, R // 2)]))   # V8: Hz x 15
    fr = [(i, f0_hps(rv[i:i + win]) * 15) for i in range(0, len(rv) - win, hop)]
    slices = []
    for j in range(1, len(fr) - 1):   # (a slice whose neighbours agree: not a measuring slip an octave out)
        i, r = fr[j]
        if (abs(fr[j - 1][1] - r) / r < 0.08 or abs(fr[j + 1][1] - r) / r < 0.08) and r < 2200:
            slices.append((rv[i:i + int(0.3 * R)], r))
    run2 = s2[int(0.62 * R):]                       # Startup 2 from the end of its starter-turn: it fires
    catches = [("hot", s1[int(0.12 * R):]),          # Startup 1 fires at once
               ("warm", run2),
               ("cold", fast_idle(run2, 0.09, 1.8))]
    turn = s2[int(0.30 * R):int(0.62 * R)]          # the sharp starter-and-turn the person picked (16:37)
    return make_set("lr101", idle, idle_rpm, slices, [1060, 1580, 1880], [turn], 1.0, catches, write, report,
                    lambda x: f0_hps(x) * 15, own=True)


def scout(write, report):
    d = os.path.join(SRC, "scout")
    idle = M.read(os.path.join(d, "Scout_Idle2.m4a"), R)
    rv = M.read(os.path.join(d, "Scout_revving.m4a"), R)[:int(10.0 * R)]
    fi = M.read(os.path.join(d, "Scout_Fast_Idle.m4a"), R)
    st2 = M.read(os.path.join(d, "Scout_start2.m4a"), R)
    cold = M.read(os.path.join(d, "Scout_Cold_Startup1_v2.wav"), R)
    win, hop = int(0.4 * R), int(0.1 * R)
    rates = [env_rate(idle[i:i + win])[0] for i in range(int(0.3 * R), len(idle) - win, int(0.2 * R))]
    hz = float(np.median(rates))
    hz = 23.0 if hz < 18 else hz   # (the envelope can lock on half the rate)
    idle_rpm = hz * 30             # four-cylinder: Hz x 30
    slices = []
    w3 = int(0.3 * R)
    for x in (rv, fi):
        fr = [(i, firing_rpm4(x[i:i + w3])) for i in range(0, len(x) - w3, hop)]
        for j in range(1, len(fr) - 1):
            i, r = fr[j]
            if (abs(fr[j - 1][1] - r) / r < 0.08 or abs(fr[j + 1][1] - r) / r < 0.08) and r >= idle_rpm * 1.2:
                slices.append((x[i:i + w3], r))
    norm = st2[int(4.40 * R):int(7.6 * R)]           # start 2: cranks 0.1-4.4 s, fires at 4.4 s
    catches = [("hot", warp(norm, 1.05)),
               ("warm", norm),
               ("cold", cold[int(11.3 * R):int(14.9 * R)])]   # the cold start's own catch: slow, uneven, settling
    turns = [st2[int(0.30 * R):int(4.30 * R)]]       # four seconds of its own steady crank
    return make_set("scout", idle, idle_rpm, slices, [1020, 1420, 1760], turns, 0.9, catches, write, report,
                    lambda x: firing_rpm4(x))


def mech(write, report, raw):
    """The sound board's ElevenLabs knock and tap (prompts in MECH), pitched 0.78, darkened and de-rattled (10 Dec)."""
    eq = ("bass=g=5:f=150,equalizer=f=1200:t=q:w=1:g=-4,treble=g=-8:f=2500,lowpass=f=5000,"
          "equalizer=f=2200:t=o:w=1.5:g=-6,equalizer=f=4500:t=o:w=1.5:g=-5")
    for nm, src in (("mech_knock", "knock_diesel_t1.mp3"), ("mech_tap", "tap_valve_t1.mp3")):
        p = os.path.join(raw, src)
        if not os.path.exists(p):
            report.append("%s: no raw take at %s, kept" % (nm, p))
            continue
        x = M.read(p, R)
        y = ff(np.concatenate([x, x]), "asetrate=%d,aresample=%d,%s" % (int(R * 0.78), R, eq))
        n = int(len(x) / 0.78)
        loop, _ = M.seam_loop(y[n // 2:n // 2 + n], R)
        loop = at_level(loop, IDLE_DB)
        if write:
            M.write(os.path.join(OUT, nm + ".wav"), np.clip(loop, -1, 1), R)
        report.append("%s %.1f s" % (nm, len(loop) / R))


# The ElevenLabs prompts of the two shared layers (the sound board, 10 Dec 2026; credits in Data/Sounds/Engines/CREDITS.md).
MECH = {
    "mech_knock": "Close-mic recording of the hard metallic injector knock and clatter of a big old diesel engine at a steady idle, the nailing sound only, steady rhythm, close microphone, dry, no reverb, no music, no voices",
    "mech_tap": "Close-mic recording of the steady rhythmic ticking and tapping of the valve rockers and tappets on top of an old idling engine, rocker cover off, light metallic ticks only, close microphone, dry, no reverb, no music, no voices",
}

# Every kind: which set, how deep (the rate at its idle: bigger engines lower, slower), and how much of the low note (the
# loops again an octave down under a low-pass) is under it. By size: the person, "deeper notes for larger engines".
# crank_pitch: its starter's note (a heavy starter on a big engine turns lower). Each kind gets its own seed, so its starts
# vary its own way.
KINDS = {
    # (11 Dec 22:28, the person: "all the vehicles (except the scout) now sound like petrol V8s. Can you not base the
    # trucks on a variant of the scout? It's a diesel so it's more appropriate". Every diesel truck now plays the Scout's
    # diesel, deeper the bigger it is (no lower than 0.75: below that a four-cylinder's firing slows to a thump) with more
    # low note under it; only the Gunner, a real LR101, keeps the V8.)
    # (14 Dec 2026, engine plan) "grains": her running engine as engine cycles cut from a recording of her own family
    # (same cylinder count: Tools/sound/engine_extract.py --bank, Docs/EngineSound.md); grain_idle its idle rpm.
    # (14 Dec) the diesels from the person's Dead Iron Sounds recordings by cylinder count: 6-cyl (Ranger, Carrier,
    # Surveyor, Drover, Thane) and 8-cyl (Wayfarer, Colossus); grain_pitch a little deeper for the bigger of a family.
    "scout":    {"set": "scout", "pitch": 1.00, "body": 0.30, "crank_pitch": 1.00, "grains": "scout", "grain_idle": 666},
    "wayfarer": {"set": "scout", "pitch": 0.95, "body": 0.34, "crank_pitch": 0.98, "grains": "diesel8", "grain_idle": 650, "grain_pitch": 1.00},
    "gunner":   {"set": "lr101", "pitch": 1.00, "body": 0.30, "crank_pitch": 1.00, "grains": "lr101", "grain_idle": 825},
    "ranger":   {"set": "scout", "pitch": 0.90, "body": 0.42, "crank_pitch": 0.95, "grains": "diesel6", "grain_idle": 610, "grain_pitch": 1.00},
    "carrier":  {"set": "scout", "pitch": 0.86, "body": 0.50, "crank_pitch": 0.92, "grains": "diesel6", "grain_idle": 610, "grain_pitch": 0.95},
    "surveyor": {"set": "scout", "pitch": 0.86, "body": 0.50, "crank_pitch": 0.92, "grains": "diesel6", "grain_idle": 610, "grain_pitch": 0.95},
    "drover":   {"set": "scout", "pitch": 0.82, "body": 0.56, "crank_pitch": 0.88, "grains": "diesel6", "grain_idle": 610, "grain_pitch": 0.92},
    "colossus": {"set": "scout", "pitch": 0.78, "body": 0.62, "crank_pitch": 0.86, "grains": "diesel8", "grain_idle": 650, "grain_pitch": 0.85},
    "thane":    {"set": "scout", "pitch": 0.75, "body": 0.70, "crank_pitch": 0.84, "grains": "diesel6", "grain_idle": 610, "grain_pitch": 0.88},
}


def main():
    write = "--report" not in sys.argv
    raw = sys.argv[sys.argv.index("--raw") + 1] if "--raw" in sys.argv else RAW
    report = []
    sets = {"lr101": lr101(write, report), "scout": scout(write, report)}
    mech(write, report, raw)
    for i, k in enumerate(sorted(KINDS)):
        KINDS[k]["seed"] = 101 + 17 * i
    plan = {
        "_about": "Every truck's engine from the person's own recordings (Tools/sound/make_recorded_engines.py, Sim/TruckSound/RecordedEngine, Fix/DIEngineAudio). Loops: rpm each was measured at; louder up the revs (baked). Cranks: speed of a healthy crank (crank_rpm in the engine model). Catches by coolant: hot, warm, cold.",
        "crank_rpm": CRANK_RPM,
        "mech": {"knock": {"name": "mech_knock", "db": -16}, "tap": {"name": "mech_tap", "db": -20}},
        "sets": sets,
        "kinds": KINDS,
    }
    for n, s in sets.items():
        s["wander_from"] = 1300
        s["wander_depth"] = 0.004
    if write:
        with open(PLAN, "w") as f:
            json.dump(plan, f, indent=1)
            f.write("\n")
    for line in report:
        print(line)
    for n, s in sets.items():
        print("%s: idle %d rpm, loops %s" % (n, s["idle_rpm"], [l["rpm"] for l in s["loops"]]))


if __name__ == "__main__":
    main()
