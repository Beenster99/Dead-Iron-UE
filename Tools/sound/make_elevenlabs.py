"""Every sound in the game from ElevenLabs (the person, 10 Dec 2026: "i wanted ALL sounds to be from eleven labs now,
the old sounds can all be removed"). This makes every sound that was still Dead Iron's original recording, a computed
file (the telephone, the torque wrench's beep, the jack and drop sounds made from Dead Iron's), the menus' clicks, or
the computed voices' replacements (her fan, idle rattle and injectors, the solenoid, a stall, the cooling ticks, the
tyres' lugs and stones, the rumble up her frame, the air past her, her body's knocks and clanks, a roller door's and
the ping's thumps, the shed radio's tuning hiss), all from the prompts below.

    python3 Tools/sound/make_elevenlabs.py --fetch RAW [names...]   fetch takes into RAW (needs the API; prints credits)
    python3 Tools/sound/make_elevenlabs.py RAW [names...]           cut, loop and level RAW's takes into Data

Each entry: its name, where its files go, the prompt, how long a take is, how many takes, and how it is cut:
  one     a single sound from its first onset, kept KEEP s (or the take's length), faded out
  slice   takes holding several separate hits, sliced at their onsets into COUNT files
  loop    a seamless loop (the best-matching seam, crossfaded)
  engine  a loop from the steadiest stretch of firing (Docs/Sound.md: a healthy engine idles solid)
Levels: a file that replaces an old one is set to the old one's loudness (Tools/sound/elevenlabs_levels.json, measured
from the old files before they were replaced: the game's mix holds); a new file to LEVEL dBFS (its loudest 50 ms for a
one-off, its whole length for a loop). Every file under Data/Sounds and Data/UI/Sounds is listed in
Data/Sounds/ELEVENLABS.md and checked by Tools/sound/check_sounds_elevenlabs.py.
"""
import json
import os
import subprocess
import sys
import time
import wave
from concurrent.futures import ThreadPoolExecutor

import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
LEVELS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "elevenlabs_levels.json")
DI = "Data/Sounds/DeadIron"
WS = "Data/Sounds/Workshop"
TR = "Data/Sounds/Truck"
GR = "Data/Sounds/Ground"
DRY = ", close microphone, dry, no reverb, no music, no voices"
OLD_DIESEL = "a 1970s British six-cylinder military truck diesel engine (Leyland or Bedford style)"


def files(folder, stem, n, sep="_", width=2):
    return ["%s/%s%s%0*d.wav" % (folder, stem, sep, width, i) for i in range(n)]


# name: dict(out=[paths], text, dur, takes, mode, keep, rate, level (new files), loop)
S = {}


def add(name, out, text, dur, mode="one", takes=1, keep=None, rate=44100, level=None, influence=0.6, peak=None, steady=False,
        use=1, decay=None, hp=None):
    # use: which take a loop is made from (1 the first); decay: a one-off's level dying away with this time constant, s,
    # after its first 0.12 s (a burst ElevenLabs gave as a held hiss); hp: a highpass, Hz (a take's sub-bass thump off).
    S[name] = dict(out=out if isinstance(out, list) else [out], text=text, dur=dur, mode=mode, takes=takes, keep=keep, rate=rate,
                   level=level, influence=influence, peak=peak, steady=steady, use=use, decay=decay, hp=hp)


# ---- her engine (Fix/DIEngineAudio): steady loops, measured for their revs after.
# (0.15.1, the person: "beefy big engine sounds, deeper tones, high notes too. These engines sound weak, not powerful".
# Remade from BIG prompts; raw takes in /mnt/project-files/soundscape/all-el/raw-big.)
BIG = ("a huge powerful 1970s military truck diesel engine, a big six-cylinder of about ten litres, "
       "heavy deep bass exhaust rumble with a strong low-end thump and hard mechanical diesel clatter on top")
add("idle", DI + "/Engine/idle.wav", "Close-mic recording of %s idling perfectly smoothly at about 600 rpm: a steady, even, "
    "deep chest-thumping exhaust beat, every firing the same, no revving, no misfires%s" % (BIG, DRY), 12, "engine", 2)
add("low", DI + "/Engine/low.wav", "Close-mic recording of %s held perfectly steady at about 1000 rpm, constant revs, "
    "deep powerful growl, heavy exhaust thump and injector knock%s" % (BIG, DRY), 12, "engine", 2)
add("mid", DI + "/Engine/mid.wav", "Close-mic recording of %s held perfectly steady at about 1600 rpm, constant revs, "
    "a deep powerful roar with a hard metallic diesel rasp and gear whine on top%s" % (BIG, DRY), 12, "engine", 2)
add("high", DI + "/Engine/high.wav", "Close-mic recording of %s held at a constant high 2400 rpm on a hand throttle, no revving "
    "up or down, a loud bellowing roar on a deep bass base with a screaming high mechanical howl and turbo whine "
    "on top%s" % (BIG, DRY), 10, "engine", 2, influence=0.75)
add("load", DI + "/Engine/load.wav", "Close-mic recording of %s labouring hard under heavy load climbing a hill, a huge deep "
    "bellowing growl and exhaust bark with a high strained mechanical howl over it, constant revs%s" % (BIG, DRY), 12, "loop", 2)
PETROL = ("a big powerful 1960s British four-wheel-drive straight-six petrol engine of about four litres with a deep "
          "throaty twin exhaust burble and a rich bass rumble")
add("petrol_idle", "Data/Sounds/Petrol/petrol_idle.wav", "Close-mic recording of %s idling perfectly smoothly at about "
    "800 rpm, steady even deep burble, every firing the same, no revving%s" % (PETROL, DRY), 12, "engine", 2)
add("petrol_mid", "Data/Sounds/Petrol/petrol_mid.wav", "Close-mic recording of %s held perfectly steady at about 2000 "
    "rpm, a constant deep powerful snarl with a bright induction roar on top%s" % (PETROL, DRY), 12, "engine", 2)
add("petrol_high", "Data/Sounds/Petrol/petrol_high.wav", "Close-mic recording of %s held perfectly steady at about 3200 "
    "rpm, a loud hard-revving howl with a deep exhaust rasp underneath, constant revs%s" % (PETROL, DRY), 10, "engine", 2,
    influence=0.75)
add("starter", DI + "/Engine/starter.wav", "A heavy 24 volt starter motor cranking a big diesel truck engine over, steady "
    "rhythmic churning and compression chuffs, the engine never fires%s" % DRY, 6, "loop", 1)
add("starterOff", DI + "/Engine/starterOff.wav", "A heavy truck starter motor letting go: the pinion clunks out and the motor "
    "whirs down to silence%s" % DRY, 2, "one", 1, keep=0.95)
add("gear", ["%s/Engine/gear%d.wav" % (DI, i) for i in range(1, 5)], "Four separate heavy military truck gear lever changes, "
    "each a solid metallic clunk of the gearbox selector going into gear, a second apart%s" % DRY, 6, "slice", 2, keep=0.8)

# ---- Dead Iron's tool recordings still played (the workshop, repairs, the starting spray, the knock)
add("clink", files(DI + "/Tools", "clink-A", 8), "Separate light metallic clinks of a steel spanner touching bolt heads and "
    "a steel engine block, one at a time with pauses%s" % DRY, 6, "slice", 2, keep=0.3)
add("drop", DI + "/Tools/drop-C.wav", "A single steel bolt dropped onto a concrete workshop floor, bouncing and rattling to "
    "rest%s" % DRY, 2, "one", 1, keep=1.2)
add("hit", files(DI + "/Tools", "hit-A", 10), "Separate heavy hammer blows on a steel truck body panel and chassis, one at a "
    "time with pauses, each a solid metallic hit with a short ring%s" % DRY, 8, "slice", 2, keep=0.5)
add("hitd", files(DI + "/Tools", "hit-D", 5), "Separate short sharp knocks of a steel hook and shackle against steel, one at "
    "a time with pauses%s" % DRY, 5, "slice", 2, keep=0.22)
add("pump", files(DI + "/Tools", "pump-C", 10), "Separate strokes of a hand-operated hydraulic pump and foot pump, each a "
    "short mechanical squeak and push of air, one at a time with pauses%s" % DRY, 7, "slice", 2, keep=0.3)
add("ratchet", files(DI + "/Tools", "ratchet-A", 10), "Separate short bursts of a socket ratchet clicking, a few clicks "
    "each, one at a time with pauses%s" % DRY, 6, "slice", 2, keep=0.15)
add("sprayb", DI + "/Tools/spray-B.wav", "An aerosol can of engine starting spray sprayed in a steady hiss for three "
    "seconds%s" % DRY, 3.5, "one", 1, keep=2.95)

# ---- her chassis: the joints' creaks and the hard hits (Sim/TruckSound/Pieces)
add("bang", files(DI + "/Chassis", "bang-shed", 16), "Separate hard bangs of a heavy steel truck body slamming down on its "
    "springs over a pothole, each a deep metallic bang with a short ring, one at a time with pauses%s" % DRY, 10, "slice", 3, keep=1.0)
add("girders", files(DI + "/Chassis", "frame-girders", 16), "Separate groans and creaks of a steel truck chassis frame "
    "twisting under load, deep stressed steel creaking, one at a time with pauses%s" % DRY, 10, "slice", 3, keep=1.0)
add("leaf", files(DI + "/Chassis", "leaf-metal", 32), "Separate short squeaks and creaks of old leaf springs and shackles on "
    "a truck flexing over bumps, dry rusty metal squeaks, one at a time with pauses%s" % DRY, 10, "slice", 5, keep=0.5)
add("scrap", files(DI + "/Chassis", "load-scrap", 16), "Separate clatters of a load of scrap steel shifting and jumping in a "
    "truck's steel bed over a bump, one at a time with pauses%s" % DRY, 10, "slice", 3, keep=0.6)
add("rattle", files(DI + "/Chassis", "rattle-truck", 16), "Separate short rattles of loose truck body panels, doors and tin "
    "rattling over a bump, one at a time with pauses%s" % DRY, 10, "slice", 3, keep=0.6)

# ---- the workshop's files that were made from Dead Iron's or computed
add("jack_stroke", files(WS, "jack_stroke", 4, width=1), "Separate strokes of a trolley jack's pump handle, each a squeak, "
    "a hydraulic push and a click, one at a time with pauses%s" % DRY, 6, "slice", 2, keep=0.75)
add("jack_creak", files(WS, "jack_creak", 2, width=1), "A heavy truck's weight settling onto a steel trolley jack, a slow "
    "deep metal groan and creak%s" % DRY, 3, "slice", 2, keep=1.6)
add("jack_lower", WS + "/jack_lower_0.wav", "A hydraulic trolley jack's release valve opened, oil hissing and the jack "
    "sinking slowly with a soft clunk%s" % DRY, 2, "one", 1, keep=1.4)
add("torque_beep", WS + "/torque_beep_0.wav", "Two short high piezo electronic beeps from a digital torque wrench reaching "
    "its set torque%s" % DRY, 1, "one", 1, keep=0.34)
add("telephone", WS + "/telephone_ring_0.wav", "Heard in a telephone earpiece: a 1970s British telephone handset click, the "
    "old British double ringing tone burr-burr twice, then the far end picking up with a click, no voices", 4.5, "one", 1, keep=4.13)
add("metal_drop", files(WS, "metal_drop", 4, width=1), "Separate heavy steel truck parts set down and dropped onto a concrete "
    "workshop floor, each a thud, a metallic ring and a small bounce, one at a time with pauses%s" % DRY, 8, "slice", 2, keep=1.1)
add("sprocket", files(WS, "sprocket_clack", 2, width=1), "A worn tank track jumping a tooth on its drive sprocket under a "
    "hard pull, a loud heavy steel clack and clank%s" % DRY, 4, "slice", 2, keep=0.9)
add("coupling", files(WS, "coupling_clunk", 2, width=1), "A worn steel towing eye and drawbar taking up its play as a "
    "truck pulls away, one heavy metallic clunk%s" % DRY, 3, "slice", 2, keep=0.6)
add("winch_squeal", WS + "/winch_squeal_0.wav", "A truck winch's slipping safety clutch squealing and juddering under "
    "load%s" % DRY, 2, "one", 1, keep=1.1)
add("cable_ping", WS + "/cable_ping_0.wav", "A strand of a frayed steel winch cable snapping under tension, a sharp "
    "metallic ping%s" % DRY, 1, "one", 1, keep=0.5)

# ---- welding and bodywork (14 Dec 2026): synthesised STAND-INS now (Tools/sound/make_standins.py, ElevenLabs out of
# credits); fetch these and cut them over the stand-ins once credits return, then move their lines from
# standin_sounds.sha256 to the ElevenLabs list (check_sounds_elevenlabs.py --write).
add("weld_arc", WS + "/weld_arc_0.wav", "Close-mic recording of a MIG welder laying a steady weld bead on mild steel sheet in a "
    "workshop: the crisp crackling sizzle of short-arc welding like bacon frying, even and continuous, with the odd spatter "
    "pop%s" % DRY, 8, "loop", 2, level=-20)
add("weld_strike", WS + "/weld_strike_0.wav", "A MIG welder's trigger pulled: the arc strikes with a sharp crack and catches "
    "into a crackling sizzle%s" % DRY, 2, "one", 2, keep=0.45, level=-6)
add("weld_stop", WS + "/weld_stop_0.wav", "A MIG welder's trigger let go: the crackling arc stops dead with a last spatter pop, "
    "then a faint tick of hot steel%s" % DRY, 2, "one", 2, keep=0.5, level=-10)
add("sand", WS + "/sand_0.wav", "Close-mic recording of an air-powered dual-action orbital sander running on hard body filler "
    "on a car panel: the motor's high whine, the dry rasp of the sandpaper and the air exhaust hiss, steady%s" % DRY, 8, "loop", 2,
    level=-20)

# ---- the fault hints: the exhaust's bang after a misfire
add("exhaust_pop", "Data/Sounds/Faults/exhaust_pop.wav", "One single sharp backfire bang from an old truck's exhaust pipe "
    "after a misfire, a short loud pop with a brief tail%s" % DRY, 1, "one", 2, keep=0.47, rate=48000,
    peak=0.5)   # (its peak, not its loudness: fault_sound_test counts bangs by peak; a dead cylinder bangs 1-4 times in 2 s)

# ---- the computed voices' replacements, new files
# (Layers) her engine bay's own noises: loops at -20 dBFS rms, levelled against the computed in SimTest
add("fan", TR + "/fan.wav", "The steady roar of a big diesel truck's engine-driven radiator cooling fan blowing air, constant "
    "speed, no engine sound%s" % DRY, 6, "loop", 1, rate=48000, level=-20)
add("idle_rattle", TR + "/idle_rattle.wav", "Loose tin panels and window glass of an old truck cab buzzing and rattling "
    "rhythmically at a slow lumpy idle, no engine sound%s" % DRY, 6, "loop", 1, rate=48000, level=-20)
add("spurt", TR + "/spurt.wav", "Diesel fuel spurting and spitting in quick rhythmic squirts from a cracked open injector "
    "pipe union on a turning engine%s" % DRY, 5, "loop", 1, rate=48000, level=-20)
add("cool_tick", files(TR, "cool_tick", 6), "Separate tiny metallic ticks of a hot truck engine and exhaust cooling down, "
    "one at a time with pauses%s" % DRY, 8, "slice", 2, keep=0.08, rate=48000, level=-20)
add("solenoid_click", files(TR, "solenoid_click", 3), "Separate sharp clicks of a truck starter solenoid engaging, one at a "
    "time with pauses%s" % DRY, 4, "slice", 2, keep=0.12, rate=48000, level=-20)
add("solenoid_clunk", files(TR, "solenoid_clunk", 3), "Separate heavy clunks of a truck starter motor pinion engaging the "
    "flywheel and a driveline taking up its slack, one at a time with pauses%s" % DRY, 5, "slice", 2, keep=0.3, rate=48000, level=-20)
add("stall", files(TR, "stall", 2), "A big diesel truck engine stalling: it lugs, shudders with a heavy judder and stops "
    "dead with a final clunk%s" % DRY, 3, "slice", 2, keep=1.2, rate=48000, level=-20)
# (Ground) her tyres, frame and body: loops at -14 dBFS rms (as the batch 5 surfaces), one-offs at -20
add("lugs", GR + "/lugs.wav", "The steady hum and thrum of big knobbly off-road truck tyres rolling on a hard packed dirt "
    "track at speed, no engine%s" % DRY, 6, "loop", 1, rate=48000, level=-14)
add("road_rumble", GR + "/road_rumble.wav", "A deep low steady rumble coming up through a heavy truck's chassis frame driving "
    "on a rough track, no engine%s" % DRY, 6, "loop", 1, rate=48000, level=-14)
add("howl", GR + "/howl.wav", "Truck tyres sliding and scrubbing sideways on a hard surface, a rough rubber howl%s" % DRY, 4,
    "loop", 1, rate=48000, level=-14)
add("air_past", GR + "/air_past.wav", "Wind rushing past the cab of a fast moving old truck, steady air noise, no "
    "engine%s" % DRY, 6, "loop", 1, rate=48000, level=-14)
add("scrape", GR + "/scrape.wav", "A truck's steel underside scraping and grinding along rocks and gravel, harsh grating "
    "metal%s" % DRY, 4, "loop", 1, rate=48000, level=-14)
add("stones", files(GR, "stones", 8), "Separate small stones flicked up by truck tyres knocking against the steel wheel "
    "arches and chassis, one at a time with pauses%s" % DRY, 8, "slice", 2, keep=0.15, rate=48000, level=-20)
add("thud", files(GR, "thud", 6), "Separate deep thuds of a heavy truck's suspension bumping over potholes, the body "
    "thumping on its springs, one at a time with pauses%s" % DRY, 8, "slice", 2, keep=0.5, rate=48000, level=-20)
add("clank", files(GR, "clank", 8), "Separate small clanks and tinny knocks of a truck's steel body panels and tin "
    "struck by a jolt, one at a time with pauses%s" % DRY, 8, "slice", 2, keep=0.3, rate=48000, level=-20)
# (Bank, Game/DISoundBank) the roller door's thumps, the ping's call tone, the shed radio's hiss
add("door_thump", files(WS, "sc_door_thump", 3, width=1), "Separate dull heavy thumps of a steel roller shutter door's "
    "curtain stopping and reversing on its barrel, one at a time with pauses%s" % DRY, 5, "slice", 2, keep=0.35, level=-20)
add("ping", WS + "/sc_ping_0.wav", "Two quick short high electronic call tones, like an old radio's selcall beep%s" % DRY, 0.6,
    "one", 2, keep=0.25, level=-20)
# (16 Dec 2026, the person: the foot pump pumping up a tyre "an air whoosh noise rather than the squeak")
add("pump_whoosh", files(WS, "sc_pump_whoosh", 4, width=1), "Separate short soft whooshes of air, each one stroke of a "
    "foot-operated tyre pump pushing a puff of air down its rubber hose into a tyre, a breathy airy rush with no squeak "
    "and no creak, one at a time with pauses%s" % DRY, 8, "slice", 2, keep=0.8, level=-14.5)
# (16 Dec 2026, the person: "add a hiss as the air escapes", "this hiss gets less intense as the air pressure reduces",
# "the sounds should not have oscillation") one steady seamless loop; the foot pump plays it as one voice at the valve
# and turns its level, note and brightness down with the pressure (UDIFixHands::UpdateHiss). (Of the takes tried, this
# prompt's held steadiest: its loudness wavers less than random noise's; the harder jet's swelled a little.)
add("tyre_hiss_loop", WS + "/sc_tyre_hiss_loop.wav", "Continuous a steady softer hiss of air escaping from a "
    "half-deflated tyre's valve, steady, no clicks%s" % DRY, 5, "loop", 1, level=-20, steady=True)
# (16 Dec 2026, the person: the lifting bag "plugged into the exhaust if the vehicle can run or into the foot pump if
# not"; Docs/Recovery.md "The lifting bag", Recovery/DILiftBag) the rush of exhaust or air into the bag and the rush out of
# its valve as it lets down, each one steady loop (no grains: sounds must not oscillate) turned by the game; its rubber
# creaking as it takes a truck's weight; the hose's cone pushed onto an exhaust or pulled off; the bag thrown down.
add("bag_fill_loop", WS + "/sc_bag_fill_loop.wav", "Continuous steady low rushing roar of engine exhaust gas blowing "
    "down a wide rubber hose into a big inflating rubber air bag, a deep hollow breathy whoosh, steady, no engine knock, "
    "no clicks%s" % DRY, 6, "loop", 1, level=-20, steady=True)
add("bag_vent_loop", WS + "/sc_bag_vent_loop.wav", "Continuous steady breathy rush of air escaping from the open valve "
    "of a large rubber air bag as it deflates, a soft wide hiss, steady, no clicks%s" % DRY, 5, "loop", 1, level=-22, steady=True)
add("bag_creak", WS + "/sc_bag_creak_0.wav", "One low groaning creak of a thick heavy rubber air bag straining under the "
    "weight of a truck, a short stretching rubbery creak%s" % DRY, 8, "one", 2, keep=1.0, level=-18)   # (as separate creaks
# the takes chattered into dozens of tiny onsets: one creak, the pitch varied per play in soundscape.json)
add("bag_hose", files(WS, "sc_bag_hose", 3, width=1), "Separate short rubbery thumps of a rubber hose's cone pushed hard "
    "onto a truck's steel exhaust pipe, one at a time with pauses%s" % DRY, 6, "slice", 2, keep=0.45, level=-16)
add("bag_lay", files(WS, "sc_bag_lay", 2, width=1), "Separate dull heavy flops of a big folded rubber bag thrown down "
    "onto muddy ground, one at a time with pauses%s" % DRY, 6, "slice", 2, keep=0.7, level=-16)
# ---- (V3 M8, Docs/V3.md) the Surveyor III's air-assisted brakes (16 Dec 2026, the person: "Do we have any sounds for the air
# brakes?"). Real behaviour (the workbook's audio_faults F068/F069 and how an air system sounds): the governor unloading the
# compressor at cut-out with a sharp purge from the dryer; a short exhaust puff from the relay valve as the brake pedal is let
# up; a leak is a steady thin hiss at the fitting, louder with pressure; the compressor's own pumping rhythm follows the
# engine; a low-air buzzer in the cab. Data/Sounds/V3, played by Sim/TruckSound Layers (FRecordedLayers air_*).
V3S = "Data/Sounds/V3"
add("air_blow", files(V3S, "air_blow", 3), "Separate loud sharp bursts of compressed air, each the air governor "
    "and air dryer of a big 1970s truck blowing off at cut-out: a sudden hard PSSHHT of air venting under the chassis that "
    "dies away within a second, one at a time with long pauses, no engine%s" % DRY, 8, "slice", 2, keep=1.3, rate=48000, level=-10, decay=0.38, hp=90)
add("air_release", files(V3S, "air_release", 4), "Separate short soft puffs of compressed air, each a truck's brake "
    "relay valve exhausting as the driver lets the brake pedal up: a quick breathy psst that fades fast, one at a time with "
    "pauses, no engine%s" % DRY, 8, "slice", 2, keep=0.6, rate=48000, level=-16, hp=150)
add("air_leak", V3S + "/air_leak.wav", "Close-mic recording of compressed air leaking steadily from a cracked fitting on a "
    "truck's steel brake air pipe: a thin even high hiss, constant, no pulsing, no engine%s" % DRY, 6, "loop", 2, rate=48000,
    level=-20)
add("air_compressor", V3S + "/air_compressor.wav", "Close-mic recording of an engine-driven twin-cylinder air brake compressor "
    "on a big truck pumping up the air tanks: a steady fast rhythmic mechanical chug and knock of its pistons with a soft "
    "airy wheeze on each stroke, constant speed, no engine exhaust%s" % DRY, 8, "loop", 2, rate=48000, level=-20, use=2)
# (air_compressor take 2's pumping beat: 7.7 Hz from its envelope; Layers plays it at her revs over AirCompressorRpm.)
add("air_buzzer", V3S + "/air_buzzer.wav", "The harsh steady rasping buzz of an old 24 volt electric low air pressure warning "
    "buzzer behind a truck's dashboard, constant, no beeping%s" % DRY, 4, "loop", 2, rate=48000, level=-20)
# (V3 M8) A bent propeller shaft (F057 bentPropShaft): the out-of-balance shaft's thrum up through her floor, once a turn.
add("shaft_thrum", TR + "/shaft_thrum.wav", "Close-mic recording under a moving old army truck with a bent propeller shaft: "
    "a steady deep rhythmic vibrating thrum and wub-wub-wub of the out-of-balance driveshaft spinning, a low droning "
    "throb up through the floor, constant speed, no engine, no tyre noise%s" % DRY, 8, "loop", 2, rate=48000, level=-20)
# ---- the hand winch (16 Dec 2026, the person: "Add hand winch (same as in original dead iron game)"; Docs/Recovery.md
# "The hand winch"): each swing of its lever a heavy ratchet clack as its jaws take a fresh grip on the wire, the
# reverse lever's lighter click as they let a stroke out, and its shear pin snapping under too much load. Played by
# Recovery/DIRecoveryState (ERecoveryEvent PullerIn, PullerOut, ShearPin) through Game/DISoundBank.
add("handwinch_in", files(WS, "sc_handwinch_in", 4, width=1), "Separate single strokes of a heavy manual wire rope "
    "pulling hoist (a Tirfor style lever winch) being worked by hand: each a loud solid metallic ratchet clack and clunk "
    "as its steel jaws grip the wire rope and the lever reaches the end of its swing, with a faint creak of the taut "
    "steel cable, one at a time with pauses%s" % DRY, 8, "slice", 2, keep=0.6, rate=48000, level=-12)
add("handwinch_out", files(WS, "sc_handwinch_out", 3, width=1), "Separate single strokes of the reverse lever of a "
    "manual wire rope pulling hoist letting the cable out: each a lighter double metallic click and slide of steel jaws "
    "on wire rope, one at a time with pauses%s" % DRY, 8, "slice", 2, keep=0.5, rate=48000, level=-15)
add("shear_pin", files(WS, "sc_shear_pin", 2, width=1), "A steel shear pin in a hand winch's lever snapping under heavy "
    "load: a sharp loud metallic crack, the lever clattering loose and the slack steel wire rope whipping and rattling "
    "down%s" % DRY, 4, "slice", 2, keep=1.2, rate=48000, level=-8)
add("radio_hiss", "Data/Sounds/Radio/radio_hiss.wav", "The soft steady static hiss of an old 1970s transistor radio tuned "
    "between stations, no music, no voices", 6, "loop", 1, rate=48000, level=-20)


# Her running loops as made (10 Dec 2026): the take used and the revs it runs at (the firing rate of its envelope's
# period, a six-cylinder's firing Hz x 20), which Fix/DIEngineAudio's Loops table plays them at. high_t3/t4 were a
# second try ("held at a constant high 2000 rpm"): the first high takes revved up and down.
ENGINE = {"idle": {"take": 1, "rpm": 780}, "low": {"take": 1, "rpm": 1110}, "mid": {"take": 1, "rpm": 1840},
          "high": {"take": 1, "rpm": 2400}, "petrol_idle": {"take": 1, "rpm": 820}, "petrol_mid": {"take": 1, "rpm": 2100},
          "petrol_high": {"take": 1, "rpm": 3150}}
# (0.15.1 BIG takes: the steadiest of two each by loudness/brightness spread; the firing measures disagreed between
# harmonics, so each keeps the revs its slot had, which the prompts' revs times ElevenLabs' usual ~1.2 match.)


def fetch_one(raw, name, take):
    e = S[name]
    out = os.path.join(raw, "%s_t%d.mp3" % (name, take))
    if os.path.exists(out) and os.path.getsize(out) > 1000:
        return name, take, 0, "kept"
    body = json.dumps({"text": e["text"], "duration_seconds": max(0.5, min(22.0, e["dur"])),
                       "prompt_influence": e["influence"], **({"loop": True} if e["mode"] in ("loop", "engine") else {})})
    for attempt in range(6):
        r = subprocess.run(["curl", "-s", "-D", "-", "-o", out, "-w", "\n%{http_code}", "-X", "POST",
                            "https://api.elevenlabs.io/v1/sound-generation", "-H", "Content-Type: application/json", "-d", body],
                           capture_output=True, text=True)
        code = r.stdout.strip().split("\n")[-1]
        cost = 0
        for line in r.stdout.splitlines():
            if line.lower().startswith("character-cost:"):
                cost = int(line.split(":")[1].strip() or 0)
        if code == "200":
            return name, take, cost, "ok"
        time.sleep(4 * (attempt + 1))   # (429: the account's concurrency limit)
    return name, take, 0, "FAILED " + code


def fetch(raw, names):
    os.makedirs(raw, exist_ok=True)
    jobs = [(n, t) for n in names for t in range(1, S[n]["takes"] + 1)]
    total = 0
    with ThreadPoolExecutor(2) as ex:
        for name, take, cost, how in ex.map(lambda j: fetch_one(raw, *j), jobs):
            total += cost
            print("%-16s t%d %-6s %d" % (name, take, how, cost))
    print("credits this fetch: %d" % total)


def read(path, rate):
    pcm = subprocess.run(["ffmpeg", "-loglevel", "error", "-i", path, "-ac", "1", "-ar", str(rate), "-f", "s16le", "-"],
                         capture_output=True, check=True).stdout
    return np.frombuffer(pcm, dtype=np.int16).astype(np.float64) / 32768.0


def write(path, a, rate):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes((np.clip(a, -1, 1) * 32767).astype("<i2").tobytes())


def env(a, rate, ms=5):
    h = max(1, int(rate * ms / 1000))
    n = len(a) // h
    return np.sqrt(np.mean(a[:n * h].reshape(n, h) ** 2, 1)), h


def loudest(a, rate, ms=50):
    """dB of the loudest ms-long stretch (a one-off's loudness)."""
    h = max(1, int(rate * ms / 1000))
    if len(a) <= h:
        return 20 * np.log10(np.sqrt(np.mean(a ** 2)) + 1e-12)
    c = np.cumsum(np.concatenate([[0], a ** 2]))
    w = (c[h:] - c[:-h]) / h
    return 10 * np.log10(w.max() + 1e-12)


def whole(a):
    return 20 * np.log10(np.sqrt(np.mean(a ** 2)) + 1e-12)


def onsets(a, rate, gap=0.08, rel=0.18):
    e, h = env(a, rate)
    thr = rel * e.max()
    quiet = int(gap * rate / h)
    out, last_loud = [], -10 ** 9
    for i, v in enumerate(e):
        if v > thr:
            if i - last_loud > quiet:
                out.append(max(0, i * h - int(0.003 * rate)))
            last_loud = i
    return out


def cut(a, at, keep, rate, nxt=None):
    end = at + int(keep * rate)
    if nxt is not None:
        end = min(end, nxt - int(0.004 * rate))
    s = a[at:end].copy()
    if len(s) < int(0.02 * rate):
        return None
    f = max(1, min(len(s) // 4, int(0.04 * rate)))
    s[-f:] *= np.linspace(1, 0, f)
    s[:int(0.002 * rate)] *= np.linspace(0, 1, int(0.002 * rate))
    return s


def flatten(a, rate, win=0.15):
    """The take held at one level: divided by its loudness smoothed over WIN s (a Hann window)."""
    n = int(win * rate)
    w = np.hanning(n)
    w /= w.sum()
    env = np.sqrt(np.convolve(a ** 2, w, mode="same")) + 1e-6
    return a / env * np.sqrt(np.mean(a[n:-n] ** 2))


def seam_loop(x, rate, xf=0.06):
    """The best seam near the end that matches the start, crossfaded so the loop is seamless."""
    L = len(x)
    m = int(0.03 * rate)
    head = x[:m]
    best = (-2, L - m)
    for e in range(int(L * 0.6), L - m, max(1, rate // 4000)):
        seg = x[e:e + m]
        c = np.dot(seg, head) / (np.linalg.norm(seg) * np.linalg.norm(head) + 1e-9)
        if c > best[0]:
            best = (c, e)
    e = best[1]
    n = min(int(xf * rate), L - e)
    body = x[:e].copy()
    t = np.linspace(0, 1, n)
    body[:n] = body[:n] * np.sin(t * np.pi / 2) + x[e:e + n] * np.cos(t * np.pi / 2)
    return body, best[0]


def firing(x, rate, win=1.0):
    """Firing rate (Hz) per window: the comb of harmonics that stands out most (Tools/v3/audio/firing_rate.py)."""
    seg = int(rate * win)
    N = rate * 8
    fr = np.fft.rfftfreq(N, 1 / rate)
    out = []
    for s in range(0, len(x) - seg, seg // 2):
        X = np.abs(np.fft.rfft(x[s:s + seg] * np.hanning(seg), n=N))
        best = None
        for c in np.arange(15, 120, 0.25):
            on = (np.arange(1, 7) * c / fr[1]).astype(int)
            off = (np.arange(1, 7) * c / fr[1] + c / 2 / fr[1]).astype(int)
            sc = np.mean(np.log(X[on] + 1e-9)) - np.mean(np.log(X[off] + 1e-9))
            if best is None or sc > best[0]:
                best = (sc, c)
        out.append((s, best[1], best[0]))
    return out


def engine_loop(x, rate):
    """The steadiest 4 s (loudness and brightness each half second), looped; returns the loop and its spread."""
    h = rate // 2
    E, C = [], []
    for s in range(0, len(x) - h, h):
        w = x[s:s + h]
        X = np.abs(np.fft.rfft(w))
        f = np.fft.rfftfreq(len(w), 1 / rate)
        E.append(whole(w))
        C.append((X * f).sum() / (X.sum() + 1e-12))
    E, C = np.array(E), np.array(C)
    W = 8
    best = None
    for i in range(0, len(E) - W + 1):
        sc = E[i:i + W].std() / 3 + C[i:i + W].std() / C[i:i + W].mean()
        if best is None or sc < best[0]:
            best = (sc, i)
    a = best[1] * h
    y, c = seam_loop(x[a:a + int(4.2 * rate)], rate)
    return y, best[0]


def level_to(a, db, how):
    now = loudest(a, 44100) if how == "one" else whole(a)
    g = 10 ** ((db - now) / 20)
    a = a * g
    pk = np.abs(a).max()
    return a * (0.97 / pk) if pk > 0.97 else a


def make(raw, names, levels):
    report = {}
    for name in names:
        e = S[name]
        rate = e["rate"]
        takes = [read(os.path.join(raw, "%s_t%d.mp3" % (name, t)), rate) for t in range(1, e["takes"] + 1)
                 if os.path.exists(os.path.join(raw, "%s_t%d.mp3" % (name, t)))]
        if not takes:
            print("%-16s NO TAKES" % name)
            continue
        outs = e["out"]
        pieces = []
        if e["mode"] == "slice":
            for a in takes:
                on = onsets(a, rate)
                for k, at in enumerate(on):
                    s = cut(a, at, e["keep"], rate, on[k + 1] if k + 1 < len(on) else None)
                    if s is not None:
                        pieces.append(s)
            # the loudest first among equals: keep a spread, never silence
            if len(pieces) < len(outs):
                more = []
                for k in range(len(outs) - len(pieces)):
                    p = pieces[k % len(pieces)]
                    # (a take used twice: a little slower or faster, so it is not the same sound)
                    r = 1 + (0.06 if k % 2 == 0 else -0.06) * (1 + k // len(pieces))
                    idx = np.arange(0, len(p) - 1, r)
                    more.append(np.interp(idx, np.arange(len(p)), p))
                pieces += more
        elif e["mode"] == "one":
            for a in takes:
                on = onsets(a, rate, gap=0.5, rel=0.08)
                at = on[0] if on else 0
                keep = e["keep"] or len(a) / rate
                s = cut(a, at, keep, rate)
                pieces.append(s if s is not None else a)
            # the take with most of its sound in the kept length
            pieces = [max(pieces, key=lambda p: loudest(p, rate))]
        elif e["mode"] == "loop":
            if e.get("steady"):
                # (A sound that must hold dead level: its slow swell and fade, anything under about 7 Hz, divided out.)
                takes = [flatten(a, rate) for a in takes]
            src = takes[min(len(takes), e.get("use", 1)) - 1]
            y, c = seam_loop(src[int(0.3 * rate):-int(0.3 * rate)] if len(src) > rate else src, rate)
            pieces = [y]
        elif e["mode"] == "engine":
            # (The takes ENGINE says were steady, checked by ear-free measures: loudness and brightness each half second
            # within a dB and a few per cent, and the firing rate from the envelope's period.)
            use = ENGINE.get(name, {}).get("take", 1)
            y, sc = engine_loop(takes[use - 1][int(0.3 * rate):], rate)
            pieces = [y]
            report[name] = {"take": use, "steadiness": round(float(sc), 3), **ENGINE.get(name, {})}
        if e.get("hp"):
            def highpass(p, hz=e["hp"]):
                F = np.fft.rfft(p)
                f = np.fft.rfftfreq(len(p), 1.0 / rate)
                F *= np.clip((f - hz * 0.5) / (hz * 0.5), 0, 1)
                return np.fft.irfft(F, len(p))
            pieces = [highpass(p) for p in pieces]
        if e.get("decay") and e["mode"] in ("one", "slice"):
            def shaped(p, tau=e["decay"]):
                t = np.arange(len(p)) / rate
                return p * np.where(t < 0.12, 1.0, np.exp(-(t - 0.12) / tau))
            pieces = [shaped(p) for p in pieces]
        for k, path in enumerate(outs):
            p = pieces[k % len(pieces)]
            rel = path
            how = "one" if e["mode"] in ("one", "slice") else "loop"
            db = levels.get(rel, {}).get(how) if rel in levels else None
            if db is None:
                db = e["level"] if e["level"] is not None else -20
            p = level_to(p, db, how)
            if e.get("peak"):
                p = p * (e["peak"] / max(1e-9, np.abs(p).max()))
            write(os.path.join(ROOT, path), p, rate)
        print("%-16s %d file(s) from %d piece(s) %s" % (name, len(outs), len(pieces), report.get(name, "")))
    if report:
        json.dump(report, open(os.path.join(raw, "engine_report.json"), "w"), indent=1)


def measure_old():
    """Once, before the old files are replaced: each one's loudness (as a one-off and as a loop)."""
    out = {}
    for e in S.values():
        for p in e["out"]:
            f = os.path.join(ROOT, p)
            if not os.path.exists(f):
                continue
            with wave.open(f) as w:
                a = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2").astype(np.float64) / 32768.0
                r = w.getframerate()
            out[p] = {"one": round(float(loudest(a, r)), 2), "loop": round(float(whole(a)), 2)}
    json.dump(out, open(LEVELS, "w"), indent=1, sort_keys=True)
    print("measured %d old files" % len(out))


if __name__ == "__main__":
    args = sys.argv[1:]
    if args[:1] == ["--measure"]:
        measure_old()
    elif args[:1] == ["--fetch"] and len(args) >= 2:
        fetch(args[1], args[2:] or list(S))
    elif args and not args[0].startswith("-"):
        make(args[0], args[1:] or list(S), json.load(open(LEVELS)) if os.path.exists(LEVELS) else {})
    else:
        print(__doc__)
        sys.exit(1)
