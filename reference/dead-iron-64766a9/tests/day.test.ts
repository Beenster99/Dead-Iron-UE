import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { Simulation } from '../src/sim/simulation';
import * as THREE from 'three';
import { CloudsView } from '../src/view/cloudsView';
import { daylightAt, sunAt } from '../src/view/skyView';

/** Day and night: the world's clock, where the sun is by it, and the headlamps' switch. */
const D = CONFIG.day;

describe('day and night', () => {
  it('the clock starts mid-morning and goes round once in the length of a day', () => {
    const sim = new Simulation('healthy');
    expect(sim.state.clock).toBe(D.start);
    for (let i = 0; i < 60 * 60; i++) sim.step([], 1 / 60);
    expect(sim.state.clock - D.start).toBeCloseTo((60 / D.length) * 24, 3);
    // Past midnight it comes round to the small hours.
    sim.state.clock = 23.99;
    for (let i = 0; i < 60 * 5; i++) sim.step([], 1 / 60);
    expect(sim.state.clock).toBeLessThan(1);
    // Held (the first page's "always day"): it stays.
    Object.assign(sim.state, { clock: 13, clockRate: 0 });
    for (let i = 0; i < 600; i++) sim.step([], 1 / 60);
    expect(sim.state.clock).toBe(13);
  });

  it('the sun rises in the east, stands in the south at midday, sets in the west, and is under at night', () => {
    const rise = sunAt(D.sunrise + 0.01);
    const noon = sunAt((D.sunrise + D.sunset) / 2);
    const set = sunAt(D.sunset - 0.01);
    expect(rise.dir.x).toBeGreaterThan(0.9);
    expect(set.dir.x).toBeLessThan(-0.9);
    expect(noon.dir.z).toBeGreaterThan(0.3); // z is south
    expect((noon.elev * 180) / Math.PI).toBeCloseTo(D.noonDeg, 3);
    expect(sunAt(1).elev).toBeLessThan(-0.3);
  });

  it('the daylight is full by day, gone at night, and fades without a step through the dusk', () => {
    expect(daylightAt(13)).toBe(1);
    expect(daylightAt(1)).toBe(0);
    let last = daylightAt(D.sunset - 1.5);
    for (let h = D.sunset - 1.5; h < D.sunset + 1.5; h += 0.02) {
      const d = daylightAt(h);
      expect(d).toBeLessThanOrEqual(last + 1e-9);
      expect(last - d).toBeLessThan(0.08);
      last = d;
    }
    expect(last).toBe(0);
  });

  it('the headlamps have a switch', () => {
    const sim = new Simulation('healthy');
    sim.addPlayer('p1', 'Driver');
    const t = sim.state.trucks['truck-1'];
    expect(t.lights).toBe(false);
    sim.step([{ playerId: 'p1', targetId: t.id, control: 'lights', value: 1 }], 1 / 60);
    expect(t.lights).toBe(true);
  });

  it('the clouds drift on the wind and keep over you, above the highest ground', () => {
    const C = CONFIG.sky.clouds;
    const clouds = new CloudsView(7, 500);
    const viewer = new THREE.Vector3(900, 30, -400);
    clouds.update(0, viewer);
    const before = clouds.drift.clone();
    for (let k = 0; k < 600; k++) clouds.update(1, viewer); // ten minutes of wind
    expect(clouds.drift.distanceTo(before)).toBeGreaterThan(100);
    expect(clouds.mesh.position.x).toBe(viewer.x);
    expect(clouds.mesh.position.z).toBe(viewer.z);
    expect(clouds.mesh.position.y).toBeGreaterThanOrEqual(500 + C.height);
  });
});
