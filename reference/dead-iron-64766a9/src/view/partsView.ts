import { GEN_KIND } from '../sim/generator';
import { generatorParts, smallGeneratorParts } from './generatorModel';
import * as THREE from 'three';
import { SPECS } from '../sim/specs';
import { wheelParts } from './truck/running';
import { worksOf } from './truck/works';
import { CONFIG } from '../config';
import { inStock, lampMounts, placeOf, placesOf, type PartPlace } from '../sim/parts';
import { SHED } from '../sim/terrain';
import { makeLabels, type LabelSpec } from './labels';
import { paintIndex, type PaintControls } from './pixelPaint';
import type { LoosePart, PartLook } from '../sim/world';
import { applyLook, NEW_LOOK } from './partLook';
import { dentScale, flatSign, showWork, workSign } from './workMask';
import { conditionOf } from '../sim/restore';
import { holey, mergeParts, paintedMaterial, part } from './geometry';
import { DENTS, pressDents, type Dent } from './truck/wreckage';
import { bedParts } from './truck/bed';
import { bonnetParts, engineParts, sidePanelParts } from './truck/bonnet';
import { cabParts } from './truck/cab';
import { carrierRearParts } from './truck/carrier';
import { chassisParts } from './truck/chassis';
import { droverEngineParts, droverParts } from './truck/drover';
import { droverCabParts } from './truck/droverCab';
import { scoutEngineParts, scoutParts } from './truck/scout';
import { mirrored } from './truck/shapes';
import { snorkelParts } from './truck/snorkel';
import { workLightParts } from './truck/workLights';
import { surveyorRearParts } from './truck/surveyor';
import { wayfarerEngineParts, wayfarerParts } from './truck/wayfarer';
import { thaneEngineParts, thaneParts } from './truck/thane';
import { sixtyParts } from './truck/sixty';
import { colossusEngineParts, colossusParts } from './truck/colossus';

type G = THREE.BufferGeometry;

/**
 * PARTS OFF THE TRUCKS, drawn (renovation step R2; sim/parts.ts has the rules, app/partHands.ts
 * where each one is). A part's shape is cut from her own drawing: the pieces named for its
 * place (`panel(id, ...)`), or her door, bonnet panel or lid; so a part off a truck is exactly
 * what was on her. Each loose part is a mesh of its own, in the paint of the truck it came off
 * (her body's material: her colour, her rust), with its place's grip as its origin.
 */

/** A kind's drawing as her view puts it together, with her hinged parts (the right-hand ones). Made once for each kind. */
const drawings = new Map<string, { body: G[]; door: G[]; bonnet: G[]; lid: G[] }>();
export function drawingOf(kind: string): { body: G[]; door: G[]; bonnet: G[]; lid: G[] } {
  let d = drawings.get(kind);
  if (!d) {
    d = drawKind(kind);
    drawings.set(kind, d);
  }
  return d;
}
function drawKind(kind: string): { body: G[]; door: G[]; bonnet: G[]; lid: G[] } {
  // (Her snorkel with her body, whatever her kind: an add-on part, view/truck/snorkel.ts.)
  const d = drawBody(kind);
  d.body.push(...snorkelParts(kind));
  // (Her work lamps, where they stand on a part that comes off: they go with it. Change set 269.)
  if (lampMounts(kind).length) d.body.push(...workLightParts(kind));
  return d;
}
function drawBody(kind: string): { body: G[]; door: G[]; bonnet: G[]; lid: G[] } {
  // (The field generator: a machine that is a loose part of its own, view/generatorModel.ts.)
  if (kind === GEN_KIND) return { body: [...generatorParts(), ...smallGeneratorParts()], door: [], bonnet: [], lid: [] };
  if (kind === 'colossus') {
    const p = colossusParts();
    return { body: [...p.body, ...p.glass, ...colossusEngineParts()], door: p.door, bonnet: [], lid: p.lid.parts };
  }
  if (kind === 'sixty') {
    const p = sixtyParts();
    return { body: [...p.body, ...p.glass], door: [], bonnet: [], lid: [] };
  }
  if (kind === 'thane') {
    const p = thaneParts();
    return { body: [...p.body, ...p.glass, ...thaneEngineParts()], door: [], bonnet: [], lid: p.lid.parts };
  }
  if (kind === 'scout' || kind === 'wayfarer') {
    const p = kind === 'scout' ? scoutParts() : wayfarerParts();
    // (Her engine too: the radiator is a part that comes off.)
    return { body: [...p.body, ...p.glass, ...(kind === 'scout' ? scoutEngineParts() : wayfarerEngineParts())], door: p.door, bonnet: [], lid: p.lid.parts };
  }
  if (kind === 'drover') {
    const c = droverCabParts();
    // (Her engine too: her starter is a part that comes off.)
    return { body: [...droverParts(), ...c.body, ...c.fixed, ...c.glass, ...droverEngineParts()], door: c.door, bonnet: [], lid: [] };
  }
  const c = cabParts();
  const rear = kind === 'ranger' ? bedParts() : kind === 'surveyor' ? surveyorRearParts() : kind === 'carrier' ? carrierRearParts() : [];
  return { body: [...chassisParts(), ...bonnetParts(), ...engineParts(), ...c.body, ...c.glass, ...rear], door: c.door, bonnet: sidePanelParts().parts, lid: [] };
}

/**
 * Her SHELL (run 3, S4): the painted metal of her drawing that is no part of its own, her cab,
 * frame, scuttle and the rest that never comes off: what is left of her sheet metal and frame
 * when every part that comes off is taken away. Restored as a part is (sim/restore.ts `SHELL`),
 * and her own look is its look. Design frame. Made once for each kind.
 */
const shells = new Map<string, G[]>();
export function shellPieces(kind: string): G[] {
  let out = shells.get(kind);
  if (!out) {
    const metal = [paintIndex('army')];
    out = drawingOf(kind).body.filter((g) => {
      const name = g.userData.panel as string | undefined;
      if (name && (placeOf(kind, name) || (name === 'rearEnd' && kind !== 'ranger'))) return false;
      const paint = g.getAttribute('paint');
      return !!paint && paint.count > 0 && metal.includes(Math.round(paint.getX(0)));
    });
    shells.set(kind, out);
  }
  return out;
}

/** A road wheel as her running gear draws it (view/truck/running.ts), at its place (her design frame), turned round on her left. */
function wheelPieces(kind: string, p: PartPlace): G[] {
  const T = SPECS[kind];
  return wheelParts(T.wheel.radius, T.wheel.width, worksOf(kind).wheel).map((g) => {
    const c = g.clone();
    if (p.side === 0) c.rotateY(Math.PI);
    return c.translate(p.grip[0], p.grip[1], p.grip[2]);
  });
}

/** The pieces of her drawing that are this place's part (design frame). */
export function piecesOf(kind: string, p: PartPlace): G[] {
  if (p.drawn === 'wheel') return wheelPieces(kind, p);
  const d = drawingOf(kind);
  if (p.drawn === 'body') return d.body.filter((g) => g.userData.panel === p.id).map((g) => g.clone());
  const right = p.drawn === 'door' ? d.door : p.drawn === 'bonnet' ? d.bonnet : d.lid;
  return (p.drawn === 'door' || p.drawn === 'bonnet') && p.side === 0 ? right.map(mirrored) : right.map((g) => g.clone());
}

/** One place's part as one shape, with its grip at the origin (made once for each place). */
const shapes = new Map<PartPlace, G>();
export function partShape(kind: string, place: string): G | null {
  const p = placeOf(kind, place);
  if (!p) return null;
  let g = shapes.get(p);
  if (!g) {
    g = mergeParts(piecesOf(kind, p)).translate(-p.grip[0], -p.grip[1], -p.grip[2]);
    g.computeBoundingBox();
    shapes.set(p, g);
  }
  return g;
}

/**
 * How a part lies on the ground: turned so that its thinnest way is upright (a panel lies
 * flat, not on its edge), and how far its grip then stands above the ground.
 */
const lies = new Map<G, { quat: THREE.Quaternion; lift: number }>();
export function lieOf(g: G): { quat: THREE.Quaternion; lift: number } {
  let l = lies.get(g);
  if (!l) {
    const b = g.boundingBox!;
    const size = b.getSize(new THREE.Vector3());
    const quat = new THREE.Quaternion();
    if (size.x < size.y && size.x <= size.z) quat.setFromAxisAngle(new THREE.Vector3(0, 0, 1), Math.PI / 2);
    else if (size.z < size.y && size.z < size.x) quat.setFromAxisAngle(new THREE.Vector3(1, 0, 0), Math.PI / 2);
    const turned = b.clone().applyMatrix4(new THREE.Matrix4().makeRotationFromQuaternion(quat));
    l = { quat, lift: -turned.min.y + 0.01 };
    lies.set(g, l);
  }
  return l;
}

/** A part in the parts yard's stock: which, where its grip is (world) and how it lies. */
export interface RackSlot {
  kind: string;
  place: string;
  label: string;
  pos: THREE.Vector3;
  quat: THREE.Quaternion;
}

/** The makes of vehicle whose parts the yard stocks, from the trucks in the game (a Surveyor or a Carrier stands on the Ranger's front: hers). */
export function familiesOf(specs: string[]): string[] {
  const fam = new Set(specs.map((k) => (k === 'surveyor' || k === 'carrier' ? 'ranger' : k)));
  return ['ranger', 'scout', 'wayfarer', 'drover'].filter((k) => fam.has(k));
}

export class PartsView {
  readonly group = new THREE.Group();
  private readonly meshes = new Map<string, THREE.Mesh>();
  /** A loose part's drawing by its id (App: what you carry is looked through, app/sight.ts). */
  meshOf(id: string): THREE.Object3D | undefined {
    return this.meshes.get(id);
  }
  /** The pale part that shows where the one in your hands will go on. */
  readonly ghost: THREE.Mesh;
  private ghostFor: G | null = null;
  /** A painted material for a part whose truck is not drawn. */
  private readonly plain = paintedMaterial('height');
  /** A new part's paint: as from the factory, no rust, no fade (the parts yard's, step R4). */
  private readonly fresh = this.lookMaterial(NEW_LOOK);
  /** The paint for each look a loose part has (its age and colour: it keeps them off the truck). */
  private readonly looks = new Map<string, THREE.Material>();
  private lookMaterial(look: PartLook): THREE.Material {
    const key = JSON.stringify(look);
    let m = this.looks?.get(key);
    if (!m) {
      const p = paintedMaterial('height');
      applyLook(p.userData.paint as PaintControls, look);
      m = p;
      this.looks?.set(key, m);
    }
    return m;
  }
  /** The parts yard's stock: one of each part of each make in the game, laid on pallets by the shed (`buildYard`). */
  readonly slots: RackSlot[] = [];
  /** The yard's ground, for putting a new part back: its middle, its two ways (unit) and half its size along each (m). */
  yard: { at: THREE.Vector3; u: THREE.Vector3; v: THREE.Vector3; halfU: number; halfV: number } | null = null;
  private builtFor = '';

  /**
   * `lookOf`: the look of the truck a part came off (her age, colour, rust: sim/parts.ts `ownLook`), or
   * null if she is gone. (Not her own material: that carries her mud and moss, worked out for where
   * things are ON her, and on a part lying loose they fell in the wrong places, browning a wheel
   * all over. Owner, 24 Nov 2026. Change set 243.)
   */
  constructor(private readonly lookOf: (truck: string) => PartLook | null) {
    this.group.name = 'parts';
    // (As the kit's pale plank: see-through, so it is only a hint.)
    const pale = new THREE.MeshBasicMaterial({ color: 0xe8f2d0, transparent: true, opacity: 0.35, depthWrite: false });
    this.ghost = new THREE.Mesh(new THREE.BufferGeometry(), pale);
    this.ghost.visible = false;
    this.ghost.renderOrder = 3;
    this.ghost.userData.noInk = true;
    this.group.add(this.ghost);
  }

  /** The mesh of a loose part (made the first time it is asked for; its shape made again once the dents it carries are known). */
  mesh(o: LoosePart): THREE.Mesh | null {
    let m = this.meshes.get(o.id);
    const dents = o.look?.dents ? DENTS.get(o.look.dents) : undefined;
    if (m && o.look?.dents && dents && !m.userData.dented) {
      m.geometry = this.shapeFor(o, dents);
      m.userData.dented = true;
    }
    if (!m) {
      const shape = partShape(o.kind, o.place);
      if (!shape) return null;
      const g = o.look && (o.look.dents || conditionOf(o.look).holes > 0) ? this.shapeFor(o, dents) : shape;
      const look = o.look ?? (o.from === 'rack' ? null : this.lookOf(o.from));
      m = new THREE.Mesh(g, look ? this.lookMaterial(look) : o.from === 'rack' ? this.fresh : this.plain);
      m.userData.dented = !!dents;
      m.name = `part:${o.id}`;
      this.meshes.set(o.id, m);
      this.group.add(m);
    }
    return m;
  }

  /** An old part's own shape: rusted through where old enough, pressed with the dents it got on the truck it came off (`DENTS`; in her design frame, the shape's origin its grip). */
  private shapeFor(o: LoosePart, dents: Dent[] | undefined): G {
    let g = partShape(o.kind, o.place)!.clone();
    if (o.look && conditionOf(o.look).holes > 0) holey(g);
    const p = placeOf(o.kind, o.place)!;
    // (As deep as they still are: beaten out by the hammer and dolly, run 3 S2.)
    if (dents?.length) g = pressDents(g, dents, new THREE.Matrix4().makeTranslation(-p.grip[0], -p.grip[1], -p.grip[2]), dentScale(o.kind, o.place, o.work, o.look));
    g.computeBoundingBox();
    return g;
  }

  /** Shows the pale part at a place (`at`: where its grip goes, `quat`: her turn), or hides it. */
  showGhost(kind: string | null, place: string | null, at?: THREE.Vector3, quat?: THREE.Quaternion): void {
    const g = kind && place ? partShape(kind, place) : null;
    this.ghost.visible = !!g && !!at;
    if (!g || !at || !quat) return;
    if (this.ghostFor !== g) {
      this.ghost.geometry = g;
      this.ghostFor = g;
    }
    this.ghost.position.copy(at);
    this.ghost.quaternion.copy(quat);
  }

  /**
   * The parts yard (step R4; the owner: "an endless rack in the shed"): for each make of vehicle
   * in the game (`families`, in a fixed order, so every player's yard is laid out the same), one
   * of every part she has, new, each lying flat on a pallet, in rows beside the shed on its side
   * toward the yard, a board with her name at the head of her rows. One mesh: one draw call.
   * Take one and another is there; it never runs out.
   */
  buildYard(families: string[], shed: { x: number; z: number; yaw: number }, toward: { x: number; z: number }, ground: (x: number, z: number) => number, names: Record<string, string>): void {
    const key = `${families.join()}|${shed.x},${shed.z}`;
    if (key === this.builtFor || !families.length) return;
    this.builtFor = key;
    this.slots.length = 0;
    this.group.remove(...this.group.children.filter((c) => c.name === 'partsYard' || c.name === 'partsYardBoards'));
    const Y = CONFIG.parts.yard;
    const f = new THREE.Vector3(-Math.sin(shed.yaw), 0, -Math.cos(shed.yaw));
    const right = new THREE.Vector3(Math.cos(shed.yaw), 0, -Math.sin(shed.yaw));
    // (The side of the shed nearer the yard's middle.)
    const side = (s: number): THREE.Vector3 => new THREE.Vector3(shed.x, 0, shed.z).addScaledVector(right, s * (SHED.width / 2 + Y.gap + Y.width / 2));
    const sign = side(1).distanceTo(new THREE.Vector3(toward.x, 0, toward.z)) < side(-1).distanceTo(new THREE.Vector3(toward.x, 0, toward.z)) ? 1 : -1;
    const u = right.clone().multiplyScalar(sign);
    // (From the line of the shed's open front, the rows going back: away from the track and the trucks.)
    const origin = new THREE.Vector3(shed.x, 0, shed.z).addScaledVector(u, SHED.width / 2 + Y.gap).addScaledVector(f, SHED.depth / 2);
    f.negate();
    const yardYaw = Math.atan2(-u.x, -u.z) + Math.PI / 2;
    const parts: G[] = [];
    const boards: LabelSpec[] = [];
    let row = 0;
    const m = new THREE.Matrix4();
    for (const kind of families) {
      const list = placesOf(kind).filter((p) => inStock(kind, p.id));
      // Biggest first, so the rows fill evenly.
      const sized = list.map((p) => {
        const g = partShape(kind, p.id)!;
        const lie = lieOf(g);
        const box = g.boundingBox!.clone().applyMatrix4(m.makeRotationFromQuaternion(lie.quat));
        const size = box.getSize(new THREE.Vector3());
        // (Its long way along the row.)
        const turn = size.z > size.x ? Math.PI / 2 : 0;
        const q = new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(0, 1, 0), yardYaw + turn).multiply(lie.quat);
        const along = turn ? size.z : size.x;
        const across = turn ? size.x : size.z;
        return { p, g, q, along, across, lift: lie.lift };
      }).sort((a, b) => b.along * b.across - a.along * a.across);
      // Her board at the head of her first row.
      const head = origin.clone().addScaledVector(f, row + 0.4).addScaledVector(u, -0.5);
      boards.push({ text: names[kind] ?? kind, pos: [head.x, ground(head.x, head.z) + 1.25, head.z], rot: [0, Math.atan2(f.x, f.z), 0], w: 1.3, h: 0.3, ink: '#1d211b', board: '#d8cfae' });
      let along = 0;
      let deep = 0;
      for (const s of sized) {
        const w = s.along + Y.space;
        if (along + w > Y.width && along > 0) {
          row += deep + Y.space;
          along = 0;
          deep = 0;
        }
        const centre = origin.clone().addScaledVector(u, along + w / 2).addScaledVector(f, row + (s.across + Y.space) / 2);
        const y = ground(centre.x, centre.z);
        // The pallet, and the part on it: its box's middle over the pallet's.
        const pallet = new THREE.BoxGeometry(s.along + 0.12, Y.pallet, s.across + 0.12).applyMatrix4(m.makeRotationY(yardYaw)).translate(centre.x, y + Y.pallet / 2, centre.z);
        parts.push(part(pallet, 0x8a6a42, 'planks'));
        const mid = s.g.boundingBox!.getCenter(new THREE.Vector3()).applyQuaternion(s.q);
        const pos = new THREE.Vector3(centre.x - mid.x, y + Y.pallet + s.lift, centre.z - mid.z);
        parts.push(s.g.clone().applyMatrix4(m.compose(pos, s.q, new THREE.Vector3(1, 1, 1))));
        this.slots.push({ kind, place: s.p.id, label: s.p.label, pos, quat: s.q.clone() });
        along += w;
        deep = Math.max(deep, s.across);
      }
      row += deep + Y.space + 0.6;
    }
    // (Only what every piece has: a part's shape may also carry the cel look's ink normals by now.)
    const keep = new Set(['position', 'color', 'paint', 'paintUv', 'rustBox']);
    for (const g of parts) for (const name of Object.keys(g.attributes)) if (!keep.has(name)) g.deleteAttribute(name);
    const yard = new THREE.Mesh(mergeParts(parts.map((g) => (g.index ? g.toNonIndexed() : g))), this.fresh);
    yard.name = 'partsYard';
    this.group.add(yard);
    if (typeof document !== 'undefined') {
      const b = makeLabels(boards, { cellW: 256, cellH: 64 });
      b.name = 'partsYardBoards';
      this.group.add(b);
    }
    const mid = origin.clone().addScaledVector(u, Y.width / 2).addScaledVector(f, row / 2);
    this.yard = { at: mid, u, v: f, halfU: Y.width / 2 + 0.8, halfV: row / 2 + 0.8 };
  }

  /** Whether a point (world) is on the parts yard's ground. */
  inYard(p: THREE.Vector3): boolean {
    const Y = this.yard;
    if (!Y) return false;
    const d = p.clone().sub(Y.at);
    return Math.abs(d.dot(Y.u)) < Y.halfU && Math.abs(d.dot(Y.v)) < Y.halfV;
  }

  /** Drops the meshes of parts that are no more (fitted back on a truck). */
  prune(parts: Record<string, LoosePart>): void {
    for (const [id, m] of this.meshes) {
      if (parts[id]) continue;
      this.group.remove(m);
      this.meshes.delete(id);
    }
  }

  private workSigns = new Map<string, string>();
  /** A catalogue part's grime drawn on it (run 3, S3): grimy as it is worn, clean from the parts washer. */
  showGrime(o: LoosePart): void {
    const m = this.meshes.get(o.id);
    if (!m || !o.fit) return;
    const g = Math.round((o.fit.grime ?? o.fit.wear) * 20) / 20;
    if (m.userData.grime === g) return;
    m.userData.grime = g;
    if (!m.userData.ownPaint) {
      const mat = paintedMaterial('height');
      applyLook(mat.userData.paint as PaintControls, o.look ?? NEW_LOOK);
      m.material = mat;
      m.userData.ownPaint = true;
    }
    const paint = (m.material as THREE.Material & { userData: { paint?: PaintControls } }).userData.paint;
    if (paint) paint.dirt.value = g * 0.9;
  }

  /** Whether a loose part has paint of its own (it has been worked on). */
  hasOwnPaint(id: string): boolean {
    return !!this.meshes.get(id)?.userData.ownPaint;
  }
  /**
   * Restoration work drawn on a loose part (run 3; view/workMask.ts): a part being worked has
   * paint of its own (not its look's shared one), its work drawn on it in its own frame (its grip
   * at the origin, so its kind's design frame is the drawn point plus its grip).
   */
  showWorkOn(o: LoosePart, now: number): void {
    const m = this.meshes.get(o.id);
    if (!m) return;
    // Its dents pressed again as they are beaten out (run 3, S2).
    const flat = flatSign(o.work);
    if ((m.userData.flat ?? 0) !== flat) {
      m.userData.flat = flat;
      const dents = o.look?.dents ? DENTS.get(o.look.dents) : undefined;
      if (dents) m.geometry = this.shapeFor(o, dents);
    }
    const holes = o.look ? conditionOf(o.look).holes : 0;
    const sign = `${workSign(o.work, now, holes)}|${JSON.stringify(o.look ?? null)}`;
    if (this.workSigns.get(o.id) === sign) return;
    this.workSigns.set(o.id, sign);
    if (o.work && !m.userData.ownPaint) {
      const mat = paintedMaterial('height');
      applyLook(mat.userData.paint as PaintControls, o.look ?? NEW_LOOK);
      m.material = mat;
      m.userData.ownPaint = true;
    } else if (m.userData.ownPaint) applyLook((m.material as THREE.Material & { userData: { paint: PaintControls } }).userData.paint, o.look ?? NEW_LOOK);
    const paint = (m.material as THREE.Material & { userData: { paint?: PaintControls } }).userData.paint;
    const p = placeOf(o.kind, o.place);
    if (paint && p) showWork(paint, o.kind, o.place, o.work, now, new THREE.Matrix4().makeTranslation(p.grip[0], p.grip[1], p.grip[2]), holes);
  }
}
