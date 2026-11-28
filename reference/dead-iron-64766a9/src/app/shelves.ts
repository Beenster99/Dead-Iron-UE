import * as THREE from 'three';
import { sight } from './sight';
import { ITEM_NAMES, lockerOf, roomNear, roomOn, storeFloor } from '../view/itemsView';
import { SHELF_BOXES } from '../view/sceneryView';
import { specOf } from '../sim/specs';
import { stowable } from '../sim/items';
import { CONFIG } from '../config';
import { KIT_NAMES, SHELF_KIT, SUPPLY_NAMES } from '../sim/shop';
import { groundHeight } from '../sim/terrain';
import type { ItemKind, KitKind, WorldState } from '../sim/world';
import { SHELF_STOCK, shelfAt, type BarnFrame } from '../world/barnPlan';
import { len2 } from '../core/math';

/**
 * THE SHELVES AND LOADING UP (owner, 19 Nov 2026: "go to a kind of a set of shelves where you
 * have all your rescue equipment, and you should be able to manually load that up"; the rules
 * are sim/shop.ts).
 *
 * The barn's shelves hold the recovery kit and the shed's supplies, and never run out. This is
 * the player's side of them, run before the tools and the kit each frame on foot:
 *   - take one off them: VR, grip it with an empty hand; desktop, look at it and click. It is
 *     paid for, and is then in your hand as any piece of the kit or any can is.
 *   - put one back: VR, let go of it at the shelves; desktop, look at the shelves and click.
 *     Paid back. (A supply let go anywhere but on a truck goes back on them by itself.)
 *   - load a supply on a truck: VR, let go of it over her load floor (her bed, her deck, the
 *     floor behind a car's seats); desktop, look at her load floor and click. She carries it from
 *     then on: let go of, it goes back on her. (The kit's pieces go on her at her kit's own
 *     places, as they always have: app/kitHands.ts.)
 */
type Hand = 'left' | 'right';
interface ShelfHand {
  tracked: boolean;
  pos: THREE.Vector3;
  gripDown: boolean;
  gripPressed: boolean;
}

/**
 * How near a VR hand must be to what stands at a place on the shelves to take one (m: to the box
 * round it all, view/sceneryView.ts `SHELF_BOXES`; else to the place's middle, `REACH`), or to the
 * shelves to put one back. On desktop the look takes a place when it meets that box, grown by `PAD`.
 */
const REACH = 0.38;
const HAND_BOX = 0.1;
const PAD = 0.03;
const BACK_REACH = 1.0;
/** On desktop, how far off the line of your look a thing may be and still be the one looked at (rad), and how far away (m). */
const AIM = 0.1;
const DESK_REACH = 3.2;

export class Shelves {
  /** What a click would do now (desktop), for the prompt. */
  hint: string | null = null;
  private readonly slots: { kind: string; pos: THREE.Vector3 }[];
  /** What each hand held last frame (to see it let go): an item's or a kit piece's id. */
  private readonly had: Record<Hand, { item: string | null; kit: string | null }> = { left: { item: null, kit: null }, right: { item: null, kit: null } };

  constructor(barn: BarnFrame) {
    const y = groundHeight(barn.x, barn.z);
    this.slots = SHELF_STOCK.map((s) => {
      const at = shelfAt(barn, s);
      return { kind: s.kind, pos: new THREE.Vector3(at.x, y + at.y + 0.15, at.z) };
    });
  }

  /** How far a hand at `p` is from what stands at a place (m): to its drawn box, else to its middle less `REACH` (so both compare with `HAND_BOX`). */
  private handOff(sl: { kind: string; pos: THREE.Vector3 }, p: THREE.Vector3): number {
    const box = SHELF_BOXES.get(sl.kind);
    return box ? box.distanceToPoint(p) : sl.pos.distanceTo(p) - REACH + HAND_BOX;
  }

  /** Whether a grip with a hand here would take a thing off the shelves (so it must not also pull you along: App.walkVR). */
  wants(pos: THREE.Vector3): boolean {
    return this.slots.some((sl) => this.handOff(sl, pos) < HAND_BOX);
  }

  /**
   * Each frame on foot. `designOf` finds a truck's drawn frame. Returns the hands whose grip it
   * used (VR) and whether it used the desktop's click.
   */
  update(f: {
    state: WorldState;
    playerId: string;
    inXR: boolean;
    hands: Record<Hand, ShelfHand>;
    camera: THREE.Camera;
    click: boolean;
    /** The left button (a controller's RT) let go: puts down what you carry (desktop's hold to carry: owner, 21 Nov 2026). */
    drop?: boolean;
    designOf: (id: string) => THREE.Object3D | null;
    send: (control: string, value: number, extra: { ref?: string; targetId?: string; args?: number[] }) => void;
  }): { used: boolean; grips: Hand[] } {
    this.hint = null;
    const grips: Hand[] = [];
    let used = false;
    const s = f.state;
    const myItem = (hand?: number) => Object.values(s.items).find((it) => it.place === 'held' && it.holder === f.playerId && (hand === undefined || it.hand === hand));
    const myKit = (hand?: number) => Object.values(s.kit).find((k) => k.place === 'held' && k.holder === f.playerId && (hand === undefined || k.hand === hand));
    const myPart = () => Object.values(s.parts ?? {}).some((o) => o.where === 'held' && o.holder === f.playerId);
    const nearShelf = (p: THREE.Vector3, reach: number) => this.slots.some((sl) => sl.pos.distanceTo(p) < reach);
    const price = (kind: string) => CONFIG.shop.kit[kind] ?? 0;
    const nameOf = (kind: string) => (SHELF_KIT.includes(kind as KitKind) ? `a ${KIT_NAMES[kind as KitKind]}` : SUPPLY_NAMES[kind] ?? kind);

    if (f.inXR) {
      for (const h of ['left', 'right'] as const) {
        const hand = f.hands[h];
        const idx = h === 'left' ? 0 : 1;
        const item = myItem(idx);
        const kit = myKit(idx);
        // Let go this frame of what it held: at the shelves, back on them; over a truck's load floor, a supply goes on her.
        const was = this.had[h];
        if (hand.tracked && !hand.gripDown) {
          if (was.kit && s.kit[was.kit]?.place === 'held' && nearShelf(hand.pos, BACK_REACH)) f.send('kitShelf', 1, { ref: was.kit });
          if (was.item && s.items[was.item]?.place === 'held') {
            const it = s.items[was.item];
            if ((it.shelf || it.stow) && nearShelf(hand.pos, BACK_REACH)) f.send('itemShelf', 1, { ref: it.id });
            else if (stowable(it)) {
              const onto = this.floorUnder(f, hand.pos, it.kind);
              if (onto && onto.slot >= 0) f.send('itemStow', 1, { ref: it.id, targetId: onto.truck, args: [onto.slot] });
            }
          }
        }
        this.had[h] = { item: item?.id ?? null, kit: kit?.id ?? null };
        // Grip by the shelves with an empty hand: one off them.
        if (!hand.tracked || !hand.gripPressed || item || kit) continue;
        let best: { kind: string; pos: THREE.Vector3 } | null = null;
        let bestD = HAND_BOX;
        for (const sl of this.slots) {
          const d = this.handOff(sl, hand.pos);
          if (d < bestD) [best, bestD] = [sl, d];
        }
        if (!best) continue;
        f.send(SHELF_KIT.includes(best.kind as KitKind) ? 'kitNew' : 'itemNew', idx, { ref: best.kind });
        grips.push(h);
      }
      return { used: false, grips };
    }

    // Desktop: what you look at.
    const eye = f.camera.getWorldPosition(new THREE.Vector3());
    const look = f.camera.getWorldDirection(new THREE.Vector3());
    // (Nothing behind what your look meets counts as looked at: app/sight.ts.)
    const off = (p: THREE.Vector3): number => (sight.seen(p) ? look.angleTo(p.clone().sub(eye)) : Infinity);
    const item = myItem();
    const kit = myKit();
    if (!item && !kit && !myPart()) {
      let best: { kind: string; pos: THREE.Vector3 } | null = null;
      // The place whose stock your look meets first (its drawn box), within reach and not behind something.
      const ray = new THREE.Ray(eye, look);
      const hit = new THREE.Vector3();
      const grown = new THREE.Box3();
      let bestD = DESK_REACH;
      for (const sl of this.slots) {
        const box = SHELF_BOXES.get(sl.kind);
        if (!box || !ray.intersectBox(grown.copy(box).expandByScalar(PAD), hit)) continue;
        const d = hit.distanceTo(eye);
        if (d < bestD && sight.seen(hit)) [best, bestD] = [sl, d];
      }
      // (A place with no box drawn: the old way, its middle within `AIM` of the look.)
      let bestA = AIM;
      if (!best)
        for (const sl of this.slots) {
          if (SHELF_BOXES.has(sl.kind) || sl.pos.distanceTo(eye) > DESK_REACH) continue;
          const a = off(sl.pos);
          if (a < bestA) [best, bestA] = [sl, a];
        }
      if (best) {
        this.hint = `Left click: take ${nameOf(best.kind)} off the shelves (£${price(best.kind)})`;
        if (f.click) {
          f.send(SHELF_KIT.includes(best.kind as KitKind) ? 'kitNew' : 'itemNew', 1, { ref: best.kind });
          used = true;
        }
      }
      return { used, grips };
    }
    // Holding one: back on the shelves if you look at them; a supply onto a truck's load floor if you look at that.
    const lookingAtShelves = this.slots.some((sl) => sl.pos.distanceTo(eye) < DESK_REACH && off(sl.pos) < AIM * 2.5);
    if (kit && lookingAtShelves) {
      this.hint = `Left click: put the ${KIT_NAMES[kit.kind]} back on the shelves (£${price(kit.kind)} back)`;
      if (f.drop) {
        f.send('kitShelf', 1, { ref: kit.id });
        used = true;
      }
    } else if (item && stowable(item) && item.kind !== 'welder' && item.kind !== 'grinder') {
      // (Change set 270: anything not a backpack tool goes on her, the bench's things too. Not the welder or
      // the grinder by the click: looked at on her, the click works her metal with them. Q stows them: toolkit `putAway`.)
      if (lookingAtShelves && (item.shelf || item.stow)) {
        this.hint = `Left click: put ${SUPPLY_NAMES[item.kind] ?? 'it'} back on the shelves`;
        if (f.drop) {
          f.send('itemShelf', 1, { ref: item.id });
          used = true;
        }
      } else {
        const onto = this.floorLookedAt(f, eye, look, item.kind);
        if (onto && onto.slot === -2) this.hint = `No room for the ${ITEM_NAMES[item.kind].toLowerCase()} in that locker: try another of hers`;
        else if (onto && onto.slot === -1) this.hint = `No room for the ${ITEM_NAMES[item.kind].toLowerCase()} on her`;
        else if (onto) {
          const t = s.trucks[onto.truck];
          this.hint = t && lockerOf(t.spec, onto.slot) >= 0 ? 'Left click: put it in the locker (she carries it from now on)' : 'Left click: put it on her load floor (she carries it from now on)';
          if (f.drop) {
            f.send('itemStow', 1, { ref: item.id, targetId: onto.truck, args: [onto.slot] });
            used = true;
          }
        }
      }
    }
    return { used, grips };
  }

  /**
   * Where a supply let go at `p` goes on one of the players' trucks: into the open locker the hand
   * is in (its first free place), or, for a truck with no lockers, onto her floor (slot -1). Null:
   * nowhere. (A truck with lockers takes gear only through an open door: owner, 19 Nov 2026.)
   */
  private floorUnder(f: { state: WorldState; designOf: (id: string) => THREE.Object3D | null }, p: THREE.Vector3, kind: ItemKind): { truck: string; slot: number } | null {
    for (const t of Object.values(f.state.trucks)) {
      const d = /^truck-\d+$/.test(t.id) ? f.designOf(t.id) : null;
      if (!d) continue;
      const l = d.worldToLocal(p.clone());
      const lockers = specOf(t).lockers ?? [];
      if (lockers.length) {
        for (let k = 0; k < lockers.length; k++) {
          const [x0, x1, y0, y1, z0, z1] = lockers[k].box;
          const m = 0.2;
          if (!t.lockers?.[k] || l.x < x0 - m || l.x > x1 + m || l.y < y0 - 0.1 || l.y > y1 + 0.4 || l.z < z0 - m || l.z > z1 + m) continue;
          // (Where the hand let it go in the locker: change set 270.)
          const slot = roomNear(f.state, t.id, t.spec, kind, l.x, l.y, l.z, k);
          if (slot >= 0) return { truck: t.id, slot };
        }
        // Anywhere else on her storage (a shut locker, her bed or deck): her first free place in any locker
        // (owner, 20 Nov 2026: "things can not be picked up and dropped into the storage of the trucks").
        const onLocker = lockers.some((L) => l.x > L.box[0] - 0.25 && l.x < L.box[1] + 0.25 && l.y > L.box[2] - 0.15 && l.y < L.box[3] + 0.5 && l.z > L.box[4] - 0.25 && l.z < L.box[5] + 0.25);
        const F = storeFloor(t.spec);
        const onFloor = !!F && Math.abs(l.x) < F.x + 0.15 && l.z > F.z[0] - 0.6 && l.z < F.z[1] + 0.2 && l.y > F.y - 0.3 && l.y < F.y + 1.3;
        if (onLocker || onFloor) return { truck: t.id, slot: onFloor ? roomNear(f.state, t.id, t.spec, kind, l.x, l.y, l.z) : roomOn(f.state, t.id, t.spec, kind) };
        continue;
      }
      const F = storeFloor(t.spec);
      if (F && Math.abs(l.x) < F.x + 0.15 && l.z > F.z[0] - 0.2 && l.z < F.z[1] + 0.2 && l.y > F.y - 0.3 && l.y < F.y + 1.3) return { truck: t.id, slot: roomNear(f.state, t.id, t.spec, kind, l.x, l.y, l.z) };
    }
    return null;
  }

  /**
   * The player's truck the look falls on within reach, and where a supply would go: the open
   * locker looked into (its first free place; -2: it is full), or her floor (-1) if she has no
   * lockers. Null: none.
   */
  private floorLookedAt(f: { state: WorldState; designOf: (id: string) => THREE.Object3D | null }, eye: THREE.Vector3, look: THREE.Vector3, kind: ItemKind): { truck: string; slot: number } | null {
    let best: { truck: string; slot: number; d: number } | null = null;
    for (const t of Object.values(f.state.trucks)) {
      const d = /^truck-\d+$/.test(t.id) ? f.designOf(t.id) : null;
      if (!d || len2(t.pos[0] - eye.x, t.pos[2] - eye.z) > 9) continue;
      // The look in her own frame.
      const o = d.worldToLocal(eye.clone());
      const e = d.worldToLocal(eye.clone().add(look)).sub(o).normalize();
      const ray = new THREE.Ray(o, e);
      const lockers = specOf(t).lockers ?? [];
      if (lockers.length) {
        lockers.forEach((L, k) => {
          if (!t.lockers?.[k]) {
            // (A shut locker looked at: her first free place in any locker.)
            const [x0, x1, y0, y1, z0, z1] = L.box;
            const hit = ray.intersectBox(new THREE.Box3(new THREE.Vector3(x0 - 0.05, y0, z0 - 0.05), new THREE.Vector3(x1 + 0.05, y1 + 0.08, z1 + 0.05)), new THREE.Vector3());
            const k2 = hit ? hit.distanceTo(o) : Infinity;
            if (k2 <= DESK_REACH + 1.5 && (!best || k2 < best.d)) best = { truck: t.id, slot: roomOn(f.state, t.id, t.spec, kind), d: k2 };
            return;
          }
          const [x0, x1, y0, y1, z0, z1] = L.box;
          const hit = ray.intersectBox(new THREE.Box3(new THREE.Vector3(x0, y0, z0), new THREE.Vector3(x1, y1 + 0.05, z1)), new THREE.Vector3());
          const k2 = hit ? hit.distanceTo(o) : Infinity;
          if (k2 > DESK_REACH + 1.5 || (best && k2 >= best.d)) return;
          const hp = o.clone().addScaledVector(e, k2);
          const slot = roomNear(f.state, t.id, t.spec, kind, hp.x, y0, hp.z, k);
          best = { truck: t.id, slot: slot >= 0 ? slot : -2, d: k2 };
        });
        // (Her bed or deck looked at: her first free place in any locker, or her floor when they are full.)
        const Fl = storeFloor(t.spec);
        if (Fl && Math.abs(e.y) > 1e-4) {
          const kf = (Fl.y - o.y) / e.y;
          const hf = o.clone().addScaledVector(e, kf);
          if (kf > 0 && kf <= DESK_REACH + 1.5 && Math.abs(hf.x) < Fl.x && hf.z > Fl.z[0] - 0.6 && hf.z < Fl.z[1] && (!best || kf < (best as { d: number }).d)) best = { truck: t.id, slot: roomNear(f.state, t.id, t.spec, kind, hf.x, Fl.y, hf.z), d: kf };
        }
        continue;
      }
      // Where the look meets her floor's plane.
      const F = storeFloor(t.spec);
      if (!F || Math.abs(e.y) < 1e-4) continue;
      const k = (F.y - o.y) / e.y;
      if (k <= 0 || k > DESK_REACH + 1.5) continue;
      const hit = o.clone().addScaledVector(e, k);
      if (Math.abs(hit.x) < F.x && hit.z > F.z[0] && hit.z < F.z[1] && (!best || k < best.d)) best = { truck: t.id, slot: roomNear(f.state, t.id, t.spec, kind, hit.x, F.y, hit.z), d: k };
    }
    const b = best as { truck: string; slot: number; d: number } | null;
    return b ? { truck: b.truck, slot: b.slot } : null;
  }
}

