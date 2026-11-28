import { expect, vi } from 'vitest';

/**
 * THE RECOVERY PLAN CHECK (the richer-worlds run, W3; sim/access.ts): on each estate, every
 * truck in trouble (the lost one, the jobs, the tank) has a way home no worse than "very
 * hard", in the wettest weather a world can have. Each estate is made afresh: the game reads
 * its place once as it loads, so its modules are loaded again for each seed.
 */
export const countries = new Set<string>();
export async function checkPlans(seeds: number[]): Promise<void> {
  const env = (globalThis as unknown as { process: { env: Record<string, string> } }).process.env;
  env.DEAD_IRON_PLACE = 'made';
  // (W4: every country, chosen by the estate number as the first page's "By the estate number" does, some mixed.)
  env.DEAD_IRON_BIOME = 'any';
  for (const seed of seeds) {
    vi.resetModules();
    env.DEAD_IRON_SEED = String(seed);
    const { Simulation } = await import('../src/sim/simulation');
    const A = await import('../src/sim/access');
    const { REGION } = await import('../src/world/region');
    const sim = new Simulation([], [], 1);
    const { BIOME, ALSO } = await import('../src/world/biome');
    countries.add(BIOME);
    if (ALSO) countries.add(`${BIOME}+${ALSO}`);
    const wrecks = Object.values(sim.state.trucks).filter((t) => !/^truck-\d+$/.test(t.id));
    expect(wrecks.length, `seed ${seed} has trucks in trouble`).toBeGreaterThan(0);
    for (const t of wrecks) {
      const plan = A.recoveryPlan(t, A.wettest());
      expect(A.planValid(plan), `seed ${seed} (${(await import('../src/world/biome')).biomeLabel()}), ${t.id} (${t.spec}): best ${JSON.stringify(plan[0])}`).toBe(true);
    }
    void REGION;
  }
}
