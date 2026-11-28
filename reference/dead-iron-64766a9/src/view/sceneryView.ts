import * as THREE from 'three';
import { CONFIG } from '../config';
import { groundHeight } from '../sim/terrain';
import { SHED } from '../sim/terrain';
import { REGION } from '../world/region';
import { box, flatMaterial, mergeParts, part } from './geometry';
import { TreeField } from './treeField';
import { SWAY } from './treeSway';
import { makeLabels, type LabelSpec } from './labels';
import { MARKERS } from '../sim/rewards';
import { BACK, SHELF_SECTIONS, SHELF_STOCK, SHELF_TAGS } from '../world/barnPlan';
import { pitPlan } from '../world/pit';
import { PIT_LID_ORDER } from './terrainView';
import { itemShape } from './itemsView';
import { rampGeometry } from './kitView';
import type { ItemKind } from '../sim/world';
import { categoryOf } from '../sim/items';
import { len2 } from '../core/math';

/**
 * What stands at each place on the barn's shelves, as a box round all of it (world), made as it is
 * drawn: what a look or a hand must meet to take one off them (app/shelves.ts; owner, 23 Nov 2026:
 * "make the click spots as big as the geometry of the thing that you're trying to pick up").
 */
export const SHELF_BOXES = new Map<string, THREE.Box3>();

/**
 * What stands on the proving ground: winch posts and trees, gateposts, signboards, and a line
 * of marker stakes down each lane (they give the eye something to judge speed by). All
 * static: merged into one mesh, plus one for the signs' lettering and one for a ring that
 * marks the anchor the hook would go on.
 */
// (The trees' colours are the biome's: CONFIG.scenery, read when the scenery is built.)
let WOOD = 0x6b5a44;
let BARK = 0x4a4034;
let LEAF = 0x3f5a35;

export class SceneryView {
  readonly group = new THREE.Group();
  /** The plantation's tiles and the winch trees' (each with a bounding sphere to judge its distance by). */
  private readonly forest: { visible: boolean; boundingSphere: THREE.Sphere | null; range?: number }[] = [];

  /** Each frame: the plantation's tiles beyond `treeRange` are too small in the haze to be worth drawing. */
  update(eye: THREE.Vector3): void {
    this.trees?.update(eye, SWAY.swayTime);
    for (const f of this.forest) {
      const s = f.boundingSphere!;
      f.visible = s.center.distanceTo(eye) - s.radius < (f.range ?? CONFIG.terrain.treeRange);
    }
  }
  private readonly ring: THREE.Mesh;
  /** The PC's trees (view/treeField.ts), in place of the one-cone plantation. */
  private trees: TreeField | null = null;

  constructor() {
    ({ wood: WOOD, bark: BARK, leaf: LEAF } = CONFIG.scenery);
    const tiers = CONFIG.scenery.conifer;
    const parts: THREE.BufferGeometry[] = [];
    // The posts and trees to winch from: merged by the block of ground they stand on (three
    // ground tiles a side), so the ones far off or behind you are not drawn.
    const block = CONFIG.terrain.tileCells * REGION.cell * 3;
    const blocks = new Map<string, THREE.BufferGeometry[]>();
    for (const a of REGION.anchors) {
      const y = groundHeight(a.x, a.z);
      const key = `${Math.floor(a.x / block)},${Math.floor(a.z / block)}`;
      if (!blocks.has(key)) blocks.set(key, []);
      const into = blocks.get(key)!;
      if (a.kind === 'post') {
        into.push(part(new THREE.CylinderGeometry(0.16, 0.19, 1.5, 8).translate(a.x, y + 0.75, a.z), WOOD));
        into.push(part(new THREE.CylinderGeometry(0.21, 0.21, 0.06, 8).translate(a.x, y + 0.95, a.z), 0x3a3d40));
      } else {
        into.push(part(new THREE.CylinderGeometry(0.26, 0.38, 3.2, 8).translate(a.x, y + 1.6, a.z), BARK));
        into.push(part(new THREE.IcosahedronGeometry(2.2, 0).scale(1, 0.8, 1).translate(a.x, y + 4.4, a.z), LEAF));
        into.push(part(new THREE.IcosahedronGeometry(1.5, 0).translate(a.x + 0.9, y + 5.6, a.z - 0.5), LEAF));
      }
    }
    // Boulders: rough lumps of the country's rock, in the same blocks as the winch trees.
    const rockColour = new THREE.Color(CONFIG.terrain.colours.rock);
    for (const [x, z, r, h] of REGION.rocks) {
      const key = `${Math.floor(x / block)},${Math.floor(z / block)}`;
      if (!blocks.has(key)) blocks.set(key, []);
      const shade = rockColour.clone().multiplyScalar(0.8 + 0.4 * Math.abs(Math.sin(x * 1.7 + z * 0.9)));
      blocks.get(key)!.push(part(new THREE.IcosahedronGeometry(1, 0).scale(r, h, r * (0.8 + 0.4 * Math.abs(Math.sin(x)))).rotateY(x + z).translate(x, groundHeight(x, z) + h * 0.35, z), shade));
    }
    const flat = flatMaterial();
    for (const geos of blocks.values()) {
      const geo = mergeParts(geos);
      geo.computeBoundingSphere();
      const mesh = new THREE.Mesh(geo, flat);
      mesh.name = 'winch trees';
      this.group.add(mesh);
      this.forest.push({
        get visible() {
          return mesh.visible;
        },
        set visible(v: boolean) {
          mesh.visible = v;
        },
        boundingSphere: geo.boundingSphere,
      });
    }
    // The gates: a timber arch over the track (owner, 17 Nov 2026: the old signs were "not in the
    // game style"): two square posts with braces, a beam high enough for the tallest truck, and a
    // painted board hung under it (lettering below, `labels`). The yard's beam is banded red and
    // white like a yard barrier; the far gate's is chequered: the end of the drive.
    const G = CONFIG.scenery.gate;
    REGION.gates.forEach((g, gi) => {
      const half = g.width / 2 + 0.15;
      const turn = new THREE.Matrix4().makeRotationY(g.yaw);
      const y0 = Math.min(...[-1, 1].map((sd) => groundHeight(g.x + sd * Math.cos(g.yaw) * half, g.z - sd * Math.sin(g.yaw) * half)));
      const put = (geo: THREE.BufferGeometry, colour: number): void => void parts.push(part(geo.applyMatrix4(turn).translate(g.x, y0, g.z), colour));
      for (const sd of [-1, 1]) {
        put(new THREE.BoxGeometry(G.post, G.height + 0.6, G.post).translate(sd * half, (G.height + 0.6) / 2 - 0.6, 0), WOOD);
        // A brace from the post up to the beam.
        put(new THREE.BoxGeometry(0.12, 1.3, 0.12).rotateZ(sd * 0.75).translate(sd * (half - 0.42), G.height - 0.5, 0), WOOD);
        // A pale cap on the post's top.
        put(new THREE.BoxGeometry(G.post + 0.06, 0.08, G.post + 0.06).translate(sd * half, G.height + 0.04, 0), 0xd8d2bc);
      }
      // The beam, in bands: red and white at the yard, black and white chequers at the far gate.
      const span = 2 * half + 0.5;
      const bands = gi === 0 ? 7 : 12;
      for (let k = 0; k < bands; k++) {
        const x = -span / 2 + (span / bands) * (k + 0.5);
        if (gi === 0) put(new THREE.BoxGeometry(span / bands, 0.32, 0.3).translate(x, G.height + 0.16, 0), k % 2 ? 0xe8e2d0 : 0xb8402c);
        // (A trial section's numbered gates, on the long route: yellow and black bands, as a trial's markers are.)
        else if (/^[0-9]+$/.test(g.label ?? '')) put(new THREE.BoxGeometry(span / bands, 0.32, 0.3).translate(x, G.height + 0.16, 0), k % 2 ? 0x1d1f1c : 0xd8b21e);
        else for (const row of [0, 1]) put(new THREE.BoxGeometry(span / bands, 0.16, 0.3).translate(x, G.height + 0.08 + row * 0.16, 0), (k + row) % 2 ? 0xe8e2d0 : 0x1d1f1c);
      }
      // The board, framed, on two short hangers (a gate with no name has none).
      if (!g.label) return;
      for (const sd of [-1, 1]) put(new THREE.BoxGeometry(0.05, G.hang, 0.05).translate(sd * (G.board[0] / 2 - 0.25), G.height - G.hang / 2, 0), 0x2a2c2e);
      put(new THREE.BoxGeometry(G.board[0] + 0.16, G.board[1] + 0.16, 0.08).translate(0, G.height - G.hang - G.board[1] / 2, 0), 0x2f3a2c);
    });
    // The marker posts up the road (sim/rewards.ts: the estate pays for each one reached): a
    // stout post beside the track with a round numbered board on top, facing the way up.
    for (const m of MARKERS) {
      const M = CONFIG.scenery.marker;
      const x = m.x + Math.cos(m.yaw) * M.off;
      const z = m.z - Math.sin(m.yaw) * M.off;
      const y = groundHeight(x, z);
      parts.push(part(new THREE.BoxGeometry(0.16, M.height, 0.16).translate(x, y + M.height / 2 - 0.2, z), WOOD));
      parts.push(part(new THREE.CylinderGeometry(M.disc / 2 + 0.05, M.disc / 2 + 0.05, 0.06, 14).rotateX(Math.PI / 2).rotateY(m.yaw).translate(x, y + M.height + M.disc / 2 - 0.25, z), 0xb8402c));
    }
    // Marker stakes every 10 m down both sides of each lane.
    for (const lane of REGION.lanes) {      for (let z = lane.from; z >= lane.to; z -= 10) {
        for (const s of [-1, 1]) {
          const x = lane.x + s * lane.off;
          const y = groundHeight(x, z);
          parts.push(box(0.07, 1.1, 0.07, x, y + 0.55, z, 0xd8d2bc));
          parts.push(box(0.075, 0.14, 0.075, x, y + 1.02, z, 0xb8402c));
        }
      }
    }
    // Signboards on two legs.
    const labels: LabelSpec[] = [];
    /** The barn's shelf tags (owner, 21 Nov 2026): what each thing is and what it costs. */
    const shelfTags: LabelSpec[] = [];
    for (const s of REGION.signs) {
      const y = groundHeight(s.x, s.z);
      const lines = s.text.split('\n').length;
      const w = lines > 2 ? 3.4 : 2.4;
      const h = lines > 2 ? 1.5 : 0.8;
      const turn = new THREE.Matrix4().makeRotationY(s.yaw);
      for (const lx of [-w / 2 + 0.2, w / 2 - 0.2]) parts.push(part(new THREE.BoxGeometry(0.09, 1.2 + h, 0.09).translate(lx, (1.2 + h) / 2, -0.06).applyMatrix4(turn).translate(s.x, y, s.z), WOOD));
      parts.push(part(new THREE.BoxGeometry(w + 0.1, h + 0.1, 0.04).translate(0, 1.2 + h / 2, -0.03).applyMatrix4(turn).translate(s.x, y, s.z), 0x2f3a2c));
      labels.push({ text: s.text, pos: [s.x, y + 1.2 + h / 2, s.z], rot: [0, s.yaw, 0], w, h, board: '#e9e4d0', ink: '#1d2a1c' });
    }
    // (Each kind of board in its own lettering, so it is drawn at its own shape: the gates' long, the markers' round.)
    const gateLabels: LabelSpec[] = [];
    const markerLabels: LabelSpec[] = [];
    REGION.gates.forEach((g, gi) => {
      if (!g.label) return;
      const G = CONFIG.scenery.gate;
      const half = g.width / 2 + 0.15;
      const y0 = Math.min(...[-1, 1].map((sd) => groundHeight(g.x + sd * Math.cos(g.yaw) * half, g.z - sd * Math.sin(g.yaw) * half)));
      const text = gi === 0 ? 'THE YARD' : gi === REGION.gates.length - 1 ? 'THE FAR GATE' : g.label.toUpperCase();
      // (Both faces of the board, a hair in front of each.)
      for (const face of [0, Math.PI]) {
        const nx = Math.sin(g.yaw + face) * 0.07;
        const nz = Math.cos(g.yaw + face) * 0.07;
        gateLabels.push({ text, pos: [g.x + nx, y0 + G.height - G.hang - G.board[1] / 2, g.z + nz], rot: [0, g.yaw + face, 0], w: G.board[0], h: G.board[1], board: '#ece4cb', ink: gi === 0 ? '#1d2a1c' : '#7a1f14' });
      }
    });
    for (const m of MARKERS) {
      const M = CONFIG.scenery.marker;
      const x = m.x + Math.cos(m.yaw) * M.off;
      const z = m.z - Math.sin(m.yaw) * M.off;
      const y = groundHeight(x, z) + M.height + M.disc / 2 - 0.25;
      for (const face of [0, Math.PI]) markerLabels.push({ text: String(m.n), pos: [x + Math.sin(m.yaw + face) * 0.035, y, z + Math.cos(m.yaw + face) * 0.035], rot: [0, m.yaw + face, 0], w: M.disc * 0.72, h: M.disc * 0.72, board: '#ece4cb', ink: '#1d2a1c' });
    }
    // The shed over the workbench: a tin lean-to on posts, open at the front.
    if (REGION.shed) {
      const S = REGION.shed;
      const y = groundHeight(S.x, S.z);
      const turn = new THREE.Matrix4().makeRotationY(S.yaw).setPosition(S.x, y, S.z);
      const hw = SHED.width / 2;
      const hd = SHED.depth / 2;
      const tin = 0x7f8a86;
      const rust = 0x8a5a3c;
      const put = (g: THREE.BufferGeometry, c: number) => parts.push(part(g.applyMatrix4(turn), c));
      put(new THREE.BoxGeometry(SHED.width, SHED.back, 0.05).translate(0, SHED.back / 2, hd), tin);
      for (const sx of [-1, 1]) {
        put(new THREE.BoxGeometry(0.05, SHED.back, SHED.depth).translate(sx * hw, SHED.back / 2, 0), sx < 0 ? tin : rust);
        put(new THREE.BoxGeometry(0.14, SHED.front, 0.14).translate(sx * hw, SHED.front / 2, -hd), WOOD);
        put(new THREE.BoxGeometry(0.14, SHED.back, 0.14).translate(sx * hw, SHED.back / 2, hd), WOOD);
      }
      // The roof, falling to the back, with an overhang at the front.
      const slope = Math.atan2(SHED.front - SHED.back, SHED.depth);
      put(new THREE.BoxGeometry(SHED.width + 0.5, 0.05, SHED.depth + 0.9).rotateX(slope).translate(0, (SHED.front + SHED.back) / 2 + 0.06, -0.15), rust);
      put(new THREE.BoxGeometry(SHED.width, 0.12, 0.1).translate(0, SHED.front - 0.06, -hd), WOOD);
    }
    // THE BARN (world/barnPlan.ts, CONFIG.made.barn): the home base. A steel-framed barn, open to
    // the road: a concrete floor, columns and a pitched roof of grey-green sheeting, a block wall
    // to waist height under sheeted walls at the back and sides. Along the back wall, the shelves
    // of recovery gear and supplies with their stock on them, and a marked bay where ordered
    // parts are left. (The bench, the shop's board and the map are drawn by their own views.)
    if (REGION.barn) {
      const b = REGION.barn;
      const BN = CONFIG.made.barn;
      const y = groundHeight(b.x, b.z);
      const turn = new THREE.Matrix4().makeRotationY(b.yaw).setPosition(b.x, y, b.z);
      const put = (g: THREE.BufferGeometry, c: number, paint?: string) => parts.push(part(g.applyMatrix4(turn), c, paint as never));
      const hw = BN.width / 2;
      const hd = BN.depth / 2;
      const steel = 0x56605a;
      const sheet = 0x76837a;
      const block = 0x9d9a90;
      const roof = 0x6d776f;
      // The floor: a concrete slab a few centimetres proud of the gravel.
      const slab = 0xa8a59c;
      const P = pitPlan();
      if (!P) put(new THREE.BoxGeometry(BN.width, 0.12, BN.depth).translate(0, -0.03, 0), slab);
      else {
        // THE INSPECTION PIT (change set 284; world/pit.ts): the slab in four pieces round its
        // mouth, and the pit itself, lined with concrete walls under the slab's edge, its floor,
        // its steps at the back end, and a yellow line painted round its mouth. All in the one
        // static mesh: no more draw calls than the slab had, but for the lid (below).
        const x0 = P.x - P.half;
        const x1 = P.x + P.half;
        const box = (ax: number, bx: number, ay: number, by: number, az: number, bz: number, c: number): void => {
          put(new THREE.BoxGeometry(bx - ax, by - ay, bz - az).translate((ax + bx) / 2, (ay + by) / 2, (az + bz) / 2), c);
        };
        // (One slab with a hole, not four pieces: the cel look inks a piece's every edge.)
        const outline = new THREE.Shape([new THREE.Vector2(-hw, -hd), new THREE.Vector2(hw, -hd), new THREE.Vector2(hw, hd), new THREE.Vector2(-hw, hd)]);
        outline.holes.push(new THREE.Path([new THREE.Vector2(x0, P.from), new THREE.Vector2(x0, P.to), new THREE.Vector2(x1, P.to), new THREE.Vector2(x1, P.from)]));
        // (The shape's y is the barn's z; turned so it is extruded downward from its top at +0.03.)
        put(new THREE.ExtrudeGeometry(outline, { depth: 0.12, bevelEnabled: false }).rotateX(Math.PI / 2).translate(0, 0.03, 0), slab);
        const t = 0.15;
        const lining = 0x8f8c84;
        const low = -P.depth - 0.1;
        box(x0 - t, x0, low, -0.09, P.from, P.to, lining);
        box(x1, x1 + t, low, -0.09, P.from, P.to, lining);
        box(x0 - t, x1 + t, low, -0.09, P.from - t, P.from, lining);
        box(x0 - t, x1 + t, low, -0.09, P.to, P.to + t, lining);
        box(x0, x1, low, -P.depth, P.from, P.to - P.steps * P.run, 0x77746d);
        // (Each tread from the floor up: tread 0, the top one, at the back end. As pitDrop reads them.)
        for (let k = 0; k < P.steps; k++) box(x0, x1, low, -(k + 1) * P.rise, P.to - (k + 1) * P.run, P.to - k * P.run, k % 2 ? 0x8a877f : 0x938f87);
        const rim = CONFIG.made.barn.pit.rim;
        box(x0 - rim, x0, 0.03, 0.036, P.from - rim, P.to + rim, 0xd8b23a);
        box(x1, x1 + rim, 0.03, 0.036, P.from - rim, P.to + rim, 0xd8b23a);
        box(x0, x1, 0.03, 0.036, P.from - rim, P.from, 0xd8b23a);
        box(x0, x1, 0.03, 0.036, P.to, P.to + rim, 0xd8b23a);
        // THE LID: an unseen sheet over the pit's mouth, facing up, drawn after all else that is
        // solid and before the ground (`PIT_LID_ORDER`): it writes only depth, so the ground, which
        // lies flat across the mouth under the slab, is not drawn there, and you look down into the
        // pit. Things down in the pit are drawn before it, so they show. From below (in the pit) it
        // faces away and is not drawn. Not seen by rays, casts no shadow, has no ink.
        const lid = new THREE.Mesh(
          new THREE.PlaneGeometry(P.half * 2, P.to - P.from).rotateX(-Math.PI / 2).translate(P.x, 0.025, (P.from + P.to) / 2).applyMatrix4(turn),
          new THREE.MeshBasicMaterial({ colorWrite: false }),
        );
        lid.name = 'pitLid';
        lid.renderOrder = PIT_LID_ORDER;
        lid.raycast = () => {};
        lid.userData.noInk = true;
        lid.userData.noShadow = true;
        lid.matrixAutoUpdate = false;
        this.group.add(lid);
      }
      // Columns along the front and the back, and the rafters over them to the ridge.
      const bays = 4;
      for (let k = 0; k <= bays; k++) {
        const x = -hw + (BN.width * k) / bays;
        for (const z of [-hd, hd]) put(new THREE.BoxGeometry(0.28, BN.eaves, 0.28).translate(x, BN.eaves / 2, z), steel);
        for (const sz of [-1, 1]) {
          const run = len2(hd, BN.ridge - BN.eaves);
          const slope = Math.atan2(BN.ridge - BN.eaves, hd);
          put(new THREE.BoxGeometry(0.22, 0.34, run).rotateX(sz * slope).translate(x, (BN.eaves + BN.ridge) / 2, (sz * hd) / 2), steel);
        }
      }
      // The roof: two slopes of sheeting, a little over the walls.
      for (const sz of [-1, 1]) {
        const run = len2(hd + 0.5, BN.ridge - BN.eaves + 0.1);
        const slope = Math.atan2(BN.ridge - BN.eaves, hd);
        put(new THREE.BoxGeometry(BN.width + 0.8, 0.06, run).rotateX(sz * slope).translate(0, (BN.eaves + BN.ridge) / 2 + 0.2, (sz * (hd + 0.5)) / 2), roof);
      }
      // The back wall: blocks to 1.2 m, sheeting over them to the eaves.
      put(new THREE.BoxGeometry(BN.width, 1.2, 0.2).translate(0, 0.6, hd), block);
      put(new THREE.BoxGeometry(BN.width, BN.eaves - 1.2, 0.05).translate(0, 1.2 + (BN.eaves - 1.2) / 2, hd + 0.05), sheet);
      // The side walls, the same, with the gable over them up to the ridge.
      for (const sx of [-1, 1]) {
        put(new THREE.BoxGeometry(0.2, 1.2, BN.depth).translate(sx * hw, 0.6, 0), block);
        put(new THREE.BoxGeometry(0.05, BN.eaves - 1.2, BN.depth).translate(sx * (hw + 0.05), 1.2 + (BN.eaves - 1.2) / 2, 0), sheet);
        const gable = new THREE.Shape([new THREE.Vector2(-hd, BN.eaves), new THREE.Vector2(hd, BN.eaves), new THREE.Vector2(0, BN.ridge)]);
        put(new THREE.ShapeGeometry(gable).rotateY(Math.PI / 2).translate(sx * (hw + 0.05), 0, 0), sheet);
        put(new THREE.ShapeGeometry(gable).rotateY(-Math.PI / 2).translate(sx * (hw + 0.04), 0, 0), sheet);
      }
      // The beam over the open front.
      put(new THREE.BoxGeometry(BN.width, 0.4, 0.22).translate(0, BN.eaves - 0.2, -hd), steel);
      // The bays' lines on the floor, white, nose out.
      for (let k = 0; k <= BN.bays; k++) {
        const x = -hw + 1.4 + BN.bayWidth * k;
        put(new THREE.BoxGeometry(0.1, 0.01, 6).translate(x, 0.035, -hd + 3.4), 0xd9d6c8);
      }
      // The shelves: steel racking along the back wall, with their stock.
      const S = BACK.shelves;
      const zr = hd - S.out;
      const rack = (from: number, to: number, levels: number[]): void => {
        for (let x = from; x <= to + 1e-6; x += (to - from) / Math.max(1, Math.round((to - from) / 1.9))) {
          for (const dz of [-0.28, 0.28]) put(new THREE.BoxGeometry(0.06, levels[levels.length - 1] + 0.3, 0.06).translate(x, (levels[levels.length - 1] + 0.3) / 2, zr + dz), 0x2f4d6b);
        }
        for (const h of levels) put(new THREE.BoxGeometry(to - from + 0.08, 0.04, 0.62).translate((from + to) / 2, h - 0.02, zr), 0x8a8478);
      };
      rack(S.from, -9.9, [0.3, 0.62, 0.94]);
      rack(-9.1, S.to, [0.3, 1.06, 1.46]);
      // Planks on their rack: three to a shelf.
      for (const h of [0.3, 0.62, 0.94]) for (let k = 0; k < 3; k++) put(new THREE.BoxGeometry(2.4, 0.06, 0.32).translate((S.from - 9.9) / 2, h + 0.03 + k * 0.065, zr - 0.12 + (k % 2) * 0.04), 0x9a7a52, 'planks');
      // The racks' shelf tops (barn frame), to stand things on.
      const shelfTop = (x: number, y: number): number => {
        const levels = x <= -9.9 + 0.05 ? [0.3, 0.62, 0.94] : [0.3, 1.06, 1.46];
        return levels.filter((h) => h <= y + 0.01).pop() ?? 0;
      };
      // The supplies and tools on the shelves are drawn as the things themselves (view/itemsView.ts
      // `itemShape`: what you take off them is what you see; owner, 21 Nov 2026: "make some of
      // those recovery gear look a little bit more like the actual object"). Each: where its
      // copies stand along the shelf (dx), how far forward (dz, - toward you) and turned (yaw).
      const copies: Partial<Record<ItemKind, [number, number, number][]>> = {
        booster: [[0, 0, 0], [0.42, 0, 0]],
        batteries: [[0, 0, 0]],
        jerry: [[-0.2, 0, 0], [0.2, 0, 0]],
        water: [[-0.2, 0, 0], [0.2, 0, 0]],
        engineOil: [[-0.14, 0, 0], [0.14, 0, 0]],
        spray: [[-0.16, 0, 0], [-0.08, 0, 0], [0, 0, 0], [0.08, 0, 0], [0.16, 0, 0]],
        primer: [[-0.1, 0, 0], [0, 0, 0], [0.1, 0, 0]],
        paint: [[-0.1, 0, 0], [0, 0, 0], [0.1, 0, 0]],
        patchKit: [[-0.07, 0, 0], [0.07, 0, 0]],
        kitStarter: [[-0.14, 0, 0], [0.14, 0, 0]],
        kitCarb: [[-0.14, 0, 0], [0.14, 0, 0]],
        kitDistributor: [[-0.14, 0, 0], [0.14, 0, 0]],
        kitRadiator: [[-0.14, 0, 0], [0.14, 0, 0]],
        kitEngine: [[0, 0, 0]],
        link: [[0, 0.08, 0]],
        brush: [[-0.09, 0.1, 0], [0.09, 0.1, 0]],
        hammer: [[-0.1, 0.1, 0], [0.08, 0.1, 0]],
        // (Its handle pointing back into the shelf, clear of the batteries and the oil beside it.)
        jack: [[0, -0.18, -1.45]],
        // (The jet suit standing on the top shelf, its orange tank toward you.)
        jetsuit: [[0, 0, Math.PI]],
      };
      // (Each place's drawn stock is boxed as it goes, for taking it off: SHELF_BOXES.)
      const grow = (slot: { kind: string }, g: THREE.BufferGeometry): void => {
        g.computeBoundingBox();
        const box = SHELF_BOXES.get(slot.kind) ?? new THREE.Box3();
        SHELF_BOXES.set(slot.kind, box.union(g.boundingBox!));
      };
      for (const slot of SHELF_STOCK) {
        const kind = slot.kind as ItemKind;
        const list = copies[kind];
        if (list) {
          const { geos, bottom } = itemShape(kind);
          const top = shelfTop(slot.x, slot.y);
          for (const [dx, dz, yaw] of list)
            for (const g of geos) {
              const placed = g.clone().rotateY(yaw).translate(slot.x + dx, top - bottom + 0.002, zr + dz).applyMatrix4(turn);
              grow(slot, placed);
              parts.push(placed);
            }
          continue;
        }
        const at = (g: THREE.BufferGeometry, c: number, dx = 0, dy = 0, dz = 0, paint?: string) => {
          const placed = g.translate(slot.x + dx, slot.y + dy, zr + dz);
          put(placed, c, paint);
          grow(slot, placed);
        };
        switch (slot.kind) {
          case 'shovel':
            // Two leaning on the rack's end: shaft and blade.
            for (const d of [-0.12, 0.12]) {
              for (const [g, c] of [
                [new THREE.CylinderGeometry(0.02, 0.02, 1.1, 6).rotateX(-0.25).translate(slot.x + d, 0.75, zr + 0.05), 0x8a6a42],
                [new THREE.BoxGeometry(0.24, 0.3, 0.02).rotateX(-0.25).translate(slot.x + d, 0.17, zr + 0.2), 0x4a4d50],
              ] as [THREE.BufferGeometry, number][]) {
                put(g, c);
                grow(slot, g);
              }
            }
            break;
          case 'strap':
            // Tree straps rolled up, each with its snatch block (the kit's colours, view/kitView.ts):
            // the webbing's roll on its side, and the block beside it, two steel cheeks round a sheave with its hook.
            for (const d of [0, 0.48]) {
              at(new THREE.CylinderGeometry(0.11, 0.11, 0.1, 12).rotateZ(Math.PI / 2), 0xc27a1e, d - 0.05, 0.11 - 0.06, -0.04);
              at(new THREE.CylinderGeometry(0.04, 0.04, 0.102, 10).rotateZ(Math.PI / 2), 0x8a5418, d - 0.05, 0.11 - 0.06, -0.04);
              for (const s of [-1, 1]) at(new THREE.CylinderGeometry(0.075, 0.075, 0.012, 12).rotateZ(Math.PI / 2), 0x4c5052, d + 0.13 + s * 0.022, 0.075 - 0.06, 0.04);
              at(new THREE.CylinderGeometry(0.055, 0.055, 0.03, 12).rotateZ(Math.PI / 2), 0x2a2c2e, d + 0.13, 0.075 - 0.06, 0.04);
              at(new THREE.TorusGeometry(0.035, 0.009, 6, 10, Math.PI * 1.4).rotateZ(Math.PI * 0.3), 0x8a8d8f, d + 0.13, 0.17 - 0.06, 0.04);
            }
            break;
          case 'puller':
            // Hand winches hung on the back wall on pegs, each its yellow body, the wire coiled beside it and the lever's handle along it (view/kitView.ts).
            for (const d of [-0.32, 0.32]) {
              at(new THREE.CylinderGeometry(0.015, 0.015, 0.2, 6).rotateX(Math.PI / 2), 0x2f4d6b, d, 0.12, 0.18);
              at(new THREE.BoxGeometry(0.5, 0.15, 0.11), 0xb8902a, d, 0, 0.18);
              at(new THREE.BoxGeometry(0.52, 0.03, 0.125), 0x4c5052, d, 0.075, 0.18);
              // (The coil up behind the body, against the wall, clear of the tag below.)
              at(new THREE.TorusGeometry(0.16, 0.03, 6, 14), 0x8a8d8f, d, 0.1, 0.26);
              at(new THREE.CylinderGeometry(0.016, 0.016, 0.7, 6).rotateZ(Math.PI / 2), 0x4c5052, d, -0.03, 0.11);
            }
            break;
          case 'bag':
            // Lifting bags rolled up and strapped, hung on a peg, their hoses coiled over them (view/kitView.ts's colours).
            at(new THREE.CylinderGeometry(0.015, 0.015, 0.2, 6).rotateX(Math.PI / 2), 0x2f4d6b, 0, 0.16, 0.18);
            at(new THREE.CylinderGeometry(0.13, 0.13, 0.5, 12).rotateZ(Math.PI / 2), 0xc4502a, 0, 0.02, 0.18);
            for (const d of [-0.13, 0.13]) at(new THREE.TorusGeometry(0.135, 0.012, 4, 14).rotateY(Math.PI / 2), 0xc27a1e, d, 0.02, 0.18);
            at(new THREE.TorusGeometry(0.17, 0.02, 5, 16), 0x1c1d1e, 0, 0.1, 0.28);
            break;
          case 'ramp':
            // A pair of drive-up ramps on the floor in front of the planks' rack, along it, nested toe to toe (view/kitView.ts's shape and paint).
            at(rampGeometry().rotateY(Math.PI / 2), 0xb5521c, 0, 0, -0.58);
            at(rampGeometry().rotateY(-Math.PI / 2), 0xb5521c, 0, 0, -1.0);
            break;
          case 'rope':
            // Kinetic ropes coiled down, as the kit's (its cord colour), with their soft eyes.
            at(new THREE.TorusGeometry(0.2, 0.045, 6, 18).rotateX(Math.PI / 2), 0xb9a36a, 0, 0.045 - 0.06);
            at(new THREE.TorusGeometry(0.19, 0.045, 6, 18).rotateX(Math.PI / 2), 0xa8935c, 0, 0.13 - 0.06);
            at(new THREE.TorusGeometry(0.05, 0.02, 5, 10), 0xb9a36a, 0.2, 0.08 - 0.06, -0.12);
            break;
        }
      }
      // A tag on the shelf's edge under each thing: its name and price, coloured by its category (I4).
      // (Their own lettering, one more draw call: a tag is a long low strip, one line, where the signs are squarer.)
      const colours = CONFIG.inventory.colours;
      const tagAt = (lx: number, lz: number): [number, number] => [b.x + lx * Math.cos(b.yaw) + lz * Math.sin(b.yaw), b.z - lx * Math.sin(b.yaw) + lz * Math.cos(b.yaw)];
      for (const slot of SHELF_STOCK) {
        const tag = SHELF_TAGS[slot.kind];
        if (!tag) continue;
        // Just under the edge of the shelf it stands on (a thing stands 6 cm over its shelf; the
        // planks lie on theirs). The shovels lean at the end of the planks' rack: their tag on the post.
        // (The ramps lie on the floor in front of the planks' rack: their tag on its middle shelf's edge.)
        const edge = slot.kind === 'plank' ? slot.y : slot.kind === 'ramp' ? 0.62 : slot.y - 0.06;
        const ty = slot.kind === 'shovel' ? 0.75 : edge - 0.075;
        const [tx, tz] = tagAt(slot.x, zr - 0.33);
        shelfTags.push({ text: `${tag.name}  £${CONFIG.shop.kit[slot.kind] ?? 0}`, pos: [tx, y + ty, tz], rot: [0, b.yaw + Math.PI, 0], w: 0.38, h: 0.13, board: colours[shelfCategory(slot.kind)], ink: '#1d2a1c' });
      }
      // The bay by the back wall where ordered parts are left: marked out in yellow.
      {
        const x0 = BACK.pallets[0] - 1;
        const x1 = BACK.pallets[BACK.pallets.length - 1] + 0.8;
        const z0 = hd - BACK.palletOut - 1.1;
        const z1 = hd - 0.25;
        for (const [ax, az, w, d] of [[(x0 + x1) / 2, z0, x1 - x0, 0.1], [(x0 + x1) / 2, z1, x1 - x0, 0.1], [x0, (z0 + z1) / 2, 0.1, z1 - z0], [x1, (z0 + z1) / 2, 0.1, z1 - z0]] as const) put(new THREE.BoxGeometry(w, 0.012, d).translate(ax, 0.035, az), 0xe0b021);
      }
      // Signs: the barn's name over its front, and boards over the shelves and the parts' bay.
      const face = (lx: number, lz: number): [number, number] => [b.x + lx * Math.cos(b.yaw) + lz * Math.sin(b.yaw), b.z - lx * Math.sin(b.yaw) + lz * Math.cos(b.yaw)];
      const [fx, fz] = face(0, -hd - 0.13);
      labels.push({ text: 'RECOVERY WORKS', pos: [fx, y + BN.eaves - 0.2, fz], rot: [0, b.yaw + Math.PI, 0], w: 4.2, h: 0.62, board: '#ece4cb', ink: '#1d2a1c' });
      {
        const [sx, sz] = face((BACK.pallets[0] + BACK.pallets[BACK.pallets.length - 1]) / 2, hd - 0.04);
        labels.push({ text: 'PARTS IN', pos: [sx, y + 2.15, sz], rot: [0, b.yaw + Math.PI, 0], w: 1.8, h: 0.4, board: '#ece4cb', ink: '#1d2a1c' });
      }
      // Over the shelves, a sign for each section in its category's colour (I4): as wide as its section, a short one smaller.
      for (const sec of SHELF_SECTIONS) {
        const [sx, sz] = face((sec.from + sec.to) / 2, hd - 0.04);
        const w = Math.min(1.8, sec.to - sec.from - 0.06);
        const h = Math.min(0.4, w * 0.3);
        labels.push({ text: sec.text, pos: [sx, y + 2.15, sz], rot: [0, b.yaw + Math.PI, 0], w, h, board: CONFIG.inventory.colours[sec.cat], ink: '#1d2a1c' });
      }
    }
    // The plantation: one conifer, drawn once for every tree (a single draw call). The anchor
    // trees above are the ones you can winch from; these are the forest round them.
    if (REGION.trees.length && CONFIG.trees.look === 'rich') {
      // (The PC's trees: kinds of tree in bands by distance, swaying: view/treeField.ts.)
      this.trees = new TreeField();
      this.group.add(this.trees.group);
    } else if (REGION.trees.length) {
      // (Open cones with no undersides and a four-sided trunk: 26 triangles a tree.)
      const conifer = mergeParts([
        part(new THREE.CylinderGeometry(0.12, 0.2, 2.2, 4, 1, true).translate(0, 1.1, 0), BARK),
        part(new THREE.ConeGeometry(1.7, 4.2, 6, 1, true).translate(0, 3.6, 0), tiers[0]),
        part(new THREE.ConeGeometry(1.25, 3.6, 6, 1, true).translate(0, 5.9, 0), tiers[1]),
        part(new THREE.ConeGeometry(0.75, 2.8, 6, 1, true).translate(0, 7.8, 0), tiers[2]),
      ]);
      const leaf = flatMaterial({ side: THREE.DoubleSide });
      // In tiles the size of the ground's, each its own group of copies, so a tile out of view isn't drawn.
      const span = forestSpan();
      const byTile = new Map<string, [number, number, number][]>();
      for (const t of REGION.trees) {
        const key = `${Math.floor(t[0] / span)},${Math.floor(t[1] / span)}`;
        if (!byTile.has(key)) byTile.set(key, []);
        byTile.get(key)!.push(t);
      }
      const m = new THREE.Matrix4();
      const q = new THREE.Quaternion();
      const up = new THREE.Vector3(0, 1, 0);
      for (const trees of byTile.values()) {
        const forest = new THREE.InstancedMesh(conifer, leaf, trees.length);
        trees.forEach(([x, z, size], i) => {
          q.setFromAxisAngle(up, (x * 12.9898 + z * 78.233) % 6.283);
          m.compose(new THREE.Vector3(x, groundHeight(x, z) - 0.15, z), q, new THREE.Vector3(size, size * (0.9 + 0.2 * Math.abs(Math.sin(x + z))), size));
          forest.setMatrixAt(i, m);
        });
        forest.name = 'forest';
        forest.computeBoundingSphere();
        this.group.add(forest);
        // (A compact place's woods are close and all in range: drawn less far, `compact.trees.range`.)
        this.forest.push(REGION.fine ? Object.assign(forest, { range: CONFIG.terrain.treeRange * CONFIG.compact.trees.range }) : forest);
      }
    }
    // Buildings: plain low shapes in stone, slate and tin, each turned to face its track.
    const SC = CONFIG.scenery;
    for (const b of REGION.buildings) {
      const [w, d] = SC.footprint[b.kind];
      const at = new THREE.Matrix4().makeRotationY(b.yaw).setPosition(b.x, groundHeight(b.x, b.z), b.z);
      const add = (g: THREE.BufferGeometry, c: number): void => void parts.push(part(g.applyMatrix4(at), c));
      /** A pitched roof over a box `w` by `d`: its ridge along the width, `rise` high, sitting at `y`. */
      const roof = (y: number, rise: number, c: number, over = 0.3): void => {
        const g = new THREE.BufferGeometry();
        const hw = w / 2 + over;
        const hd = d / 2 + over;
        g.setAttribute('position', new THREE.Float32BufferAttribute([-hw, y, -hd, hw, y, -hd, hw, y + rise, 0, -hw, y + rise, 0, -hw, y, hd, hw, y, hd], 3));
        g.setIndex([0, 3, 2, 0, 2, 1, 4, 5, 2, 4, 2, 3, 0, 4, 3, 1, 2, 5]);
        add(g.toNonIndexed(), c);
      };
      if (b.kind === 'house') {
        add(new THREE.BoxGeometry(w, 2.6, d).translate(0, 1.3, 0), SC.stone);
        roof(2.6, 1.7, SC.slate);
        add(new THREE.BoxGeometry(0.6, 1.5, 0.6).translate(w / 2 - 0.7, 4.0, 0), SC.stone);
        add(new THREE.BoxGeometry(0.9, 1.9, 0.08).translate(-0.4, 0.95, -d / 2 - 0.04), 0x3d4a36);
        for (const x of [-2.4, 1.8]) add(new THREE.BoxGeometry(0.8, 0.8, 0.08).translate(x, 1.6, -d / 2 - 0.04), 0x20262b);
      } else if (b.kind === 'barn') {
        add(new THREE.BoxGeometry(w, 3.4, d).translate(0, 1.7, 0), SC.wood);
        roof(3.4, 1.6, SC.tin);
        add(new THREE.BoxGeometry(3.2, 2.9, 0.1).translate(0, 1.45, -d / 2 - 0.05), 0x2b2620);
      } else if (b.kind === 'byre') {
        // An open-fronted timber shed: a back wall, two side walls, a tin roof on posts, the front open to the track.
        add(new THREE.BoxGeometry(w, 3.3, 0.18).translate(0, 1.65, d / 2), SC.wood);
        for (const s of [-1, 1]) add(new THREE.BoxGeometry(0.18, 3.3, d).translate((s * w) / 2, 1.65, 0), SC.wood);
        for (const s of [-1, 1]) add(new THREE.BoxGeometry(0.22, 3.3, 0.22).translate((s * w) / 2, 1.65, -d / 2), 0x4a3a2a);
        add(new THREE.BoxGeometry(w + 0.3, 0.22, 0.22).translate(0, 3.3, -d / 2), 0x4a3a2a);
        roof(3.35, 1.1, SC.tin, 0.45);
      } else if (b.kind === 'bothy') {
        add(new THREE.BoxGeometry(w, 2.1, d).translate(0, 1.05, 0), SC.stone);
        roof(2.1, 1.3, SC.tin);
        add(new THREE.BoxGeometry(0.8, 1.7, 0.08).translate(0, 0.85, -d / 2 - 0.04), 0x4a3a2a);
        add(new THREE.BoxGeometry(0.5, 1.0, 0.5).translate(-w / 2 + 0.5, 3.0, 0), SC.stone);
      } else if (b.kind === 'hut') {
        add(new THREE.BoxGeometry(w, 2.2, d).translate(0, 1.1, 0), SC.wood);
        roof(2.2, 0.7, SC.tin, 0.2);
      } else if (b.kind === 'ruin') {
        // Three broken walls and a gable end, no roof.
        add(new THREE.BoxGeometry(w, 1.5, 0.5).translate(0, 0.75, d / 2), SC.stone);
        add(new THREE.BoxGeometry(0.5, 2.3, d).translate(-w / 2, 1.15, 0), SC.stone);
        add(new THREE.BoxGeometry(0.5, 1.0, d * 0.6).translate(w / 2, 0.5, d * 0.2), SC.stone);
        add(new THREE.BoxGeometry(w * 0.45, 0.8, 0.5).translate(-w * 0.27, 0.4, -d / 2), SC.stone);
      } else if (b.kind === 'cairn') {
        // A cairn: stones piled to a point, a little lopsided, on a top with the view.
        add(new THREE.DodecahedronGeometry(1.05, 0).scale(1, 0.55, 1).translate(0, 0.45, 0), SC.stone);
        add(new THREE.DodecahedronGeometry(0.72, 0).scale(1, 0.7, 1).translate(0.08, 1.05, -0.05), SC.stone);
        add(new THREE.DodecahedronGeometry(0.42, 0).translate(-0.05, 1.55, 0.06), SC.stone);
        add(new THREE.DodecahedronGeometry(0.22, 0).translate(0.02, 1.95, 0), 0x8f8a80);
      } else {
        // The mast: a lattice tower as one thin box, three stays, a dish.
        add(new THREE.BoxGeometry(0.45, 32, 0.45).translate(0, 16, 0), SC.steel);
        for (let k = 0; k < 3; k++) {
          const a = (k / 3) * Math.PI * 2;
          const stay = new THREE.CylinderGeometry(0.03, 0.03, len2(24, 13), 4);
          stay.rotateZ(Math.atan2(13, 24)).translate(6.5, 12, 0).rotateY(a);
          add(stay, 0x2c2f33);
        }
        add(new THREE.CylinderGeometry(0.9, 0.9, 0.2, 10).rotateX(Math.PI / 2).translate(0, 27, -0.4), 0xd8d8d2);
        add(new THREE.BoxGeometry(0.5, 0.5, 0.5).translate(0, 32.2, 0), 0xb8402c);
      }
    }
    // Bushes and reeds: small, many, and drawn only near you (`bushRange`), in the forest's tiles.
    if (REGION.bushes.length) {
      const bush = mergeParts([
        part(new THREE.IcosahedronGeometry(0.75, 0).scale(1, 0.7, 1).translate(0, 0.42, 0), SC.bush),
        part(new THREE.IcosahedronGeometry(0.42, 0).translate(0.4, 0.75, 0.15), SC.bushFlower),
      ]);
      const reed = mergeParts([-0.25, 0, 0.22, 0.4].map((x, k) => part(new THREE.ConeGeometry(0.09, 1.3 + 0.25 * k, 4, 1, true).translate(x, 0.65 + 0.12 * k, (k % 2) * 0.25 - 0.1), SC.reed)));
      const mat = flatMaterial({ side: THREE.DoubleSide });
      const span = forestSpan();
      const byTile = new Map<string, [number, number, number, number][]>();
      for (const b of REGION.bushes) {
        const key = `${b[3]}:${Math.floor(b[0] / span)},${Math.floor(b[1] / span)}`;
        if (!byTile.has(key)) byTile.set(key, []);
        byTile.get(key)!.push(b);
      }
      const mm = new THREE.Matrix4();
      const qq = new THREE.Quaternion();
      const yAxis = new THREE.Vector3(0, 1, 0);
      for (const list of byTile.values()) {
        const inst = new THREE.InstancedMesh(list[0][3] ? reed : bush, mat, list.length);
        list.forEach(([x, z, size], i) => {
          qq.setFromAxisAngle(yAxis, (x * 7.13 + z * 3.7) % 6.283);
          mm.compose(new THREE.Vector3(x, groundHeight(x, z) - 0.05, z), qq, new THREE.Vector3(size, size, size));
          inst.setMatrixAt(i, mm);
        });
        inst.name = 'bushes';
        inst.computeBoundingSphere();
        this.group.add(inst);
        this.forest.push(Object.assign(inst, { range: SC.bushRange }));
      }
    }
    const mesh = new THREE.Mesh(mergeParts(parts), flat);
    mesh.name = 'scenery';
    this.group.add(mesh, makeLabels(labels, { cellW: 512, cellH: 224 }));
    if (shelfTags.length) this.group.add(makeLabels(shelfTags, { cellW: 512, cellH: 158 }));
    if (gateLabels.length) this.group.add(makeLabels(gateLabels, { cellW: 1024, cellH: 290, font: '"Arial Black", Impact, system-ui, sans-serif' }));
    if (markerLabels.length) this.group.add(makeLabels(markerLabels, { cellW: 128, cellH: 128, font: '"Arial Black", Impact, system-ui, sans-serif' }));

    this.ring = new THREE.Mesh(new THREE.TorusGeometry(0.34, 0.025, 6, 20).rotateX(Math.PI / 2), new THREE.MeshBasicMaterial({ color: 0xffd866 }));
    this.ring.visible = false;
    this.group.add(this.ring);
  }

  /** Shows the ring where the hook would go on (a post, a tree, a point on another truck; null: nowhere). */
  markAnchor(at: readonly [number, number, number] | null): void {
    this.ring.visible = !!at;
    if (at) this.ring.position.set(at[0], at[1], at[2]);
  }
}

/** A thing on the barn's shelves by its category (I4): the recovery kit's kinds, else an item's `categoryOf`. */
export function shelfCategory(kind: string): 'kit' | 'tool' | 'supply' | 'equipment' | 'part' {
  return KIT_SHELF.has(kind) ? 'kit' : categoryOf(kind as ItemKind);
}
/**
 * The side of the squares the plantation and the bushes are drawn in (m): the ground's own tiles,
 * or, where those are small (a place with a fine grid: under 100 m), a few of them together, so
 * the trees are not that many more separate things to draw.
 */
function forestSpan(): number {
  const tile = CONFIG.terrain.tileCells * REGION.cell;
  return tile < 100 ? tile * Math.ceil(100 / tile) : tile;
}
const KIT_SHELF = new Set(['plank', 'shovel', 'strap', 'rope', 'lash', 'puller', 'bag', 'ramp']);
