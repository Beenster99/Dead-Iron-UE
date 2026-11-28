/**
 * THE RAIN CAP ON A VERTICAL EXHAUST STACK (owner, 23 Nov 2026: "that cap should be animated so
 * that as you accelerate and air comes out the exhaust, it goes up, and it goes down when it's
 * ticking over"). A flat steel flap hinged at one edge of the pipe's mouth, lying shut over it by
 * its own weight. Drawing only, from the engine's state (`CONFIG.truck.stackCap`).
 *
 * What is modelled, as a flap on a hinge (its angle `a` from shut, rad):
 *   - the GAS: the engine breathes its swept volume every two turns; hot, it leaves swollen by
 *     `hot` (the first at no fuel, the second at full), and by the boost on a turbocharged engine.
 *     That volume a second through the pipe's mouth is the gas's speed `v`, and its push on the
 *     flap is the dynamic pressure, half rho v squared (rho of hot gas `rho`).
 *   - each cylinder BLOWS DOWN in a puff when its exhaust valve opens: the flow is not steady but a
 *     beat at the firing rate (`pulse`: how much of it comes in the puffs), so a slow tick-over
 *     knocks the flap in little lifts and a fast one blows a steady stream;
 *   - the flap's WEIGHT per area (`plate`, kg/m2) is the pressure that just lifts it; the push it
 *     feels falls away as it opens (the stream escapes under it), to nothing at `most`;
 *   - it swings as a plate on a hinge: gravity's turning over its weight's turning, 1.5 g / its
 *     length; damped by the air and the hinge (`damp`); and it rattles back onto the pipe when it
 *     drops (`bounce`).
 */
import type { TruckState } from '../sim/world';
import type { VehicleSpec } from '../sim/specs';

export interface StackCapSpec {
  hinge: number[];
  size: number[];
  pipe: number;
  litres: number;
  hot: number[];
  rho: number;
  plate: number;
  pulse: number;
  most: number;
  damp: number;
  bounce: number;
}

/** The flap's angle and how fast it is turning. */
export interface CapState {
  a: number;
  w: number;
}

const G = 9.81;

/**
 * The gas leaving her now: its push on a shut flap over the flap's own weight (1: it just lifts)
 * were it a steady stream (`steady`), how many puffs a second (`rate`: her firings), and where she
 * is in her firing (`phase`, in firings). The puffs are worked through within each step
 * (`stepCap`), never sampled once a frame: a frame is longer than a puff.
 */
export interface CapFlow {
  steady: number;
  rate: number;
  phase: number;
}

export function capFlow(C: StackCapSpec, spec: VehicleSpec, t: TruckState): CapFlow {
  const e = t.engine;
  const rpm = Math.max(0, e.rpm);
  // (Only an engine burning fuel blows hot; cranking, the starter pushes cold air through.)
  const burning = e.running || e.injecting;
  const fuel = burning ? Math.max(0, Math.min(1, e.fuel)) : 0;
  const swell = (burning ? C.hot[0] + (C.hot[1] - C.hot[0]) * fuel : 1) * (1 + (spec.engine.turbo?.gain ?? 0) * e.turbo * e.turbo);
  const flow = (C.litres / 1000) * (rpm / 120) * swell;
  const v = flow / (Math.PI * C.pipe * C.pipe);
  return { steady: (0.5 * C.rho * v * v) / (C.plate * G), rate: (rpm / 60) * (spec.engine.cylinders / 2), phase: e.phase };
}

/** The push at this point in a firing: each cylinder's blow-down, a sharp rise and fall a quarter of the firing long, the rest steady. */
function pushAt(C: StackCapSpec, f: CapFlow, phase: number): number {
  const x = phase - Math.floor(phase);
  const puff = x < 0.25 ? Math.sin((x / 0.25) * Math.PI) : 0;
  // (Scaled so the flow over a whole firing is still the steady one: a half sine over a quarter of it averages 1/(2 pi).)
  const beat = 1 - C.pulse + C.pulse * puff * 2 * Math.PI;
  return f.steady * beat * beat;
}

/** The flap moved on by `dt` s, the gas as `capFlow` gave it at the start of the step. */
export function stepCap(C: StackCapSpec, s: CapState, f: CapFlow, dt: number): void {
  const L = C.size[2];
  const swing = (1.5 * G) / L;
  // (Small steps: it is a quick little flap, and each puff is a few thousandths of a second: at
  // most 2 ms, and a sixteenth of a firing, so no step lands on the same point of every puff.)
  const n = Math.max(1, Math.ceil(dt / Math.min(0.002, f.rate > 0 ? 1 / (16 * f.rate) : 0.002)));
  const h = dt / n;
  for (let i = 0; i < n; i++) {
    const push = pushAt(C, f, f.phase + f.rate * h * i);
    const lift = push * Math.max(0, 1 - s.a / C.most);
    const acc = swing * (lift - Math.cos(s.a)) - C.damp * s.w;
    s.w += acc * h;
    s.a += s.w * h;
    if (s.a < 0) {
      s.a = 0;
      s.w = s.w < 0 ? -s.w * C.bounce : s.w;
    }
    if (s.a > C.most) {
      s.a = C.most;
      s.w = Math.min(0, s.w);
    }
  }
}
