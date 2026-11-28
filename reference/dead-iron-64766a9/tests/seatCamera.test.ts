import { describe, expect, it } from 'vitest';
import * as THREE from 'three';
import { SeatCamera } from '../src/player/seatCamera';
import { CONFIG } from '../src/config';

// The seat's outside view "round her" with a controller (change set 262, owner 25 Nov 2026):
// the right stick pushed up looks up (the camera goes lower round her), and it zooms.
const truck = { pos: new THREE.Vector3(0, 0, 0), quat: new THREE.Quaternion(), length: 5, vel: new THREE.Vector3() };

function orbit(): SeatCamera {
  const c = new SeatCamera();
  c.cycle();
  expect(c.view).toBe('orbit');
  return c;
}

describe('the seat camera round her', () => {
  it('pushing the right stick up looks up: the camera comes lower', () => {
    const c = orbit();
    const p = new THREE.Vector3();
    const q = new THREE.Quaternion();
    c.update(0.1, { x: 0, y: 0 }, truck, p, q);
    const before = c.pitch;
    for (let i = 0; i < 10; i++) c.update(0.05, { x: 0, y: 1 }, truck, p, q);
    expect(c.pitch).toBeLessThan(before);
    for (let i = 0; i < 40; i++) c.update(0.05, { x: 0, y: -1 }, truck, p, q);
    expect(c.pitch).toBeGreaterThan(before);
    expect(c.pitch).toBeLessThanOrEqual(CONFIG.seatCamera.orbit.pitchMax);
  });

  it('zooms in and out, by a stick push too, within its limits', () => {
    const c = orbit();
    c.zoomBy(0.5, 1);
    expect(c.zoom).toBeLessThan(1);
    for (let i = 0; i < 100; i++) c.zoomBy(1, 0.1);
    expect(c.zoom).toBeCloseTo(CONFIG.seatCamera.orbit.zoomMin, 6);
    for (let i = 0; i < 100; i++) c.zoomBy(-1, 0.1);
    expect(c.zoom).toBeCloseTo(CONFIG.seatCamera.orbit.zoomMax, 6);
  });
});
