import { describe, expect, it } from 'vitest';
import { birdRate, burnFar, burnLevel, dawnness, fall, owlRate, pickBird, shoreLevel, treeHiss, windLevel, type AmbientEnv } from '../src/audio/ambienceModel';
import { ChassisTracker } from '../src/audio/chassisModel';
import { CONFIG } from '../src/config';
import { DT, worldAt } from './helpers';

/** The sound of the rest of the truck and of the world (change set 245): what the model says happened, not how it sounds. */

const DAY: AmbientEnv = { hour: 12, daylight: 1, rain: 0, cloud: 0.15, fog: 0, biome: 'forest', cover: 0.5, crest: 0 };

describe('the world around you', () => {
  it('has birds in the day, most at dawn, none at night, in a downpour or in the snow', () => {
    const noon = birdRate(DAY);
    expect(noon).toBeGreaterThan(1);
    expect(birdRate({ ...DAY, hour: CONFIG.day.sunrise + 0.3 })).toBeGreaterThan(noon);
    expect(birdRate({ ...DAY, hour: 2, daylight: 0 })).toBe(0);
    expect(birdRate({ ...DAY, rain: 1 })).toBe(0);
    expect(birdRate({ ...DAY, biome: 'snow' })).toBe(0);
    expect(birdRate({ ...DAY, cover: 1 })).toBeGreaterThan(birdRate({ ...DAY, cover: 0 }));
  });

  it('has owls only in the dark', () => {
    expect(owlRate(DAY)).toBeCloseTo(0, 5);
    expect(owlRate({ ...DAY, hour: 1, daylight: 0 })).toBeGreaterThan(0.3);
    expect(owlRate({ ...DAY, hour: 1, daylight: 0, rain: 1 })).toBe(0);
  });

  it('puts the wind up on a crest and in bad weather, and takes it down under trees and in fog', () => {
    const calm = windLevel(DAY);
    expect(windLevel({ ...DAY, crest: 30 })).toBeGreaterThan(calm);
    expect(windLevel({ ...DAY, crest: -30 })).toBeLessThan(calm);
    expect(windLevel({ ...DAY, rain: 1, cloud: 1 })).toBeGreaterThan(calm);
    expect(windLevel({ ...DAY, cover: 1 })).toBeLessThan(windLevel({ ...DAY, cover: 0 }));
    expect(windLevel({ ...DAY, fog: 1 })).toBeLessThan(calm);
    expect(windLevel({ ...DAY, cover: 1, fog: 1, crest: -50 })).toBeGreaterThan(0);
    // The trees only speak when there are some, and louder in more wind.
    expect(treeHiss({ ...DAY, cover: 0 }, 1)).toBe(0);
    expect(treeHiss({ ...DAY, cover: 1 }, 1.2)).toBeGreaterThan(treeHiss({ ...DAY, cover: 1 }, 0.4));
  });

  it('hears water louder the nearer it is, in spate and the faster it runs, and not beyond its range', () => {
    const R = CONFIG.audio.ambience.burn.range;
    expect(burnLevel(2, 1, 3, 0, 'forest')).toBeGreaterThan(burnLevel(30, 1, 3, 0, 'forest'));
    expect(burnLevel(R + 1, 1, 3, 1, 'forest')).toBe(0);
    expect(burnLevel(10, 1.5, 3, 1, 'forest')).toBeGreaterThan(burnLevel(10, 1.5, 3, 0, 'forest'));
    expect(burnLevel(10, 1.5, 3, 0, 'forest')).toBeGreaterThan(burnLevel(10, 0.1, 3, 0, 'forest'));
    expect(shoreLevel(10, 'forest')).toBeGreaterThan(shoreLevel(100, 'forest'));
    expect(fall(0, 100)).toBe(1);
    // From far off only its wash is left.
    expect(burnFar(2)).toBeLessThan(0.1);
    expect(burnFar(500)).toBe(1);
  });

  it('knows which birds sing where', () => {
    const seen = new Set<string>();
    for (let i = 0; i < 400; i++) seen.add(pickBird({ ...DAY, cover: 0, biome: 'moor' }, i / 400));
    expect(seen.has('curlew')).toBe(true);
    expect(seen.has('oystercatcher')).toBe(false);
    const sea = new Set<string>();
    for (let i = 0; i < 400; i++) sea.add(pickBird({ ...DAY, biome: 'coast' }, i / 400));
    expect(sea.has('oystercatcher')).toBe(true);
    expect(dawnness(CONFIG.day.sunrise)).toBeCloseTo(1, 5);
    expect(dawnness(CONFIG.day.sunrise + 6)).toBeLessThan(0.05);
  });
});

describe('the rest of the truck', () => {
  /** A tracker watching a standing truck for a second, to settle. */
  function settled() {
    const w = worldAt(0, 0);
    w.run(1.5);
    const tracker = new ChassisTracker();
    for (let i = 0; i < 30; i++) tracker.update(w.truck(), DT);
    return { w, tracker };
  }

  it('is silent standing on level ground', () => {
    const { w, tracker } = settled();
    for (let i = 0; i < 120; i++) {
      w.run(DT);
      const f = tracker.update(w.truck(), DT);
      expect(f.blows).toEqual([]);
    }
    const f = tracker.update(w.truck(), DT);
    expect(f.speed).toBe(0);
    expect(f.slide).toBe(0);
    expect(f.squelch).toBe(0);
    expect(f.rattle).toBe(0);
    expect(f.scrape).toBe(0);
    expect(f.wind).toBe(0);
  });

  it('hits the bump stop with a thud when a spring is driven right up fast', () => {
    const { w, tracker } = settled();
    const t = w.truck();
    const S = CONFIG.truck.suspension;
    const wheel = t.wheels[0];
    wheel.length = S.maxLength * 0.5;
    wheel.length = S.minLength + 0.15;
    tracker.update(t, DT);
    wheel.length = S.minLength + 0.01;
    wheel.load += 20000;
    const f = tracker.update(t, DT);
    expect(f.blows.some((b) => b.kind === 'bump' && b.wheel === 0 && b.mag > 0.3)).toBe(true);
  });

  it('lands with a thud after a fall, and harder for a longer one', () => {
    const { w, tracker } = settled();
    const t = w.truck();
    const land = (secondsInAir: number): number => {
      for (const wh of t.wheels) wh.contact = false;
      for (let i = 0; i < Math.round(secondsInAir / DT); i++) tracker.update(t, DT);
      t.wheels[1].contact = true;
      t.wheels[1].length -= 0.05;
      const f = tracker.update(t, DT);
      for (const wh of t.wheels) wh.contact = true;
      tracker.update(t, DT);
      const b = f.blows.find((x) => x.kind === 'landing');
      return b ? b.mag : 0;
    };
    const short = land(0.25);
    expect(short).toBeGreaterThan(0);
    expect(land(0.7)).toBeGreaterThan(short);
  });

  it('does not make a landing of a wheel that only lifted for a moment', () => {
    const { w, tracker } = settled();
    const t = w.truck();
    t.wheels[2].contact = false;
    for (let i = 0; i < 3; i++) tracker.update(t, DT);
    t.wheels[2].contact = true;
    const f = tracker.update(t, DT);
    expect(f.blows.find((b) => b.kind === 'landing')).toBeUndefined();
  });

  /** Rolls her at `speed` for a second on `surface`, sliding her sideways by `drift` m/s and spinning a wheel by `spin`. */
  function onGround(surface: number, speed: number, drift = 0, spin = 0) {
    const { w, tracker } = settled();
    const t = w.truck();
    t.speed = speed;
    // (Her heading is north, -z: forward is -z, her right is +x.)
    t.vel = [drift, 0, -speed];
    t.wheels[0].slip = spin;
    let f = tracker.update(t, DT, surface);
    for (let i = 0; i < 60; i++) f = tracker.update(t, DT, surface);
    return f;
  }

  it('knows what she rolls on, each ground its own, from a crawl up', () => {
    const gravel = onGround(1, 3);
    expect(gravel.ground.gravel).toBeGreaterThan(0.9);
    expect(gravel.ground.tarmac + gravel.ground.grass + gravel.ground.earth).toBeLessThan(0.1);
    expect(gravel.speed).toBeCloseTo(3, 5);
    expect(onGround(2, 3).ground.tarmac).toBeGreaterThan(0.9);
    expect(onGround(0, 3).ground.grass).toBeGreaterThan(0.9);
    expect(onGround(3, 3).ground.earth).toBeGreaterThan(0.9);
  });

  it('says nothing of sliding while she grips, and more the further she lets go: a drift or a spinning wheel', () => {
    expect(onGround(1, 8).slide).toBe(0);
    // Drifting sideways, on anything: the ground says what it sounds like, the slide how much.
    const drift = onGround(1, 8, 4);
    expect(drift.slide).toBeGreaterThan(0.5);
    expect(drift.ground.gravel).toBeGreaterThan(0.9);
    expect(onGround(2, 8, 4).ground.tarmac).toBeGreaterThan(0.9);
    // A wheel spinning from a standstill, and a harder drift being more.
    expect(onGround(1, 0.5, 0, 6).slide).toBeGreaterThan(0.5);
    expect(onGround(1, 8, 6).slide).toBeGreaterThan(onGround(1, 8, 2).slide);
    expect(onGround(1, 8, 1).slide).toBe(0);
  });

  it('says nothing of the frame after she was moved', () => {
    const { w, tracker } = settled();
    const t = w.truck();
    t.pos[0] += 40;
    t.wheels[0].length = CONFIG.truck.suspension.minLength;
    const f = tracker.update(t, DT);
    expect(f.blows).toEqual([]);
  });

  it('feels the air at speed, and soft ground only while the tread works in it', () => {
    const { w, tracker } = settled();
    const t = w.truck();
    t.speed = 4;
    let slow = tracker.update(t, DT);
    for (let i = 0; i < 60; i++) slow = tracker.update(t, DT);
    t.speed = 18;
    let fast = slow;
    for (let i = 0; i < 60; i++) fast = tracker.update(t, DT);
    expect(slow.wind).toBe(0);
    expect(fast.wind).toBeGreaterThan(0);
    for (const wh of t.wheels) wh.soft = 0.1;
    expect(tracker.update(t, DT).squelch).toBe(0);
    for (const wh of t.wheels) wh.soft = 0.95;
    expect(tracker.update(t, DT).squelch).toBeGreaterThan(0.5);
    // Standing in the bog she is silent.
    t.speed = 0;
    expect(tracker.update(t, DT).squelch).toBe(0);
  });

  it('rattles when the springs are working fast at a speed, and not when they are still', () => {
    const { w, tracker } = settled();
    const t = w.truck();
    t.speed = 6;
    let calm = tracker.update(t, DT);
    for (let i = 0; i < 20; i++) calm = tracker.update(t, DT);
    expect(calm.rattle).toBe(0);
    let rough = calm;
    for (let i = 0; i < 40; i++) {
      for (const wh of t.wheels) wh.length += (i % 2 ? 0.02 : -0.02);
      rough = tracker.update(t, DT);
    }
    expect(rough.rough).toBeGreaterThan(0.3);
    expect(rough.rattle).toBeGreaterThan(0);
  });

  it('clunks when the driveline takes up its slack', () => {
    const { w, tracker } = settled();
    const t = w.truck();
    t.engine.locked = true;
    t.engine.torque = 0;
    tracker.update(t, DT);
    t.engine.torque = 450;
    const f = tracker.update(t, DT);
    expect(f.blows.some((b) => b.kind === 'lash')).toBe(true);
  });

  it('is driven by a real fall in the simulation: dropped from a height she lands', () => {
    const w = worldAt(0, 0);
    w.run(1.5);
    const tracker = new ChassisTracker();
    const t = w.truck();
    t.pos[1] += 1.2;
    let heard = 0;
    let loudest = 0;
    for (let i = 0; i < 4 * 60; i++) {
      w.run(DT);
      const f = tracker.update(w.truck(), DT);
      for (const b of f.blows) {
        if (b.kind === 'landing' || b.kind === 'bump') {
          heard++;
          loudest = Math.max(loudest, b.mag);
        }
      }
    }
    expect(heard).toBeGreaterThan(0);
    expect(loudest).toBeGreaterThan(0.3);
  });

  it('feels her springs and frame working slowly (the creaks), with their sense, and her age as wear', () => {
    const { w, tracker } = settled();
    const t = w.truck();
    let f = tracker.update(t, DT);
    expect(Math.abs(f.leafF)).toBeLessThan(0.02);
    expect(Math.abs(f.twist)).toBeLessThan(0.02);
    // (Standing, each end's springs carry her standing weight there: what presses the leaves together.)
    expect(f.loadF).toBeGreaterThan(0.9);
    expect(f.loadF).toBeLessThan(1.1);
    expect(f.loadR).toBeGreaterThan(0.9);
    expect(f.loadR).toBeLessThan(1.1);
    // Her front left corner rising and the rear right with it (the springs squashed): the frame winds up.
    for (let i = 0; i < 20; i++) {
      t.wheels[0].length -= 0.1 * DT;
      t.wheels[3].length -= 0.1 * DT;
      f = tracker.update(t, DT);
    }
    expect(f.leafF).toBeGreaterThan(0.07);
    expect(f.leafR).toBeGreaterThan(0.07);
    expect(Math.abs(f.twist)).toBeGreaterThan(0.12);
    // Coming back down: the other way.
    for (let i = 0; i < 20; i++) {
      t.wheels[0].length += 0.1 * DT;
      f = tracker.update(t, DT);
    }
    expect(f.leafF).toBeLessThan(-0.07);
    const C = CONFIG.audio.chassis.creak;
    t.decay = undefined;
    expect(tracker.update(t, DT).wear).toBeCloseTo(C.wear[0], 5);
    t.decay = { age: 1 } as never;
    expect(tracker.update(t, DT).wear).toBeCloseTo(C.wear[1], 5);
    // (Change set 296.) A wreck whose shell has been restored is tight again: her joints are as old as the shell.
    t.looks = { shell: { age: 0.1 } as never };
    expect(tracker.update(t, DT).wear).toBeCloseTo(C.wear[0] + (C.wear[1] - C.wear[0]) * 0.1, 5);
    t.looks = undefined;
  });

  it('says how much of her is on but not bolted down (change set 296): by the bolts out and how heavy the part is', () => {
    const t = worldAt(0, 0).truck();
    const tracker = new ChassisTracker();
    t.unbolted = {};
    expect(tracker.update(t, DT).loose).toBe(0);
    // One of a door's four bolts out: a quarter of a heavy part.
    t.unbolted = { doorR: 0b0001 };
    const one = tracker.update(t, DT).loose;
    expect(one).toBeCloseTo(0.25, 5);
    // All four: the whole door.
    t.unbolted = { doorR: 0b1111 };
    expect(tracker.update(t, DT).loose).toBeCloseTo(1, 5);
    // A mirror's screws out: little (2 kg against `kg`).
    t.unbolted = { mirrorR: 0b11 };
    const mirror = tracker.update(t, DT).loose;
    expect(mirror).toBeGreaterThan(0);
    expect(mirror).toBeLessThan(0.2);
    // A part taken off is not loose on her: it has gone.
    t.unbolted = { doorR: 0b1111 };
    t.gone = [...(t.gone ?? []), 'doorR'];
    expect(tracker.update(t, DT).loose).toBe(0);
  });
});
