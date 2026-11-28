// Dumps Dead Iron's per-kind works (src/view/truck/works.ts) and exhaust outlets to Data/Fix/works.json.
// From the repository root: npx esbuild Tools/fix/dump_works.ts --bundle --platform=node --outfile=build/dump_works.js
// (with three and esbuild installed), then: node build/dump_works.js > works.raw.json, and reformat.
import { worksOf, dashPointOf } from '../../reference/dead-iron-64766a9/src/view/truck/works';
import { SPECS } from '../../reference/dead-iron-64766a9/src/sim/specs';
const out: Record<string, unknown> = {};
for (const kind of ['ranger','surveyor','carrier','drover','scout','wayfarer','colossus','sixty','thane']) {
  const w = worksOf(kind);
  const s = (SPECS as any)[kind] ?? {};
  const g = w.cab.gauges;
  out[kind] = {
    engine: { radiatorCap: w.engine.radiatorCap, oilFiller: w.engine.oilFiller, dipstick: w.engine.dipstick, primer: w.engine.primer, stop: w.engine.stop, bleedScrew: w.engine.bleedScrew, bowl: w.engine.bowl, intake: w.engine.intake },
    filler: w.filler, locker: w.locker, exhaust: s.exhaust ?? null,
    dash: { oil: dashPointOf(w.cab.dash, g.x[0], g.u), water: dashPointOf(w.cab.dash, g.x[1], g.u), volts: dashPointOf(w.cab.dash, g.x[2], g.u), fuel: dashPointOf(w.cab.dash, g.x[3], g.u), rev: dashPointOf(w.cab.dash, g.rev.x, g.rev.u), radius: g.radius, revRadius: g.rev.radius, tilt: w.cab.dash.tilt }
  };
}
console.log(JSON.stringify(out, (k, v) => typeof v === 'number' ? Math.round(v * 10000) / 10000 : v, 1));
