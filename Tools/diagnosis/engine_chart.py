#!/usr/bin/env python3
"""
The fault-finding board's engine chart (Data/Diagnosis/engine.json; fault-finding stage D3,
Docs/EngineFaults.md; the format: Docs/Diagnosis.md and the board's chart format): the symptoms, the
checks done with the new test tools (spark tester, timing light, feeler gauges, oil gauge, listening rod,
thermometer) and by eye, and a suspect for each engine fault.

    python3 Tools/diagnosis/engine_chart.py            writes engine.json, each suspect's expect from the truth
    python3 Tools/diagnosis/engine_chart.py --check    whether engine.json is as it would write it

The words are here. Each suspect's `expect` (every answer the fault can give at each check) comes from the
truth: SimTest's engine_chart_test --expects deals every fault on every kind eight times and does every
test (its observers: Source/DeadIron/Sim/Diagnosis/ObserveEngine.cpp), and this keeps what isn't the
sound truck's answer. Run it after changing a fault, a check or an observer (it builds the test first if
build/simtest is there); --check needs nothing built and compares the words only... and the expects as
last written, which engine_chart_test re-checks against the truth in CI.
"""
import argparse, json, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
OUT = os.path.join(ROOT, 'Data', 'Diagnosis', 'engine.json')
CORE = os.path.join(ROOT, 'Data', 'Diagnosis', 'core.json')

SYMPTOMS = [
    {"id": "oil-pressure", "title": "Her oil pressure is low", "say": "The oil gauge sits low, worst hot at tick-over, or the oil light flickers.", "order": 100, "needs": ["engine", "slot:oilPump"]},
    {"id": "never-warms", "title": "She never warms up", "say": "The water gauge stays low however long she runs, and the cab heater blows cold.", "order": 110, "needs": ["engine", "slot:thermostat"]},
]


# Each check's few words for the board's flow chart (Docs/Diagnosis.md "The flow chart on the board"; at most
# 26 letters, SimTest/Diagnosis/flow_test).
SHORTS = {
    "spark-coil": "Spark at the coil?",
    "dist-look": "Cap and rotor?",
    "lead-look": "Plug leads sound?",
    "points-look": "Points gap?",
    "condenser-test": "Condenser on the meter?",
    "timing-light": "Timing mark?",
    "carb-strip": "Inside the carb?",
    "air-filter-look": "Air filter?",
    "intake-look": "Air hose hissing?",
    "crack-flow": "Fuel flow at the pipe?",
    "gauze-look": "Tank gauze?",
    "injector-bench": "Injector spray?",
    "oil-gauge": "Oil pressure?",
    "oil-filter-look": "Inside the oil filter?",
    "relief-look": "Relief valve free?",
    "oil-pump-look": "Oil pump gears?",
    "listen-bottom": "Knock low down?",
    "listen-top": "Tapping up top?",
    "listen-exhaust": "Exhaust beat even?",
    "radiator-bubbles": "Bubbles in the radiator?",
    "hose-feel": "Hoses hot?",
    "listen-pump": "Water pump noise?",
    "belt-give": "Fan belt slack?",
    "hose-look": "Hoses wet or soft?",
    "fuel-line-look": "Fuel line sound?",
    "fuel-filter-look": "Final filter element?",
    "union-crack": "Fuel at the injectors?",
    "sump-look": "Oil pickup screen?",
    "pump-weep": "Water pump weeping?",
    "fins-look": "Radiator fins clear?",
    "fuel-pump-listen": "Fuel pump ticking?",
    "carb-piston": "Carb piston lifts?",
    "manifold-look": "Soot at the manifold?",
}


def chk(cid, ask, why, tool, where, order, needs, answers):
    return {"id": cid, "ask": ask, "short": SHORTS[cid], "why": why, "tool": tool, "where": where, "order": order, "needs": needs,
            "answers": [dict({"id": a, "say": s}, **({"ok": True} if i == 0 else {})) for i, (a, s) in enumerate(answers)]}


CHECKS = [
    # ---- a petrol engine's ignition ----
    chk("spark-coil", "Bonnet open, batteries good and her engine hot: put the spark tester on the coil's own (king) lead. What spark does it show?",
        "The coil turns 12 volts into the thousands that jump a plug's gap. A fat blue crack means the coil, points and condenser are working; a thin yellow thread or nothing points at them.",
        "sparkTester", "coil", 120, ["petrol"],
        [("strong", "A fat blue crack"), ("weak", "A thin yellow thread"), ("none", "Nothing")]),
    chk("dist-look", "Unclip the distributor cap and lift it off. Look inside the cap and at the rotor arm. What do you see?",
        "The rotor arm carries the coil's spark round to each plug lead's post in the cap. A crack in either lets the spark track to earth before it reaches a plug.",
        "", "distCap", 121, ["petrol", "slot:distCap"],
        [("good", "Both clean and whole"), ("cap-cracked", "A fine crack in the cap, with a black track along it"), ("rotor-cracked", "The rotor arm is cracked through")]),
    chk("lead-look", "Run your eye and fingers along each plug lead from the cap to its plug. What are they like?",
        "Each lead carries the spark to one plug. Perished insulation lets the spark jump to the engine instead, and that cylinder never fires.",
        "", "leads", 122, ["petrol", "slot:leads"],
        [("good", "All supple and whole"), ("bad", "One is cracked, perished or chafed through")]),
    chk("points-look", "Cap and rotor off: turn her until the points open fully and slide the feeler gauges into the gap. What do you find?",
        "The points switch the coil on and off to make each spark. Burnt and pitted, the gap closes up and the spark goes weak.",
        "feelerGauges", "points", 123, ["petrol", "slot:points"],
        [("good", "About fifteen thou, clean faces"), ("pitted", "The gap closed up, the faces burnt and pitted")]),
    chk("condenser-test", "Take the condenser off the distributor and put the multimeter across it. What does it read?",
        "The condenser soaks up the spark that would jump across the points as they open. A failed one shorts or opens: a weak spark, and the points burn.",
        "multimeter", "condenser", 124, ["petrol", "slot:condenser"],
        [("good", "A flick, then open"), ("failed", "Dead short, or nothing at all")]),
    chk("timing-light", "Start her, clip the timing light on the first plug lead and shine it on the crank pulley's marks. Where is the mark?",
        "The spark must come just before the piston reaches the top. Late, she is hard to start, gutless and runs hot; the timing light freezes the mark so you can see.",
        "timingLight", "distributor", 125, ["petrol"],
        [("on-mark", "On the pointer"), ("late", "Well past it: late")]),
    chk("carb-strip", "Take the carburettor's top off and look at the float, the main jet and the bowl. What do you find?",
        "The carburettor mixes the petrol with her air. Old petrol leaves varnish that gums it up, a speck blocks the main jet, and a stuck float floods her.",
        "screwdriver", "carburettor", 126, ["petrol", "slot:carburettor"],
        [("clean", "Clean and free"), ("gummed", "Varnished up with old petrol"), ("jet-blocked", "The main jet blocked"), ("float-stuck", "The float stuck down, the bowl brimming")]),
    # ---- air ----
    chk("air-filter-look", "Undo the wing nut and lift the air filter's lid. What's the element like?",
        "Every breath she takes comes through the air filter. Choked with dust, she can't get the air to burn her fuel: black smoke and no power under load.",
        "", "airFilter", 130, ["engine", "slot:airFilter"],
        [("clean", "Clean enough"), ("clogged", "Black and choked with dust")]),
    chk("intake-look", "With her running, listen along the hose from the air filter to her engine, and flex it. What do you find?",
        "The intake hose carries the filtered air into her. A split lets dirty air hiss straight in, past the filter, and the dust wears her rings.",
        "listeningRod", "intakeHose", 131, ["engine", "slot:intakeHose"],
        [("sound", "Sound, no hiss"), ("split", "A split, hissing air in")]),
    # ---- fuel ----
    chk("crack-flow", "With fuel in her tank, put the torque wrench on the fuel pipe's nut at the filter (a petrol engine: at the carburettor) to crack it. How does the fuel come?",
        "The lift pump draws fuel from the tank through the gauze and the line. A strong flow means all of that is good; a dribble or froth points along it.",
        "spanner", "fuelLine", 140, ["engine", "slot:fuelLine"],
        [("strong", "A strong, steady flow"), ("weak", "Only a dribble"), ("froth", "Frothy, full of air"), ("none", "Nothing")]),
    chk("gauze-look", "Under her tank: undo the gauze's glass bowl and look at the gauze. What's it like?",
        "A gauze in the tank's outlet stops muck reaching the pump. Blocked, she starves at load and takes many strokes to prime.",
        "spanner", "tankGauze", 141, ["engine", "slot:tankGauze"],
        [("clean", "Clean"), ("blocked", "Caked with rust and muck")]),
    chk("injector-bench", "Take her injectors out and pop each one on the hand tester. How do they spray?",
        "An injector sprays a fine mist of diesel into its cylinder. One that dribbles makes that cylinder miss and smoke black.",
        "spanner", "injectors", 142, ["diesel", "slot:injectors"],
        [("good", "A crisp fine spray from each"), ("dribbles", "One dribbles instead of spraying")]),
    # (V3, Docs/V3.md M3b: the research workbook's fuel faults)
    chk("fuel-line-look", "Undo her fuel line at both ends and look along it in your hand. What's it like?",
        "The fuel line runs from her tank to her lift pump, under her. Crushed flat by a jack or a rock, it starves her at load; perished, it lets air in.",
        "spanner", "fuelLine", 143, ["engine", "slot:fuelLine"],
        [("sound", "Round, supple and whole"), ("crushed", "Squashed flat in one place"), ("perished", "Cracked and perished")]),
    chk("fuel-filter-look", "Undo her final fuel filter's bowl and look at the element. What's it like?",
        "The final filter catches the finest dirt before her injection pump (a petrol engine's carburettor). Choked, a good flow reaches it but too little gets past: no power, and she dies when worked.",
        "spanner", "fuelFilter", 144, ["engine", "slot:fuelFilter"],
        [("clean", "Pale and clean"), ("blocked", "Dark brown and choked")]),
    chk("union-crack", "Bled, with the stop pushed in: put the torque wrench on one injector's pipe union to crack it, and have her cranked. What comes out?",
        "The injection pump takes the fuel the lift pump brings and squirts it at high pressure to each injector in turn. Fuel at the filter but none at the unions means the pump itself has failed.",
        "spanner", "injectors", 145, ["diesel", "slot:injection", "slot:injectors"],
        [("spurts", "A spurt of fuel with every turn"), ("none", "Nothing at all")]),
    # ---- oil pressure ----
    chk("oil-gauge", "Screw the test oil gauge into the gallery port and run her till she's hot. What does it read at tick-over, and revved?",
        "Her oil pump pushes oil round the bearings; the pressure shows how well it keeps up. Where it is low (tick-over or revved) says which part is letting it go.",
        "oilGauge", "engine", 150, ["engine", "slot:oilPump"],
        [("good", "Good at tick-over, rising well with revs"), ("low-idle", "Low hot at tick-over"), ("low-revved", "Fine at tick-over, never rising with revs"), ("none", "Nothing")]),
    chk("oil-filter-look", "Spin the oil filter off and cut it open. What's inside?",
        "The oil filter catches dirt before it reaches the bearings. Blocked, its bypass opens: the pressure sags with revs and dirty oil goes round.",
        "", "oilFilter", 151, ["engine", "slot:oilFilter"],
        [("clean", "Clean paper"), ("blocked", "Packed solid with sludge")]),
    chk("relief-look", "Unscrew the relief valve's cap and draw out its plunger. Does it move freely?",
        "The relief valve lets oil back to the sump once the pressure is high enough. Stuck open, the pressure never rises with her revs.",
        "spanner", "reliefValve", 152, ["engine", "slot:reliefValve"],
        [("free", "Slides freely and seats"), ("stuck", "Stuck open with sludge")]),
    chk("oil-pump-look", "Drain her oil, drop the sump and look at the oil pump's gears. What are they like?",
        "The oil pump's gears push the oil round. Worn, the oil slips past them, worst when it is hot and thin.",
        "spanner", "oilPump", 153, ["engine", "slot:oilPump"],
        [("good", "Tight in their housing"), ("worn", "Scored, with daylight round them")]),
    chk("sump-look", "Drain her oil, drop the sump and look at the screen on the oil pump's pickup. What's it like?",
        "The pickup draws her oil from the bottom of the sump through a mesh screen. Sludged over, the pump can't draw enough: low pressure hot, worse revved.",
        "spanner", "sump", 154, ["engine", "slot:sump", "slot:oilPump"],
        [("clean", "Clear mesh"), ("sludged", "Caked over with black sludge")]),
    # ---- the engine's health ----
    chk("listen-bottom", "Start her, then put the listening rod low on her block. What do you hear?",
        "The crank turns in big-end bearings on a film of oil. Worn, they knock with every turn, deep down and worse under load.",
        "listeningRod", "engine", 160, ["engine"],
        [("quiet", "An even whirr"), ("knock", "A deep knock with her revs")]),
    chk("listen-top", "Put the listening rod on her rocker cover with her ticking over cold. What do you hear?",
        "Her valves open and close with every turn. One sticking in its guide taps sharply, and its cylinder misses until it warms; worn cam followers leave every valve slack, a clatter all over.",
        "listeningRod", "cylinderHead", 161, ["engine", "slot:cylinderHead"],
        [("quiet", "An even tick"), ("tap", "A sharp light tapping"), ("clatter", "A light clatter from every valve, warm or cold")]),
    chk("listen-exhaust", "With her ticking over, hold a hand near the exhaust's mouth. How does it come?",
        "Each cylinder's exhaust comes in its turn. A burnt exhaust valve leaks: that cylinder's beat is a soft puff, the others' sharp.",
        "", "exhaust", 162, ["engine", "slot:cylinderHead"],
        [("even", "An even beat"), ("puff", "A soft puff on one beat, every turn")]),
    chk("radiator-bubbles", "Cold, take the radiator cap off, start her and watch the water in the neck. What do you see?",
        "The head gasket seals her cylinders from her water passages. Blown, the cylinders' gas is pushed into the water and bubbles up the neck.",
        "", "radiator", 163, ["engine", "slot:cylinderHead", "slot:radiator"],
        [("none", "Still water"), ("bubbles", "Bubbles rising steadily")]),
    # ---- cooling ----
    chk("hose-feel", "Put the thermometer on her top and bottom hoses as she warms, and once she's hot. What do they do?",
        "Her thermostat stays shut until she is warm, then opens to let water through the radiator. Hot, both hoses are hot, the bottom one a little cooler.",
        "thermometer", "hoseTop", 170, ["engine", "slot:thermostat"],
        [("normal", "Both hot once she's warm, the bottom a little cooler"), ("bottom-cold", "The top boiling hot, the bottom cold"), ("never-hot", "Neither ever gets properly hot")]),
    chk("listen-pump", "Put the listening rod on the water pump's body with her running. What do you hear?",
        "The water pump's impeller turns on a bearing behind its pulley. Failed, it whines and grinds and moves hardly any water.",
        "listeningRod", "waterPump", 171, ["engine", "slot:waterPump"],
        [("quiet", "A smooth hum"), ("whine", "A whine and a grind")]),
    chk("belt-give", "Press the fan belt midway between its pulleys. How far does it give?",
        "The fan belt drives the fan, the water pump and the dynamo. Slack, it slips and squeals; snapped, nothing turns.",
        "", "fanBelt", 172, ["engine", "slot:fanBelt"],
        [("good", "About half an inch"), ("slack", "An inch and a half or more"), ("none", "There's no belt: it's snapped")]),
    chk("hose-look", "Once she's been hot, look along her radiator hoses. What do you find?",
        "The hoses carry her water between the engine and the radiator under pressure. Perished rubber weeps once she's hot.",
        "", "hoseTop", 173, ["engine", "slot:hoseTop"],
        [("dry", "Dry and firm"), ("wet", "One wet, soft and cracked")]),
    chk("pump-weep", "Once she's run a while, shine the torch on the water pump's body, below its pulley. What do you see?",
        "The water pump's seal keeps the water off its bearing. Worn, it weeps out of a small tell-tale hole: a wet streak and a drip while she runs.",
        "torch", "waterPump", 174, ["engine", "slot:waterPump"],
        [("dry", "Dry, an old stain at most"), ("weeping", "A wet streak and a drip from the tell-tale hole")]),
    chk("fins-look", "Shine the torch through her radiator's core from the engine side. What do you see?",
        "Air through the radiator's fins carries her heat away. Packed with mud and chaff, little gets through: fine at tick-over, hot working hard.",
        "torch", "radiator", 175, ["engine", "slot:radiator"],
        [("clear", "Light through the fins"), ("packed", "Packed solid with mud and chaff")]),
    # ---- the Morvern Gunner's (Docs/NewVehicles.md N2b) ----
    chk("fuel-pump-listen", "Ignition on, put the listening rod on her fuel pump and crank her. Do you hear it pumping?",
        "The fuel pump lifts fuel from her tank to the carburettor or the filter. An electric one ticks fast as it fills, then slows; a mechanical one clicks with the cam. Dead, it is silent and nothing comes.",
        "listeningRod", "fuelPump", 146, ["engine", "slot:fuelPump"],
        [("pumping", "A steady tick as it pumps"), ("silent", "Nothing at all")]),
    chk("carb-piston", "Air filter off, ticking over: blip the throttle and watch the piston in the carburettor's throat. What does it do?",
        "A constant-depression carburettor's piston rises with her revs on a rubber diaphragm, opening the throat and lifting the needle out of the jet. Split, the piston stays down and she chokes revved.",
        "", "carburettor", 127, ["petrol", "slot:carburettor"],
        [("lifts", "It lifts smartly with the revs"), ("stays", "It stays down, and she coughs")]),
    chk("manifold-look", "With her running, shine the torch on the joint where the exhaust manifold bolts to her head. What do you see?",
        "The exhaust manifold takes her burnt gas from each port to the pipe. A blowing joint chuffs with every beat and leaves black soot round its gasket.",
        "torch", "cylinderHead", 164, ["engine", "slot:cylinderHead"],
        [("clean", "A clean, dry joint"), ("sooty", "Black soot round the joint, chuffing with each beat")]),
]

# fault: (symptoms, the part's teaching line)
SUSPECTS = {
    "deadCoil": (["wont-start"], "The ignition coil turns her battery's volts into the thousands that jump the plug gaps. Dead, there's no spark anywhere."),
    "crackedRotor": (["wont-start"], "The rotor arm spins inside the distributor cap, handing the coil's spark to each plug lead in turn. Cracked, the spark goes to earth."),
    "crackedCap": (["wont-start", "runs-badly"], "The distributor cap holds a post for each plug lead round the rotor. A crack lets the spark track across it to the wrong place."),
    "dirtyPoints": (["wont-start", "runs-badly"], "The contact points open and close to switch the coil, once for each spark. Burnt and pitted, the spark goes weak."),
    "failedCondenser": (["runs-badly", "wont-start"], "The condenser takes the spark that would jump across the opening points. Failed, the spark is weak and the points burn."),
    "timingOut": (["wont-start", "runs-badly", "overheats"], "The distributor's position on the engine sets when each spark comes. Turned late, she's hard to start, gutless and runs hot."),
    "gummedCarb": (["wont-start"], "The carburettor mixes petrol with her air through tiny jets. Left with old petrol, it varnishes up and passes none."),
    "blockedJet": (["runs-badly"], "The carburettor's main jet meters the petrol at speed. A speck in it starves her at load."),
    "stuckFloat": (["runs-badly", "wont-start"], "The carburettor's float shuts the petrol off when the bowl is full. Stuck, it floods her."),
    "badLead": (["runs-badly"], "Each plug lead carries the spark from the cap to one plug. Perished, it sparks to earth and that cylinder never fires."),
    "weakCoil": (["runs-badly"], "The ignition coil's windings are insulated from each other. An old one breaks down as it warms: the spark fades and she cuts out hot."),
    "cloggedAirFilter": (["runs-badly"], "The air filter cleans every breath she takes. Choked with dust, she can't get the air to burn her fuel."),
    "splitIntakeHose": (["runs-badly", "noise"], "The intake hose carries the filtered air into her engine. Split, dirty air gets in past the filter."),
    "weakLiftPump": (["runs-badly"], "The lift pump draws fuel from her tank to the engine. Weak, it can't keep up at full load and she splutters."),
    "blockedGauze": (["runs-badly"], "The gauze in her tank's outlet keeps rust and muck out of her fuel system. Blocked, it starves her."),
    "perishedFuelLine": (["wont-start", "runs-badly"], "The fuel line runs from her tank to her lift pump. Perished, it draws air: she runs, then dies."),
    "dribblingInjector": (["runs-badly"], "Each injector sprays a fine mist of diesel into its cylinder. One that dribbles makes that cylinder miss and smoke."),
    "burntValve": (["runs-badly", "noise"], "Each cylinder's exhaust valve seals it on the squeeze. Burnt, it leaks and the cylinder misses."),
    "stickingValve": (["runs-badly", "noise"], "Her valves slide in guides in the head. One sticking taps from the top and misses cold."),
    "blownHeadGasket": (["overheats", "runs-badly"], "The head gasket seals the head to the block, between the cylinders and round the water passages. Blown, two cylinders lose their squeeze and gas gets in her water."),
    "wornBearings": (["noise", "oil-pressure"], "The big-end bearings let the connecting rods turn on the crank on a film of oil. Worn, they knock and let the pressure go."),
    "wornOilPump": (["oil-pressure"], "The oil pump in her sump pushes oil round her bearings. Worn, its gears slip and the pressure falls."),
    "stuckReliefValve": (["oil-pressure"], "The relief valve caps her oil pressure by letting oil back to the sump. Stuck open, it never rises."),
    "blockedOilFilter": (["oil-pressure"], "The oil filter cleans her oil. Blocked, its bypass opens: pressure sags and dirt goes round."),
    "thermostatShut": (["overheats"], "The thermostat opens to send her water through the radiator once she's warm. Stuck shut, she boils."),
    "thermostatOpen": (["never-warms"], "The thermostat keeps her water in the engine till she's warm. Stuck open, she never warms up."),
    "failedWaterPump": (["overheats", "noise"], "The water pump pushes her water round the engine and radiator. Failed, it whines and she runs hot."),
    "slackFanBelt": (["overheats", "noise", "flat-batteries"], "The fan belt drives her fan, water pump and dynamo. Slack, it slips and squeals: poor charge, hot under load."),
    "snappedFanBelt": (["overheats", "flat-batteries"], "The fan belt drives her fan, water pump and dynamo. Snapped, nothing turns: she boils and doesn't charge."),
    "perishedHose": (["overheats", "on-the-floor"], "Her top and bottom hoses join the engine to the radiator. Perished, they weep water once she's hot."),
    "crushedFuelLine": (["runs-badly"], "The fuel line runs under her from the tank to the lift pump. Crushed flat, fuel squeezes past but not enough at load."),
    "failedInjectionPump": (["wont-start"], "The injection pump meters and squirts fuel to each injector at high pressure. Failed, fuel reaches it but none comes out: she cranks and never fires."),
    "blockedFinalFilter": (["runs-badly"], "The final fuel filter cleans her fuel before the injection pump. Choked, too little gets past and she dies when worked."),
    "leakingWaterPump": (["overheats", "on-the-floor"], "The water pump's seal keeps her water in. Weeping, she drips coolant while she runs and slowly runs low."),
    "blockedRadiatorFins": (["overheats"], "The radiator's fins give her heat to the air. Packed with mud, little air gets through and she runs hot working hard."),
    "blockedPickupScreen": (["oil-pressure"], "The oil pump draws through a screen on its pickup in the sump. Sludged, it can't draw enough and the pressure falls hot."),
    "deadTankPump": (["wont-start"], "The fuel pump lifts fuel from the tank to the engine. Dead, nothing comes: she cranks well and never fires."),
    "splitDiaphragm": (["runs-badly"], "The carburettor's piston rides on a rubber diaphragm and rises with her revs. Split, it stays down: fine at tick-over, no power opened up."),
    "wornCamFollowers": (["runs-badly", "noise"], "The cam followers ride on the camshaft and push the valves open. Worn, every valve lifts short: a clatter from the top and little power revved."),
    "blowingManifold": (["noise"], "The exhaust manifold bolts to the head over a gasket. Blowing, it chuffs with every beat and soots up the joint."),
}


def ok_answers():
    """Every check's ok answer (this file's and every other chart's: the core's, the leaks', the running gear's...)."""
    ok = {}
    others = []
    for f in sorted(os.listdir(os.path.dirname(CORE))):
        if f.endswith('.json') and f != 'engine.json':
            others += json.load(open(os.path.join(os.path.dirname(CORE), f))).get('checks', [])
    for c in CHECKS + others:
        for a in c['answers']:
            if a.get('ok'):
                ok[c['id']] = a['id']
    return ok


def build(expects):
    ok = ok_answers()
    suspects = []
    for fault, (symptoms, part) in SUSPECTS.items():
        seen = expects.get(fault, {})
        exp = {}
        for cid in sorted(seen):
            answers = sorted(seen[cid])
            if answers == [ok.get(cid)]:
                continue
            exp[cid] = answers
        suspects.append({"fault": fault, "symptoms": symptoms, "part": part, "expect": exp})
    return {
        "about": "The fault-finding board's engine chart (fault-finding stage D3, Docs/EngineFaults.md): air, oil pressure, fuel, a petrol engine's ignition, the engine's health and her cooling. Written by Tools/diagnosis/engine_chart.py; each suspect's expect is the truth over every kind and many deals (SimTest engine_chart_test).",
        "symptoms": SYMPTOMS, "checks": CHECKS, "suspects": suspects,
    }


def dump(d):
    lines = ['{', ' "about": %s,' % json.dumps(d['about'])]
    for key in ('symptoms', 'checks', 'suspects'):
        lines.append(' "%s": [' % key)
        lines.append(',\n'.join('  ' + json.dumps(x) for x in d[key]))
        lines.append(' ]' + (',' if key != 'suspects' else ''))
    lines.append('}')
    return '\n'.join(lines) + '\n'


def observed():
    exe = os.path.join(ROOT, 'build', 'simtest', 'Diagnosis', 'engine_chart_test')
    subprocess.run(['cmake', '--build', os.path.join(ROOT, 'build', 'simtest'), '--target', 'engine_chart_test', '-j16'], check=True, stdout=subprocess.DEVNULL)
    out = subprocess.run([exe, '--expects'], cwd=ROOT, check=True, capture_output=True, text=True).stdout
    return json.loads(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    if a.check:
        old = json.load(open(OUT))
        want = build({s['fault']: {c: v for c, v in s['expect'].items()} for s in old['suspects']})
        if dump(want) != open(OUT).read():
            print('engine_chart.py: engine.json is not as it would write it (run python3 Tools/diagnosis/engine_chart.py)')
            sys.exit(1)
        print('engine_chart.py: up to date')
        return
    if not os.path.exists(OUT):
        # (First run: the chart with no expects, so the test can load it and say what's true.)
        open(OUT, 'w').write(dump(build({})))
    exp = observed()
    open(OUT, 'w').write(dump(build(exp)))
    print('engine_chart.py: wrote %s' % os.path.relpath(OUT, ROOT))


if __name__ == '__main__':
    main()
