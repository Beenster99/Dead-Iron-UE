import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { applyBiome } from '../src/world/biome';
import { generate, type Made } from '../src/world/generate';
import { biomeIndexOfCode, roomCodeFor } from '../src/world/seed';

/**
 * Made estates (world/generate.ts): any seed must give a place the game can be played on.
 * These check the design's promises on a handful of seeds.
 */
const SEEDS = [1, 7, 12345, 40404, 99999];
const made = new Map<number, Made>();
const get = (seed: number): Made => made.get(seed) ?? (made.set(seed, generate(seed)), made.get(seed)!);

function heightAt(m: Made, x: number, z: number): number {
  const R = m.region;
  const fc = Math.min(R.nx - 1.001, Math.max(0, (x + R.sizeX / 2) / R.cell));
  const fr = Math.min(R.nz - 1.001, Math.max(0, (z + R.sizeZ / 2) / R.cell));
  const c = Math.floor(fc);
  const r = Math.floor(fr);
  const u = fc - c;
  const v = fr - r;
  const H = R.heights;
  return (H[r * R.nx + c] * (1 - u) + H[r * R.nx + c + 1] * u) * (1 - v) + (H[(r + 1) * R.nx + c] * (1 - u) + H[(r + 1) * R.nx + c + 1] * u) * v;
}
const softAt = (m: Made, x: number, z: number): number => m.region.softness[Math.round((z + m.region.sizeZ / 2) / m.region.cell) * m.region.nx + Math.round((x + m.region.sizeX / 2) / m.region.cell)] / 255;

describe('a made estate', () => {
  it('is the same for the same seed, and another place for another', () => {
    const a = generate(321);
    const b = generate(321);
    const c = generate(322);
    expect(a.region.start).toEqual(b.region.start);
    let same = true;
    let other = false;
    for (let i = 0; i < a.region.heights.length; i += 997) {
      if (a.region.heights[i] !== b.region.heights[i]) same = false;
      if (Math.abs(a.region.heights[i] - c.region.heights[i]) > 1) other = true;
    }
    expect(same).toBe(true);
    expect(other).toBe(true);
    expect(a.region.trees.length).toBe(b.region.trees.length);
  });

  for (const seed of SEEDS) {
    it(`seed ${seed}: hill country with a yard, a drive to a far gate, a soft stretch, a bog and trees to winch from`, () => {
      const m = get(seed);
      const R = m.region;
      let top = 0;
      let bad = 0;
      for (let i = 0; i < R.heights.length; i++) {
        if (!Number.isFinite(R.heights[i]) || R.heights[i] < 0) bad++;
        top = Math.max(top, R.heights[i]);
      }
      expect(bad).toBe(0);
      expect(top).toBeGreaterThan(90);
      expect(top).toBeLessThan(950);
      // The yard: level and firm where she stands.
      const s = R.start;
      expect(Math.abs(heightAt(m, s.x + 4, s.z) - heightAt(m, s.x - 4, s.z))).toBeLessThan(0.3);
      expect(Math.abs(heightAt(m, s.x, s.z + 4) - heightAt(m, s.x, s.z - 4))).toBeLessThan(0.3);
      expect(softAt(m, s.x, s.z)).toBeLessThan(0.1);
      // The drive: long enough to be one, and it climbs.
      const route = m.route;
      expect(route.length).toBeGreaterThan(600);
      const rise = heightAt(m, ...route[route.length - 1]) - heightAt(m, ...route[0]);
      expect(rise).toBeGreaterThan(30);
      // No 25 m of it steeper than 1 in 5, and it is a level bench across.
      let steepest = 0;
      let tilt = 0;
      for (let i = 20; i + 25 < route.length - 5; i += 5) {
        steepest = Math.max(steepest, Math.abs(heightAt(m, ...route[i + 25]) - heightAt(m, ...route[i])) / 25);
        const [x, z] = route[i];
        const [x2, z2] = route[i + 1];
        // (On a bridge the deck is level across: under it is the river's channel. W3.)
        if ((m.region.bridges ?? []).some((b) => Math.hypot((b.x0 + b.x1) / 2 - x, (b.z0 + b.z1) / 2 - z) < Math.hypot(b.x1 - b.x0, b.z1 - b.z0) / 2 + 3)) continue;
        const l = Math.hypot(x2 - x, z2 - z) || 1;
        const px = (-(z2 - z) / l) * 1.2;
        const pz = ((x2 - x) / l) * 1.2;
        tilt = Math.max(tilt, Math.abs(heightAt(m, x + px, z + pz) - heightAt(m, x - px, z - pz)));
      }
      expect({ seed, steepest: Math.round(steepest * 100) / 100, tilt: Math.round(tilt * 100) / 100, length: route.length }).toMatchObject({ seed });
      expect(steepest).toBeLessThan(0.2);
      expect(tilt).toBeLessThan(0.5);
      expect(route.length).toBeLessThan(2000);
      // Firm at its foot, a soft stretch, then a bog; trees within the cable's reach beyond the bog.
      const L = CONFIG.made.layout;
      const n = route.length - 1;
      const softs = route.map(([x, z]) => softAt(m, x, z));
      expect(softs[30]).toBeLessThan(0.12);
      expect(softs[Math.round(n * (L.soft[0] + L.soft[1]) / 2)]).toBeGreaterThan(0.45);
      const bogMid = Math.round(n * L.bog + L.bogLength / 2);
      expect(softs[bogMid]).toBeGreaterThan(0.8);
      const [bx, bz] = route[Math.min(n, bogMid + 30)];
      expect(R.anchors.filter((a) => Math.hypot(a.x - bx, a.z - bz) < 30).length).toBeGreaterThan(0);
      // The far gate is where the drive ends; there are trees, and nothing stands in the yard.
      expect(Math.hypot(R.finish.x - route[n][0], R.finish.z - route[n][1])).toBeLessThan(3);
      expect(R.trees.length).toBeGreaterThan(1500);
      // The second truck: out on the hill track, inside the ring the map shows for her.
      expect(R.lost).not.toBeNull();
      expect(Math.hypot(R.lost!.x - s.x, R.lost!.z - s.z)).toBeGreaterThan(250);
      expect(Math.hypot(R.lost!.x - R.lost!.seen.x, R.lost!.z - R.lost!.seen.z)).toBeLessThan(R.lost!.seen.r);
      expect(R.anchors.every((a) => Math.hypot(a.x - s.x, a.z - s.z) > 12)).toBe(true);
      // The other recovery jobs: one in a bog off a valley road, one on her side below the hill
      // track; each inside its ring, away from the yard and from each other, with trees to winch from.
      // (And, since W5, the wrecks with a story: one left at the old depot, one in the river under the old bridge.)
      expect(R.jobs.map((j) => j.kind).filter((k) => k !== 'depot' && k !== 'fell').sort()).toEqual(['bogged', 'rolled', 'tank']);
      for (const j of R.jobs) {
        expect(Math.hypot(j.x - s.x, j.z - s.z)).toBeGreaterThan(200);
        expect(Math.hypot(j.x - j.seen.x, j.z - j.seen.z)).toBeLessThan(j.seen.r);
        expect(Math.hypot(j.x - R.lost!.x, j.z - R.lost!.z)).toBeGreaterThan(80);
        // (Trees to winch from; not for the tank: no winch moves her.)
        if (j.kind !== 'tank') expect(R.anchors.filter((a) => Math.hypot(a.x - j.x, a.z - j.z) < 35).length).toBeGreaterThanOrEqual(2);
        expect(R.trees.every(([x, z]) => Math.hypot(x - j.x, z - j.z) > 12)).toBe(true);
      }
    });
  }

  it('is made in a reasonable time', () => {
    const t0 = performance.now();
    generate(2468);
    // (It takes 2.4 to 3.6 s on the machines the tests run on, by how busy they are: this is only to catch it doubling.)
    expect(performance.now() - t0).toBeLessThan(7000);
  });
});

describe('a varied estate', () => {
  it('has landforms, a way round, things on the track beyond the far gate, and boulders', () => {
    for (const seed of SEEDS) {
      const m = get(seed);
      const R = m.region;
      // A gorge always, and at least two of the others.
      expect(m.landforms.some((f) => f.kind === 'gorge')).toBe(true);
      expect(m.landforms.length).toBeGreaterThanOrEqual(3);
      // The hill track is a real drive now, and (where there was room for it) there is another way down.
      const hillTrack = m.ways.find((w) => w[0][0] === m.route[0][0] && w[0][1] === m.route[0][1] && w.length >= m.route.length)!;
      expect(hillTrack.length).toBeGreaterThan(m.route.length + 100);
      // Hazards lie only beyond the far gate: the drive to it is kept plain.
      expect(m.hazards.length).toBeGreaterThan(0);
      expect(m.hazards.every((h) => h.at > m.route.length)).toBe(true);
      // Boulders, none in the yard; and names on the map.
      expect(R.rocks.length).toBeGreaterThan(40);
      expect(R.rocks.every(([x, z]) => Math.hypot(x - R.start.x, z - R.start.z) > 20)).toBe(true);
      expect(R.places.length).toBeGreaterThanOrEqual(m.landforms.length + m.hazards.length);
      // Life: buildings on level ground clear of the tracks' surface, water to draw, bushes and reeds.
      expect(R.buildings.length).toBeGreaterThanOrEqual(4);
      for (const b of R.buildings) {
        expect(Math.abs(heightAt(m, b.x + 2, b.z) - heightAt(m, b.x - 2, b.z))).toBeLessThan(0.6);
        expect(m.ways.every((w) => w.every(([x, z], i) => i % 3 !== 0 || Math.hypot(x - b.x, z - b.z) > 6))).toBe(true);
      }
      expect(R.streams.length).toBeGreaterThanOrEqual(3);
      expect(R.bushes.filter((u) => u[3] === 0).length).toBeGreaterThan(800);
      expect(R.bushes.filter((u) => u[3] === 1).length).toBeGreaterThan(200);
    }
    // And no two estates have the same set in the same places.
    const key = (m: Made): string => m.landforms.map((f) => `${f.kind}@${Math.round(f.x)},${Math.round(f.z)}`).join(' ');
    expect(new Set(SEEDS.map((s) => key(get(s)))).size).toBe(SEEDS.length);
  });
});

describe('biomes', () => {
  it('the snowy mountain: higher country, snow lying on it, rock and no trees up high, and still a drive', () => {
    applyBiome('snow');
    try {
      for (const seed of [3, 2026, 77777]) {
        const m = generate(seed);
        const R = m.region;
        let top = 0;
        for (let i = 0; i < R.heights.length; i++) top = Math.max(top, R.heights[i]);
        expect(top).toBeGreaterThan(180);
        // Snow on the open hill: softer than the forest's firm slopes, and a packed track.
        const s = R.start;
        expect(softAt(m, s.x, s.z)).toBeLessThan(0.1);
        let sum = 0;
        let count = 0;
        for (let i = 0; i < R.softness.length; i += 977) {
          if (R.surface[i] === 0) {
            sum += R.softness[i] / 255;
            count++;
          }
        }
        expect(sum / count).toBeGreaterThan(0.3);
        // (The firmest of a stretch of it: the track may ford a burn near the yard.)
        const packed = Math.min(...m.route.slice(40, 140).map(([x, z]) => softAt(m, x, z)));
        expect(packed).toBeGreaterThan(0.07);
        expect(packed).toBeLessThan(0.16);
        // No trees above the tree line.
        const line = top * CONFIG.made.trees.treeLine;
        // (A few metres' grace: a tree at a cliff's foot is judged by the nearest point of the grid.)
        expect(R.trees.every(([x, z]) => heightAt(m, x, z) <= line + 15)).toBe(true);
        // The same promises of the drive as anywhere.
        let steepest = 0;
        for (let i = 20; i + 25 < m.route.length - 5; i += 5) steepest = Math.max(steepest, Math.abs(heightAt(m, ...m.route[i + 25]) - heightAt(m, ...m.route[i])) / 25);
        expect(steepest).toBeLessThan(0.2);
        expect(m.route.length).toBeGreaterThan(600);
        expect(heightAt(m, ...m.route[m.route.length - 1]) - heightAt(m, ...m.route[0])).toBeGreaterThan(30); // it climbs
        expect(R.lost).not.toBeNull();
        expect(Math.max(Math.abs(R.lost!.x), Math.abs(R.lost!.z))).toBeLessThan(R.sizeX / 2 - 120);
      }
      // Slippery: the tyres' grip on hard ground is down.
      expect(CONFIG.truck.tyre.mu).toBeCloseTo(0.8 * CONFIG.biomes.snow.grip, 5);
      expect(CONFIG.truck.mud.muLoss).toBeLessThan(0.52);
    } finally {
      applyBiome('forest');
    }
    // And the forest's settings are as they were.
    expect(CONFIG.truck.tyre.mu).toBeCloseTo(0.8, 5);
    expect(CONFIG.truck.mud.muLoss).toBe(0.52);
    expect(CONFIG.made.ground.hill).toEqual([110, 300]);
    expect(CONFIG.terrain.colours.grass).toBe(0x6f8f4a);
  });

  it('a room code carries the country in its first figure', () => {
    for (let index = 0; index < 4; index++) {
      for (let k = 0; k < 20; k++) {
        const code = roomCodeFor(index, 4);
        expect(code).toMatch(/^[1-9]\d{4}$/);
        expect(biomeIndexOfCode(code, 4)).toBe(index);
      }
    }
    // A tenth country (the compact glen) is carried by a first figure of 0.
    for (let k = 0; k < 20; k++) {
      const code = roomCodeFor(9, 10);
      expect(code).toMatch(/^0\d{4}$/);
      expect(Number(code)).toBeGreaterThan(0);
      expect(biomeIndexOfCode(code, 10)).toBe(9);
    }
    // Kinds after the ninth are told apart by the second figure (Saddell, the eleventh; "by the number", the twelfth).
    for (const index of [9, 10, 11]) {
      for (let k = 0; k < 20; k++) {
        const code = roomCodeFor(index, 12);
        expect(code).toMatch(/^0\d{4}$/);
        expect(Number(code)).toBeGreaterThan(0);
        expect(biomeIndexOfCode(code, 12)).toBe(index);
      }
    }
    for (let k = 0; k < 20; k++) expect(biomeIndexOfCode(roomCodeFor(8, 12), 12)).toBe(8);
  });
});
