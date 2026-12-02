// Dumps Dead Iron's per-kind works (src/view/truck/works.ts) and exhaust outlets to Data/Fix/works.json,
// and each kind's driving seat (her driver's eye, CONFIG driverEye / passengerEye, and where the cab's
// controls are to be clicked: truckView.ts's placing of them) to Data/Vehicles/cabs.json.
// From the repository root, with three and esbuild installed somewhere of your own:
//   npx esbuild Tools/fix/dump_works.ts --bundle --platform=node --outfile=build/dump_works.js
//   node build/dump_works.js works > works.raw.json      (then reformat into Data/Fix/works.json)
//   node build/dump_works.js cabs > Data/Vehicles/cabs.json
import { worksOf, dashPointOf } from '../../reference/dead-iron-64766a9/src/view/truck/works';
import { SPECS } from '../../reference/dead-iron-64766a9/src/sim/specs';
import { CONFIG } from '../../reference/dead-iron-64766a9/src/config';
const KINDS = ['ranger', 'surveyor', 'carrier', 'drover', 'scout', 'wayfarer', 'colossus', 'sixty', 'thane'];
const round = (k: string, v: unknown) => (typeof v === 'number' ? Math.round(v * 10000) / 10000 : v);

function works(): Record<string, unknown> {
  const out: Record<string, unknown> = {};
  for (const kind of KINDS) {
    const w = worksOf(kind);
    const s = (SPECS as any)[kind] ?? {};
    const g = w.cab.gauges;
    out[kind] = {
      engine: { radiatorCap: w.engine.radiatorCap, oilFiller: w.engine.oilFiller, dipstick: w.engine.dipstick, primer: w.engine.primer, stop: w.engine.stop, bleedScrew: w.engine.bleedScrew, bowl: w.engine.bowl, intake: w.engine.intake },
      filler: w.filler, locker: w.locker, exhaust: s.exhaust ?? null, winchBox: w.winchBox ?? null,
      dash: { oil: dashPointOf(w.cab.dash, g.x[0], g.u), water: dashPointOf(w.cab.dash, g.x[1], g.u), volts: dashPointOf(w.cab.dash, g.x[2], g.u), fuel: dashPointOf(w.cab.dash, g.x[3], g.u), rev: dashPointOf(w.cab.dash, g.rev.x, g.rev.u), radius: g.radius, revRadius: g.rev.radius, tilt: w.cab.dash.tilt },
    };
  }
  return out;
}

// A floor or dash lever's knob standing at the middle of its throw (truckView.ts: the arm turns
// about x by its notch's angle, so its knob is `length` up the arm), and a reach round it that
// covers the knob at either end of its throw (+-0.35 rad, NotchLever's notches) and a hand's slack.
type V3 = [number, number, number];
function lever(at: { pivot: readonly number[]; length: number }): { at: V3; reach: number } {
  return { at: [at.pivot[0], at.pivot[1] + at.length, at.pivot[2]], reach: Math.max(0.06, at.length * Math.sin(0.35) + 0.03) };
}

// The port's own change to a seat: the Thane's driver's eye (her head out of her hatch in Dead Iron)
// stands 8 cm under her hull's top plate in her exported model, which has no hatch cut in it, so the
// eye would be in the plate or shut in the hull. It is lifted this much (m), his head and shoulders
// out over the plate (SimTest/Cab checks it clears her by more than Unreal's 10 cm near plane).
const EYE_LIFT: Record<string, number> = { thane: 0.4 };

function cabs(): Record<string, unknown> {
  const out: Record<string, unknown> = {
    _note:
      "Each kind's driving seat, from Dead Iron at 64766a9 (dumped by Tools/fix/dump_works.ts): eye is her driver's eye (CONFIG driverEye, the Thane's lifted 40 cm, out over her hull's top plate: EYE_LIFT; the passenger's is passengerEye), and controls are the cab's controls where they are clicked from the seat (src/view/truckView.ts places them from src/view/truck/works.ts): a dash switch at its face, a lever at its knob in the middle of its throw, each with a reach (m) round it. Design frame: metres, x right, y up from the ground, -z forward, origin midway between her axles. A kind with no seat (a trailer) has none.",
  };
  for (const kind of KINDS) {
    const s = (SPECS as any)[kind];
    if (!s || s.trailer) continue;
    const C = worksOf(kind).cab;
    const tracked = !!s.track;
    const controls: Record<string, unknown>[] = [];
    const dash = (id: string, label: string, p: { x: number; u: number }, reach = 0.045) => controls.push({ id, label, at: dashPointOf(C.dash, p.x, p.u, 0.02), reach });
    const floor = (id: string, label: string, p: { pivot: readonly number[]; length: number }) => controls.push({ id, label, ...lever(p) });
    dash('master', 'Battery master switch', C.master);
    dash('starter', 'Starter (hold)', C.starter);
    dash('stop', 'Engine stop: pull to stop her, push back in to run', C.stop);
    dash('lamps', 'Headlamps', C.lamps);
    if (s.workLights && C.work) dash('workLights', 'Work lights (over her deck)', C.work);
    floor('gear', 'Gear stick', C.gear);
    if (!tracked) {
      floor('range', 'Range: forward HIGH, back LOW (in neutral or stopped)', C.range);
      floor('fourWD', 'Front axle: forward rear-wheel drive, back FOUR-WHEEL DRIVE', C.fourWD);
      floor('diffLock', s.diffLock?.front ? 'Differentials, front and rear: forward open, back LOCKED' : 'Rear differential: forward open, back LOCKED', C.diffLock);
    }
    // (A car's handbrake, the Scout's, lies along her tunnel and is pulled up: clicked at its grip, in the
    // middle of its lift. Dead Iron's CONFIG.controls.carHandbrake: rest 0.12, top 0.72 rad, grip 0.12 m.)
    if ((C as any).carHandbrake) {
      const H = (CONFIG as any).controls.carHandbrake;
      const a = (H.rest + H.top) / 2;
      const along = C.handbrake.length - H.grip / 2;
      const p = C.handbrake.pivot;
      const r = (v: number): number => +v.toFixed(4);
      controls.push({ id: 'handbrake', label: 'Handbrake: pull UP', at: [r(p[0]), r(p[1] + along * Math.sin(a)), r(p[2] - along * Math.cos(a))], reach: r(H.grip / 2 + 0.05) });
    } else floor('handbrake', 'Handbrake: back ON', C.handbrake);
    floor('handThrottle', 'Hand throttle: back for more revs', C.handThrottle);
    if (!s.noWinch) floor('winch', 'Winch: back to WIND IN, forward to pay out (hold)', C.winch);
    if (s.ctis && C.ctis) floor('ctis', 'AIR (tyres): forward to let them DOWN, back to pump them UP (engine running), middle to hold', C.ctis);
    out[kind] = {
      eye: [s.driverEye[0], s.driverEye[1] + (EYE_LIFT[kind] ?? 0), s.driverEye[2]],
      passengerEye: s.passengerEye,
      steering: tracked ? null : { centre: C.steering.centre, tilt: C.steering.tilt, radius: C.steering.radius },
      dash: C.dash,
      controls,
    };
  }
  return out;
}

console.log(JSON.stringify(process.argv[2] === 'cabs' ? cabs() : works(), round, 1));
