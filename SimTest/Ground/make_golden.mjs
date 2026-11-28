// Makes SimTest/Ground/data/dig_golden.txt from Dead Iron's own dig map, so the C++ port is checked
// against the original rule for rule. Run with Node 22.6 or later:
//
//   node SimTest/Ground/make_golden.mjs <path to Dead Iron checkout at 64766a9> > SimTest/Ground/data/dig_golden.txt
//
// It copies src/sim/dig.ts into a temporary folder beside a stub config (CONFIG.dig and
// CONFIG.kit.shovel as at 64766a9) and runs it with Node's own TypeScript stripping.
import { mkdtempSync, readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { pathToFileURL } from 'node:url';

const root = process.argv[2];
if (!root) throw new Error('usage: make_golden.mjs <dead-iron checkout>');
const dir = mkdtempSync(join(tmpdir(), 'dig-golden-'));
mkdirSync(join(dir, 'sim'));
mkdirSync(join(dir, 'core'));
writeFileSync(join(dir, 'config.ts'), `export const CONFIG = { dig: { cell: 0.125, tile: 64, unit: 0.002, tread: 0.18, berm: 0.3, bermWidth: 0.25, maxTiles: 1000 }, kit: { shovel: { depth: 0.08, radius: 0.38 } } };\n`);
writeFileSync(join(dir, 'core', 'math.ts'), `export const len2 = (x: number, y: number): number => Math.sqrt(x * x + y * y);\n`);
writeFileSync(join(dir, 'sim', 'dig.ts'), readFileSync(join(root, 'src', 'sim', 'dig.ts'), 'utf8').replace("'../config'", "'../config.ts'").replace("'../core/math'", "'../core/math.ts'"));
const { DigMap } = await import(pathToFileURL(join(dir, 'sim', 'dig.ts')).href);

// A fixed, made-up day's work: ruts along curving lines either side of zero (so negative grid
// indices and tile edges are crossed), presses of every depth, and spadefuls in and out.
let seed = 12345;
const rnd = () => ((seed = (Math.imul(seed, 1103515245) + 12345) >>> 0) / 4294967296);
const d = new DigMap();
const ops = [];
for (let line = 0; line < 6; line++) {
  let x = (rnd() - 0.5) * 30;
  let z = (rnd() - 0.5) * 30;
  let a = rnd() * Math.PI * 2;
  for (let k = 0; k < 160; k++) {
    a += (rnd() - 0.5) * 0.2;
    x += Math.cos(a) * 0.1;
    z += Math.sin(a) * 0.1;
    const depth = rnd() < 0.05 ? 0.6 : rnd() * 0.3; // (0.6: past 255 steps, clamped)
    ops.push(['press', x, z, depth]);
    d.press(x, z, depth);
  }
}
for (let k = 0; k < 40; k++) {
  const x = (rnd() - 0.5) * 30;
  const z = (rnd() - 0.5) * 30;
  const fill = rnd() < 0.5;
  ops.push([fill ? 'fill' : 'dig', x, z, 0]);
  d.spade(x, z, fill);
}
const out = [];
out.push(`# Dead Iron dig.ts golden data (made by make_golden.mjs). ops, then outbox, then samples.`);
out.push(`ops ${ops.length}`);
for (const [kind, x, z, depth] of ops) out.push(`${kind} ${x.toPrecision(17)} ${z.toPrecision(17)} ${depth.toPrecision(17)}`);
out.push(`outbox ${d.outbox.length / 3}`);
for (let k = 0; k < d.outbox.length; k += 3) out.push(`${d.outbox[k]} ${d.outbox[k + 1]} ${d.outbox[k + 2]}`);
out.push(`tiles ${d.size}`);
const samples = [];
for (let k = 0; k < 1000; k++) samples.push([(rnd() - 0.5) * 34, (rnd() - 0.5) * 34]);
// (And most of them in and beside the ruts and holes, where the numbers are.)
for (let k = 0; k < 3000; k++) {
  const o = ops[Math.floor(rnd() * ops.length)];
  samples.push([o[1] + (rnd() - 0.5) * 1.2, o[2] + (rnd() - 0.5) * 1.2]);
}
out.push(`samples ${samples.length}`);
for (const [x, z] of samples) out.push(`${x.toPrecision(17)} ${z.toPrecision(17)} ${d.depthAt(x, z).toPrecision(17)} ${d.heightAt(x, z).toPrecision(17)}`);
process.stdout.write(out.join('\n') + '\n');
