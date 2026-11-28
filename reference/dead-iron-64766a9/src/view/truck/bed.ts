import * as THREE from 'three';
import { part } from '../geometry';
import { BED, PAINT, RAIL, WHEELBASE_REAR, WING, WHEEL_R, WHEEL_W } from './layout';
import { worksOf } from './works';
import { panel } from './shapes';
import { wheelParts } from './running';
import { band, bothSides, drum, pipe, rod, sideShape, span, type G } from './shapes';

/**
 * The cargo bed: a plank floor on bearers over the chassis, drop sides and a tailgate of
 * boards strapped with steel, a tall headboard, bare hoops for a tilt with the canvas
 * rolled and lashed on the headboard, slatted benches folded against the sides, the spare
 * wheel stood inside, and the rear wings under it.
 */
const P = PAINT;
const B = BED;

export function bedParts(): G[] {
  const g: G[] = [];
  const sideTop = B.floor + B.side;
  const headTop = B.floor + B.head;
  // ---- under the floor: steel runners on the rails, timber on them, cross bearers ----
  g.push(...bothSides([span(RAIL.x - 0.04, RAIL.x + 0.05, RAIL.top, 1.2, B.front, B.rear, P.chassis, 'chassis'), span(RAIL.x - 0.05, RAIL.x + 0.06, 1.2, 1.33, B.front, B.rear, P.woodDark, 'planks')]));
  for (let i = 0; i < 6; i++) {
    const z = B.front + 0.07 + (i * (B.rear - B.front - 0.14)) / 5;
    g.push(span(-B.halfWidth + 0.02, B.halfWidth - 0.02, 1.33, B.floor - 0.05, z - 0.045, z + 0.045, P.woodDark, 'planks'));
  }
  // ---- the floor, and the steel rave along each edge ----
  g.push(span(-B.halfWidth, B.halfWidth, B.floor - 0.05, B.floor, B.front, B.rear, P.wood, 'planks'));
  g.push(...bothSides([span(B.halfWidth - 0.02, B.halfWidth + 0.03, B.floor - 0.07, B.floor + 0.012, B.front, B.rear, P.oliveDark, 'army')]));

  // ---- drop sides: three boards high, steel straps with hinges, a capping, corner posts ----
  const sides: G[] = [span(B.halfWidth, B.halfWidth + 0.035, B.floor + 0.012, sideTop, B.front + 0.07, B.rear - 0.07, P.wood, 'planks'), span(B.halfWidth - 0.006, B.halfWidth + 0.042, sideTop, sideTop + 0.02, B.front + 0.07, B.rear - 0.07, P.oliveDark, 'army')];
  for (const z of [B.front + 0.55, (B.front + B.rear) / 2, B.rear - 0.55]) {
    sides.push(span(B.halfWidth + 0.035, B.halfWidth + 0.046, B.floor + 0.012, sideTop, z - 0.035, z + 0.035, P.oliveDark, 'army'));
    sides.push(drum('z', 0.02, 0.11, [B.halfWidth + 0.04, B.floor + 0.005, z], P.chassis, 6, 'chassis'));
    // The hoop's socket on the strap.
    sides.push(span(B.halfWidth + 0.046, B.halfWidth + 0.085, sideTop - 0.24, sideTop - 0.02, z - 0.03, z + 0.03, P.oliveDark, 'army'));
  }
  // Corner posts (the front pair run up to carry the headboard), and a catch at each end of the side.
  sides.push(span(B.halfWidth - 0.03, B.halfWidth + 0.05, B.floor - 0.05, headTop + 0.03, B.front, B.front + 0.07, P.olive, 'army'));
  sides.push(span(B.halfWidth - 0.03, B.halfWidth + 0.05, B.floor - 0.05, sideTop + 0.04, B.rear - 0.07, B.rear, P.olive, 'army'));
  for (const z of [B.front + 0.085, B.rear - 0.085]) sides.push(span(B.halfWidth + 0.035, B.halfWidth + 0.06, sideTop - 0.12, sideTop - 0.04, z - 0.02, z + 0.02, P.chassis, 'chassis'));
  // The bench: three slats folded up flat against the side, on three hinged legs.
  for (let k = 0; k < 3; k++) sides.push(span(B.halfWidth - 0.075, B.halfWidth - 0.05, B.floor + 0.1 + k * 0.13, B.floor + 0.2 + k * 0.13, B.front + 0.25, B.rear - 0.2, P.wood, 'planks'));
  for (const z of [B.front + 0.5, (B.front + B.rear) / 2, B.rear - 0.45]) sides.push(span(B.halfWidth - 0.05, B.halfWidth, B.floor + 0.06, B.floor + 0.5, z - 0.02, z + 0.02, P.oliveDark, 'army'));
  const sideParts = sides.length;
  // The rear wing under the bed: an angular guard over the wheel.
  const w = WHEELBASE_REAR;
  sides.push(sideShape(band([[w - 0.76, 0.9], [w - 0.58, WING.rear], [w + 0.58, WING.rear], [w + 0.76, 0.9]], 0.03), 0.72, B.halfWidth + 0.01, P.olive, 'army'));
  // (Its rolled edge stands proud of it, above and outside: flush, the two flickered. It stops 1.5 cm
  // short of the wing's feet: ending with them, their end faces lay together and flickered too.)
  sides.push(sideShape(band([[w - 0.7615, 0.915], [w - 0.585, WING.rear + 0.007], [w + 0.585, WING.rear + 0.007], [w + 0.7615, 0.915]], 0.062), B.halfWidth - 0.012, B.halfWidth + 0.022, P.oliveDark, 'army'));
  // (The drop side with its posts and bench is one thing a wreck may have lost; the wing under it another.)
  sides.forEach((part, i) => panel(i < sideParts ? 'bedSideR' : 'rearWingR', part, true));
  g.push(...bothSides(sides));

  // ---- headboard: boards in a steel frame (one part, `headboard`) ----
  const head = g.length;
  g.push(span(-B.halfWidth + 0.03, B.halfWidth - 0.03, B.floor, headTop, B.front + 0.015, B.front + 0.05, P.wood, 'planks'));
  g.push(span(-B.halfWidth - 0.03, B.halfWidth + 0.03, headTop, headTop + 0.04, B.front, B.front + 0.07, P.olive, 'army'));
  for (const x of [-0.4, 0.4]) g.push(span(x - 0.03, x + 0.03, B.floor, headTop, B.front + 0.005, B.front + 0.015, P.oliveDark, 'army'));
  panel('headboard', g.slice(head));
  // ---- tailgate: boards, two straps, hinges, and a chain to each post ----
  const gate = g.length;
  g.push(span(-B.halfWidth + 0.03, B.halfWidth - 0.03, B.floor + 0.012, sideTop, B.rear - 0.04, B.rear - 0.005, P.wood, 'planks'));
  g.push(span(-B.halfWidth + 0.03, B.halfWidth - 0.03, sideTop, sideTop + 0.02, B.rear - 0.046, B.rear + 0.002, P.oliveDark, 'army'));
  for (const x of [-0.6, 0.6]) {
    g.push(span(x - 0.035, x + 0.035, B.floor + 0.012, sideTop, B.rear - 0.005, B.rear + 0.006, P.oliveDark, 'army'));
    g.push(drum('x', 0.02, 0.11, [x, B.floor + 0.005, B.rear], P.chassis, 6, 'chassis'));
  }
  for (const s of [-1, 1]) g.push(...pipe([[s * B.halfWidth, sideTop + 0.02, B.rear - 0.04], [s * (B.halfWidth - 0.08), sideTop - 0.16, B.rear - 0.03], [s * (B.halfWidth - 0.22), sideTop - 0.1, B.rear - 0.045]], 0.009, P.exhaust, 4, 'rust'));

  panel('tailgate', g.slice(gate), true);
  // ---- hoops for the tilt, bare, and the ridge pole and two rails that tie them ----
  const hoops = g.length;
  const hoopZ = [B.front + 0.55, (B.front + B.rear) / 2, B.rear - 0.55];
  const hx = B.halfWidth + 0.065;
  for (const z of hoopZ) g.push(...pipe([[-hx, sideTop - 0.22, z], [-hx, 2.78, z], [-hx + 0.2, 3.03, z], [-0.35, 3.13, z], [0.35, 3.13, z], [hx - 0.2, 3.03, z], [hx, 2.78, z], [hx, sideTop - 0.22, z]], 0.02, P.oliveDark, 5, 'army'));
  for (const [x, y] of [[0, 3.15], [-hx + 0.2, 3.05], [hx - 0.2, 3.05]] as [number, number][]) g.push(rod([x, y, hoopZ[0] - 0.3], [x, y, hoopZ[2] + 0.3], 0.014, P.oliveDark, 4, 'army'));
  // The canvas, rolled and lashed along the headboard.
  g.push(drum('x', 0.12, 2 * B.halfWidth - 0.2, [0, headTop + 0.15, B.front + 0.06], P.canvas, 9, 'canvas'));
  for (const x of [-0.75, 0, 0.75]) g.push(drum('x', 0.127, 0.04, [x, headTop + 0.15, B.front + 0.06], P.canvasDark, 9, 'canvas'));

  panel('hoops', g.slice(hoops));
  // ---- in the bed: the spare wheel stood up, a crate with a coil of rope on it, just behind the tool chest (which stands at the headboard since change set 229: `LOAD` m back) ----
  const load = g.length;
  const LOAD = 0.78;
  const spare = new THREE.Matrix4().makeRotationY(Math.PI / 2).setPosition(-0.5, B.floor + 0.54, B.front + LOAD + 0.23);
  g.push(...wheelParts(WHEEL_R, WHEEL_W, worksOf('ranger').wheel).map((p) => p.applyMatrix4(spare)));
  g.push(span(-0.78, -0.22, B.floor + 0.5, B.floor + 0.54, B.front + LOAD + 0.05, B.front + LOAD + 0.42, P.chassis, 'chassis'));
  g.push(span(0.45, 1.0, B.floor, B.floor + 0.42, B.front + LOAD + 0.08, B.front + LOAD + 0.68, P.woodDark, 'planks'));
  for (const y of [B.floor + 0.06, B.floor + 0.36]) g.push(span(0.44, 1.01, y - 0.03, y + 0.03, B.front + LOAD + 0.07, B.front + LOAD + 0.69, P.wood, 'planks'));
  for (let k = 0; k < 3; k++) g.push(part(new THREE.TorusGeometry(0.2 - k * 0.012, 0.028, 5, 12).rotateX(Math.PI / 2).translate(0.72, B.floor + 0.45 + k * 0.05, B.front + LOAD + 0.38), P.canvas, 'canvas'));
  panel('load', g.slice(load));
  return g;
}
