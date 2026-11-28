import * as THREE from 'three';
import { part } from '../geometry';
import { PAINT } from './layout';
import type { Works } from './works';
import { ball, drum, rod, span, turned, type G } from './shapes';
import { len2 } from '../../core/math';

/**
 * The running gear: the parts that move on the springs and turn. Each is built once, centred
 * on itself, and placed every frame by the truck's view from the simulation's state.
 */
const P = PAINT;

/**
 * A wheel, centred on its hub with the axle along x; its OUTER face is +x (the view turns it
 * round for the left-hand side). A bar-tread cross-country tyre of radius `R` and width
 * `wide` on the vehicle's own wheel (`o`: view/truck/works.ts): the Ranger's dished disc with
 * hand-holes and a ring of nuts; a car's plain pressed wheel with five studs and a hub cap;
 * a heavy lorry's flat disc with ten studs round a hub that stands out. The bars, the nuts
 * and the holes make its turning easy to see, which matters when it is spinning in mud.
 */
export function wheelParts(R: number, wide: number, o: Works['wheel']): G[] {
  const g: G[] = [];
  const h = wide / 2;
  const rim = o.rim;
  /** A radius part-way from the rim out to the tread. */
  const up = (k: number): number => rim + k * (R - rim);
  // The tyre: bead, bulging sidewall, square shoulder, flat tread.
  g.push(turned('x', [[-h + 0.03, rim], [-h, up(0.26)], [-h - 0.006, up(0.48)], [-h + 0.012, R - 0.035], [-h + 0.045, R - 0.012], [h - 0.045, R - 0.012], [h - 0.012, R - 0.035], [h + 0.006, up(0.48)], [h, up(0.26)], [h - 0.03, rim]], [0, 0, 0], P.rubber, 18, 'rubber'));
  // Tread bars: chevrons, a bar from the centre line out to each shoulder, staggered side to side.
  const deep = Math.min(0.026, R * 0.045);
  for (let i = 0; i < o.bars; i++) {
    for (const s of [-1, 1]) {
      const a = ((i + (s > 0 ? 0.5 : 0)) / o.bars) * Math.PI * 2;
      const bar = new THREE.BoxGeometry(h + 0.005, deep, (R * 0.62) / o.bars * 3.4).rotateY(s * 0.4).translate(s * (h / 2 - 0.004), R - 0.011, 0).rotateX(a);
      g.push(part(bar, 0x262728, 'rubber'));
    }
  }
  // (The inner face: a plain disc closing the back of the wheel. Listed outside-on-the-left, as `turned` asks.)
  g.push(turned('x', [[-h * 0.5, rim], [-h * 0.5, 0.02], [-h * 0.5 - 0.01, 0.02], [-h * 0.5 - 0.01, rim]], [0, 0, 0], P.oliveDark, 12));
  const studs = (n: number, at: number, r: number, x: number): void => {
    for (let i = 0; i < n; i++) {
      const a = (i / n) * Math.PI * 2;
      g.push(drum('x', r, 0.03, [x, Math.cos(a) * at, Math.sin(a) * at], P.iron, 6, 'bare'));
    }
  };
  const holes = (n: number, at: number, r: number, x: number): void => {
    for (let i = 0; i < n; i++) {
      const a = (i / n) * Math.PI * 2 + 0.3;
      g.push(part(new THREE.CylinderGeometry(r, r, 0.006, 8).rotateZ(Math.PI / 2).translate(x, Math.cos(a) * at, Math.sin(a) * at), P.black));
    }
  };
  if (o.style === 'truck') {
    // Rim, a dished disc, the nave with its nuts, the hub; hand-holes in the disc.
    g.push(turned('x', [[h - 0.03, rim + 0.005], [h - 0.02, rim + 0.01], [h - 0.045, rim - 0.01], [0.045, rim * 0.85], [0.04, rim * 0.6], [0.075, rim * 0.57], [0.08, rim * 0.37], [0.13, rim * 0.28], [0.15, rim * 0.17], [0.15, 0.001]], [0, 0, 0], o.colour, 12, 'army'));
    studs(8, rim * 0.47, 0.016, 0.09);
    holes(5, rim * 0.73, 0.034, 0.049);
  } else if (o.style === 'car') {
    // A plain pressed wheel: a shallow dish, a ring of slots near the rim, five studs, a bright hub cap.
    g.push(turned('x', [[h - 0.025, rim + 0.004], [h - 0.015, rim + 0.008], [h - 0.035, rim - 0.01], [h - 0.07, rim * 0.86], [h - 0.085, rim * 0.5], [h - 0.06, rim * 0.46], [h - 0.055, 0.001]], [0, 0, 0], o.colour));
    holes(8, rim * 0.72, 0.016, h - 0.071);
    studs(5, rim * 0.36, 0.011, h - 0.055);
    g.push(turned('x', [[h - 0.055, 0.05], [h - 0.02, 0.045], [h - 0.012, 0.03], [h - 0.012, 0.001]], [0, 0, 0], P.steel, 10, 'bare'));
  } else {
    // A heavy lorry's: a deep rim, a flat disc set well in, ten studs round a hub that stands right out, two hand-holes.
    g.push(turned('x', [[h - 0.03, rim + 0.006], [h - 0.02, rim + 0.012], [h - 0.05, rim - 0.012], [0.05, rim * 0.9], [0.04, rim * 0.62], [0.07, rim * 0.6], [0.075, rim * 0.42], [0.2, rim * 0.36], [0.23, rim * 0.22], [0.23, 0.001]], [0, 0, 0], o.colour, 14, 'army'));
    studs(10, rim * 0.52, 0.017, 0.085);
    holes(2, rim * 0.78, 0.04, 0.047);
    g.push(drum('x', rim * 0.2, 0.02, [0.24, 0, 0], P.iron, 8, 'bare'));
  }
  // The tyre's valve.
  g.push(rod([h * 0.3, rim - 0.03, 0], [h * 0.5, rim - 0.05, 0], 0.008, P.brass, 5));
  return g;
}

/**
 * A beam axle, centred on the axle line (x across her): the tube, the differential off to
 * one side with its pinion pointing at the transfer box (`toward`: +1 the pinion faces her
 * tail, as on the front axle; -1 her nose, the rear), brake drums, and the spring seats with
 * their U-bolts. The front axle has the big ball joints its wheels steer on, and a track rod.
 */
export function axleParts(front: boolean, halfTrack: number, wheelWide: number, W: Works): G[] {
  const g: G[] = [];
  const toward = front ? 1 : -1;
  const end = halfTrack - wheelWide / 2 - 0.02;
  const { diffX: DIFF_X, diff: D, tube: T, drum: DR } = W.axle;
  const PINION = { y: W.axle.pinionY, out: W.axle.pinionOut };
  const SPRING = W.spring;
  /** Her axle's size against the Ranger's (for the small fittings). */
  const k = D / 0.215;
  // The tube, swelling into the differential's case.
  g.push(turned('x', [[-end, T], [DIFF_X - 1.4 * D, T * 1.07], [DIFF_X - 0.93 * D, D * 0.6], [DIFF_X - 0.56 * D, D * 0.93], [DIFF_X + 0.56 * D, D * 0.93], [DIFF_X + 0.93 * D, D * 0.6], [DIFF_X + 1.4 * D, T * 1.07], [end, T]], [0, 0, 0], P.iron, 10, 'machinery'));
  // The differential: a round case with a domed cover behind and the pinion's nose in front.
  g.push(ball(D, [DIFF_X, 0, 0], P.iron, [0.85, 1, 1], 'machinery'));
  g.push(ball(D * 0.75, [DIFF_X, 0, -toward * D * 0.56], P.iron, [1, 1, 0.75], 'machinery'));
  g.push(drum('z', 0.085 * k, PINION.out * 0.63, [DIFF_X, PINION.y, toward * PINION.out * 0.66], P.iron, 8, 'machinery', 0.11 * k));
  g.push(drum('z', 0.075 * k, 0.03, [DIFF_X, PINION.y, toward * (PINION.out - 0.015)], P.iron, 8, 'bare'));
  // Drain and filler plugs.
  g.push(drum('y', 0.02, 0.02, [DIFF_X, -D, 0], P.steel, 6, 'bare'));
  for (const s of [-1, 1]) {
    // Brake drum and its backplate, just inside the wheel.
    g.push(drum('x', DR, 0.012, [s * (end - 0.1), 0, 0], P.iron, 12, 'machinery'));
    g.push(drum('x', DR * 0.94, 0.1, [s * (end - 0.045), 0, 0], P.chassis, 12, 'chassis'));
    // The spring's seat on the axle, the clamp plate on top of the pack, and the U-bolts round them.
    const x = s * SPRING.x;
    g.push(span(x - 0.06, x + 0.06, T, SPRING.seat, -0.09, 0.09, P.iron, 'chassis'));
    g.push(span(x - 0.06, x + 0.06, SPRING.seat + SPRING.pack, SPRING.seat + SPRING.pack + 0.02, -0.09, 0.09, P.iron, 'chassis'));
    for (const dx of [-0.05, 0.05]) for (const dz of [-0.07, 0.07]) g.push(rod([x + dx, -0.09, dz], [x + dx, SPRING.seat + SPRING.pack + 0.035, dz], 0.009, P.steel, 5, 'bare'));
    g.push(span(x - 0.065, x + 0.065, -0.1, -0.085, -0.085, 0.085, P.iron, 'chassis'));
    if (front) {
      // The steering ball: the wheel's swivel housing, a big round ball at the axle's end.
      g.push(ball(T * 1.85, [s * (end - 0.17), 0, 0], P.iron, [1, 1.05, 1], 'machinery'));
      // The steering arm, back to the track rod.
      g.push(rod([s * (end - 0.15), -0.04, 0], [s * (end - 0.2), -0.05, 0.22], 0.018, P.iron, 5, 'machinery'));
    }
  }
  if (front) g.push(rod([-(end - 0.2), -0.05, 0.22], [end - 0.2, -0.05, 0.22], 0.016, P.steel, 6, 'bare'));
  return g;
}

/**
 * A leaf spring, hung from its eyes: the origin is on the line between the eyes at the
 * spring's middle, the leaves hanging below, long ways along z. Drawn at its resting curve;
 * the view squashes it (scales its height) so its middle follows the axle.
 */
export function springParts(SPRING: Works['spring']): G[] {
  const g: G[] = [];
  const leaves = SPRING.leaves;
  const t = SPRING.pack / leaves;
  for (let k = 0; k < leaves; k++) {
    const half = SPRING.half * (1 - k * 0.14);
    const n = 6;
    for (let i = 0; i < n; i++) {
      const z0 = -half + (2 * half * i) / n;
      const z1 = -half + (2 * half * (i + 1)) / n;
      // A shallow curve down to the middle (the eyes are at y = 0).
      const y = (z: number) => -SPRING.camber * (1 - (z / SPRING.half) ** 2) - k * t;
      g.push(rodBar(z0, y(z0), z1, y(z1), t * 0.9));
    }
  }
  // The eyes, rolled round their pins, and the centre clip.
  for (const s of [-1, 1]) g.push(drum('x', 0.026, 0.08, [0, 0, s * SPRING.half], P.iron, 8, 'chassis'));
  for (const z of [-SPRING.half * 0.48, SPRING.half * 0.48]) g.push(span(-0.043, 0.043, -SPRING.camber * (1 - (z / SPRING.half) ** 2) - 0.055, -SPRING.camber * (1 - (z / SPRING.half) ** 2) + 0.012, z - 0.012, z + 0.012, P.iron, 'chassis'));
  return g;
}

/** One flat length of a leaf between (z0, y0) and (z1, y1), 7 cm wide. */
function rodBar(z0: number, y0: number, z1: number, y1: number, thick: number): G {
  const len = len2(z1 - z0, y1 - y0) + 0.004;
  const tilt = Math.atan2(y1 - y0, z1 - z0);
  return part(new THREE.BoxGeometry(0.07, thick, len).rotateX(-tilt).translate(0, (y0 + y1) / 2 - thick / 2, (z0 + z1) / 2), P.chassis, 'chassis');
}

/**
 * A prop shaft, along +z from the origin, one unit long (the view stretches it between the
 * transfer box and the axle): a tube with a universal joint at each end and a sliding joint.
 */
export function shaftParts(): G[] {
  const g: G[] = [];
  g.push(drum('z', 0.04, 0.72, [0, 0, 0.5], P.chassis, 8, 'chassis'));
  g.push(drum('z', 0.05, 0.14, [0, 0, 0.26], P.iron, 8, 'machinery'));
  for (const z of [0.07, 0.93]) {
    g.push(span(-0.055, 0.055, -0.02, 0.02, z - 0.07, z + 0.07, P.iron, 'machinery'));
    g.push(span(-0.02, 0.02, -0.055, 0.055, z - 0.05, z + 0.05, P.iron, 'machinery'));
  }
  return g;
}
