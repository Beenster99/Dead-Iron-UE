/**
 * All desktop key bindings in one place (the pattern from Workboat World).
 *
 * Bindings use `KeyboardEvent.code`, the *physical* key position, so movement stays on the
 * WASD cluster on any layout (QWERTZ, AZERTY, ...).
 *
 * Laid out as the popular games are (owner, 21 Nov 2026: "more standard ... look at popular
 * games"; docs/CONTROLS_PLAN.md): W A S D, Shift run, C crouch, Space jump, E use,
 * F in and out, Tab the pack, M the map, V the camera, N the menu. In the seat, as truck games:
 * Shift / C the gears (the truck games' Ctrl cannot be used in a browser: Ctrl+W closes the tab), Space the handbrake, L the lamps, I the master switch ("ignition"),
 * O the engine stop ("off").
 *
 * `where` says when a key does its work (on foot, in the seat, both, or the free-fly debug
 * camera): the help screen (F1) is laid out by it, and the prompts name a key with `keyName`,
 * so moving a key here moves it everywhere.
 */
export interface KeyBinding {
  codes: string[];
  description: string;
  where: 'foot' | 'seat' | 'both' | 'fly';
}

export const KEYS = {
  forward: { codes: ['KeyW'], where: 'both', description: 'Walk forward; driving: accelerator; on a control: push it' },
  back: { codes: ['KeyS'], where: 'both', description: 'Walk back; driving: foot brake; on a control: pull it back' },
  left: { codes: ['KeyA'], where: 'both', description: 'Step left; driving: steer left; on the gear lever: across' },
  right: { codes: ['KeyD'], where: 'both', description: 'Step right; driving: steer right; on the gear lever: across' },
  fast: { codes: ['ShiftLeft', 'ShiftRight'], where: 'foot', description: 'Run (hold)' },
  // (Not Ctrl: a page cannot stop Ctrl+W closing the tab, nor Ctrl+N or Ctrl+T, and W is held to walk and drive.)
  crouch: { codes: ['KeyC'], where: 'foot', description: 'Crouch: press once, again to stand (or hold it: the menu\'s Settings)' },
  lie: { codes: ['KeyZ'], where: 'foot', description: 'Lie down on your back, to look up under a truck and slide under her; again (or Jump) to get up, Crouch to crouch' },
  jump: { codes: ['Space'], where: 'foot', description: 'Jump. Facing a truck\'s front wing or her bed, close to it: up onto it (C crouches over the engine); walk off the edge to get down' },
  use: { codes: ['KeyE'], where: 'foot', description: 'Use what you look at, as the left click (hold to pour)' },
  board: { codes: ['KeyF'], where: 'both', description: 'Get in (stand by a door); in the seat: get out' },
  putDown: { codes: ['KeyQ'], where: 'both', description: 'Put back what you carry, or the hook down; in the cab: let go of the controls' },
  tools: { codes: ['Digit1', 'Digit2', 'Digit3', 'Digit5'], where: 'foot', description: 'The hot bar: 1 empties your hands; 2 3 and 5 to 0 put what is on that key in your hand (the same key puts it away; the mouse wheel takes each in turn)' },
  drone: { codes: ['Digit4'], where: 'foot', description: 'The drone in your hand (left click throws it up); when it is out: its camera / your own eyes. 0: bring it home' },
  paintColour: { codes: ['KeyR'], where: 'foot', description: 'With a paint can in hand: tint it the next colour (Shift: the one before)' },
  tag: { codes: ['KeyT'], where: 'foot', description: 'Tag what you look at, for everyone to see (again on your own tag: take it away); the middle mouse button too. A controller: the left stick click' },
  teleportPrev: { codes: ['ArrowLeft'], where: 'both', description: 'Teleport into the previous free seat, round the trucks (a controller: LB + D-pad left; from a seat too)' },
  teleportNext: { codes: ['ArrowRight'], where: 'both', description: 'Teleport into the next free seat, round the trucks (a controller: LB + D-pad right; from a seat too)' },
  map: { codes: ['KeyM'], where: 'both', description: 'The paper map: up in your hand to read, or away again' },
  plan: { codes: ['KeyG'], where: 'foot', description: 'Your map, rolled out as a table on the bonnet or the ground you look at, to plan a route on (the same as the map in your hand aimed at the ground); again, near it: rolled up' },
  view: { codes: ['KeyV'], where: 'both', description: 'Your view: from your own eyes, or from behind (yourself on foot, the truck in the seat)' },
  menu: { codes: ['KeyN'], where: 'both', description: 'The menu: call the yard, ask the old mechanic, settings, the controls, debug' },
  hint: { codes: ['KeyH'], where: 'foot', description: 'Ask the old mechanic what is in the way (the cheat; on the menu too, in the seat as well)' },
  recover: { codes: ['Backspace'], where: 'both', description: 'Hold: back to the yard (in the driving seat: with your truck, stood on her place at the start; on foot: just you)' },
  jetSuit: { codes: ['KeyX'], where: 'foot', description: 'The jet suit (docs/JET_SUIT_PLAN.md): in your hands, put it on; worn, light it up or shut it down. Lit: Jump / Crouch hold the throttle up and down, Forward / Back / Left / Right swing the arms. Put down, shut down on the ground: take it off' },
  talk: { codes: ['KeyB'], where: 'both', description: 'Talk on the handheld radio (while held down; voice chat on)' },
  starter: { codes: ['KeyE'], where: 'seat', description: 'The starter (hold)' },
  handbrake: { codes: ['Space'], where: 'seat', description: 'Handbrake on / off' },
  gearUp: { codes: ['ShiftLeft'], where: 'seat', description: 'Next gear up (R N 1 2 3 4, and 5 6 on a box that has them)' },
  gearDown: { codes: ['KeyC'], where: 'seat', description: 'Next gear down (not Ctrl: with W held, Ctrl+W would close the tab)' },
  range: { codes: ['KeyR'], where: 'seat', description: 'High / low range (in neutral or stopped)' },
  fourWD: { codes: ['KeyT'], where: 'seat', description: 'Four-wheel drive in / out' },
  diffLock: { codes: ['KeyK'], where: 'seat', description: 'Differential lock (rear; front and rear on the Scout)' },
  horn: { codes: ['KeyH'], where: 'seat', description: 'The horn (hold; it sounds with the master switch on, weakly on flat batteries)' },
  lights: { codes: ['KeyL'], where: 'seat', description: 'Headlamps on / off (they want the master switch on)' },
  workLights: { codes: ['KeyP'], where: 'seat', description: 'A big truck\'s work lights over her deck on / off (they want the master switch on)' },
  master: { codes: ['KeyI'], where: 'seat', description: 'Battery master switch ("ignition"; on a petrol engine, her ignition)' },
  stop: { codes: ['KeyO'], where: 'seat', description: 'Engine stop knob, pull / push ("off"; on a petrol engine, the choke)' },
  winchIn: { codes: ['KeyZ'], where: 'seat', description: 'Winch in (hold)' },
  winchOut: { codes: ['KeyX'], where: 'seat', description: 'Winch out (hold)' },
  airUp: { codes: ['KeyU'], where: 'seat', description: 'A big truck\'s AIR lever back, pumping the tyres up with the engine running (again: hold)' },
  airDown: { codes: ['KeyY'], where: 'seat', description: 'A big truck\'s AIR lever forward, letting the tyres down (again: hold)' },
  handThrottleUp: { codes: ['BracketRight'], where: 'seat', description: 'Hand throttle up a notch' },
  handThrottleDown: { codes: ['BracketLeft'], where: 'seat', description: 'Hand throttle down a notch' },
  lean: { codes: ['KeyG'], where: 'seat', description: 'Lean out of the window to look down at the front wheel (while held down)' },
  lookAhead: { codes: ['Tab'], where: 'seat', description: 'Look ahead again' },
  toggleHelp: { codes: ['F1'], where: 'both', description: 'The controls on / off' },
  toggleOverlay: { codes: ['F3'], where: 'both', description: 'The engineer\'s readout on / off (speeds, slip, sinkage, frame rate)' },
  flyMode: { codes: ['KeyJ'], where: 'fly', description: 'Walk / free-fly camera (debug; on the menu too)' },
  up: { codes: ['Space'], where: 'fly', description: 'Up (free-fly)' },
  down: { codes: ['KeyC'], where: 'fly', description: 'Down (free-fly)' },
} satisfies Record<string, KeyBinding>;

export type KeyAction = keyof typeof KEYS;

/** A key's code as a player reads it ('KeyM' is M, 'ShiftLeft' is Shift). */
export function codeName(code: string): string {
  const named: Record<string, string> = { ShiftLeft: 'Shift', ShiftRight: 'Shift', ControlLeft: 'Ctrl', ControlRight: 'Ctrl', BracketLeft: '[', BracketRight: ']', Backspace: 'Backspace', Space: 'Space', Escape: 'Esc', ArrowLeft: '←', ArrowRight: '→', ArrowUp: '↑', ArrowDown: '↓', Semicolon: ';', Quote: "'", Comma: ',', Period: '.', Slash: '/', Backslash: '\\', Minus: '-', Equal: '=', Backquote: '`', CapsLock: 'Caps Lock' };
  if (code.startsWith('Numpad')) return `Num ${code.slice(6)}`;
  return named[code] ?? code.replace(/^Key|^Digit/, '');
}

/** The first key of an action, as a player reads it: for prompts ("I: the master switch"). */
export function keyName(action: KeyAction): string {
  return codeName(KEYS[action].codes[0]);
}

/** Every key of an action, as a player reads it ("C / Ctrl"). */
export function keyNames(action: KeyAction): string {
  return [...new Set(KEYS[action].codes.map(codeName))].join(' / ');
}

/**
 * YOUR OWN KEYS (owner, 22 Nov 2026: "my friend wants configurable key mapping for his special
 * needs"; the menu's Settings, app/keyMapPanel.ts). Any action may be given another key; the
 * choice is kept in this browser (`deadiron.keys`: action to codes) and laid over the table
 * when the game loads, so everything that reads `KEYS` (the keys themselves, the prompts by
 * `keyName`, the F1 help, the touchscreen's buttons) follows it.
 *
 * A key given to an action that another action already has IN THE SAME PLACE (on foot, in the
 * seat, or both) is swapped: the other takes this one's old key, so nothing is left without one
 * and no key does two things at once. On foot and in the seat may share a key (E uses on foot
 * and starts her in the seat).
 */
const STORE = 'deadiron.keys';

/** The table as it was written: what Reset puts back. */
export const DEFAULT_CODES: Record<string, string[]> = Object.fromEntries(Object.entries(KEYS).map(([a, b]) => [a, [...b.codes]]));

/** Actions that cannot be moved here: the hot bar's number keys and the debug camera's. */
export const FIXED: readonly KeyAction[] = ['tools', 'drone', 'flyMode', 'up', 'down'];

/** Keys that cannot be given to an action: kept by the game itself or by the browser. */
export const RESERVED: readonly string[] = ['Escape', 'Tab', 'Enter', 'ControlLeft', 'ControlRight', 'MetaLeft', 'MetaRight', 'AltLeft', 'AltRight', 'ContextMenu', ...Array.from({ length: 10 }, (_, i) => `Digit${i}`)];

/** Whether two actions can be wanted at the same moment (so may not share a key). */
function clash(a: KeyAction, b: KeyAction): boolean {
  const wa = KEYS[a].where;
  const wb = KEYS[b].where;
  if (wa === 'fly' || wb === 'fly') return false;
  return wa === wb || wa === 'both' || wb === 'both';
}

/**
 * Give `action` the key `code` (it then has that key only). Returns the other action that gave
 * it up and took this one's old key in exchange, if any; or 'reserved' for a key that cannot be had.
 */
export function rebind(action: KeyAction, code: string, store: Pick<Storage, 'setItem'> | null = storage()): KeyAction | 'reserved' | null {
  if (RESERVED.includes(code) || FIXED.includes(action)) return 'reserved';
  const old = KEYS[action].codes[0];
  let swapped: KeyAction | null = null;
  for (const other of Object.keys(KEYS) as KeyAction[]) {
    if (other === action || !clash(action, other)) continue;
    const i = KEYS[other].codes.indexOf(code);
    if (i < 0) continue;
    KEYS[other].codes.splice(i, 1);
    if (!KEYS[other].codes.length && old) KEYS[other].codes.push(old);
    swapped = other;
  }
  KEYS[action].codes.splice(0, KEYS[action].codes.length, code);
  save(store);
  return swapped;
}

/** Every key back as the table has it. */
export function resetKeys(store: Pick<Storage, 'setItem' | 'removeItem'> | null = storage()): void {
  for (const a of Object.keys(KEYS) as KeyAction[]) KEYS[a].codes.splice(0, KEYS[a].codes.length, ...DEFAULT_CODES[a]);
  try {
    store?.removeItem(STORE);
  } catch {
    /* not kept */
  }
}

/** Whether an action's keys are not the table's own. */
export function changed(action: KeyAction): boolean {
  return KEYS[action].codes.join() !== DEFAULT_CODES[action].join();
}

/** Lay the kept keys over the table (once, as the game loads; the tests give their own store). */
export function loadKeys(store: Pick<Storage, 'getItem'> | null = storage()): void {
  let saved: Record<string, unknown> = {};
  try {
    saved = JSON.parse(store?.getItem(STORE) ?? '{}') as Record<string, unknown>;
  } catch {
    return;
  }
  for (const [a, codes] of Object.entries(saved)) {
    if (!(a in KEYS) || FIXED.includes(a as KeyAction) || !Array.isArray(codes) || !codes.length || !codes.every((c) => typeof c === 'string' && !RESERVED.includes(c))) continue;
    KEYS[a as KeyAction].codes.splice(0, KEYS[a as KeyAction].codes.length, ...(codes as string[]));
  }
}

function save(store: Pick<Storage, 'setItem'> | null): void {
  const out: Record<string, string[]> = {};
  for (const a of Object.keys(KEYS) as KeyAction[]) if (changed(a)) out[a] = [...KEYS[a].codes];
  try {
    store?.setItem(STORE, JSON.stringify(out));
  } catch {
    /* not kept */
  }
}

function storage(): Storage | null {
  try {
    return typeof localStorage !== 'undefined' ? localStorage : null;
  } catch {
    return null;
  }
}

loadKeys();
