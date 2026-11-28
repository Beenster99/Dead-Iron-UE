import { CONFIG } from '../config';
import { specOf } from './specs';
import { drownOpen } from './engine';
import { placeOf } from './parts';
import { airInLine, starterOf, starterOn, waterInFuel } from './systems';
import { faultIn, ownPart, partIn, partOf } from './catalogue';
import { chokeWanted, isPetrol, tooRich } from './ignition';

/** The kinds whose bonnet is one lid (sim/parts.ts places drawn `lid`). */
const CARS: Record<string, boolean> = { scout: true, wayfarer: true, thane: true, colossus: true };
import type { TruckState, WorldState } from './world';

/**
 * The old mechanic's opinion (owner, Nov 2026, after she boiled and stopped on him: "I have no
 * idea to figure out what the problem was ... maybe there should be some kind of cheat mode").
 *
 * The game itself never says what is wrong: the gauges, the smoke and the sound are the
 * readouts. This is the cheat, and you have to ask for it. It reads the truck's real state
 * and says, in the order a mechanic would think of them, the one thing most in the way now:
 * what to notice, and what to do about it. Ask again after you have done it.
 */
export function mechanicHint(t: TruckState, world: WorldState): { notice: string; todo: string } {
  const s = t.systems;
  const e = t.engine;
  const T = specOf(t);
  const K = T.cooling;
  const E = T.engine;
  const F = T.fuelSystem;
  const boosterOn = Object.values(world.items).some((b) => b.kind === 'booster' && b.place === 'fitted' && (b.on ?? t.id) === t.id);
  // (How upright she is: 1 on her wheels, 0 on her side.)
  if (1 - 2 * (t.quat[0] * t.quat[0] + t.quat[2] * t.quat[2]) < 0.5)
    return {
      notice: 'She is on her side. Nothing else matters until she is back on her wheels.',
      todo: "Bring the other truck round to the side her wheels are on, a cable's length off. Take its winch hook to her high side (the chassis rail, or the edge of the cab roof) and wind in until she drops onto her wheels. Then look to her fuel: lying over lets air into the line.",
    };
  // Her engine out, or in but loose on its mounts (run 2, P7: an engine swap by crane).
  const open = T.cabTilt ? 'her cab tipped' : CARS[t.spec] ? 'her bonnet up' : 'both bonnet side panels up and the bonnet top off';
  // Her gearbox out (run 2, P8): it goes in before her engine, behind where the engine sits.
  if (t.gone.includes('gearbox')) {
    const heavy = (partOf(ownPart(t.spec, 'gearbox') ?? '')?.mass ?? 0) > CONFIG.parts.handMost;
    const engineIn = !t.gone.includes('engine');
    const where = engineIn ? ' (her engine has to come out first: it is in the way)' : ', in behind where her engine sits,';
    return {
      notice: 'There is no gearbox in her: nothing drives her wheels.',
      todo: heavy
        ? `A gearbox of her size (from the board, or out of another truck) goes in on a crane: the Drover's hook on the lifting eye on top of its case. Swing it over her${where} and let it down onto its place. Then its four bolts in with the spanner.${engineIn ? '' : ' Her engine after it.'}`
        : `A gearbox of her size (from the board, or out of another truck) is light enough for two hands: lift it in${where} onto its place. Then its four bolts in with the spanner.${engineIn ? '' : ' Her engine after it.'}`,
    };
  }
  if (t.gone.includes('engine'))
    return {
      notice: 'There is no engine in her.',
      todo: `An engine of her size (from the board, or out of another truck) is a crane's job: the Drover's hook on its lifting eye, on top of it. Lift it, swing it over her with ${open}, and let it down slowly onto her mounts while someone guides it by hand. Then its four bolts in with the spanner.`,
    };
  const mounts = placeOf(t.spec, 'engine');
  if (mounts && (t.unbolted?.engine ?? 0) !== 0)
    return {
      notice: 'Her engine is loose on its mounts: some of its four bolts are out.',
      todo: `The spanner on the mounting bolts, low on the sides of the block (${open}). All four out, a crane's hook on its lifting eye takes it out of her; all four in, and she can be started.`,
    };
  if (placeOf(t.spec, 'gearbox') && (t.unbolted?.gearbox ?? 0) !== 0)
    return {
      notice: 'Her gearbox is loose: some of the four bolts on the sides of its case are out.',
      todo: `The spanner on its bolts, low on its case behind the engine. All four in, and she drives again.`,
    };
  if (e.running && t.gear !== 0 && t.throttle > 0.2 && Math.abs(t.speed) < 0.4 && t.wheels.filter((w) => w.contact && w.sink > 0.3).length >= 2)
    return {
      notice: 'She is down to her axles and going nowhere: more throttle only digs her deeper.',
      todo: 'Ease off. She will not drive out of this. Another truck on firm ground, its winch hook on her tow hook, and draw her out the way she went in, helping gently with her own wheels in low range. Or her own winch, if there is a tree ahead of her.',
    };
  {
    const names = t.wheels.length > 4 ? ['front left', 'front right', 'middle left', 'middle right', 'rear left', 'rear right'] : ['front left', 'front right', 'rear left', 'rear right'];
    // (A big truck's tyres let down on purpose by her AIR lever are no trouble: only below what the system goes to.)
    const C = specOf(t).ctis;
    // Her wheels as parts (run 2, P5): one off her, one with no tyre or broken (the spare), one perished.
    const spare = 'The jack (in her kit) under that axle end; the spanner on the wheel\'s nuts first, while she stands on it; then pump the jack up until the wheel is clear, take the nuts out, lift the wheel off, put the spare on (a sound wheel of her size: off another truck, or from the board), the nuts back in, and let the jack down.';
    const gone = t.wheels.map((_, i) => (t.gone?.includes(`wheel${i}`) ? names[i] : '')).filter(Boolean);
    if (gone.length) return { notice: `Her ${gone.join(' and ')} wheel is off her: that corner is on its brake drum.`, todo: 'A wheel of her size on it, the nuts in, the jack let down and taken away.' };
    const bad = t.wheels.map((_, i) => (faultIn(t, `wheel${i}`, 'noTyre') > 0.5 ? `${names[i]} wheel has no tyre on it: she is on the bare rim` : faultIn(t, `wheel${i}`, 'broken') > 0.5 ? `${names[i]} wheel is broken: its rim cracked and buckled, it holds no air` : '')).filter(Boolean);
    if (bad.length) return { notice: `Her ${bad[0]}.`, todo: spare };
    const jacked = Object.keys(t.jacks ?? {}).length;
    if (jacked && e.running && t.gear !== 0) return { notice: 'She is still up on the jack.', todo: 'Let it down (hold the click on it, or the trigger) and take it away before you drive.' };
    const perished = t.wheels.map((w, i) => (faultIn(t, `wheel${i}`, 'perished') > 0.2 && w.pressure < 0.85 ? names[i] : '')).filter(Boolean);
    if (perished.length) return { notice: `Her ${perished[0]} tyre keeps going down, however often it is pumped up: it is perished, cracked all round its walls.`, todo: `Pump it up to get her home, and again on the way (the tyre gauge says how fast it goes); or change the wheel for a sound one. ${spare}` };
    const down = t.wheels.map((w, i) => (w.pressure < (C ? C.floor - 0.03 : 0.7) ? names[i] : '')).filter(Boolean);
    if (down.length && C)
      return {
        notice: `She is down on her ${down.join(' and ')} tyre${down.length > 1 ? 's' : ''}, lower than her air system would let them go.`,
        todo: 'Run the engine and put the AIR lever to pump up: her compressor fills them from the cab. Or the foot pump at the wheel.',
      };
    if (down.length)
      return {
        notice: `She is down on her ${down.join(' and ')} tyre${down.length > 1 ? 's' : ''}: she sits low on that corner, steers heavily and drags.`,
        todo: 'The foot pump from your backpack: put its hose to the wheel and pump until she stands level.',
      };
    // (Her handbrake, `slackHandbrake`: said when she is found or asked about standing.)
    if (faultIn(t, 'axleRear', 'slack') > 0.3)
      return {
        notice: 'Her handbrake lever comes right up and hardly bites: its shoes are worn and the cable has stretched. On any slope she will roll away with it on.',
        todo: 'Chock a wheel first: a ramp with its tall end against the tyre on the downhill side, or a plank wedged there. Then under her, behind the transfer box, the adjuster on the handbrake drum: the spanner on it, a few turns, until the lever holds her.',
      };
    if (e.running && t.gear !== 0 && t.throttle > 0.2 && t.wheels.some((w) => w.seized > 0.3))
      return { notice: 'A rear brake has rusted on: that wheel is being dragged, not turning freely.', todo: 'Low range, and drive her forward and back a few lengths: it wears free. Mind the heat.' };
  }
  if (t.carried) return { notice: 'She is on the lorry: the lorry carries her, so her wheels will not turn until she is let go. Her engine still runs and stops as you ask. With her handbrake off she is only held while the lorry is slow; on, or with a strap over each wheel, she stays put at any speed.', todo: 'To take her off: lorry stopped, ramps down, her handbrake off and the straps off her wheels; then drive her back down the ramps (reverse, if she went up nose first), or pay the deck winch out.' };
  if (t.parts.tarp) return { notice: 'She is still under her tarpaulin.', todo: 'Take hold of it and pull it off.' };
  if (t.gone?.includes('radiator'))
    return {
      notice: 'She has no radiator: there is nothing to hold her water, and she will boil in a minute or two if she is run.',
      todo: 'Put one of her size in (off another truck that takes it, or a new one from the board in the barn), bolt it on with the spanner, then take its cap off and fill it from a can of water.',
    };
  if (e.seized || s.temp >= K.boilAt)
    return {
      notice: `She has boiled: the temperature gauge is hard over (${Math.round(s.temp)} C) and there is steam at the radiator. ${s.coolant < 0.9 ? 'She was low on water.' : 'She was labouring: worked hard with her revs low for too long. Change down and keep her revs up.'}`,
      todo: 'Leave her stopped until the gauge comes back to the middle. Then take the radiator cap off (top of the radiator, at the front) and fill her from the can of water on the bench.',
    };
  // (A radiator that leaks, and water in the filter's bowl: run 2, P2.)
  const leaking = !t.gone?.includes('radiator') && faultIn(t, 'radiator', 'leak') > 0.05;
  const leakTodo = (T.cabTilt ? 'Tip her cab' : 'Look under her nose') + ': water drips from the bottom of the radiator. Change it for a sound one of her size (off another truck, or from the board in the barn) and fill it; or carry water and keep topping her up, and nurse her home on the WATER gauge.';
  const bowl = T.cabTilt ? 'Tip her cab: under the fuel filter, on her left,' : CARS[t.spec] ? 'Bonnet up: under the fuel filter, on her left,' : 'Left bonnet panel up: under the fuel filter';
  // A gummed carburettor (run 3, S3): slow to fill and fire, and will not idle.
  if (isPetrol(T) && faultIn(t, 'carburettor', 'gummed') > 0.2 && (e.running || e.rpm > 60))
    return {
      notice: e.running ? 'She will not idle: she misses and dies at tick-over, though she runs if you keep her opened up. Her carburettor is gummed up: old fuel gone to varnish in its jets.' : 'She turns and has her spark, but she is slow to fill her carburettor and slow to fire: it is gummed up with old fuel.',
      todo: 'Her carburettor off (bonnet up, two bolts, the spanner), into the parts washer in the barn until it is clean, then rebuilt with a carburettor kit from the shelves (its jets and gaskets). Or a new one from the board.',
    };
  // A tracked vehicle's tracks (run 4, H2).
  for (const [slot, side] of [['trackL', 'left'], ['trackR', 'right']] as const) {
    if (faultIn(t, slot, 'broken') > 0)
      return {
        notice: `Her ${side} track has parted: a link has broken and the track lies off her. She goes on the other, but will not answer her steering.`,
        todo: `A spare track link and its pin (the barn's shelves; a tank carries some): hold it at the break in her ${side} track and fit it. Then the track is whole but still off her: ask me again.`,
      };
    if (faultIn(t, slot, 'thrown') > 0)
      return t.slack?.on[slot === 'trackL' ? 0 : 1]
        ? { notice: `Her ${side} track is off its sprocket, and its tensioner is slack: ready to go back on.`, todo: 'Start her, first gear, and creep her dead straight at a walking pace for a few yards: the sprocket takes the track up. You will hear it seat. Then do the tensioner up again before you turn her.' }
        : { notice: `Her ${side} track has ridden off its sprocket: that side drives nothing, so she will not answer her steering, and her brakes slew her round.`, todo: `Slacken that track's tensioner: the big nut by the idler wheel at her ${side} front corner, with the spanner. Then ask me again.` };
    if (t.slack?.on[slot === 'trackL' ? 0 : 1])
      return { notice: `Her ${side} track's tensioner is backed off: the track hangs slack.`, todo: 'Do it up again with the spanner (the nut by the idler wheel at her front corner) before she is turned: a slack track comes off in a turn.' };
    if (faultIn(t, slot, 'seized') > 0)
      return {
        notice: `One of her ${side} road wheels is not turning: its bearing has rusted solid, and the track is being dragged over it. She labours, and that wheel stands still while the others turn.`,
        todo: `Penetrating oil on that wheel's hub (the middle road wheel on her ${side} side), two or three squirts.`,
      };
  }
  if (faultIn(t, 'gearbox', 'jammed') > 0)
    return {
      notice: 'The gear lever will not go into any gear: it is solid, however you push it. The gear selector on top of the gearbox has rusted.',
      todo: 'Penetrating oil on the selector (under her, on top of the gearbox: crouch by her side), give it a moment, then work the gear lever, again and again, until it frees.',
    };
  if (e.running && faultIn(t, 'gearbox', 'stripped') > 0)
    return {
      notice: 'She revs in gear and goes nowhere, and the gearbox rattles: its teeth are stripped. Nothing drives her, in any gear.',
      todo: "A new gearbox is a workshop job, not one for out here. Get her home another way: the Carrier to winch her onto its deck, or a tow on a rope or a winch cable, in neutral. In the barn: her engine out, then her gearbox (four bolts on the sides of its case), a new one from the board in its place, and her engine back.",
    };
  if (e.running) {
    // (The oil change, change set 233: running open, she pumps it out four times as fast.)
    if (s.sumpOpen || s.filterOff) return { notice: `Stop her! Her ${s.sumpOpen ? 'sump plug is out' : 'oil filter is off'} and she is pumping her oil out onto the ground.`, todo: 'Pull the stop knob. Her sump plug back in with the spanner (low on the sump, under the engine), a new oil filter on if hers is off, then fill her at the oil filler.' };
    if (waterInFuel(t) > 0)
      return {
        notice: 'She runs rough, missing and puffing white, and dies when you ask her to work. There is water in her fuel.',
        todo: `${bowl} is a glass bowl: the clear layer at its bottom is water. Open the drain tap under it by hand until amber fuel runs, shut it, then bleed the air out at the filter's screw and prime.`,
      };
    if (tooRich(t)) return { notice: 'She runs lumpy and puffs black: she is warm and her choke is still out.', todo: 'Push the choke back in.' };
    if (isPetrol(T) && faultIn(t, 'distributor', 'cap') > 0.1) return { notice: 'She runs, but rough, missing in spells: the spark is going to earth through a cracked distributor cap.', todo: 'Change the distributor when you can.' };
    if (faultIn(t, 'engine', 'compression') > 0.3) return { notice: 'She runs, but she is weak on the hills, smokes grey and is drinking oil: a worn engine, low on compression.', todo: 'Keep an eye on the dipstick and top her up. Warm, she will start again; cold, she wants the spray. A new engine is the cure.' };
    if (leaking && s.coolant < 0.9) return { notice: `She is losing water${s.temp > 90 ? ', fast now she is hot' : ''}: the radiator leaks.`, todo: leakTodo };
    if (s.temp > 97)
      return {
        notice: `She is running hot (${Math.round(s.temp)} C) and climbing.`,
        todo: s.coolant < 0.9 ? 'Ease off, or stop and let her tick over. She wants water: radiator cap off, fill her from the can on the bench.' : 'She is labouring: change down so her revs come up, or ease off. Her water is full: an old radiator, a worn engine or low oil make her run hotter.',
      };
    if (airInLine(T, s) > 0) return { notice: 'She hunts: the revs wander up and down. There is still air in the fuel line.', todo: 'Open the bleed screw on the fuel filter with the spanner and pump the primer until the fuel runs solid, with no froth. Then shut the screw.' };
    if (s.health < 0.5) return { notice: 'She runs, but on old batteries that will not turn her again.' + (boosterOn ? ' The booster pack is still clamped on.' : ''), todo: 'Fit the charged pair from the bench before you go, or do not let her stall.' };
    if (s.coolant < 0.7) return { notice: 'She runs. Nobody has looked in the radiator, and she is low.', todo: 'Before the hill: radiator cap off, fill her from the can of water on the bench.' };
    // (Run short of oil, change set 241: she heats and scuffs her bearings, and seizes.)
    if (s.oilPressure < 0.8 && s.oilLevel < 0.2) return { notice: 'Stop her now! The oil pressure has gone: she is almost out of oil and running dry, her bearings are going and she will seize.', todo: 'Pull the stop knob. Look for what took her oil: under her, a wet sump plug. Top her up at the oil filler from the can of oil, then start her and watch the OIL dial come up.' };
    if (faultIn(t, 'engine', 'leak') > 0.1 && s.oilLevel < 0.8) return { notice: 'She is losing oil: it drips from under her, from the sump plug, and the level on the dipstick is falling.', todo: 'Drain pan under her sump, the sump plug out with the spanner and back in (its washer is gone, the oil runs out: a new washer in the plug as you do it), then fresh oil at the filler to the dipstick. Or keep topping her up and nurse her home.' };
    if (s.oilLevel < 0.65) return { notice: 'She runs. The oil is low on the dipstick.', todo: 'Oil filler on top of the engine: top her up from the can of oil on the bench.' };
    if ((s.oilAge ?? 0) > 0.7) return { notice: 'She runs. Her oil is black on the dipstick and her oil pressure is down: it has not been changed in years.', todo: 'An oil change when you can: a drain pan under her, the sump plug out with the spanner, a new filter, the plug back in, fresh oil at the filler. The sheet on the barn wall has it.' };
    return { notice: 'Nothing wrong with her that I can see.', todo: 'Drive her. Low range and four-wheel drive before the mud, not in it.' };
  }
  if (!t.master) return { notice: 'Nothing happens at all: the battery master switch is off.', todo: 'Switch it on (left of the steering wheel).' };
  const supply = starterOn(T, s, 0);
  if (supply.volts < T.electrics.dropOutVolts || (!s.boost && s.charge < 0.45))
    return {
      notice: 'Listen to the starter: a click, or a slow groan, and the voltmeter sagging. The batteries are flat.',
      todo: 'Battery locker, her right side under the back of the cab. Clamp the booster pack on from the bench to get her going, or better, fit the charged pair.',
    };
  // Her starter motor (sim/catalogue.ts: the part in her `starter` slot).
  const motor = starterOf(t);
  const where = T.cabTilt ? 'Tip her cab, and it is low on the right of the engine' : CARS[t.spec] ? 'Bonnet up: it is low on the right of the engine, at the back' : 'Right bonnet panel up: it is low on the engine, at the back';
  const swap = `${where}. Two bolts with the spanner, lift it out, and fit a sound one of her size: off another truck that takes it, or from the board in the barn. Or tow her, or roll her downhill in gear, and she will bump-start.`;
  if (!motor) return { notice: 'Nothing at all when you press the starter, not even a click: she has no starter motor.', todo: swap };
  if (motor.loose) return { notice: 'The starter whirs on its own and the engine does not turn: it is not bolted up to her.', todo: 'Put its two bolts back in with the spanner.' };
  if (motor.seized)
    return {
      notice: 'One heavy clunk from the starter, the voltmeter sags and stays down, and nothing turns. Her batteries are good: the starter motor itself has seized.',
      todo: swap,
    };
  if (motor.weak > 0.6)
    return {
      notice: 'She turns over slowly, groaning, and never fast enough to fire, yet the voltmeter hardly dips: the batteries are good. The starter motor is worn out.',
      todo: swap,
    };
  // Her engine itself (sim/faults.ts: `seizedEngine`, `lowCompression`).
  const newEngine = 'Not mended out here. A new engine, lifted in with a wrecker\'s crane; or she goes home on a lorry, or on a tow in neutral.';
  // (W2) Water in her cylinders: locked solid until it is blown out.
  if (faultIn(t, 'engine', 'water') >= T.engine.drown.lockAt)
    return drownOpen(t)
      ? { notice: isPetrol(T) ? 'Her plugs are out: turn her over and the water comes out of the plug holes.' : 'Her injectors are cracked: turn her over and the water spits out round them.', todo: 'Keep cranking in short bursts until no more water comes, then ' + (isPetrol(T) ? 'put the plugs back in' : 'do the injectors up again with the spanner') + ', and start her.' }
      : {
          notice: 'The starter clunks in and nothing turns, not a fraction: she has drunk water through her air intake and it is in her cylinders. Water will not squeeze: she is locked.',
          todo: isPetrol(T) ? 'Bonnet up, take her plugs out with the spanner, and turn her over on the starter: the water blows out of the plug holes. Then the plugs back in.' : 'Bonnet up and crack her injectors with the spanner (click on them), then turn her over on the starter: the water blows out round them. Then do them up again and start her. Next time, ford slowly: the bow wave is what reaches the intake.',
        };
  if (faultIn(t, 'engine', 'water') > 0 && drownOpen(t))
    return { notice: isPetrol(T) ? 'Her plugs are still out.' : 'Her injectors are still cracked: she will not fire like that.', todo: isPetrol(T) ? 'Turn her over a few more times to clear the last of the water, then put the plugs back in.' : 'A few more turns to clear the last of the water, then do the injectors up with the spanner.' };
  if (!isPetrol(T) && s.cracked) return { notice: 'Her injectors are cracked open: nothing will fire.', todo: 'Do them up with the spanner (bonnet up, click on them).' };
  if (faultIn(t, 'engine', 'seized') > 0.5)
    return {
      notice: 'The starter clunks in and strains, the voltmeter sags, and nothing turns. The batteries and the starter are sound: the engine itself will not turn. (Tow her in gear and her wheels drag; in neutral she rolls.) It has seized.',
      todo: newEngine,
    };
  if ((s.ether ?? 0) > E.ether.knockAbove) return { notice: 'There is a lot of starting spray in her now: crank her like this and she will knock hard.', todo: 'Let it blow away a minute. A second or two of spray is plenty: knocking hammers her rings.' };
  // A PETROL engine (sim/ignition.ts): her spark, her choke, her carburettor. (No stop lever, no bleed screw.)
  if (isPetrol(T)) {
    const ignitionLeft = 'Bonnet up: on her left, the distributor on the block (its brown cap on top), the coil on the bulkhead behind it, the four plugs along the head.';
    if (!partIn(t, 'coil') || !partIn(t, 'distributor') || !partIn(t, 'plugs')) return { notice: 'She cranks and never fires: part of her ignition is not there.', todo: `${ignitionLeft} Put back what is missing: off another petrol engine, or from the board.` };
    if (faultIn(t, 'coil', 'dead') > 0.5)
      return {
        notice: 'She cranks well and never so much as coughs, not even on starting spray. No spark: clip the spark tester on a plug lead and crank, and it stays dark on every lead. The ignition coil is dead.',
        todo: `${ignitionLeft} Change the coil (two screws, the screwdriver) for a sound one from the board.`,
      };
    if (faultIn(t, 'distributor', 'points') > 0.25)
      return {
        notice: 'She cranks well and will not fire: the spark tester on a plug lead shows nothing, or the faintest flicker. The distributor\'s contact points are dirty and burnt.',
        todo: `${ignitionLeft} Hold the screwdriver to the distributor for a few seconds to clean the points; or change the distributor.`,
      };
    if (faultIn(t, 'distributor', 'cap') > 0.25)
      return {
        notice: 'She cranks and coughs now and then, or catches and runs very rough: the spark tester flickers and misses. The distributor\'s cap is cracked and the spark goes to earth.',
        todo: `${ignitionLeft} Change the distributor (two bolts, the spanner) for a sound one: off another petrol engine, or from the board.`,
      };
    if (faultIn(t, 'plugs', 'fouled') > 0.2)
      return {
        notice: 'She cranks and will not fire, yet the spark tester flashes bright on every lead: the spark is getting there and the plugs are not using it. They are fouled.',
        todo: `${ignitionLeft} Take the plugs out with the spanner (all four: the set comes out together) and fit a new set from the board.`,
      };
    if (chokeWanted(t)) return { notice: 'She cranks and coughs but will not catch: she is cold and her choke is in.', todo: 'Pull the choke out (the knob on the dash that is the stop on a diesel) and crank. Push it back in once she is warm.' };
    if (s.tank <= 0.5) return { notice: 'She cranks and there is no fuel getting to her: look down the filler, the tank is dry.', todo: 'Pour in a can of fuel, then crank: her pump fills the carburettor in a few seconds.' };
    if (s.primed < F.fireAt) return { notice: 'Her carburettor\'s bowl is dry: she has been standing.', todo: 'Keep cranking a few seconds and her fuel pump fills it; or work the pump\'s hand primer (low on the engine, her left) first.' };
  }
  if (t.stop && !s.stopSeized && !isPetrol(T)) return { notice: 'She cranks but makes no smoke: no fuel is being injected. The engine stop knob is pulled out.', todo: 'Push the stop knob in (red knob on the dash), then try the starter.' };
  if (s.bleedOpen) return { notice: 'The bleed screw on the fuel filter is open.', todo: 'Shut it with the spanner before you try the starter.' };
  if (s.sumpOpen || s.filterOff) return { notice: `Her ${s.sumpOpen ? 'sump plug is out' : 'oil filter is off'}${s.oilLevel > 0.02 ? ': her oil is running out' : ', and she is dry of oil'}.`, todo: 'Her sump plug back in with the spanner (low on the sump, under the engine), a new oil filter on if hers is off, then fill her at the oil filler.' };
  if (s.tank <= 0.5 && s.primed < F.fireAt) return { notice: 'She cranks well but there is no smoke at the stack: no fuel is reaching her. Look down the fuel filler: the tank is dry.', todo: 'Pour in the jerry can from the bench. Then open the bleed screw on the fuel filter with the spanner and pump the primer until fuel runs solid, and shut the screw.' };
  if (s.primed < F.fireAt) return { notice: 'There is fuel in the tank but air in the line: she cranks with no smoke.', todo: (T.cabTilt ? 'Tip her cab forward (the button behind the cab, her left side). ' : 'Left bonnet panel up. ') + 'Spanner on the bleed screw on top of the fuel filter, open it, pump the primer lever (low on the engine) until the fuel runs solid, shut the screw.' };
  if (s.stopSeized) return { notice: 'She cranks well, no smoke, and yet the bleed screw gives solid fuel. The stop lever on the injection pump (red knob, left side of the engine) is rusted solid at stop.', todo: 'A squirt of penetrating oil on it from your backpack, then work it back and forth by hand until it swings free.' };
  if (s.stopLever > 0.5) return { notice: 'The stop lever on the pump is over at stop.', todo: 'Push the stop knob in on the dash.' };
  if (waterInFuel(t) > 0)
    return {
      notice: 'She cranks well and smokes white at the stack, yet never fires (or catches and dies): what reaches the pump is water, not diesel.',
      todo: `${bowl} is a glass bowl: the clear layer at its bottom is water. Open the drain tap under it by hand until amber fuel runs, shut it, then bleed the air out at the filter's screw and prime.`,
    };
  if (t.parts.drain) return { notice: 'The drain tap under the fuel filter is open: fuel is running out and air is getting in.', todo: 'Shut it, then bleed the air out at the filter\'s screw and prime.' };
  if (leaking) return { notice: 'There is a wet patch under her nose, and the radiator level keeps falling: it leaks.', todo: leakTodo };
  if (faultIn(t, 'engine', 'compression') > 0.3 && e.warm < 0.6)
    return {
      notice: 'She spins over quick and light, too easily, and smokes white at the stack, yet she will not catch: the diesel is reaching her but she cannot squeeze the air hot enough to light it. Her compression is low: the engine is worn.',
      todo: `A short squirt of starting spray into the air cleaner (${T.cabTilt ? 'behind her cab' : 'on top of the engine'}) while someone cranks: a second or two, no more, or she knocks and wears further. The compression gauge, screwed in at an injector while she is cranked, says how bad each cylinder is. ${newEngine.replace('Not mended out here. ', 'The cure: ')}`,
    };
  return { notice: 'She should go.', todo: 'Hold the starter until she fires.' };
}
