import type { VehicleSpec } from './specs';
import { CONFIG } from '../config';
import type { Decay, SystemsState } from './world';

/**
 * How a wreck has decayed (docs/WRECKS_AND_VEHICLES_PLAN.md, step D1): a small record dealt
 * from a seed when she is put on the estate, kept in her state so that every player sees the
 * same wreck. Her AGE drives the rest: a young wreck has her panels, her paint and little
 * wrong; an old one has lost doors and bonnet panels, is mostly rust, and has more wrong.
 * The seed decides which panels and which troubles. Wheels and tyres are never on the list:
 * whatever state she is in, she can be driven once she runs (the owner's rule).
 */

/** A small repeatable random stream from a seed. */
function stream(seed: number): () => number {
  let s = (Math.abs(Math.floor(seed)) % 2147483646) + 1;
  return () => ((s = (s * 16807) % 2147483647) - 1) / 2147483646;
}

/** A wreck's decay, dealt from `seed`, her age somewhere in `ages` (0 a good runner .. 1 thirty years in a hedge). */
export function dealDecay(seed: number, ages: readonly [number, number]): Decay {
  const D = CONFIG.decay;
  const r = stream(seed);
  r();
  const age = ages[0] + (ages[1] - ages[0]) * r();
  // A panel is gone with a chance that grows with her age past `missingFrom`.
  const gone = (): boolean => r() < Math.max(0, (age - D.missingFrom) / (1 - D.missingFrom)) * D.missingMost;
  return {
    seed,
    age: Math.round(age * 1000) / 1000,
    livery: Math.floor(r() * D.liveries.length),
    missing: { doors: [gone(), gone()], panels: [gone(), gone()], parts: D.parts.filter((p) => r() < Math.max(0, (age - p.from) / (1 - p.from)) * p.most).map((p) => p.id) },
    trouble: { coolant: r(), oil: r() },
    tyres: [0, 1, 2, 3].map(() => (r() < Math.max(0, (age - D.tyresFrom) / (1 - D.tyresFrom)) * D.tyresMost ? (r() < 0.5 ? D.soft : D.flat) : 1)) as [number, number, number, number],
    brakes: [0, 1].map(() => r() < Math.max(0, (age - D.brakesFrom) / (1 - D.brakesFrom)) * D.brakesMost) as [boolean, boolean],
  };
}

/**
 * What her age has done to what she runs on, laid over the state her situation gave her
 * (sim/systems.ts): the older, the lower her water and oil. Neither stops her starting, and
 * the bench's cans are a long way off: a wreck low on water is to be nursed home by the WATER
 * dial. (What stops her starting is still her situation's: the one dead on the hill has a
 * seized stop lever and air in her fuel, the one that went over has air. A wider pool of
 * faults dealt by age is step D4 of the plan.)
 */
export function applyDecay(T: VehicleSpec, s: SystemsState, d: Decay): void {
  const K = T.cooling;
  s.coolant = Math.min(s.coolant, 1 - (1 - K.start) * d.age * (0.5 + 0.5 * d.trouble.coolant));
  s.oilLevel = Math.min(s.oilLevel, 0.9 - (0.9 - T.oil.start) * d.age * d.trouble.oil);
  // (Her oil and filter as old as she is: sim/oilChange.ts.)
  s.oilAge = Math.max(s.oilAge ?? 0, CONFIG.oilChange.age.byAge * d.age);
  s.filterAge = Math.max(s.filterAge ?? 0, CONFIG.oilChange.age.byAge * d.age);
}
