import { burnSuit, pourSuit, takeOffSuit, wearSuit } from './jetSuit';
import { genBreaker, genDecomp, genPlug, genPour, genPull, genStart, genStop, stepGenerators } from './generator';
import { oilFilter, putPanUnder, stepOilChange, sumpPlug } from './oilChange';
import { faultDef } from './faults';
import { dealClass, dealJobs, severityOf, report, type JobClass } from './severity';
import { freeEngines, guideLoad, hookPart, seatLoads, unhook } from './hoist';
import { placeAt, stepRestore, toolOf, workAt } from './restore';
import { rebuild, wash } from './rebuild';
import { faultIn, setFault } from './catalogue';
import { toWorld } from '../world/barnPlan';
import { buyTruck, CONDITIONS, freePlace, kitFromShelf, kitToShelf, orderPart, standingPlaces, stowSupply, supplyFromShelf, supplyToShelf, sweepShelves, sellTruck, sendBack, stepStock } from './shop';
import { DEFAULT_SPEC, SPECS, specOf } from './specs';
import { seatBoardable } from './seats';
import { charge } from './rewards';
import { dealSites, listen, stepRumours } from './rumours';
import { newRewards, oilPay, stepRewards } from './rewards';
import { hingesAtStart, oilHinge } from './hinges';
import { dealDecay } from './decay';
import { CONFIG } from '../config';
import type { EntityId } from '../core/ids';
import type { Intent } from '../core/intents';
import { stepTags, tag } from './tags';
import { addPhoto } from './photos';
import { planId, clearPlan, drawPlan, layPlan, rollPlan, shotPlan, stepPlans, straightPlan, undoPlan } from './planBoard';
import { clamp, type Vec3, len2, len3 } from '../core/math';
import { REGION } from '../world/region';
import { anchorById, anchorPoint, groundHeight, inField } from './terrain';
import { stepDamage, type SkinMemory } from './damage';
import { setSoftActive, SOFT, takeCrunch, tunedOf } from './softBody';
import { comDesign, designToWorld, fairleadDesign, hookRestDesign, newTruck, stepJib, stepTruck, towPointWorld } from './vehicle';
import { deckBearing, docked, homeOnDeck, stepDecks, useDecks } from './deck';
import { stepStrapped } from './engine';
import { lashOn } from './lash';
import { blockAt, carriesKit, layKit, newKit, packUpKit, plankLines, rigStrap, shovelStroke, stepKit, stowKit, takeKit } from './kit';
import { hookRope, stepRopes } from './rope';
import { haulPuller, hookPuller, slingPuller, stepPullers } from './handWinch';
import { hoseOn, layBag, stepBags } from './liftBag';
import { DigMap } from './dig';
import { isPetrol } from './ignition';
import { stepBridges, useBridges } from './bridges';
import { newWeather, stepWeather, useWeather, type Difficulty, type WeatherKind } from './weather';
import { BACKPACK, OWN_TOOL, playerTools, ownTool, cleanPoints, dropItem, fitGauge, placeJack, workJack, newItems, pourItem, sprayEther, stepItems, takeItem, truckItems, packItem, unpackItem, layItem } from './items';
import { primerStroke, workStopLever } from './systems';
import type { Condition, ItemKind, KitKind, LoosePart, PlayerPose, TruckState, WorldEvent, WorldState } from './world';
import { fitPart, isGone, lampMounts, layPart, lockerOn, newPart, returnPart, stowPart, takeOff, takePart, turnBolt } from './parts';
import { roomFor, stowSpares, weighCargo } from './cargo';
import { isWorkCrane, pushCrane, stepPushes } from './workCrane';
import { mountPart, standOf, turnPart } from './stands';

/**
 * The authoritative world. Players never change the state themselves: their hands, mouse
 * and keys make INTENTS ("set truck-1's gear to 2"), and `step` applies them at the start of
 * each fixed tick, then moves the truck on. (This is the seam a second player will come
 * through later, as in Workboat World.)
 */
export const TRUCK_ID = 'truck-1';
/** The second truck, abandoned out on the place: to be found, mended and brought home. */
export const LOST_ID = 'truck-lost';

export class Simulation {
  /** How far each truck's priming lever and seized stop lever have gone since their last sound (the host's alone: only sounds hang on it). */
  private readonly primeTravel = new Map<string, number>();
  private readonly stopTravel = new Map<string, number>();
  /** (A joined player's copy is replaced by the host's snapshots: app/App.ts.) */
  state: WorldState;
  /** What the ground remembers of the wheels (sim/dig.ts). Not in `state`: it is sent its own way. */
  readonly dig = new DigMap();

  /**
   * `conditions`: the state each truck starts in (a fault is one of these; sim/world.ts
   * Condition): one truck for each, `truck-1` first, parked side by side.
   */
  /** `kinds`: which kind of vehicle each of those trucks is (sim/specs.ts); the Ranger where not said. */
  /**
   * `startDecay`: a number from which each start truck's wear is dealt (sim/decay.ts: her age,
   * colour, lost panels, tyres, rusted brakes, low water and oil); null: as new (the tests').
   */
  constructor(conditions: Condition | Condition[] = 'healthy', private kinds: string[] = [], startDecay: number | null = null) {
    this.state = { time: 0, tick: 0, clock: CONFIG.day.start, clockRate: 24 / CONFIG.day.length, trucks: parkTrucks(conditions, kinds, startDecay), items: newItems(), kit: {}, parts: {}, players: {}, events: [], seq: 0, rewards: newRewards() };
    this.state.kit = newKit(kitTrucks(this.state.trucks));
    Object.assign(this.state.items, truckItems(kitTrucks(this.state.trucks)));
    // (A spare wheel on her bed in a game; the tests' new trucks, made without wear, carry none.)
    if (startDecay !== null) stowSpares(this.state, kitTrucks(this.state.trucks));
  }

  /** A new game in the same world: a fresh truck in a new condition, the tools back where they live. The players stay. */
  reset(conditions: Condition | Condition[], startDecay: number | null = null): void {
    this.state.trucks = parkTrucks(conditions, this.kinds, startDecay);
    this.still.clear();
    this.state.items = { ...newItems(), ...truckItems(kitTrucks(this.state.trucks)) };
    // (Each player after the first keeps a set of tools of their own: sim/items.ts `ownTool`.)
    for (const id of Object.keys(this.state.players).slice(1)) Object.assign(this.state.items, playerTools(id));
    this.state.kit = newKit(kitTrucks(this.state.trucks));
    this.state.parts = {};
    if (startDecay !== null) stowSpares(this.state, kitTrucks(this.state.trucks));
    this.state.events = [];
    this.state.rewards = newRewards();
    delete this.state.reports;
    // (A new game, new trucks: every plan board rolled up, its lines wiped.)
    delete this.state.plans;
    delete this.state.planShots;
    this.dig.clear();
  }

  /** Starts the weather (sim/weather.ts): from a seed, at a difficulty; a new game keeps it going. The tests' worlds have none. */
  startWeather(seed: number, difficulty?: Difficulty, first?: WeatherKind): void {
    this.state.weather = newWeather(seed, difficulty, first);
  }

  addPlayer(id: EntityId, name: string, look?: number): void {
    // (A player after the first has a set of tools of their own: sim/items.ts `ownTool`.)
    if (Object.keys(this.state.players).length && !this.state.players[id]) Object.assign(this.state.items, playerTools(id));
    this.state.players[id] = { id, name, pose: null, look };
  }

  /** A player has gone: out of any seat, whatever they held back where it lives. */
  removePlayer(id: EntityId): void {
    for (const t of Object.values(this.state.trucks)) {
      if (t.driver === id) Object.assign(t, { driver: null, throttle: 0, brake: 0, starter: false, winchLever: 0 });
      if (t.passenger === id) t.passenger = null;
      if (t.winch.holder === id) Object.assign(t.winch, { holder: null, hook: 'ground' });
    }
    const at0 = this.state.players[id]?.pose?.position;
    // (A jet suit they wore is left lying where they stood: docs/JET_SUIT_PLAN.md.)
    for (const it of Object.values(this.state.items)) if (it.holder === id) Object.assign(it, it.place === 'worn' && at0 ? { holder: null, place: 'ground', at: [at0[0], groundHeight(at0[0], at0[2]), at0[2]], yaw: 0 } : { holder: null, place: 'home' });
    // (Their own set of tools goes with them: wherever it was, fitted or held, it is no longer anyone's.)
    for (const key of Object.keys(this.state.items)) if (key.endsWith(`${OWN_TOOL}${id}`)) delete this.state.items[key];
    // (What they held of the kit is left where they stood.)
    const at = this.state.players[id]?.pose?.position;
    for (const k of Object.values(this.state.kit)) if (k.place === 'held' && k.holder === id) Object.assign(k, at ? { holder: null, place: 'laid', at: [at[0], at[2]], yaw: 0 } : { holder: null, place: 'stowed' });
    // (And any part off a truck, likewise; with nowhere to leave it, by the truck it came off.)
    for (const o of Object.values(this.state.parts)) {
      const by = this.state.trucks[o.from]?.pos;
      if (o.where === 'held' && o.holder === id) Object.assign(o, { where: 'lying', holder: null, at: at ? [at[0], at[2]] : by ? [by[0] + 2.5, by[2]] : o.at });
    }
    // (Their plan board goes with them: sim/planBoard.ts.)
    if (this.state.plans) delete this.state.plans[planId(id)];
    if (this.state.planShots) delete this.state.planShots[id];
    delete this.state.players[id];
  }

  /** Where a player's head and hands are, for their figure (it changes nothing in the model). */
  setPose(id: EntityId, pose: PlayerPose): void {
    const p = this.state.players[id];
    if (p) p.pose = pose;
  }

  /** Is this player in a seat of any truck (nobody sits in two)? */
  /**
   * RECOVERED TO THE YARD (owner, 12 Nov 2026: "there needs to be a way to recover back to the
   * start position if you're by yourself"): one of the players' own trucks is stood back on
   * her place at the start, on her wheels, stopped, handbrake on, out of gear, her winch wound
   * home, whoever is in her still in her. Her engine is left as it was. Anything made fast to
   * her is let go (another truck's hook, a rope's end), so nothing is dragged after her. Not a
   * wreck (bringing those home is the game), and not a truck on a transporter's deck.
   */
  private recover(t: TruckState): void {
    const n = /^truck-(\d+)$/.exec(t.id);
    if (!n || t.carried) return;
    // (One bought at the shop: back to the place she was first stood in, or the first free one.)
    if (t.bay !== undefined) {
      const mine = standingPlaces()[t.bay];
      const free = mine && !Object.values(this.state.trucks).some((o) => o !== t && len2(o.pos[0] - mine.x, o.pos[2] - mine.z) < CONFIG.net.spacing * 0.8) ? mine : freePlace(this.state, t.id);
      if (free) {
        this.standAt(t, free.x, free.z, free.yaw);
        return;
      }
    }
    const s = REGION.start;
    // Her own place in the row; if something stands there now, the next free one along.
    // (A truck called out from the yard, `truck-11` and on, is stood after the start trucks' places.)
    let slot = t.called ? CONFIG.net.trucks : Number(n[1]) - 1;
    const at = (k: number): [number, number] => [s.x + Math.cos(s.yaw) * k * CONFIG.net.spacing, s.z - Math.sin(s.yaw) * k * CONFIG.net.spacing];
    const taken = (k: number): boolean => Object.values(this.state.trucks).some((o) => o !== t && len2(o.pos[0] - at(k)[0], o.pos[2] - at(k)[1]) < CONFIG.net.spacing * 0.8);
    for (let tries = 0; tries < 12 && taken(slot); tries++) slot++;
    const [x, z] = at(slot);
    this.standAt(t, x, z, s.yaw);
  }

  /**
   * A truck stood on her wheels at (x, z) facing `yaw`: stopped, handbrake on, out of gear, her
   * winch wound home, whoever is in her still in her, her engine as it was; anything made fast
   * to her let go.
   */
  private standAt(t: TruckState, x: number, z: number, yaw: number): void {
    const fresh = newTruck(t.id, x, z, yaw, 'healthy', 0, undefined, t.spec);
    t.pos = fresh.pos;
    t.quat = fresh.quat;
    t.vel = [0, 0, 0];
    t.angVel = [0, 0, 0];
    // (Her wheels as a truck's newly stood there, but for her own tyres' pressure and any seized brake.)
    t.wheels = fresh.wheels.map((w, k) => ({ ...w, pressure: t.wheels[k]?.pressure ?? w.pressure, seized: t.wheels[k]?.seized ?? w.seized }));
    t.speed = 0;
    t.steerActual = 0;
    if (t.levers) t.levers = [0, 0];
    t.snatch = fresh.snatch;
    // (If her tumbling broke her engine's numbers, it is stopped; otherwise it is left as it was.)
    if (!Number.isFinite(t.engine.rpm)) t.engine = fresh.engine.running ? { ...fresh.engine, running: false, rpm: 0 } : fresh.engine;
    t.steer = 0;
    t.throttle = 0;
    t.brake = 0;
    t.gear = 0;
    t.handbrake = true;
    delete t.handPull;
    t.winchLever = 0;
    // (A crane's load is let go where it is: run 2, P7.)
    if (t.winch.load) {
      t.winch.load.rest = true;
      unhook(this.state, t);
    }
    t.winch = fresh.winch;
    t.pulled = null;
    for (const o of Object.values(this.state.trucks)) {
      if (o !== t && o.winch.anchor?.startsWith(`${t.id}/`)) o.winch = { ...o.winch, hook: 'home', hookPos: null, holder: null, anchor: null, via: null, tension: 0 };
      if (o.carried?.by === t.id) o.carried = null;
    }
    for (const k of Object.values(this.state.kit)) {
      if (k.kind === 'rope' && k.ends.some((e) => e?.startsWith(`${t.id}/`))) Object.assign(k, { place: 'stowed', ends: [null, null], holder: null });
      if (k.kind === 'puller' && k.ends[0]?.startsWith(`${t.id}/`)) Object.assign(k, { place: 'stowed', anchor: null, ends: [null, null], holder: null, load: 0 });
      if (k.kind === 'bag' && k.ends[0]?.startsWith(`${t.id}/`)) Object.assign(k, { place: 'laid', ends: [null, null] });
    }
    this.still.delete(t.id);
    this.emit('lever');
  }

  /**
   * CALLING THE YARD (CONFIG.call; app/yardRadio.ts): a truck of this kind sent out to stand at
   * (x, z) facing `yaw`, new, healthy, with her own recovery kit; or, if the yard's one of that
   * kind is already out, that same truck brought there (not while anyone is in her or she is on
   * a transporter). Charged for (sim/rewards.ts). Returns whether one was sent.
   */
  callTruck(kind: string, args: number[] | undefined): boolean {
    const kinds = Object.keys(SPECS);
    const k = kinds.indexOf(kind);
    const [x, z, yaw] = args ?? [];
    if (k < 0 || !Number.isFinite(x) || !Number.isFinite(z) || !Number.isFinite(yaw) || !inField(x, z)) return false;
    const id = `truck-${CONFIG.call.idFrom + k}`;
    const have = this.state.trucks[id];
    if (have) {
      if (have.driver || have.passenger || have.carried) return false;
      this.standAt(have, x, z, yaw);
      have.calledAt = this.state.time;
    } else {
      const t = newTruck(id, x, z, yaw, 'healthy', 0, undefined, kind);
      t.called = true;
      t.calledAt = this.state.time;
      this.state.trucks[id] = t;
      Object.assign(this.state.kit, newKit([t]));
      Object.assign(this.state.items, truckItems([t]));
      stowSpares(this.state, [t]);
    }
    charge(this.state, `Sent out: the ${(SPECS[kind] as { name?: string }).name ?? kind}`, CONFIG.call.cost);
    this.emit('lever', 0.5);
    return true;
  }

  private seatedAnywhere(id: EntityId): boolean {
    return Object.values(this.state.trucks).some((t) => t.driver === id || t.passenger === id);
  }

  private emit(kind: WorldEvent['kind'], mag = 1, truck?: EntityId): void {
    const s = this.state;
    s.events.push(truck ? { seq: ++s.seq, kind, mag, truck } : { seq: ++s.seq, kind, mag });
    if (s.events.length > 32) s.events.splice(0, s.events.length - 32);
  }

  /**
   * Intents that threw when they were applied (dropped: `step`), with the error's words, for the
   * app to show and log (`App.reportFailures`) and then empty. This machine's own, not the world's.
   */
  readonly failures: { intent: Intent; error: string }[] = [];

  /** One tick of `dt` seconds. */
  step(intents: Intent[], dt: number): void {
    const s = this.state;
    for (const i of intents) {
      // (Never a number that is not a number: one from any player's machine, a joined player's
      // above all, would poison a truck's state and with it every frame on every machine: the
      // owner's crash when the other player worked the foot pump, 19 Nov 2026.)
      if (!wellFormed(i)) continue;
      // (One that throws is dropped and the game goes on: one player's bad click must never stop the
      // host's world, and with it everyone's game. docs/MP_BUGS_PLAN.md M1; the app shows them.)
      try {
        this.apply(i);
      } catch (e) {
        this.failures.push({ intent: i, error: e instanceof Error ? e.message : String(e) });
        if (this.failures.length > 20) this.failures.shift();
      }
      // (Anything done to a truck wakes her.)
      this.still.delete(i.targetId);
    }
    if (intents.length) sweepShelves(s);
    // (The ground and the water as this world's weather has left them, for everything stepped below.)
    useWeather(s.weather);
    useBridges(s);
    // (A transporter's ramps, let down, are a surface the wheels run on: sim/deck.ts.)
    useDecks(s.trucks);
    const n = CONFIG.tick.substeps;
    const all = Object.values(s.trucks);
    // The planks lying on the ground, as the wheels need them (sim/kit.ts).
    const planks = plankLines(s, this.dig);
    // TRAILERS (run 4, H3; CONFIG.truck.trailer): a trailer's brakes are the towing truck's, and
    // her winch's drive is its engine (her "engine" is only where that drive is kept).
    for (const t of all) {
      if (!specOf(t).trailer) continue;
      // (A workshop crane is no trailer to couple: she stands on her brakes unless a hand pushes her. sim/workCrane.ts.)
      if (isWorkCrane(t)) {
        t.brake = 1;
        t.handbrake = !t.push;
        continue;
      }
      const tug = t.hitch ? s.trucks[t.hitch] : null;
      // (A coupling to a truck that is gone, sold or sent away, is no coupling.)
      if (t.hitch && (!tug || tug.towing !== t.id)) t.hitch = null;
      const TRL = specOf(t).trailer!;
      if (tug) {
        // (The eye sliding home on the hook.)
        if (t.hitchLen !== undefined) {
          const d = TRL.bar - t.hitchLen;
          const step = TRL.settle * dt;
          if (Math.abs(d) <= step) delete t.hitchLen;
          else t.hitchLen += Math.sign(d) * step;
        }
      } else if (!t.carried) {
        // COUPLING BY NEARNESS: a truck's tow hook within reach of her bar's eye, ahead of her, the truck going slowly.
        const pivot = designToWorld(t, TRL.pivot);
        const ahead = designToWorld(t, [TRL.pivot[0], TRL.pivot[1], TRL.pivot[2] - 1]);
        let near = false;
        for (const o of all) {
          const hook = (specOf(o).towPoints as unknown as Record<string, number[]>).rear;
          if (o === t || specOf(o).trailer || o.towing || o.carried || !hook) continue;
          const p = designToWorld(o, hook);
          const d = len3(p[0] - pivot[0], p[1] - pivot[1], p[2] - pivot[2]);
          if (Math.abs(d - TRL.bar) < TRL.reach + TRL.clear) near = true;
          // (In front of her: within about fifty degrees of straight ahead.)
          const fwd = ((p[0] - pivot[0]) * (ahead[0] - pivot[0]) + (p[2] - pivot[2]) * (ahead[2] - pivot[2])) / (d || 1);
          if (t.unhitched || Math.abs(d - TRL.bar) > TRL.reach || fwd < 0.64 || len2(o.vel[0], o.vel[2]) > TRL.coupleSpeed) continue;
          t.hitch = o.id;
          o.towing = t.id;
          t.hitchLen = d;
          t.handbrake = false;
          this.still.clear();
          this.emit('clunk');
          break;
        }
        // (Let go by hand, she may couple again once the truck has drawn clear.)
        if (t.unhitched && !near) delete t.unhitched;
      }
      // (Her brakes are the truck's: the pedal, and with the truck's handbrake on her spring brakes are on too, so a parked rig stands against a winch's pull: change set 154.)
      t.brake = t.hitch && tug ? Math.max(tug.brake, tug.handbrake ? 1 : 0) : 0;
      t.engine.running = !!tug?.engine.running;
      t.engine.rpm = tug?.engine.running ? tug.engine.rpm : 0;
    }
    for (const t of all) if (t.towing && s.trucks[t.towing]?.hitch !== t.id) t.towing = null;
    // A workshop crane walked by her handle (sim/workCrane.ts): moved before the trucks are stepped.
    for (const id of stepPushes(s, dt)) this.still.set(id, 0);
    // The kinetic ropes' pulls for this tick (sim/rope.ts).
    stepRopes(s, dt, (kind) => this.emit(kind));
    // The hand winches' pulls (sim/handWinch.ts).
    stepPullers(s, (kind) => this.emit(kind));
    // The lifting bags: filled by an exhaust, pushing up on what is over them (sim/liftBag.ts).
    stepBags(s, dt);
    // The parts each truck carries on her load floor, by weight (sim/parts.ts).
    weighCargo(s);
    // (What each snatch block carries is reckoned afresh each tick: the most in any of the truck's small steps.)
    for (const t of all) if (t.winch.via) t.winch.via.load = 0;
    // A truck is pulled only while another's hook is on her (the pull itself is set by the puller's step, each tick).
    for (const t of all) if (t.pulled && !all.some((o) => o.winch.hook === 'anchored' && o.winch.anchor?.startsWith(`${t.id}/`))) t.pulled = null;
    for (const t of all) {
      // (Her hinges, dry as her age, the first time she is stepped: sim/hinges.ts.)
      t.hinges ??= hingesAtStart(t);
      // The other trucks are solid to this one: three posts along each one's length.
      // A truck on a transporter's rails or deck is not stepped on her own: sim/deck.ts places her.
      if (t.carried) {
        this.still.set(t.id, 0);
        // (Her engine goes on: the stop knob, the master switch and the throttle still work, change set 252.)
        stepStrapped(t, dt, (kind) => this.emit(kind));
        stepItems(s, t);
        continue;
      }
      // A truck standing dead with nobody at her is left as she lies (the recovery jobs' trucks
      // stand for most of a game before anyone reaches them): her step is skipped once she has
      // been still for `sleepAfter` s, until someone does something to her or pulls on her.
      const idle = this.idle(t);
      const stillFor = idle ? (this.still.get(t.id) ?? 0) + dt : 0;
      this.still.set(t.id, stillFor);
      if (stillFor > CONFIG.tick.sleepAfter) {
        // (Made new only when not already nothing: a sleeping truck is otherwise two new lists a tick.)
        if (t.vel[0] || t.vel[1] || t.vel[2]) t.vel = [0, 0, 0];
        if (t.angVel[0] || t.angVel[1] || t.angVel[2]) t.angVel = [0, 0, 0];
        continue;
      }
      // (Not a lorry and the truck on her deck to each other.)
      // (Nor a workshop crane and a truck: her legs go under a truck's front, sim/workCrane.ts.)
      // (Worked out only for a truck that is stepped, not for one asleep: change set 264.)
      const trucksBy = all.length > 1 && !isWorkCrane(t) ? all.filter((o) => o !== t && o.carried?.by !== t.id && !docked(o, t) && !docked(t, o) && !isWorkCrane(o)).flatMap(truckAsPosts) : NONE;
      // (And a shut field gate across an old road, W5: a row of posts along its bar.)
      const shut = shutGates(s);
      const others = shut.length ? [...trucksBy, ...shut] : trucksBy;
      stepJib(t, dt);
      // (Her shell, a soft body, is stepped only with someone near her: sim/softBody.ts.)
      const SB = specOf(t).soft;
      if (SB) {
        let near = !!t.driver || !!t.passenger || !Object.values(s.players).some((p) => p.pose);
        for (const p of Object.values(s.players)) if (!near && p.pose && len2(p.pose.position[0] - t.pos[0], p.pose.position[2] - t.pos[2]) < SB.wakeNear) near = true;
        setSoftActive(t, near && SOFT.on);
      }
      const was = { pos: [...t.pos] as Vec3, quat: [...t.quat] as typeof t.quat };
      const moving = { vel: [...t.vel] as Vec3, angVel: [...t.angVel] as Vec3 };
      for (let k = 0; k < n; k++) stepTruck(t, dt / n, (kind) => this.emit(kind), others, this.dig, s.trucks, planks);
      // (A number in her that is not a number would stop every frame on every machine: put her back.)
      mendTruck(t, was);
      // (A workshop crane let go stands on her braked wheels: a load swinging under her boom does not walk her about. sim/workCrane.ts.)
      if (isWorkCrane(t) && !t.push) {
        t.pos[0] = was.pos[0];
        t.pos[2] = was.pos[2];
        t.vel[0] = 0;
        t.vel[2] = 0;
      }
      // (Her knocks: a fall, a roll, a tree. Sim/damage.ts; a crunch for each place hit, as hard as it was.)
      // (A soft-bodied kind is bent by her shell itself, sim/softBody.ts: the crunch is as loud as the bending was.)
      const soft = tunedOf(t.spec);
      if (soft) {
        // (The bending since the last crunch heard from her, one crunch at most every `crunchGap` s:
        // a tumble bends her a little every tick, and a crunch a tick is a rattle, not a crash.)
        const bent = (this.bending.get(t.id) ?? 0) + takeCrunch(t);
        const since = s.time - (this.crunchedAt.get(t.id) ?? -1e9);
        if (bent > soft.crunch && since >= soft.crunchGap) {
          this.emit('crunch', Math.min(3, 0.5 + Math.sqrt(bent / soft.crunch) / 3), t.id);
          this.crunchedAt.set(t.id, s.time);
          this.bending.set(t.id, 0);
        } else this.bending.set(t.id, bent * 0.98); // (bending not yet heard fades over a second or so: a scrape is not a crunch)
      } else for (const hard of stepDamage(t, this.skins, comDesign(specOf(t)), moving)) this.emit('crunch', Math.min(3, 0.5 + hard / 2), t.id);
      stepItems(s, t);
    }
    for (const freed of stepDecks(s, dt)) this.still.set(freed.id, 0);
    // A crane's hook lifting an engine out of a truck, or letting one down into her (run 2, P7: sim/hoist.ts).
    for (const id of freeEngines(s)) {
      this.still.set(id, 0);
      this.emit('clunk', 0.8);
    }
    for (const id of seatLoads(s)) {
      this.still.set(id, 0);
      this.emit('clunk', 1);
    }
    stepKit(s, dt, (kind) => this.emit(kind));
    // (Bridges: the wheels' loads on them this tick against their limits; one that fails is a great crack. W3.)
    stepBridges(s, dt, () => this.emit('crack', 3));
    // (Bare metal left too long rusts again: run 3.)
    if (s.tick % 60 === 0) stepRestore(s);
    stepOilChange(s, dt);
    stepRewards(s);
    stepRumours(s);
    stepTags(s);
    stepPlans(s);
    // Field generators (sim/generator.ts): their engines, wherever they are.
    stepGenerators(s, dt, (_id, kind) => {
      if (kind === 'clunk') this.emit('lever', 0.4);
      // (GE2: its breaker popping out, a lead pulled out of its socket.)
      if (kind === 'trip') this.emit('lever', 0.9);
      if (kind === 'unplug') this.emit('lever', 0.3);
    });
    s.time += dt;
    // The weather and the ground's wetness move on with the clock (game hours): sim/weather.ts.
    if (s.weather) stepWeather(s.weather, dt * s.clockRate);
    const before = s.clock;
    s.clock = (s.clock + dt * s.clockRate) % 24;
    // (The makers' stock: dealt on the first tick, and again each morning. sim/shop.ts.)
    stepStock(s, before);
    s.tick++;
  }

  /** How long each truck has stood idle (s): see `step`. Not part of the world's state. */
  private readonly still = new Map<EntityId, number>();
  /** A soft body's bending not yet heard, and when she was last heard (sim/softBody.ts): the host's own. */
  private readonly bending = new Map<EntityId, number>();
  private readonly crunchedAt = new Map<EntityId, number>();
  /** Where each truck's damage skin was last tick (sim/damage.ts): the host's own, not in the state. */
  private readonly skins: SkinMemory = new Map();

  /** Nothing is happening to this truck: nobody aboard, engine dead and cold, at rest, nothing being worked on her, no cable on her or out from her. */
  private idle(t: TruckState): boolean {
    const e = t.engine;
    const y = t.systems;
    return (
      !t.driver &&
      !t.passenger &&
      !t.pulled &&
      !t.snatch &&
      !t.haul?.length &&
      // (A trailer on a truck's hook goes where the truck goes: run 4, H3.)
      !t.hitch &&
      !(t.jib && (t.jib.turn || t.jib.raise || t.jib.brace)) &&
      // (A workshop crane's chain being worked by hand, or her handle held: sim/workCrane.ts.)
      !(t.jib && t.winchLever) &&
      !t.push &&
      t.winch.hook === 'home' &&
      // (A crane's load still swinging: run 2, P7.)
      !(t.winch.load && !t.winch.load.rest) &&
      !e.running &&
      !e.cranking &&
      Math.abs(e.rpm) < 1 &&
      !t.starter &&
      !t.ctis &&
      !y.bleedOpen &&
      !y.boost &&
      // (A radiator that leaks goes on leaking, and an open drain tap goes on running, with nobody there.)
      !t.parts.drain &&
      // (Nor does oil stop running out of her sump or her filter's seat: sim/oilChange.ts.)
      !((y.sumpOpen || y.filterOff) && y.oilLevel > 0) &&
      // (Starting spray in her intake blows away with nobody there.)
      !y.ether &&
      !(y.coolant > 0 && faultIn(t, 'radiator', 'leak') > 0) &&
      // (Nor does a leaking sump stop weeping.)
      !(y.oilLevel > 0 && faultIn(t, 'engine', 'leak') > 0) &&
      // (Nor does a perished tyre stop leaking.)
      !t.wheels.some((w, k) => w.pressure > 0 && faultIn(t, `wheel${k}`, 'perished') > 0) &&
      y.temp < specOf(t).cooling.ambient + 3 &&
      len3(t.vel[0], t.vel[1], t.vel[2]) < 0.05 &&
      len3(t.angVel[0], t.angVel[1], t.angVel[2]) < 0.05
    );
  }

  private apply(i: Intent): void {
    // (A backpack tool asked for by its kind is the asking player's own: sim/items.ts `ownTool`.
    // Not when they mean that very one: in their hand already, or lying where it was put down.)
    if (i.ref && (BACKPACK as readonly string[]).includes(i.ref)) {
      const named = this.state.items[i.ref];
      if (!named || !((named.place === 'held' && named.holder === i.playerId) || named.place === 'ground')) i = { ...i, ref: ownTool(this.state, i.playerId, i.ref as ItemKind) };
    }
    // The shop and the barn's shelves (sim/shop.ts): no truck needed.
    switch (i.control) {
      // ---- a field generator (sim/generator.ts): no truck needed ----
      case 'genPull': // ref: the generator; value: how fast its cord is pulled (m/s; 0 let go)
        if (i.ref) genPull(this.state, i.ref, i.playerId, i.value);
        return;
      case 'genDecomp': // ref: the generator; value 1: the decompression lever set
        if (i.ref && genDecomp(this.state, i.ref, i.value > 0.5)) this.emit('lever', 0.5);
        return;
      case 'genStart': // ref: the small generator: its one button pressed (starts it standing, stops it turning)
        if (i.ref && genStart(this.state, i.ref)) this.emit('lever', 0.4);
        return;
      case 'genStop': // ref: the generator; value 1: the stop lever at stop
        if (i.ref && genStop(this.state, i.ref, i.value > 0.5)) this.emit('lever', 0.5);
        return;
      case 'genPlug': { // ref: `generator|tool`: the tool's lead into a socket (value 1) or out (0) (GE2)
        const [gen, tool] = (i.ref ?? '').split('|');
        if (genPlug(this.state, gen, tool, i.playerId, i.value > 0.5)) this.emit('lever', 0.4);
        return;
      }
      case 'genBreaker': // ref: the generator: its breaker's button pushed back in (GE2)
        if (i.ref && genBreaker(this.state, i.ref)) this.emit('lever', 0.6);
        return;
      // ---- the jet suit (sim/jetSuit.ts, docs/JET_SUIT_PLAN.md): no truck needed ----
      case 'suitWear': // ref: the suit; value 1: put on (one lying on the ground, or in your hands), 0: taken off and set down at args x, z, yaw
        if (i.ref && (i.value > 0.5 ? wearSuit(this.state, i.ref, i.playerId) : takeOffSuit(this.state, i.ref, i.playerId, i.args?.[0] ?? NaN, i.args?.[1] ?? NaN, i.args?.[2] ?? 0))) this.emit('lever', 0.5);
        return;
      case 'suitBurn': // ref: the suit you wear; value: litres its turbines have burnt since last sent
        if (i.ref) burnSuit(this.state, i.ref, i.playerId, i.value);
        return;
      case 'suitPour': { // ref: `suit|can`; value: litres this tick
        const [suit, can] = (i.ref ?? '').split('|');
        pourSuit(this.state, suit, can, i.playerId, i.value);
        return;
      }
      case 'genPour': { // ref: `generator|can`; value: litres this tick
        const [gen, can] = (i.ref ?? '').split('|');
        genPour(this.state, gen, can, i.playerId, i.value);
        return;
      }
      case 'buy': { // ref: the kind; args: [colour, condition 0 restored | 1 rough | 2 wreck, kit 1 | 0]
        const [colour, cond, kit] = i.args ?? [];
        if (buyTruck(this.state, i.ref ?? '', colour ?? 0, CONDITIONS[Math.max(0, Math.min(2, Math.floor(cond ?? 0)))], (kit ?? 1) > 0.5)) this.emit('lever', 0.7);
        return;
      }
      case 'fieldGate': // ref: a field gate (W5; Region.fieldGates); value: 1 open, 0 shut
        if (i.ref && (REGION.fieldGates ?? []).some((g) => g.id === i.ref)) {
          (this.state.gates ??= {})[i.ref] = i.value > 0.5;
          this.emit('lever', 0.8);
        }
        return;
      case 'tag': // the laser pointer: args [x, y, z], a place tagged (or one of yours there untagged): sim/tags.ts
        if (i.args && i.args.length >= 3) {
          tag(this.state, i.playerId, [i.args[0], i.args[1], i.args[2]]);
          this.emit('tick', 0.6);
        }
        return;
      // The plan board (sim/planBoard.ts; docs/PLAN_BOARD_PLAN.md). ref: the board, but for planLay.
      case 'planLay': { // ref: the truck it lies on ('' the ground); args [x, y, z, qx, qy, qz, qw]; value 2: your map rolled out as a table
        const a = i.args ?? [];
        if (a.length >= 7 && layPlan(this.state, i.playerId, i.ref || null, [a[0], a[1], a[2]], [a[3], a[4], a[5], a[6]], i.value === 2)) this.emit('tick', 0.5);
        return;
      }
      case 'photo': // a drone's photo, kept in the game only: args [x, y, z, qx, qy, qz, qw, fov] (sim/photos.ts)
        if (i.args && i.args.length >= 8 && addPhoto(this.state, i.playerId, [i.args[0], i.args[1], i.args[2]], [i.args[3], i.args[4], i.args[5], i.args[6]], i.args[7])) this.emit('tick', 0.3);
        return;
      case 'planShot': // a drone's photo straight down: args [x, z, span] (world m)
        if (i.args && i.args.length >= 3) shotPlan(this.state, i.playerId, i.args[0], i.args[1], i.args[2]);
        return;
      case 'planRoll':
        if (i.ref && rollPlan(this.state, i.ref, i.playerId)) this.emit('tick', 0.5);
        return;
      case 'planDraw': // value: the pen; args [the drawer's line number, x, z, x, z, ...] (world m)
        if (i.ref && i.args && i.args.length >= 3) drawPlan(this.state, i.ref, i.playerId, i.args[0], i.value, i.args.slice(1));
        return;
      case 'planLine': // value: the pen; args [the drawer's line number, x1, z1, x2, z2]: a straight line in place of that one
        if (i.ref && i.args && i.args.length >= 5) straightPlan(this.state, i.ref, i.playerId, i.args[0], i.value, [i.args[1], i.args[2]], [i.args[3], i.args[4]]);
        return;
      case 'planUndo':
        if (i.ref) undoPlan(this.state, i.ref, i.playerId);
        return;
      case 'planClear':
        if (i.ref && clearPlan(this.state, i.ref)) this.emit('tick', 0.4);
        return;
      case 'listen': // the radio (sim/rumours.ts): the next tip about a wreck, if the player is at a radio
        if (listen(this.state, i.playerId)) this.emit('tick', 0.5);
        return;
      case 'report': // ref: a truck in trouble; value: the class of job the team judges her (1..4; 0 takes it back): sim/severity.ts
        if (i.ref && report(this.state, i.ref, Math.round(i.value))) this.emit('tick', 0.6);
        return;
      case 'sell': // ref: one of your trucks, sent away from the board (sim/shop.ts sellTruck)
        if (i.ref && sellTruck(this.state, i.ref)) {
          this.still.delete(i.ref);
          this.emit('lever', 0.7);
        }
        return;
      case 'sendBack': // ref: a truck the yard sent out, taken away again from the menu (sim/shop.ts sendBack)
        if (i.ref && sendBack(this.state, i.ref)) {
          this.still.delete(i.ref);
          this.emit('lever', 0.5);
        }
        return;
      case 'itemPack': // ref: a thing in your hand, into your own pack (sim/items.ts packItem)
        if (i.ref && packItem(this.state, i.ref, i.playerId)) this.emit('tick', 0.4);
        return;
      case 'itemTake': // (one out of your own pack needs no truck: the others are below)
        if (i.ref && this.state.items[i.ref]?.place === 'packed') {
          unpackItem(this.state, i.ref, i.playerId, i.value > 0.5 ? 1 : 0);
          return;
        }
        // (One lying on the ground needs none either: picked up, whatever truck is about.)
        if (i.ref && this.state.items[i.ref]?.place === 'ground') {
          const any = this.state.trucks[i.targetId] ?? Object.values(this.state.trucks)[0];
          const it = this.state.items[i.ref];
          if (any) takeItem(this.state, any, i.ref, i.playerId, i.value > 0.5 ? 1 : 0);
          else Object.assign(it, { place: 'held', holder: i.playerId, hand: i.value > 0.5 ? 1 : 0, on: null });
          return;
        }
        break;
      case 'paintColour': { // change set 271: the paint can in your hand (ref) touched to the colour card: value, the colour (CONFIG.restore.colours by number)
        const can = i.ref ? this.state.items[i.ref] : undefined;
        const n = Math.round(i.value);
        if (can?.kind === 'paint' && can.place === 'held' && can.holder === i.playerId && n >= 0 && n < CONFIG.restore.colours.length && can.colour !== n) {
          if (n) can.colour = n;
          else delete can.colour;
          this.emit('tink', 0.5);
        }
        return;
      }
      case 'itemLay': // ref: a thing in your hand; args: x, z, yaw: put down on the ground there (sim/items.ts layItem)
        if (i.ref && i.args && layItem(this.state, i.ref, i.playerId, i.args[0], i.args[1], i.args[2] ?? 0)) this.emit('clunk', 0.35);
        return;
      case 'kitNew': // ref: the kind of piece; value: the hand
        kitFromShelf(this.state, (i.ref ?? '') as KitKind, i.playerId, i.value);
        return;
      case 'kitShelf': // ref: the piece in your hand, back on the shelves
        if (i.ref) kitToShelf(this.state, i.ref, i.playerId);
        return;
      case 'itemNew': // ref: the kind of supply; value: the hand
        supplyFromShelf(this.state, (i.ref ?? '') as ItemKind, i.playerId, i.value);
        return;
      case 'itemShelf': // ref: the supply in your hand, back on the shelves
        if (i.ref) supplyToShelf(this.state, i.ref, i.playerId);
        return;
      case 'partOrder': // ref: `kind|place`; value 0 new, 1 reconditioned, 2 used (Mr. Hughes)
        if (i.ref) orderPart(this.state, i.ref.split('|')[0], i.ref.split('|')[1] ?? '', i.value > 1.5 ? 'used' : i.value > 0.5 ? 'recon' : 'new');
        return;
    }
    const t = this.state.trucks[i.targetId];
    if (!t) return;
    const v = i.value;
    const on = v > 0.5;
    switch (i.control) {
      case 'tarp': // the tarpaulin pulled off (it doesn't go back on)
        if (t.parts.tarp && !on) this.emit('lever', 0.5);
        t.parts.tarp = t.parts.tarp && on;
        break;
      case 'trailerBrake': // a trailer's own parking brake, on or off (a button on her headboard)
        if (specOf(t).trailer && v > 0.5) {
          t.handbrake = !t.handbrake;
          this.emit('lever');
        }
        break;
      case 'hitch': { // a trailer's drawbar, on or off a truck's rear hook (the target is the trailer)
        const TRL = specOf(t).trailer;
        if (!TRL) break;
        if (t.hitch) {
          const tug = this.state.trucks[t.hitch];
          if (tug) tug.towing = null;
          t.hitch = null;
          delete t.hitchLen;
          // (And will not couple herself again until the truck has drawn clear.)
          t.unhitched = true;
          // (Let go, she stands on her own parking brake.)
          t.handbrake = true;
          this.emit('clunk');
          break;
        }
        // The nearest truck whose rear hook the bar's eye reaches: within `reach` of a bar's length from her turntable.
        const pivot = designToWorld(t, TRL.pivot);
        let best: TruckState | null = null;
        let bestD = TRL.reach;
        for (const o of Object.values(this.state.trucks)) {
          const hook = (specOf(o).towPoints as unknown as Record<string, number[]>).rear;
          if (o === t || specOf(o).trailer || o.towing || o.carried || !hook) continue;
          const p = designToWorld(o, hook);
          const d = Math.abs(len3(p[0] - pivot[0], p[1] - pivot[1], p[2] - pivot[2]) - TRL.bar);
          if (d < bestD) [best, bestD] = [o, d];
        }
        if (best) {
          delete t.unhitched;
          t.hitch = best.id;
          best.towing = t.id;
          t.handbrake = false;
          this.still.clear();
          this.emit('clunk');
        }
        break;
      }
      // (sim/seats.ts: no trailer, no seat under her tarpaulin or in a tipped cab; anyone not already seated somewhere.)
      case 'board':
        if (seatBoardable(t, 'driver') && !this.seatedAnywhere(i.playerId)) t.driver = i.playerId;
        break;
      case 'boardPassenger':
        // The other seat: anyone not already in a seat somewhere.
        if (seatBoardable(t, 'passenger') && !this.seatedAnywhere(i.playerId)) t.passenger = i.playerId;
        break;
      case 'callTruck': // ref: the kind; args: x, z, yaw (where the caller found room for her: app/yardRadio.ts)
        this.callTruck(i.ref ?? '', i.args);
        break;
      case 'recover':
        // (Her driver's to ask for, or anyone's if nobody is at her wheel.)
        if (!t.driver || t.driver === i.playerId) this.recover(t);
        break;
      case 'leave':
        if (t.passenger === i.playerId) t.passenger = null;
        if (t.driver === i.playerId) {
          t.driver = null;
          t.throttle = 0;
          t.brake = 0;
          t.starter = false;
        }
        // (Nobody left at the wheel: the horn is let go.)
        if (!t.driver && !t.passenger) t.horn = false;
        break;
      case 'steer':
        t.steer = clamp(v, -1, 1);
        // (A tracked vehicle has no wheel: the keys, a stick or a controller steer her by moving
        // her two levers, the one on the side to turn to pulled back by as much. Change set 220.)
        if (specOf(t).track) t.levers = [Math.max(0, -t.steer), Math.max(0, t.steer)];
        break;
      case 'leverL':
      case 'leverR': {
        // (Her steering levers, worked by hand: change set 220.)
        if (!specOf(t).track) break;
        const l: [number, number] = t.levers ? [...t.levers] : [0, 0];
        l[i.control === 'leverL' ? 0 : 1] = clamp(v, 0, 1);
        t.levers = l;
        t.steer = l[1] - l[0];
        break;
      }
      case 'throttle':
        t.throttle = clamp(v, 0, 1);
        break;
      case 'brake':
        t.brake = clamp(v, 0, 1);
        break;
      case 'handThrottle':
        t.handThrottle = clamp(v, 0, 1);
        break;
      case 'handbrake': {
        // (0 off, 1 right up; between, a car's handbrake a few clicks up: change set 285.)
        const pull = clamp(v, 0, 1);
        if (t.handbrake !== pull > 0) this.emit('lever');
        t.handbrake = pull > 0;
        if (pull > 0 && pull < 1) t.handPull = pull;
        else delete t.handPull;
        break;
      }
      case 'gear': {
        // (A jammed selector: the lever will not move; each try works it a little freer, more with oil on it.)
        const jammed = faultIn(t, 'gearbox', 'jammed');
        if (jammed > 0) {
          const J = specOf(t).running.jam;
          const left = Math.max(0, jammed - (faultIn(t, 'gearbox', 'oiled') > 0 ? J.oiled : J.dry));
          setFault(t, 'gearbox', 'jammed', left < 0.02 ? 0 : left);
          this.emit('lever', 0.2);
          break;
        }
        // (Her own box's gears: 4, 5 or 6 forward.)
        const g = clamp(Math.round(v), -1, specOf(t).gearbox.gears.length - 2);
        if (g !== t.gear) {
          t.gear = g;
          // A fresh gear is taken up from scratch.
          if (t.engine.running) {
            t.engine.clutch = 0;
            t.engine.locked = false;
          }
          this.emit('gear', g === 0 ? 0.4 : 1);
        }
        break;
      }
      case 'range': {
        // The transfer box has no synchromesh: it only goes across in neutral or at a standstill.
        const r = on ? 1 : 0;
        if (r !== t.range && (t.gear === 0 || Math.abs(t.speed) < 0.6)) {
          t.range = r;
          if (t.engine.running && t.gear !== 0) {
            t.engine.clutch = 0;
            t.engine.locked = false;
          }
          this.emit('lever');
        }
        break;
      }
      case 'fourWD':
        if (t.fourWD !== on) this.emit('lever');
        t.fourWD = on;
        break;
      case 'diffLock':
        if (t.diffLock !== on) this.emit('lever');
        t.diffLock = on;
        break;
      case 'master':
        t.master = on;
        break;
      case 'lights':
        if (t.lights !== on) this.emit('click', 0.4);
        t.lights = on;
        break;
      case 'workLights': // the WORK switch (only a truck that has work lights: CONFIG.truck.workLights)
        if (!specOf(t).workLights) break;
        // (Not with the part they stand on off her: change set 269.)
        if (on && lampMounts(t.spec).some((id) => isGone(t, id))) break;
        if (!!t.workLights !== on) this.emit('click', 0.4);
        t.workLights = on;
        break;
      case 'horn': // value 1 pressed, 0 let go: the horn push (sim/systems.ts hornShare: what it sounds like)
        t.horn = on;
        break;
      case 'starter':
        t.starter = on;
        break;
      case 'stop':
        t.stop = on;
        break;
      // ---- tools and supplies (sim/items.ts) ----
      case 'itemTake': // ref: the item; value: the hand (0 left, 1 right)
        if (i.ref) takeItem(this.state, t, i.ref, i.playerId, v > 0.5 ? 1 : 0);
        break;
      case 'itemStow': // ref: a supply in your hand (off the shelves, or a truck's), onto this truck's load floor: she carries it
        if (i.ref && stowSupply(this.state, i.ref, i.playerId, t.id, i.args?.[0])) this.emit('lever', 0.4);
        break;
      case 'itemDrop': // ref: the item; value 1: let go at its place on the truck
        if (i.ref) {
          const before = this.state.items[i.ref]?.place;
          dropItem(this.state, t, i.ref, i.playerId, on);
          if (this.state.items[i.ref]?.place === 'fitted' && before !== 'fitted') this.emit('lever', 0.9);
        }
        break;
      case 'pour': // ref: the can; value: litres this tick
        if (i.ref) pourItem(this.state, t, i.ref, i.playerId, v);
        break;
      // ---- the oil change (change set 233; sim/oilChange.ts) ----
      case 'sumpPlug': // her sump plug out (1) or in (0), with the spanner
        if (sumpPlug(t, on)) this.emit(on ? 'clink' : 'tink', 0.8, t.id);
        break;
      case 'oilFilter': // her oil filter unscrewed (1), or a new one (ref) screwed on (0)
        if (oilFilter(this.state, t, on, i.playerId, i.ref)) this.emit('take', 0.8, t.id);
        break;
      case 'panUnder': // ref: a drain pan, set down under her sump plug
        if (i.ref && putPanUnder(this.state, t, i.ref, i.playerId)) this.emit('take', 0.6, t.id);
        break;
      // ---- her caps and the locker's lid ----
      case 'locker':
      case 'fuelCap':
      case 'radCap':
      case 'oilCap':
        // (No cap to work on a radiator that has been taken out.)
        if (i.control === 'radCap' && isGone(t, 'radiator')) break;
        if (t.parts[i.control] !== on) this.emit('lever', 0.6);
        t.parts[i.control] = on;
        break;
      // ---- work on the engine's systems ----
      case 'boost': // a booster pack's leads on, or off
        t.systems.boost = on;
        break;
      case 'fitBatteries': // the charged pair from the workbench
        t.systems.health = 1;
        t.systems.charge = 1;
        break;
      case 'addFuel': // litres poured into the tank
        t.systems.tank = clamp(t.systems.tank + Math.max(0, v), 0, specOf(t).fuelSystem.capacity);
        break;
      case 'ether': // ref: the can of starting spray; value: seconds squirted into her air intake this tick
        if (i.ref) sprayEther(this.state, t, i.ref, i.playerId, v);
        break;
      case 'jackOn': // ref: the jack in your hand; value: the wheel whose axle end it goes under
        if (i.ref && placeJack(this.state, t, i.ref, i.playerId, v)) this.emit('tink', 0.5);
        break;
      case 'jack': { // args[0]: the wheel; value: seconds of work this tick, + pumped up, - let down
        if (workJack(t, Math.round(i.args?.[0] ?? -1), Math.abs(v), v > 0)) this.still.clear();
        break;
      }
      case 'trackSlack': { // a tracked vehicle's track tensioner, at the idler (args[0]: 0 her left, 1 her right; value 1 backed off, 0 done up): the spanner's
        const side = Math.round(i.args?.[0] ?? -1);
        if (!specOf(t).track || (side !== 0 && side !== 1)) break;
        const S = (t.slack ??= { on: [false, false], scrub: [0, 0] });
        if (S.on[side] !== v > 0.5) this.emit('clunk', 0.5);
        S.on[side] = v > 0.5;
        this.still.clear();
        break;
      }
      case 'wheelOil': { // penetrating oil on a seized road wheel's hub (args[0]: the side)
        const slot = Math.round(i.args?.[0] ?? 0) ? 'trackR' : 'trackL';
        const seized = faultIn(t, slot, 'seized');
        if (seized > 0) setFault(t, slot, 'seized', Math.max(0, seized - (specOf(t).track?.oilFrees ?? 1)));
        break;
      }
      case 'trackLink': { // ref: the spare link in your hand; args[0]: the side whose parted track it joins
        const slot = Math.round(i.args?.[0] ?? 0) ? 'trackR' : 'trackL';
        const link = this.state.items[i.ref ?? ''];
        if (!link || link.kind !== 'link' || link.place !== 'held' || link.holder !== i.playerId || (link.amount ?? 0) < 1 || faultIn(t, slot, 'broken') <= 0) break;
        link.amount = (link.amount ?? 1) - 1;
        // (Joined, it still lies off her: a thrown track.)
        setFault(t, slot, 'broken', 0);
        setFault(t, slot, 'thrown', 1);
        this.emit('clunk');
        break;
      }
      case 'selectorOil': // penetrating oil on the gear selector (under her: the gearbox's top)
        if (faultIn(t, 'gearbox', 'jammed') > 0) setFault(t, 'gearbox', 'oiled', 1);
        break;
      case 'cleanPoints': // a petrol engine's distributor points cleaned with the screwdriver (value: seconds of work this tick)
        cleanPoints(this.state, t, i.playerId, v);
        break;
      case 'gaugeOn': // ref: the compression gauge (or the spark tester); value: the cylinder it is screwed into (clipped on)
        if (i.ref && fitGauge(this.state, t, i.ref, i.playerId, v)) this.emit('tink', 0.6);
        break;
      case 'drainTap': // the drain tap under the fuel filter's glass bowl, opened (1) or shut (0) by hand
        if (!!t.parts.drain !== on) this.emit('lever', 0.3);
        t.parts.drain = on;
        break;
      case 'handbrakeAdjust': // a turn of the spanner on the handbrake's adjuster (change set 229): takes up `brakes.adjust` of its slack
        {
          const slack = faultIn(t, 'axleRear', 'slack');
          if (slack > 0) setFault(t, 'axleRear', 'slack', Math.max(0, slack - specOf(t).brakes.adjust));
          this.emit('lever', 0.5);
        }
        break;
      case 'bleed': // the filter's bleed screw opened, or shut
        if (t.systems.bleedOpen !== on) this.emit('lever', 0.4);
        t.systems.bleedOpen = on;
        break;
      case 'crack': // a diesel's injectors cracked open with the spanner, or done up again (W2: to blow water out of a drowned engine). Bonnet open.
        if (isPetrol(specOf(t)) || !(t.bonnet[0] || t.bonnet[1])) break;
        {
          // args[0]: one injector's nut (its cylinder), undone (1) or done up (0); none: all of them.
          const n = specOf(t).engine.cylinders;
          const all = (1 << n) - 1;
          const was = t.systems.crackedNuts ?? (t.systems.cracked ? all : 0);
          const c = i.args?.[0];
          const now = c === undefined ? (on ? all : 0) : c >= 0 && c < n ? (on ? was | (1 << c) : was & ~(1 << c)) : was;
          if (now !== was) this.emit('lever', 0.4);
          t.systems.crackedNuts = now;
          t.systems.cracked = now !== 0;
        }
        break;
      case 'prime': { // a stroke of the lift pump's hand primer (value: how much of a full stroke)
        primerStroke(specOf(t), t.systems, v);
        // (Heard once a stroke's worth has gone down: the diaphragm's thunk, and from an open bleed
        // screw what the model says came out: air, froth or fuel. Change set 232.)
        const went = (this.primeTravel.get(t.id) ?? 0) + Math.max(0, v);
        const stroke = went >= CONFIG.audio.layers.fuel.stroke;
        if (stroke) {
          this.emit('prime', 1, t.id);
          if (t.systems.bleedOpen) this.emit('spit', Math.max(0.01, t.systems.bleedFlow), t.id);
        }
        this.primeTravel.set(t.id, stroke ? 0 : went);
        break;
      }
      case 'inflate': { // the foot pump on a tyre (args: which wheel; value: pressure gained), by whoever holds the pump
        const w = t.wheels[Math.round(i.args?.[0] ?? -1)];
        const pump = this.state.items[ownTool(this.state, i.playerId, 'pump')];
        // (No tyre on the wheel, or a broken wheel: nothing to pump up.)
        const wheel = Math.round(i.args?.[0] ?? -1);
        const holds = faultIn(t, `wheel${wheel}`, 'noTyre') < 0.5 && faultIn(t, `wheel${wheel}`, 'broken') < 0.5 && !t.gone.includes(`wheel${wheel}`);
        if (w && holds && pump?.place === 'held' && pump.holder === i.playerId) w.pressure = clamp(w.pressure + Math.max(0, v), 0, 1);
        break;
      }
      case 'stopOil': // penetrating oil on the pump's stop lever
        t.systems.stopOiled = true;
        break;
      case 'oilHinge': // penetrating oil on a hinge (ref: which, sim/hinges.ts); paid for, if it was dry
        t.hinges ??= hingesAtStart(t);
        oilPay(this.state, t, i.ref ?? '');
        oilHinge(t, i.ref ?? '');
        break;
      case 'stopWork': { // the stop lever worked by hand (value: how much of a full push or pull)
        const seized = t.systems.stopSeized;
        workStopLever(specOf(t), t.systems, v);
        // (Rusted, it squeals as it is worked, less as it frees; and gives with a clunk. Change set 232.)
        if (seized) {
          const went = (this.stopTravel.get(t.id) ?? 0) + Math.abs(v);
          const creak = went >= CONFIG.audio.layers.fuel.creak;
          if (creak) this.emit('squeal', 0.25 + 0.6 * (1 - t.systems.stopFree), t.id);
          this.stopTravel.set(t.id, creak ? 0 : went);
          if (!t.systems.stopSeized) this.emit('lever', 0.6, t.id);
        }
        break;
      }
      case 'addCoolant': // water poured into the radiator (value: fraction of a full radiator)
        t.systems.coolant = clamp(t.systems.coolant + Math.max(0, v), 0, 1);
        break;
      case 'addOil':
        t.systems.oilLevel = clamp(t.systems.oilLevel + Math.max(0, v), 0, 1.1);
        break;
      case 'winch':
        t.winchLever = Math.sign(Math.round(v));
        break;
      case 'ctis':
        // (Only a truck with the system; it stays where it is put.)
        if (specOf(t).ctis) {
          if (t.ctis !== Math.sign(Math.round(v))) this.emit('lever');
          t.ctis = Math.sign(Math.round(v));
        }
        break;
      case 'gate': // her tailgate let down or put up (the Ranger's; not if it is off her)
        if (isGone(t, 'tailgate')) break;
        if (!!t.gate !== on) this.emit('lever', 0.7);
        t.gate = on;
        break;
      case 'locker0':
      case 'locker1':
      case 'locker2':
      case 'locker3':
      case 'locker4':
      case 'locker5': {
        // One of her lockers' doors, opened or shut (CONFIG lockers).
        const k = Number(i.control.slice(6));
        if (k >= (specOf(t).lockers?.length ?? 0)) break;
        // (Not one whose body is off her: change set 300.)
        if (!lockerOn(t, k)) break;
        t.lockers ??= [];
        if (!!t.lockers[k] !== on) this.emit('lever', 0.5);
        t.lockers[k] = on;
        break;
      }
      case 'doorLeft':
      case 'doorRight': {
        const side = i.control === 'doorLeft' ? 0 : 1;
        if (isGone(t, side ? 'doorR' : 'doorL')) break; // (no door to shut)
        if (t.doors[side] !== on) this.emit('lever', 0.6);
        t.doors[side] = on;
        break;
      }
      case 'bonnetLeft':
      case 'bonnetRight': {
        const side = i.control === 'bonnetLeft' ? 0 : 1;
        if (specOf(t).cabTilt) break; // (she has no bonnet: her cab tips)
        if (isGone(t, side ? 'bonnetR' : 'bonnetL')) break; // (no panel to shut)
        if (t.bonnet[side] !== on) this.emit('lever', 0.7);
        t.bonnet[side] = on;
        // (Shut, its half of the top comes down with it.)
        if (!on && t.bonnetUp) t.bonnetUp[side] = false;
        break;
      }
      case 'bonnetFoldLeft':
      case 'bonnetFoldRight': {
        // A two-hinged bonnet (CONFIG.truck.bonnetFold): with its side panel open, that half of
        // the top folds up about the centre hinge, the panel on it, laying the engine open from
        // above (owner, 21 Nov 2026). Not with the top off her, nor with the panel shut.
        const side = i.control === 'bonnetFoldLeft' ? 0 : 1;
        if (!specOf(t).bonnetFold || specOf(t).cabTilt || isGone(t, 'bonnetTop')) break;
        if (on && !t.bonnet[side]) break;
        t.bonnetUp ??= [false, false];
        if (t.bonnetUp[side] !== on) this.emit('lever', 0.8);
        t.bonnetUp[side] = on;
        break;
      }
      // ---- parts off the trucks (sim/parts.ts, renovation step R2) ----
      case 'partOff': // ref: the place on her; value: the hand (0 left, 1 right)
        if (i.ref && takeOff(this.state, t.id, i.ref, i.playerId, v)) {
          this.emit('lever', 0.6);
          // (She is that much lighter: wake her if she sleeps.)
          this.still.clear();
        }
        break;
      case 'partTake': // ref: a part lying on the ground; value: the hand
        if (i.ref) takePart(this.state, i.ref, i.playerId, v);
        break;
      case 'partLay': // ref: the part; args: x, z, yaw
        if (i.ref && i.args) layPart(this.state, i.ref, i.playerId, i.args[0], i.args[1], i.args[2] ?? 0);
        break;
      case 'partStand': // ref: the part in your hands; value: which work stand (sim/stands.ts): clamped on it
        if (i.ref && mountPart(this.state, i.ref, i.playerId, `stand-${Math.round(v)}`)) this.emit('clunk', 0.5);
        break;
      case 'standTurn': // ref: a part on a work stand; args: its turn round its upright and its tip about the spindle (rad)
        if (i.ref && i.args && i.args.length >= 2) turnPart(this.state, i.ref, i.args[0], i.args[1]);
        break;
      case 'bolt': // ref: the place on her; value: which bolt; args[0]: 1 turned out, 0 turned in (by whoever holds the tool for it)
        if (i.ref && turnBolt(this.state, t.id, i.ref, Math.round(v), (i.args?.[0] ?? 1) > 0.5, i.playerId)) this.emit('lever', 0.3);
        break;
      case 'partNew': // ref: `kind|place`, a new part off the parts yard's stock; value: the hand
        if (i.ref) newPart(this.state, i.ref.split('|')[0], i.ref.split('|')[1] ?? '', i.playerId, v);
        break;
      case 'partReturn': // ref: a new part, back on the yard's stock
        if (i.ref) returnPart(this.state, i.ref, i.playerId);
        break;
      case 'partStow': { // ref: the part; onto this truck's load floor; args: x, z, yaw in her design frame (it goes where it fits nearest that: sim/cargo.ts)
        const o = i.ref && i.args ? this.state.parts[i.ref] : null;
        const at = o && i.args ? roomFor(this.state, o, t.id, i.args[0], i.args[1], i.args[2] ?? 0) : null;
        if (o && at && stowPart(this.state, o.id, i.playerId, t.id, at.x, at.z, at.yaw, at.lift)) {
          this.emit('lever', 0.4);
          this.still.clear();
        }
        break;
      }
      case 'partFit': // ref: the part; onto this truck, at its place
        if (i.ref && fitPart(this.state, i.ref, i.playerId, t.id)) {
          this.emit('lever', 0.8);
          this.still.clear();
        }
        break;
      // ---- the recovery kit (sim/kit.ts) ----
      case 'kitTake': // ref: the piece; value: the hand (0 left, 1 right)
        if (i.ref) takeKit(this.state, i.ref, i.playerId, v, i.args?.[0] ?? 0);
        break;
      case 'kitLay': // ref: the piece; args: x, z, yaw
        if (i.ref && i.args) {
          layKit(this.state, i.ref, i.playerId, i.args[0], i.args[1], i.args[2] ?? 0);
          // (A plank put under a sleeping truck's wheel: she must feel it.)
          this.still.clear();
        }
        break;
      case 'kitPackUp': // every piece of kit near this truck doing no work, home on her (K2 pack up)
        if (packUpKit(this.state, t.id, i.playerId) > 0) this.emit('lever', 0.6);
        break;
      case 'kitStow': // ref: the piece; onto this truck
        if (i.ref) stowKit(this.state, i.ref, i.playerId, t.id);
        break;
      case 'kitLash': { // ref: `piece|truck-2/lash3`: a wheel strap over a wheel of a truck on a deck
        const [piece, point] = (i.ref ?? '').split('|');
        if (lashOn(this.state, piece, i.playerId, point)) this.emit('lever', 0.8);
        break;
      }
      case 'kitRig': { // ref: `piece|anchor`: the strap round a tree or a post
        const [piece, anchor] = (i.ref ?? '').split('|');
        if (rigStrap(this.state, piece, i.playerId, anchor)) this.emit('lever', 0.8);
        break;
      }
      case 'ropeEnd': { // ref: `piece|tow hook`: an end of the kinetic rope onto a truck's tow hook
        const [piece, hook] = (i.ref ?? '').split('|');
        if (hookRope(this.state, piece, i.playerId, hook)) {
          this.emit('hookOn', 0.7);
          this.still.clear();
        }
        break;
      }
      case 'pullerSling': { // ref: `piece|anchor`: the hand winch in your hand slung round a tree or a post
        const [piece, anchor] = (i.ref ?? '').split('|');
        if (slingPuller(this.state, piece, i.playerId, anchor)) this.emit('lever', 0.6);
        break;
      }
      case 'pullerHook': { // ref: `piece|tow point`: the slung hand winch's hook onto a truck's tow point
        const [piece, hook] = (i.ref ?? '').split('|');
        if (hookPuller(this.state, piece, i.playerId, hook)) {
          this.emit('hookOn', 0.6);
          this.still.clear();
        }
        break;
      }
      case 'bagLay': // ref: the lifting bag in your hand; args: x, z, yaw: laid flat there, its hose kept in hand
        if (i.ref && i.args) {
          layBag(this.state, i.ref, i.playerId, i.args[0], i.args[1], i.args[2] ?? 0);
          this.still.clear();
        }
        break;
      case 'bagHose': // ref: `bag|truck`: its hose onto that truck's tailpipe
        {
          const [piece, truck] = (i.ref ?? '').split('|');
          if (hoseOn(this.state, piece, i.playerId, truck)) {
            this.emit('hookOn', 0.4);
            this.still.clear();
          }
        }
        break;
      case 'haul': { // ref: a rigged hand winch; value: 1 a swing of the lever that draws in, -1 of the one that lets out
        const r = i.ref ? haulPuller(this.state, i.ref, v) : null;
        if (r) {
          if (r === 'snap') this.emit('crack');
          else this.emit('ratchet', 1);
          this.still.clear();
        }
        break;
      }
      case 'reeve': { // ref: a rigged strap: the cable of the hook in your hand through its block (or out of it again)
        const w = t.winch;
        const at = blockAt(this.state.kit[i.ref ?? '']);
        if (w.hook !== 'held' || w.holder !== i.playerId || !w.hookPos || !at) break;
        if (w.via?.strap === i.ref) w.via = null;
        else if (len3(at[0] - w.hookPos[0], at[1] - w.hookPos[1], at[2] - w.hookPos[2]) < CONFIG.kit.strap.reeveReach) w.via = { strap: i.ref!, at, load: 0 };
        else break;
        this.emit('hookOn', 0.6);
        break;
      }
      case 'shovel': // ref: the shovel; args: x, z of the stroke (out of the ground if the blade is empty, onto it if full)
        if (i.ref && i.args && shovelStroke(this.state, this.dig, i.ref, i.playerId, i.args[0], i.args[1])) {
          this.emit('dig');
          this.still.clear();
        }
        break;
      case 'bonnetLid': // a one-piece bonnet (the scout's): both sides open and shut together
        if (t.bonnet[0] !== on) this.emit('lever', 0.7);
        t.bonnet = [on, on];
        break;
      case 'cabTilt': {
        // A cab-over's cab tipped forward off her engine, or let back down: a press changes it. Not with anyone in it.
        if (!specOf(t).cabTilt || !on || t.driver || t.passenger) break;
        // (Each press turns it the other way, so a second press while it is still moving, a joined
        // player's sent again because the first had not come back yet, would send it straight back:
        // the pump has it until it has gone all the way. docs/MP_BUGS_PLAN.md M3.)
        const tilt = specOf(t).cabTilt!;
        if (t.cabMoved !== undefined && this.state.time - t.cabMoved < tilt.deg / tilt.rate) break;
        t.cabMoved = this.state.time;
        const up = !t.bonnet[0];
        t.bonnet = [up, up];
        this.emit('lever', 1);
        break;
      }
      // ---- a wrecker's crane: each is a button held (1) and let go (0) ----
      case 'jibLeft':
      case 'jibRight':
        if (t.jib) t.jib.turn = on ? (i.control === 'jibRight' ? 1 : -1) : 0;
        break;
      case 'jibUp':
      case 'jibDown':
        if (t.jib) t.jib.raise = on ? (i.control === 'jibUp' ? 1 : -1) : 0;
        break;
      case 'legsOut':
      case 'legsIn':
        if (t.jib) t.jib.brace = on ? (i.control === 'legsOut' ? 1 : -1) : 0;
        break;
      case 'hoistIn':
      case 'hoistOut':
        t.winchLever = on ? (i.control === 'hoistIn' ? 1 : -1) : 0;
        break;
      case 'cranePush': // a workshop crane's handle: args, where the hand wants it (world x, z); value below 0 lets go (sim/workCrane.ts)
        if (v < 0 || !i.args) pushCrane(this.state, t, i.playerId, NaN, NaN);
        else if (pushCrane(this.state, t, i.playerId, i.args[0], i.args[1])) this.still.set(t.id, 0);
        break;
      case 'ramps': {
        // A transporter's ramps, let down or folded up (not while a truck is on them).
        if (!specOf(t).deck || t.ramps === on) break;
        if (!on && Object.values(this.state.trucks).some((o) => (o.carried?.by === t.id && !homeOnDeck(t, o)) || (!o.carried && deckBearing.get(o.id)?.lorry === t.id))) break;
        t.ramps = on;
        this.emit('lever', 1);
        break;
      }
      case 'hookTake':
        this.takeHook(t, i.playerId, i.args);
        break;
      case 'hookAt':
        if (t.winch.hook === 'held' && t.winch.holder === i.playerId && i.args) this.carryHook(t, [i.args[0], i.args[1], i.args[2]]);
        break;
      case 'hookAttach':
        this.attachHook(t, i.playerId, i.ref ?? null);
        break;
      case 'hookDrop':
        this.dropHook(t, i.playerId);
        break;
      case 'restore': { // run 3: the wire brush, primer or paint in your hand held to a part: ref `part:<id>` (a loose one) or none (a place of this truck's); args: the point on it (her design frame); value: seconds
        const tool = toolOf(this.state, i.playerId);
        if (!tool || !i.args || i.args.length < 3) break;
        const at: Vec3 = [i.args[0], i.args[1], i.args[2]];
        if (i.ref?.startsWith('part:')) {
          const o = this.state.parts[i.ref.slice(5)];
          const where = o ? this.partWhere(o) : null;
          // (Heard as the tools' own sound now, where the work is: audio/toolAudio.ts, change set 271.)
          if (o && where) workAt(this.state, { part: o }, tool, at, Math.min(v, 0.1), where);
        } else {
          const place = placeAt(t, at);
          if (place) workAt(this.state, { truck: t, place }, tool, at, Math.min(v, 0.1), designToWorld(t, at));
        }
        break;
      }
      case 'wash': // run 3, S3: the part in your hand (ref) held in the parts washer; args: where your hand holds it (world); value: seconds
        if (i.ref && i.args && i.args.length >= 3 && wash(this.state, i.playerId, i.ref, [i.args[0], i.args[1], i.args[2]], v) && Math.random() < 0.1) this.emit('squirt', 0.4);
        break;
      case 'rebuild': { // run 3, S3: the rebuild kit in your hand worked on a part (ref) lying in the workshop; value: seconds
        if (!i.ref) break;
        const r = rebuild(this.state, i.playerId, i.ref, v);
        if (r === 'done') this.emit('tink', 1);
        else if (r === 'working' && Math.random() < 0.08) this.emit('clink', 0.5);
        break;
      }
      case 'guide': // a hand on this crane's hung load (run 2, P7): args, where the hand pushes it toward (world)
        if (i.args && i.args.length >= 3) guideLoad(t, [i.args[0], i.args[1], i.args[2]]);
        break;
    }
  }

  // ---- the winch hook in a player's hands ----

  private takeHook(t: TruckState, playerId: EntityId, at?: number[]): void {
    const w = t.winch;
    // (A vehicle with no winch, a tank, has no hook.)
    if (w.hook === 'held' || specOf(t).noWinch) return;
    // (Off a crane's load only once it rests: a hanging one would drop. Run 2, P7.)
    if (w.load) {
      if (!unhook(this.state, t)) return;
      this.emit('hookOff');
    }
    // (Not off a truck part-way up her ramps: the cable is all that holds her there.)
    const on = w.hook === 'anchored' ? this.state.trucks[w.anchor?.split('/')[0] ?? ''] : null;
    if (on?.carried?.by === t.id && !homeOnDeck(t, on)) return;
    if (w.hook === 'anchored') this.emit('hookOff');
    w.hook = 'held';
    w.holder = playerId;
    w.anchor = null;
    w.tension = 0;
    if (at) w.hookPos = [at[0], at[1], at[2]];
    else if (!w.hookPos) w.hookPos = this.hookHome(t);
  }

  /** Where a loose part is in the world (run 3: for the workshop's rule): lying, carried on a truck, or in someone's hands. */
  private partWhere(o: LoosePart): Vec3 | null {
    if (o.where === 'lying') return [o.at[0], 0, o.at[1]];
    // (On a work stand: where the stand is.)
    const st = o.where === 'stand' ? standOf(o.on) : undefined;
    if (st) return [st.x, st.y, st.z];
    const t = o.on ? this.state.trucks[o.on] : null;
    if (t) return [t.pos[0], t.pos[1], t.pos[2]];
    const pose = this.state.players[o.holder ?? '']?.pose;
    return pose ? [pose.head[0], pose.head[1], pose.head[2]] : null;
  }

  /** Where the hook hangs when it's home (world). */
  hookHome(t: TruckState): Vec3 {
    return designToWorld(t, hookRestDesign(t));
  }

  private fairlead(t: TruckState): Vec3 {
    return designToWorld(t, fairleadDesign(t));
  }

  /** The length of the cable's run from her fairlead to `p`: straight, or by way of the snatch block it runs through. */
  private run(t: TruckState, p: readonly number[]): number {
    const f = this.fairlead(t);
    const v = t.winch.via?.at;
    return v ? len3(v[0] - f[0], v[1] - f[1], v[2] - f[2]) + len3(p[0] - v[0], p[1] - v[1], p[2] - v[2]) : len3(p[0] - f[0], p[1] - f[1], p[2] - f[2]);
  }

  private carryHook(t: TruckState, at: Vec3): void {
    const W = specOf(t).winch;
    const f = this.fairlead(t);
    const d = this.run(t, at);
    if (d > W.maxCable + 0.5) {
      // Out of cable: it is pulled from your hand and drops at the cable's end (out of any block it ran through).
      t.winch.via = null;
      const k = W.maxCable / len3(at[0] - f[0], at[1] - f[1], at[2] - f[2]);
      const x = f[0] + (at[0] - f[0]) * k;
      const z = f[2] + (at[2] - f[2]) * k;
      t.winch.hook = 'ground';
      t.winch.holder = null;
      t.winch.hookPos = [x, groundHeight(x, z) + 0.06, z];
      t.winch.cable = W.maxCable;
      this.emit('hookOff', 0.5);
      return;
    }
    t.winch.hookPos = at;
  }

  private attachHook(t: TruckState, playerId: EntityId, anchorId: string | null): void {
    const w = t.winch;
    const W = specOf(t).winch;
    if (w.hook !== 'held' || w.holder !== playerId || !w.hookPos) return;
    // (A part's lifting eye, lying or on a truck's floor: a crane's hook takes it as it lies. Run 2, P7.)
    if (anchorId?.startsWith('part:')) {
      if (hookPart(this.state, t, playerId, anchorId)) this.emit('hookOn');
      return;
    }
    // A post or a tree, or a tow point on another truck.
    const anchor = anchorById(anchorId);
    // (Through a snatch block the hook may come back to her own tow hook; and never onto the tree the block is on.)
    const tow = anchor ? null : towPointWorld(this.state.trucks, anchorId, w.via ? undefined : t.id);
    if (!anchor && !tow) return;
    if (w.via && anchor && this.state.kit[w.via.strap]?.anchor === anchor.id) return;
    const p = anchor ? anchorPoint(anchor) : tow!.at;
    if (len3(p[0] - w.hookPos[0], p[1] - w.hookPos[1], p[2] - w.hookPos[2]) > W.hookReach + 0.6) return;
    const d = this.run(t, p);
    if (d > W.maxCable) return;
    w.hook = 'anchored';
    w.anchor = anchorId;
    w.holder = null;
    w.hookPos = p;
    // The cable lies as it was carried: just long enough, with a little slack.
    w.cable = Math.min(W.maxCable, d + 0.15);
    this.emit('hookOn');
  }

  private dropHook(t: TruckState, playerId: EntityId): void {
    const w = t.winch;
    const W = specOf(t).winch;
    if (w.hook !== 'held' || w.holder !== playerId || !w.hookPos) return;
    w.holder = null;
    w.via = null;
    // A wrecker's, let go in the air under her jib's head: it hangs there on its cable.
    if (t.jib) {
      const head = this.fairlead(t);
      const C = specOf(t).crane!;
      const below = head[1] - w.hookPos[1];
      if (len2(head[0] - w.hookPos[0], head[2] - w.hookPos[2]) < CRANE_HANG && below > 0 && w.hookPos[1] > groundHeight(w.hookPos[0], w.hookPos[2]) + 0.3) {
        w.hook = 'home';
        w.hookPos = null;
        w.cable = Math.max(C.hookDrop, below);
        this.emit('hookOn', 0.5);
        return;
      }
    }
    const home = this.hookHome(t);
    if (!t.jib && len3(home[0] - w.hookPos[0], home[1] - w.hookPos[1], home[2] - w.hookPos[2]) < W.hookReach) {
      // Back on its rest on the bumper.
      w.hook = 'home';
      w.hookPos = null;
      w.cable = W.minCable;
      this.emit('hookOn', 0.5);
      return;
    }
    w.hook = 'ground';
    w.hookPos = [w.hookPos[0], groundHeight(w.hookPos[0], w.hookPos[2]) + 0.06, w.hookPos[2]];
  }
}

const NONE: { x: number; z: number; r: number }[] = [];

/** The bad numbers already told of on the console (each said once). */
const toldOf = new Set<string>();

/**
 * A truck whose state has a number in it that is not a number (NaN, or an infinity), from
 * whatever cause: every one of those set to 0, and her place and turn put back to where she was
 * before this tick, standing still. Without this one bad number stopped the game on every
 * machine (the owner's crashes in shared games, 19 Nov 2026); with it she stops for a moment, and
 * the console says what went bad, once, to find its cause by. True if she was mended.
 */
export function mendTruck(t: TruckState, was: { pos: Vec3; quat: TruckState['quat'] }): boolean {
  // (Looked over first without making anything, as it is every tick for every truck: change set 264.
  // Only when something is bad is she walked again, naming what.)
  if (allFinite(t)) return false;
  const bad: string[] = [];
  const walk = (o: Record<string, unknown> | unknown[], path: string): void => {
    for (const [k, v] of Object.entries(o)) {
      if (typeof v === 'number') {
        if (!Number.isFinite(v)) {
          bad.push(`${path}${k}`);
          (o as Record<string, unknown>)[k] = 0;
        }
      } else if (v && typeof v === 'object') walk(v as Record<string, unknown>, `${path}${k}.`);
    }
  };
  walk(t as unknown as Record<string, unknown>, '');
  if (!bad.length) return false;
  if (was.pos.every(Number.isFinite) && was.quat.every(Number.isFinite)) {
    t.pos = [...was.pos];
    t.quat = [...was.quat];
  } else t.quat = [0, 0, 0, 1];
  t.vel = [0, 0, 0];
  t.angVel = [0, 0, 0];
  const key = `${t.spec}:${bad.slice(0, 6).join()}`;
  if (!toldOf.has(key)) {
    toldOf.add(key);
    console.warn(`Dead Iron: ${t.id} (${t.spec}) had numbers that were not numbers, mended: ${bad.slice(0, 12).join(', ')}`);
  }
  return true;
}

/** Whether every number anywhere in `o` is a real number (no NaN, no infinity), making nothing as it looks. */
function allFinite(o: unknown): boolean {
  if (Array.isArray(o)) {
    for (let i = 0; i < o.length; i++) {
      const v: unknown = o[i];
      if (typeof v === 'number') {
        if (!Number.isFinite(v)) return false;
      } else if (v && typeof v === 'object' && !allFinite(v)) return false;
    }
    return true;
  }
  const r = o as Record<string, unknown>;
  for (const k in r) {
    const v = r[k];
    if (typeof v === 'number') {
      if (!Number.isFinite(v)) return false;
    } else if (v && typeof v === 'object' && !allFinite(v)) return false;
  }
  return true;
}

/** An intent whose value and arguments are all real numbers (a NaN or an infinity is dropped). */
export function wellFormed(i: Intent): boolean {
  if (typeof i.value !== 'number' || !Number.isFinite(i.value)) return false;
  return !i.args || i.args.every((a) => typeof a === 'number' && Number.isFinite(a));
}
/** A wrecker's hook let go within this (m, across) of under her jib's head hangs from it, at the height it was let go. */
const CRANE_HANG = 0.8;

/** A truck as three upright posts down her middle (front, cab, bed), for another truck to be stopped by. */
/** The trucks that carry a recovery kit: the players' own (not the wrecks out on the estate). */
function kitTrucks(trucks: Record<EntityId, TruckState>): TruckState[] {
  // (The players' own trucks, `truck-1`, `truck-2`...: never the wrecks. Not "those without a
  // decay record": since the start trucks came worn too (change set 62) that left every truck bare.)
  return Object.values(trucks)
    .filter((t) => carriesKit(t.id));
}

/** The shut field gates (W5; `Region.fieldGates`, `WorldState.gates`) as rows of posts along their bars, solid to a truck. */
function shutGates(s: WorldState): { x: number; z: number; r: number }[] {
  const out: { x: number; z: number; r: number }[] = [];
  for (const g of REGION.fieldGates ?? []) {
    if (s.gates?.[g.id]) continue;
    const cx = Math.cos(g.yaw);
    const cz = -Math.sin(g.yaw);
    for (let k = -2; k <= 2; k++) out.push({ x: g.x + cx * (g.width / 4) * k, z: g.z + cz * (g.width / 4) * k, r: 0.35 });
  }
  return out;
}

function truckAsPosts(t: TruckState): { x: number; z: number; r: number }[] {
  const B = specOf(t).body;
  return B.posts.map((z) => {
    const p = designToWorld(t, [0, 1, z]);
    return { x: p[0], z: p[2], r: B.postRadius };
  });
}

/** The trucks at the start: `truck-1` on the place's start, the others in a row to her right. */
function parkTrucks(conditions: Condition | Condition[], kinds: string[] = [], startDecay: number | null = null): Record<EntityId, TruckState> {
  const list = Array.isArray(conditions) ? conditions : [conditions];
  const s = REGION.start;
  const out: Record<EntityId, TruckState> = {};
  // (With a barn, the trucks you start with stand in its bays, nose out: sim/shop.ts.)
  const places = REGION.barn ? standingPlaces() : null;
  list.forEach((c, i) => {
    const d = i * CONFIG.net.spacing;
    const id = `truck-${i + 1}`;
    const at = places?.[i] ?? { x: s.x + Math.cos(s.yaw) * d, z: s.z - Math.sin(s.yaw) * d, yaw: s.yaw };
    // (Owner, 12 Nov 2026: the start trucks come worn too, each her own way, a different way each game.)
    const worn = startDecay === null ? undefined : dealDecay(startDecay + i * 7919, CONFIG.decay.ages.start as unknown as [number, number]);
    out[id] = newTruck(id, at.x, at.z, at.yaw, c, 0, worn, kinds[i] && SPECS[kinds[i]] ? kinds[i] : DEFAULT_SPEC);
    // (Her recovery kit hangs on her bed sides: a start truck keeps them, however worn.)
    out[id].gone = out[id].gone.filter((g) => !g.startsWith('bedSide'));
  });
  // And the one abandoned out on the place, if it has one (world/region.ts `lost`).
  // (Each wreck's decay is dealt from where she lies, so an estate's wrecks are the same every time it is made, and differ from each other.)
  const A = CONFIG.decay.ages;
  const dealt = (x: number, z: number, ages: readonly number[]) => dealDecay(Math.round(x * 31 + z * 17 + 1000003), ages as [number, number]);
  // (The one left longest is, on some estates, another kind of vehicle: by where she lies, like her decay.)
  if (REGION.lost) {
    const d = dealt(REGION.lost.x, REGION.lost.z, A.lost);
    const others = CONFIG.decay.wreckKinds.filter((k) => SPECS[k]);
    const kind = others.length && d.seed % 5 < CONFIG.decay.otherKinds ? others[d.seed % others.length] : DEFAULT_SPEC;
    out[LOST_ID] = newTruck(LOST_ID, REGION.lost.x, REGION.lost.z, REGION.lost.yaw, 'abandoned', 0, d, kind);
  }
  // And the other recovery jobs: one bogged, one on her side (`jobs`).
  for (const j of REGION.jobs) {
    if (j.kind === 'tank' || j.kind === 'depot' || j.kind === 'fell') continue;
    out[j.id] = newTruck(j.id, j.x, j.z, j.yaw, j.kind === 'rolled' ? 'rolled' : 'stuck', j.roll, dealt(j.x, j.z, j.kind === 'rolled' ? A.rolled : A.bogged));
  }
  // How bad each is (run 2, P6; sim/severity.ts): different classes of job, dealt from where
  // they all lie (so from the estate's seed), each her fault from where she lies.
  dealJobs([REGION.lost ? LOST_ID : null, ...REGION.jobs.filter((j) => j.kind !== 'depot' && j.kind !== 'fell').map((j) => j.id)].map((id) => (id ? out[id] : undefined)).filter((t): t is TruckState => !!t));
  // THE TANK (run 4, H2; `jobs` kind `tank`): a Torridon Thane left out on the hill. She will not
  // start as she stands (her stop lever seized, air in her fuel line), and one of her tracks has
  // something wrong with it, which of the three by where she lies. She is dealt apart from the
  // others' classes, after them, so they are as they were.
  for (const j of REGION.jobs) {
    if (j.kind !== 'tank' || !SPECS.thane) continue;
    const d = dealt(j.x, j.z, A.lost);
    const t = newTruck(j.id, j.x, j.z, j.yaw, 'abandoned', 0, d, 'thane');
    const pick = CONFIG.severity.tank[d.seed % CONFIG.severity.tank.length];
    if (pick) faultDef(pick)?.deal(t, () => (d.seed % 7) / 7);
    // (Where and what she was found as, for the scout's report: sim/severity.ts.)
    t.found = { x: t.pos[0], z: t.pos[2], cls: severityOf(t) };
    out[j.id] = t;
  }
  // THE WRECKS WITH A STORY (W5; world/generate.ts stage 7), dealt apart and after the others,
  // so they are as they were: one left standing at the old depot, as the one on the hill is
  // (stop lever seized, air in her fuel); and one that went into the river with the old bridge,
  // on her side, her engine drowned. Each then a class of job by where she lies.
  for (const j of REGION.jobs) {
    if (j.kind !== 'depot' && j.kind !== 'fell') continue;
    const d = dealt(j.x, j.z, j.kind === 'fell' ? A.rolled : A.lost);
    const t = newTruck(j.id, j.x, j.z, j.yaw, j.kind === 'fell' ? 'rolled' : 'abandoned', j.roll, d);
    if (j.kind === 'fell') faultDef('drownedEngine')?.deal(t, () => 1);
    // (A map may say which class of job she is: the long route's dead-end wreck, `cls`.)
    dealClass(t, (j.cls ?? 1 + (d.seed % 4)) as JobClass, d.seed * 7 + 3);
    out[j.id] = t;
  }
  // RUMOURED WRECKS (change set 275; sim/rumours.ts): on a real place, a few dealt from its pool of
  // sites by the game's own number (`startDecay`: a new one each game), so they lie somewhere new
  // every game. None in the tests' worlds made without that number. After the others, so they are as they were.
  if (REGION.rumours && startDecay !== null) {
    const W = CONFIG.rumours;
    for (const d of dealSites(startDecay)) {
      const r = d.r;
      const decay = dealDecay(Math.floor(r() * 1e9), (d.what === 'project' ? W.ages.project : W.ages.donor) as unknown as [number, number]);
      const rolled = d.what === 'donor' && r() < W.donorRolled;
      const t = newTruck(d.id, d.site.x, d.site.z, d.site.yaw, rolled ? 'rolled' : 'abandoned', rolled ? Math.PI / 2 : 0, decay, SPECS[d.kind] ? d.kind : DEFAULT_SPEC);
      t.wreck = d.what;
      t.wreckAt = d.site.setting;
      // A project is a job of the first or second class; a donor's engine has gone solid (a crane job, or her parts taken where she lies).
      if (d.what === 'project') dealClass(t, (1 + Math.floor(r() * 2)) as JobClass, Math.floor(r() * 1e9));
      else {
        faultDef('seizedEngine')?.deal(t, r);
        t.found = { x: t.pos[0], z: t.pos[2], cls: severityOf(t) };
      }
      out[d.id] = t;
    }
  }
  // THE BARN'S ENGINE CRANE (change set 243; CONFIG.barnCrane): workshop equipment, standing by the
  // work stands from the start, as they do; new, in workshop red. Last, so nothing above moves.
  const B = REGION.barn;
  if (B && SPECS.kelso) {
    const C = CONFIG.barnCrane;
    const [x, z] = toWorld(B, C.at[0], C.at[1]);
    // (Her legs are her +z: turned round from a bay's heading, they point out to the barn's open side, her handle to the shelves.)
    const t = newTruck(C.id, x, z, B.yaw + Math.PI, 'healthy', 0, undefined, 'kelso');
    t.paint = 'kelso:0';
    out[C.id] = t;
  }
  return out;
}
