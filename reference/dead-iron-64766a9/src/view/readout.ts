import * as THREE from 'three';
import type { TruckState } from '../sim/world';
import { specOf } from '../sim/specs';
import { boostOf } from '../sim/turbo';
import { softAwake } from '../sim/softBody';

/** The gear's name as the driver would say it. */
export const gearName = (g: number): string => (g < 0 ? 'R' : g === 0 ? 'N' : ['1st', '2nd', '3rd', '4th', '5th', '6th'][g - 1] ?? `${g}th`);

/**
 * The engineer's readout: what the model is doing, as numbers, for tuning in a playtest
 * (it is not part of the game: the game's readouts are the gauges, the smoke and the sound).
 */
export function readoutLines(t: TruckState): string[] {
  const e = t.engine;
  const col = (v: string) => v.padStart(6);
  const state = e.running ? 'running' : e.cranking ? 'cranking' : 'stopped';
  const lines = [
    `${(t.speed * 3.6).toFixed(1).padStart(5)} km/h   ${gearName(t.gear)} ${t.range >= 1 ? 'HIGH' : 'LOW'}  ${t.fourWD ? '4WD' : '2WD'}${t.diffLock ? '  LOCK' : ''}${t.handbrake ? '  HANDBRAKE' : ''}`,
    `${Math.abs(e.rpm).toFixed(0).padStart(5)} rpm  ${state}  fuel ${(e.fuel * 100).toFixed(0)}%${specOf(t).engine.turbo.gain > 0 ? `  boost ${(boostOf(e) * 100).toFixed(0)}%` : ''}  clutch ${(e.clutch * 100).toFixed(0)}%${e.locked ? ' locked' : ''}`,
    `wheel ${['FL', 'FR', 'RL', 'RR'].map(col).join('')}`,
    `slip  ${t.wheels.map((w) => col(w.slip.toFixed(1))).join('')}  m/s`,
    `sink  ${t.wheels.map((w) => col((w.sink * 100).toFixed(0))).join('')}  cm`,
    `soft  ${t.wheels.map((w) => col(w.soft.toFixed(2))).join('')}`,
    `load  ${t.wheels.map((w) => col((w.load / 1000).toFixed(1))).join('')}  kN`,
  ];
  const s = t.systems;
  lines.push(`batt ${s.volts.toFixed(1)} V ${(s.charge * 100).toFixed(0)}%${s.boost ? ' BOOST' : ''}  fuel ${s.tank.toFixed(0)} L line ${(s.primed * 100).toFixed(0)}%  stop ${s.stopLever > 0.5 ? 'STOP' : 'run'}${s.stopSeized ? ' SEIZED' : ''}`);
  lines.push(`oil ${s.oilPressure.toFixed(1)} bar ${(s.oilLevel * 100).toFixed(0)}%  coolant ${(s.coolant * 100).toFixed(0)}% ${s.temp.toFixed(0)} C${e.seized ? ' NIPPED UP' : ''}  rough ${(e.rough * 100).toFixed(0)}%`);
  // (A soft-bodied shell, sim/softBody.ts: how much of it is being stepped now, on the host, and how many of its nodes are bent.)
  if (specOf(t).soft) lines.push(`shell ${softAwake(t)} nodes stepped  ${(t.soft?.length ?? 0) / 4} bent`);
  if (t.winch.hook !== 'home') lines.push(`winch ${t.winch.hook}  cable ${t.winch.cable.toFixed(1)} m  pull ${(t.winch.tension / 1000).toFixed(0)} kN${t.winch.slipping ? '  SLIPPING' : ''}`);
  return lines;
}

/** The readout as a board in the cab (VR has no screen overlay): a canvas redrawn a few times a second. */
export class ReadoutBoard {
  readonly mesh: THREE.Mesh;
  private readonly canvas = document.createElement('canvas');
  private readonly texture: THREE.CanvasTexture;
  private since = 1;

  constructor() {
    this.canvas.width = 640;
    this.canvas.height = 384;
    this.texture = new THREE.CanvasTexture(this.canvas);
    this.texture.colorSpace = THREE.SRGBColorSpace;
    this.mesh = new THREE.Mesh(new THREE.PlaneGeometry(0.5, 0.3), new THREE.MeshBasicMaterial({ map: this.texture }));
    this.mesh.name = 'readout';
    this.mesh.visible = false;
  }

  /** `extra`: lines to add under the truck's (the frame rate and what is being drawn). */
  update(t: TruckState, dt: number, extra: string[] = []): void {
    if (!this.mesh.visible) return;
    this.since += dt;
    if (this.since < 0.2) return;
    this.since = 0;
    const g = this.canvas.getContext('2d')!;
    g.fillStyle = '#10140f';
    g.fillRect(0, 0, 640, 384);
    g.fillStyle = '#cfe6b0';
    g.font = '24px ui-monospace, Menlo, Consolas, monospace';
    g.textBaseline = 'top';
    [...readoutLines(t), ...extra].forEach((l, i) => g.fillText(l, 12, 10 + i * 30));
    this.texture.needsUpdate = true;
  }
}
