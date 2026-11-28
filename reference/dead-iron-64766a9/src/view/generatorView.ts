import * as THREE from 'three';
import { CONFIG } from '../config';
import { EngineBeat } from '../audio/engineBeat';
import type { AudioWorld } from '../audio/spatial';
import { GEN_PLACE, GEN_SMALL_PLACE, genVolts, isGen, isSmallGen } from '../sim/generator';
import type { EngineState, GenState, WorldState } from '../sim/world';
import { ExhaustSmoke } from './exhaustSmoke';
import { GEN_WORKS, generatorWorks, SMALL_WORKS, smallGeneratorWorks } from './generatorModel';

/**
 * THE FIELD GENERATOR'S WORKED PARTS, drawn (docs/GENERATOR_PLAN.md GE1): its still body is a
 * loose part (view/partsView.ts draws it wherever it is); over it, each frame, this draws what
 * moves: the pull handle out on its cord, the decompression and stop levers where they are, the
 * voltmeter's and hour meter's needles; and what it gives off: its exhaust smoke and its beat
 * (one cylinder, view/../audio/engineBeat.ts), both from its model (sim/generator.ts). Everyone
 * sees and hears every generator: its state is the world's.
 */
const W = GEN_WORKS;
const GRIP = new THREE.Vector3(...GEN_PLACE.grip);
const SMALL_GRIP = new THREE.Vector3(...GEN_SMALL_PLACE.grip);

/** A generator's frame (world) from its part's pose: the pose is its grip's. `small`: the small one's. */
export function genFrame(pose: { pos: THREE.Vector3; quat: THREE.Quaternion }, out = new THREE.Matrix4(), small = false): THREE.Matrix4 {
  const origin = pose.pos.clone().sub((small ? SMALL_GRIP : GRIP).clone().applyQuaternion(pose.quat));
  return out.compose(origin, pose.quat, new THREE.Vector3(1, 1, 1));
}

/** Where its pull handle is now (its own frame): out from the housing along -z by the cord's length out. */
export function handleAt(g: GenState | undefined): THREE.Vector3 {
  return new THREE.Vector3(W.cordOut[0], W.cordOut[1], W.cordOut[2] - (g?.cord ?? 0));
}

interface One {
  group: THREE.Group;
  /** The small one (change set 283): its start button, and no cord or levers (those are hidden). */
  small: boolean;
  start: THREE.Mesh | null;
  handle: THREE.Mesh;
  cord: THREE.Line;
  decomp: THREE.Mesh;
  stop: THREE.Mesh;
  volt: THREE.Mesh;
  hour: THREE.Mesh;
  smoke: ExhaustSmoke;
  mouthWas: THREE.Vector3 | null;
  beat: EngineBeat | null;
  panner: PannerNode | null;
  loading: boolean;
  /** The needles' own swing (springy, so they settle). */
  voltShown: number;
}

export class GeneratorView {
  readonly group = new THREE.Group();
  private readonly ones = new Map<string, One>();

  constructor() {
    this.group.name = 'generators';
  }

  private make(id: string, small: boolean): One {
    const group = new THREE.Group();
    group.matrixAutoUpdate = false;
    if (small) return this.makeSmall(id, group);
    const w = generatorWorks();
    const cordGeo = new THREE.BufferGeometry().setFromPoints([new THREE.Vector3(), new THREE.Vector3()]);
    const cord = new THREE.Line(cordGeo, new THREE.LineBasicMaterial({ color: 0x222222 }));
    cord.frustumCulled = false;
    w.decomp.position.set(...W.decomp);
    w.stop.position.set(...W.stop);
    w.volt.position.set(...W.voltmeter).add(new THREE.Vector3(0.006, 0, 0));
    w.hour.position.set(...W.hours).add(new THREE.Vector3(0.006, 0, 0));
    group.add(w.handle, cord, w.decomp, w.stop, w.volt, w.hour);
    this.group.add(group);
    const smoke = new ExhaustSmoke();
    this.group.add(smoke.object);
    const one: One = { group, small: false, start: null, ...w, cord, smoke, mouthWas: null, beat: null, panner: null, loading: false, voltShown: 0 };
    this.ones.set(id, one);
    return one;
  }

  /** The small one's worked parts: two meshes (its button and its needle), and its smoke. */
  private makeSmall(id: string, group: THREE.Group): One {
    const w = smallGeneratorWorks();
    w.start.position.set(...SMALL_WORKS.start);
    w.volt.position.set(...SMALL_WORKS.voltmeter).add(new THREE.Vector3(0.006, 0, 0));
    group.add(w.start, w.volt);
    this.group.add(group);
    const smoke = new ExhaustSmoke();
    this.group.add(smoke.object);
    // (What the big one has and this one has not: never added to the scene, never drawn.)
    const none = new THREE.Mesh();
    const one: One = { group, small: true, start: w.start, handle: none, cord: new THREE.Line(), decomp: none, stop: none, volt: w.volt, hour: none, smoke, mouthWas: null, beat: null, panner: null, loading: false, voltShown: 0 };
    this.ones.set(id, one);
    return one;
  }

  /**
   * Each frame: every generator, at its part's pose (`poseOf`: null where it is not drawn, as a
   * part in a far player's hand may not be). `audio`: the game's sound, once there is one.
   */
  update(
    s: WorldState,
    dt: number,
    poseOf: (id: string) => { pos: THREE.Vector3; quat: THREE.Quaternion } | null,
    camera: THREE.PerspectiveCamera,
    viewHeight: number,
    audio: AudioWorld | null,
  ): void {
    for (const [id, one] of this.ones) {
      if (isGen(s.parts[id])) continue;
      this.group.remove(one.group, one.smoke.object);
      one.panner?.disconnect();
      this.ones.delete(id);
    }
    const eye = camera.getWorldPosition(new THREE.Vector3());
    for (const o of Object.values(s.parts)) {
      if (!isGen(o)) continue;
      const g = s.gens?.[o.id];
      const one = this.ones.get(o.id) ?? this.make(o.id, isSmallGen(o));
      const pose = poseOf(o.id);
      one.group.visible = !!pose;
      if (!pose || !g) continue;
      const m = genFrame(pose, one.group.matrix, one.small);
      // (Running, it shakes on its mounts a millimetre or two, with each firing.)
      if (g.running) m.multiply(new THREE.Matrix4().makeTranslation(0, 0.0015 * Math.sin(performance.now() * 0.157), 0.001 * Math.sin(performance.now() * 0.113)));
      one.group.matrixWorldNeedsUpdate = true;
      if (one.small) {
        // Its button pushed in while its starter turns; its needle.
        one.start!.position.x = SMALL_WORKS.start[0] - ((g.crank ?? 0) > 0 ? 0.008 : 0);
        one.voltShown += (genVolts(g) - one.voltShown) * Math.min(1, dt * 6);
        one.volt.rotation.set(1.2 - (one.voltShown / 300) * 2.4, 0, 0);
        this.puff(one, g, new THREE.Vector3(...SMALL_WORKS.exhaust).applyMatrix4(m), dt, camera, viewHeight, eye, audio);
        continue;
      }
      // The pull handle on its cord.
      const h = handleAt(g);
      one.handle.position.copy(h);
      const pos = one.cord.geometry.attributes.position as THREE.BufferAttribute;
      pos.setXYZ(0, W.cordOut[0], W.cordOut[1], W.cordOut[2]);
      pos.setXYZ(1, h.x, h.y, h.z);
      pos.needsUpdate = true;
      one.cord.visible = g.cord > 0.005;
      // The levers: the decompressor lifted when set; the stop lever back at run, forward at stop.
      one.decomp.rotation.set(g.decomp ? -0.9 : 0, 0, 0);
      one.stop.rotation.set(g.stop ? 0.7 : -0.5, 0, 0);
      // The needles: volts 0..300 over -1.2..+1.2 rad; the hour meter's once round every ten hours.
      one.voltShown += (genVolts(g) - one.voltShown) * Math.min(1, dt * 6);
      one.volt.rotation.set(1.2 - (one.voltShown / 300) * 2.4, 0, 0);
      one.hour.rotation.set(-((g.hours % 10) / 10) * Math.PI * 2, 0, 0);
      // Its smoke, from the model: a puff of black as it catches and works, a thin haze running light.
      this.puff(one, g, new THREE.Vector3(...W.exhaust).applyMatrix4(m), dt, camera, viewHeight, eye, audio);
    }
  }

  /** Its smoke and its beat, at its exhaust's mouth (world). */
  private puff(one: One, g: GenState, mouth: THREE.Vector3, dt: number, camera: THREE.PerspectiveCamera, viewHeight: number, eye: THREE.Vector3, audio: AudioWorld | null): void {
    const vel = one.mouthWas && dt > 0 ? mouth.clone().sub(one.mouthWas).divideScalar(dt) : new THREE.Vector3();
    if (vel.length() > 30) vel.set(0, 0, 0);
    one.mouthWas = mouth;
    const black = g.running ? 0.15 + 0.85 * g.rack * g.rack : 0;
    one.smoke.update(dt, g.running ? 0.12 : 0, black, mouth, vel, g.rpm, viewHeight, camera.fov, eye, 0.35);
    // Its beat: one cylinder, firing once every two turns.
    if (audio) this.sound(one, g, mouth, audio, eye);
  }

  private sound(one: One, g: GenState, at: THREE.Vector3, audio: AudioWorld, eye: THREE.Vector3): void {
    if (!one.panner) {
      if (at.distanceTo(eye) > CONFIG.audio.range) return;
      one.panner = audio.panner(at, 'engine', 3, CONFIG.audio.range);
    }
    audio.place(one.panner, at);
    if (!one.beat && !one.loading) {
      one.loading = true;
      EngineBeat.load(audio.ctx, one.panner, 1).then(
        (b) => (one.beat = b),
        () => {},
      );
    }
    // (The beat reads an engine's state: this one's, as an engine of one cylinder sees it.)
    one.beat?.update({ rpm: g.rpm, fuel: g.rack, running: g.running, hit: g.running } as EngineState);
  }

  /** Each generator's smoke and its group, for the app's lists of what is drawn. */
  get objects(): THREE.Object3D[] {
    return [this.group];
  }
}

