#!/usr/bin/env python3
"""
The player's diagnosis of every engine fault of fault-finding stage D3 (Docs/EngineFaults.md), written
once here and printed two ways so they can't disagree:

  * Source/DeadIron/Sim/Fix/EngineDiagnosis.inl: the Diagnosis rows (Sim/Fix/Diagnosis.h) the cheat page
    "What's wrong with her?" is made from;
  * Data/Help/Topics/diagnose-<topic>.md: the F1 help's "Diagnosing faults" pages for them, a "## Name"
    per fault (SimTest/Fix/diagnosis_test checks each row has its heading).

    python3 Tools/fix/engine_diagnosis.py [--check]

--check (CI, simtest.yml) fails if either is not as this would write it.
"""
import argparse, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'Tools', 'help'))
from it_not_her import it_not_her  # noqa: E402  (the help calls a vehicle "it"; the game's .inl is drawn through ItNotHer)

# The topics, in the help's order (the section's other topics are 1-40).
TOPICS = {
    'diagnose-ignition': {
        'title': 'A petrol engine\'s ignition', 'order': 22,
        'keywords': 'ignition, spark, no spark, weak spark, coil, ignition coil, condenser, capacitor, points, contact breaker, '
                    'feeler gauge, gap, rotor, rotor arm, distributor, cap, distributor cap, plug lead, HT lead, timing, '
                    'timing light, strobe, spark tester, misfire, cuts out hot, petrol, scout',
        'intro': 'The Scout is a petrol engine: her batteries feed the **coil**, the **points** in her distributor break its '
                 'current to make each spark (the **condenser** stops them arcing), the **rotor arm** under the '
                 '**distributor cap** sends the spark round to each **plug lead**, and the plug fires it. Work along that '
                 'chain with the **spark tester**: clip it on the coil\'s own lead first, then on each plug lead, and crank '
                 'her. A fat blue crack is a good spark, a thin yellow thread a weak one. The **timing light** shows whether '
                 'the sparks come at the right moment, and the **feeler gauges** check the points\' gap. See also '
                 '[[spark-plugs]] and [[diagnose-electrics]].',
    },
    'diagnose-air-fuel': {
        'title': 'Air and fuel supply', 'order': 24,
        'keywords': 'air filter, clogged, choked, black smoke, no power, intake, intake hose, split hose, hiss, lift pump, '
                    'fuel pump, weak pump, gauze, strainer, tank, fuel line, perished, air in the line, cuts out, dies, '
                    'injector, dribbling injector, cut out a cylinder, carburettor, jet, main jet, float, flooding, petrol smell',
        'intro': 'An engine needs clean air and a steady flow of fuel. Black smoke and no power under load point at air or '
                 'fuel; a miss on one cylinder at an injector; dying after a minute at air getting into the fuel. Most of '
                 'these show themselves when she is worked hard: rev her, or take her up a hill. See also '
                 '[[diagnose-fuel]] for a dry tank, air in the line and water in the bowl.',
    },
    'diagnose-oil': {
        'title': 'Oil pressure', 'order': 32,
        'keywords': 'oil pressure, low oil pressure, oil lamp, oil light, oil gauge, test gauge, oil pump, worn pump, relief valve, '
                    'stuck relief valve, oil filter, blocked filter, bearings, big ends, knock, bottom end, listening rod, stethoscope',
        'intro': 'Her oil pump pushes oil through the **oil filter** to her bearings; the **relief valve** lets the excess back '
                 'to the sump so the pressure can\'t run away. The cab\'s gauge shows the pressure, but the **oil pressure gauge** '
                 'screwed into her test port reads it exactly. Read it twice, hot: at tick-over and revved. A sound engine '
                 'holds over 1 bar at tick-over and climbs well over that revved. Check the **dipstick** first: low or worn-out '
                 'oil lowers the pressure too ([[oil-change]]).',
    },
    'diagnose-engine-health': {
        'title': 'Valves, gaskets and bearings', 'order': 34,
        'keywords': 'compression, compression tester, low compression, one cylinder, burnt valve, valve, sticking valve, tapping, '
                    'tick, head gasket, blown gasket, bubbles, radiator bubbles, white smoke, steam, puff, exhaust puff, knock, '
                    'big ends, bearings, listening rod, stethoscope, cylinder head, rocker cover',
        'intro': 'Inside the engine: each cylinder must hold its compression (its valves seat, its head gasket seals) and '
                 'its bearings must be tight. The **compression tester** reads each cylinder in turn: screw it into a plug '
                 'or glow plug hole and crank. The **listening rod** pressed on the engine carries its sounds to your ear: '
                 'a tap from the top is a valve, a deep knock from the bottom a bearing. See also [[diagnose-engine]].',
    },
    'diagnose-cooling': {
        'title': 'Cooling', 'order': 36,
        'keywords': 'cooling, overheating, overheat, runs hot, boils, steam, runs cold, never warms, heater cold, thermostat, '
                    'stuck thermostat, water pump, whine, fan belt, slack belt, squeal, snapped belt, charge lamp, hose, top hose, '
                    'bottom hose, perished hose, thermometer, feel the hoses',
        'intro': 'Her **water pump**, driven by the **fan belt** with her fan and dynamo, pushes water through the engine; '
                 'the **thermostat** keeps it in the engine until it is hot, then lets it through the **top hose** to the '
                 'radiator and back by the **bottom hose**. Run her until the needle is up, then feel both hoses (or read '
                 'them with the **thermometer**): a sound engine has a hot top hose and a warm bottom hose. Press the fan '
                 'belt midway between its pulleys: it should give about half an inch. See also [[diagnose-engine]] for a '
                 'leaking radiator and low water.',
    },
}

# The page's places these take, in this list's order: the places from 26 to 69 the core's own don't (its run
# 10-61 with gaps; the running gear's from 70).
CORE_ORDERS = {10, 11, 20, 21, 22, 23, 24, 25, 30, 31, 32, 33, 40, 50, 51, 52, 53, 54, 55, 56, 60, 61}
# (62-67: the traceable oil leaks', Docs/OilLeaks.md; 70-99 and 500-: the running gear's and special machines'.
# What doesn't fit before 70 goes after the running gear, from 100.)
LEAK_ORDERS = set(range(62, 68))
PLACES = [o for o in range(26, 70) if o not in CORE_ORDERS | LEAK_ORDERS] + list(range(100, 130))

# Each fault: id, name ("## " heading), topic, order on the cheat page (its group), symptom, cheat, checklist, steps.
FAULTS = [
    # ---- ignition: what stops a petrol engine firing ----
    ('deadCoil', 'Dead ignition coil', 'diagnose-ignition', 26,
     'A petrol engine cranks well with the ignition on and never fires: no spark anywhere.',
     'Her ignition coil has failed: it gives no spark at all.',
     ['Spark tester on the coil\'s own lead, cranking: nothing.', 'The multimeter on her batteries: 24 V or more, so it isn\'t them.'],
     ['Order a new ignition coil from the parts book.', 'Bonnet open: undo the old coil with the torque wrench (2), lift it off, fit the new one and do it up.']),
    ('crackedRotor', 'Cracked rotor arm', 'diagnose-ignition', 26,
     'A petrol engine cranks and never fires, though the coil itself sparks.',
     'Her rotor arm is cracked through: the spark goes to earth before it reaches the cap.',
     ['Spark tester on the coil\'s lead: a fat blue spark.', 'Spark tester on any plug lead: nothing at all.'],
     ['Order a new rotor arm from the parts book.', 'Bonnet open: take off the distributor cap, lift the rotor arm off its shaft, push the new one on and put the cap back.']),
    ('dirtyPoints', 'Burnt contact points', 'diagnose-ignition', 27,
     'A petrol engine cranks and won\'t fire, or fires weakly and misses.',
     'Her distributor\'s contact points are burnt and pitted: little or no spark.',
     ['Spark tester on the coil\'s lead: weak or nothing.', 'Cap and rotor off: feeler gauges in the points\' gap: the faces are pitted and the gap closed up.'],
     ['Order new points (a contact set) from the parts book.', 'Cap and rotor off: undo the old points with the torque wrench (2), fit the new set, then put the cap and rotor back.']),
    ('crackedCap', 'Cracked distributor cap', 'diagnose-ignition', 27,
     'A petrol engine misfires all over and is hard to start, worse in the wet.',
     'Her distributor cap is cracked: the spark tracks across the crack to earth.',
     ['Spark tester on the plug leads: weak on all of them, though the coil\'s lead sparks well.', 'Take the cap off and look inside: a fine black track across the crack.'],
     ['Order a new distributor cap from the parts book.', 'Bonnet open: unclip the old cap, fit the new one (the leads come with it) and clip it down.']),
    ('failedCondenser', 'Failed condenser', 'diagnose-ignition', 28,
     'A petrol engine starts poorly and misfires, and her points keep burning.',
     'Her condenser has failed: the spark is thin and the points arc and burn.',
     ['Spark tester on the coil\'s lead: a weak yellow spark, cold or hot.', 'Feeler gauges on the points: clean now, but they burn again within the hour.'],
     ['Order a new condenser from the parts book (and points, if hers are burnt).', 'Cap and rotor off: undo the condenser\'s screw, fit the new one, put the rotor and cap back.']),
    ('timingOut', 'Ignition timing out', 'diagnose-ignition', 29,
     'A petrol engine is slow to catch, gutless, and runs hot.',
     'Her timing has slipped late: each spark comes after the piston has gone over the top.',
     ['Timing light on her crank pulley at tick-over: the mark shows well after the pointer.'],
     ['Run her at tick-over with the timing light on her pulley.', 'Hold Left mouse on her distributor to slacken its clamp and turn it back until the mark lines up; it locks again when you let go.']),
    # ---- air and fuel ----
    ('perishedFuelLine', 'Perished fuel line', 'diagnose-air-fuel', 34,
     'She won\'t start until bled; then she runs a minute or two and dies, and wants bleeding again.',
     'Her fuel line is perished: air creeps into the fuel through its cracks.',
     ['Bleed her and she runs, then dies again.', 'Crack a pipe while she runs: the fuel comes frothy with fine bubbles.', 'Look along the fuel line: cracked rubber, damp with fuel.'],
     ['Order a new fuel line from the parts book.', 'Undo the old line at both ends with the torque wrench (2), fit the new one, then bleed her.']),
    ('gummedCarb', 'Gummed carburettor', 'diagnose-air-fuel', 34,
     'A petrol engine is slow to start and won\'t tick over, though she goes when opened up.',
     'Old fuel has gone to varnish in her carburettor\'s jets.',
     ['She dies at tick-over and runs with her revs up.', 'The fuel flow to the carburettor is good.'],
     ['Order a new carburettor from the parts book.', 'Bonnet open: undo the old carburettor with the torque wrench (2) and fit the new one.']),
    ('blockedGauze', 'Blocked tank gauze', 'diagnose-air-fuel', 35,
     'She ticks over but splutters and dies away under load; bleeding her takes far more strokes than it should.',
     'The gauze strainer in her tank\'s outlet is clogged with rust and muck.',
     ['Crack the pipe at her filter while she runs fast: a weak flow.', 'Bleeding her from dry takes three or four times the usual strokes of the primer.', 'Take the gauze out (under her, at the tank) and look: caked brown.'],
     ['Order a new tank gauze from the parts book (or clean it).', 'Under her: undo the gauze\'s housing with the torque wrench (2), fit the new gauze, do it up, and bleed her.']),
    ('weakLiftPump', 'Weak lift pump', 'diagnose-air-fuel', 35,
     'She ticks over well but splutters and loses power when worked hard.',
     'Her lift pump\'s diaphragm is tired: it can\'t keep up with what she burns at full load.',
     ['Crack the pipe at her filter while she runs fast: a weak flow.', 'Bleeding her takes the usual number of strokes (the gauze is clear).'],
     ['Order a new lift pump from the parts book.', 'Bonnet open: undo the old pump with the torque wrench (2), fit the new one, then bleed her.']),
    ('crushedFuelLine', 'Crushed fuel line', 'diagnose-air-fuel', 35,
     'She starts and ticks over, but splutters and dies away when worked hard.',
     'Her fuel line is crushed flat where it runs under her: fuel squeezes past, but not enough at load.',
     ['Crack the pipe at her filter while she runs fast: a weak flow.', 'The tank gauze is clean.', 'Undo the fuel line and look along it: squashed flat in one place.'],
     ['Order a new fuel line from the parts book.', 'Undo the old line at both ends with the torque wrench (2), fit the new one, then bleed her.']),
    ('failedInjectionPump', 'Failed injection pump', 'diagnose-air-fuel', 35,
     'She cranks well but never fires, and no smoke comes from her stack, though she is bled and the stop is in.',
     'Her injection pump has failed inside: fuel reaches it but none goes on to the injectors.',
     ['Bleed her at the filter: solid fuel, no air.', 'The stop lever on the pump moves with the knob.', 'Crack an injector\'s pipe union and have her cranked: nothing comes out.'],
     ['Order a new injection pump from the parts book.', 'Bonnet open: undo the old pump with the torque wrench (2), fit the new one, then bleed her.']),
    ('blockedFinalFilter', 'Blocked final fuel filter', 'diagnose-air-fuel', 35,
     'She starts and ticks over, but has no power and dies when worked hard.',
     'Her final fuel filter\'s element is choked: a good flow reaches it, too little gets past.',
     ['Crack the pipe at her filter while she runs fast: a strong flow (so the pump, gauze and line are good).', 'Undo the filter\'s bowl and look at the element: dark brown and choked.'],
     ['Order a new fuel filter from the parts book.', 'Bonnet open: undo the old filter with the torque wrench (2), fit the new one, then bleed her.']),
    ('deadTankPump', 'Dead fuel pump', 'diagnose-air-fuel', 35,
     'She cranks well and never fires; no tick from the fuel pump with the ignition on.',
     'Her electric fuel pump has stopped.',
     ['The listening rod on the fuel pump, ignition on, cranking: silent.', 'Crack the pipe at the carburettor: nothing comes, though the tank has fuel.', 'The spark tester shows a fat blue spark.'],
     ['Order a new fuel pump from the parts book.', 'Undo the old pump with the torque wrench (2), fit the new one, then crank her until she fires.']),
    ('stuckFloat', 'Flooding carburettor', 'diagnose-air-fuel', 36,
     'A petrol engine smells strongly of petrol, smokes black, and won\'t start hot.',
     'Her carburettor\'s float is stuck: petrol keeps flowing in and floods her.',
     ['Look at the carburettor: wet with petrol, dripping.', 'Black smoke at the stack.'],
     ['Order a new carburettor from the parts book.', 'Bonnet open: undo the old carburettor with the torque wrench (2) and fit the new one.']),
    ('blockedJet', 'Blocked main jet', 'diagnose-air-fuel', 36,
     'A petrol engine ticks over sweetly but coughs and has no power when opened up.',
     'Her carburettor\'s main jet is part blocked.',
     ['The fuel flow to the carburettor is strong.', 'No spark trouble: the spark tester shows a fat blue spark.', 'The carburettor is dry, not flooding.'],
     ['Order a new carburettor from the parts book.', 'Bonnet open: undo the old carburettor with the torque wrench (2) and fit the new one.']),
    ('splitDiaphragm', 'Split carburettor diaphragm', 'diagnose-air-fuel', 36,
     'A petrol engine ticks over and pulls away, but chokes and has no power when opened up.',
     'The rubber diaphragm on her carburettor\'s piston is split: the piston no longer rises with her revs.',
     ['Air filter off, ticking over, blip the throttle: the piston in the throat stays down.', 'The main jet is clear and the fuel flow strong.'],
     ['Order a new carburettor from the parts book.', 'Bonnet open: undo the old carburettor with the torque wrench (2) and fit the new one.']),
    ('dribblingInjector', 'Dribbling injector', 'diagnose-air-fuel', 37,
     'A diesel knocks and misses on one cylinder and puffs black smoke.',
     'One of her injectors dribbles fuel instead of spraying it.',
     ['At tick-over, crack each injector\'s pipe nut in turn with the torque wrench (2): every good one makes her revs drop; the bad one makes no difference.', 'Compression is good on that cylinder (so it isn\'t a valve).'],
     ['Order a new injector from the parts book.', 'Bonnet open: undo the bad injector with the torque wrench (2), fit the new one, do it up, and bleed her.']),
    ('badLead', 'Bad plug lead', 'diagnose-ignition', 38,
     'A petrol engine runs lumpy, missing on one cylinder.',
     'One of her plug leads has broken down inside.',
     ['Spark tester on each plug lead in turn, cranking: all spark but one.', 'Pull each plug lead in turn at tick-over: the bad one makes no difference.'],
     ['Order a new plug lead from the parts book.', 'Bonnet open: pull the bad lead off the plug and the cap and push the new one on.']),
    ('weakCoil', 'Weak ignition coil', 'diagnose-ignition', 38,
     'A petrol engine starts well cold, then misfires and cuts out once she is warm; cooled, she goes again.',
     'Her ignition coil is breaking down: hot, its spark fades.',
     ['Spark tester on the coil\'s lead, cold: a good spark.', 'The same once she is hot (or has just cut out): weak or nothing.'],
     ['Order a new ignition coil from the parts book.', 'Bonnet open: undo the old coil with the torque wrench (2) and fit the new one.']),
    ('cloggedAirFilter', 'Clogged air filter', 'diagnose-air-fuel', 39,
     'She ticks over well but blows black smoke and has no power under load.',
     'Her air filter is choked with dust and chaff.',
     ['Black smoke when she is revved or worked.', 'Take the air filter off by hand and look: the element is black.', 'Run her a moment with the filter off: the smoke clears and the power comes back.'],
     ['Order a new air filter from the parts book.', 'Bonnet open: take the old filter off by hand and put the new one on.']),
    ('splitIntakeHose', 'Split intake hose', 'diagnose-air-fuel', 39,
     'A hiss from the air intake when she runs; in time she smokes and loses compression.',
     'The hose between her air filter and engine is split: dirty air gets in past the filter.',
     ['The listening rod on the air filter and hose: a hiss of air.', 'Look at the hose: a split in it.'],
     ['Order a new intake hose from the parts book.', 'Bonnet open: undo the old hose\'s clips with the screwdriver (3) and fit the new one.']),
    # ---- the engine's health ----
    ('burntValve', 'Burnt valve', 'diagnose-engine-health', 41,
     'She misses steadily on one cylinder, with a puff at the exhaust each time round.',
     'One of her exhaust valves is burnt: that cylinder can\'t hold its compression.',
     ['Compression tester in each plug or glow plug hole: one cylinder far down, the rest good.', 'Cutting that cylinder out makes no difference.', 'The listening rod at the exhaust: a puff each time round.'],
     ['Order a reconditioned cylinder head from the parts book.', 'In the shed: rocker cover off, then the head (the crane or hoist), the new head on and its bolts torqued in order.']),
    ('blownHeadGasket', 'Blown head gasket', 'diagnose-engine-health', 41,
     'She misses on two cylinders side by side, runs hot, and steams white.',
     'Her head gasket has blown between two cylinders.',
     ['Compression tester: two neighbouring cylinders low, the rest good.', 'Radiator cap off with her running: bubbles rising in the neck.'],
     ['Order a reconditioned cylinder head (with a new gasket set) from the parts book.', 'In the shed: rocker cover off, then the head, the new one on and its bolts torqued in order.']),
    ('stickingValve', 'Sticking valve', 'diagnose-engine-health', 42,
     'A sharp tapping from the top of the engine and a miss while she\'s cold; warm, it eases.',
     'A valve is sticking in its guide.',
     ['The listening rod on the rocker cover: a sharp tap.', 'Compression is good on every cylinder.'],
     ['Bonnet open: take off the rocker cover with the torque wrench (2).', 'Penetrating oil (6) on the valve stems: the sticking one frees.', 'Put the rocker cover back and do it up.']),
    ('wornCamFollowers', 'Worn cam followers', 'diagnose-engine-health', 42,
     'A light clatter from the top of the engine, warm or cold, and little power revved.',
     'Her cam followers are worn: every valve lifts short.',
     ['The listening rod on the rocker cover: a clatter from every valve, not one sharp tap.', 'Compression is good on every cylinder.'],
     ['Order a new engine from the parts book.', 'In the shed: take off the engine\'s fittings, then lift the old engine out with the engine crane and the new one in.']),
    ('blowingManifold', 'Blowing exhaust manifold', 'diagnose-engine-health', 42,
     'A chuffing tick from the engine bay with each beat, loudest cold, and a smell of exhaust under the bonnet.',
     'Her exhaust manifold blows at its joint with the head.',
     ['Running, the torch on the manifold\'s joint at the head: black soot round it, chuffing with each beat.', 'At the tailpipe the beat is even (no burnt valve).'],
     ['Order a new cylinder head from the parts book (the manifold and its gasket come on it).', 'Let her cool. Bonnet open: take off the rocker cover, undo the head with the torque wrench (2), fit the new one and put the cover back.']),
    ('wornBearings', 'Worn big ends', 'diagnose-engine-health', 43,
     'A deep knock from the bottom of the engine that follows her revs and gets worse under load; low oil pressure hot.',
     'Her big-end bearings are worn out.',
     ['The listening rod low on the block: a heavy knock.', 'The oil pressure gauge hot: low at tick-over.'],
     ['Order a new engine from the parts book.', 'In the shed: take off the engine\'s fittings, then lift the old engine out with the engine crane and the new one in.']),
    # ---- oil pressure ----
    ('wornOilPump', 'Worn oil pump', 'diagnose-oil', 44,
     'Her oil lamp flickers at tick-over when hot and the gauge reads low everywhere.',
     'Her oil pump\'s gears are worn.',
     ['Dipstick: full of clean oil.', 'The oil pressure gauge hot: low at tick-over and still low revved.', 'The listening rod low on the block: no knock (so it isn\'t her bearings).'],
     ['Order a new oil pump from the parts book.', 'Under her: undo the old pump with the torque wrench (2) and fit the new one.']),
    ('stuckReliefValve', 'Stuck relief valve', 'diagnose-oil', 44,
     'Her oil pressure is fine at tick-over but never rises when she is revved.',
     'Her oil pressure relief valve is stuck open.',
     ['The oil pressure gauge hot: good at tick-over, low revved.', 'The oil filter is clean.'],
     ['Order a new relief valve from the parts book.', 'Undo the old valve from the block with the torque wrench (2) and screw the new one in.']),
    ('blockedOilFilter', 'Blocked oil filter', 'diagnose-oil', 45,
     'Her oil pressure sags as she is revved.',
     'Her oil filter is blocked: its bypass opens and dirty oil goes round her.',
     ['The oil pressure gauge: good at tick-over, low revved.', 'Take the oil filter off by hand and look inside: thick black sludge.'],
     ['Order a new oil filter from the parts book.', 'Take the old filter off by hand and screw the new one on (a little oil may run out: the drain tub underneath).']),
    ('blockedPickupScreen', 'Sludged oil pickup', 'diagnose-oil', 45,
     'Her oil pressure is low once she is hot, and falls further when she is revved, though her oil looks clean.',
     'The mesh screen on her oil pump\'s pickup is caked with sludge: the pump can\'t draw enough oil.',
     ['The oil pressure gauge, hot: low.', 'The oil filter and relief valve are clean and free.', 'Drain her oil, drop the sump and look at the pickup: its screen caked over.'],
     ['Order a new sump from the parts book (its pickup screen comes clean).', 'Drain her oil into the drain tub, undo the sump with the torque wrench (2), fit the new one and fill her with oil.']),
    # ---- cooling ----
    ('snappedFanBelt', 'Snapped fan belt', 'diagnose-cooling', 57,
     'Her charge lamp stays on, the needle climbs fast, and nothing turns at the front of her engine.',
     'Her fan belt has snapped.',
     ['Look at the front of the engine: no belt on the pulleys (the pieces lie under her).'],
     ['Order a new fan belt from the parts book.', 'Bonnet open: take the fan off with the torque wrench (2), fit the belt round the pulleys, and put the fan back.']),
    ('thermostatShut', 'Thermostat stuck shut', 'diagnose-cooling', 57,
     'She boils within a few minutes of starting, even standing.',
     'Her thermostat is stuck shut: no water reaches the radiator.',
     ['Run her until the needle is up, then feel the hoses (or the thermometer): the top hose scalding, the bottom hose cold.', 'The fan belt is tight.'],
     ['Order a new thermostat from the parts book.', 'Let her cool. Bonnet open: undo the thermostat housing with the torque wrench (2), fit the new thermostat and do it up. Top up her water.']),
    ('failedWaterPump', 'Failed water pump', 'diagnose-cooling', 58,
     'She runs hot, and there is a whine and grind from the front of the engine.',
     'Her water pump\'s impeller has rotted and its bearing is going.',
     ['The listening rod on the water pump: a whine.', 'Feel the hoses hot: both hot, the bottom hardly cooler (the water barely moves).', 'The fan belt is tight.'],
     ['Order a new water pump from the parts book.', 'Let her cool. Take the fan off, then undo the pump with the torque wrench (2), fit the new one and put the fan back. Top up her water.']),
    ('leakingWaterPump', 'Weeping water pump', 'diagnose-cooling', 58,
     'Her water level keeps going down and there is a drip under the front of her engine while she runs; in time she runs hot.',
     'Her water pump\'s seal is worn and weeps from its tell-tale hole.',
     ['Run her a while, then shine the torch on the water pump below its pulley: a wet streak and a drip.', 'The hoses are dry and firm.', 'The listening rod on the pump: a smooth hum (its bearing is good).'],
     ['Order a new water pump from the parts book.', 'Let her cool. Take the fan off, then undo the pump with the torque wrench (2), fit the new one and put the fan back. Top up her water.']),
    ('slackFanBelt', 'Slack fan belt', 'diagnose-cooling', 58,
     'A squeal when she is revved, a poor charge, and she gets hot when worked hard.',
     'Her fan belt is slack and glazed, and slips.',
     ['Press the belt midway between its pulleys: it gives an inch or more (half an inch is right).'],
     ['Order a new fan belt from the parts book.', 'Bonnet open: take the fan off with the torque wrench (2), take the old belt off, fit the new one and put the fan back.']),
    ('perishedHose', 'Perished radiator hose', 'diagnose-cooling', 59,
     'Water drips from the front of her once she is hot, and her water slowly goes down.',
     'One of her radiator hoses is perished and weeps under pressure.',
     ['Run her hot and look at both hoses: one wet, its rubber cracked.', 'The radiator itself is dry.'],
     ['Order a new hose from the parts book (top or bottom).', 'Let her cool. Undo the hose\'s clips with the screwdriver (3), fit the new hose and top up her water.']),
    ('blockedRadiatorFins', 'Blocked radiator fins', 'diagnose-cooling', 59,
     'She is fine at tick-over but runs hot when worked hard, though her water is full.',
     'Her radiator\'s fins are packed with mud and chaff: little air gets through them.',
     ['Shine the torch through the radiator from the engine side: no light through the fins.', 'The fan belt is tight and the hoses both get hot.'],
     ['Order a new radiator from the parts book.', 'Let her cool and drain her water. Bonnet open: undo the hoses and the radiator with the torque wrench (2), fit the new one, and fill her water.']),
    ('thermostatOpen', 'Thermostat stuck open', 'diagnose-cooling', 59,
     'She never warms up properly: the needle sits low and the heater blows cool.',
     'Her thermostat is stuck open: her water goes through the radiator from cold.',
     ['After a good run, the temperature gauge still reads low.', 'Feel the hoses: the top and bottom both only warm.'],
     ['Order a new thermostat from the parts book.', 'Bonnet open: undo the thermostat housing with the torque wrench (2), fit the new thermostat and do it up.']),
]


def c_str(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'


def inl():
    assert len(FAULTS) <= len(PLACES), 'more engine faults than free places on the page'
    out = ['// GENERATED by Tools/fix/engine_diagnosis.py: do not edit (edit the script and run it).',
           '// The player\'s diagnosis of each engine fault of fault-finding stage D3 (Docs/EngineFaults.md).',
           '// Included by Diagnosis.cpp; AddEngineDiagnoses is called at the end of MakeDiagnoses.',
           'namespace DeadIronFix', '{', 'void AddEngineDiagnoses(std::vector<Diagnosis>& L)', '{']
    # (Each its own place on the page, in this list's order: two at one Order would come out either way.)
    for i, (fid, name, topic, order, symptom, cheat, check, steps) in enumerate(FAULTS):
        out.append('\tL.push_back({%s, %s, %s, %d,' % (c_str(fid), c_str(name), c_str(topic), PLACES[i]))
        out.append('\t\t%s,' % c_str(symptom))
        out.append('\t\t%s,' % c_str(cheat))
        out.append('\t\t{' + ',\n\t\t\t'.join(c_str(s) for s in steps) + '}});')
    out += ['}', '} // namespace DeadIronFix', '']
    return '\n'.join(out)


def topic(tid):
    t = TOPICS[tid]
    lines = ['---', 'id: ' + tid, 'title: ' + t['title'], 'section: Diagnosing faults', 'order: %d' % t['order'],
             'keywords: ' + t['keywords'], 'covers: Docs/EngineFaults.md', '---',
             '<!-- GENERATED by Tools/fix/engine_diagnosis.py: edit the script, not this file. -->',
             t['intro'], '']
    for fid, name, top, order, symptom, cheat, check, steps in FAULTS:
        if top != tid:
            continue
        lines += ['## ' + name, '', '**What she does:** ' + symptom, '', '**Checklist**']
        lines += ['- ' + c for c in check]
        lines += ['', '**Fix**']
        lines += ['%d. %s' % (i + 1, s) for i, s in enumerate(steps)]
        lines += ['']
    return '\n'.join(lines).rstrip() + '\n'


def plan():
    files = {os.path.join(ROOT, 'Source', 'DeadIron', 'Sim', 'Fix', 'EngineDiagnosis.inl'): inl()}
    for tid in TOPICS:
        files[os.path.join(ROOT, 'Data', 'Help', 'Topics', tid + '.md')] = it_not_her(topic(tid))
    return files


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    stale = []
    for path, text in plan().items():
        old = open(path, encoding='utf-8').read() if os.path.exists(path) else None
        if old == text:
            continue
        stale.append(os.path.relpath(path, ROOT))
        if not a.check:
            with open(path, 'w', encoding='utf-8') as f:
                f.write(text)
    if a.check:
        if stale:
            print('engine_diagnosis.py: not as it would write them (run python3 Tools/fix/engine_diagnosis.py):\n  ' + '\n  '.join(stale))
            sys.exit(1)
        print('engine_diagnosis.py: up to date')
        return
    print('engine_diagnosis.py: %d files written' % len(stale))


if __name__ == '__main__':
    main()
