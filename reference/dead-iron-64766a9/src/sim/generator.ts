import { CONFIG } from '../config';
import type { EntityId } from '../core/ids';
import type { PartPlace } from './parts';
import type { GenState, ItemState, LoosePart, WorldState } from './world';
import { len2 } from '../core/math';

/**
 * THE FIELD GENERATOR (owner, 23 Nov 2026; docs/GENERATOR_PLAN.md GE1; CONFIG.generator). An
 * ex-army welder-set: a small single-cylinder air-cooled diesel driving an alternator, on a frame
 * with two small wheels at one end and lifting handles at the other.
 *
 * THE MACHINE is a loose part of kind `generator`, place `set` (sim/parts.ts reads `GEN_PLACE`), so
 * it is carried, dragged on its wheels, put on a truck's load floor, set down or hung on a crane's
 * hook by its lifting eye exactly as any heavy part is. Its RUNNING STATE is `WorldState.gens`, by
 * the part's id, stepped here on the host each tick.
 *
 * WHAT IS MODELLED (nothing is a sequence):
 *   - the crank and flywheel, one spinning mass (`inertia`), slowed by friction always and by
 *     compressing its cylinder whenever it is not firing, unless the decompression lever holds the
 *     valve open;
 *   - THE PULL CORD: a hand pulling the cord drives the flywheel through its pulley, up to the speed
 *     the cord is pulled at and with at most the force a hand pulls with. The cord runs out to its
 *     length; let go, it winds back. A set decompression lever drops when the cord has run `release`
 *     of its length (as the automatic decompressors on small diesels do): the flywheel's speed then
 *     has to carry it over compression. A brisk pull starts it; a weak one does not;
 *   - FIRING: turning faster than `fireFrom`, with fuel at the injector, the stop lever at run and
 *     the decompressor shut, each turn adds the governor's share of `torque`. The governor sets the
 *     fuel rack by how far it is short of `governed`;
 *   - FUEL: gravity-fed from the tank to the line; burnt in proportion to the rack and the revs. A
 *     dry tank empties the line into the engine and it stops for want of fuel; filled again, the
 *     line fills again by gravity;
 *   - THE LOW-OIL SWITCH: with the sump below `oilLow` it lets it start, then cuts its fuel after
 *     `oilTrip` s of running;
 *   - its hour meter; and the alternator's volts, which follow the revs once it is excited.
 * GE2 adds the tools' load on it; GE3 its faults.
 */
const G = CONFIG.generator;

/** Its kind as a loose part, and its two places: the big welder-set, and the small one (change set 283). */
export const GEN_KIND = 'generator';
export const GEN_SET = 'set';
export const GEN_SMALL = 'small';

/** A generator's numbers: the big one's, or (`small`) the small one's laid over them (CONFIG.generator.small). */
const BIG = { ...G, starter: null as null | typeof G.small.starter };
// (Typed as the big one's: CONFIG's numbers are literal types.)
const SMALL = { ...G, ...G.small } as unknown as typeof BIG;
export function genSpec(g: GenState | undefined): typeof BIG {
  return g?.small ? SMALL : BIG;
}

/**
 * The machine as a register place (sim/parts.ts `placesOf('generator')`): lifted off by hand (no
 * bolts), its grip at its handles, its lifting eye on top of the frame, and its foot at the
 * ground (it stands on its wheels and feet). Its own frame: x across, y up from the ground, -z its
 * wheel end (view/generatorModel.ts draws it to these numbers).
 */
export const GEN_PLACE: PartPlace = {
  id: GEN_SET,
  label: 'Generator',
  fixing: 'hand',
  drawn: 'body',
  bolts: [],
  grip: [0, 0.72, 0.54],
  mass: G.mass,
  eye: [0, 0.86, -0.02],
  foot: 0,
};

/**
 * The small generator as a register place: carried by its two handles (one each side of its cage,
 * its grip between them), its lifting eye on top. Its own frame as the big one's (view/generatorModel.ts
 * `SMALL_WORKS`): x across, y up from the ground, -z its engine end.
 */
export const GEN_SMALL_PLACE: PartPlace = {
  id: GEN_SMALL,
  label: 'Small generator',
  fixing: 'hand',
  drawn: 'body',
  bolts: [],
  grip: [0, 0.47, 0],
  mass: G.small.mass,
  eye: [0, 0.47, 0],
  foot: 0,
};

/** Whether a loose part is the small generator. */
export function isSmallGen(o: LoosePart | undefined): boolean {
  return !!o && o.kind === GEN_KIND && o.place === GEN_SMALL;
}

/** A loose part that is a generator. */
export function isGen(o: LoosePart | undefined): boolean {
  return !!o && o.kind === GEN_KIND;
}

/**
 * A generator put down at (x, z) facing `yaw`, with `fuel` litres in it (a test's, or `?gen=` in
 * the browser; one bought comes through the shop's `orderPart`, dry). Returns its id.
 */
export function placeGen(s: WorldState, x: number, z: number, yaw: number, fuel = 0, small = false): string {
  const place = small ? GEN_SMALL : GEN_SET;
  let n = 1;
  while (s.parts[`${place}@gen#${n}`]) n++;
  const id = `${place}@gen#${n}`;
  s.parts[id] = { id, kind: GEN_KIND, place, from: 'shop', where: 'lying', holder: null, hand: 1, at: [x, z], yaw, on: null, look: { age: 0.3, livery: 0 } };
  s.gens ??= {};
  s.gens[id] = newGen(fuel, small);
  return id;
}

/** A new generator's state: as it comes from the board, dry of diesel, its sump full of oil. `small`: the small one. */
export function newGen(fuel = 0, small = false): GenState {
  const g: GenState = { fuel, oil: G.sump, line: fuel > 0 ? 1 : 0, rpm: 0, running: false, rack: 0, decomp: false, stop: false, cord: 0, pull: 0, puller: null, lowOil: 0, hours: 0, draw: 0, heat: 0, tripped: false };
  if (small) Object.assign(g, { small: true, crank: 0 });
  return g;
}

/**
 * THE SMALL GENERATOR'S BUTTON (change set 283): pressed while it stands still, its starter is
 * switched in to turn it (it lets go once it has caught, or after `starter.crankFor` s); pressed
 * while it turns, it stops it (the fuel shut off, as the big one's stop lever does). Returns what
 * the press did: 'start', 'stop', or null (not a small generator).
 */
export function genStart(s: WorldState, id: string): 'start' | 'stop' | null {
  if (!isSmallGen(s.parts[id])) return null;
  const g = stateOf(s, id);
  if (g.running || (g.crank ?? 0) > 0 || g.rpm > 50) {
    g.crank = 0;
    g.stop = true;
    return 'stop';
  }
  g.stop = false;
  g.crank = G.small.starter.crankFor;
  return 'start';
}

// ---- GE2: power from it ----

/** The tools that plug into it. */
export const PLUGS: readonly string[] = ['welder', 'charger', 'lamp', 'grinder'];

/** The volts at its sockets: the alternator's, while it turns and its breaker is in. */
export function socketVolts(g: GenState | undefined): number {
  return !g || g.tripped ? 0 : genVolts(g);
}

/** The volts a plugged tool gets now (0: not plugged, or nothing there). */
export function powerFor(s: WorldState, it: ItemState): number {
  return it.plug ? socketVolts(s.gens?.[it.plug]) : 0;
}

/** A plugged tool working this tick: what it draws is added to its generator's load. */
export function drawPower(s: WorldState, it: ItemState, watts: number): void {
  const g = it.plug ? s.gens?.[it.plug] : undefined;
  if (g) g.draw = (g.draw ?? 0) + watts;
}

/** Where a thing is (world x, z): in a hand, where its holder stands; on the ground, where it lies. */
function itemAt(s: WorldState, it: ItemState): [number, number] | null {
  if (it.place === 'held') {
    const p = s.players[it.holder ?? '']?.pose?.position;
    return p ? [p[0], p[2]] : null;
  }
  // (Clamped on a truck's batteries: where she is.)
  if (it.place === 'fitted') {
    const t = s.trucks[it.on ?? ''];
    return t ? [t.pos[0], t.pos[2]] : null;
  }
  return it.place === 'ground' && it.at ? [it.at[0], it.at[2]] : null;
}

/**
 * A power tool's lead into one of its sockets (`on`) or out. The tool in the player's hand, the
 * generator standing (not carried, not on a hook) within the lead's reach, a socket free (two).
 * Returns whether it changed.
 */
export function genPlug(s: WorldState, id: string, item: string, player: EntityId, on: boolean): boolean {
  const it = s.items[item];
  const o = s.parts[id];
  if (!it || !isGen(o) || !PLUGS.includes(it.kind) || it.place !== 'held' || it.holder !== player) return false;
  if (!on) {
    if (it.plug !== id) return false;
    it.plug = null;
    return true;
  }
  if (o.where === 'held' || o.where === 'hook' || it.plug === id) return false;
  if (Object.values(s.items).filter((x) => x.plug === id).length >= 2) return false;
  stateOf(s, id);
  it.plug = id;
  return true;
}

/** Its breaker's button pushed: back in, once it has cooled. Returns whether it went in. */
/** How bright a work lamp is now (0..1): put down on the ground, its lead in a generator giving volts. (The charger and lamp: GE2.) */
export function lampLit(s: WorldState, it: ItemState): number {
  if (it.kind !== 'lamp' || it.place !== 'ground') return 0;
  const v = powerFor(s, it);
  return v < G.lamp.minVolts ? 0 : Math.min(1, (v / G.volts) ** 2);
}

/**
 * Each tick, before the generators are stepped: what the charger and the lamp do and draw. A
 * charger clamped on a truck's batteries puts charge back by the volts it gets; a lit lamp draws.
 */
function powerTools(s: WorldState, dt: number): void {
  for (const it of Object.values(s.items)) {
    if (!it.plug) continue;
    if (it.kind === 'charger' && it.place === 'fitted') {
      const t = s.trucks[it.on ?? ''];
      const v = powerFor(s, it);
      if (!t || v < G.charger.minVolts) continue;
      drawPower(s, it, G.charger.watts);
      const sys = t.systems;
      sys.charge = Math.min(sys.health, sys.charge + G.charger.rate * Math.min(1, (v / G.volts) ** 2) * dt);
    } else if (it.kind === 'lamp' && lampLit(s, it) > 0) drawPower(s, it, G.lamp.watts);
    else if (it.kind === 'grinder' && it.amount < 1) {
      // The cordless grinder's battery on its charger, plugged into a generator (change set 283).
      const B = CONFIG.restore.grinderBattery;
      const v = powerFor(s, it);
      if (v < B.minVolts) continue;
      drawPower(s, it, B.watts);
      it.amount = Math.min(1, it.amount + (Math.min(1, (v / G.volts) ** 2) * dt) / B.genFor);
    }
  }
}

export function genBreaker(s: WorldState, id: string): boolean {
  const g = s.gens?.[id];
  if (!g || !g.tripped || (g.heat ?? 0) > genSpec(g).breaker.reset) return false;
  g.tripped = false;
  return true;
}

/** The alternator's volts now: none until it is excited, then in proportion to the revs. */
export function genVolts(g: GenState): number {
  return g.rpm < G.excite ? 0 : (G.volts * g.rpm) / G.governed;
}

/**
 * Where a generator stands (world x, z): where it lies, or, carried on a truck's floor (its `at` is
 * then in her design frame, x right and -z forward), where that is on her now. (Change set 283: a
 * lead plugged into one on a truck's bed was measured from the wrong place and pulled out.)
 */
function genAt(s: WorldState, o: LoosePart): [number, number] | null {
  if (o.where !== 'carried') return [o.at[0], o.at[1]];
  const t = s.trucks[o.on ?? ''];
  if (!t) return null;
  const [qx, qy, qz, qw] = t.quat;
  // (The design point (x, 0, z) turned by her quaternion: v + w t + q x t, with t = 2 q x v.)
  const x = o.at[0];
  const z = o.at[1];
  const tx = 2 * (qy * z);
  const ty = 2 * (qz * x - qx * z);
  const tz = 2 * (-qy * x);
  return [t.pos[0] + x + qw * tx + (qy * tz - qz * ty), t.pos[2] + z + qw * tz + (qx * ty - qy * tx)];
}

/** Its state, made if it has none yet (on the host). */
function stateOf(s: WorldState, id: string): GenState {
  s.gens ??= {};
  return (s.gens[id] ??= newGen(0, isSmallGen(s.parts[id])));
}

// ---- what hands do to it (intents) ----

/** The pull cord's handle held by `player` and pulled at `speed` m/s (0: held still; below 0: let go). */
export function genPull(s: WorldState, id: string, player: EntityId, speed: number): void {
  if (!isGen(s.parts[id])) return;
  const g = stateOf(s, id);
  if (g.puller && g.puller !== player) return;
  g.pull = Math.max(0, Math.min(8, speed));
  g.puller = speed >= 0 ? player : null;
}

/** The decompression lever: set (true) or dropped. */
export function genDecomp(s: WorldState, id: string, set: boolean): boolean {
  if (!isGen(s.parts[id])) return false;
  const g = stateOf(s, id);
  const changed = g.decomp !== set;
  g.decomp = set;
  return changed;
}

/** The stop lever: at stop (true) or at run. */
export function genStop(s: WorldState, id: string, stop: boolean): boolean {
  if (!isGen(s.parts[id])) return false;
  const g = stateOf(s, id);
  const changed = g.stop !== stop;
  g.stop = stop;
  return changed;
}

/**
 * A held can poured into its tank (`jerry`) or sump (`engineOil`): `litres` this tick, as much as
 * there is room for and the can holds. Returns what went in.
 */
export function genPour(s: WorldState, id: string, can: string, player: EntityId, litres: number): number {
  const it = s.items[can];
  if (!isGen(s.parts[id]) || !it || it.place !== 'held' || it.holder !== player) return 0;
  const g = stateOf(s, id);
  // (The small one's sump is sealed: only diesel goes in it.)
  const room = it.kind === 'jerry' ? genSpec(g).tank - g.fuel : it.kind === 'engineOil' && !g.small ? G.sump - g.oil : 0;
  const go = Math.max(0, Math.min(litres, it.amount, room));
  if (go <= 0) return 0;
  it.amount -= go;
  if (it.kind === 'jerry') g.fuel += go;
  else g.oil += go;
  return go;
}

// ---- each tick, on the host ----

/**
 * Every generator one tick on (`dt` s). `emit`: a sound or a word for the world's events
 * (`start` when it first fires, `stop` when it stops turning, `clunk` when the decompressor drops).
 */
export function stepGenerators(s: WorldState, dt: number, emit: (id: string, kind: 'start' | 'stop' | 'clunk' | 'trip' | 'unplug') => void): void {
  // (A state for each generator there is; none left for one that has gone.)
  // (The cordless grinder put back on its bench in the barn charges from the mains: change set 283.)
  const grinder = s.items.grinder;
  if (grinder && grinder.place === 'home' && grinder.amount < 1) grinder.amount = Math.min(1, grinder.amount + dt / CONFIG.restore.grinderBattery.shedFor);
  for (const o of Object.values(s.parts)) if (isGen(o)) stateOf(s, o.id);
  if (!s.gens) return;
  for (const id of Object.keys(s.gens)) if (!isGen(s.parts[id])) delete s.gens[id];
  powerTools(s, dt);
  for (const [id, g] of Object.entries(s.gens)) stepGen(g, dt, (k) => emit(id, k));
  // A lead carried beyond its length pulls out; one whose generator has gone (or is lifted) is out.
  for (const it of Object.values(s.items)) {
    if (!it.plug) continue;
    const o = s.parts[it.plug];
    const at = itemAt(s, it);
    const from = isGen(o) ? genAt(s, o) : null;
    // (And a tool put away, stowed on a truck or gone back to the bench: its lead comes out with it.)
    if (!isGen(o) || !from || !at || o.where === 'held' || o.where === 'hook' || len2(at[0] - from[0], at[1] - from[1]) > G.lead + 0.5) {
      emit(it.plug, 'unplug');
      it.plug = null;
    }
  }
}

/** One generator one tick on. Exported for the tests. */
export function stepGen(g: GenState, dt: number, emit: (kind: 'start' | 'stop' | 'clunk' | 'trip') => void = () => {}): void {
  // (The small one's numbers laid over the big one's.)
  const G = genSpec(g);
  const C = G.cord;
  let w = (g.rpm * Math.PI) / 30;
  // THE SMALL ONE'S STARTER (change set 283): while switched in, a torque falling to none at its free
  // speed; it lets go once the engine has caught (above `dropAt`) or after `crankFor` s.
  let starterTorque = 0;
  if (G.starter && (g.crank ?? 0) > 0) {
    const S = G.starter;
    starterTorque = S.torque * Math.max(0, 1 - g.rpm / S.free);
    g.crank = Math.max(0, (g.crank ?? 0) - dt);
    if (g.rpm > S.dropAt) g.crank = 0;
  }
  // The cord: out while pulled, at the hand's speed, to its length; wound back by its recoil when let go.
  let cordTorque = 0;
  if (g.pull > 0 && g.cord < C.length) {
    // (The cord drives the pulley only while it is pulled faster than the pulley's rim turns.)
    const rim = w * C.radius;
    if (g.pull > rim) cordTorque = Math.min(C.force * C.radius, ((g.pull - rim) / C.radius) * (G.inertia / Math.max(dt, 1e-3)));
    g.cord = Math.min(C.length, g.cord + Math.max(g.pull, rim) * dt);
    // The automatic decompressor drops partway through the pull.
    if (g.decomp && g.cord >= C.release * C.length) {
      g.decomp = false;
      emit('clunk');
    }
  } else if (!g.puller) g.cord = Math.max(0, g.cord - C.recoil * dt);
  // Fuel to the injector: the line fills from the tank by gravity; with the tank dry it is what is left in it.
  if (g.fuel > 0) g.line = Math.min(1, g.line + G.lineFill * dt);
  // Whether it fires: fast enough, fuel there, the stop lever at run, the decompressor shut, and the low-oil switch not tripped.
  // (The small one's sump is sealed for life: never low.)
  const oilLow = !g.small && g.oil < G.oilLow * G.sump;
  const tripped = oilLow && g.lowOil >= G.oilTrip;
  const fires = g.rpm >= G.fireFrom && g.line > 0.5 && !g.stop && !g.decomp && !tripped;
  // The governor: the rack opens by how far short of its speed it is (full while starting).
  g.rack = fires ? Math.max(0, Math.min(1, (G.governed - g.rpm) * G.gain)) : 0;
  const firing = fires ? g.rack * G.torque : 0;
  const friction = G.friction[0] + G.friction[1] * g.rpm;
  // (Compressing the charge costs work only when nothing burns in it; firing, the expansion gives it back.)
  const compression = !fires && !g.decomp ? G.compression : 0;
  // GE2: what the tools draw is a load on the crank: power over its speed (none with the breaker out).
  const draw = g.tripped ? 0 : (g.draw ?? 0);
  const load = draw > 0 && g.rpm > G.excite ? draw / Math.max(w, 1) : 0;
  const drag = friction + compression + load;
  // The crank: what drives it, less what holds it back (which can only stop it, never turn it back).
  const drive = cordTorque + firing + starterTorque;
  w = Math.max(0, w + ((drive - (w > 0 || drive > drag ? drag : drive)) / G.inertia) * dt);
  const was = g.running;
  g.rpm = (w * 30) / Math.PI;
  g.running = fires && g.rpm > 0;
  if (g.running && !was) emit('start');
  if (was && g.rpm < 50 && !g.running) emit('stop');
  // (Stopped by its button: once it stands, the next press starts it again.)
  if (g.small && g.stop && g.rpm < 1 && !g.crank) g.stop = false;
  // Fuel burnt: by the rack and the revs; out of the line first if the tank is dry.
  if (fires) {
    const used = G.fuelFull * g.rack * (g.rpm / G.governed) * dt;
    if (g.fuel > 0) g.fuel = Math.max(0, g.fuel - used);
    else g.line = Math.max(0, g.line - used / G.lineLitres);
    g.hours += dt / 3600;
  }
  // The breaker: its heat goes toward (draw / rated)^2; at 1 it pops out. Then it cools.
  const B = G.breaker;
  g.heat = Math.max(0, (g.heat ?? 0) + (((draw / B.rated) ** 2 - (g.heat ?? 0)) * dt) / B.tau);
  if (!g.tripped && g.heat >= 1) {
    g.tripped = true;
    emit('trip');
  }
  g.draw = 0;
  // The low-oil switch counts while it runs low; stopped, it is ready to let it start again.
  if (!oilLow || g.rpm < 50) g.lowOil = 0;
  else if (g.running) g.lowOil += dt;
}

/** Your walking pace (0..1 of your own) while you push a generator on its wheels over ground this soft (CONFIG.generator.wheels). */
export function pushPace(softness: number, walk: number): number {
  const W = G.wheels;
  const weight = G.mass * 9.81;
  const resist = weight * (W.roll + W.sink * Math.max(0, softness));
  if (resist >= W.push) return 0;
  return Math.min(1, W.power / resist / Math.max(0.1, walk));
}
