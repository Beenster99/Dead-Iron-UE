/**
 * Swaps Dead Iron's cheap hooks and eyes for real ones (hooks.ts) as its code is loaded for the
 * export: a vite plugin, so the Dead Iron checkout itself is never changed. Each swap names the
 * exact text it replaces at the pinned commit and how many times it must be found; if Dead Iron's
 * code differs, the export stops and says which (a hook or eye silently left cheap would not be
 * seen until someone looked at her).
 *
 * The swapped code calls `globalThis.__diUE` (set by export.test.ts before the drawings load).
 */
import type { Plugin } from 'vite';

interface Swap {
  file: string; // path under src/view/truck/
  from: string | RegExp;
  to: string;
  count: number; // how many times it must be found
}

const G = '(globalThis as any).__diUE';

export const SWAPS: Swap[] = [
  // Every lifting eye (engines and gearboxes): a ring with a hole on its welded pad.
  {
    file: 'shapes.ts',
    from: "return [span(at[0] - 0.03, at[0] + 0.03, at[1] - 0.05, at[1] - 0.035, at[2] - 0.04, at[2] + 0.04, 0x8a8d8f, 'bare'), drum('x', 0.035, 0.014, at, 0x8a8d8f, 10, 'bare')];",
    to: `return ${G}.steelEye(at);`,
    count: 1,
  },
  // The Ranger's (and the kinds on her chassis) towing hook at her tail: a forged hook, its shank out
  // of a shorter bracket (the old block reached the hook's middle and hid half the bight).
  {
    file: 'chassis.ts',
    from: "g.push(span(-0.05, 0.05, 0.86, 0.96, R.rear + 0.04, R.rear + 0.15, P.iron, 'machinery'));",
    to: "g.push(span(-0.05, 0.05, 0.86, 0.96, R.rear + 0.04, R.rear + 0.085, P.iron, 'machinery'));",
    count: 1,
  },
  {
    file: 'chassis.ts',
    from: "g.push(part(new THREE.TorusGeometry(0.05, 0.02, 5, 8, Math.PI * 1.4).rotateY(Math.PI / 2).rotateX(-0.3).translate(0, 0.97, R.rear + 0.15), P.iron, 'bare'));",
    to: `g.push(...${G}.towHook([0, 0.97, R.rear + 0.15], 1, P.iron));`,
    count: 1,
  },
  // The Colossus's tow hook at her tail was a plain block: the block is its bracket, the hook behind it.
  {
    file: 'colossus.ts',
    from: "g.push(span(-0.1, 0.1, 0.85, 1.05, B.box.z1, B.box.z1 + 0.1, P.iron, 'machinery'));",
    to: `g.push(span(-0.1, 0.1, 0.85, 1.05, B.box.z1, B.box.z1 + 0.1, P.iron, 'machinery'), ...${G}.towHook([0, 0.95, B.box.z1 + 0.16], 1.4, P.iron));`,
    count: 1,
  },
  // Towing and lashing eyes: round, not five-by-eight-sided.
  ...['chassis.ts', 'colossus.ts', 'drover.ts', 'scout.ts', 'wayfarer.ts', 'carrier.ts'].map(
    (file): Swap => ({ file, from: /new THREE\.TorusGeometry\(([\d.]+), ([\d.]+), 5, (?:8|10)\)/g, to: 'new THREE.TorusGeometry($1, $2, 10, 24)', count: -1 }),
  ),
];

export function hooksPlugin(): Plugin {
  return {
    name: 'dead-iron-ue-hooks',
    enforce: 'pre',
    transform(code: string, id: string) {
      const clean = id.replace(/\\/g, '/').split('?')[0];
      // --trace (export_vehicles.py): each piece remembers the line of src/view/truck/*.ts that drew it.
      if (process.env.DI_TRACE_OUT && clean.endsWith('/src/view/geometry.ts')) {
        const from = "g.setAttribute('paint', new THREE.BufferAttribute(new Float32Array(n).fill(paintIndex(paint)), 1));";
        if (!code.includes(from)) throw new Error('trace: geometry.ts changed');
        return { code: code.replace(from, from + " g.setAttribute('src', new THREE.BufferAttribute(new Float32Array(n).fill((globalThis as any).__srcId(new Error().stack)), 1));"), map: null };
      }
      let out = code;
      let changed = false;
      for (const s of SWAPS) {
        if (!clean.endsWith(`/src/view/truck/${s.file}`)) continue;
        const key = `${s.file}: ${String(s.from).slice(0, 60)}`;
        let n = 0;
        if (typeof s.from === 'string') {
          n = out.split(s.from).length - 1;
          out = out.split(s.from).join(s.to);
        } else {
          n = (out.match(s.from) ?? []).length;
          out = out.replace(s.from, s.to);
        }
        if (s.count >= 0 && n !== s.count) throw new Error(`hooks: ${key} found ${n} times in Dead Iron's ${s.file}, not ${s.count} (its code changed?)`);
        if (s.count < 0 && n === 0) throw new Error(`hooks: ${key} not found in Dead Iron's ${s.file}`);
        changed = changed || n > 0;
      }
      return changed ? { code: out, map: null } : null;
    },
  };
}
