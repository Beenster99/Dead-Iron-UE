import * as THREE from 'three';
import { part } from '../geometry';
import { CABIN, DIFF_X, LOCKER, LOCKER_LID, PAINT, RAIL, SPRING, TANK, TRANSFER, WHEELBASE_FRONT, WHEELBASE_REAR } from './layout';
import { ball, bothSides, drum, liftEye, panelSince, pipe, planShape, rod, span, tilted, turned, type G, type V3, panel } from './shapes';
import { GEARBOX_EYES } from '../../sim/parts';

/**
 * The chassis: the ladder frame and everything bolted to it that isn't the engine, the cab
 * or the bed. Bumpers and the winch on its front, gearbox and transfer box, fuel tank and
 * battery locker, air tanks, the exhaust and its stack, lamps and the towing hook.
 */
const P = PAINT;

export function chassisParts(): G[] {
  const g: G[] = [];
  const R = RAIL;

  // ---- the frame: two channel-section rails (web and two flanges) and the crossmembers ----
  g.push(
    ...bothSides([
      span(R.x - 0.005, R.x + 0.035, R.bottom, R.top, R.front, R.rear, P.chassis, 'chassis'),
      span(R.x - 0.075, R.x + 0.035, R.top - 0.022, R.top, R.front, R.rear, P.chassis, 'chassis'),
      span(R.x - 0.075, R.x + 0.035, R.bottom, R.bottom + 0.022, R.front, R.rear, P.chassis, 'chassis'),
    ]),
  );
  for (const z of [-1.47, -0.3, 0.95, 2.7]) {
    g.push(span(-R.x, R.x, R.bottom + 0.03, R.top - 0.03, z - 0.05, z + 0.05, P.chassis, 'chassis'));
    // Gusset plates into the rails.
    for (const s of [-1, 1]) g.push(planShape([[s * R.x, z - 0.17], [s * (R.x - 0.16), z - 0.05], [s * (R.x - 0.16), z + 0.05], [s * R.x, z + 0.17]], R.top - 0.04, R.top - 0.028, P.chassis, 'chassis'));
  }
  g.push(drum('x', 0.05, 2 * R.x, [0, 0.93, -2.86], P.chassis, 8, 'chassis'));
  g.push(span(-R.x, R.x, R.bottom, R.top, R.rear - 0.07, R.rear, P.chassis, 'chassis'));

  // Spring hangers under the rails, and the swinging shackle at each spring's back end.
  for (const axle of [WHEELBASE_FRONT, WHEELBASE_REAR]) {
    for (const s of [-1, 1]) {
      const x = s * SPRING.x;
      g.push(span(x - 0.055, x + 0.055, SPRING.eyeY - 0.04, R.bottom + 0.06, axle - SPRING.half - 0.06, axle - SPRING.half + 0.06, P.chassis, 'chassis'));
      g.push(span(x - 0.055, x + 0.055, SPRING.eyeY + 0.07, R.bottom + 0.06, axle + SPRING.half - 0.05, axle + SPRING.half + 0.07, P.chassis, 'chassis'));
      for (const dx of [-0.05, 0.05]) g.push(span(x + dx - 0.006, x + dx + 0.006, SPRING.eyeY - 0.035, SPRING.eyeY + 0.11, axle + SPRING.half - 0.025, axle + SPRING.half + 0.025, P.iron, 'bare'));
      // Bump rubber over the axle.
      g.push(drum('y', 0.045, 0.06, [x - s * 0.1, R.bottom - 0.03, axle], P.rubber, 8, 'rubber', 0.03));
    }
  }

  // ---- front: bumper, towing eyes, the winch and its fairlead ----
  g.push(panel('bumper', planShape([[-1.17, -3.24], [-1.17, -3.3], [-1.08, -3.37], [1.08, -3.37], [1.17, -3.3], [1.17, -3.24]], 0.73, 0.95, P.oliveDark, 'army')));
  g.push(panel('bumper', span(-1.12, 1.12, 0.95, 0.965, -3.36, -3.25, P.oliveDark, 'chequer')));
  for (const s of [-1, 1]) {
    // Bumper irons back to the rails, an over-rider, and a towing eye with its shackle.
    g.push(span(s * R.x - 0.03, s * R.x + 0.03, 0.76, 0.92, -3.26, -3.1, P.chassis, 'chassis'));
    g.push(panel('bumper', span(s * 0.52 - 0.05, s * 0.52 + 0.05, 0.66, 1.04, -3.42, -3.36, P.oliveDark, 'army')));
    g.push(span(s * 0.84 - 0.05, s * 0.84 + 0.05, 0.8, 0.9, -3.42, -3.36, P.chassis, 'chassis'));
    g.push(part(new THREE.TorusGeometry(0.055, 0.014, 5, 10).rotateY(Math.PI / 2).translate(s * 0.84, 0.8, -3.44), P.iron, 'bare'));
  }
  // The winch between the frame horns: drum wound with cable, its cheeks, the worm gearbox
  // on her right with its clutch lever, and the drive shaft back along the rail from the
  // transfer box (the winch turns with the engine).
  g.push(drum('x', 0.105, 0.52, [0, 1.0, -3.02], P.iron, 10, 'machinery'));
  g.push(drum('x', 0.14, 0.4, [0, 1.0, -3.02], P.steel, 12, 'bare'));
  for (const x of [-0.24, 0.24]) g.push(drum('x', 0.2, 0.025, [x, 1.0, -3.02], P.iron, 12, 'machinery'));
  g.push(span(0.27, 0.41, 0.86, 1.14, -3.16, -2.9, P.iron, 'machinery'));
  g.push(drum('z', 0.07, 0.3, [0.34, 1.12, -3.0], P.iron, 8, 'machinery'));
  g.push(rod([0.34, 1.18, -3.1], [0.4, 1.34, -3.14], 0.012, P.steel, 5, 'bare'), ball(0.025, [0.4, 1.34, -3.14], P.lampRed));
  g.push(rod([0.34, 1.12, -2.85], [0.36, 0.98, -1.5], 0.016, P.steel, 5, 'bare'), rod([0.36, 0.98, -1.5], [0.36, 0.92, -0.05], 0.016, P.steel, 5, 'bare'));
  g.push(span(-0.4, -0.26, 0.9, 1.1, -3.12, -2.92, P.chassis, 'chassis'));
  // The fairlead: a frame on the bumper with four rollers the cable runs out between.
  for (const x of [-0.19, 0.19]) g.push(span(x - 0.025, x + 0.025, 0.86, 1.14, -3.42, -3.36, P.iron, 'chassis'));
  for (const y of [0.875, 1.125]) g.push(span(-0.19, 0.19, y - 0.02, y + 0.02, -3.42, -3.36, P.iron, 'chassis'));
  for (const x of [-0.12, 0.12]) g.push(drum('y', 0.028, 0.22, [x, 1.0, -3.4], P.steel, 8, 'bare'));
  for (const y of [0.92, 1.08]) g.push(drum('x', 0.026, 0.3, [0, y, -3.4], P.steel, 8, 'bare'));

  // ---- the steering box on the left rail, ahead of the wheel, and the shaft up to the cab ----
  // (Ahead of the front tyre's sweep: beside the axle, the tyre on full lock and a closing spring came into it.)
  g.push(span(-R.x - 0.13, -R.x - 0.01, 0.9, 1.1, -2.72, -2.52, P.iron, 'machinery'));
  g.push(rod([-R.x - 0.07, 1.08, -2.6], [-0.5, 1.36, CABIN.front + 0.02], 0.02, P.chassis, 6, 'chassis'));
  g.push(rod([-R.x - 0.13, 0.98, -2.62], [-R.x - 0.16, 0.74, -2.56], 0.02, P.iron, 5, 'machinery'));

  // ---- gearbox behind the engine, the transfer box, and the short shaft between ----
  // (The gearbox, its bellhousing and top cover, comes off whole with its lifting eye, the engine out first: run 2, P8.)
  const gb = g.length;
  g.push(drum('z', 0.24, 0.16, [0, 1.02, -1.46], P.engine, 10, 'machinery', 0.2));
  g.push(span(-0.17, 0.17, 0.84, 1.14, -1.38, -0.78, P.engine, 'machinery'));
  g.push(span(-0.12, 0.12, 1.14, 1.2, -1.0, -0.7, P.engine, 'machinery'));
  g.push(...liftEye(GEARBOX_EYES.ranger as V3));
  panelSince(g, gb, 'gearbox');
  g.push(rod([0, 1.0, -0.78], [0.08, 0.98, -0.12], 0.035, P.chassis, 6, 'chassis'));
  g.push(span(-0.1, DIFF_X + 0.2, 0.68, 1.04, -0.12, 0.42, P.engine, 'machinery'));
  g.push(drum('z', 0.085, 0.06, [...TRANSFER.front.slice(0, 2), TRANSFER.front[2] + 0.04] as V3, P.iron, 8, 'machinery'));
  g.push(drum('z', 0.085, 0.06, [...TRANSFER.rear.slice(0, 2), TRANSFER.rear[2] - 0.04] as V3, P.iron, 8, 'machinery'));
  // The handbrake's drum on the back of the transfer box.
  g.push(drum('z', 0.13, 0.07, [0.02, 0.94, 0.46], P.chassis, 10, 'chassis'));

  // ---- fuel tank (her left): a round tank in two straps, with its filler neck and cap ----
  const T = TANK;
  g.push(turned('z', [[-T.length / 2, 0.001], [-T.length / 2, T.radius - 0.04], [-T.length / 2 + 0.04, T.radius], [T.length / 2 - 0.04, T.radius], [T.length / 2, T.radius - 0.04], [T.length / 2, 0.001]], [T.x, T.y, T.z], P.olive, 12, 'army'));
  for (const dz of [-0.32, 0.32]) {
    g.push(drum('z', T.radius + 0.008, 0.05, [T.x, T.y, T.z + dz], P.chassis, 12, 'chassis'));
    g.push(span(T.x + 0.05, -R.x, T.y + T.radius - 0.03, T.y + T.radius + 0.01, T.z + dz - 0.03, T.z + dz + 0.03, P.chassis, 'chassis'));
  }
  g.push(rod([T.x - 0.08, T.y + T.radius - 0.03, T.filler[2]], T.filler as unknown as V3, 0.045, P.olive, 8, 'army'));
  // (The filler cap is a live part: view/truck/liveParts.ts.)
  g.push(rod([T.x + 0.1, T.y + T.radius, T.z + 0.2], [-R.x, R.top - 0.05, -0.4], 0.01, P.brass, 5, 'bare'));

  // ---- battery locker (her right): a steel box with a hinged lid, louvres and a hasp ----
  const L = LOCKER;
  // The box stops short of the top: the batteries stand in it under the lid (both live parts,
  // view/truck/liveParts.ts).
  g.push(span(L.x0, L.x1, L.y0, L.y1 - LOCKER_LID, L.z0, L.z1, P.olive, 'army'));
  for (let i = 0; i < 4; i++) g.push(tilted(0.012, 0.03, 0.36, 0, [L.x1 + 0.006, L.y0 + 0.05 + i * 0.05, (L.z0 + L.z1) / 2], P.black));
  for (const z of [L.z0 + 0.08, L.z1 - 0.08]) g.push(span(L.x0 + 0.05, R.x, L.y1 - 0.02, L.y1, z - 0.03, z + 0.03, P.chassis, 'chassis'));
  // The heavy cable from the locker forward to the starter.
  g.push(...pipe([[L.x0 + 0.1, L.y1 - 0.05, L.z0], [0.5, 1.0, -0.2], [0.42, 1.08, -1.3]], 0.014, P.black, 5));

  // ---- air tanks for the brakes, ahead of the rear wheels ----
  for (const s of [-1, 1]) {
    g.push(turned('x', [[-0.2, 0.001], [-0.2, 0.075], [-0.17, 0.1], [0.17, 0.1], [0.2, 0.075], [0.2, 0.001]], [s * 0.78, 0.74, 1.22], P.oliveDark, 10, 'army'));
    g.push(span(s * 0.78 - 0.02, s * 0.78 + 0.02, 0.74, R.bottom + 0.01, 1.2, 1.24, P.chassis, 'chassis'));
  }

  // ---- the exhaust: down from the manifold, out under the cab's front corner, and up a
  // stack beside the windscreen where the driver sees its smoke ----
  const stackX = 1.16;
  const stackZ = -1.44;
  // (The pipe goes BEHIND the front wheel, under the cab's front corner, and up beside the step
  // to the stack: run across in front of it, at the wheel's height, a tyre on full lock or a
  // closing spring came through it. Owner, 21 Nov 2026.)
  g.push(...pipe([[0.26, 1.42, -1.72], [0.4, 1.08, -1.6], [0.6, 1.0, -1.24], [1.19, 1.0, -1.24], [1.19, 1.24, -1.24], [stackX, 1.24, stackZ], [stackX, 1.32, stackZ]], 0.045, P.exhaust, 7, 'rust'));
  g.push(turned('y', [[1.3, 0.05], [1.36, 0.105], [2.12, 0.105], [2.18, 0.05]], [stackX, 0, stackZ], P.exhaust, 10, 'rust'));
  g.push(drum('y', 0.042, 0.84, [stackX, 2.59, stackZ], P.exhaust, 8, 'rust'));
  // The guard round the hot silencer. (The rain flap on the stack's mouth is a part of its own,
  // lifted by her exhaust: view/stackCap.ts, CONFIG.truck.stackCap.)
  for (let i = 0; i < 6; i++) {
    const a = (i / 6) * Math.PI * 2 + 0.3;
    g.push(rod([stackX + Math.cos(a) * 0.135, 1.38, stackZ + Math.sin(a) * 0.135], [stackX + Math.cos(a) * 0.135, 2.1, stackZ + Math.sin(a) * 0.135], 0.007, P.chassis, 4, 'chassis'));
  }
  for (const y of [1.4, 1.74, 2.08]) g.push(part(new THREE.TorusGeometry(0.135, 0.008, 4, 10).rotateX(Math.PI / 2).translate(stackX, y, stackZ), P.chassis, 'chassis'));
  for (const y of [1.55, 2.3]) g.push(span(CABIN.halfWidth, stackX - 0.04, y - 0.015, y + 0.015, stackZ + 0.03, stackZ + 0.06, P.chassis, 'chassis'));

  // ---- rear: the crossmember's towing hook, lamps, a locker for tools, and mud flaps ----
  const rearEnd = g.length;
  g.push(span(-0.16, 0.16, 0.8, 1.02, R.rear, R.rear + 0.04, P.chassis, 'chassis'));
  g.push(span(-0.05, 0.05, 0.86, 0.96, R.rear + 0.04, R.rear + 0.15, P.iron, 'machinery'));
  g.push(part(new THREE.TorusGeometry(0.05, 0.02, 5, 8, Math.PI * 1.4).rotateY(Math.PI / 2).rotateX(-0.3).translate(0, 0.97, R.rear + 0.15), P.iron, 'bare'));
  for (const s of [-1, 1]) {
    g.push(span(s * 0.95 - 0.13, s * 0.95 + 0.13, 0.86, 1.04, R.rear - 0.02, R.rear + 0.05, P.oliveDark, 'army'));
    g.push(span(s * R.x, s * 0.82, 0.92, 0.98, R.rear - 0.05, R.rear - 0.01, P.chassis, 'chassis'));
    g.push(drum('z', 0.045, 0.03, [s * 1.0, 0.95, R.rear + 0.06], P.lampRed, 8));
    g.push(drum('z', 0.035, 0.03, [s * 0.9, 0.95, R.rear + 0.06], P.lampAmber, 8));
    // Mud flap behind the rear wheel, on its hanger.
    g.push(tilted(0.4, 0.785, 0.014, -0.077, [s * 0.94, 0.81, 2.69], P.rubber, 'rubber'));
    g.push(rod([s * R.x, 1.0, 2.66], [s * 1.14, 1.2, 2.66], 0.014, P.chassis, 4, 'chassis'));
  }
  g.push(span(-1.15, -0.56, 0.74, 1.12, 2.76, 3.22, P.olive, 'army'));
  g.push(span(-1.165, -1.15, 0.76, 1.1, 2.78, 3.2, P.oliveDark, 'army'));
  g.push(span(-1.18, -1.165, 0.9, 0.96, 2.96, 3.02, P.steel, 'bare'));
  // (Her rear end is the Ranger's own: a longer vehicle on the same front has another. `rearEnd` is never a wreck's missing part.)
  panel('rearEnd', g.slice(rearEnd));
  return g;
}
