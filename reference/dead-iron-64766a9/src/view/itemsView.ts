import { SPECS } from '../sim/specs';
import { CONFIG } from '../config';
import { cargoOn, footprint, type Room } from '../sim/cargo';
import * as THREE from 'three';
import { washerAt } from '../sim/rebuild';
import { groundHeight } from '../sim/terrain';
import { REGION } from '../world/region';
import { BACKPACK, BENCH } from '../sim/items';
import type { ItemKind, ItemState, WorldState } from '../sim/world';
import { flatMaterial, mergeParts, part } from './geometry';
import { PACK_FILLER, suitPackParts } from './jetSuitModel';

/**
 * The tools and supplies as you see them, and the workbench they stand on.
 *
 * Each is a small model in its own frame: held by its handle at the origin, its working end
 * toward -z (the jaws, the nozzle, the spout). `POINTS` says where that working end is. A
 * thing is drawn on the bench, in a hand, fitted to the truck, or (a backpack tool put away)
 * not at all; app/toolkit.ts says which and where each frame.
 *
 * Original designs: generic tools and cans, no maker's marks.
 */
/** (A colour: the parts of a thing are merged into one mesh, coloured by vertex.) */
const lam = (color: number): number => color;
const box = (w: number, h: number, d: number, x: number, y: number, z: number, color: number): THREE.BufferGeometry => part(new THREE.BoxGeometry(w, h, d).translate(x, y, z), color);
const cyl = (r0: number, r1: number, h: number, x: number, y: number, z: number, color: number, tilt = 0): THREE.BufferGeometry => part(new THREE.CylinderGeometry(r0, r1, h, 8).rotateX(tilt).translate(x, y, z), color);
let shared: THREE.Material | null = null;
const material = (): THREE.Material => (shared ??= flatMaterial());

/** Each thing's working end in its own frame: jaws, nozzle, spout, or (the multimeter) nothing. */
export const POINTS: Record<ItemKind, [number, number, number]> = {
  multimeter: [0, 0, -0.1],
  spanner: [0, 0, -0.2],
  oilcan: [0, 0.07, -0.19],
  pump: [0, 0.02, -0.34],
  screwdriver: [0, 0, -0.24],
  gauge: [0, 0, -0.2],
  tester: [0, 0, -0.1],
  tyreGauge: [0, 0, -0.09],
  booster: [0, 0, 0],
  batteries: [0, 0, 0],
  jerry: [0, 0.2, -0.2],
  water: [0, 0.16, -0.22],
  engineOil: [0, 0.14, -0.14],
  spray: [0, 0.1, -0.025],
  jack: [0, 0.2, 0],
  brush: [0, -0.035, -0.25],
  primer: [0, 0.1, -0.025],
  paint: [0, 0.1, -0.025],
  grinder: [0, -0.06, -0.2],
  welder: [0, 0, -0.26],
  hammer: [0, 0, -0.3],
  patchKit: [0, 0.03, -0.09],
  kitStarter: [0, 0, -0.08],
  kitCarb: [0, 0, -0.08],
  kitDistributor: [0, 0, -0.08],
  kitRadiator: [0, 0, -0.1],
  kitEngine: [0, 0, -0.2],
  link: [0, 0, -0.1],
  lance: [0, -0.02, -0.72],
  drainPan: [0, 0, 0],
  oilFilter: [0, 0.06, -0.02],
  charger: [0, -0.14, -0.1],
  lamp: [0, 0, -0.08],
  jetsuit: PACK_FILLER,
};

export const ITEM_NAMES: Record<ItemKind, string> = {
  multimeter: 'Multimeter',
  spanner: 'Spanner',
  oilcan: 'Penetrating oil',
  pump: 'Foot pump',
  screwdriver: 'Screwdriver',
  gauge: 'Compression gauge',
  tester: 'Spark tester',
  tyreGauge: 'Tyre gauge',
  booster: 'Booster pack',
  batteries: 'Charged batteries',
  jerry: 'Jerry can of fuel',
  water: 'Can of water',
  engineOil: 'Can of engine oil',
  drainPan: 'Drain pan',
  oilFilter: 'Oil filter',
  charger: 'Battery charger',
  lamp: 'Work lamp',
  spray: 'Starting spray',
  jack: 'Jack',
  brush: 'Wire brush',
  primer: 'Primer',
  paint: 'Paint',
  grinder: 'Angle grinder',
  welder: 'Welder',
  hammer: 'Hammer and dolly',
  patchKit: 'Quick patch',
  kitStarter: 'Starter rebuild kit',
  kitCarb: 'Carburettor rebuild kit',
  kitDistributor: 'Distributor kit',
  kitRadiator: 'Radiator core',
  kitEngine: 'Engine rebuild kit',
  link: 'Spare track links',
  lance: 'Pressure washer',
  jetsuit: 'Jet suit',
};

/** A part laid along a line from `a` to `b` (a spout, a probe): a tapered round bar, `r0` at a, `r1` at b. */
function bar(a: THREE.Vector3, b: THREE.Vector3, r0: number, r1: number, color: number, sides = 6): THREE.BufferGeometry {
  const d = b.clone().sub(a);
  const g = new THREE.CylinderGeometry(r1, r0, d.length(), sides).translate(0, d.length() / 2, 0);
  g.applyQuaternion(new THREE.Quaternion().setFromUnitVectors(new THREE.Vector3(0, 1, 0), d.normalize()));
  return part(g.translate(a.x, a.y, a.z), color);
}
const v3 = (x: number, y: number, z: number): THREE.Vector3 => new THREE.Vector3(x, y, z);

/** The multimeter's sockets (its leads' roots) and the booster pack's two leads' roots, in their own frames. */
export const LEAD_ROOTS: Partial<Record<ItemKind, [[number, number, number], [number, number, number]]>> = {
  multimeter: [
    [0.016, 0.018, 0.034],
    [-0.016, 0.018, 0.034],
  ],
  booster: [
    [0.1, -0.03, 0],
    [-0.1, -0.03, 0],
  ],
  // (GE2: the battery charger's two clamp leads, from its front's lower corners.)
  charger: [
    [0.11, -0.2, -0.09],
    [-0.11, -0.2, -0.09],
  ],
};

/** The multimeter's scale: 0 to 30 volts on an arc, as a 1960s workshop meter's (no maker's name). Drawn once. */
function meterScale(): THREE.CanvasTexture {
  const c = document.createElement('canvas');
  c.width = 256;
  c.height = 180;
  const g = c.getContext('2d');
  if (g) {
    g.fillStyle = '#ece4cb';
    g.fillRect(0, 0, 256, 180);
    g.strokeStyle = '#1b1a16';
    g.fillStyle = '#1b1a16';
    const cx = 128;
    const cy = 169;
    g.lineWidth = 3;
    g.beginPath();
    g.arc(cx, cy, 132, -Math.PI / 2 - METER.sweep, -Math.PI / 2 + METER.sweep);
    g.stroke();
    g.font = 'bold 19px Georgia, serif';
    g.textAlign = 'center';
    g.textBaseline = 'middle';
    for (let v = 0; v <= METER.full; v++) {
      const a = -METER.sweep + (2 * METER.sweep * v) / METER.full;
      const major = v % 5 === 0;
      const [r0, r1] = major ? [114, 132] : [123, 132];
      g.lineWidth = major ? 3 : 2;
      g.beginPath();
      g.moveTo(cx + r0 * Math.sin(a), cy - r0 * Math.cos(a));
      g.lineTo(cx + r1 * Math.sin(a), cy - r1 * Math.cos(a));
      g.stroke();
      if (major) g.fillText(String(v), cx + 98 * Math.sin(a), cy - 98 * Math.cos(a));
    }
    g.font = 'italic 22px Georgia, serif';
    g.fillText('V', cx, cy - 58);
    g.font = '13px Georgia, serif';
    g.fillText('D.C.', cx, cy - 38);
  }
  const t = new THREE.CanvasTexture(c);
  t.colorSpace = THREE.SRGBColorSpace;
  return t;
}
/** The meter's scale: full scale in volts, and the needle's swing either side of upright (rad). */
const METER = { full: 30, sweep: 0.7 };
/** The compression gauge's dial: full scale in bar, and the needle's swing either side of upright (rad). */
const COMP = { full: 40, sweep: 2.2 };

/** The compression gauge's dial: 0 to 40 bar round most of a circle, as a workshop gauge's (no maker's name). Drawn once. */
function gaugeDial(): THREE.CanvasTexture {
  const c = document.createElement('canvas');
  c.width = c.height = 192;
  const g = c.getContext('2d');
  if (g) {
    g.fillStyle = '#f1ede0';
    g.beginPath();
    g.arc(96, 96, 94, 0, Math.PI * 2);
    g.fill();
    g.strokeStyle = g.fillStyle = '#1b1a16';
    g.font = 'bold 18px Georgia, serif';
    g.textAlign = 'center';
    g.textBaseline = 'middle';
    for (let v = 0; v <= COMP.full; v += 2) {
      const a = -COMP.sweep + (2 * COMP.sweep * v) / COMP.full;
      const major = v % 10 === 0;
      const [r0, r1] = major ? [70, 88] : [80, 88];
      g.lineWidth = major ? 4 : 2;
      g.beginPath();
      g.moveTo(96 + r0 * Math.sin(a), 96 - r0 * Math.cos(a));
      g.lineTo(96 + r1 * Math.sin(a), 96 - r1 * Math.cos(a));
      g.stroke();
      if (major) g.fillText(String(v), 96 + 54 * Math.sin(a), 96 - 54 * Math.cos(a));
    }
    // The band a sound diesel cranks to.
    g.strokeStyle = '#3d7a3a';
    g.lineWidth = 7;
    g.beginPath();
    g.arc(96, 96, 92, -Math.PI / 2 - COMP.sweep + (2 * COMP.sweep * 26) / COMP.full, -Math.PI / 2 - COMP.sweep + (2 * COMP.sweep * 34) / COMP.full);
    g.stroke();
    g.font = 'italic 16px Georgia, serif';
    g.fillText('bar', 96, 128);
  }
  const t = new THREE.CanvasTexture(c);
  t.colorSpace = THREE.SRGBColorSpace;
  return t;
}
/** The foot pump's treadle: how far it stands up at rest and when trodden down (rad about its hinge). */
const TREADLE = { up: 0.4, down: 0.1 };
/** The oil can's thumb lever: up at rest, pressed (rad about its pivot). */
const THUMB = { up: -0.5, down: -0.12 };

function model(kind: ItemKind): THREE.Group {
  const g = new THREE.Group();
  const parts: THREE.BufferGeometry[] = [];
  /** A moving part: its own mesh in the group, turning about `at` (in the thing's frame). */
  const moving = (name: string, geo: THREE.BufferGeometry[], at: THREE.Vector3, own = false): THREE.Object3D => {
    const pivot = new THREE.Group();
    pivot.name = name;
    pivot.position.copy(at);
    // (`own`: a material of its own, to be tinted: the paint can's colour, change set 271.)
    pivot.add(new THREE.Mesh(mergeParts(geo), own ? material().clone() : material()));
    g.add(pivot);
    return pivot;
  };
  switch (kind) {
    case 'multimeter': {
      // A moving-coil meter in a bakelite case: the scale under glass at the far end, the range
      // switch, two sockets, and the probes clipped along its sides when they are not in use.
      const case_ = lam(0x2b231d);
      parts.push(box(0.09, 0.034, 0.135, 0, 0, -0.025, case_), box(0.094, 0.006, 0.139, 0, -0.016, -0.025, lam(0x1d1814)));
      parts.push(box(0.078, 0.003, 0.004, 0, 0.0175, -0.087, lam(0x15110e)), box(0.078, 0.003, 0.004, 0, 0.0175, -0.033, lam(0x15110e)));
      parts.push(box(0.004, 0.003, 0.058, -0.037, 0.0175, -0.06, lam(0x15110e)), box(0.004, 0.003, 0.058, 0.037, 0.0175, -0.06, lam(0x15110e)));
      parts.push(cyl(0.013, 0.014, 0.01, 0, 0.021, 0.008, lam(0x151515)), box(0.003, 0.003, 0.012, 0, 0.0265, 0.004, lam(0xe0dccc)));
      for (const [i, col] of [[0, 0xb8301f], [1, 0x18191a]] as const) {
        const r = LEAD_ROOTS.multimeter![i];
        parts.push(cyl(0.0055, 0.0055, 0.006, r[0], 0.017, r[2], lam(col)));
      }
      const probes = moving('probes', [
        bar(v3(0.049, 0, 0.03), v3(0.049, 0, -0.07), 0.0045, 0.0035, 0xb8301f),
        bar(v3(-0.049, 0, 0.03), v3(-0.049, 0, -0.07), 0.0045, 0.0035, 0x18191a),
        bar(v3(0.049, 0, -0.07), v3(0.049, 0, -0.085), 0.0012, 0.0008, 0xb0b4b8),
        bar(v3(-0.049, 0, -0.07), v3(-0.049, 0, -0.085), 0.0012, 0.0008, 0xb0b4b8),
      ], v3(0, 0, 0));
      probes.userData.small = true;
      const face = new THREE.Mesh(new THREE.PlaneGeometry(0.07, 0.05).rotateX(-Math.PI / 2), new THREE.MeshLambertMaterial({ map: meterScale() }));
      face.position.set(0, 0.0172, -0.06);
      g.add(face);
      // The needle, about its pivot near the scale's foot.
      moving('needle', [box(0.0014, 0.0008, 0.04, 0, 0, -0.019, 0x141414), cyl(0.003, 0.003, 0.002, 0, 0, 0, 0x141414)], v3(0, 0.0185, -0.0375)).rotation.y = METER.sweep;
      break;
    }
    case 'spanner': {
      // A combination spanner, 25 cm: an open jaw at the working end (set at 15 degrees to the
      // shank, as they are), a ring at the other, forged shoulders where the shank meets each.
      const steel = lam(0xb2b6ba);
      const dark = lam(0x8c9094);
      parts.push(box(0.017, 0.006, 0.17, 0, 0, -0.06, steel), box(0.011, 0.0075, 0.15, 0, 0, -0.06, dark));
      parts.push(box(0.024, 0.008, 0.03, 0, 0, -0.152, steel), box(0.022, 0.008, 0.022, 0, 0, 0.032, steel));
      const head: THREE.BufferGeometry[] = [
        part(new THREE.CylinderGeometry(0.021, 0.021, 0.008, 10).translate(0, 0, 0.008), steel),
        box(0.011, 0.008, 0.03, -0.0155, 0, -0.012, steel),
        box(0.011, 0.008, 0.03, 0.0155, 0, -0.012, steel),
      ];
      for (const h of head) parts.push(h.rotateY(0.26).translate(0, 0, -0.185));
      // The ring end: a twelve-point ring, lifted a little off the shank's line.
      parts.push(part(new THREE.TorusGeometry(0.0145, 0.0055, 5, 12).rotateX(Math.PI / 2 - 0.25).translate(0, 0.004, 0.058), steel));
      break;
    }
    case 'gauge': {
      // A compression gauge: a round dial in a steel case with its pointer, on a short hose that
      // ends in a threaded adaptor which screws in where an injector came out.
      parts.push(cyl(0.034, 0.034, 0.022, 0, 0, 0, lam(0x8f9396)), cyl(0.036, 0.036, 0.004, 0, 0.012, 0, lam(0xb8bcc0)));
      parts.push(bar(v3(0, -0.006, -0.03), v3(0, -0.01, -0.165), 0.006, 0.006, 0x1c1e20, 6));
      parts.push(bar(v3(0, -0.01, -0.165), v3(0, -0.01, -0.2), 0.008, 0.006, 0xb9973a, 6));
      const dial = new THREE.Mesh(new THREE.CircleGeometry(0.031, 20).rotateX(-Math.PI / 2), new THREE.MeshLambertMaterial({ map: gaugeDial() }));
      dial.position.set(0, 0.0115, 0);
      g.add(dial);
      moving('needle', [box(0.0018, 0.001, 0.026, 0, 0, -0.012, 0xb8301f), cyl(0.0035, 0.0035, 0.002, 0, 0, 0, 0x141414)], v3(0, 0.013, 0)).rotation.y = COMP.sweep;
      break;
    }
    case 'tester': {
      // An in-line spark tester: an insulated tube with a window, a clip at one end for the plug
      // and a boot at the other for the lead; its bulb (`bulb`) lights with each spark through it.
      parts.push(cyl(0.011, 0.011, 0.11, 0, 0, -0.03, lam(0x2a2c2e), Math.PI / 2), cyl(0.013, 0.011, 0.02, 0, 0, 0.035, lam(0x8a2a1c), Math.PI / 2));
      parts.push(bar(v3(0, 0, -0.085), v3(0, 0, -0.1), 0.004, 0.006, 0xb0b4b8, 6));
      const bulb = new THREE.Mesh(new THREE.SphereGeometry(0.009, 8, 6), new THREE.MeshBasicMaterial({ color: 0x2a3440 }));
      bulb.name = 'bulb';
      bulb.position.set(0, 0.009, -0.03);
      g.add(bulb);
      break;
    }
    case 'tyreGauge': {
      // A pocket tyre gauge: a short chrome body with a chuck at its end and a round dial (its
      // needle reads the tyre's pressure while the chuck is on the valve).
      parts.push(cyl(0.008, 0.008, 0.09, 0, 0, -0.035, lam(0xb8bcc0), Math.PI / 2), cyl(0.009, 0.009, 0.014, 0, 0, -0.085, lam(0x1c1e20), Math.PI / 2));
      parts.push(cyl(0.022, 0.022, 0.01, 0, 0.012, 0.02, lam(0xb8bcc0)));
      const dial = new THREE.Mesh(new THREE.CircleGeometry(0.019, 16).rotateX(-Math.PI / 2), new THREE.MeshLambertMaterial({ color: 0xf1ede0 }));
      dial.position.set(0, 0.0175, 0.02);
      g.add(dial);
      moving('needle', [box(0.0012, 0.001, 0.016, 0, 0, -0.007, 0xb8301f)], v3(0, 0.019, 0.02)).rotation.y = 2.2;
      break;
    }
    case 'jack': {
      // A bottle jack (owner, 21 Nov 2026: "the jack ... is just a cylinder, could maybe have a
      // handle"): a square foot, the red body with a collar at its top, the small pump cylinder
      // beside it with its socket and the release valve's screw low on the foot, and the pump
      // handle in its socket, two lengths of steel tube with a joint, out to the side. The ram
      // that rises out of the body (`ram`) and the saddle on top (`saddle`) move.
      const red = lam(0xb8261c);
      const dark = lam(0x2a2c2e);
      parts.push(box(0.15, 0.025, 0.13, 0, 0.0125, 0, dark));
      parts.push(cyl(0.05, 0.055, 0.17, 0, 0.11, 0, red), cyl(0.056, 0.056, 0.02, 0, 0.19, 0, red));
      // (The pump: a little cylinder on the foot beside the body, its rocker socket on top.)
      parts.push(cyl(0.018, 0.02, 0.1, 0.065, 0.075, 0, red), box(0.03, 0.03, 0.04, 0.065, 0.135, 0, dark));
      // (The release valve: a screw low on the foot's front, turned with the handle's slotted end.)
      parts.push(cyl(0.008, 0.008, 0.03, 0, 0.022, -0.075, lam(0x8a8d8f), Math.PI / 2));
      // (The handle: in the socket, out to the side and a little up; a joint half way; a rubber grip at its end.)
      // (Long enough, 0.9 m, that from the jacking point beside the wheel its grip is out past the tyre: the owner, "as in real life".)
      parts.push(bar(v3(0.065, 0.14, 0), v3(0.48, 0.19, 0), 0.011, 0.011, 0x8a8d8f, 6), cyl(0.014, 0.014, 0.04, 0.48, 0.19, 0, dark, 0));
      parts.push(bar(v3(0.48, 0.19, 0), v3(0.88, 0.24, 0), 0.01, 0.01, 0x8a8d8f, 6), bar(v3(0.79, 0.229, 0), v3(0.9, 0.242, 0), 0.016, 0.016, 0x1c1e20, 6));
      // (The ram, and the screw run up out of it, drawn as one bright column from inside the body to
      // the saddle: `setJack` stretches it as she is lifted.)
      moving('ram', [cyl(0.03, 0.03, 0.2, 0, -0.1, 0, lam(0xb8bcc0))], v3(0, 0.2, 0));
      moving('saddle', [cyl(0.04, 0.04, 0.02, 0, 0.01, 0, lam(0x2a2c2e))], v3(0, 0.2, 0));
      break;
    }
    case 'brush': {
      // A wire brush (run 3): a wooden handle, the stock at its end with rows of steel wire
      // bristles standing down from it (their ends the working face, `POINTS`).
      // (All of it one moving piece: pushed back and forth in the hand as it works, change set 271.)
      const brush = [box(0.03, 0.022, 0.2, 0, 0, -0.08, lam(0x8a5a32)), box(0.05, 0.025, 0.12, 0, -0.005, -0.25, lam(0x7a4e2a))];
      for (let r = 0; r < 4; r++) for (const x of [-0.015, 0.0, 0.015]) brush.push(box(0.008, 0.02, 0.008, x, -0.027, -0.205 - r * 0.03, lam(0xb8bcc0)));
      moving('stroke', brush, v3(0, 0, 0));
      break;
    }
    case 'grinder': {
      // An angle grinder (run 3, S2): its motor body along the hand, the gearhead at its end with
      // the disc under it and its guard (the disc's edge the working end, `POINTS`).
      parts.push(cyl(0.035, 0.035, 0.2, 0, 0, -0.06, lam(0x2f5a8a), Math.PI / 2), box(0.06, 0.05, 0.07, 0, 0, -0.19, lam(0x3a3c3e)));
      parts.push(cyl(0.07, 0.07, 0.02, 0, -0.03, -0.17, lam(0x3a3c3e)));
      // The disc on its spindle, spinning while it runs (change set 271): a mark on it so the turning shows.
      moving('disc', [cyl(0.065, 0.065, 0.006, 0, 0, 0, lam(0x5a5c58)), box(0.05, 0.007, 0.008, 0.025, 0, 0, lam(0x9a9c98))], v3(0, -0.05, -0.2));
      parts.push(cyl(0.012, 0.012, 0.09, 0.05, 0.0, -0.17, lam(0x222222), Math.PI / 2));
      break;
    }
    case 'welder': {
      // The welder's torch (run 3, S2): a handle with its trigger, the swan neck and the nozzle,
      // the lead off its back (the machine itself stays on the bench).
      parts.push(cyl(0.017, 0.017, 0.14, 0, 0, -0.03, lam(0x222426), Math.PI / 2), bar(v3(0, 0, -0.1), v3(0, -0.04, -0.23), 0.011, 0.011, 0x8a6a3a, 6));
      parts.push(cyl(0.013, 0.009, 0.04, 0, -0.045, -0.245, lam(0xb08a4a), Math.PI / 2), box(0.01, 0.02, 0.015, 0, -0.022, -0.02, lam(0xb8261c)));
      break;
    }
    case 'lance': {
      // A pressure washer's lance (effects FX1, the owner's hand tool for washing the trucks at the
      // barn): a pistol grip with its trigger, the hose's swivel under the back of it, and the steel
      // wand forward to its nozzle (`POINTS`). The machine under the bench is not drawn; its hose is
      // (the toolkit's lead from the bench to here).
      parts.push(box(0.03, 0.11, 0.04, 0, -0.04, 0.02, lam(0xd8b020)), box(0.035, 0.035, 0.16, 0, 0.02, -0.04, lam(0xd8b020)));
      parts.push(box(0.012, 0.03, 0.012, 0, -0.01, -0.03, lam(0x1c1e20)), cyl(0.012, 0.012, 0.04, 0, -0.1, 0.03, lam(0x8a8d8f)));
      parts.push(cyl(0.007, 0.007, 0.56, 0, -0.005, -0.4, lam(0xb8bcc0), Math.PI / 2), cyl(0.011, 0.008, 0.05, 0, -0.005, -0.7, lam(0x1c1e20), Math.PI / 2));
      break;
    }
    case 'hammer': {
      // A panel beater's hammer (run 3, S2): a wooden shaft, a round flat face and a pick; the
      // dolly is in the other hand, behind the panel (not drawn).
      // (Swung from the wrist at each blow, change set 271.)
      moving('swing', [box(0.022, 0.026, 0.3, 0, 0, -0.14, lam(0x8a5a32)), box(0.03, 0.03, 0.12, 0, 0.0, -0.3, lam(0x5a5c5e)), cyl(0.022, 0.022, 0.03, 0, 0.045, -0.3, lam(0x8a8d8f))], v3(0, 0, 0));
      break;
    }
    case 'kitStarter':
    case 'kitCarb':
    case 'kitDistributor':
    case 'kitRadiator':
    case 'kitEngine': {
      // A rebuild kit (run 3, S3): a box of parts, its lid open, its colour by what it is for.
      const big = kind === 'kitEngine';
      const c = { kitStarter: 0x8a3a2a, kitCarb: 0x2a5a8a, kitDistributor: 0x6a5a2a, kitRadiator: 0x3a6a3a, kitEngine: 0x6a6a5a }[kind];
      parts.push(box(big ? 0.4 : 0.2, big ? 0.22 : 0.1, big ? 0.3 : 0.14, 0, 0, -0.08, lam(c)), box(big ? 0.4 : 0.2, 0.01, big ? 0.3 : 0.14, 0, big ? 0.17 : 0.09, 0.02, lam(c)));
      parts.push(box(big ? 0.3 : 0.14, 0.02, big ? 0.2 : 0.09, 0, big ? 0.115 : 0.055, -0.08, lam(0xb8b4a0)));
      break;
    }
    case 'link': {
      // Spare track links (run 4, H2): two steel plates with their pins, as a tank carries them.
      for (const z of [-0.02, -0.19]) parts.push(box(0.3, 0.035, 0.14, 0, 0, z, lam(0x3b3c3a)), box(0.3, 0.025, 0.04, 0, -0.03, z, lam(0x2c2d2c)));
      parts.push(box(0.34, 0.02, 0.02, 0, 0.03, -0.1, lam(0x8b9094)));
      break;
    }
    case 'patchKit': {
      // The quick patch (run 3, S2): a squat tin of filler, its lid off, a spreader across it.
      parts.push(cyl(0.06, 0.06, 0.09, 0, 0, 0, lam(0x6e7660)), cyl(0.055, 0.055, 0.004, 0, 0.046, 0, lam(0xb8b4a0)), box(0.09, 0.003, 0.05, 0.02, 0.05, -0.06, lam(0xd8d2c0)));
      break;
    }
    case 'primer':
    case 'paint':
    case 'spray': {
      // A tall aerosol can: starting spray red, primer grey, paint her olive; a pale band (no
      // maker's name), the cap off and its nozzle on top.
      const body = kind === 'primer' ? 0x8a8c88 : kind === 'paint' ? 0x4f5a34 : 0xb8261c;
      // (The paint can's body is its colour: tinted when it is, at the colour card. Change set 271.)
      if (kind === 'paint') {
        const tint = moving('tint', [cyl(0.03, 0.03, 0.17, 0, 0, 0, lam(0xffffff))], v3(0, 0, 0), true).children[0] as THREE.Mesh;
        (tint.material as THREE.MeshLambertMaterial).color.set(body);
      }
      else parts.push(cyl(0.03, 0.03, 0.17, 0, 0, 0, lam(body)));
      parts.push(cyl(0.0305, 0.0305, 0.05, 0, 0.02, 0, lam(0xe8e2d0)));
      parts.push(cyl(0.022, 0.03, 0.018, 0, 0.094, 0, lam(0xb0b4b8)), cyl(0.008, 0.008, 0.012, 0, 0.108, 0, lam(0xeeeeee)));
      parts.push(bar(v3(0, 0.11, 0), v3(0, 0.1, -0.025), 0.002, 0.0015, 0x222222, 4));
      break;
    }
    case 'oilcan': {
      // A pump oiler: a squat can in the palm, a thumb lever on top that works its little pump,
      // and a brass spout. Penetrating oil.
      parts.push(cyl(0.029, 0.032, 0.055, 0, -0.005, 0, lam(0x35557a)), cyl(0.033, 0.033, 0.006, 0, -0.03, 0, lam(0x243b55)));
      parts.push(cyl(0.012, 0.029, 0.02, 0, 0.032, 0, lam(0x8a8d8f)), cyl(0.008, 0.008, 0.022, 0, 0.05, 0.004, lam(0x8a8d8f)));
      parts.push(bar(v3(0, 0.055, -0.004), v3(0, 0.07, -0.19), 0.005, 0.0022, 0xb9973a, 6));
      moving('thumb', [box(0.012, 0.004, 0.05, 0, 0, 0.025, 0x2a2c2e), box(0.016, 0.006, 0.012, 0, 0.002, 0.046, 0x1c1e20)], v3(0, 0.062, 0.006)).rotation.x = THUMB.up;
      break;
    }
    case 'pump': {
      // A foot pump lying flat: a base, the barrel at its front, a treadle hinged at the heel
      // (it goes down and springs back up with each stroke), a pressure gauge on the side, and a
      // coiled hose to a brass chuck that clips onto the tyre's valve.
      const black = lam(0x2a2c2e);
      parts.push(box(0.11, 0.012, 0.25, 0, -0.05, 0, black), box(0.012, 0.01, 0.25, -0.05, -0.058, 0, lam(0x1c1e20)), box(0.012, 0.01, 0.25, 0.05, -0.058, 0, lam(0x1c1e20)));
      parts.push(cyl(0.021, 0.021, 0.07, 0, -0.01, -0.075, lam(0xb8301f)), cyl(0.023, 0.023, 0.008, 0, 0.027, -0.075, lam(0x8a8d8f)));
      parts.push(box(0.09, 0.016, 0.016, 0, -0.036, 0.112, lam(0x8a8d8f)));
      // The gauge: chrome rim, white face (its needle moves).
      parts.push(part(new THREE.CylinderGeometry(0.022, 0.022, 0.012, 12).rotateZ(Math.PI / 2).translate(0.062, -0.016, 0.02), 0x9a9ea2), box(0.012, 0.03, 0.012, 0.055, -0.035, 0.02, black));
      parts.push(part(new THREE.CylinderGeometry(0.019, 0.019, 0.002, 12).rotateZ(Math.PI / 2).translate(0.0685, -0.016, 0.02), 0xe9e6dc));
      // The hose, coiled once on its way out, and the chuck.
      const hose = new THREE.CatmullRomCurve3([v3(0, -0.035, -0.11), v3(0.04, -0.04, -0.16), v3(0.05, -0.02, -0.22), v3(0.0, 0.0, -0.23), v3(-0.04, 0.0, -0.2), v3(-0.03, 0.01, -0.27), v3(0, 0.02, -0.32)]);
      parts.push(part(new THREE.TubeGeometry(hose, 20, 0.005, 5), 0x1c1e20), cyl(0.009, 0.009, 0.03, 0, 0.02, -0.335, lam(0xb9973a), Math.PI / 2));
      const treadParts = [box(0.1, 0.01, 0.22, 0, 0, -0.11, 0x3a3c3e), box(0.004, 0.06, 0.004, 0, -0.03, -0.185, 0x9a9ea2)];
      for (let i = 0; i < 5; i++) treadParts.push(box(0.09, 0.004, 0.012, 0, 0.007, -0.04 - i * 0.035, 0x151515));
      const tread = moving('treadle', treadParts, v3(0, -0.035, 0.112));
      tread.rotation.x = TREADLE.up;
      moving('gauge', [box(0.0015, 0.016, 0.0016, 0, 0.007, 0, 0x8a1f14)], v3(0.07, -0.016, 0.02)).rotation.x = 2.3;
      break;
    }
    case 'screwdriver': {
      // A flat-blade screwdriver: a fluted wooden-coloured handle with a rounded end, a steel
      // ferrule, the shank, and the blade's flat tip.
      parts.push(cyl(0.017, 0.015, 0.11, 0, 0, 0.0, lam(0xb8862a), Math.PI / 2), cyl(0.019, 0.019, 0.012, 0, 0, -0.058, lam(0x7a5a20), Math.PI / 2));
      parts.push(part(new THREE.SphereGeometry(0.015, 8, 4, 0, Math.PI * 2, 0, Math.PI / 2).rotateX(Math.PI / 2).translate(0, 0, 0.055), 0xa77a24));
      for (let i = 0; i < 8; i++) {
        const a = (i / 8) * Math.PI * 2 + Math.PI / 8;
        parts.push(box(0.004, 0.004, 0.09, Math.cos(a) * 0.0155, Math.sin(a) * 0.0155, 0.0, lam(0x8f6620)));
      }
      parts.push(cyl(0.0095, 0.0085, 0.014, 0, 0, -0.071, lam(0xa6aaae), Math.PI / 2));
      parts.push(cyl(0.004, 0.004, 0.15, 0, 0, -0.15, lam(0xa6aaae), Math.PI / 2), bar(v3(0, 0, -0.218), v3(0, 0, -0.236), 0.004, 0.003, 0xa6aaae));
      parts.push(box(0.010, 0.0022, 0.012, 0, 0, -0.232, lam(0xa6aaae)));
      break;
    }
    case 'booster': {
      parts.push(box(0.3, 0.2, 0.16, 0, -0.14, 0, lam(0xb8301f)), box(0.2, 0.02, 0.03, 0, 0, 0, lam(0x1c1e20)));
      for (const s of [-1, 1]) parts.push(box(0.02, 0.05, 0.03, s * 0.1, -0.025, 0, lam(0x1c1e20)), box(0.03, 0.05, 0.02, s * 0.11, -0.12, -0.085, lam(s < 0 ? 0x1c1e20 : 0xd8301f)));
      break;
    }
    case 'batteries': {
      for (const s of [-1, 1]) {
        parts.push(box(0.2, 0.2, 0.17, s * 0.11, -0.14, 0, lam(0x16181a)), box(0.2, 0.012, 0.17, s * 0.11, -0.035, 0, lam(0x2c5a3a)));
        for (const z of [-0.05, 0.05]) parts.push(cyl(0.013, 0.015, 0.03, s * 0.11, -0.02, z, lam(0x8f8a78)));
      }
      parts.push(box(0.34, 0.015, 0.025, 0, 0, 0, lam(0x6a5a40))); // a carrying strap
      break;
    }
    case 'jerry': {
      const m = lam(0x566034);
      parts.push(box(0.15, 0.4, 0.32, 0, -0.24, 0, m), box(0.1, 0.03, 0.14, 0, 0, 0.02, m));
      parts.push(cyl(0.022, 0.026, 0.07, 0, 0.0, -0.13, lam(0x2a2c2e), -0.5));
      // The pouring spout.
      const spout = cyl(0.014, 0.02, 0.2, 0, 0.11, -0.17, lam(0x2a2c2e), -0.45);
      parts.push(spout);
      for (const z of [-0.08, 0.08]) parts.push(box(0.154, 0.3, 0.01, 0, -0.24, z, lam(0x49522c)));
      // The pressed X in each side, and the seam round her middle.
      for (const sx of [-1, 1]) for (const a of [0.78, -0.78]) parts.push(part(new THREE.BoxGeometry(0.006, 0.4, 0.018).rotateX(a).translate(sx * 0.077, -0.24, 0), 0x49522c));
      parts.push(box(0.158, 0.012, 0.324, 0, -0.04, 0, lam(0x49522c)));
      break;
    }
    case 'water': {
      const m = lam(0x6e8a96);
      parts.push(cyl(0.11, 0.12, 0.26, 0, -0.17, 0, m), box(0.02, 0.025, 0.14, 0, 0, 0, lam(0x2a2c2e)));
      parts.push(cyl(0.012, 0.022, 0.26, 0, 0.03, -0.14, m, -0.9));
      break;
    }
    case 'drainPan': {
      // A wide, shallow round pan of black plastic, a spout moulded into its rim to pour it out; the
      // old oil in it (`setPan`) a black disc that rises with what it holds. Held by its rim.
      const m = lam(0x1e2022);
      parts.push(cyl(0.26, 0.22, 0.012, 0, -0.07, 0, m));
      for (let k = 0; k < 16; k++) {
        const a = (k / 16) * Math.PI * 2;
        parts.push(box(0.1, 0.075, 0.012, 0, -0.035, 0.245, m).rotateY(a));
      }
      parts.push(box(0.06, 0.02, 0.06, 0, -0.005, -0.27, m));
      moving('oil', [cyl(0.235, 0.235, 0.004, 0, 0, 0, lam(0x15100a))], v3(0, -0.062, 0)).visible = false;
      break;
    }
    case 'charger': {
      // A battery charger (GE2): a grey steel case with a carrying handle on top, its ammeter on the
      // front, and its two clamp leads coiled on its side; its mains lead to the generator (drawn when plugged in).
      parts.push(box(0.3, 0.2, 0.18, 0, -0.14, 0, lam(0x6a7078)), box(0.2, 0.02, 0.03, 0, 0, 0, lam(0x1c1e20)));
      for (const s of [-1, 1]) parts.push(box(0.02, 0.05, 0.03, s * 0.1, -0.025, 0, lam(0x1c1e20)));
      parts.push(cyl(0.035, 0.035, 0.01, 0, -0.11, -0.092, lam(0xe8e2d0), Math.PI / 2), box(0.004, 0.03, 0.002, 0.008, -0.1, -0.098, lam(0x1a1a1a)));
      for (const [x, c] of [[0.11, 0xc8301f], [-0.11, 0x18191a]] as const) parts.push(box(0.035, 0.02, 0.02, x, -0.22, -0.09, lam(c)));
      break;
    }
    case 'lamp': {
      // A work lamp on a tripod (GE2): a flood head (its glass, `lens`, lights when it has power: `setLampLit`)
      // on a pole, tilted down a little, on three splayed legs. Held by the top of its pole.
      parts.push(box(0.24, 0.18, 0.1, 0, -0.02, 0, lam(0xd8a21c)), box(0.26, 0.02, 0.12, 0, 0.08, 0, lam(0x2a2c2e)));
      parts.push(cyl(0.012, 0.012, 1.25, 0, -0.7, 0.06, lam(0x2a2c2e)));
      for (let k = 0; k < 3; k++) {
        const a = (k / 3) * Math.PI * 2;
        parts.push(bar(v3(0, -1.0, 0.06), v3(Math.sin(a) * 0.36, -1.35, 0.06 + Math.cos(a) * 0.36), 0.009, 0.009, 0x2a2c2e, 5));
      }
      const lens = new THREE.Mesh(new THREE.PlaneGeometry(0.2, 0.14).rotateY(Math.PI).translate(0, -0.02, -0.051), new THREE.MeshBasicMaterial({ color: 0x3a3a34 }));
      lens.name = 'lens';
      lens.userData.noInk = true;
      g.add(lens);
      break;
    }
    case 'jetsuit': {
      // The jet suit (docs/JET_SUIT_PLAN.md), standing on its turbines with its arm pods before it; carried by the top of its tank.
      parts.push(...suitPackParts());
      break;
    }
    case 'oilFilter': {
      // A spin-on oil filter: a blue steel can, its threaded base plate and rubber ring at the top.
      parts.push(cyl(0.048, 0.048, 0.11, 0, 0, 0, lam(0x2e5b9a)), cyl(0.046, 0.046, 0.008, 0, 0.058, 0, lam(0x9a9c98)), cyl(0.04, 0.04, 0.006, 0, 0.064, 0, lam(0x1a1a1a)));
      parts.push(cyl(0.049, 0.049, 0.03, 0, -0.02, 0, lam(0xe8e2d0)));
      break;
    }
    case 'engineOil': {
      const m = lam(0x2c5a3a);
      parts.push(cyl(0.07, 0.07, 0.2, 0, -0.13, 0, m), cyl(0.02, 0.07, 0.05, 0, -0.005, 0, m), box(0.02, 0.02, 0.1, 0, 0.0, 0.03, lam(0x2a2c2e)));
      parts.push(cyl(0.008, 0.014, 0.18, 0, 0.08, -0.07, lam(0xa8873a), -0.75));
      break;
    }
  }
  g.add(new THREE.Mesh(mergeParts(parts), material()));
  g.name = `item:${kind}`;
  return g;
}

/** Where a thing's handle sits above the bench top when it stands there. */
const STAND: Record<ItemKind, number> = { charger: 0.24, lamp: 1.35, drainPan: 0.075, oilFilter: 0.06, lance: 0.03, link: 0.03, multimeter: 0.02, spanner: 0.01, oilcan: 0.06, pump: 0.03, screwdriver: 0.02, gauge: 0.03, tester: 0.02, tyreGauge: 0.02, booster: 0.24, batteries: 0.24, jerry: 0.44, water: 0.3, engineOil: 0.23, spray: 0.09, jack: 0.12, brush: 0.03, primer: 0.09, paint: 0.09, grinder: 0.05, welder: 0.04, hammer: 0.03, patchKit: 0.05, kitStarter: 0.06, kitCarb: 0.06, kitDistributor: 0.06, kitRadiator: 0.08, kitEngine: 0.15, jetsuit: 0.49 };

/** A lead as drawn: where it starts and ends (world), its colour, and what is on its end. */
export interface Lead {
  from: THREE.Vector3;
  to: THREE.Vector3;
  color: number;
  end: 'probe' | 'clamp' | 'chuck' | 'hose';
}
const LEAD_SEGS = 10;
const MAX_LEADS = 5;
const MAX_DROPS = 40;
const UP = new THREE.Vector3(0, 1, 0);

/** The floor a truck of this kind carries the repair gear on when her lockers are full: her `stores`, else her load floor (behind her lockers); null: none. */
export function storeFloor(spec: string): { x: number; z: number[]; y: number } | null {
  const T = SPECS[spec];
  const F = T?.stores ?? T?.loadFloor ?? null;
  if (!F) return null;
  // (Not where a locker stands on it: from behind the last that does.)
  const behind = Math.max(F.z[0], ...(T.lockers ?? []).filter((l) => Math.abs(l.box[2] - F.y) < 0.05).map((l) => l.box[5] + 0.05));
  return behind < F.z[1] - 0.3 ? { ...F, z: [behind, F.z[1]] } : F;
}

/**
 * STOWAGE (change set 270; the owner: "you should be able to place them in a vehicle and take them out
 * easily. And some of them at the moment they place intersecting with geometry in the vehicles").
 * Until now each locker had places a fixed 0.32 m apart whatever stood in them, and a thing always
 * stood the same way round: a jerry can stood out of the Ranger's chest's lid, the batteries through
 * its back, a jack through the next thing along. Now a truck's HOLDS (each of her lockers, then her
 * store floor: `holdsOf`) are cut into cells `CONFIG.inventory.stow.cell` m a side, and a thing takes
 * the cells its own drawn box takes (`stowBox`), stood the way that suits the hold (its long side
 * along the hold's), or laid down if it is too tall to stand (the work lamp). It goes only where
 * it is clear of the hold's walls and lid, of what is in it already and, on her floor, of the parts
 * she carries (sim/cargo.ts). A thing too big for any of her holds does not go on her.
 *
 * Its place on her is `ItemState.slot`: a hold, a way round and a cell (`slotCode`), chosen by the
 * hands where it was put (`roomNear`, `freeSlotIn`, `roomOn`); a thing with none (her own kit from the
 * start) takes the first that fits, the biggest first (`takenOn`). Worked out from the
 * world alone, so every player sees the same.
 */
export interface Hold {
  x0: number;
  x1: number;
  y0: number;
  y1: number;
  z0: number;
  z1: number;
  /** Which of her lockers (-1: her floor). */
  locker: number;
  nx: number;
  nz: number;
}
const holdCache = new Map<string, Hold[]>();
/** A kind's holds: her lockers in order, then her store floor (if she has one). */
export function holdsOf(spec: string): Hold[] {
  let out = holdCache.get(spec);
  if (out) return out;
  const C = CONFIG.inventory.stow;
  const mk = (x0: number, x1: number, y0: number, y1: number, z0: number, z1: number, locker: number): Hold => ({ x0, x1, y0, y1, z0, z1, locker, nx: Math.max(0, Math.floor((x1 - x0) / C.cell + 1e-6)), nz: Math.max(0, Math.floor((z1 - z0) / C.cell + 1e-6)) });
  out = (SPECS[spec]?.lockers ?? []).map((l, k) => mk(l.box[0], l.box[1], l.box[2], l.box[3], l.box[4], l.box[5], k));
  const F = storeFloor(spec);
  if (F) out.push(mk(-F.x, F.x, F.y, F.y + (C.headroom[spec] ?? C.headroom.default), F.z[0], F.z[1], -1));
  holdCache.set(spec, out);
  return out;
}

/** A place on her as one number: hold `h`, way round `o` (bit 0: turned a quarter; bit 1: laid down), cell (`i` across, `j` along). */
const slotCode = (h: number, o: number, i: number, j: number): number => ((h * 4 + o) * 512 + i) * 512 + j;
function slotParts(slot: number): { h: number; o: number; i: number; j: number } {
  const j = slot % 512;
  const i = Math.floor(slot / 512) % 512;
  const ho = Math.floor(slot / 262144);
  return { h: Math.floor(ho / 4), o: ho % 4, i, j };
}

const boxCache = new Map<string, THREE.Box3>();
/** A thing's drawn box, turned the `o` way (in its own frame, its handle at the origin). */
export function stowBox(kind: ItemKind, o: number): THREE.Box3 {
  const key = `${kind}|${o}`;
  let b = boxCache.get(key);
  if (b) return b;
  const m = model(kind);
  // (Turned a quarter about the upright; laid down: on its side, about its length.)
  m.rotation.set(0, o & 1 ? Math.PI / 2 : 0, o & 2 ? Math.PI / 2 : 0, 'YXZ');
  m.updateMatrixWorld(true);
  b = new THREE.Box3().setFromObject(m);
  boxCache.set(key, b);
  return b;
}

/** The cells a thing takes the `o` way round (across, along), and whether it stands in the hold's height. */
function cellsOf(kind: ItemKind, o: number, hold: Hold): { w: number; d: number; fits: boolean } {
  const C = CONFIG.inventory.stow;
  const b = stowBox(kind, o);
  return { w: Math.ceil((b.max.x - b.min.x + 2 * C.gap) / C.cell - 1e-6), d: Math.ceil((b.max.z - b.min.z + 2 * C.gap) / C.cell - 1e-6), fits: b.max.y - b.min.y <= hold.y1 - hold.y0 + 0.005 };
}

/** The ways round to try a thing in a hold: standing, its long side along the hold's first; laid down only if it will not stand. */
function waysIn(kind: ItemKind, hold: Hold): number[] {
  const a = stowBox(kind, 0);
  const longX = a.max.x - a.min.x >= a.max.z - a.min.z;
  const holdX = hold.x1 - hold.x0 >= hold.z1 - hold.z0;
  const first = longX === holdX ? 0 : 1;
  return [first, 1 - first, 2 + first, 3 - first];
}

/** Where a thing stands at a place on her (design frame), how it is turned, and in which locker; null if the place is not one of hers. */
export function stowPose(spec: string, kind: ItemKind, slot: number): { at: [number, number, number]; yaw: number; lie: boolean; locker: number } | null {
  if (!(slot >= 0)) return null;
  const { h, o, i, j } = slotParts(slot);
  const hold = holdsOf(spec)[h];
  if (!hold) return null;
  const C = CONFIG.inventory.stow;
  const b = stowBox(kind, o);
  return { at: [hold.x0 + i * C.cell + C.gap - b.min.x, hold.y0 - b.min.y, hold.z0 + j * C.cell + C.gap - b.min.z], yaw: o & 1 ? Math.PI / 2 : 0, lie: !!(o & 2), locker: hold.locker };
}

/** Where on a truck one of her things stands at a place (design frame); null where that is no place of hers. */
export function stowSpot(spec: string, kind: ItemKind, slot = 0): [number, number, number] | null {
  return stowPose(spec, kind, slot)?.at ?? null;
}

/** The locker a place on her is in (-1: on her floor, or no place). */
export function lockerOf(spec: string, slot: number): number {
  return stowPose(spec, 'booster', slot)?.locker ?? -1;
}

/** What is taken in one truck's holds: a grid of cells per hold. */
interface Taken {
  hash: number;
  spec: string;
  grids: Uint8Array[];
  /** Each of her things' place (-1: no room for it). */
  slots: Map<string, number>;
}
const takenCache = new Map<string, Taken>();

/** A number for a string (the same on every machine), with no new objects. */
function strHash(h: number, str: string): number {
  for (let k = 0; k < str.length; k++) h = Math.imul(h ^ str.charCodeAt(k), 16777619);
  return h;
}

function canGo(hold: Hold, grid: Uint8Array, kind: ItemKind, o: number, i: number, j: number): boolean {
  const c = cellsOf(kind, o, hold);
  if (!c.fits || i < 0 || j < 0 || i + c.w > hold.nx || j + c.d > hold.nz) return false;
  for (let a = i; a < i + c.w; a++) for (let b = j; b < j + c.d; b++) if (grid[b * hold.nx + a]) return false;
  return true;
}
function mark(hold: Hold, grid: Uint8Array, kind: ItemKind, o: number, i: number, j: number): void {
  const c = cellsOf(kind, o, hold);
  for (let a = i; a < i + c.w; a++) for (let b = j; b < j + c.d; b++) grid[b * hold.nx + a] = 1;
}
/** The first place in hold `h` (or any, lockers first, `h` -1) a thing goes, the cells as they are; -1: none. */
function firstFit(spec: string, grids: Uint8Array[], kind: ItemKind, only: number): number {
  const holds = holdsOf(spec);
  for (let h = 0; h < holds.length; h++) {
    if (only >= 0 && h !== only) continue;
    const hold = holds[h];
    for (const o of waysIn(kind, hold)) {
      if (!cellsOf(kind, o, hold).fits) continue;
      for (let j = 0; j < hold.nz; j++) for (let i = 0; i < hold.nx; i++) if (canGo(hold, grids[h], kind, o, i, j)) return slotCode(h, o, i, j);
    }
  }
  return -1;
}

/**
 * Every thing stowed on a truck, laid out in her holds (kept until anything of hers changes): those
 * put in a place of their own first (in the order of their ids), then the rest in the first places
 * that fit them. `skip`: one thing left out (the one being put in again).
 */
function takenOn(state: { items: Record<string, ItemState>; parts?: Record<string, { where: string; on: string | null; at: number[]; yaw: number }> }, truck: string, spec: string): Taken {
  let hash = strHash(2166136261, spec);
  // (Her lockers whose body is off her take nothing: change set 300.)
  const gone = (state as { trucks?: Record<string, { gone?: string[] }> }).trucks?.[truck]?.gone;
  const lockers = SPECS[spec]?.lockers ?? [];
  const off = lockers.map((L) => !!L.place && !!gone?.includes(L.place));
  for (let k = 0; k < off.length; k++) if (off[k]) hash = strHash(hash, `off${k}`);
  for (const id in state.items) {
    const it = state.items[id];
    if (it.place !== 'stowed' || it.stow !== truck) continue;
    hash = strHash(Math.imul(strHash(hash, id) ^ (it.slot ?? -7), 16777619), it.kind);
  }
  const parts = state.parts ?? {};
  for (const id in parts) {
    const o = parts[id];
    if (o.where !== 'carried' || o.on !== truck) continue;
    hash = Math.imul(strHash(hash, id) ^ Math.round(o.at[0] * 100) ^ (Math.round(o.at[1] * 100) << 12) ^ (Math.round(o.yaw * 100) << 22), 16777619);
  }
  const was = takenCache.get(truck);
  if (was && was.hash === hash && was.spec === spec) return was;
  const holds = holdsOf(spec);
  const grids = holds.map((h) => new Uint8Array(h.nx * h.nz).fill(h.locker >= 0 && off[h.locker] ? 1 : 0));
  // (The parts she carries on her floor are in the way: their footprints, sim/cargo.ts.)
  const fh = holds.findIndex((h) => h.locker < 0);
  if (fh >= 0) {
    const hold = holds[fh];
    const C = CONFIG.inventory.stow;
    for (const o of floorParts(state, truck)) {
      const i0 = Math.max(0, Math.floor((o.x0 - hold.x0) / C.cell));
      const i1 = Math.min(hold.nx - 1, Math.floor((o.x1 - hold.x0) / C.cell));
      const j0 = Math.max(0, Math.floor((o.z0 - hold.z0) / C.cell));
      const j1 = Math.min(hold.nz - 1, Math.floor((o.z1 - hold.z0) / C.cell));
      for (let a = i0; a <= i1; a++) for (let b = j0; b <= j1; b++) grids[fh][b * hold.nx + a] = 1;
    }
  }
  const mine = Object.values(state.items)
    .filter((it) => it.place === 'stowed' && it.stow === truck)
    .sort((a, b) => (a.id < b.id ? -1 : a.id > b.id ? 1 : 0));
  const slots = new Map<string, number>();
  const later: ItemState[] = [];
  for (const it of mine) {
    const p = it.slot != null && it.slot >= 0 ? slotParts(it.slot) : null;
    if (p && holds[p.h] && canGo(holds[p.h], grids[p.h], it.kind, p.o, p.i, p.j)) {
      mark(holds[p.h], grids[p.h], it.kind, p.o, p.i, p.j);
      slots.set(it.id, it.slot!);
    } else later.push(it);
  }
  // (The biggest first, so the small ones fill round them.)
  const area = (k: ItemKind) => {
    const b = stowBox(k, 0);
    return (b.max.x - b.min.x) * (b.max.z - b.min.z);
  };
  later.sort((a, b) => area(b.kind) - area(a.kind) || (a.id < b.id ? -1 : 1));
  for (const it of later) {
    // (The jet suit rides on her floor or bed, not in a locker: it would fill one. docs/JET_SUIT_PLAN.md.)
    const floorFirst = it.kind === 'jetsuit' && fh >= 0 ? firstFit(spec, grids, it.kind, fh) : -1;
    const slot = floorFirst >= 0 ? floorFirst : firstFit(spec, grids, it.kind, -1);
    slots.set(it.id, slot);
    if (slot >= 0) {
      const p = slotParts(slot);
      mark(holds[p.h], grids[p.h], it.kind, p.o, p.i, p.j);
    }
  }
  const out = { hash, spec, grids, slots };
  takenCache.set(truck, out);
  return out;
}

/** The parts lying on a truck's floor as rectangles (design frame): their footprints as they lie (sim/cargo.ts). */
function floorParts(state: { parts?: unknown }, truck: string): Room[] {
  if (!state.parts) return [];
  const out: Room[] = [];
  for (const o of cargoOn(state as WorldState, truck)) {
    const r = footprint(o.kind, o.place, o.at[0], o.at[1], o.yaw);
    if (r) out.push(r);
  }
  return out;
}

/** Which place on her a thing stowed on a truck has (-1: there is no room for it on her). */
export function stowSlot(state: { items: Record<string, ItemState>; trucks?: Record<string, { spec: string }> }, it: ItemState): number {
  if (!it.stow) return -1;
  // (A test's world of things alone, with no trucks: she is taken as a Ranger.)
  return takenOn(state, it.stow, state.trucks?.[it.stow]?.spec ?? 'ranger').slots.get(it.id) ?? -1;
}

/** The first place in locker `locker` of a truck a thing of this kind goes, clear of what is there (-1: no room in it). */
export function freeSlotIn(state: { items: Record<string, ItemState> }, truck: string, spec: string, locker: number, kind: ItemKind = 'jerry'): number {
  const h = holdsOf(spec).findIndex((x) => x.locker === locker && locker >= 0);
  if (h < 0) return -1;
  return firstFit(spec, takenOn(state, truck, spec).grids, kind, h);
}

/** The first place anywhere on a truck a thing of this kind goes: her lockers first, then her floor (-1: no room on her). */
export function roomOn(state: { items: Record<string, ItemState> }, truck: string, spec: string, kind: ItemKind): number {
  return firstFit(spec, takenOn(state, truck, spec).grids, kind, -1);
}

/**
 * The place on a truck nearest a point of hers (design frame: where a hand let the thing go, or the
 * look met her) that a thing of this kind goes, within `near` m of it, in locker `locker` (-2: any of
 * her holds); else her first place anywhere (`roomOn`); -1: no room on her. So a thing goes where it
 * was put, not only into the next gap.
 */
let lastNear = { hash: 0, key: '', slot: -1 };
export function roomNear(state: { items: Record<string, ItemState> }, truck: string, spec: string, kind: ItemKind, x: number, y: number, z: number, locker = -2, near = 0.6): number {
  const T = takenOn(state, truck, spec);
  const C = CONFIG.inventory.stow;
  const key = `${truck}|${kind}|${locker}|${Math.round(x / C.cell)}|${Math.round(y / C.cell)}|${Math.round(z / C.cell)}`;
  if (lastNear.hash === T.hash && lastNear.key === key) return lastNear.slot;
  const holds = holdsOf(spec);
  let best = -1;
  let bestD = Infinity;
  for (let h = 0; h < holds.length; h++) {
    const hold = holds[h];
    if (locker !== -2 && hold.locker !== locker) continue;
    // (Only a hold the point is by: within `near` of its box.)
    const dy = y < hold.y0 ? hold.y0 - y : y > hold.y1 ? y - hold.y1 : 0;
    if (dy > near) continue;
    for (const o of waysIn(kind, hold)) {
      const c = cellsOf(kind, o, hold);
      if (!c.fits) continue;
      const i0 = Math.max(0, Math.floor((x - hold.x0 - near) / C.cell) - c.w);
      const i1 = Math.min(hold.nx - c.w, Math.ceil((x - hold.x0 + near) / C.cell));
      const j0 = Math.max(0, Math.floor((z - hold.z0 - near) / C.cell) - c.d);
      const j1 = Math.min(hold.nz - c.d, Math.ceil((z - hold.z0 + near) / C.cell));
      for (let j = j0; j <= j1; j++)
        for (let i = i0; i <= i1; i++) {
          // (Its middle against the point.)
          const mx = hold.x0 + (i + c.w / 2) * C.cell - x;
          const mz = hold.z0 + (j + c.d / 2) * C.cell - z;
          const d = mx * mx + mz * mz + dy * dy;
          if (d >= bestD || d > near * near || !canGo(hold, T.grids[h], kind, o, i, j)) continue;
          best = slotCode(h, o, i, j);
          bestD = d;
        }
    }
  }
  if (best < 0) best = locker >= 0 ? freeSlotIn(state, truck, spec, locker, kind) : roomOn(state, truck, spec, kind);
  lastNear = { hash: T.hash, key, slot: best };
  return best;
}

/** Every place in a truck's lockers is too full for a thing of this kind (true too for a truck with no lockers). */
export function lockersFull(state: { items: Record<string, ItemState> }, truck: string, spec: string, kind: ItemKind = 'jerry'): boolean {
  const n = SPECS[spec]?.lockers?.length ?? 0;
  for (let k = 0; k < n; k++) if (freeSlotIn(state, truck, spec, k, kind) >= 0) return false;
  return true;
}

/**
 * A thing's shape as plain geometry in its own frame (what `model` draws, its moving parts as
 * they stand), with its colours, ready to be merged into a static mesh: the barn's shelves show
 * what you take off them (owner, 21 Nov 2026). Its lowest point is `bottom` (m), to stand it on a shelf.
 */
/** A thing's model, as drawn in the world (for its picture in the inventory: App.itemIcon). */
export function itemModel(kind: ItemKind): THREE.Group {
  return model(kind);
}

export function itemShape(kind: ItemKind): { geos: THREE.BufferGeometry[]; bottom: number } {
  const g = model(kind);
  g.updateMatrixWorld(true);
  const geos: THREE.BufferGeometry[] = [];
  let bottom = Infinity;
  g.traverse((o) => {
    const m = o as THREE.Mesh;
    if (!m.isMesh || !m.geometry.attributes.color) return;
    const geo = m.geometry.clone().applyMatrix4(m.matrixWorld);
    geo.deleteAttribute('normal');
    geo.deleteAttribute('paintUv');
    geo.computeBoundingBox();
    bottom = Math.min(bottom, geo.boundingBox!.min.y);
    geos.push(geo.index ? geo.toNonIndexed() : geo);
  });
  return { geos, bottom: Number.isFinite(bottom) ? bottom : 0 };
}

export class ItemsView {
  readonly group = new THREE.Group();
  /** Each thing's model, by its id (the shed's and the backpack's are named by their kind; a truck's own, `<kind>@<truck>`, are made when first seen). */
  readonly models = {} as Record<string, THREE.Group>;
  /** Where each bench thing stands (world). */
  readonly homes = {} as Record<ItemKind, THREE.Vector3>;
  private readonly benchYaw: number;
  /** Leads (the meter's, the booster's, the pump's hose): sagging round cable, segment by segment, and what is on their ends. */
  private readonly cable: THREE.InstancedMesh;
  private readonly ends: Record<Exclude<Lead['end'], 'hose'>, THREE.InstancedMesh>;
  /** The poured stream. */
  private readonly stream: THREE.Mesh;
  /** Drops of oil in the air (a squirt, a drip): one instanced shape. */
  private readonly drops: THREE.InstancedMesh;
  private readonly drop: { p: THREE.Vector3; v: THREE.Vector3; life: number }[] = [];
  private readonly m = new THREE.Matrix4();
  private readonly q = new THREE.Quaternion();
  private readonly s = new THREE.Vector3();

  constructor() {
    const B = REGION.bench;
    this.benchYaw = B.yaw;
    const y0 = groundHeight(B.x, B.z);
    // The bench: a plank top on four legs with a shelf rail.
    const wood = 0x7a6648;
    const dark = 0x5a4a34;
    const top = 0.86;
    const planks = [box(1.9, 0.05, 0.7, 0, top - 0.025, 0, wood), box(1.76, 0.04, 0.04, 0, 0.3, 0.29, dark), box(1.76, 0.04, 0.04, 0, 0.3, -0.29, dark)];
    for (const sx of [-1, 1]) for (const sz of [-1, 1]) planks.push(box(0.07, top - 0.05, 0.07, sx * 0.88, (top - 0.05) / 2, sz * 0.29, dark));
    const bench = new THREE.Mesh(mergeParts(planks), material());
    bench.position.set(B.x, y0, B.z);
    bench.rotation.y = B.yaw;
    bench.name = 'workbench';
    this.group.add(bench);
    // The parts washer (run 3, S3; sim/rebuild.ts `washerAt`): a steel tank on four legs, its
    // lid propped open, the solvent inside, the brush on its hose.
    {
      const [wx, wy, wz] = washerAt();
      const steel = 0x5a6a5a;
      const w = [box(0.8, 0.32, 0.5, 0, -0.16, 0, steel), box(0.74, 0.02, 0.44, 0, -0.04, 0, 0x2a3a3a)];
      for (const sx of [-1, 1]) for (const sz of [-1, 1]) w.push(box(0.05, 0.6, 0.05, sx * 0.36, -0.62, sz * 0.22, 0x3a3c3a));
      w.push(box(0.8, 0.02, 0.5, 0, 0.18, -0.3, steel).rotateX(-1.1), box(0.03, 0.03, 0.25, 0.25, 0.03, 0, 0x8a5a32), cyl(0.012, 0.012, 0.35, 0.3, 0.12, -0.15, 0x222222));
      const washer = new THREE.Mesh(mergeParts(w), material());
      washer.position.set(wx, wy, wz);
      washer.rotation.y = B.yaw;
      washer.name = 'partsWasher';
      this.group.add(washer);
    }
    // (The oil change's things have places of their own, change set 233: the drain pan on the floor
    // in front of the bench, the oil filter at the bench top's right-hand end.)
    // (GE2: the battery charger on the floor under the bench, the work lamp standing at its right-hand end.)
    const OWN: Partial<Record<ItemKind, THREE.Vector3>> = { drainPan: new THREE.Vector3(-0.45, STAND.drainPan + 0.005, -0.7), oilFilter: new THREE.Vector3(0.86, top + STAND.oilFilter, 0.05), charger: new THREE.Vector3(-0.35, STAND.charger + 0.005, 0.05), lamp: new THREE.Vector3(1.3, STAND.lamp + 0.005, 0.1) };
    const laid = BENCH.filter((k) => !OWN[k]);
    for (const kind of BENCH) {
      // (Two rows: the supplies along its front, the workshop's tools (run 3: from the grinder on) along its back.)
      const i = laid.indexOf(kind);
      const tools = laid.indexOf('grinder');
      const row = tools >= 0 && i >= tools ? 1 : 0;
      const n = row ? laid.length - tools : tools >= 0 ? tools : laid.length;
      const k = row ? i - tools : i;
      const local = OWN[kind]?.clone() ?? new THREE.Vector3(-0.78 + (k * 1.56) / Math.max(1, n - 1), top + STAND[kind], row ? 0.2 : -0.1);
      this.homes[kind] = local.applyAxisAngle(new THREE.Vector3(0, 1, 0), B.yaw).add(new THREE.Vector3(B.x, y0, B.z));
    }
    for (const kind of [...BACKPACK, ...BENCH]) {
      this.models[kind] = model(kind);
      this.group.add(this.models[kind]);
    }
    const instanced = (geo: THREE.BufferGeometry, n: number, mat: THREE.Material): THREE.InstancedMesh => {
      const i = new THREE.InstancedMesh(geo, mat, n);
      i.count = 0;
      i.visible = false;
      i.frustumCulled = false;
      i.userData.noInk = true;
      this.group.add(i);
      return i;
    };
    const white = () => new THREE.MeshLambertMaterial({ color: 0xffffff, flatShading: true });
    // (A unit cable: 1 m long up its y, 1 m round; each segment is this, scaled and turned.)
    this.cable = instanced(new THREE.CylinderGeometry(1, 1, 1, 5, 1, true).translate(0, 0.5, 0), MAX_LEADS * LEAD_SEGS, white());
    this.ends = {
      // A probe: an insulated grip and its steel point (the point at the lead's end, the grip back along it).
      probe: instanced(mergeParts([part(new THREE.CylinderGeometry(0.0055, 0.0045, 0.07, 6).translate(0, -0.045, 0), 0xffffff), part(new THREE.CylinderGeometry(0.0008, 0.0016, 0.012, 4).translate(0, -0.005, 0), 0xb0b4b8)]), MAX_LEADS, white()),
      // A crocodile clip: two jaws.
      clamp: instanced(mergeParts([part(new THREE.BoxGeometry(0.02, 0.05, 0.008).translate(0, -0.025, 0.006), 0xffffff), part(new THREE.BoxGeometry(0.02, 0.05, 0.008).translate(0, -0.025, -0.006), 0xffffff)]), MAX_LEADS, white()),
      // The pump's brass chuck on the valve.
      chuck: instanced(part(new THREE.CylinderGeometry(0.009, 0.009, 0.03, 8).translate(0, -0.015, 0), 0xffffff), MAX_LEADS, white()),
    };
    for (const e of Object.values(this.ends)) (e.material as THREE.MeshLambertMaterial).vertexColors = true;
    this.drops = instanced(new THREE.OctahedronGeometry(0.0045, 0), MAX_DROPS, new THREE.MeshLambertMaterial({ color: 0x9a7424 }));
    this.stream = new THREE.Mesh(new THREE.CylinderGeometry(0.008, 0.012, 1, 5).translate(0, -0.5, 0), new THREE.MeshBasicMaterial({ color: 0xb8862a, transparent: true, opacity: 0.8 }));
    this.stream.visible = false;
    this.group.add(this.stream);
  }

  /** A moving part of a thing (its treadle, its needle...), by name; null if it has none. */
  moving(kind: ItemKind, name: string): THREE.Object3D | null {
    return this.models[kind].getObjectByName(name) ?? null;
  }

  /** The jack's ram up this far (m) out of its body: the column stretched from inside the body to the saddle. */
  /**
   * The pale jack (docs/JACK_PLAN.md J2): where the jack in your hand will stand under her, its
   * handle out to the side, before you set it there. Null: none.
   */
  private ghost: THREE.Object3D | null = null;
  showJackGhost(pose: { pos: THREE.Vector3; yaw: number } | null): void {
    if (!pose) {
      if (this.ghost) this.ghost.visible = false;
      return;
    }
    if (!this.ghost) {
      this.ghost = model('jack');
      const pale = new THREE.MeshBasicMaterial({ color: 0xe8e0b0, transparent: true, opacity: 0.4, depthWrite: false });
      this.ghost.traverse((o) => {
        if ((o as THREE.Mesh).isMesh) (o as THREE.Mesh).material = pale;
        o.userData.noInk = true;
        o.userData.noShadow = true;
      });
      this.group.add(this.ghost);
    }
    this.ghost.visible = true;
    this.ghost.position.copy(pose.pos);
    this.ghost.rotation.set(0, pose.yaw, 0);
  }

  /** A work lamp's glass lit (0: dark; 1: full, on a generator giving its full volts). GE2. */
  setLampLit(model: THREE.Object3D, level: number): void {
    const lens = model.getObjectByName('lens') as THREE.Mesh | undefined;
    if (lens) (lens.material as THREE.MeshBasicMaterial).color.setRGB(0.23 + 0.77 * level, 0.23 + 0.72 * level, 0.2 + 0.6 * level);
  }

  setJack(model: THREE.Object3D, up: number): void {
    const r = model.getObjectByName('ram');
    const top = 0.2 + Math.max(0, up);
    if (r) {
      r.position.y = top;
      r.scale.y = top / 0.2;
    }
    const s = model.getObjectByName('saddle');
    if (s) s.position.y = top;
  }

  /** The tyre gauge's needle at this share of the most it reads. */
  setTyreGauge(model: THREE.Object3D, share: number): void {
    const n = model.getObjectByName('needle');
    if (n) n.rotation.y = 2.2 - 4.4 * Math.min(1, Math.max(0, share));
  }

  /** The drain pan's old oil: as much as it holds, of `full` litres (none: hidden). */
  setPan(model: THREE.Object3D, litres: number, full: number): void {
    const o = model.getObjectByName('oil');
    if (!o) return;
    o.visible = litres > 0.05;
    o.position.y = -0.062 + 0.06 * Math.min(1, litres / full);
  }

  /** The compression gauge's needle at this many bar (it holds the highest it has read). */
  setGauge(model: THREE.Object3D, bar: number): void {
    const n = model.getObjectByName('needle');
    if (n) n.rotation.y = COMP.sweep - 2 * COMP.sweep * Math.min(1.02, Math.max(0, bar / COMP.full));
  }

  /** The spark tester's bulb: dark, or lit this bright (0..1) in blue-white (a strong spark) or orange (a weak one). */
  setTester(model: THREE.Object3D, glow: number, strong: boolean): void {
    const b = model.getObjectByName('bulb') as THREE.Mesh | undefined;
    if (!b) return;
    const c = (b.material as THREE.MeshBasicMaterial).color;
    if (glow <= 0.02) c.setHex(0x2a3440);
    else c.setHex(strong ? 0xbfe0ff : 0xff9a3a).multiplyScalar(0.35 + 0.65 * glow);
  }

  /** The meter's needle at this many volts (the toolkit swings it on its spring). */
  setNeedle(volts: number): void {
    const n = this.moving('multimeter', 'needle');
    if (n) n.rotation.y = METER.sweep - 2 * METER.sweep * Math.min(1.04, Math.max(-0.03, volts / METER.full));
  }
  /** The pump: its treadle, 0 up to 1 trodden down; its gauge, 0 flat to 1 the tyre's right pressure. */
  setPump(treadle: number, gauge: number): void {
    const t = this.moving('pump', 'treadle');
    if (t) t.rotation.x = TREADLE.up + (TREADLE.down - TREADLE.up) * treadle;
    const g = this.moving('pump', 'gauge');
    if (g) g.rotation.x = 2.3 - 3.6 * Math.min(1.2, Math.max(-0.02, gauge));
  }
  /**
   * The restoration tools at work (change set 271): the grinder's disc turned to `v` (rad), the
   * hammer swung back by `v` (rad), the brush pushed `v` m along.
   */
  setWork(kind: 'grinder' | 'hammer' | 'brush', v: number): void {
    const p = this.moving(kind, kind === 'grinder' ? 'disc' : kind === 'hammer' ? 'swing' : 'stroke');
    if (!p) return;
    if (kind === 'grinder') p.rotation.y = v;
    else if (kind === 'hammer') p.rotation.x = v;
    else p.position.z = v;
  }
  /** The paint can's colour (null: as it comes, her army olive). */
  setCanColour(c: THREE.Color | null): void {
    const mesh = this.moving('paint', 'tint')?.children[0] as THREE.Mesh | undefined;
    const mat = mesh?.material as THREE.MeshLambertMaterial | undefined;
    if (mat?.color) {
      if (c) mat.color.copy(c);
      else mat.color.set(0x4f5a34);
    }
  }
  /** The oil can's thumb lever, 0 up to 1 pressed. */
  setThumb(pressed: number): void {
    const t = this.moving('oilcan', 'thumb');
    if (t) t.rotation.x = THUMB.up + (THUMB.down - THUMB.up) * pressed;
  }
  /** The meter's probes clipped on its sides (false: they are out on its leads). */
  setProbesStowed(on: boolean): void {
    const p = this.moving('multimeter', 'probes');
    if (p) p.visible = on;
  }

  /**
   * Leads drawn this frame: each hangs between its ends in a sag (deeper the longer and slacker
   * it is) and sways a little; `now` (s) is the clock it sways by. Up to five.
   */
  setLeads(leads: Lead[], now = 0): void {
    const c = new THREE.Color();
    const a = new THREE.Vector3();
    const b = new THREE.Vector3();
    const side = new THREE.Vector3();
    const point = (L: Lead, x: number, out: THREE.Vector3, len: number): THREE.Vector3 => {
      const sag = Math.min(0.3, 0.14 * len) * 4 * x * (1 - x);
      out.lerpVectors(L.from, L.to, x);
      out.y -= sag;
      return out.addScaledVector(side, Math.sin(now * 1.7 + len) * 0.012 * len * 4 * x * (1 - x));
    };
    let n = 0;
    const count = { probe: 0, clamp: 0, chuck: 0, hose: 0 };
    leads.slice(0, MAX_LEADS).forEach((L) => {
      const len = L.from.distanceTo(L.to);
      side.subVectors(L.to, L.from).cross(UP);
      if (side.lengthSq() < 1e-8) side.set(1, 0, 0);
      side.normalize();
      c.setHex(L.color);
      for (let k = 0; k < LEAD_SEGS; k++) {
        point(L, k / LEAD_SEGS, a, len);
        point(L, (k + 1) / LEAD_SEGS, b, len);
        const d = b.clone().sub(a);
        this.q.setFromUnitVectors(UP, d.clone().normalize());
        // (A washer's hose is thicker than a meter's lead.)
        const r = L.end === 'hose' ? 0.008 : 0.0035;
        this.cable.setMatrixAt(n, this.m.compose(a, this.q, this.s.set(r, d.length(), r)));
        this.cable.setColorAt(n, c);
        n++;
      }
      // Its end, along the cable's last stretch (the probe's point, the clip's jaws on the terminal).
      if (L.end === 'hose') return;
      point(L, 0.9, a, len);
      const e = this.ends[L.end];
      const dir = L.to.clone().sub(a).normalize();
      this.q.setFromUnitVectors(UP, dir.negate());
      e.setMatrixAt(count[L.end], this.m.compose(L.to, this.q, this.s.set(1, 1, 1)));
      e.setColorAt(count[L.end], c.setHex(L.end === 'chuck' ? 0xb9973a : L.color));
      count[L.end]++;
    });
    this.cable.count = n;
    this.cable.visible = n > 0;
    this.cable.instanceMatrix.needsUpdate = true;
    if (this.cable.instanceColor) this.cable.instanceColor.needsUpdate = true;
    for (const k of Object.keys(this.ends) as Exclude<Lead['end'], 'hose'>[]) {
      const e = this.ends[k];
      e.count = count[k];
      e.visible = count[k] > 0;
      e.instanceMatrix.needsUpdate = true;
      if (e.instanceColor) e.instanceColor.needsUpdate = true;
    }
  }

  /** A squirt of `n` drops from `from` flung to land at `to` (world), a little scattered. */
  squirt(from: THREE.Vector3, to: THREE.Vector3, n: number, flight: number): void {
    for (let i = 0; i < n; i++) {
      const T = flight * (0.85 + 0.3 * Math.random());
      const v = to.clone().sub(from).divideScalar(T);
      v.y += 0.5 * 9.81 * T;
      v.x += (Math.random() - 0.5) * 0.12;
      v.y += (Math.random() - 0.5) * 0.12;
      v.z += (Math.random() - 0.5) * 0.12;
      this.addDrop(from, v, T + 0.03 * i);
    }
  }
  /** One drop let fall from here (world). */
  drip(at: THREE.Vector3): void {
    this.addDrop(at, new THREE.Vector3(0, 0, 0), 0.4);
  }
  private addDrop(at: THREE.Vector3, v: THREE.Vector3, life: number): void {
    if (this.drop.length >= MAX_DROPS) this.drop.shift();
    this.drop.push({ p: at.clone(), v, life });
  }
  /** Each frame: the drops fly and fall, and are gone when their time is up. */
  stepDrops(dt: number): void {
    for (const d of this.drop) {
      d.v.y -= 9.81 * dt;
      d.p.addScaledVector(d.v, dt);
      d.life -= dt;
    }
    for (let i = this.drop.length - 1; i >= 0; i--) if (this.drop[i].life <= 0) this.drop.splice(i, 1);
    this.drop.forEach((d, i) => this.drops.setMatrixAt(i, this.m.compose(d.p, this.q.identity(), this.s.set(1, 1.6, 1))));
    this.drops.count = this.drop.length;
    this.drops.visible = this.drop.length > 0;
    this.drops.instanceMatrix.needsUpdate = true;
  }

  /**
   * The stream from a pouring can's spout down to the filler (null: nothing pouring). It swells
   * and thins in glugs, by the same beat as the pouring sound (audio/truckAudio.ts).
   */
  setStream(from: THREE.Vector3 | null, to: THREE.Vector3 | null, kind: ItemKind | null, now = 0): void {
    this.stream.visible = !!(from && to);
    if (!from || !to) return;
    this.stream.position.copy(from);
    const glug = 0.6 + 0.4 * Math.sin(now * 19) * Math.sin(now * 7.3);
    const r = 0.55 + 0.6 * glug;
    this.stream.scale.set(r, Math.max(0.02, from.y - to.y), r);
    (this.stream.material as THREE.MeshBasicMaterial).color.setHex(kind === 'water' ? 0x9fc4c8 : kind === 'engineOil' ? 0x3a2a12 : 0xb8862a);
  }

  /** A thing's model (made the first time it is asked for). */
  modelOf(it: ItemState): THREE.Group {
    let m = this.models[it.id];
    if (!m) {
      m = this.models[it.id] = model(it.kind);
      this.group.add(m);
    }
    return m;
  }

  /**
   * Models of things no longer in the world go (owner, 21 Nov 2026, a picture of a jack still in
   * his hand after it went back on the shelves): a thing off the shelves put back, or bought
   * and used up, is deleted from the world, and its model, hung on your camera while you held
   * it, stayed there, drawn in your hand for good.
   */
  /** How far below its handle a thing's lowest point is (m): to stand it on the ground. */
  bottomOf(kind: ItemKind): number {
    return (this.bottoms[kind] ??= itemShape(kind).bottom);
  }
  private readonly bottoms: Partial<Record<ItemKind, number>> = {};

  prune(items: Record<string, ItemState>): void {
    for (const id of Object.keys(this.models)) {
      if (items[id]) continue;
      this.models[id].removeFromParent();
      delete this.models[id];
    }
  }

  /** One of a truck's own things, stowed on her load floor (`design`: her design frame as drawn). */
  placeStowed(it: ItemState, design: THREE.Object3D, spec: string, slot = 0): void {
    const m = this.modelOf(it);
    if (m.parent !== design) design.add(m);
    const p = stowPose(spec, it.kind, slot);
    m.visible = !!p;
    if (!p) return;
    m.position.set(p.at[0], p.at[1], p.at[2]);
    m.rotation.set(0, p.yaw, p.lie ? Math.PI / 2 : 0, 'YXZ');
  }

  /** A bench thing standing at home, or a backpack tool put away (hidden). */
  placeHome(it: ItemState): void {
    const m = this.modelOf(it);
    const home = this.homes[it.kind];
    if (m.parent !== this.group) this.group.add(m);
    m.visible = !!home;
    if (!home) return;
    m.position.copy(home);
    m.rotation.set(0, this.benchYaw + Math.PI / 2, 0);
  }

  /** Every item's state, for the ones no hand or fitting places (toolkit.ts places the rest). */
  syncHomes(state: WorldState): void {
    for (const it of Object.values(state.items)) if (it.place === 'home') this.placeHome(it);
  }
}
