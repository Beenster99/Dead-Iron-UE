import { specOf } from '../sim/specs';
import { isPetrol } from '../sim/ignition';
import { wheelMountsDesign } from '../sim/vehicle';
import type { ItemKind, TruckState } from '../sim/world';
import { workOf } from '../view/truck/liveParts';
import { oilPlaces } from '../sim/oilChange';
import { worksOf } from '../view/truck/works';

/**
 * WHERE A THING IN YOUR HAND GOES (owner, 23 Nov 2026: "there should be more guidance on how to
 * fix the engine, ie. where to put tools or where to pump or spanner"). For whatever you hold, every
 * place on the truck beside you that it works at: the spanner's bleed screw and injector nuts, the
 * oil can's stop lever, the cans' fillers, the spray's air intake, the meter's batteries. And, with
 * her bleed screw open, the priming lever to pump, whatever is in your hand.
 *
 * It names EVERY such place on her, the same on a sound truck as on a broken one: it says where a
 * tool is used, never what is wrong (the gauges, the smoke and the bleed screw still say that). The
 * view (view/workSpotsView.ts) rings each one with a tag; the toolkit says it on desktop.
 */
export interface WorkSpot {
  /** Her design frame. */
  at: [number, number, number];
  /** What it is, for its tag ("bleed screw"). Places of one kind share it and are tagged once. */
  name: string;
  /** What to do there, in a few words ("turn it with the spanner"). */
  how: string;
  /** What has to be opened first, if anything is shut: its words ("open her bonnet"), else null. */
  shut: string | null;
}

/** What in her way is shut, in words, or null: her tarpaulin first, then the side or lid you name. */
function shutBy(t: TruckState, need: 'left' | 'either' | 'locker' | null): string | null {
  if (t.parts.tarp) return 'take her tarpaulin off';
  if (need === 'locker') return t.parts.locker ? null : 'open the battery locker';
  const cab = !!specOf(t).cabTilt;
  const word = cab ? 'tip her cab forward' : 'open her bonnet';
  if (need === 'left') return t.bonnet[0] ? null : cab ? word : `${word} (her left side)`;
  if (need === 'either') return t.bonnet[0] || t.bonnet[1] ? null : word;
  return null;
}

/** The priming lever, while her bleed screw is open: pump it. (A diesel's, with her engine in.) */
function primerSpot(t: TruckState): WorkSpot[] {
  if (isPetrol(specOf(t)) || t.gone?.includes('engine') || !t.systems.bleedOpen) return [];
  const p = worksOf(t.spec).engine.primer;
  return [{ at: [p[0], p[1], p[2]], name: 'Priming lever', how: 'pump it until clear fuel comes from the screw', shut: shutBy(t, 'left') }];
}

/**
 * The places on truck `t` where a thing of kind `kind` works (null: empty hands). Nothing that is
 * not on her (a petrol engine has no bleed screw, a tank no tyre valves).
 */
export function workSpots(kind: ItemKind | null, t: TruckState): WorkSpot[] {
  const spec = specOf(t);
  if (spec.trailer) return [];
  const W = workOf(t.spec);
  const petrol = isPetrol(spec);
  const engine = !t.gone?.includes('engine');
  const oil = oilPlaces(t.spec);
  const v = (p: readonly number[]): [number, number, number] => [p[0], p[1], p[2]];
  const out: WorkSpot[] = [];
  const valves = (how: string): void => {
    if (spec.track) return;
    const mounts = wheelMountsDesign(spec);
    t.wheels.forEach((w, i) => {
      if (t.gone?.includes(`wheel${i}`) || !mounts[i]) return;
      const m = mounts[i];
      out.push({ at: [m[0] + Math.sign(m[0] || 1) * 0.16, m[1] - w.length + 0.06, m[2]], name: 'Tyre valve', how, shut: null });
    });
  };
  switch (kind) {
    case null:
      break;
    case 'multimeter':
      out.push({ at: v(W.batteries), name: 'Batteries', how: 'hold the meter by them to read them', shut: shutBy(t, 'locker') });
      break;
    case 'booster':
      out.push({ at: v(W.batteries), name: 'Batteries', how: 'clamp the leads on here', shut: shutBy(t, 'locker') });
      break;
    case 'charger':
      // (GE2: the battery charger, its lead in a running generator.)
      out.push({ at: v(W.batteries), name: 'Batteries', how: 'clamp the charger on here', shut: shutBy(t, 'locker') });
      break;
    case 'batteries':
      out.push({ at: v(W.batteries), name: 'Battery locker', how: 'the charged pair goes in here', shut: shutBy(t, 'locker') });
      break;
    case 'jerry':
      out.push({ at: v(W.fuelFiller), name: 'Fuel filler', how: t.parts.fuelCap ? 'tip the can over it' : 'cap off, then tip the can over it', shut: t.parts.tarp ? 'take her tarpaulin off' : null });
      break;
    case 'water':
      out.push({ at: v(W.radiator), name: 'Radiator cap', how: t.parts.radCap ? 'tip the can over it' : 'cap off, then tip the can over it', shut: t.parts.tarp ? 'take her tarpaulin off' : null });
      break;
    case 'engineOil':
      if (engine) out.push({ at: v(W.oilFiller), name: 'Oil filler', how: t.parts.oilCap ? 'tip the can over it' : 'cap off, then tip the can over it', shut: t.parts.tarp ? 'take her tarpaulin off' : null });
      break;
    case 'spanner':
      if (spec.track) {
        for (const side of [0, 1]) out.push({ at: [(side ? 1 : -1) * (spec.track.halfTrack + spec.track.width / 2 + 0.03), 0.72, spec.track.stations[0] - 0.62], name: 'Track tensioner', how: 'back it off or do it up', shut: null });
      }
      // (The handbrake's adjuster on the drum behind her transfer box, change set 229.)
      if (W.handbrake) out.push({ at: v(W.handbrake), name: 'Handbrake adjuster', how: 'a turn takes up its slack (from under her)', shut: null });
      if (oil && engine) out.push({ at: v(oil.plug), name: 'Sump plug', how: t.systems.sumpOpen ? 'out: back in once she has drained' : 'out to drain her oil (a pan under it first)', shut: null });
      if (!petrol && engine) {
        out.push({ at: v(W.bleedScrew), name: 'Bleed screw', how: t.systems.bleedOpen ? 'open: pump the primer, then shut it with the spanner' : 'open it with the spanner to let the air out', shut: shutBy(t, 'left') });
        for (const p of W.injectors) out.push({ at: v(p), name: 'Injector nuts', how: 'crack one to let water or air out as she turns', shut: shutBy(t, 'either') });
      }
      break;
    case 'screwdriver':
      if (petrol && W.distributor && engine) out.push({ at: v(W.distributor), name: 'Distributor', how: 'hold it on the points to clean them', shut: shutBy(t, 'either') });
      break;
    case 'oilcan':
      if (!petrol && engine) out.push({ at: v(W.stopLever), name: 'Stop lever', how: 'a squirt, then work it by hand', shut: shutBy(t, 'left') });
      if (!spec.track) out.push({ at: v(W.selector), name: 'Gear selector', how: 'a squirt (from under her side)', shut: null });
      break;
    case 'spray':
      if (engine) out.push({ at: v(W.intake), name: 'Air intake', how: 'a second or two while she cranks', shut: W.intakeOutside ? null : shutBy(t, 'either') });
      break;
    case 'gauge':
      if (engine) for (const p of W.injectors) out.push({ at: v(p), name: petrol ? 'Plug holes' : 'Injectors', how: 'screw the gauge in at one, then crank her', shut: shutBy(t, 'either') });
      break;
    case 'tester':
      if (petrol && engine) for (const p of W.injectors) out.push({ at: v(p), name: 'Plug leads', how: 'clip it on one, then crank her', shut: shutBy(t, 'either') });
      break;
    case 'drainPan':
      if (oil && engine) out.push({ at: [oil.plug[0], 0.05, oil.plug[2]], name: 'Under her sump', how: 'set it down under the plug', shut: null });
      break;
    case 'oilFilter':
      if (oil && engine) out.push({ at: v(oil.filter), name: 'Oil filter', how: t.systems.filterOff ? 'screw the new one on' : 'unscrew the old one, then this one on', shut: t.parts.tarp ? 'take her tarpaulin off' : null });
      break;
    case 'pump':
      valves('the hose on the valve, then pump');
      break;
    case 'tyreGauge':
      valves('the gauge on the valve reads it');
      break;
    default:
      break;
  }
  // (The priming lever is pumped by hand: shown with anything in hand, or none, while the screw is open.)
  return [...out, ...primerSpot(t)];
}
