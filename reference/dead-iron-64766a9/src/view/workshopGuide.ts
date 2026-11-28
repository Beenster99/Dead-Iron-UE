import * as THREE from 'three';
import { CONFIG } from '../config';

/**
 * THE WORKSHOP SHEETS (owner, 21 Nov 2026: "quite hard to figure out how to do these full-on
 * jobs ... a visual guide ... up on the wall of the shed so that you can study it"). A printed
 * sheet for each of the big jobs, numbered steps each with a small drawing, pinned in a row on
 * the barn's side wall (on a place with no barn, on a board by the shed). Drawn once each, in
 * code, as the paper map is (view/paperMap.ts). They say how a job is DONE, never what is wrong
 * with any truck (that is still the gauges', the smoke's and the old mechanic's).
 *
 * Desktop: look at one and click to take it down and read it up close (`App.updateGuides`).
 */

/** The little drawings beside the steps. */
type Icon =
  | 'craneBox'
  | 'legs'
  | 'slew'
  | 'luff'
  | 'hoist'
  | 'hook'
  | 'guide'
  | 'bonnet'
  | 'bolts'
  | 'craneOver'
  | 'liftOut'
  | 'setDown'
  | 'unhook'
  | 'board'
  | 'lowerIn'
  | 'start'
  | 'tow'
  | 'gearbox'
  | 'twoHands'
  | 'nuts'
  | 'jack'
  | 'pump'
  | 'wheelOff'
  | 'wheelOn'
  | 'jackDown'
  | 'backUp'
  | 'ramps'
  | 'deckHook'
  | 'winchIn'
  | 'drive'
  | 'rolled'
  | 'rollHook'
  | 'rollUp'
  | 'bleed'
  | 'winchHome'
  | 'brush'
  | 'weld'
  | 'hammer'
  | 'primer'
  | 'paint'
  | 'restored'
  | 'stand'
  | 'battery'
  | 'jerry'
  | 'primeLever'
  | 'oilStop'
  | 'sprayCan'
  | 'drainPan'
  | 'sumpPlug'
  | 'oilFilter'
  | 'oilFill'
  | 'washer'
  | 'kitBox';

export interface GuideStep {
  icon: Icon;
  /** What to do, in plain words. */
  text: string;
  /** How, by hand: the desktop's and the headset's ways (smaller, under it). */
  how?: string;
}
export interface Guide {
  title: string;
  /** A line under the title: what the job is for. */
  sub: string;
  /** What you need for it. */
  need: string;
  steps: GuideStep[];
}

/** The sheets, in the order they hang (left to right). */
export const GUIDES: Guide[] = [
  {
    // (Owner, 23 Nov 2026: "more guidance on how to fix the engine, ie. where to put tools or where to pump or spanner". The checks in the order a mechanic makes them: how each is done, never which one she needs.)
    title: 'GETTING A DEAD DIESEL GOING',
    sub: 'The checks a mechanic makes on an engine that will not start, in order. Her dials, her smoke and her sound tell you which one she needs.',
    need: 'You need: the multimeter (1), the spanner (2), penetrating oil (3); diesel, the booster pack or charged batteries, starting spray (her kit, or the barn).',
    steps: [
      { icon: 'bonnet', text: "OPEN HER UP. The Ranger, Surveyor and Carrier: her LEFT bonnet panel (the fuel side). The Scout and Wayfarer: the bonnet lid. The Drover: tip her cab. Then hold any tool: every place on her it is used at is RINGED and named.", how: 'Turn the RINGS off or on in the menu: Settings, Where tools go.' },
      { icon: 'battery', text: 'BATTERIES: the locker under the back of her cab, right side. Open its flap and hold the MULTIMETER by them: 25 volts or so is charged, 21 is flat. Low: clamp the booster pack\'s leads on them, or put a charged pair in.', how: 'Desktop: look at them with the meter out; click with the pack.  VR: hold the meter there; let the pack go at the locker.' },
      { icon: 'jerry', text: "FUEL: the filler cap off, and look down the neck. Dry: tip a jerry can over it. Look at the little GLASS BOWL under her fuel filter too: water lies in it as a clear layer under the amber; the tap under the bowl lets it out.", how: 'Desktop: look at the filler and hold the click.  VR: tip the can over it.' },
      { icon: 'bleed', text: 'AIR IN THE LINE (after a dry tank, or once she has lain over): the SPANNER on the BLEED SCREW, on top of the fuel filter. A turn opens it.', how: 'Desktop: look at it and click.  VR: the jaws on it, and turn your wrist.' },
      { icon: 'primeLever', text: 'PUMP THE PRIMING LEVER, low on the side of the engine below the filter, until clear fuel runs from the screw with no froth. Then the spanner on the screw again to shut it.', how: 'Desktop: click the lever, it pumps itself; click again to stop.  VR: grip it and pump.' },
      { icon: 'oilStop', text: 'THE STOP LEVER (the red knob on the injection pump): a squirt of PENETRATING OIL on it, then work it up and down by hand until it moves freely.', how: 'Desktop: oil (3), look at it and click; then click the lever.  VR: the spout to it and the trigger; grip the lever.' },
      { icon: 'sprayCan', text: 'STILL WON\'T CATCH: STARTING SPRAY into her AIR INTAKE, a second or two while someone cranks her. Not too much: she knocks, and it wears her engine.', how: 'Desktop: look at the intake, hold the click.  VR: the nozzle to it, hold the trigger.' },
    ],
  },
  {
    // (Owner, 23 Nov 2026: "an oil change thing for engines ... a drip pan underneath it and you undo a sump plug, and then you fill it up with fresh oil and you put an oil filter in". Change set 233.)
    title: 'AN OIL CHANGE',
    sub: 'Old oil is black on the dipstick, and her oil pressure falls. Fresh oil and a new filter put it right.',
    need: 'You need: a drain pan and an oil filter (by the bench, or the barn\'s shelves), the spanner (2), a can or two of engine oil.',
    steps: [
      { icon: 'drainPan', text: 'The DRAIN PAN under her SUMP: carry it to her side, under the engine, and set it down there (its ring shows where). Drive her up on the RAMPS first, or crouch to see under her.', how: 'Desktop: look under her at the ring and click.  VR: hold it there, trigger.' },
      { icon: 'sumpPlug', text: 'The SPANNER on the SUMP PLUG, low on the back of the sump: it comes out and her old oil runs into the pan. Never with the engine running: she would pump it all out.', how: 'Desktop: look at it and click.  VR: the jaws on it, trigger.' },
      { icon: 'oilFilter', text: 'The OIL FILTER, the blue can on the left side of the block: hold the new one at it. First the old one unscrews (thrown away), then the new one screws on.', how: 'Desktop: click, and click again.  VR: trigger, and again.' },
      { icon: 'sumpPlug', text: 'When it has stopped running, the sump plug back in with the spanner. (Oil left in her mixes with the new: drain her right down.)' },
      { icon: 'oilFill', text: 'FRESH OIL: the filler cap off on top of the engine, and pour cans in until the dipstick reads FULL. It shows amber on the stick, not black.', how: 'Desktop: look at the filler and hold the click.  VR: tip the can over it.' },
      { icon: 'drainPan', text: 'Take the pan back to the bench: the old oil goes in the barn\'s drum. Run her: her oil pressure is up on the OIL dial.' },
    ],
  },
  {
    // (Owner, 24 Nov 2026: "I don't know how to use the engine rebuild kit or the starter kit or the carb kit or the points and cap kit". Change set 243.)
    title: 'REBUILDING A PART',
    sub: 'A starter that will not turn her, a radiator that leaks, a worn or seized engine: off her, cleaned, rebuilt with a kit, and back on.',
    need: 'You need: the spanner (2), the parts washer by the bench, the kit for the part (the shelves\' top row). An engine: the engine crane too.',
    steps: [
      { icon: 'bolts', text: 'TAKE IT OFF: the spanner on its bolts (hold the spanner and its fixings are ringed). The STARTER is low on the right side of her engine, the RADIATOR at her front behind the grille. An ENGINE comes out on the crane (its sheet).', how: 'Desktop: look at a bolt, hold the click; then click the part to take it.  VR: hold the trigger on a bolt; grip the part.' },
      { icon: 'washer', text: 'WASH IT: carry it to the PARTS WASHER, the steel tank on legs by the bench, and hold it there until it is clean. A grimy part cannot be rebuilt.', how: 'Desktop: look at the washer, hold the click (the line at the bottom says grimy or clean).  VR: hold it in the tank, the trigger held.' },
      { icon: 'stand', text: 'LAY IT DOWN in the barn, or clamp it on a WORK STAND. Rebuilding is the workshop\'s job: not out in the field.' },
      { icon: 'kitBox', text: 'THE KIT, held at the part until it reads 100%: the STARTER REBUILD KIT for a starter (worn, or seized); the RADIATOR CORE for a radiator that leaks; the ENGINE REBUILD KIT for an engine that is worn or seized. The kit is used up.', how: 'Desktop: look at the part, hold the click.  VR: the kit at it, the trigger held.' },
      { icon: 'lowerIn', text: 'PUT IT BACK: carry it to her and let it go at its place (an engine down on the crane), then its bolts back in with the spanner.' },
      { icon: 'start', text: 'The CARBURETTOR KIT and the DISTRIBUTOR KIT (points and cap) are for petrol engines: none in the yard yet. Spark plugs come clean in the washer itself.' },
    ],
  },
  {
    title: "WORKING THE DROVER'S CRANE",
    sub: 'The Wetherby Drover: the crane over her rear wheels lifts engines, gearboxes and wrecks.',
    need: 'You need: the Drover, her engine running (the crane works off it). Best with two of you.',
    steps: [
      { icon: 'craneBox', text: "The crane's box is on her LEFT side, above her back wheels: eight buttons in pairs. Hold one to work it.", how: 'Desktop: look at a button and hold the left click.  VR: press it with a finger.' },
      { icon: 'legs', text: 'LEGS first: the top button puts her legs out and down, the bottom one brings them up. Set, she hardly leans when the jib lifts out to the side.' },
      { icon: 'slew', text: 'SLEW turns the jib right round, over her tail or her sides. It starts stowed forward along her: slew it round to work.' },
      { icon: 'luff', text: 'JIB raises or lowers it. Lower reaches further out; higher lifts the load higher.' },
      { icon: 'hoist', text: 'HOIST lets the hook down on its cable (right to the ground) or winds it up.' },
      { icon: 'hook', text: 'Take the hook and put it on a lifting eye or a tow hook.', how: 'Desktop: look at the hook and click, carry it, look at the eye and click.  VR: grip it, let go at the eye.' },
      { icon: 'guide', text: 'A load swings as the jib turns. The other player steadies it by hand. It is heavy: a hand only nudges it.', how: 'Desktop: look at it, hold the left button, move the mouse.  VR: grip it and move your hand.' },
    ],
  },
  {
    title: 'TAKING AN ENGINE OUT',
    sub: 'A worn or seized engine is not mended out there: it comes out whole, by crane.',
    need: 'You need: the barn\'s engine crane (in front of the shelves) or the Drover and hers, the spanner (2).',
    steps: [
      { icon: 'bonnet', text: 'Open her up. The Ranger, Surveyor and Carrier: both bonnet side panels up, and the bonnet TOP off (its four bolts out with the spanner, then lift it off). The Scout and Wayfarer: bonnet up. The Drover: tip her cab (yellow CAB TILT button behind it).' },
      { icon: 'bolts', text: 'The FOUR MOUNTING BOLTS, low on the sides of the engine block: the spanner on each one. The line at the bottom says how many are still in.', how: 'Desktop: spanner (2), look at a bolt, hold the left click.  VR: its head on the bolt, hold the trigger.' },
      { icon: 'craneOver', text: 'The ENGINE CRANE: push it by its handle until its legs are under her front and its boom\'s head over the engine (the buttons on its mast: BOOM, CHAIN). Out in the field, the Drover: back her up, legs down, slew and luff until the hook hangs over the bonnet.' },
      { icon: 'hook', text: 'Let the hook down, take it and put it on the LIFTING EYE on top of the engine.' },
      { icon: 'liftOut', text: "HOIST IN. If the truck lifts by her engine, a bolt is still in: let her down and find it. With all four out, the engine rises out of her and hangs." },
      { icon: 'setDown', text: 'Slew it clear and let it down slowly onto the ground (or a truck\'s deck), the other player steadying it.' },
      { icon: 'unhook', text: 'Once it rests on its feet, take the hook off it. (Not before: it would drop.)' },
    ],
  },
  {
    title: 'PUTTING AN ENGINE IN',
    sub: 'An engine of her size, from the board or out of another truck.',
    need: 'You need: the engine, the barn\'s engine crane (or the Drover), the spanner (2). Her gearbox in first.',
    steps: [
      { icon: 'board', text: "Buy one on the barn's board (Engine and running gear): it must be her size. It is left standing on the yard outside the barn, for the crane." },
      { icon: 'hook', text: 'Hook its lifting eye and hoist it up clear of the ground.' },
      { icon: 'craneOver', text: 'Bring the truck and the crane together: the engine crane pushed in with its legs under her front, or the Drover slewed and luffed, until it hangs right over her empty engine bay.' },
      { icon: 'lowerIn', text: 'Let it down SLOWLY, the other player guiding it by hand. It seats with a clunk when it is lined up over her mounts, eye over eye. Too fast, or off line, and it will not.' },
      { icon: 'bolts', text: 'The four mounting bolts back in: the spanner on each, held until it is tight.' },
      { icon: 'unhook', text: 'Hook off. Close her up (the Ranger\'s bonnet top back on and bolted).' },
      { icon: 'start', text: 'Master switch on and start her.' },
    ],
  },
  {
    title: 'THE GEARBOX SWAP',
    sub: 'A stripped gearbox: she revs in gear and goes nowhere. It is a workshop job.',
    need: 'You need: a gearbox of her size, the Drover and her crane (the Scout\'s and Wayfarer\'s by hand), the spanner.',
    steps: [
      { icon: 'tow', text: 'Get her home: on the Carrier\'s deck, or towed in neutral.' },
      { icon: 'liftOut', text: 'Take her ENGINE OUT first (its sheet): the gearbox sits behind it, out of reach until it is gone.' },
      { icon: 'gearbox', text: 'The four bolts on the sides of the gearbox\'s case: the spanner on each.' },
      { icon: 'hook', text: "Hook the LIFTING EYE on top of the gearbox and hoist it out, as the engine. A light truck's (Scout, Wayfarer, 45 kg): lift it out with both hands.", how: 'VR: both grips on it.  Desktop: look at it and click.' },
      { icon: 'board', text: 'A new gearbox from the board: heavy for the big trucks, light for the Scout and the Wayfarer.' },
      { icon: 'lowerIn', text: 'Let it down onto its place (it seats only while the engine is still out) and bolt it in.' },
      { icon: 'start', text: 'Then her engine back in (its sheet), and she drives.' },
    ],
  },
  {
    title: 'CHANGING A WHEEL',
    sub: 'A tyre gone, a wheel broken, or one perished past pumping: put a wheel of her size on.',
    need: 'You need: the spanner (2), the jack (in every truck\'s kit), a wheel of her size.',
    steps: [
      { icon: 'nuts', text: 'Undo the wheel\'s NUTS first, while she stands on it. (In the air the wheel only turns.)' },
      { icon: 'jack', text: 'The JACK: hold it under the axle end, just inside the wheel, and click to stand it there.', how: 'VR: hold it there and pull the trigger.' },
      { icon: 'pump', text: 'Hold the click on its handle to pump her up, until the wheel is clear of the ground.', how: 'VR: the trigger held at the handle\'s end.' },
      { icon: 'wheelOff', text: 'Click the wheel to lift it off. It is heavy.', how: 'VR: both hands.' },
      { icon: 'wheelOn', text: 'A wheel of her size (off another truck, or from the board: heavy for the big trucks, light for the Scout) goes on with a click at the hub. Then the nuts back in.' },
      { icon: 'jackDown', text: 'Hold the click on the jack again to let her down. A quick click takes the jack away.', how: 'VR: the grip takes it.' },
    ],
  },
  {
    title: 'A WRECK ONTO THE CARRIER',
    sub: "The Lomond Carrier's deck takes one truck (up to 8 tonnes) home when she can't be mended out there.",
    need: 'You need: the Carrier, her engine running.',
    steps: [
      { icon: 'backUp', text: 'Back the Carrier up to the wreck, in line with her and close: her ramps must reach.' },
      { icon: 'ramps', text: 'Let the RAMPS down.', how: 'A hand on a ramp, or look at it and click.' },
      { icon: 'deckHook', text: "Take the hook from the Carrier's tail and put it on the wreck's front (or rear) TOW HOOK. If anyone can get in her: handbrake off, in neutral; she comes up easier." },
      { icon: 'winchIn', text: 'Hold IN on the winch box (the back of the deck, her left side). The wreck climbs the ramps on her own wheels and is strapped at the headboard.' },
      { icon: 'drive', text: 'Take a wheel STRAP from the deck for each wheel and put it over the wheel (a tank: one over each track). Then fold the ramps and drive home. She turns wide.' },
      { icon: 'ramps', text: 'To set her down: stopped, ramps down, engine running, her handbrake off, the straps off her wheels, and hold OUT: she rolls down the ramps held by the cable.' },
    ],
  },
  {
    title: 'RIGHTING A TRUCK ON HER SIDE',
    sub: 'Nothing else matters until she is back on her wheels.',
    need: 'You need: another truck with a winch (and a tree or post behind it, if it slides).',
    steps: [
      { icon: 'rolled', text: 'Bring the other truck round to the side her WHEELS are on (her underside), a cable\'s length off, facing her. Handbrake on.' },
      { icon: 'rollHook', text: 'Take its winch hook to her HIGH side: the chassis rail, or the edge of her cab roof. Hook it on.' },
      { icon: 'rollUp', text: 'Hold IN on the winch box on its front bumper. She tips up and drops onto her wheels.' },
      { icon: 'winchHome', text: 'Hook off, and hold IN to wind the cable home.' },
      { icon: 'bleed', text: 'Look to her fuel: lying over lets air into the line. Bleed it before she will start.' },
    ],
  },
  {
    title: 'RESTORING A PANEL',
    sub: 'Rusty, holed or dented sheet metal put right, on her or off her. Her body too.',
    need: 'You need: the wire brush, the hammer, primer and paint (all in your backpack), and the welder or a quick patch. The grinder and the welder want power.',
    steps: [
      { icon: 'stand', text: 'Take the panel off and clamp it on a WORK STAND by the bench: it is held up at working height, and turns round and tips over so every side can be got at.', how: 'Desktop: carry it, look at the stand, click; R turns it, Shift+R tips it.  VR: let go of it at the clamp; grip it and turn your hand.' },
      { icon: 'brush', text: 'Back to BARE METAL: the wire brush anywhere, the angle grinder (faster) in the barn. Hold it on and move over the panel.', how: 'Desktop: look at it, hold the left button, move the mouse.  VR: the bristles on it, hold the trigger.' },
      { icon: 'weld', text: 'HOLES: the welder (barn) lays patches over them; a quick patch tin fills small ones out in the field. A panel rusted too far through cannot be saved: a new one.' },
      { icon: 'hammer', text: 'DENTS: the hammer and dolly (backpack), before you prime: it cracks paint.' },
      { icon: 'primer', text: 'PRIMER (backpack) on bare metal and patches (grey). Bare metal left too long rusts again.' },
      { icon: 'paint', text: 'PAINT (backpack) over the primer. What you spray is charged as you go.' },
      { icon: 'restored', text: 'Painted all over with no hole open: restored. Two can work one truck at once: everyone has their own hand tools.' },
    ],
  },
];

// ---- the drawings: simple line pictures, dark ink on the sheet ----

const INK = '#2b2a24';
const PAPER = '#efe8d4';
const OLIVE = '#5f6b3c';
const RUST = '#9a4a24';
const STEEL = '#7f868a';
const BRIGHT = '#c9cfd3';
const RED = '#b5281c';
const YELLOW = '#d9a321';

type C = CanvasRenderingContext2D;

function line(g: C, pts: number[], w = 4, col = INK): void {
  g.strokeStyle = col;
  g.lineWidth = w;
  g.lineJoin = g.lineCap = 'round';
  g.beginPath();
  g.moveTo(pts[0], pts[1]);
  for (let i = 2; i < pts.length; i += 2) g.lineTo(pts[i], pts[i + 1]);
  g.stroke();
}
function box(g: C, x: number, y: number, w: number, h: number, fill: string, edge = INK): void {
  g.fillStyle = fill;
  g.fillRect(x, y, w, h);
  g.strokeStyle = edge;
  g.lineWidth = 3;
  g.strokeRect(x, y, w, h);
}
function ring(g: C, x: number, y: number, r: number, fill: string | null, w = 3, edge = INK): void {
  g.beginPath();
  g.arc(x, y, r, 0, Math.PI * 2);
  if (fill) {
    g.fillStyle = fill;
    g.fill();
  }
  g.strokeStyle = edge;
  g.lineWidth = w;
  g.stroke();
}
/** An arrow from (x0, y0) to (x1, y1). */
function arrow(g: C, x0: number, y0: number, x1: number, y1: number, col = RED, w = 6): void {
  line(g, [x0, y0, x1, y1], w, col);
  const a = Math.atan2(y1 - y0, x1 - x0);
  const s = 16;
  g.fillStyle = col;
  g.beginPath();
  g.moveTo(x1 + Math.cos(a) * 4, y1 + Math.sin(a) * 4);
  g.lineTo(x1 - Math.cos(a - 0.5) * s, y1 - Math.sin(a - 0.5) * s);
  g.lineTo(x1 - Math.cos(a + 0.5) * s, y1 - Math.sin(a + 0.5) * s);
  g.closePath();
  g.fill();
}
function wheel(g: C, x: number, y: number, r: number): void {
  ring(g, x, y, r, '#2a2a28');
  ring(g, x, y, r * 0.45, STEEL, 2);
}
/** A truck seen from her left side (nose to the left), `s` her scale, standing on y (ground). */
function truck(g: C, x: number, y: number, s: number, col = OLIVE, opts: { bonnetUp?: boolean; noEngine?: boolean; facingRight?: boolean } = {}): void {
  if (opts.facingRight) {
    // (Mirrored about her own middle: her nose to the right.)
    g.save();
    g.translate(2 * x + 140 * s, 0);
    g.scale(-1, 1);
    truck(g, x, y, s, col, { ...opts, facingRight: false });
    g.restore();
    return;
  }
  const r = 14 * s;
  // Bed, cab, bonnet.
  box(g, x + 70 * s, y - 2 * r - 30 * s, 70 * s, 30 * s, col);
  box(g, x + 38 * s, y - 2 * r - 56 * s, 32 * s, 56 * s, col);
  g.fillStyle = '#b8c7cf';
  g.fillRect(x + 44 * s, y - 2 * r - 50 * s, 20 * s, 18 * s);
  if (!opts.bonnetUp) box(g, x, y - 2 * r - 36 * s, 38 * s, 36 * s, col);
  else {
    box(g, x, y - 2 * r - 22 * s, 38 * s, 22 * s, col);
    line(g, [x + 36 * s, y - 2 * r - 22 * s, x + 6 * s, y - 2 * r - 52 * s], 4 * s, col);
    if (!opts.noEngine) box(g, x + 8 * s, y - 2 * r - 34 * s, 24 * s, 14 * s, STEEL);
  }
  wheel(g, x + 20 * s, y - r, r);
  wheel(g, x + 115 * s, y - r, r);
}
/** The Drover from her left side, nose to the left, her jib's head at (hx, hy) from the king post over her rear. Returns the head. */
function drover(g: C, x: number, y: number, s: number, hx: number, hy: number, legs = false): [number, number] {
  const r = 13 * s;
  box(g, x, y - 2 * r - 50 * s, 36 * s, 50 * s, OLIVE);
  g.fillStyle = '#b8c7cf';
  g.fillRect(x + 4 * s, y - 2 * r - 44 * s, 24 * s, 16 * s);
  box(g, x + 36 * s, y - 2 * r - 22 * s, 100 * s, 22 * s, OLIVE);
  for (const wx of [18, 92, 120]) wheel(g, x + wx * s, y - r, r);
  // King post and jib.
  const px = x + 100 * s;
  const py = y - 2 * r - 22 * s;
  box(g, px - 6 * s, py - 18 * s, 12 * s, 18 * s, YELLOW);
  line(g, [px, py - 14 * s, hx, hy], 7 * s, YELLOW);
  line(g, [px, py - 14 * s, hx, hy], 2, INK);
  // (Her legs stand just behind her back wheels.)
  if (legs) for (const lx of [x + 134 * s]) line(g, [lx, py, lx + 10 * s, y], 4 * s, YELLOW);
  return [hx, hy];
}
function hookAt(g: C, x: number, y: number, s = 1): void {
  line(g, [x, y, x, y + 10 * s], 3);
  g.strokeStyle = INK;
  g.lineWidth = 3;
  g.beginPath();
  g.arc(x, y + 16 * s, 6 * s, -Math.PI / 2, Math.PI * 0.9);
  g.stroke();
}
function cable(g: C, x0: number, y0: number, x1: number, y1: number): void {
  line(g, [x0, y0, x1, y1], 2, INK);
}
/** An engine block with its lifting eye on top, (x, y) its top middle. */
function engine(g: C, x: number, y: number, s = 1, col = STEEL): void {
  box(g, x - 22 * s, y, 44 * s, 28 * s, col);
  box(g, x - 16 * s, y - 6 * s, 32 * s, 6 * s, '#5a5f62');
  ring(g, x, y - 11 * s, 5 * s, null, 3);
}
function spanner(g: C, x: number, y: number, a: number, s = 1): void {
  g.save();
  g.translate(x, y);
  g.rotate(a);
  line(g, [0, 0, 60 * s, 0], 9 * s, '#9aa0a4');
  ring(g, 0, 0, 9 * s, '#9aa0a4', 2);
  g.fillStyle = PAPER;
  g.fillRect(-4 * s, -3 * s, 9 * s, 6 * s);
  g.restore();
}
function boltHead(g: C, x: number, y: number): void {
  ring(g, x, y, 6, '#4a4d50', 2);
}
function hand(g: C, x: number, y: number): void {
  g.fillStyle = '#c99a6b';
  g.strokeStyle = INK;
  g.lineWidth = 2;
  g.beginPath();
  g.ellipse(x, y, 13, 9, -0.4, 0, Math.PI * 2);
  g.fill();
  g.stroke();
  line(g, [x + 8, y + 4, x + 30, y + 22], 9, '#c99a6b');
}
function ground(g: C, y: number): void {
  line(g, [8, y, 192, y], 2, '#8a8270');
}

/** Draws one of the little pictures in a 200 x 200 box at (0, 0). */
function drawIcon(g: C, icon: Icon): void {
  const G = 178;
  switch (icon) {
    case 'craneBox': {
      drover(g, 14, G, 1, 150, 72);
      ground(g, G);
      // The box above her back wheels, ringed, and an enlargement of its buttons.
      ring(g, 134, 140, 12, null, 3, RED);
      box(g, 120, 12, 72, 74, '#d8d0b8');
      for (let k = 0; k < 4; k++) for (let j = 0; j < 2; j++) ring(g, 140 + j * 32, 24 + k * 17, 6, j ? '#3d6a32' : '#8a3a2a', 2);
      line(g, [136, 128, 146, 88], 2, RED);
      break;
    }
    case 'legs':
      drover(g, 14, G - 8, 1, 150, 60, true);
      ground(g, G);
      arrow(g, 96, 120, 108, 160);
      break;
    case 'slew': {
      // From above: her outline, the jib turning about its post.
      box(g, 40, 70, 130, 60, OLIVE);
      ring(g, 136, 100, 10, YELLOW);
      line(g, [136, 100, 70, 40], 8, YELLOW);
      line(g, [136, 100, 192, 40], 8, '#d9a32166');
      g.strokeStyle = RED;
      g.lineWidth = 5;
      g.beginPath();
      g.arc(136, 100, 60, -2.4, -0.9);
      g.stroke();
      arrow(g, 175, 60, 180, 56);
      break;
    }
    case 'luff': {
      drover(g, 14, G, 1, 175, 40);
      line(g, [128, 116, 185, 96], 4, '#d9a32166');
      arrow(g, 190, 98, 186, 50);
      ground(g, G);
      break;
    }
    case 'hoist': {
      const [hx, hy] = drover(g, 14, G, 1, 170, 46);
      cable(g, hx, hy, hx, hy + 70);
      hookAt(g, hx, hy + 70);
      arrow(g, 190, 70, 190, 140);
      arrow(g, 182, 140, 182, 70, '#3d6a32');
      ground(g, G);
      break;
    }
    case 'hook':
      engine(g, 100, 110, 1.6);
      cable(g, 100, 10, 100, 70);
      hookAt(g, 100, 70, 1.3);
      hand(g, 132, 62);
      break;
    case 'guide': {
      cable(g, 100, 10, 120, 80);
      engine(g, 120, 96, 1.3);
      hand(g, 58, 118);
      arrow(g, 70, 150, 120, 160, RED, 5);
      break;
    }
    case 'bonnet':
      truck(g, 20, G, 1.15, OLIVE, { bonnetUp: true });
      ring(g, 46, 92, 30, null, 3, RED);
      ground(g, G);
      break;
    case 'bolts':
      engine(g, 92, 70, 2.2);
      for (const [bx, by] of [[52, 120], [132, 120]]) boltHead(g, bx, by);
      spanner(g, 132, 120, 0.5);
      break;
    case 'craneOver': {
      truck(g, 8, G, 0.8, OLIVE, { bonnetUp: true });
      drover(g, 92, G, 0.62, 30, 64, true);
      cable(g, 30, 64, 30, 110);
      hookAt(g, 30, 110, 0.9);
      ground(g, G);
      break;
    }
    case 'liftOut': {
      truck(g, 30, G, 1, OLIVE, { bonnetUp: true, noEngine: true });
      cable(g, 60, 6, 60, 46);
      engine(g, 60, 62, 1.1);
      arrow(g, 150, 110, 150, 50);
      ground(g, G);
      break;
    }
    case 'setDown': {
      cable(g, 100, 6, 100, 96);
      engine(g, 100, 112, 1.3);
      arrow(g, 160, 80, 160, 150);
      ground(g, 152);
      break;
    }
    case 'unhook':
      engine(g, 100, 120, 1.6);
      cable(g, 100, 10, 100, 50);
      hookAt(g, 100, 50, 1.3);
      arrow(g, 120, 90, 160, 50, '#3d6a32');
      ground(g, 166);
      break;
    case 'board':
      box(g, 30, 24, 140, 110, '#d8cfae');
      for (let k = 0; k < 5; k++) line(g, [44, 48 + k * 18, 120 + (k % 2) * 30, 48 + k * 18], 4);
      line(g, [60, 134, 60, 180], 6, '#6a5a42');
      line(g, [140, 134, 140, 180], 6, '#6a5a42');
      g.fillStyle = INK;
      g.font = 'bold 26px sans-serif';
      g.fillText('£', 150, 56);
      break;
    case 'lowerIn': {
      truck(g, 30, G, 1, OLIVE, { bonnetUp: true, noEngine: true });
      cable(g, 60, 4, 60, 30);
      engine(g, 60, 44, 1.1);
      arrow(g, 150, 40, 150, 110);
      ground(g, G);
      break;
    }
    case 'start':
      ring(g, 100, 100, 60, '#d8d0b8', 4);
      g.fillStyle = INK;
      g.font = 'bold 30px sans-serif';
      g.textAlign = 'center';
      g.fillText('START', 100, 110);
      g.textAlign = 'left';
      arrow(g, 30, 175, 170, 175, '#3d6a32');
      break;
    case 'tow':
      truck(g, 4, G, 0.7, OLIVE);
      truck(g, 104, G, 0.7, RUST);
      line(g, [100, 160, 108, 160], 3);
      arrow(g, 60, 120, 14, 120);
      ground(g, G);
      break;
    case 'gearbox':
      box(g, 20, 70, 70, 60, '#9aa0a4');
      g.fillStyle = INK;
      g.font = '20px sans-serif';
      g.fillText('(out)', 28, 106);
      box(g, 100, 80, 70, 44, STEEL);
      ring(g, 135, 68, 6, null, 3);
      for (const [bx, by] of [[108, 102], [162, 102]]) boltHead(g, bx, by);
      spanner(g, 162, 102, 0.7);
      break;
    case 'twoHands':
      box(g, 60, 70, 80, 50, STEEL);
      hand(g, 50, 86);
      hand(g, 150, 86);
      break;
    case 'nuts':
      wheel(g, 100, 100, 70);
      for (let k = 0; k < 6; k++) boltHead(g, 100 + 22 * Math.cos((k * Math.PI) / 3), 100 + 22 * Math.sin((k * Math.PI) / 3));
      spanner(g, 122, 100, 0.4);
      break;
    case 'jack':
      truck(g, 30, G - 4, 1);
      box(g, 52, 150, 18, 24, RED);
      arrow(g, 30, 120, 52, 150);
      ground(g, G);
      break;
    case 'pump':
      truck(g, 30, G - 26, 1);
      box(g, 52, 150, 18, 26, RED);
      line(g, [61, 152, 61, 128], 6, STEEL);
      line(g, [70, 165, 120, 150], 5, STEEL);
      arrow(g, 150, 150, 150, 110);
      ground(g, G);
      break;
    case 'wheelOff':
      wheel(g, 80, 104, 50);
      hand(g, 140, 90);
      arrow(g, 120, 160, 180, 160);
      ground(g, G);
      break;
    case 'wheelOn':
      wheel(g, 120, 100, 50);
      for (let k = 0; k < 6; k++) boltHead(g, 120 + 16 * Math.cos((k * Math.PI) / 3), 100 + 16 * Math.sin((k * Math.PI) / 3));
      arrow(g, 20, 100, 66, 100, '#3d6a32');
      break;
    case 'jackDown':
      truck(g, 30, G - 10, 1);
      box(g, 52, 160, 18, 14, RED);
      arrow(g, 150, 110, 150, 160);
      ground(g, G);
      break;
    case 'backUp': {
      // The Carrier backing to the wreck.
      box(g, 6, 120, 110, 22, OLIVE);
      box(g, 6, 92, 30, 50, OLIVE);
      for (const wx of [20, 84, 104]) wheel(g, wx, 158, 12);
      truck(g, 120, G, 0.55, RUST);
      arrow(g, 70, 70, 116, 70);
      ground(g, G);
      break;
    }
    case 'ramps':
      box(g, 6, 120, 120, 22, OLIVE);
      box(g, 6, 92, 30, 50, OLIVE);
      for (const wx of [20, 92, 112]) wheel(g, wx, 158, 12);
      line(g, [126, 124, 190, 176], 7, STEEL);
      ground(g, G);
      break;
    case 'deckHook':
      box(g, 4, 120, 110, 22, OLIVE);
      box(g, 4, 92, 28, 50, OLIVE);
      for (const wx of [18, 82, 100]) wheel(g, wx, 158, 12);
      line(g, [114, 124, 150, 176], 6, STEEL);
      truck(g, 150, G, 0.4, RUST);
      cable(g, 110, 128, 152, 160);
      ring(g, 152, 160, 9, null, 3, RED);
      ground(g, G);
      break;
    case 'winchIn':
      box(g, 4, 120, 150, 22, OLIVE);
      box(g, 4, 92, 30, 50, OLIVE);
      for (const wx of [18, 110, 132]) wheel(g, wx, 158, 12);
      truck(g, 70, 120, 0.5, RUST);
      arrow(g, 160, 80, 90, 80);
      ground(g, G);
      break;
    case 'drive':
      box(g, 20, 120, 150, 22, OLIVE);
      box(g, 20, 92, 30, 50, OLIVE);
      for (const wx of [34, 126, 148]) wheel(g, wx, 158, 12);
      truck(g, 80, 120, 0.5, RUST);
      arrow(g, 60, 60, 10, 60, '#3d6a32');
      ground(g, G);
      break;
    case 'rolled': {
      // On her side (seen end on: a box on its side), the other truck facing her underside.
      box(g, 110, 110, 70, 48, RUST);
      for (const wy of [116, 152]) wheel(g, 110 - 10, wy, 9);
      truck(g, 2, G, 0.6, OLIVE, { facingRight: true });
      arrow(g, 60, 60, 92, 60);
      ground(g, G);
      break;
    }
    case 'rollHook':
      box(g, 110, 110, 70, 48, RUST);
      for (const wy of [116, 152]) wheel(g, 100, wy, 9);
      truck(g, 2, G, 0.6, OLIVE, { facingRight: true });
      cable(g, 86, 156, 180, 112);
      ring(g, 180, 112, 9, null, 3, RED);
      ground(g, G);
      break;
    case 'rollUp':
      g.save();
      g.translate(140, 150);
      g.rotate(-0.6);
      box(g, -30, -40, 60, 40, RUST);
      g.restore();
      truck(g, 2, G, 0.6, OLIVE, { facingRight: true });
      cable(g, 86, 156, 150, 96);
      g.strokeStyle = RED;
      g.lineWidth = 5;
      g.beginPath();
      g.arc(150, 170, 60, -2.2, -1.2);
      g.stroke();
      ground(g, G);
      break;
    case 'winchHome':
      truck(g, 10, G, 0.7, OLIVE, { facingRight: true });
      box(g, 130, 130, 56, 40, RUST);
      cable(g, 108, 156, 124, 156);
      hookAt(g, 124, 150, 0.9);
      arrow(g, 170, 100, 120, 100, '#3d6a32');
      ground(g, G);
      break;
    case 'washer':
      // The tank on its legs, the solvent, a part held in it, the brush.
      box(g, 30, 80, 140, 60, '#5a6a5a');
      box(g, 40, 88, 120, 14, '#7f9a9a');
      for (const x of [40, 150]) line(g, [x, 140, x, 190], 6, '#3a3c3a');
      box(g, 80, 50, 46, 44, STEEL);
      hand(g, 140, 46);
      for (let k = 0; k < 4; k++) ring(g, 70 + k * 18, 96, 3, '#cfe3ec', 1);
      break;
    case 'kitBox':
      // A kit's box open, the part on the floor beside it, a spanner at work.
      box(g, 20, 110, 70, 50, '#c9a46a');
      box(g, 24, 100, 62, 12, '#b08a52');
      for (let k = 0; k < 3; k++) ring(g, 38 + k * 18, 126, 5, BRIGHT, 2);
      box(g, 110, 90, 70, 70, STEEL);
      ring(g, 145, 125, 16, '#6a7074', 3);
      spanner(g, 145, 125, -0.6, 0.8);
      break;
    case 'drainPan':
      // The engine's sump from the side, the plug out, the oil falling into the pan on the ground.
      box(g, 30, 30, 140, 70, STEEL);
      box(g, 50, 100, 100, 24, '#6a7074');
      ring(g, 134, 128, 5, '#8c8e88', 2);
      line(g, [134, 134, 134, 168], 5, '#1a1208');
      g.fillStyle = '#1e2022';
      g.beginPath();
      g.ellipse(120, 178, 56, 12, 0, 0, Math.PI * 2);
      g.fill();
      g.fillStyle = '#15100a';
      g.beginPath();
      g.ellipse(120, 176, 44, 7, 0, 0, Math.PI * 2);
      g.fill();
      break;
    case 'sumpPlug':
      // The sump's underside, the spanner on the hex plug, its turn.
      box(g, 20, 20, 160, 90, '#6a7074');
      ring(g, 110, 110, 12, '#8c8e88', 3);
      spanner(g, 110, 110, 0.9, 1.1);
      g.strokeStyle = RED;
      g.lineWidth = 4;
      g.beginPath();
      g.arc(110, 110, 34, Math.PI * 0.1, Math.PI * 0.8);
      g.stroke();
      break;
    case 'oilFilter':
      // The block's side, the old filter coming off, the new one in a hand.
      box(g, 10, 20, 90, 150, STEEL);
      box(g, 100, 60, 40, 56, '#2e5b9a');
      arrow(g, 120, 130, 120, 170, RED, 4);
      box(g, 148, 20, 40, 56, '#2e5b9a');
      hand(g, 168, 92);
      break;
    case 'oilFill':
      // The oil can tipped over the filler, and the dipstick reading FULL in amber.
      box(g, 20, 120, 110, 60, STEEL);
      box(g, 60, 106, 26, 14, '#4a4c4e');
      g.save();
      g.translate(60, 50);
      g.rotate(0.6);
      box(g, -24, -34, 48, 68, '#2c5a3a');
      g.restore();
      line(g, [86, 74, 74, 104], 4, '#9a6a1c');
      line(g, [160, 20, 160, 180], 5, '#a0a4a6');
      line(g, [160, 120, 160, 180], 7, '#9a6a1c');
      line(g, [150, 120, 170, 120], 2, INK);
      break;
    case 'battery':
      // The locker with its flap down, two batteries, the meter's probes on their terminals.
      box(g, 20, 70, 160, 100, OLIVE);
      line(g, [20, 170, 0, 196], 6, OLIVE);
      box(g, 36, 92, 60, 64, '#2e3032');
      box(g, 104, 92, 60, 64, '#2e3032');
      for (const x of [50, 82, 118, 150]) box(g, x - 6, 84, 12, 8, '#9a9c98');
      box(g, 110, 10, 70, 56, '#d8c35a');
      ring(g, 145, 40, 16, '#f7f2e2', 2);
      line(g, [145, 40, 154, 30], 3, RED);
      line(g, [124, 66, 50, 84], 3, RED);
      line(g, [166, 66, 150, 84], 3, INK);
      break;
    case 'jerry':
      // A jerry can tipped over the open filler, the stream into it.
      box(g, 110, 150, 80, 30, OLIVE);
      box(g, 132, 130, 26, 20, '#4a4c4e');
      g.save();
      g.translate(70, 70);
      g.rotate(0.7);
      box(g, -36, -46, 72, 92, '#5a6a32');
      box(g, -10, -60, 20, 14, '#4a4c4e');
      g.restore();
      line(g, [112, 92, 145, 128], 5, '#b8862a');
      break;
    case 'primeLever':
      // The engine's side, the filter on top with its screw, the lever low down, worked up and down.
      box(g, 20, 70, 160, 110, STEEL);
      box(g, 110, 22, 40, 48, '#b8862a');
      ring(g, 130, 18, 7, BRIGHT);
      box(g, 50, 120, 30, 26, '#4a4c4e');
      line(g, [65, 132, 30, 160], 8, '#1c1e20');
      arrow(g, 22, 150, 22, 190, RED, 4);
      arrow(g, 22, 190, 22, 150, RED, 4);
      for (let k = 0; k < 3; k++) ring(g, 146 + k * 7, 10 - k * 2, 3, '#b8862a', 1);
      break;
    case 'oilStop':
      // The pump, its red stop knob, the oil can's spout to it, drops.
      box(g, 20, 90, 120, 90, STEEL);
      line(g, [110, 110, 150, 70], 7, '#a32e24');
      ring(g, 150, 70, 9, '#a32e24');
      box(g, 120, 6, 54, 40, '#c8a23a');
      line(g, [124, 40, 150, 58], 4, '#8a8c88');
      for (let k = 0; k < 3; k++) ring(g, 152, 62 + k * 6, 2.5, '#6b5a2a', 1);
      break;
    case 'sprayCan':
      // The round air cleaner, the red can's spray into its mouth, and the key turned.
      ring(g, 70, 120, 46, STEEL);
      ring(g, 70, 120, 14, '#2b2a24');
      g.save();
      g.translate(150, 50);
      g.rotate(-0.6);
      box(g, -14, -36, 28, 72, RED);
      box(g, -6, -46, 12, 10, '#d8d0b8');
      g.restore();
      for (let k = 0; k < 5; k++) ring(g, 120 - k * 9, 72 + k * 9, 3 + k, null, 1, '#8aa0b0');
      break;
    case 'bleed':
      box(g, 50, 60, 100, 70, STEEL);
      ring(g, 150, 60, 8, BRIGHT);
      for (let k = 0; k < 3; k++) ring(g, 165 + k * 6, 46 - k * 10, 4, '#cfe3ec', 1);
      spanner(g, 150, 60, 0.3, 0.8);
      break;
    case 'brush':
      box(g, 20, 40, 160, 120, RUST);
      g.fillStyle = BRIGHT;
      g.fillRect(40, 60, 70, 50);
      box(g, 104, 82, 70, 16, '#8a5a32');
      for (let k = 0; k < 8; k++) line(g, [108 + k * 8, 98, 108 + k * 8, 110], 2, INK);
      break;
    case 'weld':
      box(g, 20, 40, 160, 120, BRIGHT);
      box(g, 60, 70, 60, 50, '#8a8f92');
      ring(g, 150, 60, 10, '#fff3a0', 2, '#d98a21');
      line(g, [60, 70, 120, 70, 120, 120, 60, 120, 60, 70], 4, '#d9b46a');
      break;
    case 'hammer':
      box(g, 20, 60, 160, 90, BRIGHT);
      line(g, [100, 40, 160, 10], 8, '#8a5a32');
      box(g, 80, 30, 40, 20, '#4a4c4e');
      g.strokeStyle = INK;
      g.lineWidth = 3;
      g.beginPath();
      g.arc(100, 140, 30, Math.PI * 1.1, Math.PI * 1.9);
      g.stroke();
      break;
    case 'primer':
      box(g, 20, 40, 160, 120, BRIGHT);
      g.fillStyle = '#9a9c98';
      g.fillRect(30, 50, 100, 100);
      box(g, 140, 40, 30, 60, '#8a8c88');
      for (let k = 0; k < 5; k++) ring(g, 126 - k * 6, 70 + k * 3, 2, '#9a9c98', 1);
      break;
    case 'paint':
      box(g, 20, 40, 160, 120, '#9a9c98');
      g.fillStyle = OLIVE;
      g.fillRect(30, 50, 100, 100);
      box(g, 140, 40, 30, 60, '#4f5a34');
      break;
    case 'stand':
      // The stand: foot, post, spindle, a door clamped on it, tipped; the turn arrows.
      box(g, 40, 176, 120, 8, '#3d5a6b');
      box(g, 132, 70, 10, 108, '#3d5a6b');
      line(g, [132, 80, 104, 80], 6, STEEL);
      g.save();
      g.translate(80, 82);
      g.rotate(-0.4);
      box(g, -44, -34, 88, 68, OLIVE);
      g.fillStyle = '#b8c7cf';
      g.fillRect(-36, -28, 40, 22);
      g.restore();
      g.strokeStyle = RED;
      g.lineWidth = 4;
      g.beginPath();
      g.arc(80, 82, 62, -2.6, -1.6);
      g.stroke();
      arrow(g, 55, 24, 62, 22);
      break;
    case 'restored':
      truck(g, 30, G, 1, OLIVE);
      for (const [sx, sy] of [[40, 40], [160, 30], [100, 20]]) {
        line(g, [sx - 8, sy, sx + 8, sy], 3, YELLOW);
        line(g, [sx, sy - 8, sx, sy + 8], 3, YELLOW);
      }
      ground(g, G);
      break;
  }
}

/** Words wrapped to `width` px. */
function wrap(g: C, text: string, width: number): string[] {
  const out: string[] = [];
  let lineNow = '';
  for (const word of text.split(' ')) {
    const tryLine = lineNow ? `${lineNow} ${word}` : word;
    if (g.measureText(tryLine).width > width && lineNow) {
      out.push(lineNow);
      lineNow = word;
    } else lineNow = tryLine;
  }
  if (lineNow) out.push(lineNow);
  return out;
}

const textures: THREE.CanvasTexture[] = [];
/** A sheet's printed picture (made once). */
export function guideTexture(i: number): THREE.CanvasTexture {
  if (textures[i]) return textures[i];
  const C = CONFIG.guide;
  const W = C.pixels;
  const H = Math.round(W * C.aspect);
  const canvas = document.createElement('canvas');
  canvas.width = W;
  canvas.height = H;
  const g = canvas.getContext('2d')!;
  const sheet = GUIDES[i];
  g.fillStyle = PAPER;
  g.fillRect(0, 0, W, H);
  // The heading band.
  g.fillStyle = '#3f4a2a';
  g.fillRect(0, 0, W, 150);
  g.fillStyle = '#f3ecd6';
  g.font = 'bold 50px sans-serif';
  g.fillText(sheet.title, 36, 66, W - 72);
  g.font = 'italic 25px sans-serif';
  wrap(g, sheet.sub, W - 72).slice(0, 2).forEach((l, k) => g.fillText(l, 36, 104 + k * 30));
  // What you need.
  g.fillStyle = INK;
  g.font = 'bold 25px sans-serif';
  const need = wrap(g, sheet.need, W - 72);
  need.forEach((l, k) => g.fillText(l, 36, 192 + k * 30));
  // The steps: each row as tall as its words need (and its picture), the words smaller if a sheet is crowded.
  const top = 192 + need.length * 30 + 6;
  const foot = H - 56;
  const icon = C.icon;
  const textX = 36 + 56 + icon + 20;
  const textW = W - textX - 40;
  let k = 1;
  let rows: number[] = [];
  const font = (size: number, italic = false) => `${italic ? 'italic ' : ''}${Math.round(size * k)}px sans-serif`;
  for (;;) {
    rows = sheet.steps.map((step) => {
      g.font = font(26);
      let h = 24 + wrap(g, step.text, textW).length * Math.round(31 * k);
      if (step.how) {
        g.font = font(22, true);
        h += 4 + wrap(g, step.how, textW).length * Math.round(26 * k);
      }
      return Math.max(icon + 14, h);
    });
    if (rows.reduce((a, r) => a + r, 0) <= foot - top || k < 0.7) break;
    k -= 0.05;
  }
  // (What room is left over, shared between the rows.)
  const spare = Math.max(0, (foot - top - rows.reduce((a, r) => a + r, 0)) / rows.length);
  let y = top;
  sheet.steps.forEach((step, n) => {
    const rowH = rows[n] + spare;
    line(g, [36, y, W - 36, y], 2, '#b9ae90');
    // Its number.
    ring(g, 62, y + 34, 24, '#3f4a2a', 2);
    g.fillStyle = '#f3ecd6';
    g.font = 'bold 28px sans-serif';
    g.textAlign = 'center';
    g.fillText(String(n + 1), 62, y + 44);
    g.textAlign = 'left';
    // Its picture.
    g.save();
    g.translate(36 + 56, y + 7);
    g.scale(icon / 200, icon / 200);
    g.beginPath();
    g.rect(0, 0, 200, 200);
    g.clip();
    g.fillStyle = '#f7f2e2';
    g.fillRect(0, 0, 200, 200);
    drawIcon(g, step.icon);
    g.restore();
    g.strokeStyle = '#b9ae90';
    g.lineWidth = 2;
    g.strokeRect(36 + 56, y + 7, icon, icon);
    // Its words: what, then how (smaller, under it).
    g.fillStyle = INK;
    g.font = font(26);
    let ty = y + 34;
    for (const l of wrap(g, step.text, textW)) {
      g.fillText(l, textX, ty);
      ty += Math.round(31 * k);
    }
    if (step.how) {
      g.fillStyle = '#4d4a3e';
      g.font = font(22, true);
      ty += 4;
      for (const l of wrap(g, step.how, textW)) {
        g.fillText(l, textX, ty);
        ty += Math.round(26 * k);
      }
    }
    y += rowH;
  });
  g.fillStyle = '#4d4a3e';
  g.font = 'italic 22px sans-serif';
  g.fillText('Stuck? Ask the old mechanic: H on desktop, B or Y in VR. He looks at the truck you are at.', 36, H - 22);
  const tex = new THREE.CanvasTexture(canvas);
  tex.colorSpace = THREE.SRGBColorSpace;
  tex.anisotropy = 4;
  textures[i] = tex;
  return tex;
}

/** One sheet on its backing board, `width` m wide (it faces +z, its middle at the origin). */
export function guideSheet(i: number, width: number): THREE.Group {
  const C = CONFIG.guide;
  const h = width * C.aspect;
  const group = new THREE.Group();
  group.name = 'guide';
  const board = new THREE.Mesh(new THREE.BoxGeometry(width + 0.04, h + 0.04, 0.012), new THREE.MeshLambertMaterial({ color: 0x5a4a36 }));
  board.position.z = -0.007;
  const sheet = new THREE.Mesh(new THREE.PlaneGeometry(width, h), new THREE.MeshBasicMaterial({ map: guideTexture(i) }));
  sheet.name = 'guideSheet';
  sheet.userData.guide = i;
  group.add(board, sheet);
  return group;
}

/** The whole row of sheets, left to right along +x (their middles `spacing` apart), facing +z. */
export function guideRow(): THREE.Group {
  const C = CONFIG.guide;
  const row = new THREE.Group();
  row.name = 'guides';
  const n = GUIDES.length;
  for (let i = 0; i < n; i++) {
    const s = guideSheet(i, C.width);
    s.position.x = (i - (n - 1) / 2) * C.spacing;
    row.add(s);
  }
  return row;
}
