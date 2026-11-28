import * as THREE from 'three';
import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { RideComfort } from '../src/player/rideComfort';

const D = Math.PI / 180;
const seat = (pitchDeg: number, rollDeg: number): THREE.Quaternion => new THREE.Quaternion().setFromEuler(new THREE.Euler(pitchDeg * D, 0, rollDeg * D, 'YXZ'));
/** How far the view has turned from the cab (deg). */
const off = (q: THREE.Quaternion): number => (2 * Math.acos(Math.min(1, Math.abs(q.w)))) / D;

/** In the seat: fixed in the cab, the body and neck steadying the head only a little. */
describe('ride comfort', () => {
  const B = CONFIG.truck.ride.body;

  it('soaks up a small rock entirely: the view stays level', () => {
    const r = new RideComfort();
    const q = new THREE.Quaternion();
    for (let i = 0; i < 120; i++) r.update(1 / 72, 0, seat(0, 1), 2, q);
    expect(off(q)).toBeGreaterThan(0.9);
    expect(off(q)).toBeLessThan(1.05);
  });

  it('never lets the cab move round you by more than the body allows, however she pitches and rolls', () => {
    const r = new RideComfort();
    const q = new THREE.Quaternion();
    let worst = 0;
    let worstHeave = 0;
    for (let i = 0; i < 72 * 20; i++) {
      const t = i / 72;
      const h = r.update(1 / 72, 0, seat(18 * Math.sin(t * 3.1), 14 * Math.sin(t * 4.7 + 1)), 2 + 0.25 * Math.sin(t * 9), q);
      worst = Math.max(worst, off(q));
      worstHeave = Math.max(worstHeave, Math.abs(h));
    }
    expect(worst).toBeLessThan(B.leanDeg * 1.5); // (two axes at once)
    expect(worstHeave).toBeLessThanOrEqual(B.heaveM);
  });

  it('is rigid to the cab at full coupling', () => {
    const r = new RideComfort();
    const q = new THREE.Quaternion();
    expect(r.update(1 / 72, 1, seat(10, 8), 2.3, q)).toBe(0);
    expect(off(q)).toBe(0);
  });
});
