import * as THREE from 'three';
import { CONFIG } from '../config';
import type { EntityId } from '../core/ids';
import type { Quat, Vec3 } from '../core/math';
import { designToWorld } from '../sim/vehicle';
import { specOf } from '../sim/specs';
import { groundHeight } from '../sim/terrain';
import type { PlanBoard, PlanLine, WorldState } from '../sim/world';
import { len2 } from '../core/math';
import { mapTexture } from './paperMap';
import { hiddenOnTable, rumourKey, tableRumours } from '../sim/mapTable';
import { measureLine, measureWords, type LineMeasure } from '../sim/routeMeasure';

/**
 * THE PLAN BOARD, SEEN (sim/planBoard.ts has the rules; docs/PLAN_BOARD_PLAN.md PB1; CONFIG.plan).
 *
 * Each board rolled out is a sheet lying where it was put, SET TO THE GROUND (its north is the
 * world's north, -z), with:
 *   - the photo: the site from straight above (`takePhotos`, an orthographic picture of the scene
 *     into the board's own picture, taken once each time the board's `photo` count changes, by
 *     each player's own drawing: nothing of it goes over the wire);
 *   - a grid every `grid` m, north, the scale, and along its foot the VR buttons (one canvas,
 *     drawn again only when the span or the chosen pen changes);
 *   - the lines (one mesh of ribbons, made again only when the board's list of lines is a new one
 *     or the drawer's own line grows), in the world's metres, so they lie over the ground they mean;
 *   - the live marks (one mesh, made again every `marks` s): every truck on the sheet as her
 *     outline with her nose, every player as a dot in their colour.
 *
 * The sheet's own frame: x east, z south, y up, its origin the middle of the photo. The photo is
 * the square |x|, |z| < size / 2; the strip of buttons runs along its south edge, below it.
 */
const P = CONFIG.plan;
const S = P.size;
const M = P.margin;

/** Every button there is along a sheet's foot. */
export const PLAN_BUTTONS = ['pen0', 'pen1', 'pen2', 'pen3', 'undo', 'clear', 'next', 'roll'] as const;
export type PlanButton = (typeof PLAN_BUTTONS)[number];
const BUTTON_LABEL: Record<PlanButton, string> = { pen0: '', pen1: '', pen2: '', pen3: '', undo: 'UNDO', clear: 'CLEAR', next: 'NEXT LINE', roll: 'ROLL UP' };
/**
 * The buttons a sheet has, west to east: a plan board's roll up; the barn's map table picks the
 * line measured instead (nobody rolls it up); your own map rolled out (change set 294) does both.
 */
const BOARD_BUTTONS: readonly PlanButton[] = ['pen0', 'pen1', 'pen2', 'pen3', 'undo', 'clear', 'roll'];
const TABLE_BUTTONS: readonly PlanButton[] = ['pen0', 'pen1', 'pen2', 'pen3', 'undo', 'clear', 'next'];
const MAP_BUTTONS: readonly PlanButton[] = PLAN_BUTTONS;
export const buttonsOf = (b: PlanBoard): readonly PlanButton[] => (!b.table ? BOARD_BUTTONS : !b.owner ? TABLE_BUTTONS : MAP_BUTTONS);
const T = CONFIG.mapTable;
/** How much bigger the barn table's square is than a plan board's sheet: its whole drawing is the sheet's, scaled. */
export const TABLE_SCALE = T.size / S;
/**
 * A sheet's side in metres: a plan board's `plan.size`, the barn's table `mapTable.size`, your map
 * rolled out `plan.map.ground` on its legs or `plan.map.on` on a truck (change set 294).
 */
export const sizeOf = (b: PlanBoard): number => (!b.table ? S : !b.owner ? T.size : b.on ? P.map.on : P.map.ground);
/** What a rig is drawn as: made again if a board turns into another (a board laid as a map, a map moved onto a bonnet). */
const kindOf = (b: PlanBoard): string => (!b.table ? 'board' : !b.owner ? 'table' : b.on ? 'mapOn' : 'mapGround');

/** Which button a point of the sheet (its own x, z) is on, if any. */
export function buttonAt(b: PlanBoard, x: number, z: number): PlanButton | null {
  if (z < S / 2 || z > S / 2 + M || Math.abs(x) > S / 2) return null;
  const list = buttonsOf(b);
  const k = Math.min(list.length - 1, Math.floor(((x + S / 2) / S) * list.length));
  return list[k];
}

/** A point of the sheet (its own x, z) to the ground's (world x, z), and back. */
export function sheetToGround(b: PlanBoard, x: number, z: number): [number, number] {
  return [b.centre[0] + (x / S) * b.span, b.centre[1] + (z / S) * b.span];
}
export function groundToSheet(b: PlanBoard, x: number, z: number): [number, number] {
  return [((x - b.centre[0]) / b.span) * S, ((z - b.centre[1]) / b.span) * S];
}

/** What a ray meets on a board: which board, the point on its sheet, and the ground under that point (or the button). */
export interface PlanHit {
  board: string;
  /** The sheet's own x, z of the point. */
  x: number;
  z: number;
  /** Inside the photo: the ground there (world x, z). */
  ground: [number, number] | null;
  button: PlanButton | null;
  distance: number;
  /** The point in the world, and how high above the sheet's face (m; the VR pen's tip). */
  point: THREE.Vector3;
  above: number;
}

/** The drawer's own line, while it is being drawn (shown at once, before the host has it). */
export interface PendingLine {
  board: string;
  id: string;
  pen: number;
  /** World x, z in metres, in pairs. */
  pts: number[];
}

export type TruckPose = (id: EntityId) => { pos: Vec3; quat: Quat; spec: string } | null;

/**
 * The live marks on a sheet, in its own x, z: every truck on it as her outline from above (her
 * body's rub box: four corners) with a wedge at her nose, and every player where they stand.
 */
export function marksOf(b: PlanBoard, s: WorldState, truckPose: TruckPose): { trucks: { id: string; body: [number, number][]; nose: [number, number][] }[]; players: { id: EntityId; at: [number, number] }[] } {
  const lim = S / 2;
  const inSheet = ([x, z]: [number, number]) => Math.abs(x) < lim && Math.abs(z) < lim;
  const trucks: { id: string; body: [number, number][]; nose: [number, number][] }[] = [];
  for (const t of Object.values(s.trucks)) {
    if (t.carried) continue;
    // (A wreck nobody has found is not shown on the map table: only her rumour is.)
    if (b.table && hiddenOnTable(s, t)) continue;
    const pose = truckPose(t.id) ?? t;
    const R = specOf(t).body.rub;
    const corner = (x: number, z: number): [number, number] => {
      const w = designToWorld(pose, [x, 0, z]);
      return groundToSheet(b, w[0], w[2]);
    };
    const fz = R.ends[0];
    const rz = R.ends[1];
    const body = [corner(-R.half, fz), corner(R.half, fz), corner(R.half, rz), corner(-R.half, rz)];
    if (!body.some(inSheet)) continue;
    trucks.push({ id: t.id, body, nose: [corner(-R.half * 0.6, fz + 0.4), corner(R.half * 0.6, fz + 0.4), corner(0, fz - 0.2)] });
  }
  const players: { id: EntityId; at: [number, number] }[] = [];
  for (const p of Object.values(s.players)) {
    const at = p.pose?.position;
    if (!at) continue;
    const xz = groundToSheet(b, at[0], at[2]);
    if (inSheet(xz)) players.push({ id: p.id, at: xz });
  }
  return { trucks, players };
}

interface BoardRig {
  group: THREE.Group;
  sheet: THREE.Mesh;
  photo: THREE.Mesh;
  frame: THREE.Mesh;
  frameCanvas: HTMLCanvasElement;
  frameTex: THREE.CanvasTexture;
  frameKey: string;
  lines: THREE.Mesh;
  linesKey: unknown;
  pendingLen: number;
  marks: THREE.Mesh;
  sinceMarks: number;
  cursor: THREE.Mesh;
  /** Its trestle legs, standing on the ground (shown when it is not on a truck). */
  legs: THREE.Group;
  target: THREE.WebGLRenderTarget | null;
  taken: number;
  /** The photo as a picture for the desktop's view (made when first asked for, after each photo). */
  image: HTMLCanvasElement | null;
  /** What it was made as (`kindOf`), and its scale (the sheet's side over a plan board's). */
  kind: string;
  scale: number;
  /** The map table's: its measure card (null on a plan board), the rumours as last drawn. */
  table: boolean;
  card: THREE.Mesh | null;
  cardCanvas: HTMLCanvasElement | null;
  cardTex: THREE.CanvasTexture | null;
  rumours: string;
  sinceRumours: number;
  /** A table's chosen line and its measure, each table its own (the barn's, and every player's map out). */
  measured: TableMeasure | null;
  /** The presses of its NEXT LINE seen; which line is chosen (0 the newest); the lines last counted. */
  nextSeen: number;
  pick: number;
  linesSeen: number;
  /** The line waiting to settle before it is measured, and for how long. */
  waiting: PlanLine | null;
  since: number;
  /** Set when the measure changed: the card is drawn again. */
  cardDue: boolean;
}

/** A rig's own measure state, fresh. */
const MEASURE = (): Pick<BoardRig, 'measured' | 'nextSeen' | 'pick' | 'linesSeen' | 'waiting' | 'since' | 'cardDue'> => ({ measured: null, nextSeen: 0, pick: 0, linesSeen: 0, waiting: null, since: 0, cardDue: true });

/** A map table's chosen line and its measure. */
export interface TableMeasure {
  line: PlanLine;
  m: LineMeasure;
}

const PAPER = 0xe9e2cd;
const lineMat = new THREE.MeshBasicMaterial({ vertexColors: true, side: THREE.DoubleSide, polygonOffset: true, polygonOffsetFactor: -4, polygonOffsetUnits: -4, fog: false, toneMapped: false });
const markMat = new THREE.MeshBasicMaterial({ vertexColors: true, side: THREE.DoubleSide, forceSinglePass: true, transparent: true, opacity: 0.85, polygonOffset: true, polygonOffsetFactor: -3, polygonOffsetUnits: -3, depthWrite: false, fog: false, toneMapped: false });
const cursorMat = new THREE.MeshBasicMaterial({ color: 0xffffff, transparent: true, opacity: 0.9, depthTest: false, depthWrite: false, fog: false, toneMapped: false });
const ghostMat = new THREE.MeshBasicMaterial({ color: PAPER, transparent: true, opacity: P.map.ghost, depthWrite: false, forceSinglePass: true, fog: false, toneMapped: false });

export class PlanBoardView {
  readonly group = new THREE.Group();
  private readonly rigs = new Map<string, BoardRig>();
  private readonly cam = new THREE.OrthographicCamera(-1, 1, 1, -1, 1, 1000);
  private readonly ray = new THREE.Raycaster();
  /** The pen this player has chosen (the buttons show it). */
  pen = 0;
  /** Each table's presses of NEXT LINE, by board (the app gives it the pen's: app/planHands.ts `nexts`). */
  nexts: ReadonlyMap<string, number> = new Map();
  /**
   * The pale sheet that shows where your map will lie as you aim it (change set 294): a unit
   * sheet with its strip of buttons, scaled to the map's side; one draw call, while shown.
   */
  private readonly ghost = new THREE.Mesh(new THREE.PlaneGeometry(1, 1 + M / S).rotateX(-Math.PI / 2).translate(0, 0.01, M / S / 2), ghostMat);

  constructor() {
    this.group.name = 'planBoards';
    this.ghost.visible = false;
    this.ghost.renderOrder = 3;
    this.ghost.userData.noInk = true;
    this.ghost.userData.noShadow = true;
    this.ghost.raycast = () => {};
    this.group.add(this.ghost);
  }

  /** The pale sheet where your map will be rolled out (world place and turn, its side in m), or none. */
  showGhost(at: THREE.Vector3 | null, q?: THREE.Quaternion, side: number = P.map.ground): void {
    this.ghost.visible = !!at;
    if (!at) return;
    this.ghost.position.copy(at);
    if (q) this.ghost.quaternion.copy(q);
    this.ghost.scale.setScalar(side);
  }

  /** A table's chosen line, measured (the same as on its card); null if none yet, or not a table. */
  measuredOf(id: string): TableMeasure | null {
    return this.rigs.get(id)?.measured ?? null;
  }

  private drop(r: BoardRig): void {
    this.group.remove(r.group);
    r.target?.dispose();
    r.frameTex.dispose();
    r.cardTex?.dispose();
    for (const m of [r.sheet, r.photo, r.frame, r.lines, r.marks, r.cursor, ...(r.card ? [r.card] : [])]) m.geometry.dispose();
    // (The table's wood is its own geometry; the legs' is shared within a rig.)
    for (const c of r.group.children) if (c.name === 'mapTable') (c as THREE.Mesh).geometry.dispose();
    if (r.legs.children[0]) (r.legs.children[0] as THREE.Mesh).geometry.dispose();
  }

  /** A board's world pose now: on her drawn pose if on a truck. Null: not drawn. */
  private poseOf(b: PlanBoard, truckPose: TruckPose): { pos: THREE.Vector3; quat: THREE.Quaternion } | null {
    if (b.rolled) return null;
    if (!b.on) return { pos: new THREE.Vector3(...b.at), quat: new THREE.Quaternion(...b.q) };
    const t = truckPose(b.on);
    if (!t) return null;
    return { pos: new THREE.Vector3(...designToWorld(t, b.at)), quat: new THREE.Quaternion(...t.quat).multiply(new THREE.Quaternion(...b.q)) };
  }

  update(
    s: WorldState,
    dt: number,
    f: {
      truckPose: TruckPose;
      colour: (id: EntityId) => number;
      me: EntityId;
      pending: PendingLine | null;
      /** Where this player's pen is over a sheet (VR): a small ring there. */
      hover: { board: string; x: number; z: number } | null;
    },
  ): void {
    const plans = s.plans ?? {};
    this.boards = plans;
    for (const [id, r] of this.rigs)
      if (!plans[id]) {
        this.drop(r);
        this.rigs.delete(id);
      }
    for (const b of Object.values(plans)) {
      const pose = this.poseOf(b, f.truckPose);
      let r = this.rigs.get(b.id);
      if (!pose) {
        if (r) r.group.visible = false;
        continue;
      }
      if (r && r.kind !== kindOf(b)) {
        // (Laid again as something else: a board become a map, a map moved from the ground onto a bonnet.)
        this.drop(r);
        this.rigs.delete(b.id);
        r = undefined;
      }
      if (!r) {
        r = this.make(b);
        this.rigs.set(b.id, r);
        this.group.add(r.group);
      }
      r.group.visible = true;
      r.group.position.copy(pose.pos);
      r.group.quaternion.copy(pose.quat);
      const k = r.scale;
      r.group.scale.setScalar(k);
      // (On the ground: its trestle legs reach down to it, in the sheet's units. The barn's table stands on its own.)
      r.legs.visible = !b.on;
      if (!b.on)
        for (const leg of r.legs.children) {
          const foot = groundHeight(pose.pos.x + leg.position.x * k, pose.pos.z + leg.position.z * k);
          leg.scale.y = Math.max(0.05, (pose.pos.y - foot) / k);
        }
      if (r.table) this.updateTable(r, b, s, dt);
      const key = `${b.span}|${this.pen}|${b.owner === f.me}|${b.shot}${r.table ? `|${r.rumours}|${r.measured?.line.id ?? ''}:${r.measured?.line.pts.length ?? 0}` : ''}`;
      if (r.frameKey !== key) {
        r.frameKey = key;
        this.drawFrame(r, b, b.owner === f.me, s);
      }
      const pend = f.pending?.board === b.id ? f.pending : null;
      if (r.linesKey !== b.lines || r.pendingLen !== (pend?.pts.length ?? 0)) {
        r.linesKey = b.lines;
        r.pendingLen = pend?.pts.length ?? 0;
        this.makeLines(r, b, pend);
      }
      r.sinceMarks += dt;
      if (r.sinceMarks >= P.marks) {
        r.sinceMarks = 0;
        this.makeMarks(r, b, s, f);
      }
      const h = f.hover?.board === b.id ? f.hover : null;
      r.cursor.visible = !!h;
      if (h) r.cursor.position.set(h.x, 0.009, h.z);
    }
  }

  private make(b: PlanBoard): BoardRig {
    if (b.table) return this.makeTable(sizeOf(b) / S, !!b.owner, kindOf(b));
    const group = new THREE.Group();
    // The sheet: a thin board under the paper, with a roller at each end (the paper's weight).
    const sheet = new THREE.Mesh(new THREE.BoxGeometry(S + 0.02, 0.004, S + M + 0.02).translate(0, 0.002, M / 2), new THREE.MeshLambertMaterial({ color: PAPER }));
    sheet.name = 'planSheet';
    const roller = new THREE.CylinderGeometry(0.014, 0.014, S + 0.06, 10).rotateZ(Math.PI / 2);
    const rollMat = new THREE.MeshLambertMaterial({ color: 0x5b4a33 });
    const north = new THREE.Mesh(roller, rollMat);
    north.position.set(0, 0.014, -S / 2 - 0.02);
    const south = new THREE.Mesh(roller, rollMat);
    south.position.set(0, 0.014, S / 2 + M + 0.02);
    const photo = new THREE.Mesh(new THREE.PlaneGeometry(S, S).rotateX(-Math.PI / 2).translate(0, 0.005, 0), new THREE.MeshBasicMaterial({ color: PAPER, fog: false }));
    photo.userData.noShadow = true;
    const frameCanvas = document.createElement('canvas');
    frameCanvas.width = 1024;
    frameCanvas.height = Math.round(1024 * (1 + M / S));
    const frameTex = new THREE.CanvasTexture(frameCanvas);
    frameTex.colorSpace = THREE.SRGBColorSpace;
    frameTex.anisotropy = 4;
    const frame = new THREE.Mesh(
      new THREE.PlaneGeometry(S, S + M).rotateX(-Math.PI / 2).translate(0, 0.006, M / 2),
      new THREE.MeshBasicMaterial({ map: frameTex, transparent: true, depthWrite: false, polygonOffset: true, polygonOffsetFactor: -2, polygonOffsetUnits: -2, fog: false, toneMapped: false }),
    );
    const lines = new THREE.Mesh(new THREE.BufferGeometry(), lineMat);
    lines.frustumCulled = false;
    // (Drawn after the photo, and writing its depth: opaque things are drawn nearest first, so a line
    // that wrote no depth was painted over by the photo 3 mm under it. The owner saw no lines in the world.)
    lines.renderOrder = 2;
    const marks = new THREE.Mesh(new THREE.BufferGeometry(), markMat);
    marks.frustumCulled = false;
    const cursor = new THREE.Mesh(new THREE.RingGeometry(0.006, 0.01, 16).rotateX(-Math.PI / 2), cursorMat);
    cursor.renderOrder = 30;
    cursor.visible = false;
    for (const m of [photo, frame, lines, marks, cursor]) {
      m.userData.noInk = true;
      m.userData.noShadow = true;
      m.raycast = () => {};
    }
    // Folding trestle legs, splayed a little: each a unit-high bar scaled to reach the ground.
    const legs = new THREE.Group();
    const legGeo = new THREE.BoxGeometry(0.025, 1, 0.025).translate(0, -0.5, 0);
    for (const [x, z] of [[-S / 2 + 0.04, -S / 2], [S / 2 - 0.04, -S / 2], [-S / 2 + 0.04, S / 2 + M], [S / 2 - 0.04, S / 2 + M]]) {
      const leg = new THREE.Mesh(legGeo, rollMat);
      leg.position.set(x, 0, z);
      legs.add(leg);
    }
    group.add(sheet, north, south, photo, frame, lines, marks, cursor, legs);
    return { group, sheet, photo, frame, frameCanvas, frameTex, frameKey: '', lines, linesKey: null, pendingLen: -1, marks, sinceMarks: 99, cursor, legs, target: null, taken: 0, image: null, kind: 'board', scale: 1, table: false, card: null, cardCanvas: null, cardTex: null, rumours: '', sinceRumours: 99, ...MEASURE() };
  }

  /**
   * The map table (CONFIG.mapTable): drawn in the sheet's own units and scaled up by the group
   * (`TABLE_SCALE`), so everything a plan board does works on it unchanged. Its wooden top and
   * legs are one mesh; the paper map's picture is its photo; the overlay (rumours, the chosen
   * line's marks, the buttons) one picture; and a card standing at its head shows the chosen line
   * measured. Six draw calls in all (a seventh, the pen's ring, while a VR pen is over it).
   * `k`: its scale (its side over a plan board's). `own`: a player's map rolled out (change set 294):
   * a top with no legs of its own, standing on folding trestle legs on the ground, as a plan board does.
   */
  private makeTable(k: number, own: boolean, kind: string): BoardRig {
    const group = new THREE.Group();
    const wood = new THREE.MeshLambertMaterial({ color: 0x6b5236 });
    // (Unseen: what a ray meets, the sheet's face and the strip of buttons, as a plan board's is.)
    const sheet = new THREE.Mesh(new THREE.BoxGeometry(S + 0.02, 0.004, S + M + 0.02).translate(0, 0.002, M / 2), wood);
    sheet.visible = false;
    // The top (4 cm thick, a lip all round) and four legs to the floor, in the sheet's units.
    const lip = 0.04 / k;
    const thick = 0.04 / k;
    const legH = T.height / k;
    const parts: THREE.BufferGeometry[] = [new THREE.BoxGeometry(S + 2 * lip, thick, S + M + 2 * lip).translate(0, -thick / 2 + 0.002, M / 2)];
    const legW = 0.06 / k;
    if (!own) {
      for (const [x, z] of [[-1, -1], [1, -1], [-1, 1], [1, 1]] as const)
        parts.push(new THREE.BoxGeometry(legW, legH, legW).translate(x * (S / 2 - legW), -legH / 2, M / 2 + z * ((S + M) / 2 - legW)));
      // (A rail between each pair of legs, low down.)
      parts.push(new THREE.BoxGeometry(S - legW, legW * 0.6, legW * 0.6).translate(0, -legH * 0.8, -S / 2 + legW));
      parts.push(new THREE.BoxGeometry(S - legW, legW * 0.6, legW * 0.6).translate(0, -legH * 0.8, S / 2 + M - legW));
    }
    const body = new THREE.Mesh(mergeBoxes(parts), wood);
    body.name = 'mapTable';
    const photo = new THREE.Mesh(new THREE.PlaneGeometry(S, S).rotateX(-Math.PI / 2).translate(0, 0.005, 0), new THREE.MeshBasicMaterial({ map: paperOnTable(), fog: false }));
    const frameCanvas = document.createElement('canvas');
    frameCanvas.width = T.pixels;
    frameCanvas.height = Math.round(T.pixels * (1 + M / S));
    const frameTex = new THREE.CanvasTexture(frameCanvas);
    frameTex.colorSpace = THREE.SRGBColorSpace;
    frameTex.anisotropy = 4;
    const frame = new THREE.Mesh(
      new THREE.PlaneGeometry(S, S + M).rotateX(-Math.PI / 2).translate(0, 0.006, M / 2),
      new THREE.MeshBasicMaterial({ map: frameTex, transparent: true, depthWrite: false, polygonOffset: true, polygonOffsetFactor: -2, polygonOffsetUnits: -2, fog: false, toneMapped: false }),
    );
    const lines = new THREE.Mesh(new THREE.BufferGeometry(), lineMat);
    lines.frustumCulled = false;
    lines.renderOrder = 2;
    const marks = new THREE.Mesh(new THREE.BufferGeometry(), markMat);
    marks.frustumCulled = false;
    const cursor = new THREE.Mesh(new THREE.RingGeometry(0.006, 0.01, 16).rotateX(-Math.PI / 2), cursorMat);
    cursor.renderOrder = 30;
    cursor.visible = false;
    // The card at its head: standing on the far (north) edge, leaning back a little, facing whoever stands at its foot.
    const C = T.card;
    const cardCanvas = document.createElement('canvas');
    cardCanvas.width = C.pixels;
    cardCanvas.height = Math.round((C.pixels * C.height) / C.width);
    const cardTex = new THREE.CanvasTexture(cardCanvas);
    cardTex.colorSpace = THREE.SRGBColorSpace;
    cardTex.anisotropy = 4;
    const card = new THREE.Mesh(new THREE.PlaneGeometry(C.width, C.height).translate(0, C.height / 2, 0), new THREE.MeshBasicMaterial({ map: cardTex, fog: false, toneMapped: false }));
    // (As big against the sheet as the barn's is against its table.)
    card.scale.setScalar(1 / TABLE_SCALE);
    card.position.set(0, 0.004, -S / 2 - lip * 0.5);
    card.rotation.x = -0.22;
    card.name = 'mapTableCard';
    for (const m of [body, photo, frame, lines, marks, cursor, card]) {
      m.userData.noInk = true;
      m.userData.noShadow = true;
      if (m !== body) m.raycast = () => {};
    }
    const legs = new THREE.Group();
    if (own) {
      // Folding trestle legs as a plan board's (each a unit-high bar in the sheet's units, scaled to reach the ground).
      const legGeo = new THREE.BoxGeometry(0.035 / k, 1, 0.035 / k).translate(0, -0.5, 0);
      for (const [x, z] of [[-S / 2 + legW, -S / 2], [S / 2 - legW, -S / 2], [-S / 2 + legW, S / 2 + M], [S / 2 - legW, S / 2 + M]]) {
        const leg = new THREE.Mesh(legGeo, wood);
        leg.position.set(x, 0, z);
        leg.userData.noInk = true;
        legs.add(leg);
      }
    }
    group.add(sheet, body, photo, frame, lines, marks, cursor, card, legs);
    return { group, sheet, photo, frame, frameCanvas, frameTex, frameKey: '', lines, linesKey: null, pendingLen: -1, marks, sinceMarks: 99, cursor, legs, target: null, taken: 0, image: null, kind, scale: k, table: true, card, cardCanvas, cardTex, rumours: '', sinceRumours: 99, ...MEASURE() };
  }

  /** Each frame for the table: the rumours looked at now and then; the chosen line measured once it has settled. */
  private updateTable(r: BoardRig, b: PlanBoard, s: WorldState, dt: number): void {
    r.sinceRumours += dt;
    if (r.sinceRumours >= 0.5) {
      r.sinceRumours = 0;
      r.rumours = rumourKey(s);
    }
    const n = b.lines.length;
    if (n > r.linesSeen) r.pick = 0;
    r.linesSeen = n;
    const next = this.nexts.get(b.id) ?? 0;
    if (next !== r.nextSeen) {
      r.nextSeen = next;
      r.pick = n ? (r.pick + 1) % n : 0;
    }
    if (r.pick >= n) r.pick = 0;
    const chosen = n ? b.lines[n - 1 - r.pick] : null;
    if (!chosen) {
      if (r.measured) {
        r.measured = null;
        r.cardDue = true;
      }
    } else if (chosen !== r.measured?.line) {
      // (Measured only once it has stopped growing: nothing is worked out while a pen moves.)
      if (chosen !== r.waiting) {
        r.waiting = chosen;
        r.since = 0;
      } else r.since += dt;
      if (r.since >= T.measure.settle) {
        r.measured = { line: chosen, m: measureLine(chosen.pts, s.weather) };
        r.waiting = null;
        r.cardDue = true;
      }
    }
    if (r.cardDue && r.cardCanvas && r.cardTex) {
      r.cardDue = false;
      drawCard(r.cardCanvas.getContext('2d')!, r.cardCanvas.width, r.cardCanvas.height, r.measured, s, n, r.pick);
      r.cardTex.needsUpdate = true;
    }
  }

  /** The grid, north, the scale and the buttons: transparent over the photo. */
  private drawFrame(r: BoardRig, b: PlanBoard, mine: boolean, s: WorldState): void {
    const c = r.frameCanvas;
    const g = c.getContext('2d')!;
    const W = c.width;
    const H = c.height;
    const px = W / S; // pixels a metre of sheet
    g.clearRect(0, 0, W, H);
    if (b.table) drawTableOverlay(g, W, b, s, r.measured);
    else {
      drawGrid(g, 0, 0, W, b.span);
      if (!b.shot) blankNote(g, 0, 0, W);
    }
    // The strip of buttons.
    const top = W;
    g.fillStyle = '#e9e2cd';
    g.fillRect(0, top, W, H - top);
    const list = buttonsOf(b);
    const n = list.length;
    const bw = W / n;
    g.textAlign = 'center';
    g.textBaseline = 'middle';
    for (let k = 0; k < n; k++) {
      const id = list[k];
      const x0 = k * bw;
      g.strokeStyle = '#7a6e55';
      g.lineWidth = 2;
      g.strokeRect(x0 + 4, top + 6, bw - 8, H - top - 12);
      if (id.startsWith('pen')) {
        const p = Number(id.slice(3));
        g.fillStyle = hex(P.pens[p]);
        g.beginPath();
        g.arc(x0 + bw / 2, top + (H - top) / 2, (H - top) * 0.28, 0, Math.PI * 2);
        g.fill();
        if (p === this.pen) {
          g.strokeStyle = '#111';
          g.lineWidth = 6;
          g.strokeRect(x0 + 8, top + 10, bw - 16, H - top - 20);
        }
      } else {
        g.fillStyle = id === 'roll' && !mine ? '#a8a08a' : '#2a2f3a';
        g.font = `bold ${Math.round((n > 7 ? 0.0145 : 0.016) * px)}px sans-serif`;
        g.fillText(BUTTON_LABEL[id], x0 + bw / 2, top + (H - top) / 2);
      }
    }
    r.frameTex.needsUpdate = true;
  }

  private makeLines(r: BoardRig, b: PlanBoard, pend: PendingLine | null): void {
    const pos: number[] = [];
    const col: number[] = [];
    const c = new THREE.Color();
    const add = (pts: number[], scale: number, pen: number): void => {
      c.set(P.pens[pen] ?? P.pens[0]);
      const w = P.width / 2;
      for (let i = 0; i + 3 < pts.length; i += 2) {
        const [ax, az] = groundToSheet(b, pts[i] * scale, pts[i + 1] * scale);
        const [bx, bz] = groundToSheet(b, pts[i + 2] * scale, pts[i + 3] * scale);
        // (Only what is on the photo.)
        const lim = S / 2;
        if (Math.abs(ax) > lim || Math.abs(az) > lim || Math.abs(bx) > lim || Math.abs(bz) > lim) continue;
        const dx = bx - ax;
        const dz = bz - az;
        const L = len2(dx, dz) || 1;
        // (Each piece a little longer than its gap, so the joints close.)
        const ex = (dx / L) * w;
        const ez = (dz / L) * w;
        const nx = -ez;
        const nz = ex;
        const y = 0.008;
        const q = [ax - ex + nx, az - ez + nz, ax - ex - nx, az - ez - nz, bx + ex - nx, bz + ez - nz, bx + ex + nx, bz + ez + nz];
        for (const k of [0, 1, 2, 0, 2, 3]) {
          pos.push(q[k * 2], y, q[k * 2 + 1]);
          col.push(c.r, c.g, c.b);
        }
      }
      // (A single point: a dot.)
      if (pts.length === 2) add([pts[0], pts[1], pts[0] + 0.01 / scale, pts[1]], scale, pen);
    };
    for (const l of b.lines) if (!pend || l.id !== pend.id || l.pts.length >= pend.pts.length) add(l.pts, 0.01, l.pen);
    if (pend && !b.lines.some((l) => l.id === pend.id && l.pts.length >= pend.pts.length)) add(pend.pts, 1, pend.pen);
    setGeometry(r.lines, pos, col);
  }

  private makeMarks(r: BoardRig, b: PlanBoard, s: WorldState, f: { truckPose: TruckPose; colour: (id: EntityId) => number }): void {
    const pos: number[] = [];
    const col: number[] = [];
    const c = new THREE.Color();
    const tri = (pts: number[], colour: number): void => {
      c.set(colour);
      for (let i = 0; i < pts.length; i += 2) {
        pos.push(pts[i], 0.007, pts[i + 1]);
        col.push(c.r, c.g, c.b);
      }
    };
    const m = marksOf(b, s, f.truckPose);
    for (const t of m.trucks) {
      const [a, bb, cc, d] = t.body;
      tri([...a, ...bb, ...cc, ...a, ...cc, ...d], 0x2b2b26);
      tri(t.nose.flat(), 0xf4f0e0);
    }
    const k = 0.008;
    for (const p of m.players) {
      const [x, z] = p.at;
      const o = k + 0.002;
      tri([x - o, z, x, z - o, x + o, z, x - o, z, x + o, z, x, z + o], 0x111111);
      tri([x - k, z, x, z - k, x + k, z, x - k, z, x + k, z, x, z + k], f.colour(p.id));
    }
    setGeometry(r.marks, pos, col);
  }

  /**
   * The photos due (a board new, or its `photo` count moved on): at most one a frame, of a board
   * within `near` m. The scene drawn straight down into the board's own picture, flat (VR off for
   * it, as the mirrors are), with what is in `leave` left out and the haze pushed away.
   */
  takePhotos(renderer: THREE.WebGLRenderer, scene: THREE.Scene, s: WorldState, leaveFor: () => (THREE.Object3D | THREE.Material)[], eye: THREE.Vector3, near = 500): boolean {
    for (const b of Object.values(s.plans ?? {})) {
      const r = this.rigs.get(b.id);
      if (!r || !r.group.visible || r.taken === b.photo || r.table) continue;
      // (No drone shot yet: plain paper.)
      if (!b.shot) {
        r.taken = b.photo;
        r.image = null;
        const m = r.photo.material as THREE.MeshBasicMaterial;
        if (m.map) {
          m.map = null;
          m.color.set(PAPER);
          m.needsUpdate = true;
        }
        continue;
      }
      if (len2(b.centre[0] - eye.x, b.centre[1] - eye.z) > near) continue;
      r.taken = b.photo;
      const px = P.photo.pixels;
      if (!r.target) {
        r.target = new THREE.WebGLRenderTarget(px, px, { samples: 4 });
        // (Kept as the screen's colours, so the desktop's view can read it straight into a picture.)
        r.target.texture.colorSpace = THREE.SRGBColorSpace;
      }
      const pm = r.photo.material as THREE.MeshBasicMaterial;
      if (pm.map !== r.target.texture) {
        pm.map = r.target.texture;
        pm.color.set(0xffffff);
        pm.needsUpdate = true;
      }
      const half = b.span / 2;
      const top = groundHeight(b.centre[0], b.centre[1]) + P.photo.above;
      const cam = this.cam;
      cam.left = -half;
      cam.right = half;
      cam.top = half;
      cam.bottom = -half;
      cam.near = 1;
      cam.far = P.photo.above + 400;
      cam.position.set(b.centre[0], top, b.centre[1]);
      // (Looking straight down, north at the top: the picture's top is the sheet's north.)
      cam.up.set(0, 0, -1);
      cam.lookAt(b.centre[0], top - 10, b.centre[1]);
      cam.updateProjectionMatrix();
      cam.updateMatrixWorld(true);
      const leave = leaveFor();
      const hidden = leave.map((o) => o.visible);
      for (const o of leave) o.visible = false;
      const own = this.group.visible;
      this.group.visible = false;
      const fog = scene.fog as THREE.Fog | null;
      const fogWas = fog ? [fog.near, fog.far] : null;
      if (fog) [fog.near, fog.far] = [1e6, 2e6];
      const xr = renderer.xr.enabled;
      renderer.xr.enabled = false;
      const before = renderer.getRenderTarget();
      renderer.setRenderTarget(r.target);
      renderer.clear();
      renderer.render(scene, cam);
      renderer.setRenderTarget(before);
      renderer.xr.enabled = xr;
      if (fog && fogWas) [fog.near, fog.far] = fogWas as [number, number];
      this.group.visible = own;
      leave.forEach((o, i) => (o.visible = hidden[i]));
      r.image = null;
      return true;
    }
    return false;
  }

  /** The photo as a picture (the desktop's view of the sheet): read from the board's picture the first time it is asked for. */
  photoImage(id: string, renderer: THREE.WebGLRenderer): HTMLCanvasElement | null {
    const r = this.rigs.get(id);
    // (The map table's picture is the paper map's own.)
    if (this.boards[id]?.table) return paperCanvas();
    if (!r?.target || !this.boards[id]?.shot || r.taken !== this.boards[id].photo) return null;
    if (r.image) return r.image;
    const px = r.target.width;
    const buf = new Uint8Array(px * px * 4);
    renderer.readRenderTargetPixels(r.target, 0, 0, px, px, buf);
    const c = document.createElement('canvas');
    c.width = c.height = px;
    const g = c.getContext('2d')!;
    const img = g.createImageData(px, px);
    // (The picture's rows come bottom first.)
    for (let y = 0; y < px; y++) img.data.set(buf.subarray((px - 1 - y) * px * 4, (px - y) * px * 4), y * px * 4);
    for (let k = 3; k < img.data.length; k += 4) img.data[k] = 255;
    g.putImageData(img, 0, 0);
    r.image = c;
    return c;
  }

  /** What a ray meets first on any board's sheet within `far` m (its face, from above). */
  hit(ray: THREE.Ray, far: number): PlanHit | null {
    let best: PlanHit | null = null;
    const plans: PlanHit[] = [];
    for (const [id, r] of this.rigs) {
      if (!r.group.visible) continue;
      this.ray.set(ray.origin, ray.direction);
      this.ray.far = far;
      // (A table's sheet is never drawn, so its place is not worked out with the scene's: view/shownMatrices.ts.)
      r.sheet.updateWorldMatrix(true, false);
      const h = this.ray.intersectObject(r.sheet, false)[0];
      if (!h) continue;
      const local = r.group.worldToLocal(h.point.clone());
      plans.push(this.hitOf(id, r, local, h.distance, h.point));
    }
    for (const h of plans) if (!best || h.distance < best.distance) best = h;
    return best;
  }

  /** A point near a board (the VR pen's tip): the nearest board whose face it is over and within `reach` m of. */
  near(p: THREE.Vector3, reach: number): PlanHit | null {
    let best: PlanHit | null = null;
    for (const [id, r] of this.rigs) {
      if (!r.group.visible) continue;
      const local = r.group.worldToLocal(p.clone());
      // (In metres above its face: the table's local units are the sheet's, scaled up.)
      const above = (local.y - 0.006) * r.group.scale.y;
      if (Math.abs(local.x) > S / 2 || local.z < -S / 2 || local.z > S / 2 + M || above > reach || above < -0.05) continue;
      const h = this.hitOf(id, r, local, Math.abs(above), p.clone());
      h.above = above;
      if (!best || h.distance < best.distance) best = h;
    }
    return best;
  }

  private hitOf(id: string, r: BoardRig, local: THREE.Vector3, distance: number, point: THREE.Vector3): PlanHit {
    const b = this.boardOf(id);
    const inPhoto = Math.abs(local.x) <= S / 2 && Math.abs(local.z) <= S / 2;
    void r;
    return { board: id, x: local.x, z: local.z, ground: inPhoto && b ? sheetToGround(b, local.x, local.z) : null, button: b ? buttonAt(b, local.x, local.z) : null, distance, point, above: 0 };
  }

  /** The boards as last given to `update` (for `hit`). */
  private boards: Record<string, PlanBoard> = {};
  private boardOf(id: string): PlanBoard | undefined {
    return this.boards[id];
  }

  /** The world pose of a board's sheet now (the desktop's lean over it looks from there). */
  sheetWorld(id: string): THREE.Object3D | null {
    const r = this.rigs.get(id);
    return r?.group.visible ? r.group : null;
  }
}

/** The grid every CONFIG.plan.grid m, north and the scale, over a square `w` pixels across at (x0, y0) of `span` m. */
export function drawGrid(g: CanvasRenderingContext2D, x0: number, y0: number, w: number, span: number): void {
  const px = w / span;
  const step = span > 150 ? P.grid * 5 : P.grid;
  g.save();
  g.strokeStyle = 'rgba(255,255,255,0.35)';
  g.lineWidth = Math.max(1, w / 900);
  for (let m = 0; m <= span / 2 + 0.01; m += step) {
    for (const s of m === 0 ? [0] : [-m, m]) {
      const x = x0 + w / 2 + s * px;
      const y = y0 + w / 2 + s * px;
      g.beginPath();
      g.moveTo(x, y0);
      g.lineTo(x, y0 + w);
      g.moveTo(x0, y);
      g.lineTo(x0 + w, y);
      g.stroke();
    }
  }
  // The border.
  g.strokeStyle = 'rgba(40,36,30,0.9)';
  g.lineWidth = Math.max(2, w / 300);
  g.strokeRect(x0 + 1, y0 + 1, w - 2, w - 2);
  // North: an arrow in the top right corner.
  const u = w / 40;
  const nx = x0 + w - 2 * u;
  const ny = y0 + 2.4 * u;
  g.fillStyle = 'rgba(20,20,18,0.85)';
  g.beginPath();
  g.arc(nx, ny + 0.3 * u, 1.35 * u, 0, Math.PI * 2);
  g.fill();
  g.fillStyle = '#f4f0e0';
  g.beginPath();
  g.moveTo(nx, ny - 0.9 * u);
  g.lineTo(nx + 0.55 * u, ny + 0.6 * u);
  g.lineTo(nx, ny + 0.25 * u);
  g.lineTo(nx - 0.55 * u, ny + 0.6 * u);
  g.closePath();
  g.fill();
  g.font = `bold ${Math.round(0.7 * u)}px sans-serif`;
  g.textAlign = 'center';
  g.textBaseline = 'middle';
  g.fillText('N', nx, ny + 1.15 * u);
  // The scale: a bar of one grid step (or more) in the bottom left, on a pale ground.
  const bar = step * (span > 150 ? 1 : span > 50 ? 2 : 1);
  const bx = x0 + 1.2 * u;
  const by = y0 + w - 1.6 * u;
  g.fillStyle = 'rgba(244,240,224,0.85)';
  g.fillRect(bx - 0.4 * u, by - 1.1 * u, bar * px + 3.6 * u, 1.8 * u);
  g.fillStyle = '#1b1b18';
  g.fillRect(bx, by - 0.15 * u, bar * px, 0.3 * u);
  g.fillRect(bx, by - 0.5 * u, Math.max(2, u * 0.12), 0.7 * u);
  g.fillRect(bx + bar * px - Math.max(2, u * 0.12), by - 0.5 * u, Math.max(2, u * 0.12), 0.7 * u);
  g.textAlign = 'left';
  g.fillText(`${bar} m`, bx + bar * px + 0.4 * u, by);
  g.restore();
}

/** On a sheet with no drone shot yet: how to get one, faintly across its middle. */
export function blankNote(g: CanvasRenderingContext2D, x0: number, y0: number, w: number): void {
  g.save();
  g.fillStyle = 'rgba(50,44,32,0.8)';
  g.textAlign = 'center';
  g.textBaseline = 'middle';
  g.font = `bold ${Math.round(w / 26)}px sans-serif`;
  g.fillText('NO PHOTO YET', x0 + w / 2, y0 + w * 0.42);
  g.font = `${Math.round(w / 40)}px sans-serif`;
  g.fillText('Fly the drone over the site, camera straight down,', x0 + w / 2, y0 + w * 0.5);
  g.fillText('and take a photo: it comes onto this sheet.', x0 + w / 2, y0 + w * 0.55);
  g.restore();
}

function hex(c: number): string {
  return `#${c.toString(16).padStart(6, '0')}`;
}

function setGeometry(mesh: THREE.Mesh, pos: number[], col: number[]): void {
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
  g.setAttribute('color', new THREE.Float32BufferAttribute(col, 3));
  mesh.geometry.dispose();
  mesh.geometry = g;
}

/** Boxes (each with its own normals) put together as one geometry: the table's top and legs. */
function mergeBoxes(parts: THREE.BufferGeometry[]): THREE.BufferGeometry {
  const pos: number[] = [];
  const nor: number[] = [];
  for (const p of parts) {
    const g = p.index ? p.toNonIndexed() : p;
    pos.push(...(g.getAttribute('position').array as Float32Array));
    nor.push(...(g.getAttribute('normal').array as Float32Array));
    g.dispose();
    p.dispose();
  }
  const out = new THREE.BufferGeometry();
  out.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
  out.setAttribute('normal', new THREE.Float32BufferAttribute(nor, 3));
  return out;
}

/** The paper map's printed sheet (view/paperMap.ts), as a picture. */
export function paperCanvas(): HTMLCanvasElement {
  return mapTexture().image as HTMLCanvasElement;
}

let tablePaper: THREE.CanvasTexture | null = null;
/** The paper map's picture for the table, sharp at a slant (its own texture of the same canvas). */
function paperOnTable(): THREE.CanvasTexture {
  if (tablePaper) return tablePaper;
  const t = new THREE.CanvasTexture(paperCanvas());
  t.colorSpace = THREE.SRGBColorSpace;
  t.anisotropy = 8;
  return (tablePaper = t);
}

const rgba = (c: number, a: number): string => `rgba(${(c >> 16) & 255},${(c >> 8) & 255},${c & 255},${a})`;

/**
 * The map table's overlay, over a square of `w` pixels (the sheet's printed square, its top left
 * at 0, 0): every rumour heard (a ring round where she may be, or a wedge from a landmark, with
 * its number; a cross where she was found), and the chosen line's marks (a pale band under it, its
 * start and end, its steepest pitch and its fords). Shared by the table and the desktop's lean.
 */
export function drawTableOverlay(g: CanvasRenderingContext2D, w: number, b: PlanBoard, s: WorldState, measured: TableMeasure | null, zoom = 1): void {
  // (`zoom`: the drawing is scaled up that much by the caller's transform; marks and words keep their size on the screen.)
  const toPx = (x: number, z: number): [number, number] => {
    const [sx, sz] = groundToSheet(b, x, z);
    return [(sx / S + 0.5) * w, (sz / S + 0.5) * w];
  };
  const perM = w / b.span;
  const u = w / 300 / zoom;
  g.save();
  g.lineCap = g.lineJoin = 'round';
  // The chosen line: a pale band under the pen's own colour, A at its start and B at its end.
  if (measured) {
    const p = measured.line.pts;
    g.strokeStyle = 'rgba(255,246,170,0.9)';
    g.lineWidth = Math.max(4 / zoom, ((P.width / S) * w * 3.2) / zoom);
    g.beginPath();
    for (let i = 0; i + 1 < p.length; i += 2) {
      const [x, y] = toPx(p[i] / 100, p[i + 1] / 100);
      if (i) g.lineTo(x, y);
      else g.moveTo(x, y);
    }
    g.stroke();
    const end = (x: number, z: number, text: string, colour: string): void => {
      const [px, py] = toPx(x, z);
      g.fillStyle = colour;
      g.beginPath();
      g.arc(px, py, 2.4 * u, 0, Math.PI * 2);
      g.fill();
      g.fillStyle = '#fff';
      g.font = `bold ${(3 * u).toFixed(2)}px sans-serif`;
      g.textAlign = 'center';
      g.textBaseline = 'middle';
      g.fillText(text, px, py + 0.2 * u);
    };
    const m = measured.m;
    for (const f of m.fords) {
      const [px, py] = toPx(f.at[0], f.at[1]);
      g.strokeStyle = '#1f5fbf';
      g.lineWidth = 0.8 * u;
      g.fillStyle = 'rgba(120,180,255,0.75)';
      g.beginPath();
      g.arc(px, py, 2 * u, 0, Math.PI * 2);
      g.fill();
      g.stroke();
    }
    if (Math.abs(m.steepest) > 0.02) {
      const [px, py] = toPx(m.steepestAt[0], m.steepestAt[1]);
      g.fillStyle = '#b3261e';
      g.beginPath();
      g.moveTo(px, py - 2.6 * u);
      g.lineTo(px + 2.2 * u, py + 1.4 * u);
      g.lineTo(px - 2.2 * u, py + 1.4 * u);
      g.closePath();
      g.fill();
      g.font = `bold ${(3 * u).toFixed(2)}px sans-serif`;
      g.textAlign = 'left';
      g.textBaseline = 'middle';
      const text = `${Math.round(Math.abs(m.steepest) * 100)} %`;
      g.fillStyle = 'rgba(244,240,224,0.9)';
      g.fillRect(px + 2.8 * u, py - 2 * u, g.measureText(text).width + 1.6 * u, 4 * u);
      g.fillStyle = '#b3261e';
      g.fillText(text, px + 3.6 * u, py);
    }
    end(p[0] / 100, p[1] / 100, 'A', '#2e7d32');
    end(p[p.length - 2] / 100, p[p.length - 1] / 100, 'B', '#283593');
  }
  // The rumours.
  tableRumours(s).forEach((r, k) => {
    const colour = r.found ? T.colours.found : r.what === 'donor' ? T.colours.donor : T.colours.project;
    let label: [number, number];
    g.setLineDash(r.found ? [] : [2.2 * u, 1.6 * u]);
    g.lineWidth = Math.max(2 / zoom, 0.9 * u);
    g.strokeStyle = rgba(colour, r.found ? 0.55 : 0.95);
    g.fillStyle = rgba(colour, r.found ? 0.06 : 0.16);
    g.beginPath();
    if (r.sector && !r.found) {
      // (Bearings from north clockwise: north is the sheet's up, -z; east +x.)
      const [fx, fz] = r.sector.from;
      const [b0, b1] = r.sector.bearing;
      const [d0, d1] = r.sector.dist;
      const at = (deg: number, d: number): [number, number] => toPx(fx + d * Math.sin((deg * Math.PI) / 180), fz - d * Math.cos((deg * Math.PI) / 180));
      const steps = Math.max(4, Math.ceil(Math.abs(b1 - b0) / 3));
      for (let i = 0; i <= steps; i++) {
        const [x, y] = at(b0 + ((b1 - b0) * i) / steps, d1);
        if (i) g.lineTo(x, y);
        else g.moveTo(x, y);
      }
      for (let i = steps; i >= 0; i--) g.lineTo(...at(b0 + ((b1 - b0) * i) / steps, d0));
      g.closePath();
      label = at((b0 + b1) / 2, (d0 + d1) / 2);
      // (The landmark it is reckoned from: a small square.)
      const [lx, ly] = toPx(fx, fz);
      g.fill();
      g.stroke();
      g.setLineDash([]);
      g.fillStyle = rgba(colour, 0.95);
      g.fillRect(lx - 1.2 * u, ly - 1.2 * u, 2.4 * u, 2.4 * u);
    } else {
      const [cx, cy] = toPx(r.x, r.z);
      g.arc(cx, cy, Math.max(2 * u, r.r * perM), 0, Math.PI * 2);
      g.fill();
      g.stroke();
      label = [cx, cy];
    }
    g.setLineDash([]);
    // Found: a cross where she is.
    const t = r.found ? s.trucks[r.truck] : null;
    if (t) {
      const [x, y] = toPx(t.pos[0], t.pos[2]);
      g.strokeStyle = rgba(T.colours.found, 1);
      g.lineWidth = 1.2 * u;
      g.beginPath();
      g.moveTo(x - 2 * u, y - 2 * u);
      g.lineTo(x + 2 * u, y + 2 * u);
      g.moveTo(x + 2 * u, y - 2 * u);
      g.lineTo(x - 2 * u, y + 2 * u);
      g.stroke();
      label = [x + 3.4 * u, y - 3.4 * u];
    }
    // Its number, on a pin's head.
    g.fillStyle = rgba(colour, 1);
    g.beginPath();
    g.arc(label[0], label[1], 2.6 * u, 0, Math.PI * 2);
    g.fill();
    g.strokeStyle = '#fff';
    g.lineWidth = 0.6 * u;
    g.stroke();
    g.fillStyle = '#fff';
    g.font = `bold ${(3.2 * u).toFixed(2)}px sans-serif`;
    g.textAlign = 'center';
    g.textBaseline = 'middle';
    g.fillText(String(k + 1), label[0], label[1] + 0.2 * u);
  });
  g.restore();
}

const RATING_COLOUR: Record<string, string> = { easy: '#2e7d32', fair: '#7c8f1e', hard: '#c77700', 'very hard': '#c0392b', extreme: '#6d1b1b' };

/** The measure card at the table's head: the chosen line measured, and each kind's grade of it. */
export function drawCard(g: CanvasRenderingContext2D, W: number, H: number, measured: TableMeasure | null, s: WorldState, lines: number, pick: number): void {
  g.fillStyle = '#efe8d3';
  g.fillRect(0, 0, W, H);
  g.strokeStyle = '#5b4a33';
  g.lineWidth = W / 120;
  g.strokeRect(0, 0, W, H);
  const pad = W * 0.04;
  const u = W / 1000;
  g.fillStyle = '#2a2f3a';
  g.textAlign = 'left';
  g.textBaseline = 'top';
  g.font = `bold ${Math.round(40 * u)}px sans-serif`;
  if (!measured) {
    g.fillText('THE ROUTE', pad, pad);
    g.font = `${Math.round(30 * u)}px sans-serif`;
    const say = ['Draw a way on the map with a pen.', 'It is measured here: its length over the', 'ground, the climb, the steepest pitch and', 'the fords, and graded for each truck.', '', 'NEXT LINE picks another line to measure.'];
    say.forEach((t, i) => g.fillText(t, pad, pad + 70 * u + i * 42 * u));
    return;
  }
  const by = s.players[measured.line.by]?.name ?? 'someone';
  g.fillText(`THE ROUTE: ${by}'s line`, pad, pad);
  g.fillStyle = `#${(P.pens[measured.line.pen] ?? P.pens[0]).toString(16).padStart(6, '0')}`;
  g.fillRect(W - pad - 80 * u, pad + 6 * u, 80 * u, 26 * u);
  g.fillStyle = '#6b604a';
  g.font = `${Math.round(26 * u)}px sans-serif`;
  g.textAlign = 'right';
  g.fillText(`${lines - pick} of ${lines}`, W - pad - 92 * u, pad + 8 * u);
  g.textAlign = 'left';
  g.fillStyle = '#2a2f3a';
  g.font = `${Math.round(31 * u)}px sans-serif`;
  const words = measureWords(measured.m);
  words.forEach((t, i) => g.fillText(t, pad, pad + 58 * u + i * 40 * u, W - 2 * pad));
  // The kinds, two columns: her name and her grade; what makes it so, small, under the worst only.
  const top = pad + 58 * u + words.length * 40 * u + 16 * u;
  g.strokeStyle = '#b3a988';
  g.lineWidth = 2 * u;
  g.beginPath();
  g.moveTo(pad, top - 6 * u);
  g.lineTo(W - pad, top - 6 * u);
  g.stroke();
  const grades = measured.m.grades;
  const rows = Math.ceil(grades.length / 2);
  const rowH = Math.min(62 * u, (H - top - pad) / Math.max(1, rows));
  const colW = (W - 2 * pad) / 2;
  grades.forEach((k, i) => {
    const x = pad + Math.floor(i / rows) * colW;
    const y = top + (i % rows) * rowH;
    g.font = `bold ${Math.round(Math.min(32 * u, rowH * 0.52))}px sans-serif`;
    g.fillStyle = '#2a2f3a';
    g.fillText(k.name.replace(/^\S+ /, ''), x, y);
    g.fillStyle = RATING_COLOUR[k.rating] ?? '#333';
    g.fillText(k.rating.toUpperCase(), x + colW * 0.42, y);
    g.font = `${Math.round(Math.min(21 * u, rowH * 0.34))}px sans-serif`;
    g.fillStyle = '#6b604a';
    g.fillText(k.why, x + colW * 0.42, y + rowH * 0.52, colW * 0.56);
  });
}
