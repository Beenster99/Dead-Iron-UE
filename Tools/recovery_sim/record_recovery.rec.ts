// Records recovery traces from Dead Iron's own TypeScript sim, for SimTest/Recovery to replay against
// the C++ port (Source/DeadIron/Sim/Recovery): the winch, hook and cable, towing another truck,
// righting one on her side, the strap and snatch block, the kinetic rope, planks and the shovel.
// Also writes the kit's tuning (Data/Sim/Recovery/kit.json) and the proving ground's anchors.
//
// Run from a checkout of Dead Iron at the pinned commit (see Tools/recovery_sim/README.md):
//   DEAD_IRON=/path/to/dead-iron DI_UE=/path/to/dead-iron-ue npx vitest run --config Tools/recovery_sim/vitest.config.ts
//
// Dead Iron's Simulation.step does much more than move trucks (players, items, sleep, damage...).
// The loop here is only its truck part, in its order: the ropes' pulls for the tick, each truck's
// four small steps in turn (stepTruck, with the planks and the other trucks), then the kit (planks
// settling and cracking, the strap's block). What a player does by hand (the hook taken, carried,
// put on; kit laid; a shovel stroke) is an "action" at a tick, done here exactly as Dead Iron's
// simulation.ts does it (its private hook methods are copied below), and the C++ test does the same.
import { test } from 'vitest';
import { mkdirSync, writeFileSync } from 'fs';

const DI = process.env.DEAD_IRON!;
const UE = process.env.DI_UE!;
const OUT_TRACES = `${UE}/SimTest/Recovery/data/traces`;
const OUT_DATA = `${UE}/SimTest/Recovery/data`;
const OUT_TUNING = `${UE}/Data/Sim/Recovery`;

const imp = (p: string) => import(/* @vite-ignore */ `${DI}/src/${p}`);

test('record', async () => {
  const { CONFIG } = await imp('config');
  const { specOf } = await imp('sim/specs');
  const { REGION, ANCHOR_HEIGHT } = await imp('world/region');
  const { anchorById, anchorPoint, groundHeight } = await imp('sim/terrain');
  const V = await imp('sim/vehicle');
  const { setSoftActive } = await imp('sim/softBody');
  const { setFault } = await imp('sim/catalogue');
  const { DigMap } = await imp('sim/dig');
  const K = await imp('sim/kit');
  const { hookRope, stepRopes } = await imp('sim/rope');
  const { useDecks } = await imp('sim/deck');
  const { len2, len3 } = await imp('core/math');

  // ---- tuning ----
  mkdirSync(OUT_TUNING, { recursive: true });
  mkdirSync(OUT_TRACES, { recursive: true });
  const KC = CONFIG.kit;
  const kit = {
    _comment: 'The recovery kit as the sim reads it: Dead Iron CONFIG.kit (plank, strap, rope, shovel, perTruck, loadout kit counts) and the anchors\' heights (world/region.ts ANCHOR_HEIGHT). Names are Dead Iron\'s.',
    plank: KC.plank, strap: KC.strap, rope: KC.rope, shovel: KC.shovel,
    perTruck: KC.perTruck,
    loadout: Object.fromEntries(Object.entries(KC.loadout as Record<string, { kit: Record<string, number> }>).map(([k, v]) => [k, v.kit])),
    anchorHeight: ANCHOR_HEIGHT,
    staticSink: CONFIG.truck.mud.staticSink,
  };
  writeFileSync(`${OUT_TUNING}/kit.json`, JSON.stringify(kit, null, 1) + '\n');
  writeFileSync(`${OUT_DATA}/proving_anchors.json`, JSON.stringify(REGION.anchors.map((a: { id: string; kind: string; x: number; z: number }) => ({ ...a, at: anchorPoint(a) }))) + '\n');

  const SUB = CONFIG.tick.substeps;
  const DT = 1 / CONFIG.tick.rate;
  const CONTROLS = ['steer', 'throttle', 'brake', 'handThrottle', 'handbrake', 'gear', 'range', 'fourWD', 'diffLock', 'master', 'starter', 'stop', 'winchLever'] as const;
  type T = ReturnType<typeof V.newTruck>;
  /** Dead Iron simulation.ts truckAsPosts (not exported there): another truck as three posts along her length. */
  const truckAsPosts = (t: T) => specOf(t).body.posts.map((z: number) => {
    const p = V.designToWorld(t, [0, 1, z]);
    return { x: p[0], z: p[2], r: specOf(t).body.postRadius };
  });
  type Act = { tick: number; act: string; truck?: string; ref?: string; anchor?: string; args?: number[] };

  const snapTruck = (t: T) => ({
    pos: t.pos, quat: t.quat, vel: t.vel, angVel: t.angVel, rpm: t.engine.rpm, running: t.engine.running,
    winch: { hook: t.winch.hook, cable: t.winch.cable, tension: t.winch.tension, slipping: t.winch.slipping, hookPos: t.winch.hookPos, anchor: t.winch.anchor, via: t.winch.via ? { strap: t.winch.via.strap, load: t.winch.via.load } : null },
    pulled: t.pulled ? t.pulled.f : null,
    snatch: t.snatch ? t.snatch.f : null,
    wheels: t.wheels.map((w: T['wheels'][number]) => ({ omega: w.omega, length: w.length, load: w.load, sink: w.sink })),
  });

  interface Scene {
    name: string; note: string; seconds: number; every?: number; dig?: boolean;
    trucks: { id: string; kind: string; x: number; z: number; yaw: number; roll?: number; lift?: number; setup?: { systems?: Record<string, number | boolean>; engine?: Record<string, number | boolean>; faults?: [string, string, number][] } }[];
    /** Each tick: set controls (by truck) and do actions. Returns false to stop. */
    drive: (w: World, tick: number, time: number) => boolean | void;
  }
  interface World {
    s: { trucks: Record<string, T>; kit: Record<string, ReturnType<typeof K.newKit>[string]>; time: number; players: Record<string, unknown> };
    set: (truck: string, c: (typeof CONTROLS)[number], v: number | boolean) => void;
    act: (a: Omit<Act, 'tick'>) => void;
  }

  function record(sc: Scene): void {
    const trucks: Record<string, T> = {};
    for (const d of sc.trucks) {
      const t = V.newTruck(d.id, d.x, d.z, d.yaw, 'healthy', 0, undefined, d.kind);
      if (d.roll) placeRolled(t, d.x, d.z, d.yaw, d.roll, d.lift ?? 0);
      Object.assign(t.systems, d.setup?.systems ?? {});
      Object.assign(t.engine, d.setup?.engine ?? {});
      for (const [slot, fault, amount] of d.setup?.faults ?? []) setFault(t, slot, fault, amount);
      setSoftActive(t, false);
      trucks[d.id] = t;
    }
    const s = { trucks, kit: K.newKit(sc.trucks.filter((d) => /^truck-\d+$/.test(d.id)).map((d) => ({ id: d.id, spec: d.kind }))), time: 0, players: {} };
    const map = sc.dig ? new DigMap() : null;
    const initial = JSON.parse(JSON.stringify(trucks));
    const initialKit = JSON.parse(JSON.stringify(s.kit));
    const controls: unknown[] = [];
    const actions: Act[] = [];
    const events: unknown[] = [];
    const samples: unknown[] = [];
    let tick = 0;
    const snap = () => samples.push({
      tick, trucks: Object.fromEntries(Object.entries(trucks).map(([id, t]) => [id, snapTruck(t)])),
      kit: Object.fromEntries(Object.entries(s.kit).filter(([, k]) => k.place !== 'stowed').map(([id, k]) => [id, { place: k.place, health: k.health, sink: k.sink, load: k.load, full: k.full }])),
    });
    snap();
    const w: World = {
      s,
      set: (truck, c, v) => {
        const t = trucks[truck] as unknown as Record<string, unknown>;
        if (t[c] === v) return;
        t[c] = v;
        controls.push({ tick, truck, control: c, value: v });
      },
      act: (a) => {
        actions.push({ tick, ...a });
        doAct(s, map, a);
      },
    };
    useDecks(trucks);
    const ticks = Math.round(sc.seconds / DT);
    const all = Object.values(trucks);
    for (; tick < ticks; ) {
      if (sc.drive(w, tick, tick * DT) === false) break;
      // Dead Iron Simulation.step's truck part, in its order.
      const planks = K.plankLines(s, map);
      stepRopes(s, DT, (kind: string) => events.push({ tick, kind }));
      for (const t of all) if (t.winch.via) t.winch.via.load = 0;
      for (const t of all) if (t.pulled && !all.some((o) => o.winch.hook === 'anchored' && o.winch.anchor?.startsWith(`${t.id}/`))) t.pulled = null;
      for (const t of all) {
        const others = all.length > 1 ? all.filter((o) => o !== t).flatMap(truckAsPosts) : [];
        for (let k = 0; k < SUB; k++) V.stepTruck(t, DT / SUB, (kind: string) => events.push({ tick, truck: t.id, kind }), others, map, trucks, planks);
      }
      K.stepKit(s, DT, (kind: string) => events.push({ tick, kind }));
      s.time += DT;
      tick++;
      if (tick % (sc.every ?? 6) === 0) snap();
    }
    const trace = { name: sc.name, note: sc.note, dig: !!sc.dig, dt: DT, substeps: SUB, every: sc.every ?? 6, trucks: sc.trucks, initial, initialKit, controls, actions, events, samples };
    writeFileSync(`${OUT_TRACES}/${sc.name}.json`, JSON.stringify(trace) + '\n');
  }

  /** tests/tow.test.ts place(): at (x, z) with a heading and a roll about her own length (+ lays her on her right side), lifted `lift`. */
  function placeRolled(t: T, x: number, z: number, yaw: number, roll: number, lift: number): void {
    const cy = Math.cos(yaw / 2), sy = Math.sin(yaw / 2), cr = Math.cos(-roll / 2), sr = Math.sin(-roll / 2);
    t.quat = [-sy * sr, sy * cr, cy * sr, cy * cr];
    t.pos = [x, t.pos[1] + lift, z];
  }

  // ---- the player's hands, as Dead Iron's simulation.ts does them (its private methods, copied) ----
  const P = 'p1';
  const hookHome = (t: T) => V.designToWorld(t, V.hookRestDesign(t));
  const fairlead = (t: T) => V.designToWorld(t, V.fairleadDesign(t));
  const run = (t: T, p: readonly number[]) => {
    const f = fairlead(t);
    const v = t.winch.via?.at;
    return v ? len3(v[0] - f[0], v[1] - f[1], v[2] - f[2]) + len3(p[0] - v[0], p[1] - v[1], p[2] - v[2]) : len3(p[0] - f[0], p[1] - f[1], p[2] - f[2]);
  };
  function doAct(s: World['s'], dig: InstanceType<typeof DigMap> | null, a: Omit<Act, 'tick'>): void {
    const t = a.truck ? s.trucks[a.truck] : null;
    const W = t ? specOf(t).winch : null;
    const wv = t?.winch;
    switch (a.act) {
      case 'hookTake': {
        if (!t || !wv || wv.hook === 'held') return;
        wv.hook = 'held';
        wv.holder = P;
        wv.anchor = null;
        wv.tension = 0;
        if (a.args) wv.hookPos = [a.args[0], a.args[1], a.args[2]];
        else if (!wv.hookPos) wv.hookPos = hookHome(t);
        return;
      }
      case 'hookAt': {
        if (!t || !wv || wv.hook !== 'held' || !a.args) return;
        const at = [a.args[0], a.args[1], a.args[2]];
        const f = fairlead(t);
        const d = run(t, at);
        if (d > W.maxCable + 0.5) {
          wv.via = null;
          const k = W.maxCable / len3(at[0] - f[0], at[1] - f[1], at[2] - f[2]);
          const x = f[0] + (at[0] - f[0]) * k;
          const z = f[2] + (at[2] - f[2]) * k;
          Object.assign(wv, { hook: 'ground', holder: null, hookPos: [x, groundHeight(x, z) + 0.06, z], cable: W.maxCable });
          return;
        }
        wv.hookPos = at;
        return;
      }
      case 'hookAttach': {
        if (!t || !wv || wv.hook !== 'held' || !wv.hookPos) return;
        const anchor = anchorById(a.ref);
        const tow = anchor ? null : V.towPointWorld(s.trucks, a.ref, wv.via ? undefined : t.id);
        if (!anchor && !tow) return;
        if (wv.via && anchor && s.kit[wv.via.strap]?.anchor === anchor.id) return;
        const p = anchor ? anchorPoint(anchor) : tow!.at;
        if (len3(p[0] - wv.hookPos[0], p[1] - wv.hookPos[1], p[2] - wv.hookPos[2]) > W.hookReach + 0.6) return;
        const d = run(t, p);
        if (d > W.maxCable) return;
        Object.assign(wv, { hook: 'anchored', anchor: a.ref, holder: null, hookPos: p, cable: Math.min(W.maxCable, d + 0.15) });
        return;
      }
      case 'hookDrop': {
        if (!t || !wv || wv.hook !== 'held' || !wv.hookPos) return;
        wv.holder = null;
        wv.via = null;
        const home = hookHome(t);
        if (len3(home[0] - wv.hookPos[0], home[1] - wv.hookPos[1], home[2] - wv.hookPos[2]) < W.hookReach) {
          Object.assign(wv, { hook: 'home', hookPos: null, cable: W.minCable });
          return;
        }
        wv.hook = 'ground';
        wv.hookPos = [wv.hookPos[0], groundHeight(wv.hookPos[0], wv.hookPos[2]) + 0.06, wv.hookPos[2]];
        return;
      }
      case 'reeve': {
        if (!t || !wv) return;
        const at = K.blockAt(s.kit[a.ref ?? '']);
        if (wv.hook !== 'held' || !wv.hookPos || !at) return;
        if (wv.via?.strap === a.ref) wv.via = null;
        else if (len3(at[0] - wv.hookPos[0], at[1] - wv.hookPos[1], at[2] - wv.hookPos[2]) < CONFIG.kit.strap.reeveReach) wv.via = { strap: a.ref!, at, load: 0 };
        return;
      }
      // Kit: taken into the hand, then laid / rigged / hooked (two steps of Dead Iron's, done together).
      case 'lay': K.takeKit(s, a.ref, P, 1); K.layKit(s, a.ref, P, a.args![0], a.args![1], a.args![2]); return;
      case 'strap': K.takeKit(s, a.ref, P, 1); K.rigStrap(s, a.ref, P, a.anchor); return;
      case 'take': K.takeKit(s, a.ref, P, 1); return;
      case 'stow': K.stowKit(s, a.ref, P, a.truck); return;
      case 'ropeEnd': hookRope(s, a.ref!.split('|')[0], P, a.ref!.split('|')[1]); return;
      case 'shovel': K.shovelStroke(s, dig, a.ref, P, a.args![0], a.args![1]); return;
    }
  }

  // ---- scripted drivers ----
  const heading = (t: T): number => {
    const [x, y, z, ww] = t.quat;
    return Math.atan2(2 * (x * z + ww * y), 1 - 2 * (x * x + y * y));
  };
  /** Master on, starter held until she runs; true while starting. */
  const start = (w: World, id: string, time: number, from = 0.1): boolean => {
    const t = w.s.trucks[id];
    if (time < from) return true;
    w.set(id, 'master', true);
    if (!t.engine.running && time < from + 4) {
      w.set(id, 'starter', true);
      return true;
    }
    w.set(id, 'starter', false);
    return false;
  };
  /** The hook carried from her bumper to a place and put on it, as tests/tow.test.ts hookOn does (three ticks). */
  const hookOn = (w: World, id: string, ref: string, tick: number, at: number): boolean => {
    const t = w.s.trucks[id];
    if (tick === at) w.act({ act: 'hookTake', truck: id });
    if (tick === at + 1) {
      const anchor = anchorById(ref);
      const p = anchor ? anchorPoint(anchor) : V.towPointWorld(w.s.trucks, ref)!.at;
      w.act({ act: 'hookAt', truck: id, args: p });
    }
    if (tick === at + 2) w.act({ act: 'hookAttach', truck: id, ref });
    return tick >= at + 2 && t.winch.hook === 'anchored';
  };
  const S1 = 2; // (each scene's hook goes on at tick 60, once the trucks have settled)

  record({
    name: 'winch_post', note: 'The Ranger in the yard, out of gear with her handbrake off, hooks on post-7 by the yard and winches herself to it at a fast idle.', seconds: 30,
    trucks: [{ id: 'truck-1', kind: 'ranger', x: 6, z: 70, yaw: 0 }],
    drive: (w, tick, time) => {
      hookOn(w, 'truck-1', 'post-7', tick, 60);
      if (time > 1.1 && start(w, 'truck-1', time, 1.1)) return;
      if (time > 1.1) {
        w.set('truck-1', 'handbrake', false);
        w.set('truck-1', 'handThrottle', 0.5);
        w.set('truck-1', 'winchLever', time < 26 ? 1 : 0);
      }
    },
  });
  record({
    name: 'winch_slip', note: 'Handbrake and foot brake on, against post-7: the pull builds until it drags her on her locked wheels.', seconds: 25,
    trucks: [{ id: 'truck-1', kind: 'ranger', x: 6, z: 62, yaw: 0 }],
    drive: (w, tick, time) => {
      hookOn(w, 'truck-1', 'post-7', tick, 60);
      if (time > 1.1 && start(w, 'truck-1', time, 1.1)) return;
      if (time > 1.1) {
        w.set('truck-1', 'handThrottle', 0.75);
        w.set('truck-1', 'brake', 1);
        w.set('truck-1', 'winchLever', 1);
      }
    },
  });
  record({
    name: 'winch_out', note: 'Hook carried 18 m out and laid on the ground, wound in again: the cable drags it home.', seconds: 45,
    trucks: [{ id: 'truck-1', kind: 'ranger', x: 0, z: 70, yaw: 0 }],
    drive: (w, tick, time) => {
      const t = w.s.trucks['truck-1'];
      if (tick === 60) w.act({ act: 'hookTake', truck: 'truck-1' });
      if (tick > 60 && tick <= 120) {
        const p = V.designToWorld(t, [0, 1, -3.45 - (18 * (tick - 60)) / 60]);
        w.act({ act: 'hookAt', truck: 'truck-1', args: [p[0], groundHeight(p[0], p[2]) + 1, p[2]] });
      }
      if (tick === 121) w.act({ act: 'hookDrop', truck: 'truck-1' });
      if (time > 2.1 && start(w, 'truck-1', time, 2.1)) return;
      if (time > 2.1) {
        w.set('truck-1', 'handThrottle', 0.75);
        w.set('truck-1', 'winchLever', 1);
      }
    },
  });
  record({
    name: 'tow', note: 'tests/tow.test.ts: truck-1 on her handbrake winds in truck-2 (out of gear, handbrake off) by her rear tow hook.', seconds: 40,
    trucks: [{ id: 'truck-1', kind: 'ranger', x: 0, z: 76, yaw: 0 }, { id: 'truck-2', kind: 'ranger', x: 0, z: 58, yaw: 0 }],
    drive: (w, tick, time) => {
      if (tick === 1) w.set('truck-2', 'handbrake', false);
      hookOn(w, 'truck-1', 'truck-2/rear', tick, 60);
      if (time > 1.1 && start(w, 'truck-1', time, 1.1)) return;
      if (time > 1.1) {
        w.set('truck-1', 'handThrottle', 0.75);
        w.set('truck-1', 'winchLever', 1);
      }
    },
  });
  record({
    name: 'right', note: 'tests/tow.test.ts: truck-2 on her right side, hooked by her left rail from truck-1 to the west, is pulled back onto her wheels.', seconds: 50,
    trucks: [{ id: 'truck-1', kind: 'ranger', x: -13, z: 70, yaw: -Math.PI / 2 }, { id: 'truck-2', kind: 'ranger', x: 0, z: 70, yaw: 0, roll: Math.PI / 2, lift: 0.4 }],
    drive: (w, tick, time) => {
      hookOn(w, 'truck-1', 'truck-2/left', tick, 240);
      if (time > 4.1 && start(w, 'truck-1', time, 4.1)) return;
      if (time > 4.1) {
        w.set('truck-1', 'handThrottle', 0.75);
        w.set('truck-1', 'winchLever', 1);
      }
    },
  });
  record({
    name: 'bogged', note: 'A truck left in the bog (lane A, its core), and truck-1 on the firm track south of it, foot on the brake, winching her out backwards by her rear hook.', seconds: 50,
    trucks: [{ id: 'truck-1', kind: 'ranger', x: 0, z: -72, yaw: Math.PI }, { id: 'truck-2', kind: 'ranger', x: 0, z: -98, yaw: 0 }],
    drive: (w, tick, time) => {
      if (tick === 1) {
        w.set('truck-2', 'handbrake', false);
      }
      hookOn(w, 'truck-1', 'truck-2/rear', tick, 360);
      if (time < 6.1) return;
      if (start(w, 'truck-1', time, 6.1)) return;
      w.set('truck-1', 'brake', 1);
      w.set('truck-1', 'handThrottle', 0.75);
      w.set('truck-1', 'winchLever', 1);
    },
  });
  record({
    name: 'block', note: 'The strap round tree-2, the cable through its block and back to the bogged truck\'s own front tow hook: a double line, twice the pull at half the speed.', seconds: 45,
    trucks: [{ id: 'truck-1', kind: 'ranger', x: -5, z: -111, yaw: 0.3 }],
    drive: (w, tick, time) => {
      const t = w.s.trucks['truck-1'];
      if (tick === 60) w.act({ act: 'strap', ref: 'strap-1@truck-1', anchor: 'tree-2' });
      if (tick === 61) w.act({ act: 'hookTake', truck: 'truck-1' });
      if (tick === 62) w.act({ act: 'hookAt', truck: 'truck-1', args: K.blockAt(w.s.kit['strap-1@truck-1'])! });
      if (tick === 63) w.act({ act: 'reeve', truck: 'truck-1', ref: 'strap-1@truck-1' });
      if (tick === 64) w.act({ act: 'hookAt', truck: 'truck-1', args: V.towPointWorld(w.s.trucks, 'truck-1/front')!.at });
      if (tick === 65) w.act({ act: 'hookAttach', truck: 'truck-1', ref: 'truck-1/front' });
      if (time < 1.2) return;
      if (start(w, 'truck-1', time, 1.2)) return;
      w.set('truck-1', 'handbrake', false);
      w.set('truck-1', 'handThrottle', 0.75);
      w.set('truck-1', 'winchLever', t.winch.tension > 0 || time < 40 ? 1 : 0);
    },
  });
  record({
    name: 'rope', note: 'The kinetic rope between truck-2 (in the soft at the bog\'s edge) and truck-1 ahead: truck-1 takes a run at it in second, the rope stretches and snatches her out.', seconds: 25,
    trucks: [{ id: 'truck-1', kind: 'ranger', x: 0, z: -72, yaw: Math.PI }, { id: 'truck-2', kind: 'ranger', x: 0, z: -83, yaw: Math.PI }],
    drive: (w, tick, time) => {
      if (tick === 1) w.set('truck-2', 'handbrake', false);
      if (tick === 60) w.act({ act: 'take', ref: 'rope-1@truck-1' });
      if (tick === 61) w.act({ act: 'ropeEnd', ref: 'rope-1@truck-1|truck-1/rear' });
      if (tick === 62) w.act({ act: 'ropeEnd', ref: 'rope-1@truck-1|truck-2/front' });
      if (start(w, 'truck-1', time, 1.2) || time < 4) return;
      w.set('truck-1', 'handbrake', false);
      w.set('truck-1', 'fourWD', true);
      w.set('truck-1', 'gear', 2);
      w.set('truck-1', 'throttle', time < 18 ? 1 : 0);
      if (time >= 18) w.set('truck-1', 'brake', 1);
    },
  });
  record({
    name: 'planks', note: 'Into the bog\'s edge until dug in; the shovel clears ahead of the front wheels, planks go under all four, and she drives out over them.', seconds: 60, dig: true,
    trucks: [{ id: 'truck-1', kind: 'ranger', x: 0, z: -76, yaw: 0 }],
    drive: (w, tick, time) => {
      const t = w.s.trucks['truck-1'];
      if (start(w, 'truck-1', time) && time < 5) return;
      if (time < 16) {
        w.set('truck-1', 'handbrake', false);
        w.set('truck-1', 'fourWD', true);
        w.set('truck-1', 'gear', 1);
        w.set('truck-1', 'throttle', 1);
        return;
      }
      if (time < 30) {
        w.set('truck-1', 'throttle', 0);
        w.set('truck-1', 'brake', 1);
        // The shovel: ten strokes ahead of each front wheel (out, then thrown aside), one every 0.7 s.
        const stroke = Math.floor((time - 16) / 0.7);
        if ((time - 16) % 0.7 < DT && stroke < 20) {
          const side = stroke < 10 ? -1 : 1;
          const full = stroke % 2 === 1;
          const p = V.designToWorld(t, [side * 0.8, 0, -1.4 - (full ? -2.5 : 0.25 + 0.05 * (stroke % 10))]);
          w.act({ act: 'shovel', ref: 'shovel-1@truck-1', args: [p[0] + (full ? side * 1.6 : 0), p[2]] });
        }
        // Then the planks: in front of each wheel, along her line.
        if (tick === Math.round(29 / DT)) {
          const mounts = V.wheelMountsDesign(specOf(t));
          for (let i = 0; i < 4; i++) {
            const m = mounts[i];
            const p = V.designToWorld(t, [m[0], 0, m[2] - 1.5]);
            w.act({ act: 'lay', ref: `plank-${i + 1}@truck-1`, args: [p[0], p[2], heading(t)] });
          }
        }
        return;
      }
      w.set('truck-1', 'brake', 0);
      w.set('truck-1', 'gear', 1);
      w.set('truck-1', 'range', 0);
      w.set('truck-1', 'diffLock', true);
      w.set('truck-1', 'throttle', 0.6);
    },
  });
  record({
    name: 'dead_hill', note: 'Dead on the hill (Dead Iron\'s abandoned truck: stop lever seized, air in her fuel line) on lane B\'s 1 in 3.5, handbrake off and out of gear; truck-1 on the level top above holds her and winches her up.', seconds: 50,
    trucks: [{ id: 'truck-1', kind: 'ranger', x: 40, z: -40, yaw: Math.PI, setup: {} }, { id: 'truck-2', kind: 'ranger', x: 40, z: -12, yaw: 0, setup: { systems: { stopSeized: true, primed: 0 }, engine: { warm: 0 } } }],
    drive: (w, tick, time) => {
      hookOn(w, 'truck-1', 'truck-2/front', tick, 120);
      if (tick === 200) w.set('truck-2', 'handbrake', false);
      if (time < 2.1) return;
      if (start(w, 'truck-1', time, 2.1)) return;
      w.set('truck-1', 'brake', 1);
      w.set('truck-1', 'handThrottle', 0.75);
      w.set('truck-1', 'winchLever', 1);
      // And she tries herself, cranking: the seized stop lever keeps her dead.
      w.set('truck-2', 'master', true);
      w.set('truck-2', 'starter', time > 3 && time < 6);
    },
  });
  void S1;
  void len2;
}, 600000);
