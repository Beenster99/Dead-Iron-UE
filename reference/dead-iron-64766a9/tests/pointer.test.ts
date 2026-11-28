import * as THREE from 'three';
import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { Control } from '../src/controls/Control';
import { InteractionSystem, type HandFrame } from '../src/controls/InteractionSystem';

/** A push button a metre in front of the hands, to point at. */
class TestButton extends Control {
  readonly kind = 'press' as const;
  readonly label = 'Test button';
  presses = 0;
  down = false;
  private readonly cap = new THREE.Mesh(new THREE.BoxGeometry(0.06, 0.06, 0.02));
  constructor() {
    super('test', 'test');
    this.root.add(this.cap);
    this.hitObjects.push(this.cap);
  }
  distanceTo(world: THREE.Vector3): number {
    return this.root.getWorldPosition(new THREE.Vector3()).distanceTo(world);
  }
  sync(): void {}
  pressStart(): void {
    this.presses++;
    this.down = true;
  }
  pressEnd(): void {
    this.down = false;
  }
}

function setUp() {
  const button = new TestButton();
  button.root.position.set(0, 1.2, -1);
  button.root.updateMatrixWorld(true);
  const sys = new InteractionSystem([button], () => {}, () => {});
  const idle = (): HandFrame => ({ tracked: false, grip: new THREE.Vector3(), gripDown: false, gripPressed: false, triggerDown: false, triggerPressed: false });
  /** The right hand at the chest, pointing at the button (or `off` m to the side of it). */
  const hand = (trigger: number, pressed: boolean, off = 0): HandFrame => {
    const grip = new THREE.Vector3(0, 1.2, 0);
    const dir = new THREE.Vector3(off, 1.2, -1).sub(grip).normalize();
    return { tracked: true, grip, ray: new THREE.Ray(grip.clone(), dir), gripDown: false, gripPressed: false, triggerDown: trigger > 0.5, triggerPressed: pressed, trigger };
  };
  const step = (f: HandFrame) => sys.updateXR({ left: idle(), right: f });
  return { button, sys, hand, step };
}

/** The pointer: pressing a switch from a distance, without it ever taking a pedal's trigger. */
describe('pointer ray', () => {
  it('reaches a switch a metre away and presses it on the trigger', () => {
    const { button, sys, hand, step } = setUp();
    expect(CONFIG.interaction.rayLength).toBeGreaterThan(1);
    step(hand(0, false));
    expect(sys.onControl('right')).toBe(button);
    expect(sys.pointing('right')).toBe(true);
    expect(sys.beams[1].visible).toBe(true);
    step(hand(1, true));
    expect(button.presses).toBe(1);
    expect(button.down).toBe(true);
    step(hand(0, false));
    expect(button.down).toBe(false);
  });

  it('leaves the hand free when it points past the switch', () => {
    const { sys, hand, step } = setUp();
    step(hand(0, false, 0.4));
    expect(sys.onControl('right')).toBeNull();
    expect(sys.beams[1].visible).toBe(false);
  });

  it('does not take a trigger that is already pulled (a pedal stays a pedal)', () => {
    const { button, sys, hand, step } = setUp();
    step(hand(0.6, true, 0.4)); // braking, pointing at nothing
    step(hand(0.6, false)); // the hand drifts onto the switch, trigger still held
    expect(sys.onControl('right')).toBeNull();
    expect(button.presses).toBe(0);
    step(hand(0, false)); // let go: now the beam takes it
    expect(sys.onControl('right')).toBe(button);
    expect(button.presses).toBe(0);
  });

  it('is off when the app says so (in the seat, under way)', () => {
    const { button, sys, hand, step } = setUp();
    sys.rayOn = false;
    step(hand(0, false));
    step(hand(1, true));
    expect(sys.onControl('right')).toBeNull();
    expect(button.presses).toBe(0);
  });

  it('does not take the grip: pointing at a switch, the hand can still pull or shift you', () => {
    const { hand, step } = setUp();
    const busy = step(hand(0, false));
    expect(busy.right).toBe(false);
  });
});
