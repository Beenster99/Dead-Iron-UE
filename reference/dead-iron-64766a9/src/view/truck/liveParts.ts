import * as THREE from 'three';
import { settle } from '../settle';
import { CONFIG } from '../../config';
import { Cap } from '../../controls/Cap';
import type { Control } from '../../controls/Control';
import { Dipstick } from '../../controls/Dipstick';
import { HandLever } from '../../controls/HandLever';
import { HingedPanel } from '../../controls/HingedPanel';
import { Tap } from '../../controls/Tap';
import { Tarp } from '../../controls/Tarp';
import { faultIn, partIn } from '../../sim/catalogue';
import { isPetrol } from '../../sim/ignition';
import { specOf } from '../../sim/specs';
import type { TruckState } from '../../sim/world';
import { worksOf, type Works } from './works';
import { oilPlaces } from '../../sim/oilChange';

/**
 * The parts of the truck that are worked by hand to find and fix a fault (build step 6): the
 * battery locker's lid and the batteries under it; the fuel filler's cap; the radiator's and
 * the oil filler's; the lift pump's priming lever; the injection pump's stop lever; the fuel
 * filter's bleed screw (turned with the spanner: app/toolkit.ts) and what comes out of it;
 * the dipstick. And the liquids that are the readouts: fuel in the filler neck, water in the
 * radiator's, oil on the dipstick, fuel or froth or nothing at the bleed screw.
 *
 * Everything is placed in the truck's design frame and added to `design`. Nothing here says
 * what is wrong: each part only shows the state it is in.
 */
const lambert = (color: number): THREE.MeshLambertMaterial => new THREE.MeshLambertMaterial({ color, flatShading: true });

/** The places on a kind of vehicle that the tools are used at (app/toolkit.ts), in her design frame. */
export interface ToolPlaces {
  /** The batteries' two outer terminals, and the middle of the pair. */
  terminals: [number, number, number][];
  batteries: [number, number, number];
  /** Where the booster pack stands when its leads are on: on the ground by the locker. */
  boosterStand: [number, number, number];
  fuelFiller: [number, number, number];
  radiator: [number, number, number];
  oilFiller: [number, number, number];
  bleedScrew: [number, number, number];
  stopLever: [number, number, number];
  /** Her air intake (the starting spray goes in there), and whether it is got at without opening her bonnet; each injector (the compression gauge goes in at one). */
  intake: [number, number, number];
  intakeOutside: boolean;
  injectors: [number, number, number][];
  /** The gear selector on her gearbox's top (penetrating oil frees a jammed one: reached from under her side). */
  selector: [number, number, number];
  /** The handbrake's adjuster, on the drum behind her transfer box (the spanner takes up its slack: change set 229); null for none. */
  handbrake: [number, number, number] | null;
  /** A petrol engine's distributor (its cap's top: the screwdriver cleans the points there); none on a diesel. */
  distributor: [number, number, number] | null;
}
const places = new Map<string, ToolPlaces>();
export function workOf(kind: string): ToolPlaces {
  let p = places.get(kind);
  if (p) return p;
  const W = worksOf(kind);
  const L = W.locker;
  const E = W.engine;
  p = {
    terminals: [
      [(L.x0 + L.x1) / 2, L.y1 - 0.02, L.z0 + (L.z1 - L.z0) * 0.26 - 0.07],
      [(L.x0 + L.x1) / 2, L.y1 - 0.02, L.z1 - (L.z1 - L.z0) * 0.26 + 0.07],
    ],
    batteries: [L.x1 - 0.1, L.y1 - 0.06, (L.z0 + L.z1) / 2],
    boosterStand: [L.x1 + 0.32, 0.02, (L.z0 + L.z1) / 2],
    fuelFiller: [W.filler[0], W.filler[1] + 0.02, W.filler[2]],
    radiator: [E.radiatorCap[0], E.radiatorCap[1], E.radiatorCap[2]],
    oilFiller: [E.oilFiller[0], E.oilFiller[1] + 0.02, E.oilFiller[2]],
    bleedScrew: [E.bleedScrew[0], E.bleedScrew[1] + 0.02, E.bleedScrew[2]],
    // (The oil goes on the lever's head: a little out and up from its pivot.)
    stopLever: [E.stop[0] - 0.07, E.stop[1] + 0.08, E.stop[2]],
    intake: [E.intake[0], E.intake[1], E.intake[2]],
    intakeOutside: !!E.intakeOutside,
    injectors: E.injectors.map((v) => [v[0], v[1], v[2]]),
    distributor: E.distributor ? [E.distributor[0], E.distributor[1], E.distributor[2]] : null,
    selector: [W.transfer.front[0] - 0.1, W.transfer.front[1] + 0.15, W.transfer.front[2] - 0.2],
    handbrake: [W.transfer.rear[0], W.transfer.rear[1] - 0.06, W.transfer.rear[2] + 0.16],
  };
  places.set(kind, p);
  return p;
}

export interface LiveParts {
  controls: Control[];
  /** The small things that are not controls (batteries, necks, the bleed screw), to hide on a far-off truck. */
  small: THREE.Object3D[];
  tarp: Tarp;
  sync(t: TruckState, dt: number): void;
}

export function buildLiveParts(design: THREE.Group, W: Works): LiveParts {
  const L = W.locker;
  const LOCKER_LID = L.lid;
  const E = W.engine;
  const TANK = { filler: W.filler };
  const controls: Control[] = [];
  const small: THREE.Object3D[] = [];
  /** Adds small fixed things to her, remembering them. */
  const fix = (...o: THREE.Object3D[]): void => {
    design.add(...o);
    small.push(...o);
  };
  const place = (c: Control, at: readonly number[]): void => {
    c.root.position.set(at[0], at[1], at[2]);
    design.add(c.root);
    controls.push(c);
  };

  // ---- the battery locker: two 12 V batteries under a lid hinged along its inboard edge ----
  const len = L.z1 - L.z0;
  const wid = L.x1 - L.x0;
  const midX = (L.x0 + L.x1) / 2;
  const cells: THREE.BufferGeometry[] = [];
  const posts: THREE.BufferGeometry[] = [new THREE.BoxGeometry(0.03, 0.012, len * 0.2).translate(midX, L.y1 - 0.02, (L.z0 + L.z1) / 2)];
  for (const z of [L.z0 + len * 0.26, L.z1 - len * 0.26]) {
    cells.push(new THREE.BoxGeometry(wid - 0.08, LOCKER_LID - 0.04, len * 0.44).translate(midX, L.y1 - LOCKER_LID + (LOCKER_LID - 0.04) / 2, z));
    // Terminal posts (and, above, the link that joins the two batteries in series).
    for (const dz of [-Math.min(0.07, len * 0.12), Math.min(0.07, len * 0.12)]) posts.push(new THREE.CylinderGeometry(0.014, 0.016, 0.03, 6).translate(midX, L.y1 - 0.03, z + dz));
  }
  // The locker's top, back and ends round them stay put; its outboard face is the flap.
  const shell = [
    new THREE.BoxGeometry(wid + 0.02, 0.02, len + 0.02).translate(midX, L.y1 + 0.01, (L.z0 + L.z1) / 2),
    new THREE.BoxGeometry(0.012, LOCKER_LID, len).translate(L.x0 + 0.006, L.y1 - LOCKER_LID / 2, (L.z0 + L.z1) / 2),
    new THREE.BoxGeometry(wid, LOCKER_LID, 0.012).translate(midX, L.y1 - LOCKER_LID / 2, L.z0 + 0.006),
    new THREE.BoxGeometry(wid, LOCKER_LID, 0.012).translate(midX, L.y1 - LOCKER_LID / 2, L.z1 - 0.006),
  ];
  fix(new THREE.Mesh(mergeBoxes(cells), lambert(0x16181a)), new THREE.Mesh(mergeBoxes(posts), lambert(0x8f8a78)));
  design.add(new THREE.Mesh(mergeBoxes(shell), lambert(0x4a5230)));
  // The flap, in its hinge's frame along the foot of the locker's outboard face: x along the
  // hinge, y up the flap, z out of its face. It drops outward and hangs down.
  const flapGeo = [new THREE.BoxGeometry(len, LOCKER_LID, 0.015).translate(len / 2, LOCKER_LID / 2, 0.0075), new THREE.BoxGeometry(0.06, 0.03, 0.02).translate(len / 2, LOCKER_LID - 0.03, 0.022)];
  const flap = new THREE.Mesh(mergeBoxes(flapGeo), lambert(0x4a5230));
  const lid = new HingedPanel('locker', 'locker', 'Battery locker: open / shut', flap, new THREE.Vector3(len / 2, LOCKER_LID - 0.03, 0.02), 2.2, (t) => t.parts.locker);
  lid.root.setRotationFromMatrix(new THREE.Matrix4().makeBasis(new THREE.Vector3(0, 0, -1), new THREE.Vector3(0, 1, 0), new THREE.Vector3(1, 0, 0)));
  place(lid, [L.x1, L.y1 - LOCKER_LID, L.z1]);

  // ---- caps, and the liquid in each neck ----
  const cap = (id: 'fuelCap' | 'radCap' | 'oilCap', label: string, at: readonly number[], radius: number, color: number, aside: THREE.Vector3): Cap => {
    const g = mergeBoxes([new THREE.CylinderGeometry(radius, radius, 0.034, 10), new THREE.BoxGeometry(radius * 2.3, 0.014, 0.024).translate(0, 0.022, 0)]);
    const c = new Cap(id, id, label, new THREE.Mesh(g, lambert(color)), aside, (t) => t.parts[id]);
    place(c, at);
    return c;
  };
  cap('fuelCap', 'Fuel filler cap: take off / put on', [TANK.filler[0], TANK.filler[1] + 0.017, TANK.filler[2]], 0.058, 0xa8873a, new THREE.Vector3(0, 0.06, 0.15));
  const radCap = cap('radCap', 'Radiator cap: take off / put on', [E.radiatorCap[0], E.radiatorCap[1], E.radiatorCap[2]], 0.05, 0xa8873a, new THREE.Vector3(0.14, 0.05, 0));
  const oilCap = cap('oilCap', 'Oil filler cap: take off / put on', [E.oilFiller[0], E.oilFiller[1] + 0.012, E.oilFiller[2]], 0.045, 0xd8962a, new THREE.Vector3(0, 0.05, 0.12));
  /** A neck seen from above: a dark hole, and the liquid's surface in it when there is any near the top. */
  const neck = (at: readonly number[], radius: number, color: number): { surface: THREE.Mesh; hole: THREE.Mesh } => {
    const hole = new THREE.Mesh(new THREE.CircleGeometry(radius, 12).rotateX(-Math.PI / 2), new THREE.MeshBasicMaterial({ color: 0x050505 }));
    hole.position.set(at[0], at[1], at[2]);
    const surface = new THREE.Mesh(new THREE.CircleGeometry(radius * 0.92, 12).rotateX(-Math.PI / 2), new THREE.MeshBasicMaterial({ color }));
    surface.position.set(at[0], at[1] + 0.002, at[2]);
    fix(hole, surface);
    return { surface, hole };
  };
  const fuelNeck = neck([TANK.filler[0], TANK.filler[1] + 0.003, TANK.filler[2]], 0.042, 0xb8862a);
  const radNeck = neck([E.radiatorCap[0], E.radiatorCap[1] - 0.012, E.radiatorCap[2]], 0.036, 0x5f8a7a);
  const oilNeck = neck([E.oilFiller[0], E.oilFiller[1] - 0.004, E.oilFiller[2]], 0.032, 0x2a1f10);
  oilNeck.surface.visible = false;
  const show = (n: { surface: THREE.Mesh; hole: THREE.Mesh }, open: boolean, fullness: number, bright: THREE.Color, dark: THREE.Color): void => {
    n.hole.visible = open;
    // Down a neck you see the liquid only when it is near the top; lower, it is a glint in the dark.
    n.surface.visible = open && fullness > 0.02;
    (n.surface.material as THREE.MeshBasicMaterial).color.copy(dark).lerp(bright, Math.pow(Math.min(1, fullness), 2));
  };
  const C = { fuel: new THREE.Color(0xb8862a), water: new THREE.Color(0x6f9a8a), dark: new THREE.Color(0x0c0c0a) };

  // ---- the fuel side of the engine (behind her left bonnet panel) ----
  const F = CONFIG.truck.fuelSystem;
  // The lift pump's priming lever: each stroke down moves a little fuel.
  const primer = new HandLever('primer', 'prime', 'Lift pump priming lever: pump it', {
    length: 0.15,
    color: 0x1c1e20,
    max: 0.95,
    rest: () => 0,
    travel: () => [0, 1],
    onMove: (down, _moved, emit) => {
      if (down > 0) emit('prime', down);
    },
    deskRate: 1.1,
  });
  place(primer, E.primer);
  // The injection pump's stop lever: up is run, swung down is stop. Seized, it barely gives.
  const stop = new HandLever('stopLever', 'stopWork', 'Injection pump stop lever: work it by hand', {
    length: 0.13,
    color: 0xa32e24,
    max: 0.9,
    rest: (t) => t.systems.stopLever,
    travel: (t) => (t.systems.stopSeized ? [1 - 0.04 - 0.1 * t.systems.stopFree, 1] : [0, 1]),
    onMove: (_down, moved, emit) => {
      if (moved > 0) emit('stopWork', moved);
    },
    deskRate: 0.9,
  });
  stop.root.rotation.z = -1.1;
  place(stop, E.stop);
  // The handbrake's drum on the transfer box's rear output, and the square of its adjuster on the
  // drum's back plate (the spanner goes on it: app/toolkit.ts, `WORK.handbrake`; change set 229).
  {
    const r = W.transfer.rear;
    const drum = new THREE.Mesh(new THREE.CylinderGeometry(0.1, 0.1, 0.07, 14).rotateX(Math.PI / 2).translate(r[0], r[1], r[2] + 0.12), lambert(0x2a2b2a));
    const square = new THREE.Mesh(new THREE.BoxGeometry(0.026, 0.026, 0.03).translate(r[0], r[1] - 0.06, r[2] + 0.168), lambert(0x6d6a60));
    drum.name = 'handbrakeDrum';
    fix(drum, square);
  }
  // The bleed screw on the fuel filter, standing proud when it is open, and what comes out of it.
  const screw = new THREE.Mesh(new THREE.CylinderGeometry(0.016, 0.016, 0.03, 6), lambert(0xa8873a));
  screw.position.set(E.bleedScrew[0], E.bleedScrew[1], E.bleedScrew[2]);
  const spurt = new THREE.Mesh(new THREE.CylinderGeometry(0.006, 0.009, 1, 5).translate(0, -0.5, 0), new THREE.MeshBasicMaterial({ color: 0xb8862a, transparent: true, opacity: 0.85 }));
  spurt.position.set(E.bleedScrew[0] - 0.03, E.bleedScrew[1] + 0.01, E.bleedScrew[2]);
  spurt.visible = false;
  fix(screw, spurt);
  // The dipstick.
  const dip = new Dipstick('dipstick', 0.4, 0.4, (t) => t.systems.oilLevel);
  place(dip, E.dipstick);

  // ---- the fuel filter's glass sediment bowl, and its drain tap (run 2, P2) ----
  // Water is heavier than diesel and lies at the bowl's bottom as a clear layer under the amber:
  // what is in it is simply seen (the filter's fault `water`). The tap under it lets it out.
  const BOWL = { r: 0.036, h: 0.07 };
  const [bwx, bwy, bwz] = E.bowl;
  const glass = new THREE.Mesh(new THREE.CylinderGeometry(BOWL.r, BOWL.r * 0.85, BOWL.h, 12).translate(0, -BOWL.h / 2, 0), new THREE.MeshLambertMaterial({ color: 0xd8e4e0, transparent: true, opacity: 0.28, depthWrite: false }));
  const fuelLayer = new THREE.Mesh(new THREE.CylinderGeometry(BOWL.r * 0.92, BOWL.r * 0.92, 1, 10).translate(0, 0.5, 0), new THREE.MeshLambertMaterial({ color: 0xb8862a, transparent: true, opacity: 0.85 }));
  const waterLayer = new THREE.Mesh(new THREE.CylinderGeometry(BOWL.r * 0.88, BOWL.r * 0.88, 1, 10).translate(0, 0.5, 0), new THREE.MeshLambertMaterial({ color: 0x9cc4d8, transparent: true, opacity: 0.72 }));
  const rim = new THREE.Mesh(new THREE.CylinderGeometry(BOWL.r + 0.006, BOWL.r + 0.006, 0.012, 12), lambert(0x8f8a78));
  for (const o of [glass, fuelLayer, waterLayer, rim]) o.position.set(bwx, bwy, bwz);
  fix(glass, fuelLayer, waterLayer, rim);
  const tap = new Tap('drainTap', 'drainTap', 'Drain tap under the fuel filter bowl: open / shut', (t) => !!t.parts.drain);
  place(tap, [bwx, bwy - BOWL.h - 0.012, bwz]);
  // What runs out of the open tap: clear water, then amber fuel.
  const drainRun = new THREE.Mesh(new THREE.CylinderGeometry(0.004, 0.006, 1, 5).translate(0, -0.5, 0), new THREE.MeshBasicMaterial({ color: 0xb8862a, transparent: true, opacity: 0.8 }));
  drainRun.position.set(bwx, bwy - BOWL.h - 0.03, bwz);
  drainRun.scale.y = 0.25;
  drainRun.visible = false;
  fix(drainRun);

  // ---- drips from under the radiator (its fault `leak`) ----
  const dripGeo = new THREE.SphereGeometry(0.013, 6, 4).scale(1, 1.8, 1);
  const dripMat = new THREE.MeshBasicMaterial({ color: 0xc8dce0, transparent: true, opacity: 0.85 });
  // And the wet patch they make on the ground under her nose.
  const wetPatch = new THREE.Mesh(new THREE.CircleGeometry(0.32, 14).rotateX(-Math.PI / 2), new THREE.MeshBasicMaterial({ color: 0x14120e, transparent: true, opacity: 0.45, depthWrite: false }));
  wetPatch.position.set(E.radiatorFoot[0], 0.03, E.radiatorFoot[2]);
  wetPatch.visible = false;
  fix(wetPatch);
  const drips = Array.from({ length: 4 }, () => {
    const m = new THREE.Mesh(dripGeo, dripMat);
    m.visible = false;
    fix(m);
    return { m, y: 0, v: 0, wait: Math.random() };
  });

  // ---- the tarpaulin she is found under: a sheet draped over bonnet, cab and bed, to her knees ----
  const drape = (x: number, top: number, z0: number, z1: number): THREE.BufferGeometry[] => {
    const foot = 0.55;
    return [
      new THREE.BoxGeometry(x * 2, 0.03, z1 - z0).translate(0, top, (z0 + z1) / 2),
      new THREE.BoxGeometry(0.03, top - foot, z1 - z0).translate(-x, (top + foot) / 2, (z0 + z1) / 2),
      new THREE.BoxGeometry(0.03, top - foot, z1 - z0).translate(x, (top + foot) / 2, (z0 + z1) / 2),
    ];
  };
  const sheetGeo = mergeBoxes([
    ...drape(0.98, 2.0, -3.35, -1.42),
    ...drape(1.22, 2.76, -1.42, 0.24),
    ...drape(1.26, 3.3, 0.24, 3.5),
    new THREE.BoxGeometry(1.96, 1.45, 0.03).translate(0, 1.275, -3.35),
    new THREE.BoxGeometry(2.44, 0.8, 0.03).translate(0, 2.38, -1.42),
    new THREE.BoxGeometry(2.52, 0.56, 0.03).translate(0, 3.02, 0.24),
    new THREE.BoxGeometry(2.52, 2.75, 0.03).translate(0, 1.925, 3.5),
  ]);
  const sheet = new THREE.Mesh(sheetGeo, new THREE.MeshLambertMaterial({ color: 0x6f6a4c, flatShading: true, side: THREE.DoubleSide }));
  const tarp = new Tarp(sheet, new THREE.Vector3(0, -0.5, 5.2));
  // (With no tarpaulin in the game the sheet isn't drawn and there is nothing to take hold of.)
  tarp.root.visible = sheet.visible = CONFIG.truck.foundUnderTarp;
  design.add(tarp.root);
  if (CONFIG.truck.foundUnderTarp) controls.push(tarp);

  let strokes = -1;
  let spurtFor = 0;
  // The stop lever's colours, dry, and how long it has been oiled (it looks wet, then dries to a dark stain: CONFIG.tools.motion.oil.wetFor).
  const stopMats: { m: THREE.MeshLambertMaterial; dry: THREE.Color }[] = [];
  stop.root.traverse((o) => {
    const mat = (o as THREE.Mesh).material as THREE.MeshLambertMaterial | undefined;
    if (mat && mat.visible !== false && mat.color && !stopMats.some((x) => x.m === mat)) stopMats.push({ m: mat, dry: mat.color.clone() });
  });
  const oily = new THREE.Color(0x2e2414);
  let wetFor = -1;
  let wetShown = -1;
  // THE OIL CHANGE (change set 233; sim/oilChange.ts): her sump plug (a hex head low on the sump,
  // standing out of its hole when it is out), her oil filter (a blue can on the block's left side,
  // gone when it is off), and the old oil running out of whichever is open. Made at her first
  // sync, when her kind is known (her engine's place in the parts register says where).
  let oil: { plug: THREE.Mesh; filter: THREE.Mesh; runs: THREE.Mesh[]; at: { plug: readonly number[]; filter: readonly number[] } } | null | undefined;
  const makeOil = (kind: string): typeof oil => {
    const P = oilPlaces(kind);
    if (!P) return null;
    const plug = new THREE.Mesh(new THREE.CylinderGeometry(0.014, 0.014, 0.016, 6), lambert(0x8c8e88));
    plug.position.set(P.plug[0], P.plug[1] - 0.035, P.plug[2]);
    const filter = new THREE.Mesh(new THREE.CylinderGeometry(0.048, 0.048, 0.11, 10).rotateX(Math.PI / 2).rotateY(Math.PI / 2), lambert(0x2e5b9a));
    filter.position.set(P.filter[0], P.filter[1], P.filter[2]);
    // (Each run a thin dark stream, one unit long, hung from its top: scaled to the ground below it.)
    const runs = [0, 1].map(() => {
      const r = new THREE.Mesh(new THREE.CylinderGeometry(0.005, 0.007, 1, 5).translate(0, -0.5, 0), new THREE.MeshBasicMaterial({ color: 0x1a1208, transparent: true, opacity: 0.9 }));
      r.visible = false;
      return r;
    });
    runs[0].position.set(P.plug[0], P.plug[1] - 0.04, P.plug[2]);
    runs[1].position.set(P.filter[0], P.filter[1] - 0.05, P.filter[2]);
    fix(plug, filter, ...runs);
    return { plug, filter, runs, at: P };
  };
  return {
    controls,
    small,
    tarp,
    sync(t, dt) {
      const s = t.systems;
      if (oil === undefined) oil = makeOil(t.spec);
      if (oil) {
        const engine = !t.gone?.includes('engine');
        oil.plug.visible = engine;
        oil.plug.position.y = oil.at.plug[1] - 0.035 - (s.sumpOpen ? 0.03 : 0);
        oil.filter.visible = engine && !s.filterOff;
        // (Running while there is oil to run: a thick stream at first, a thin one as the level falls.)
        const flows = [!!s.sumpOpen, !!s.filterOff];
        oil.runs.forEach((r, k) => {
          r.visible = engine && flows[k] && s.oilLevel > 0.005;
          const thick = k === 0 ? 0.6 + 1.6 * Math.min(1, s.oilLevel) : 0.8;
          r.scale.set(thick * (0.9 + 0.2 * Math.random()), Math.max(0.05, r.position.y - 0.02), thick);
        });
      }
      // Nothing on her can be got at while she is under the tarpaulin.
      const bare = !t.parts.tarp;
      for (const c of controls) if (c !== tarp) c.enabled = bare;
      const fuelSide = t.bonnet[0] && bare;
      primer.enabled = stop.enabled = dip.enabled = fuelSide;
      // (A petrol engine has no injection pump's stop lever and no bleed screw: sim/ignition.ts.)
      const petrol = isPetrol(specOf(t));
      stop.root.visible = screw.visible = !petrol;
      if (petrol) stop.enabled = false;
      // The bowl and its tap: on the filter, so not there with the filter off her.
      const filter = !!partIn(t, 'fuelFilter');
      const water = filter ? faultIn(t, 'fuelFilter', 'water') : 0;
      glass.visible = fuelLayer.visible = rim.visible = tap.root.visible = filter;
      tap.enabled = fuelSide && filter;
      // (Draining, the bowl empties from the bottom as air comes in at the top: a little less fuel showing.)
      const full = BOWL.h * (s.primed >= F.fireAt ? 0.96 : 0.35 + 0.6 * s.primed);
      waterLayer.visible = filter && water > 0.01;
      waterLayer.scale.y = Math.max(0.001, BOWL.h * Math.min(1, water));
      waterLayer.position.y = bwy - BOWL.h;
      fuelLayer.scale.y = Math.max(0.001, full - BOWL.h * Math.min(1, water));
      fuelLayer.position.y = bwy - BOWL.h + BOWL.h * Math.min(1, water);
      fuelLayer.visible = filter && fuelLayer.scale.y > 0.002;
      drainRun.visible = filter && !!t.parts.drain && (water > 0 || s.tank > 0);
      (drainRun.material as THREE.MeshBasicMaterial).color.setHex(water > 0 ? 0xdde6e6 : 0xb8862a);
      // Drips under her nose while she leaks and has water to lose: more as she gets hot.
      const leak = !t.gone?.includes('radiator') && s.coolant > 0.02 ? faultIn(t, 'radiator', 'leak') : 0;
      const every = leak > 0 ? 1.6 / (leak * (1 + 3 * Math.max(0, Math.min(1, (s.temp - 78) / 28)))) : Infinity;
      const [fx, fy, fz] = E.radiatorFoot;
      wetPatch.visible = leak > 0;
      for (const d of drips) {
        if (d.m.visible) {
          d.v += 9.8 * dt;
          d.y -= d.v * dt;
          if (d.y <= 0.01) d.m.visible = false;
          d.m.position.set(fx, d.y, fz);
        } else if (Number.isFinite(every)) {
          d.wait -= dt / every;
          if (d.wait <= 0) {
            d.wait = 1 + Math.random() * drips.length;
            Object.assign(d, { y: fy, v: 0 });
            d.m.position.set(fx, fy, fz);
            d.m.visible = true;
          }
        }
      }
      oilCap.enabled = (t.bonnet[0] || t.bonnet[1]) && bare;
      show(fuelNeck, t.parts.fuelCap, s.tank / 25, C.fuel, C.dark);
      // (Her radiator out: no cap, no neck to look down.)
      const rad = !t.gone?.includes('radiator');
      radCap.root.visible = rad;
      radCap.enabled = radCap.enabled && rad;
      show(radNeck, t.parts.radCap, (s.coolant - 0.6) / 0.4, C.water, C.dark);
      if (!rad) radNeck.surface.visible = radNeck.hole.visible = false;
      oilNeck.hole.visible = t.parts.oilCap;
      screw.position.y = E.bleedScrew[1] + (s.bleedOpen ? 0.014 : 0);
      wetFor = s.stopOiled ? Math.max(0, wetFor) + dt : -1;
      const wet = s.stopOiled ? Math.max(0.3, 1 - wetFor / CONFIG.tools.motion.oil.wetFor) : 0;
      if (Math.abs(wet - wetShown) > 0.01) {
        wetShown = wet;
        for (const x of stopMats) x.m.color.copy(x.dry).lerp(oily, 0.55 * wet);
      }
      // A spurt at the open screw for each stroke of the primer: nothing with the tank dry, a
      // pale spit of froth while there is air in the line, a steady amber run when it is solid fuel.
      if (strokes < 0) strokes = s.bleedStrokes;
      if (s.bleedStrokes !== strokes) {
        strokes = s.bleedStrokes;
        spurtFor = 0.55;
      }
      spurtFor = Math.max(0, spurtFor - dt);
      const flow = s.bleedFlow;
      const solid = flow >= F.solidAt;
      spurt.visible = s.bleedOpen && spurtFor > 0 && flow > 0.02 && (solid || Math.random() < 0.3 + 0.6 * flow);
      spurt.scale.y = solid ? 0.2 : 0.04 + 0.1 * flow * Math.random();
      (spurt.material as THREE.MeshBasicMaterial).color.setHex(solid ? 0xb8862a : 0xe6dcc0);
    },
  };
}

/** A few simple shapes as one flat-shaded geometry (positions and normals only), their flush faces settled (view/settle.ts). */
function mergeBoxes(parts: THREE.BufferGeometry[]): THREE.BufferGeometry {
  const pos: number[] = [];
  for (const p of settle(parts)) {
    const g = p.index ? p.toNonIndexed() : p;
    pos.push(...(g.attributes.position.array as Float32Array));
  }
  const out = new THREE.BufferGeometry();
  out.setAttribute('position', new THREE.BufferAttribute(new Float32Array(pos), 3));
  out.computeVertexNormals();
  return out;
}
