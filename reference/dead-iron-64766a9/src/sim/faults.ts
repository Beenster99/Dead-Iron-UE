import { faultIn, setFault, slotOf, type Kindish } from './catalogue';
import { specOf } from './specs';
import type { Condition, TruckState } from './world';

/**
 * THE FAULT MODEL (run 2, PLAN.md piece P2): every fault a truck can be found with, as data,
 * the same for every kind of vehicle. Each names:
 *   - the SYSTEM it belongs to (the owner's list: electrical, ignition, fuel, lubrication,
 *     cooling, the engine itself, drivetrain, brakes, steering, tyres and wheels);
 *   - the PART it lives on: her slot (sim/catalogue.ts), or null for a supply that has simply
 *     run out (the tank). A fault on a part that comes off goes with the part;
 *   - how it is DEALT onto a truck (`deal`: a starting state, no more), and how much of it she
 *     has NOW (`present`: 0 once it has been put right).
 *
 * What a fault does is never written here: the engine, the batteries, the fuel and the cooling
 * (sim/engine.ts, sim/systems.ts) read the state and every symptom follows from it. Where a
 * fault's state is a running quantity of the model's (a battery's charge, the air in the fuel
 * line, the stop lever's rust), it is kept in `TruckState.systems` with the rest of what is
 * stepped; where it is a property of the part (a starter's worn brushes, a radiator's leak,
 * water in the filter's bowl) it is the part's own record (`FittedPart.faults`).
 *
 * Not here: what bodges (`jumped`, `rushed`) and situations (`stuck`, `rolled`, `abandoned`)
 * leave besides their faults: sim/systems.ts `newSystems`. Tests: tests/faultModel.test.ts runs
 * every fault in this list, its symptoms and its fix.
 */
export type FaultSystem = 'electrical' | 'ignition' | 'fuel' | 'lubrication' | 'cooling' | 'engine' | 'drivetrain' | 'brakes' | 'steering' | 'tyres';

export interface FaultDef {
  id: string;
  system: FaultSystem;
  /** Her slot it lives on (null: a supply run out). */
  slot: string | null;
  /**
   * What putting it right takes (run 2, P6; sim/severity.ts): 1 a quick fix with what a truck
   * carries (tools and supplies), 2 a part carried out to her, 3 a major part lifted in by a
   * crane, 4 not mended out there: she goes home on a low loader or on a tow.
   */
  needs: 1 | 2 | 3 | 4;
  /** What it is, in plain words (for the docs and the tests: the game never says it). */
  what: string;
  /** Not dealt onto an estate's wrecks (sim/severity.ts `dealClass`): only from the address (`?fault=`). */
  estate?: false;
  /** Put it on her (`random` deals how bad, 0..1). */
  deal(t: TruckState, random: () => number): void;
  /** How much of it she has now (0: none). */
  present(t: TruckState): number;
}

const between = (r: readonly [number, number], x: number): number => r[0] + (r[1] - r[0]) * x;
/** Which of a tracked vehicle's tracks a fault is dealt onto. */
const trackSide = (random: () => number): string => (random() < 0.5 ? 'trackL' : 'trackR');

export const FAULTS: readonly FaultDef[] = [
  {
    id: 'flatBatteries',
    system: 'electrical',
    needs: 1,
    slot: 'battery',
    what: 'A worn-out pair of batteries, nearly flat: the starter clicks or groans, the volts collapse.',
    deal(t, random) {
      const EL = specOf(t).electrics;
      t.systems.health = EL.flat.health;
      t.systems.charge = between(EL.flat.charge, random());
    },
    present: (t) => (t.systems.health < 0.5 || t.systems.charge < 0.45 ? 1 : 0),
  },
  {
    id: 'seizedStarter',
    system: 'electrical',
    needs: 2,
    slot: 'starter',
    what: 'The starter motor has seized: one clunk, the volts sag and hold, nothing turns.',
    deal: (t) => setFault(t, 'starter', 'seized', 1),
    present: (t) => faultIn(t, 'starter', 'seized'),
  },
  {
    id: 'weakStarter',
    system: 'electrical',
    needs: 2,
    slot: 'starter',
    what: "The starter motor's brushes are worn out: she turns too slowly to fire, the volts hardly dip.",
    deal: (t, random) => setFault(t, 'starter', 'weak', 0.82 + 0.18 * random()),
    present: (t) => faultIn(t, 'starter', 'weak'),
  },
  {
    id: 'emptyTank',
    system: 'fuel',
    needs: 1,
    slot: null,
    what: 'The tank is dry.',
    deal(t) {
      t.systems.tank = 0;
    },
    present: (t) => (t.systems.tank <= 0.5 ? 1 : 0),
  },
  {
    id: 'airInLine',
    system: 'fuel',
    needs: 1,
    slot: 'fuelFilter',
    what: 'The fuel line, filter and pump are full of air: she cranks with no smoke (bleed and prime).',
    deal(t) {
      t.systems.primed = 0;
    },
    present: (t) => Math.max(0, specOf(t).fuelSystem.solidAt - t.systems.primed),
  },
  {
    id: 'waterInFilter',
    system: 'fuel',
    needs: 1,
    slot: 'fuelFilter',
    what: "Water in the fuel filter's bowl: she cranks with white smoke and will not fire, or runs rough and dies.",
    deal: (t, random) => setFault(t, 'fuelFilter', 'water', between(specOf(t).fuelSystem.water.dealt, random())),
    present: (t) => Math.max(0, faultIn(t, 'fuelFilter', 'water') - specOf(t).fuelSystem.water.reach),
  },
  {
    id: 'seizedStop',
    system: 'fuel',
    needs: 1,
    slot: 'injection',
    what: "The injection pump's stop lever has rusted solid at stop: she cranks with no smoke though fuel reaches the pump.",
    deal(t) {
      t.systems.stopSeized = true;
    },
    present: (t) => (t.systems.stopSeized ? 1 : 0),
  },
  {
    id: 'lowCompression',
    system: 'engine',
    needs: 3,
    slot: 'engine',
    what: 'A worn engine, low on compression: she spins over freely but will not fire cold (starting spray gets her going); weak and smoky when she runs. Not mended in the field: a new engine.',
    deal: (t, random) => setFault(t, 'engine', 'compression', between(specOf(t).engine.worn.dealt, random())),
    present: (t) => faultIn(t, 'engine', 'compression'),
  },
  {
    id: 'seizedEngine',
    system: 'engine',
    needs: 3,
    slot: 'engine',
    what: 'The engine has seized: the starter clunks in and strains, nothing turns, and in gear her wheels will not roll. Not mended in the field: a new engine, or home on a lorry.',
    deal: (t) => setFault(t, 'engine', 'seized', 1),
    present: (t) => faultIn(t, 'engine', 'seized'),
  },
  {
    id: 'drownedEngine',
    system: 'engine',
    needs: 1,
    slot: 'engine',
    what: 'Water in the cylinders, drawn in through the air intake in deep water (W2): hydraulically locked, she will not turn at all. Crack the injectors (a petrol engine: the plugs out), turn her over to blow it out, do them up and she starts. Drowned at speed, a rod is bent too: low compression for good.',
    deal: (t) => setFault(t, 'engine', 'water', 0.6),
    present: (t) => faultIn(t, 'engine', 'water'),
  },
  {
    id: 'deadCoil',
    system: 'ignition',
    needs: 2,
    slot: 'coil',
    what: 'A petrol engine\'s ignition coil has failed: no spark at any plug. She cranks well and never fires, not even on starting spray.',
    deal: (t) => setFault(t, 'coil', 'dead', 1),
    present: (t) => faultIn(t, 'coil', 'dead'),
  },
  {
    id: 'dirtyPoints',
    system: 'ignition',
    needs: 1,
    slot: 'distributor',
    what: "The distributor's contact points are dirty and burnt: little or no spark. Cleaned with the screwdriver, the cap off.",
    deal: (t, random) => setFault(t, 'distributor', 'points', between(specOf(t).engine.ignition.dealt.points, random())),
    present: (t) => faultIn(t, 'distributor', 'points'),
  },
  {
    id: 'crackedCap',
    system: 'ignition',
    needs: 2,
    slot: 'distributor',
    what: "The distributor's cap is cracked: the spark tracks to earth, the cylinders miss in spells, or none fires. A new distributor (or cap).",
    deal: (t, random) => setFault(t, 'distributor', 'cap', between(specOf(t).engine.ignition.dealt.cap, random())),
    present: (t) => faultIn(t, 'distributor', 'cap'),
  },
  {
    id: 'fouledPlugs',
    system: 'ignition',
    needs: 2,
    slot: 'plugs',
    what: 'Her spark plugs are fouled with oil and soot: the spark reaches the leads but the plugs will not fire. A new set.',
    deal: (t, random) => setFault(t, 'plugs', 'fouled', between(specOf(t).engine.ignition.dealt.fouled, random())),
    present: (t) => faultIn(t, 'plugs', 'fouled'),
  },
  {
    id: 'gummedCarb',
    system: 'fuel',
    needs: 2,
    slot: 'carburettor',
    what: 'The carburettor has gummed up: old fuel gone to varnish in its jets. Slow to fill and to fire, she will not idle (she misses and dies at tick-over) though she runs opened up. Off, cleaned in the parts washer and rebuilt with its kit (or a new one).',
    deal: (t, random) => setFault(t, 'carburettor', 'gummed', between(specOf(t).engine.ignition.dealt.gummed, random())),
    present: (t) => faultIn(t, 'carburettor', 'gummed'),
  },
  {
    id: 'jammedSelector',
    system: 'drivetrain',
    needs: 1,
    slot: 'gearbox',
    what: "The gear selector has rusted solid: the lever will not go into any gear. Penetrating oil on the selector, under her, and work the lever.",
    deal: (t) => setFault(t, 'gearbox', 'jammed', 1),
    present: (t) => faultIn(t, 'gearbox', 'jammed'),
  },
  // ---- a tracked vehicle's tracks (run 4, H2; sim/vehicle.ts): dealt onto one side, her right when `random` is high ----
  {
    id: 'thrownTrack',
    system: 'drivetrain',
    needs: 1,
    slot: 'trackL',
    what: 'A track has ridden off its sprocket: that side drives nothing. She still goes, on the other, but she no longer answers her steering, her brakes slew her round, and her bare road wheels dig into anything soft. Slacken its tensioner (the spanner, at the idler), creep her straight until the sprocket has taken the track up, do the tensioner up again.',
    deal: (t, random) => setFault(t, trackSide(random), 'thrown', 1),
    present: (t) => Math.max(faultIn(t, 'trackL', 'thrown'), faultIn(t, 'trackR', 'thrown')),
  },
  {
    id: 'brokenTrack',
    system: 'drivetrain',
    needs: 2,
    slot: 'trackL',
    what: 'A track has parted at a link and lies off her: that side drives nothing. A spare link and its pin join it; it is then a thrown track, to be walked back on.',
    deal: (t, random) => {
      const side = trackSide(random);
      setFault(t, side, 'broken', 1);
      setFault(t, side, 'thrown', 1);
    },
    present: (t) => Math.max(faultIn(t, 'trackL', 'broken'), faultIn(t, 'trackR', 'broken')),
  },
  {
    id: 'seizedRoadWheel',
    system: 'drivetrain',
    needs: 1,
    slot: 'trackL',
    what: "A road wheel's bearing has rusted solid: the wheel does not turn, its track is dragged over it, and she labours (her steering gear holds her straight against it). Penetrating oil on its hub.",
    deal: (t, random) => setFault(t, trackSide(random), 'seized', 1),
    present: (t) => Math.max(faultIn(t, 'trackL', 'seized'), faultIn(t, 'trackR', 'seized')),
  },
  {
    id: 'strippedGearbox',
    system: 'drivetrain',
    needs: 4,
    slot: 'gearbox',
    what: "The gearbox's teeth are stripped: the lever goes into gear, the engine revs, and nothing drives. A new gearbox is a workshop job: she goes home on a low loader or on a tow, and in the barn her engine comes out, then her gearbox, and a new one goes in (run 2, P8).",
    deal: (t) => setFault(t, 'gearbox', 'stripped', 1),
    present: (t) => faultIn(t, 'gearbox', 'stripped'),
  },
  {
    id: 'stuckBrakes',
    system: 'brakes',
    needs: 1,
    slot: 'axleRear',
    what: 'Her rear brakes have rusted on: the wheels drag, the engine labours. Driven gently to and fro, they wear free.',
    deal(t) {
      for (let i = 2; i < t.wheels.length; i++) t.wheels[i].seized = 1;
    },
    present: (t) => Math.max(0, ...t.wheels.map((w) => w.seized)),
  },
  {
    id: 'slackHandbrake',
    system: 'brakes',
    needs: 1,
    slot: 'axleRear',
    // (Change set 229: not dealt on an estate's wrecks until the owner says so; it would change every estate's faults.)
    estate: false,
    what: "Her handbrake does not hold: its shoes are worn and its cable stretched, the lever comes right up and she rolls away on a slope. Chock her wheels (a ramp's tall end, or a plank) and take up the slack: the spanner on the adjuster at the drum behind her transfer box, under her, a few turns.",
    deal: (t, random) => setFault(t, 'axleRear', 'slack', between(specOf(t).brakes.slack, random())),
    present: (t) => faultIn(t, 'axleRear', 'slack'),
  },
  {
    id: 'flatTyre',
    system: 'tyres',
    needs: 1,
    slot: 'wheel2',
    what: 'A tyre down flat: she sits low on that corner, drags and steers heavily. The foot pump.',
    deal(t) {
      if (t.wheels[2]) t.wheels[2].pressure = 0;
    },
    present: (t) => (t.wheels[2] && t.wheels[2].pressure < 0.5 ? 1 : 0),
  },
  {
    id: 'perishedTyre',
    system: 'tyres',
    needs: 2,
    slot: 'wheel3',
    what: 'A perished tyre: it leaks down again after it is pumped up. The pump to get home; the spare wheel to put it right.',
    deal(t, random) {
      setFault(t, 'wheel3', 'perished', between(specOf(t).running.dealt.perished, random()));
      if (t.wheels[3]) t.wheels[3].pressure = 0.3;
    },
    present: (t) => faultIn(t, 'wheel3', 'perished'),
  },
  {
    id: 'missingTyre',
    system: 'tyres',
    needs: 2,
    slot: 'wheel1',
    what: 'A wheel with no tyre on it: she is on the bare rim. The jack and the spare wheel.',
    deal(t) {
      setFault(t, 'wheel1', 'noTyre', 1);
      if (t.wheels[1]) t.wheels[1].pressure = 0;
    },
    present: (t) => faultIn(t, 'wheel1', 'noTyre'),
  },
  {
    id: 'brokenWheel',
    system: 'tyres',
    needs: 2,
    slot: 'wheel0',
    what: 'A broken wheel: its rim is cracked and buckled and holds no air. The jack and the spare wheel.',
    deal(t) {
      setFault(t, 'wheel0', 'broken', 1);
      if (t.wheels[0]) t.wheels[0].pressure = 0;
    },
    present: (t) => faultIn(t, 'wheel0', 'broken'),
  },
  {
    id: 'oilLeak',
    system: 'lubrication',
    needs: 1,
    slot: 'engine',
    estate: false,
    what: 'The sump plug weeps: its washer has failed, oil drips from under her and the level falls, faster running; run dry she overheats, scuffs her bearings and seizes. The plug out (a pan under it) and back in, then fresh oil to the dipstick.',
    deal: (t, random) => setFault(t, 'engine', 'leak', 0.5 + 0.5 * random()),
    present: (t) => (t.gone?.includes('engine') ? 0 : faultIn(t, 'engine', 'leak')),
  },
  {
    id: 'radiatorLeak',
    system: 'cooling',
    needs: 2,
    slot: 'radiator',
    what: 'The radiator leaks: water drips from under her nose and the level falls, fast once she is hot.',
    deal: (t, random) => setFault(t, 'radiator', 'leak', between(specOf(t).cooling.leak.dealt, random())),
    present: (t) => (t.gone?.includes('radiator') ? 0 : faultIn(t, 'radiator', 'leak')),
  },
];

/** A fault of the list by its id. */
export function faultDef(id: string): FaultDef | undefined {
  return FAULTS.find((f) => f.id === id);
}

/**
 * The faults each starting condition deals. (`neglected`, `healthy`, `stuck`: none; the bodges
 * and situations deal their faults here and the rest of what they leave in `newSystems`.)
 */
export const CONDITION_FAULTS: Partial<Record<Condition, readonly string[]>> = {
  batteries: ['flatBatteries'],
  fuel: ['emptyTank', 'airInLine'],
  stop: ['seizedStop'],
  starter: ['seizedStarter'],
  weakStarter: ['weakStarter'],
  leak: ['radiatorLeak'],
  oilLeak: ['oilLeak'],
  water: ['waterInFilter'],
  worn: ['lowCompression'],
  seized: ['seizedEngine'],
  coil: ['deadCoil'],
  points: ['dirtyPoints'],
  cap: ['crackedCap'],
  plugs: ['fouledPlugs'],
  selector: ['jammedSelector'],
  brakes: ['stuckBrakes'],
  tyre: ['flatTyre'],
  perished: ['perishedTyre'],
  noTyre: ['missingTyre'],
  broken: ['brokenWheel'],
  stripped: ['strippedGearbox'],
  thrown: ['thrownTrack'],
  link: ['brokenTrack'],
  roadWheel: ['seizedRoadWheel'],
  gummed: ['gummedCarb'],
  drowned: ['drownedEngine'],
  handbrake: ['slackHandbrake'],
  abandoned: ['seizedStop', 'airInLine'],
  rolled: ['airInLine'],
};

/** Whether a fault can be had on a kind, or a truck (with the engine in her: sim/specs.ts): she has the part it lives on (a petrol engine has no stop lever; a diesel no coil). */
export function faultApplies(f: FaultDef, kind: Kindish): boolean {
  return !f.slot || !!slotOf(kind, f.slot);
}

/**
 * A fault a kind cannot have, and what she has instead, so a condition still means a truck in the
 * same kind of trouble: a petrol engine has no stop lever to seize, so her points are dirty
 * (both mended by hand from the backpack).
 */
export const INSTEAD: Record<string, string> = { seizedStop: 'dirtyPoints' };

/** The fault a kind has for this one (itself, its stand-in, or none). */
function forKind(id: string, kind: Kindish): FaultDef | null {
  const f = faultDef(id);
  if (f && faultApplies(f, kind)) return f;
  const g = INSTEAD[id] ? faultDef(INSTEAD[id]) : undefined;
  return g && faultApplies(g, kind) ? g : null;
}

/** Whether a starting condition means anything on a kind: every fault it deals (or its stand-in) can be had on her. */
export function conditionFits(c: Condition, kind: Kindish): boolean {
  return (CONDITION_FAULTS[c] ?? []).every((id) => !!forKind(id, kind));
}

/** Deals her condition's faults onto her (sim/vehicle.ts `newTruck`): each, or its stand-in on a kind that cannot have it. */
export function faultsAtStart(t: TruckState, condition: Condition, random: () => number = Math.random): void {
  for (const id of CONDITION_FAULTS[condition] ?? []) forKind(id, t)?.deal(t, random);
}

/** The faults she has now, by id (for the tests and the readout; the game never names them). */
export function faultsOf(t: TruckState): string[] {
  return FAULTS.filter((f) => f.present(t) > 0).map((f) => f.id);
}

