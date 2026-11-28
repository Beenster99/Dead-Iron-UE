import { CONFIG } from '../config';
import { BACKPACK, massOf, ownTool, packKg, sizeOf } from '../sim/items';
import { KIT_NAMES, type kitNear } from '../sim/kit';
import type { Stores } from '../sim/stores';
import type { ItemState, KitKind, WorldState } from '../sim/world';
import { ITEM_NAMES } from '../view/itemsView';

/**
 * THE INVENTORY AND THE HOT BAR (owner, 20 Nov 2026: "Need an inventory system for hand held
 * items as there are too many for the tool bar, and a hot bar"). The player's side of the pack
 * (sim/items.ts `packItem`, `unpackItem`).
 *
 * What you carry: the backpack's tools (always to hand), and your pack: the shed's things you
 * have put away, small and medium ones, up to `CONFIG.inventory.packKg` (22 Nov 2026: sizes and
 * weights, sim/items.ts `sizeOf`, `massOf`). Large things (a jerry can, the batteries, the jack)
 * are carried in the hands only.
 *
 * The hot bar (desktop): eight keys (2 3, 5 to 9, 0; 1 empties your hands and 4 is the drone's,
 * change set 281), each holding one thing: a tool, or a thing from your pack. It starts as the tools in their
 * old order; what is on each key is yours to change, and kept in this browser (`deadiron.hotbar`).
 * A key takes its thing in hand, or puts it away if it is in hand already.
 *
 * The inventory panel (Tab on foot; a touchscreen's Pack button): everything you carry, as
 * PICTURES of the things (owner: "more graphical ... the pictures of the 3D models": `icons`,
 * made by the app from each thing's model, App.itemIcon): the belt (the hot bar's keys), the
 * tools, the backpack with its weight, what is in your hands. W / S (or A / D, the arrows, the
 * mouse wheel) move along it; Enter (or a click, or a tap on a
 * line) takes the thing in hand. Open, the mouse is let go (change set 295): point at a tile and
 * click it, and the panel shuts with the mouse back on the view; a hot bar key puts the thing on that key; Tab or Esc shuts it.
 *
 * Her kit (owner, 22 Nov 2026: "getting it out the truck is hard"; CONFIG.kit.list): standing by
 * a truck, the panel shows her recovery kit too, a picture of each kind with how many she has;
 * taking one puts it in your hands (the app sends `kitTake`), with the panel shut so you can carry
 * it straight off. Kit in your hands shows there; taking it again puts it back on her.
 */
const KEY = 'deadiron.hotbar';

/**
 * The paper map, carried by every player (owner, 21 Nov 2026: "the maps should also be a hand
 * held tool that the player can open from their inventory or hot bar"): your own, not a thing in
 * the world (nobody else's hands want it), so not in the simulation, as the drone is not. Its ref
 * on the hot bar and in the panel; P takes it in hand or puts it away.
 */
export const MAP_REF = 'map';

/** What is on a hot bar key: a backpack tool by its kind, a thing in the pack by its id, or nothing. */
export type HotEntry = string | null;

/** A line in the panel: a tool (by kind) or a thing in your pack (by id). */
export interface CarryLine {
  ref: string;
  /** Its kind (for its picture), or the map's ref. */
  kind: string;
  name: string;
  tool: boolean;
  inHand: boolean;
  /** What it weighs (kg; a tool or the map: 0, not reckoned). */
  kg: number;
  size: 'small' | 'medium' | 'large';
  /** A piece of the recovery kit (`ref` is `kit:<id>`, `kind` `kit:<kind>`): in your hands, or on the truck beside you. */
  kit?: boolean;
  /** On the truck beside you (docs/RESCUE_KIT_EASE_PLAN.md 6.3, I2): which of her stores it is in (`ref` `kit:`, `stow:<item>` or `part:<part>`). */
  store?: 'kit' | 'supply' | 'equipment' | 'part';
}

/** A piece of kit's weight (kg). */
function kitKg(kind: KitKind): number {
  return (CONFIG.kit as unknown as Record<string, { mass?: number } | undefined>)[kind]?.mass ?? 0;
}

export class Inventory {
  /** The hot bar, key by key (as `CONFIG.inventory.hotbar`). */
  hot: HotEntry[];
  open = false;
  private at = 0;
  private readonly panel: HTMLDivElement;
  private drawn = '';
  /** A line tapped on a touchscreen this frame (its ref), to take in hand. */
  private tapped: string | null = null;
  /** The map in your hand (app/toolkit.ts keeps it: it is not in the world). */
  mapInHand = false;
  /** Each kind's picture (a data URL), made by the app from its model as it can (App.itemIcon). */
  icons: Record<string, string> = {};
  /** The last refusal to say (a thing too big for the belt), for the app to show. */
  said: string | null = null;
  /** The truck beside you and her kit (sim/kit.ts `kitNear`; set by the app each frame), and her name. */
  kitList: ReturnType<typeof kitNear> = null;
  /** Everything else she carries: her stowed supplies, equipment and parts (sim/stores.ts; set by the app each frame). */
  stores: Stores | null = null;
  kitTruckName = '';

  /** The hot bar key a thing is on (its ref: a tool by its kind), as the key's figure; '' if on none. */
  keyFor(ref: string): string {
    const k = this.hot.indexOf(ref);
    return k >= 0 ? CONFIG.inventory.hotbar[k].replace('Digit', '') : '';
  }

  constructor() {
    const n = CONFIG.inventory.hotbar.length;
    let saved: HotEntry[] | null = null;
    try {
      const raw = JSON.parse(localStorage.getItem(KEY) ?? 'null');
      if (Array.isArray(raw) && raw.length === n) saved = raw.map((r) => (typeof r === 'string' ? r : null));
    } catch {
      /* no storage */
    }
    this.hot = saved ?? Array.from({ length: n }, (_, k) => BACKPACK[k] ?? null);
    this.panel = document.createElement('div');
    this.panel.id = 'inventory';
    this.panel.style.cssText = 'position:fixed;left:50%;top:50%;transform:translate(-50%,-50%);display:none;min-width:340px;max-width:min(92vw,880px);max-height:80vh;overflow:auto;padding:12px 14px;border-radius:10px;background:rgba(16,20,15,0.9);border:1px solid rgba(207,230,176,0.4);font:14px system-ui,sans-serif;color:#e8ead8;z-index:7';
    this.panel.addEventListener('pointerdown', (e) => {
      const row = (e.target as HTMLElement).closest('[data-ref]') as HTMLElement | null;
      if (row) this.tapped = row.dataset.ref ?? null;
    });
    // (The free mouse over a tile: that tile is the one at the cursor, so a hot bar key puts it on that key.)
    this.panel.addEventListener('pointermove', (e) => {
      const row = (e.target as HTMLElement).closest('[data-ref]') as HTMLElement | null;
      this.hovered = row?.dataset.ref ?? null;
    });
    this.panel.addEventListener('pointerleave', () => (this.hovered = null));
    // (A click on the world outside the panel takes the mouse back: the panel shuts.)
    document.addEventListener('pointerlockchange', () => {
      if (this.open && document.pointerLockElement && document.pointerLockElement === this.lockedOn) this.close(false);
    });
    document.body.appendChild(this.panel);
  }

  /** The tile under the free mouse (its ref). */
  private hovered: string | null = null;
  /** What had the mouse captured when the panel opened (the game's canvas), to give it back to on shutting. */
  private lockedOn: Element | null = null;

  /**
   * The panel opened or shut (owner, 28 Nov 2026: "I prefer that you get your mouse or a pointer
   * so you can just pick things"): open, the mouse is let go so a tile is clicked where it is;
   * shut, the mouse goes back to the view if it had it (a touchscreen never had it).
   */
  private opened(now: boolean): void {
    if (now) {
      this.lockedOn = document.pointerLockElement;
      this.hovered = null;
      if (this.lockedOn) {
        try {
          document.exitPointerLock?.();
        } catch {
          /* none */
        }
      }
    } else if (this.lockedOn) {
      const el = this.lockedOn as HTMLElement;
      this.lockedOn = null;
      if (document.pointerLockElement !== el) {
        try {
          // (Refused after Esc, which is no gesture: then the next click on the view takes it.)
          (el.requestPointerLock?.() as unknown as Promise<void> | undefined)?.catch?.(() => {});
        } catch {
          /* the next click takes it */
        }
      }
    }
  }

  /** Shut (in a cab, flying the drone, in VR; `relock`: give the mouse back to the view). */
  close(relock = true): void {
    if (this.open && relock) this.opened(false);
    else this.lockedOn = null;
    this.open = false;
    this.panel.style.display = 'none';
  }

  private save(): void {
    try {
      localStorage.setItem(KEY, JSON.stringify(this.hot));
    } catch {
      /* no storage */
    }
  }

  /** Everything the player carries: the backpack's tools, then their pack. */
  lines(s: WorldState, playerId: string): CarryLine[] {
    const held = (it: ItemState | undefined) => !!it && it.place === 'held' && it.holder === playerId;
    const tools: CarryLine[] = BACKPACK.map((k) => ({ ref: k as string, kind: k as string, name: ITEM_NAMES[k], tool: true, inHand: held(s.items[ownTool(s, playerId, k)]), kg: 0, size: sizeOf(k) }));
    tools.push({ ref: MAP_REF, kind: MAP_REF, name: 'The map', tool: true, inHand: this.mapInHand, kg: 0, size: 'small' });
    const pack = Object.values(s.items)
      .filter((it) => (it.place === 'packed' || (it.place === 'held' && !BACKPACK.includes(it.kind))) && it.holder === playerId)
      .sort((a, b) => (a.id < b.id ? -1 : 1))
      .map((it) => ({ ref: it.id, kind: it.kind as string, name: ITEM_NAMES[it.kind] + (it.amount > 0 && /jerry|water|engineOil/.test(it.kind) ? ` (${it.amount.toFixed(1)} l)` : ''), tool: false, inHand: it.place === 'held', kg: massOf(it), size: sizeOf(it.kind) }));
    // Kit in your hands, and the truck's beside you.
    const kitHeld = Object.values(s.kit ?? {})
      .filter((k) => k.place === 'held' && k.holder === playerId)
      .map((k) => ({ ref: `kit:${k.id}`, kind: `kit:${k.kind}`, name: KIT_NAMES[k.kind], tool: false, inHand: true, kg: kitKg(k.kind), size: 'large' as const, kit: true }));
    const kitHers: CarryLine[] = (this.kitList?.kinds ?? []).map((k) => ({ ref: `kit:${k.id}`, kind: `kit:${k.kind}`, name: KIT_NAMES[k.kind] + (k.count > 1 ? ` \u00d7${k.count}` : ''), tool: false, inHand: false, kg: kitKg(k.kind), size: 'large' as const, kit: true, store: 'kit' }));
    // Her stowed things (supplies, equipment, a part such as the batteries), and the loose parts on her floor.
    for (const it of this.stores?.items ?? []) {
      const x = s.items[it.id];
      if (!x) continue;
      kitHers.push({ ref: `stow:${it.id}`, kind: it.kind, name: ITEM_NAMES[it.kind] + (x.amount > 0 && /jerry|water|engineOil/.test(it.kind) ? ` (${x.amount.toFixed(1)} l)` : ''), tool: false, inHand: false, kg: massOf(x), size: sizeOf(it.kind), kit: true, store: it.cat === 'tool' ? 'equipment' : it.cat });
    }
    for (const o of this.stores?.parts ?? []) kitHers.push({ ref: `part:${o.id}`, kind: `part:${o.kind}|${o.place}`, name: o.label, tool: false, inHand: false, kg: o.kg, size: 'large', kit: true, store: 'part' });
    // (In the order the panel shows them: in your hands, the truck's kit beside you, the tools, the backpack.)
    return [...pack.filter((l) => l.inHand), ...kitHeld, ...kitHers, ...tools, ...pack.filter((l) => !l.inHand)];
  }

  /** The thing on hot bar key `k` (0-based), if it is still yours to take (a pack thing used up or put on a truck is not). */
  entry(s: WorldState, playerId: string, k: number): string | null {
    const ref = this.hot[k];
    if (!ref) return null;
    if (BACKPACK.includes(ref as never) || ref === MAP_REF) return ref;
    const it = s.items[ref];
    return it && it.holder === playerId && (it.place === 'packed' || it.place === 'held') ? ref : null;
  }

  /** What the key's label says (`n`: the key's own name). */
  label(s: WorldState, playerId: string, k: number): string {
    const ref = this.entry(s, playerId, k);
    if (!ref) return '';
    if (ref === MAP_REF) return 'Map';
    return BACKPACK.includes(ref as never) ? ITEM_NAMES[ref as keyof typeof ITEM_NAMES] : ITEM_NAMES[s.items[ref].kind];
  }

  /**
   * Each frame on foot (desktop): the panel's keys. Returns a thing to take in hand (its ref), if
   * one was picked; `assign`: the hot bar key pressed this frame (0-based), which, with the panel
   * open, puts the line at the cursor on that key instead of taking anything.
   */
  update(s: WorldState, playerId: string, keys: { toggle: boolean; up: boolean; down: boolean; take: boolean; shut: boolean; assign: number }): { take: string | null; assigned: boolean } {
    const was = this.open;
    if (keys.toggle) this.open = !this.open;
    if (keys.shut) this.open = false;
    if (this.open !== was) this.opened(this.open);
    const lines = this.lines(s, playerId);
    let take: string | null = null;
    let assigned = false;
    if (this.tapped) {
      take = this.tapped;
      this.tapped = null;
    }
    if (this.open) {
      const over = this.hovered ? lines.findIndex((l) => l.ref === this.hovered) : -1;
      if (over >= 0) this.at = over;
      this.at = Math.max(0, Math.min(lines.length - 1, this.at + (keys.down ? 1 : 0) - (keys.up ? 1 : 0)));
      // (A tile tapped or clicked is the one meant, before the line at the cursor.)
      if (keys.take && lines[this.at] && !take) take = lines[this.at].ref;
      // (A thing picked with the mouse is in your hands: the panel shuts and the mouse goes back to the view.)
      if (take && this.lockedOn) this.close();
      if (keys.assign >= 0 && lines[this.at]) {
        const line = lines[this.at];
        // The hot bar is the BELT: a tool, the map, or a small thing (docs/CONTROLS_PLAN.md 15).
        if (line.kit) this.said = `The ${line.name.replace(/ \u00d7\d+$/, '').toLowerCase()} is carried in your hands, not on the belt`;
        else if (!line.tool && line.size !== 'small') this.said = `Too big for the belt: the ${line.name.toLowerCase()} ${line.size === 'large' ? 'is carried in your hands' : 'stays in the backpack'}`;
        else {
          // (A thing on one key only: off any other key it was on.)
          this.hot = this.hot.map((r) => (r === line.ref ? null : r));
          this.hot[keys.assign] = line.ref;
          this.save();
        }
        assigned = true;
      }
    }
    this.draw(lines, packKg(s, playerId));
    return { take, assigned };
  }

  private draw(lines: CarryLine[], kg: number): void {
    this.panel.style.display = this.open ? 'block' : 'none';
    if (!this.open) return;
    const keyOf = (ref: string): string => {
      const k = this.hot.indexOf(ref);
      return k >= 0 ? CONFIG.inventory.hotbar[k].replace('Digit', '') : '';
    };
    const key = `${this.at}|${kg.toFixed(1)}|${this.kitTruckName}|${Object.keys(this.icons).length}|${lines.map((l) => `${l.ref}${l.inHand}${l.name}${keyOf(l.ref)}`).join()}`;
    if (key === this.drawn) return;
    this.drawn = key;
    const I = CONFIG.inventory;
    // A tile: the thing's picture, its key on the belt, its name, its weight.
    const tile = (l: CarryLine) => {
      const i = lines.indexOf(l);
      const pic = this.icons[l.kind] ? `<img src="${this.icons[l.kind]}" style="width:64px;height:64px;display:block;margin:0 auto" draggable="false">` : `<div style="width:64px;height:64px;margin:0 auto;display:flex;align-items:center;justify-content:center;font-size:26px;color:#8a8672">${l.kind === MAP_REF ? '\u{1F5FA}' : '\u2026'}</div>`;
      const ring = i === this.at ? '#f2d36b' : l.inHand ? '#cfe6b0' : 'rgba(207,230,176,0.25)';
      return `<div data-ref="${l.ref}" title="${l.name}" style="position:relative;width:86px;padding:4px 3px;border-radius:8px;cursor:pointer;text-align:center;background:${i === this.at ? 'rgba(86,96,52,0.92)' : 'rgba(255,255,255,0.05)'};border:2px solid ${ring}">${pic}${keyOf(l.ref) ? `<b style="position:absolute;left:5px;top:3px;color:#f2d36b">${keyOf(l.ref)}</b>` : ''}${l.inHand ? '<span style="position:absolute;right:5px;top:3px;font-size:10px;color:#cfe6b0">hand</span>' : ''}<div style="font-size:11px;line-height:1.15;height:26px;overflow:hidden">${l.name}</div>${l.kg ? `<div style="font-size:10px;color:#b9b39c">${l.kg < 10 ? l.kg.toFixed(1) : l.kg.toFixed(0)} kg</div>` : ''}</div>`;
    };
    const row = (ls: CarryLine[], empty: string) => `<div style="display:flex;flex-wrap:wrap;gap:6px">${ls.length ? ls.map(tile).join('') : `<div style="padding:6px 8px;color:#8a8672">${empty}</div>`}</div>`;
    const tools = lines.filter((l) => l.tool);
    const hands = lines.filter((l) => !l.tool && l.inHand);
    const pack = lines.filter((l) => !l.tool && !l.inHand && !l.kit);
    const hers = lines.filter((l) => l.kit && !l.inHand);
    const share = Math.min(1, kg / I.packKg);
    const bar = `<div style="height:8px;border-radius:4px;background:rgba(255,255,255,0.12);margin:4px 0 6px"><div style="height:8px;border-radius:4px;width:${(share * 100).toFixed(0)}%;background:${share > 0.9 ? '#d0703a' : '#9fbf6a'}"></div></div>`;
    const head = (t: string) => `<div style="color:#b9b39c;margin:10px 0 4px">${t}</div>`;
    // (A heading in its category's colour, I4: the same colours as the barn's shelf tags.)
    const chip = (c: keyof typeof I.colours, t: string) => `<div style="margin:10px 0 4px;display:flex;align-items:center;gap:6px"><span style="width:10px;height:10px;border-radius:2px;background:${I.colours[c]}"></span><span style="color:${I.colours[c]}">${t}</span></div>`;
    this.panel.innerHTML =
      `<div style="font-weight:800;letter-spacing:1px;margin-bottom:2px">WHAT YOU CARRY</div>` +
      head('In your hands') +
      row(hands, 'Nothing') +
      (this.kitList
        ? head(`On the ${this.kitTruckName} (a click takes it in your hands; Q puts it back on her)`) +
          chip('kit', 'Her recovery kit') +
          row(hers.filter((l) => l.store === 'kit'), 'Nothing: her kit is all out') +
          (['supply', 'equipment', 'part'] as const)
            .map((c) => {
              const ls = hers.filter((l) => l.store === c);
              return ls.length ? chip(c, c === 'supply' ? 'Her supplies' : c === 'equipment' ? 'Her equipment' : 'Parts she carries') + row(ls, '') : '';
            })
            .join('')
        : '') +
      chip('tool', 'Tools (the belt: a hot bar key puts a tool or a small thing on that key)') +
      row(tools, '') +
      head(`Backpack: ${kg.toFixed(1)} of ${I.packKg} kg (small and medium things; large ones are carried in your hands)`) +
      bar +
      row(pack, 'Empty: put a thing away (Q) and it goes in here') +
      `<div style="color:#9c967f;margin-top:10px;font-size:12px">Click a thing: take it · point at one and press a hot bar key (2 3 5 6 7 8 9 0): put it on that key · W / S, the wheel and Enter work too · Tab: shut</div>`;
  }
}
