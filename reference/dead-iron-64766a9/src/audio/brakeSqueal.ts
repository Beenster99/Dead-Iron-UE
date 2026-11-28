import { CONFIG } from '../config';
import { specOf } from '../sim/specs';
import { handBite, handPullOf } from '../sim/vehicle';
import type { TruckState } from '../sim/world';

/**
 * BRAKE SQUEAL: old drum brakes sing (owner, Nov 2026: "make the brakes a bit squeaky by
 * default").
 *
 * What is modelled: a drum squeals when a shoe rubs on it while it turns slowly. So, for
 * each wheel, how hard its shoes are on (the foot brake on all of them; the handbrake on
 * the rear ones; a brake rusted on, sim/decay.ts) and how fast the drum is turning under
 * them (the wheel's own spin, so a locked wheel is silent and a dragged one sings). The
 * squeal comes in as the drum starts to move (`from` m/s at the tread), is at its worst at
 * walking pace, and has gone by `gone` m/s: the note of a lorry drawing up. A light pedal
 * squeals nearly as much as a hard one (the square root).
 *
 * Returns how loud (0..1), how hard the loudest brake is on (0..1, which sharpens the
 * note), and that wheel's spin (rad/s, for the once-a-turn waver).
 */
export function brakeSqueal(t: TruckState): { level: number; effort: number; spin: number } {
  const K = CONFIG.audio.layers.squeal;
  const R = specOf(t).wheel.radius;
  let level = 0;
  let effort = 0;
  let spin = 0;
  t.wheels.forEach((w, i) => {
    const on = Math.min(1, Math.max(t.brake, i >= 2 ? handBite(handPullOf(t), specOf(t).brakes.bite) : 0, w.seized));
    if (on <= 0.02) return;
    const v = Math.abs(w.omega) * R;
    const rise = smooth((v - K.from) / (K.worst - K.from));
    const fall = 1 - smooth((v - K.worst) / (K.gone - K.worst));
    const l = Math.sqrt(on) * rise * fall;
    if (l > level) {
      level = l;
      effort = on;
      spin = w.omega;
    }
  });
  return { level, effort, spin };
}

const smooth = (x: number): number => {
  const u = Math.min(1, Math.max(0, x));
  return u * u * (3 - 2 * u);
};
