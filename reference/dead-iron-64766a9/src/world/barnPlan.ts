import { CONFIG } from '../config';

/**
 * THE BARN'S FLOOR PLAN (CONFIG.made.barn; owner, 19 Nov 2026: the home base "a larger farm
 * shed where you can do a full renovation", with a shop and shelves of the rescue gear).
 *
 * The barn is placed by the estate (world/generate.ts: beside the road through the yard, its
 * open front to the road). Everything in it is laid out here in the barn's own frame, so the
 * simulation (where trucks stand, where ordered parts arrive) and the drawing (the walls, the
 * shelves, the board) agree:
 *   x  across the barn (as you look out of its open front, +x is to your right)
 *   z  from the middle toward the back wall (the open front is at z = -depth / 2)
 * `yaw` is the barn's heading as the estate's other things have one (rad about +y, 0 north):
 * its open front faces the way it heads, as a truck's nose does.
 *
 *     back wall (z = +depth/2)
 *   [ shelves of kit ] [bench] [board] [map]   [pallets for parts]
 *
 *   [bay 0]      [bay 1]      [bay 2]      [bay 3]      (trucks nose out)
 *     open front (z = -depth/2), the road beyond
 */
export interface BarnFrame {
  x: number;
  z: number;
  yaw: number;
}

const B = CONFIG.made.barn;

/** A point of the barn's own frame (x across, z back from the middle) in the estate. */
export function toWorld(b: BarnFrame, x: number, z: number): [number, number] {
  const c = Math.cos(b.yaw);
  const s = Math.sin(b.yaw);
  return [b.x + x * c + z * s, b.z - x * s + z * c];
}

/** A point of the estate in the barn's own frame. */
export function toBarn(b: BarnFrame, x: number, z: number): [number, number] {
  const c = Math.cos(b.yaw);
  const s = Math.sin(b.yaw);
  const ox = x - b.x;
  const oz = z - b.z;
  return [ox * c - oz * s, ox * s + oz * c];
}

/** Whether (x, z) is under the barn's roof, or within `grow` m of its walls. */
export function insideBarn(b: BarnFrame, x: number, z: number, grow = 0): boolean {
  const [lx, lz] = toBarn(b, x, z);
  return Math.abs(lx) < B.width / 2 + grow && Math.abs(lz) < B.depth / 2 + grow;
}

/** Where a truck stands in bay `k` (her middle), nose out to the road. */
export function bayAt(b: BarnFrame, k: number): { x: number; z: number; yaw: number } {
  const [x, z] = toWorld(b, -B.width / 2 + 1.4 + B.bayWidth * (k + 0.5), -B.depth / 2 + B.bayIn);
  return { x, z, yaw: b.yaw };
}

/** The workbench: by the back wall, a little left of the middle, facing out (as the old shed's faced the yard). */
export function barnBench(b: BarnFrame): { x: number; z: number; yaw: number } {
  const [x, z] = toWorld(b, -1.6, B.depth / 2 - 0.95);
  return { x, z, yaw: b.yaw };
}

/** Along the back wall (barn frame): the shelves of kit from `from` to `to` across, the board's and the map's middles, the pallets' row. */
export const BACK = {
  shelves: { from: -12.4, to: -4.4, out: 0.5 },
  board: 1.7,
  map: 4.3,
  pallets: [6.3, 8.3, 10.3, 12.1],
  palletOut: 1.2,
} as const;

/** A point on the back wall's face (barn frame x across) at height `y` above the floor, and the way into the barn from it. */
export function onBackWall(b: BarnFrame, x: number, out = 0.06): { x: number; z: number; yaw: number } {
  const [wx, wz] = toWorld(b, x, B.depth / 2 - out);
  // (Facing out of the wall, into the barn: the way its open front faces.)
  return { x: wx, z: wz, yaw: b.yaw };
}

/** Where ordered parts arrive: a pallet's middle (estate), by the back wall, right of the board. */
export function palletAt(b: BarnFrame, k: number): { x: number; z: number; yaw: number } {
  const [x, z] = toWorld(b, BACK.pallets[k % BACK.pallets.length], B.depth / 2 - BACK.palletOut);
  return { x, z, yaw: b.yaw };
}

/**
 * Where an ordered part too heavy for hands arrives (run 2, P7: an engine): out on the yard in
 * front of the barn's open side, in a row across it (`k`), where a wrecker's crane can reach it.
 */
export function heavyAt(b: BarnFrame, k: number): { x: number; z: number; yaw: number } {
  const [x, z] = toWorld(b, BACK.pallets[k % BACK.pallets.length], -B.depth / 2 - 4);
  return { x, z, yaw: b.yaw };
}

/** The parts washer (run 3, S3): a tank on legs by the back wall, left of the bench. */
export function barnWasher(b: BarnFrame): { x: number; z: number; yaw: number } {
  const [x, z] = toWorld(b, -3.45, B.depth / 2 - 0.7);
  return { x, z, yaw: b.yaw };
}

/** Where you stand at the start: in the middle of the barn's back, facing the board and the map. */
export function barnStart(b: BarnFrame): { x: number; z: number; yaw: number } {
  const [x, z] = toWorld(b, 2.4, B.depth / 2 - 4.2);
  return { x, z, yaw: b.yaw + Math.PI };
}

/**
 * The shelves' stock (barn frame: `x` across, `y` the shelf's height above the floor), one
 * place for each thing they hold; it never runs out. LAID OUT BY CATEGORY (docs/RESCUE_KIT_EASE_PLAN.md
 * 6.2, I4, change set 219), left to right, each section with its sign over it (`SHELF_SECTIONS`) and
 * its tags in its colour (`CONFIG.inventory.colours`): the RECOVERY KIT (the planks' rack at the left
 * end, a pair of drive-up ramps on the floor in front of it, the shovels leaning at its end, hand winches and lifting bags on pegs over it, then the straps
 * and ropes at the long rack's left end); EQUIPMENT (booster packs, the jack, drain pans); SUPPLIES
 * (the cans on the bottom shelf, the sprays, filler and track links in the middle, the
 * rebuild kits on top); and at the right end PARTS (batteries, the engine kit). (The hand tools, the wire
 * brush, the hammer, the primer and the paint, are every player's own in the backpack since change set 270.)
 * Heavy things on the bottom shelf. The long rack's shelves are at 0.3, 1.06 and 1.46 m, its
 * uprights at x = -9.1, -6.75 and -4.4 (nothing stands across one); a tag is 0.38 m wide, so things on
 * one shelf stand 0.42 m apart or more.
 */
export const SHELF_STOCK: readonly { kind: string; x: number; y: number }[] = [
  // Recovery kit.
  { kind: 'plank', x: -11.15, y: 0.62 },
  // (Drive-up ramps, change set 229: a pair on the floor in front of the planks' rack, their tag on its middle shelf.)
  { kind: 'ramp', x: -10.45, y: 0 },
  { kind: 'shovel', x: -9.65, y: 0.85 },
  { kind: 'puller', x: -11.15, y: 1.62 },
  { kind: 'bag', x: -10.2, y: 1.62 },
  { kind: 'strap', x: -8.85, y: 1.12 },
  { kind: 'rope', x: -8.75, y: 0.36 },
  // Equipment.
  { kind: 'booster', x: -8.0, y: 1.12 },
  { kind: 'jack', x: -8.0, y: 0.36 },
  { kind: 'drainPan', x: -7.57, y: 0.36 },
  // (The jet suit, change set 292: on the top shelf over the booster packs, where nothing else stands.)
  { kind: 'jetsuit', x: -7.75, y: 1.5 },
  // Supplies.
  { kind: 'jerry', x: -7.15, y: 0.36 },
  { kind: 'water', x: -6.4, y: 0.36 },
  { kind: 'engineOil', x: -5.8, y: 0.36 },
  { kind: 'oilFilter', x: -5.28, y: 0.36 },
  { kind: 'spray', x: -7.15, y: 1.12 },
  { kind: 'patchKit', x: -6.0, y: 1.12 },
  { kind: 'link', x: -5.4, y: 1.12 },
  { kind: 'kitStarter', x: -7.15, y: 1.5 },
  { kind: 'kitCarb', x: -6.45, y: 1.5 },
  { kind: 'kitDistributor', x: -5.98, y: 1.5 },
  { kind: 'kitRadiator', x: -5.5, y: 1.5 },
  // Parts, and a tool.
  { kind: 'batteries', x: -4.78, y: 0.36 },
  { kind: 'kitEngine', x: -4.75, y: 1.5 },
];

/**
 * The signs over the shelves' sections (barn frame x across): each sign from `from` to `to`, kept
 * within its section and clear of the barn's back column at x = -6.5; the category whose colour it is.
 */
export const SHELF_SECTIONS: readonly { text: string; from: number; to: number; cat: 'kit' | 'equipment' | 'supply' | 'part' }[] = [
  { text: 'RECOVERY KIT', from: -12.4, to: -8.25, cat: 'kit' },
  { text: 'EQUIPMENT', from: -8.25, to: -7.45, cat: 'equipment' },
  { text: 'SUPPLIES', from: -6.3, to: -4.95, cat: 'supply' },
  { text: 'PARTS', from: -4.95, to: -4.4, cat: 'part' },
];

/**
 * The tag on the shelf's edge under each thing (owner, 21 Nov 2026: "the recovery gear and the
 * repair gear needs better labeling. I can't tell what's what"): its name, and its price under
 * it (sceneryView), coloured by its category (I4: `CONFIG.inventory.colours`; view/sceneryView.ts `shelfCategory`).
 */
export const SHELF_TAGS: Record<string, { name: string }> = {
  plank: { name: 'PLANKS' },
  shovel: { name: 'SHOVELS' },
  strap: { name: 'STRAP + BLOCK' },
  rope: { name: 'KINETIC ROPE' },
  puller: { name: 'HAND WINCH' },
  bag: { name: 'LIFTING BAG' },
  ramp: { name: 'RAMPS (EACH)' },
  jack: { name: 'JACK' },
  jetsuit: { name: 'JET SUIT' },
  link: { name: 'TRACK LINKS' },
  booster: { name: 'BOOSTER PACK' },
  batteries: { name: 'BATTERIES' },
  jerry: { name: 'FUEL' },
  water: { name: 'WATER' },
  engineOil: { name: 'ENGINE OIL' },
  spray: { name: 'START SPRAY' },
  primer: { name: 'PRIMER' },
  paint: { name: 'PAINT' },
  patchKit: { name: 'FILLER' },
  brush: { name: 'WIRE BRUSH' },
  hammer: { name: 'HAMMER' },
  kitStarter: { name: 'STARTER KIT' },
  kitCarb: { name: 'CARB KIT' },
  kitDistributor: { name: 'POINTS + CAP' },
  kitRadiator: { name: 'RADIATOR CORE' },
  kitEngine: { name: 'ENGINE KIT' },
};

/** Where a thing on the shelves is taken from (estate x, z, and its height above the floor). */
export function shelfAt(b: BarnFrame, slot: { x: number; y: number }): { x: number; z: number; y: number } {
  const [x, z] = toWorld(b, slot.x, CONFIG.made.barn.depth / 2 - BACK.shelves.out);
  return { x, z, y: slot.y };
}
