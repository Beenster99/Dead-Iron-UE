import { writeFileSync } from 'node:fs';
import { expect, it } from 'vitest';
import { CONFIG } from '../../src/config';
import { applyBiome } from '../../src/world/biome';
import { generate, type Made } from '../../src/world/generate';
import { worksOf } from '../../src/view/truck/works';

/**
 * THE LONG ROUTE'S VALIDATION (docs/long-map-audit.md). Makes the map from many seeds and
 * checks each one against what the map is for, with the game's own numbers (the access
 * grading's: how deep a kind wades, how firm she needs the ground):
 *
 *   gates     every way through every gate is what it was designed to be, and one at least
 *             can be got through with what the starting truck carries (the Scout: hand winch
 *             and 20 m of cable, planks, shovel; she wades to 0.8 of her intake's height);
 *   no way round   with every gate shut, nothing a truck could drive over (no steeper than
 *             `SLOPE`, no deeper than she wades; trees and boulders not counted, so the
 *             check is generous to whoever tries) joins one stretch of the route to the next;
 *   branches  each is drivable; the hard one is too deep for the Scout and not for the
 *             Ranger found up the dead end;
 *   budget    no more ground, trees, rocks or track than the ordinary estates the Quest runs.
 *
 * `LONG_SEEDS=50 npm run validate:long` (default 10); the report goes to docs/long-map-validation.md.
 */
const SEEDS = Number((globalThis as { process?: { env?: Record<string, string> } }).process?.env?.LONG_SEEDS) || 10;
/** Ground steeper than this (rise over run) no truck crosses or climbs: past the tip angle across it, past the tyres' grip up it. */
const SLOPE = 0.6;
const START = 'scout';
const FOUND = 'ranger';
const wade = (kind: string): number => worksOf(kind).engine.intake[1] * CONFIG.access.wadeShare;
const intake = (kind: string): number => worksOf(kind).engine.intake[1];
type P2 = [number, number];

interface Row {
  seed: number;
  km: number;
  minutes: number;
  gates: string[];
  fails: string[];
  counts: Record<string, number>;
  ms: number;
}

/** A made place read as the game reads it: heights and softness between the grid's points, and the water's depth. */
function reader(made: Made) {
  const R = made.region;
  const half = R.sizeX / 2;
  const n = R.nx;
  const at = (x: number, z: number): [number, number, number, number] => {
    const fc = Math.min(n - 1.001, Math.max(0, (x + half) / R.cell));
    const fr = Math.min(n - 1.001, Math.max(0, (z + half) / R.cell));
    return [Math.floor(fc), Math.floor(fr), fc - Math.floor(fc), fr - Math.floor(fr)];
  };
  const height = (x: number, z: number): number => {
    const [c, r, u, v] = at(x, z);
    const H = R.heights;
    return (H[r * n + c] * (1 - u) + H[r * n + c + 1] * u) * (1 - v) + (H[(r + 1) * n + c] * (1 - u) + H[(r + 1) * n + c + 1] * u) * v;
  };
  const soft = (x: number, z: number): number => {
    const [c, r] = at(x + R.cell / 2, z + R.cell / 2);
    return R.softness[r * n + c] / 255;
  };
  const slope = (x: number, z: number): number => Math.hypot(height(x + 2, z) - height(x - 2, z), height(x, z + 2) - height(x, z - 2)) / 4;
  // The water, as sim/water.ts has it: within a burn's width of its line, the surface there less the ground. (Its stretches on a 40 m grid, to find the near ones quickly.)
  const cells = new Map<number, [number, number, number, number, number, number, number][]>();
  for (const b of R.streams) for (let i = 0; i + 1 < b.pts.length; i++) {
    const [ax, az] = b.pts[i];
    const [bx, bz] = b.pts[i + 1];
    const key = Math.floor(ax / 40) * 4096 + Math.floor(az / 40);
    (cells.get(key) ?? cells.set(key, []).get(key)!).push([ax, az, bx, bz, b.surface?.[i] ?? 0, b.surface?.[i + 1] ?? 0, b.width]);
  }
  const depth = (x: number, z: number): number => {
    let best = 0;
    let bd = Infinity;
    for (let dx = -1; dx <= 1; dx++) for (let dz = -1; dz <= 1; dz++)
      for (const [ax, az, bx, bz, sa, sb, w] of cells.get((Math.floor(x / 40) + dx) * 4096 + Math.floor(z / 40) + dz) ?? []) {
        const l2 = (bx - ax) ** 2 + (bz - az) ** 2 || 1;
        const u = Math.min(1, Math.max(0, ((x - ax) * (bx - ax) + (z - az) * (bz - az)) / l2));
        const d = Math.hypot(ax + (bx - ax) * u - x, az + (bz - az) * u - z);
        if (d <= w && d < bd) [bd, best] = [d, Math.max(0, sa + (sb - sa) * u - height(x, z))];
      }
    return best;
  };
  return { R, half, height, soft, slope, depth };
}

/** Along a line: its steepest 5 m (rise over run), the deepest water on it, the softest ground, the most it leans across. */
function along(rd: ReturnType<typeof reader>, pts: P2[]): { grade: number; depth: number; soft: number; cross: number } {
  let grade = 0;
  let depth = 0;
  let soft = 0;
  let cross = 0;
  for (let i = 5; i < pts.length - 5; i++) {
    const [x, z] = pts[i];
    const [ax, az] = pts[i - 3];
    const [bx, bz] = pts[i + 3];
    const l = Math.hypot(bx - ax, bz - az) || 1;
    grade = Math.max(grade, Math.abs(rd.height(bx, bz) - rd.height(ax, az)) / l);
    const nx = (bz - az) / l;
    const nz = -(bx - ax) / l;
    cross = Math.max(cross, Math.abs(rd.height(x + nx * 1.2, z + nz * 1.2) - rd.height(x - nx * 1.2, z - nz * 1.2)) / 2.4);
    depth = Math.max(depth, rd.depth(x, z));
    soft = Math.max(soft, rd.soft(x, z));
  }
  return { grade, depth, soft, cross };
}

function check(seed: number, budget: Record<string, number> | null): Row {
  const t0 = Date.now();
  const made = generate(seed);
  const ms = Date.now() - t0;
  const rd = reader(made);
  const R = made.region;
  const L = made.long!;
  const fails: string[] = [];
  const need = (ok: boolean, what: string): void => {
    if (!ok) fails.push(what);
  };
  const km = (made.route.length - 1) / 1000;
  need(km >= 8 && km <= 12, `route ${km.toFixed(1)} km`);
  need(made.route.every(([x, z]) => Math.abs(x) < rd.half - 60 && Math.abs(z) < rd.half - 60), 'route leaves the estate');

  // ---- the gates: each way through is what it was designed to be -------------------------------
  const anchorNear = (x: number, z: number, r: number): boolean => R.anchors.some((a) => Math.hypot(a.x - x, a.z - z) < r);
  const cable = CONFIG.kit.puller.cable - 2;
  const gates: string[] = [];
  let water = 0;
  for (const g of L.gates) {
    let through = 0;
    const said: string[] = [];
    for (const l of g.lanes) {
      const a = along(rd, l.pts);
      let ok = false;
      if (l.kind === 'bog') {
        // A wallow: soft enough to stop her, a tree within the hand winch's cable of every metre of it, and a few metres with only one side to pull from.
        const mud = l.pts.filter(([x, z]) => rd.soft(x, z) > 0.7);
        ok = a.soft >= 0.78 && mud.length >= 16 && mud.every(([x, z]) => anchorNear(x, z, cable)) && a.depth < 0.3;
        said.push(`bog ${mud.length} m at ${a.soft.toFixed(2)}`);
      } else if (l.kind === 'ford' || l.kind === 'shallow') {
        ok = a.depth > 0.2 && a.depth <= wade(START) * 0.8 && a.grade < 0.3;
        said.push(`${l.kind} ${a.depth.toFixed(2)} m`);
      } else if (l.kind === 'deep') {
        // The wrong line: deeper than the shallow one, a gamble for the starting truck (within a hand of her intake).
        ok = true;
        need(a.depth > 0.5 && a.depth < intake(START), `gate ${g.kind}: deep line ${a.depth.toFixed(2)} m`);
        said.push(`deep ${a.depth.toFixed(2)} m`);
      } else if (l.kind === 'rocks') {
        ok = a.grade > 0.15 && a.grade < 0.5 && a.depth < 0.1;
        said.push(`rocks ${(a.grade * 100).toFixed(0)} %`);
      } else if (l.kind === 'ledge') {
        ok = a.cross > 0.2 && a.cross < 0.5 && a.grade < 0.3;
        said.push(`ledge ${(a.cross * 100).toFixed(0)} % across`);
      } else if (l.kind === 'easy') {
        ok = a.grade < 0.32;
        said.push(`round ${(a.grade * 100).toFixed(0)} %`);
      } else if (l.kind === 'direct') {
        // Straight down and up: steep enough to want the winch, with a tree at each rim.
        ok = a.grade > 0.3 && a.grade < SLOPE + 0.05;
        said.push(`direct ${(a.grade * 100).toFixed(0)} %`);
      }
      need(ok, `seed ${seed} gate ${g.kind} lane ${l.kind}: ${said[said.length - 1]} (grade ${a.grade.toFixed(2)}, depth ${a.depth.toFixed(2)}, soft ${a.soft.toFixed(2)}, cross ${a.cross.toFixed(2)})`);
      if (ok && l.kind !== 'deep') through++;
    }
    need(through > 0, `gate ${g.kind}: no way through for the ${START}`);
    if (g.lanes.every((l) => l.kind === 'bog' || along(rd, l.pts).depth > 0.2)) water++;
    gates.push(said.join(' | '));
  }
  need(water > 0, 'no gate where every way is mud or water');

  // ---- no way round: with every gate shut, each stretch of the route is an island ---------------
  // The ground's own 2.5 m grid, of what a truck could drive over at all; the gates' lanes shut (to 5 m either side of each).
  const step = 2.5;
  const m = Math.floor(R.sizeX / step) + 1;
  const open = new Uint8Array(m * m);
  const high = new Float32Array(m * m);
  for (let r = 0; r < m; r++) for (let c = 0; c < m; c++) {
    const x = -rd.half + c * step;
    const z = -rd.half + r * step;
    high[r * m + c] = rd.height(Math.min(rd.half - 1, x), Math.min(rd.half - 1, z));
    open[r * m + c] = rd.slope(x, z) <= SLOPE && rd.depth(x, z) <= wade(START) ? 1 : 0;
  }
  const cellOf = (x: number, z: number): number => Math.round((z + rd.half) / step) * m + Math.round((x + rd.half) / step);
  const laneCell = new Set<number>();
  for (const g of L.gates) for (const l of g.lanes) for (const [x, z] of l.pts) for (let dx = -2; dx <= 2; dx++) for (let dz = -2; dz <= 2; dz++) laneCell.add(cellOf(x + dx * step, z + dz * step));
  for (const g of L.gates) for (const l of g.lanes) {
    // (All of each lane but where it leaves and rejoins the track: a way round has to leave the track before the gate and come back to it after.)
    const from = 25;
    const to = l.pts.length - 25;
    for (let i = from; i < to; i++) for (let dx = -2; dx <= 2; dx++) for (let dz = -2; dz <= 2; dz++) open[cellOf(l.pts[i][0] + dx * step, l.pts[i][1] + dz * step)] = 0;
  }
  // (The loop is a gate too: its stair.)
  for (const b of L.branches) if (b.kind === 'loop') for (let i = 25; i < b.pts.length - 25; i++) for (let dx = -2; dx <= 2; dx++) for (let dz = -2; dz <= 2; dz++) open[cellOf(b.pts[i][0] + dx * step, b.pts[i][1] + dz * step)] = 0;
  // Where along the route each gate is (the route's nearest point to its middle), and so the stretches between.
  const routeAt = (p: P2): number => {
    let best = 0;
    let bd = Infinity;
    for (let i = 0; i < made.route.length; i += 4) {
      const d = Math.hypot(made.route[i][0] - p[0], made.route[i][1] - p[1]);
      if (d < bd) [bd, best] = [d, i];
    }
    return best;
  };
  const marks = [0, ...L.gates.map((g) => routeAt(g.at)).sort((a, b) => a - b), made.route.length - 1];
  const fill = new Int8Array(m * m).fill(-1);
  for (let s = 0; s + 1 < marks.length; s++) {
    const mid = made.route[Math.round((marks[s] + marks[s + 1]) / 2)];
    const stack = [cellOf(mid[0], mid[1])];
    while (stack.length) {
      const i = stack.pop()!;
      if (fill[i] >= 0 || !open[i]) continue;
      fill[i] = s;
      const c = i % m;
      const r = Math.floor(i / m);
      // (From one point to the next only where the step between them is no steeper either.)
      const go = (j: number): void => {
        if (Math.abs(high[j] - high[i]) <= SLOPE * step) stack.push(j);
      };
      if (c > 0) go(i - 1);
      if (c < m - 1) go(i + 1);
      if (r > 0) go(i - m);
      if (r < m - 1) go(i + m);
    }
  }
  /** (For a failure's report.) The way found from the stretch `s0` into `s`: a few of its points, each with the slope and the water there. */
  const wayRound = (s0: number, s: number): string => {
    const from = made.route[Math.round((marks[s0] + marks[s0 + 1]) / 2)];
    const to = made.route[Math.round((marks[s] + marks[s + 1]) / 2)];
    const prev = new Int32Array(m * m).fill(-2);
    const queue = [cellOf(from[0], from[1])];
    prev[queue[0]] = -1;
    const goal = cellOf(to[0], to[1]);
    for (let q = 0; q < queue.length && prev[goal] === -2; q++) {
      const i = queue[q];
      for (const j of [i - 1, i + 1, i - m, i + m]) if (j >= 0 && j < m * m && open[j] && prev[j] === -2 && Math.abs(high[j] - high[i]) <= SLOPE * step) {
        prev[j] = i;
        queue.push(j);
      }
    }
    const path: number[] = [];
    for (let i = goal; i >= 0 && prev[i] !== -2; i = prev[i]) path.push(i);
    const at = (i: number): string => {
      const x = -rd.half + (i % m) * step;
      const z = -rd.half + Math.floor(i / m) * step;
      return `(${x},${z}: ${rd.slope(x, z).toFixed(2)}, ${rd.depth(x, z).toFixed(2)} m)`;
    };
    // (Its points furthest from the route's own line are where it goes round.)
    const off = (i: number): number => Math.min(...made.route.filter((_, k) => k % 8 === 0).map(([x, z]) => Math.hypot(x + rd.half - (i % m) * step, z + rd.half - Math.floor(i / m) * step)));
    return path.filter((_, k) => k % 24 === 0).sort((a, b) => off(b) - off(a)).slice(0, 4).map(at).join(' ') + ((globalThis as { process?: { env?: Record<string, string> } }).process?.env?.LONG_PATH ? ' NEAR A GATE ' + path.filter((i, k) => k % 3 === 0 && L.gates.some((g) => Math.hypot(g.at[0] + rd.half - (i % m) * step, g.at[1] + rd.half - Math.floor(i / m) * step) < 75)).map((i) => `${-rd.half + (i % m) * step},${-rd.half + Math.floor(i / m) * step},${high[i].toFixed(1)}`).join(' ') : '');
  };
  for (let s = 0; s + 1 < marks.length; s++) {
    // (Its own stretch of the route, clear of the gates at its ends, must all be the one island.)
    let wrong = 0;
    let shut = 0;
    let other = 0;
    for (let i = marks[s] + 140; i < marks[s + 1] - 140; i += 10) {
      const c = cellOf(made.route[i][0], made.route[i][1]);
      // (Where the route runs through a gate's own lane, that lane is shut on purpose: not counted.)
      if (laneCell.has(c)) continue;
      const f = fill[c];
      if (f < 0) shut++;
      else if (f !== s) {
        wrong++;
        other = f;
      }
    }
    need(wrong === 0, `stretch ${s + 1} of the route joins another round a gate (${wrong} points)${wrong ? ` (stretch ${other + 1}): by ` + wayRound(other, s) : ''}`);
    // (And the track itself is drivable all along it: a point or two may be a hole of a washout.)
    need(shut <= 3, `stretch ${s + 1} of the route: ${shut} points of the track are not drivable`);
  }

  // ---- the branches ------------------------------------------------------------------------------
  need(L.branches.filter((b) => b.kind === 'dead').length === 1 && R.jobs.some((j) => j.id === 'truck-glen' && j.cls === 1), 'no dead end with a wreck');
  need(L.branches.some((b) => b.kind === 'loop'), 'no loop');
  need(L.branches.some((b) => b.kind === 'hard') && R.jobs.some((j) => j.id === 'truck-depot'), 'no hard branch');
  for (const b of L.branches) {
    const a = along(rd, b.pts);
    if (b.kind === 'hard') need(a.depth > intake(START) && a.depth <= wade(FOUND) && a.grade < 0.3, `hard branch: ${a.depth.toFixed(2)} m deep, grade ${a.grade.toFixed(2)}`);
    else need(a.depth <= wade(START) * 0.8 && a.grade < 0.36, `${b.kind} branch: ${a.depth.toFixed(2)} m deep, grade ${a.grade.toFixed(2)}`);
    gates.push(`${b.kind} branch ${(b.pts.length / 1000).toFixed(2)} km, ${(a.grade * 100).toFixed(0)} %, water ${a.depth.toFixed(2)} m`);
  }

  // ---- the budget: no more than an ordinary estate has ----------------------------------------------
  const counts: Record<string, number> = {
    grid: R.nx * R.nz,
    trees: R.trees.length,
    rocks: R.rocks.length,
    anchors: R.anchors.length,
    bushes: R.bushes.length,
    buildings: R.buildings.length,
    track: (R.ways ?? []).reduce((s, w) => s + w.length, 0),
    water: R.streams.reduce((s, b) => s + b.pts.length, 0),
  };
  if (budget) for (const k of Object.keys(counts)) need(counts[k] <= budget[k], `${k}: ${counts[k]} over the estates' ${budget[k]}`);
  // How long the drive is, reckoned: the track at 18 km/h (what the drive check's driver averages in low range), and each gate two and a half minutes more.
  const minutes = (km / 18) * 60 + L.gates.length * 2.5;
  need(minutes >= 40 && minutes <= 60, `reckoned ${minutes.toFixed(0)} minutes`);
  return { seed, km, minutes, gates, fails, counts, ms };
}

it(`the long route, made from ${SEEDS} seeds`, () => {
  // The budget: the most that five ordinary estates have of each thing.
  applyBiome('forest');
  const budget: Record<string, number> = {};
  for (const seed of [1, 2, 3, 4, 5]) {
    const R = generate(seed).region;
    const c: Record<string, number> = { grid: R.nx * R.nz, trees: R.trees.length, rocks: R.rocks.length, anchors: R.anchors.length, bushes: R.bushes.length, buildings: R.buildings.length, track: (R.ways ?? []).reduce((s, w) => s + w.length, 0) + (R.trails ?? []).reduce((s, w) => s + w.pts.length, 0), water: R.streams.reduce((s, b) => s + b.pts.length, 0) };
    for (const k of Object.keys(c)) budget[k] = Math.max(budget[k] ?? 0, c[k]);
  }
  applyBiome('long');
  const rows: Row[] = [];
  // (`LONG_ONLY=7919,15838`: just those seeds, to look into a failure; no report is written then.)
  const only = (globalThis as { process?: { env?: Record<string, string> } }).process?.env?.LONG_ONLY;
  const seeds = only ? only.split(',').map(Number) : Array.from({ length: SEEDS }, (_, i) => ((i + 1) * 7919) % 99991);
  for (const seed of seeds) rows.push(check(seed, budget));
  const bad = rows.filter((r) => r.fails.length);
  const most = (k: string): number => Math.max(...rows.map((r) => r.counts[k]));
  const out = [
    '# The long route: validation',
    '',
    `Made from ${rows.length} seeds by \`npm run validate:long\` (tools/longmap/validate.ts). **${rows.length - bad.length} of ${rows.length} pass.**`,
    '',
    `Checked for each: every way through every gate is as designed and one at least can be got through with the ${START}'s kit; with the gates shut no drivable ground (no steeper than ${SLOPE * 100} %, no deeper than she wades, trees and boulders not counted) joins one stretch of the route to the next; the branches; and no more ground, trees, rocks or track than five ordinary estates.`,
    '',
    '| | long route (most) | ordinary estates (most) |',
    '|---|---|---|',
    ...Object.keys(budget).map((k) => `| ${k} | ${most(k)} | ${budget[k]} |`),
    '',
    `Route: ${Math.min(...rows.map((r) => r.km)).toFixed(1)} to ${Math.max(...rows.map((r) => r.km)).toFixed(1)} km; reckoned ${Math.min(...rows.map((r) => r.minutes)).toFixed(0)} to ${Math.max(...rows.map((r) => r.minutes)).toFixed(0)} minutes (track at 18 km/h, two and a half minutes more at each gate: not timed by a player). Making one: ${Math.max(...rows.map((r) => r.ms))} ms at most.`,
    '',
    '| seed | km | result |',
    '|---|---|---|',
    ...rows.map((r) => `| ${r.seed} | ${r.km.toFixed(1)} | ${r.fails.length ? 'FAIL: ' + r.fails.join('; ') : 'pass'} |`),
    '',
    `One seed's gates in order (${rows[0].seed}): ${rows[0].gates.join('; ')}.`,
    '',
  ].join('\n');
  if (!only) writeFileSync('docs/long-map-validation.md', out);
  console.log(`${rows.length - bad.length}/${rows.length} pass; km ${rows.map((r) => r.km.toFixed(1)).join(' ')}`);
  console.log(Object.keys(budget).map((k) => `${k} ${most(k)}/${budget[k]}`).join('  '));
  console.log(rows[0].gates.join('\n'));
  for (const r of bad.slice(0, 6)) console.log(`seed ${r.seed}: ${r.fails.slice(0, 6).join('\n   ')}`);
  expect(bad.length).toBe(0);
});
