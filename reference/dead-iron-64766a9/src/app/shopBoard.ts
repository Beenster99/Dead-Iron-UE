import { GEN_KIND, GEN_SET, GEN_SMALL } from '../sim/generator';
import { accessLine } from '../sim/access';
import * as THREE from 'three';
import { CONFIG } from '../config';
import { inStock, placeOf, placesOf } from '../sim/parts';
import { worksOf } from '../view/truck/works';
import { slotOf } from '../sim/catalogue';
import { buyRefusal, CONDITIONS, type BuyCondition, cannotSell, catalogueStock, liveriesOf, money, outOfStock, partPrice, type PartGrade, sellValue, SOLD_KINDS, truckPrice, usedOffer } from '../sim/shop';
import { SPECS } from '../sim/specs';
import { jobName, outTrucks } from '../sim/rewards';
import { classOf, reportOpen } from '../sim/severity';
import type { WorldState } from '../sim/world';
import { BACK, onBackWall, type BarnFrame } from '../world/barnPlan';

/**
 * THE SHOP'S BOARD (owner, 19 Nov 2026: "through the shop, you spawn your vehicles ... a cost
 * ... multiple colours ... fully restored, partially restored ... or a wrecked one ... fully
 * equipped, or ... load that up"; the rules are sim/shop.ts).
 *
 * A painted board on the barn's back wall, as a yard's order board: you read it and point at a
 * line on it, as at a control plate. Not a screen over the game.
 *   desktop  look at a line (the reticle) and click.
 *   VR       point either hand's beam at a line and pull its trigger.
 * Its pages: what you want (a truck, or parts); for a truck, her kind, her colour, how she
 * comes (restored, rough, a wreck) and with her kit or bare; for parts, new, reconditioned or used,
 * whose, and which. A truck bought stands in the barn's first free bay; a part arrives on the
 * pallets by the back wall. This class draws the board and reads what is pointed at; the app
 * sends what is picked.
 */
export type ShopPick = { kind: 'buy'; truck: string; colour: number; condition: BuyCondition; kit: boolean } | { kind: 'order'; truck: string; place: string; grade: PartGrade } | { kind: 'sell'; id: string } | { kind: 'report'; id: string; cls: number };

type Page = 'main' | 'kinds' | 'colours' | 'condition' | 'kit' | 'grade' | 'partKinds' | 'parts' | 'mech' | 'snorkels' | 'fleet' | 'sell' | 'jobs' | 'job';

interface Line {
  text: string;
  note?: string;
  price?: number;
  /** A picture at the line's left: a kind of truck (her thumbnail, `ShopBoard.thumbs`), or a colour's swatch. */
  thumb?: { truck: string } | { colour: number; camo?: [number, number] };
  /** Greyed: it cannot be done now (the note says why). */
  off?: boolean;
  go: () => ShopPick | null;
}

/** Board size (m) and its middle's height above the floor. */
const W = 2.1;
const H = 1.55;
const MID = 1.95;
/** How many parts to a page of the parts list. */
const PER_PAGE = 7;

/** A line on what each kind is good for. */
export const KIND_NOTES: Record<string, string> = {
  ranger: 'The 4x4: a 45 m winch on her bumper, room for all the kit',
  surveyor: 'Six wheels, slow and heavy: a 60 m winch',
  carrier: 'A lorry with a deck: winch a truck up onto it and bring her home',
  drover: 'The wrecker: a crane that lifts and turns, little room for kit',
  scout: 'The little one: light and quick, a small winch',
  wayfarer: 'The wagon: fast on the tracks, a small winch',
  thane: 'The tank: 55 tons on tracks, steers by them; no winch, and no crane here can lift her',
  colossus: 'The heavy tractor: 20 tons, six driven wheels, a straight eight: the pull and the brakes for the low trailer with a tank on her. Too heavy for a light bridge',

  sixty: 'The low trailer: a sixty-ton deck with ramps and a winch, towed by any truck\'s rear hook. Takes a tank. Wants a firm road',
};

export class ShopBoard {
  readonly mesh: THREE.Mesh;
  private readonly canvas = document.createElement('canvas');
  private readonly texture: THREE.CanvasTexture;
  private readonly ray = new THREE.Raycaster();
  private page: Page = 'main';
  /** The truck in trouble being reported on (the 'job' page). */
  private job: string | null = null;
  private truck = '';
  private colour = 0;
  private condition: BuyCondition = 'restored';
  private grade: PartGrade = 'new';
  /** The truck about to be sent away (the 'sell' page). */
  private selling = '';
  /**
   * Each kind's picture, a small canvas, drawn once by the app (App.shopThumbs: each kind's own
   * drawing rendered off screen). None for a kind: a plain panel.
   */
  thumbs: Record<string, HTMLCanvasElement> = {};
  private from = 0;
  private hover = -1;
  private message = '';
  private messageUntil = 0;
  private drawn = '';

  constructor(barn: BarnFrame, floorY: number) {
    this.canvas.width = 1024;
    this.canvas.height = 768;
    this.texture = new THREE.CanvasTexture(this.canvas);
    this.texture.colorSpace = THREE.SRGBColorSpace;
    this.texture.anisotropy = 4;
    // (Lit as a painted board is: it darkens at night with everything else.)
    this.mesh = new THREE.Mesh(new THREE.PlaneGeometry(W, H), new THREE.MeshLambertMaterial({ map: this.texture }));
    const at = onBackWall(barn, BACK.board, 0.17);
    this.mesh.position.set(at.x, floorY + MID, at.z);
    this.mesh.rotation.y = barn.yaw + Math.PI;
    this.mesh.name = 'shopBoard';
    // (A frame round it: dark timber.)
    const frame = new THREE.Mesh(new THREE.BoxGeometry(W + 0.1, H + 0.1, 0.04).translate(0, 0, -0.025), new THREE.MeshLambertMaterial({ color: 0x2b2a24 }));
    this.mesh.add(frame);
  }

  /** Say something on the board's foot for a few seconds (what was bought, or why not). */
  private say(text: string, now: number): void {
    this.message = text;
    this.messageUntil = now + 4;
  }

  private lines(s: WorldState, now: number): { title: string; lines: Line[] } {
    const back = (to: Page, title?: string): Line => ({ text: `‹ ${title ?? 'Back'}`, go: () => ((this.page = to), (this.from = 0), null) });
    const name = (k: string) => (SPECS[k] as { name?: string }).name ?? k;
    const kinds = SOLD_KINDS();
    const grade = this.grade;
    const head = grade === 'used' ? "MR. HUGHES'S" : grade === 'recon' ? 'RECONDITIONED' : 'NEW';
    /**
     * A part's line on the board: its price by the grade chosen. New or reconditioned, it may be out at
     * the makers today (greyed, and the note sends you to Mr. Hughes); used, the note is his, saying
     * what is wrong with the one he has (sim/shop.ts `usedOffer`: the same part comes).
     */
    const order = (k: string, place: string, text: string, said: string, note?: string): Line => {
      const price = partPrice(k, place, grade);
      const used = grade === 'used' ? usedOffer(s, k, place) : null;
      const out = !used && outOfStock(s, k, place);
      return {
        text,
        price,
        off: out,
        note: out ? 'None at the makers today: Mr. Hughes will have one (Used parts)' : (used?.note ?? note),
        go: () => {
          if (out) return this.say('None at the makers today: try Mr. Hughes (Used parts).', now), null;
          if (price > money(s)) return this.say(`Not enough money: it is £${price}.`, now), null;
          this.say(`Ordered: ${grade === 'used' ? 'a used ' : ''}${said}. It is on the pallets.`, now);
          return { kind: 'order', truck: k, place, grade };
        },
      };
    };
    switch (this.page) {
      case 'main':
        return {
          title: 'THE YARD SHOP',
          lines: [
            { text: 'Buy a truck…', note: 'Any kind, any colour: restored, rough, or a wreck to mend', go: () => ((this.page = 'kinds'), null) },
            { text: 'Order parts…', note: "New, reconditioned, or used from Mr. Hughes: they come on the pallets by the wall", go: () => ((this.page = 'grade'), null) },
            { text: 'Your trucks…', note: 'Send one away: she is sold back for half her price, her kit paid back', go: () => ((this.page = 'fleet'), (this.from = 0), null) },
            ...(outTrucks(s).some((t) => t.found) ? [{ text: 'The jobs…', note: 'The trucks in trouble: what each will take, as the scouts reported it', go: () => ((this.page = 'jobs'), null) }] : []),
          ],
        };
      case 'jobs':
        // (Run 2, P6: what the scouts reported of each truck in trouble, and so what to bring.)
        return {
          title: 'THE JOBS',
          lines: [
            ...outTrucks(s)
              .filter((t) => t.found)
              .map((t) => {
                const r = s.reports?.[t.id] ?? 0;
                const c = classOf(r);
                const who = jobName(t.id);
                return {
                  text: `${who[0].toUpperCase()}${who.slice(1)}: ${c ? c.name.toLowerCase() : 'not reported'}`,
                  note: `${c ? `Bring: ${c.bring}` : 'Send someone out to look; report on the yard radio (N; VR: your left wrist), or here'}. ${accessLine(s, t)}`,
                  go: () => {
                    if (!reportOpen(t)) return this.say('She has been moved from where she was found: the report stands.', now), null;
                    this.job = t.id;
                    this.page = 'job';
                    return null;
                  },
                };
              }),
            back('main'),
          ],
        };
      case 'job': {
        const id = this.job ?? '';
        const who = jobName(id);
        const pick = (cls: number) => (): ShopPick | null => {
          this.page = 'jobs';
          this.say(cls ? `Reported: ${who}, ${classOf(cls)?.name.toLowerCase()}.` : `The report on ${who} taken back.`, now);
          return { kind: 'report', id, cls };
        };
        return {
          title: `WHAT WILL ${who.toUpperCase()} TAKE?`,
          lines: [...CONFIG.severity.classes.map((c, k) => ({ text: c.name, note: c.bring, go: pick(k + 1) })), { text: 'Not sure yet', note: 'Take the report back', go: pick(0) }, back('jobs')],
        };
      }
      case 'kinds':
        return {
          title: 'BUY A TRUCK',
          lines: [
            ...kinds.map((k) => ({ text: name(k), note: KIND_NOTES[k] ?? '', price: truckPrice(k, 'wreck', false), thumb: { truck: k }, go: () => ((this.truck = k), (this.page = 'colours'), null) })),
            back('main'),
          ],
        };
      case 'colours':
        return {
          title: `${name(this.truck).toUpperCase()}: HER COLOUR`,
          lines: [...liveriesOf(this.truck).map((l, n) => ({ text: l.name, note: l.camo ? 'In camouflage' : undefined, thumb: { colour: l.colour ?? CONFIG.shop.base[this.truck] ?? 0x6b7252, camo: l.camo as [number, number] | undefined }, go: () => ((this.colour = n), (this.page = 'condition'), null) })), back('kinds')],
        };
      case 'condition': {
        const notes: Record<BuyCondition, [string, string]> = {
          restored: ['Fully restored', 'As new: fresh paint, everything working'],
          rough: ['Runs, but rough', 'Her engine and all she runs on sound; her body her age'],
          wreck: ['A wreck', 'She will not start: find out why, and mend her'],
        };
        return {
          title: `${name(this.truck).toUpperCase()}: HOW SHE COMES`,
          lines: [...CONDITIONS.map((c) => ({ text: notes[c][0], note: notes[c][1], price: truckPrice(this.truck, c, false), go: () => ((this.condition = c), (this.page = 'kit'), null) })), back('colours')],
        };
      }
      case 'kit': {
        const L = CONFIG.kit.loadout[this.truck];
        const SUP: Record<string, string> = { booster: 'booster pack', batteries: 'batteries', jerry: 'diesel', water: 'water', engineOil: 'oil' };
        const KIT: Record<string, string> = { plank: 'planks', shovel: 'shovel', strap: 'strap', rope: 'rope', puller: 'hand winch', bag: 'lifting bag' };
        const list = [...Object.entries(L?.kit ?? {}).map(([k, n]) => `${(n as number) > 1 ? `${n} ` : ''}${KIT[k] ?? k}`), ...(L?.supplies ?? []).map((k) => SUP[k] ?? k), ...(L?.smallGen ? ['small generator'] : [])].join(', ');
        const buy = (kit: boolean) => (): ShopPick | null => {
          const no = buyRefusal(s, this.truck, this.condition, kit);
          if (no) return this.say(no, now), null;
          this.page = 'main';
          this.say(`The ${name(this.truck)} is in the barn.`, now);
          return { kind: 'buy', truck: this.truck, colour: this.colour, condition: this.condition, kit };
        };
        return {
          title: `${name(this.truck).toUpperCase()}: HER KIT`,
          lines: [
            { text: 'With her kit', note: list || 'Her kind carries none', price: truckPrice(this.truck, this.condition, true), go: buy(true) },
            { text: 'Bare', note: 'Load her yourself from the shelves', price: truckPrice(this.truck, this.condition, false), go: buy(false) },
            back('condition'),
          ],
        };
      }
      case 'fleet': {
        // Your trucks (`truck-1`... and those the yard sent out), each with whether she can go now.
        const yours = Object.values(s.trucks).filter((t) => /^truck-\d+$/.test(t.id));
        const shown = yours.slice(this.from, this.from + PER_PAGE - 1);
        const out: Line[] = shown.map((t) => {
          const why = cannotSell(s, t.id);
          return {
            text: `${name(t.spec)} (${t.id.replace('truck-', 'no. ')})`,
            note: why ? `Can't send her away: ${why}` : 'In the barn: send her away',
            price: why ? undefined : sellValue(s, t.id),
            thumb: { truck: t.spec },
            off: !!why,
            go: () => (why ? (this.say(`The ${name(t.spec)}: ${why}.`, now), null) : ((this.selling = t.id), (this.page = 'sell'), null)),
          };
        });
        if (!yours.length) out.push({ text: 'You have no trucks', note: 'Buy one first', off: true, go: () => null });
        if (yours.length > PER_PAGE - 1) out.push({ text: this.from + PER_PAGE - 1 < yours.length ? 'More ›' : '‹ The first of them', go: () => ((this.from = this.from + PER_PAGE - 1 < yours.length ? this.from + PER_PAGE - 1 : 0), null) });
        out.push(back('main'));
        return { title: 'YOUR TRUCKS', lines: out };
      }
      case 'sell': {
        const t = s.trucks[this.selling];
        const why = t ? cannotSell(s, t.id) : 'she has gone';
        if (!t || why) {
          this.page = 'fleet';
          return this.lines(s, now);
        }
        return {
          title: `SEND AWAY THE ${name(t.spec).toUpperCase()}?`,
          lines: [
            {
              text: 'Yes: send her away',
              note: 'She goes; her kit and supplies are paid back',
              price: sellValue(s, t.id),
              thumb: { truck: t.spec },
              go: () => {
                this.page = 'fleet';
                this.say(`The ${name(t.spec)} has gone: £${sellValue(s, t.id).toLocaleString('en-GB')}.`, now);
                return { kind: 'sell', id: t.id };
              },
            },
            back('fleet', 'No, keep her'),
          ],
        };
      }
      case 'grade':
        return {
          title: 'ORDER PARTS',
          lines: [
            { text: 'New parts', note: 'From the makers, when they have them: fresh paint', go: () => ((this.grade = 'new'), (this.page = 'partKinds'), null) },
            { text: 'Reconditioned parts', note: `From the makers too, about ${Math.round((1 - CONFIG.shop.part.recon) * 100)}% cheaper: sound, but they look their age`, go: () => ((this.grade = 'recon'), (this.page = 'partKinds'), null) },
            // (Owner, 24 Nov 2026: a used part needing repair can always be bought.)
            { text: 'Used parts: Mr. Hughes', note: `Off old trucks, about ${Math.round((1 - CONFIG.shop.used.price) * 100)}% cheaper, always one in: his note says what is wrong`, go: () => ((this.grade = 'used'), (this.page = 'partKinds'), null) },
            back('main'),
          ],
        };
      case 'partKinds':
        return {
          title: `${head} PARTS: FOR WHICH?`,
          lines: [
            { text: 'Engine and running gear', note: 'For any truck they fit: a heavy part fits every heavy truck', go: () => ((this.page = 'mech'), (this.from = 0), null) },
            // (Mr. Hughes deals in parts off old trucks: no snorkels, no generators.)
            ...(grade === 'used' ? [] : [{ text: 'Snorkels', note: 'One made for each kind: her engine breathes high up, out of the water', go: () => ((this.page = 'snorkels'), null) }]),
            ...(grade === 'used' ? [] : [{
              // (The field generator: docs/GENERATOR_PLAN.md. Comes dry, its sump full; on wheels, for a truck's bed.)
              text: 'Field generator',
              note: 'A diesel welder-set on wheels: the workshop\'s power out to a wreck. Comes dry',
              price: partPrice(GEN_KIND, GEN_SET, grade),
              go: (): ShopPick | null => {
                const price = partPrice(GEN_KIND, GEN_SET, grade);
                if (price > money(s)) return this.say(`Not enough money: it is £${price}.`, now), null;
                this.say('Ordered: a field generator. It is by the pallets, dry: fill its tank.', now);
                return { kind: 'order', truck: GEN_KIND, place: GEN_SET, grade };
              },
            }]),
            ...(grade === 'used' ? [] : [{
              // (The small generator, change set 283: one button to start, fuel its only upkeep.)
              text: 'Small generator',
              note: 'A compact diesel set you carry: fits in a Scout, one button starts it, runs the welder or the lamp. Comes dry',
              price: partPrice(GEN_KIND, GEN_SMALL, grade),
              go: (): ShopPick | null => {
                const price = partPrice(GEN_KIND, GEN_SMALL, grade);
                if (price > money(s)) return this.say(`Not enough money: it is £${price}.`, now), null;
                this.say('Ordered: a small generator. It is by the pallets, dry: fill its tank.', now);
                return { kind: 'order', truck: GEN_KIND, place: GEN_SMALL, grade };
              },
            }]),
            ...kinds.map((k) => ({ text: `Body: ${name(k)}`, go: () => ((this.truck = k), (this.page = 'parts'), (this.from = 0), null) })),
            back('grade'),
          ],
        };
      case 'snorkels': {
        // (An add-on for each kind that has one made for her: sim/parts.ts `addon`, CONFIG.truck.snorkel.)
        const out: Line[] = kinds
          .filter((k) => placeOf(k, 'snorkel'))
          .map((k) => {
            const top = SPECS[k].snorkel!.head[1];
            const own = worksOf(k).engine.intake[1];
            return order(k, 'snorkel', `Snorkel: ${name(k)}`, `a snorkel for the ${name(k)}`, `Her air taken in ${top.toFixed(1)} m up (her own intake: ${own.toFixed(1)} m)`);
          });
        out.push(back('partKinds'));
        return { title: `${head}: SNORKELS`, lines: out };
      }
      case 'mech': {
        // (The catalogue's parts: sim/shop.ts `catalogueStock`. Each fits every kind named.)
        const all = catalogueStock();
        const shown = all.slice(this.from, this.from + PER_PAGE);
        const out: Line[] = shown.map((c) => order(c.kinds[0], c.slot, c.part.name, `a ${c.part.name.toLowerCase()}`, `Fits: ${c.kinds.map(name).join(', ')}`));
        if (all.length > PER_PAGE) out.push({ text: this.from + PER_PAGE < all.length ? 'More ›' : '‹ The first of them', go: () => ((this.from = this.from + PER_PAGE < all.length ? this.from + PER_PAGE : 0), null) });
        out.push(back('partKinds'));
        return { title: `${head}: ENGINE AND RUNNING GEAR`, lines: out };
      }
      case 'parts': {
        // (Her body's parts: the catalogue's are on the 'mech' page.)
        const all = placesOf(this.truck).filter((p) => inStock(this.truck, p.id) && !slotOf(this.truck, p.id) && !p.addon);
        const shown = all.slice(this.from, this.from + PER_PAGE);
        const out: Line[] = shown.map((p) => order(this.truck, p.id, p.label, `the ${p.label.toLowerCase()}`));
        if (all.length > PER_PAGE) out.push({ text: this.from + PER_PAGE < all.length ? 'More ›' : '‹ The first of them', go: () => ((this.from = this.from + PER_PAGE < all.length ? this.from + PER_PAGE : 0), null) });
        out.push(back('partKinds'));
        return { title: `${head}: ${name(this.truck).toUpperCase()}`, lines: out };
      }
    }
  }

  /**
   * Each frame on foot: `rays` (the desktop's look, or each VR hand's beam, each with whether its
   * click or trigger went down this frame). Returns what was picked, and whether a ray was on the
   * board (so its click is not also used on anything else).
   */
  update(s: WorldState, rays: { ray: THREE.Ray; click: boolean; reach: number }[], now: number): { pick: ShopPick | null; aimed: boolean } {
    const page = this.lines(s, now);
    let row = -1;
    let clicked = false;
    let aimed = false;
    this.mesh.updateMatrixWorld();
    for (const r of rays) {
      this.ray.ray.copy(r.ray);
      this.ray.far = r.reach;
      const hit = this.ray.intersectObject(this.mesh, false)[0];
      if (!hit?.uv) continue;
      aimed = true;
      const k = this.rowAt(1 - hit.uv.y, page.lines.length);
      if (k >= 0) {
        row = k;
        clicked ||= r.click;
      }
    }
    this.hover = row;
    let pick: ShopPick | null = null;
    if (clicked && row >= 0) pick = page.lines[row].go();
    this.draw(s, now);
    return { pick, aimed };
  }

  /** Back to its first page (a new game). */
  reset(): void {
    this.page = 'main';
    this.from = 0;
    this.message = '';
  }

  /** The board's head and foot, as shares of its height. */
  private static readonly HEAD = 0.14;
  private static readonly FOOT = 0.1;

  /** Which line is at `y` down the board (0 its top, 1 its foot), or -1. */
  private rowAt(y: number, n: number): number {
    const top = ShopBoard.HEAD;
    const rowH = (1 - ShopBoard.HEAD - ShopBoard.FOOT) / Math.max(n, 4);
    const k = Math.floor((y - top) / rowH);
    return k >= 0 && k < n ? k : -1;
  }

  private draw(s: WorldState, now: number): void {
    const page = this.lines(s, now);
    const msg = now < this.messageUntil ? this.message : '';
    const purse = money(s);
    const key = `${this.page}|${this.truck}|${this.colour}|${this.condition}|${this.grade}|${this.from}|${this.hover}|${msg}|${purse}|${page.lines.map((l) => `${l.text}${l.note}${l.price}${l.off}`).join()}|${Object.keys(this.thumbs).length}`;
    if (key === this.drawn) return;
    this.drawn = key;
    const g = this.canvas.getContext('2d');
    if (!g) return;
    const Wc = this.canvas.width;
    const Hc = this.canvas.height;
    // A painted board: dark green, cream lettering, a red rule under the head.
    g.fillStyle = '#26362a';
    g.fillRect(0, 0, Wc, Hc);
    g.fillStyle = '#ece4cb';
    g.textBaseline = 'middle';
    g.font = '900 46px "Arial Black", Impact, system-ui, sans-serif';
    g.textAlign = 'left';
    const head = Hc * ShopBoard.HEAD;
    let size = 46;
    while (size > 26 && g.measureText(page.title).width > Wc * 0.62) {
      size -= 2;
      g.font = `900 ${size}px "Arial Black", Impact, system-ui, sans-serif`;
    }
    g.fillText(page.title, 34, head / 2 + 4);
    g.textAlign = 'right';
    g.font = 'bold 34px system-ui, sans-serif';
    g.fillStyle = '#f2d36b';
    g.fillText(`£${purse.toLocaleString('en-GB')}`, Wc - 34, head / 2 + 4);
    g.fillStyle = '#a3261a';
    g.fillRect(28, head - 6, Wc - 56, 5);
    const n = page.lines.length;
    const rowH = (Hc * (1 - ShopBoard.HEAD - ShopBoard.FOOT)) / Math.max(n, 4);
    page.lines.forEach((l, k) => {
      const y = head + k * rowH;
      if (k === this.hover) {
        g.fillStyle = '#f2d36b';
        g.fillRect(22, y + 3, Wc - 44, rowH - 6);
      }
      const ink = l.off ? '#8a8672' : k === this.hover ? '#1d2a1c' : '#ece4cb';
      const soft = k === this.hover ? '#3d4a38' : '#b9b39c';
      // The line's picture: her kind's thumbnail, or the colour's swatch.
      let x0 = 40;
      if (l.thumb) {
        const th = rowH - 12;
        const tw = Math.round(th * 1.6);
        const tx = 34;
        const ty = y + 6;
        if ('truck' in l.thumb) {
          const img = this.thumbs[l.thumb.truck];
          g.fillStyle = '#1b261d';
          g.fillRect(tx, ty, tw, th);
          if (img) g.drawImage(img, tx, ty, tw, th);
        } else {
          g.fillStyle = `#${l.thumb.colour.toString(16).padStart(6, '0')}`;
          g.fillRect(tx, ty, tw, th);
          if (l.thumb.camo) {
            // (Blotches, as her camouflage is.)
            for (let b = 0; b < 9; b++) {
              g.fillStyle = `#${l.thumb.camo[b % 2].toString(16).padStart(6, '0')}`;
              g.beginPath();
              g.ellipse(tx + ((b * 37) % tw), ty + ((b * 23) % th), th * 0.28, th * 0.18, b, 0, Math.PI * 2);
              g.fill();
            }
          }
        }
        g.strokeStyle = '#ece4cb';
        g.lineWidth = 2;
        g.strokeRect(tx, ty, tw, th);
        x0 = tx + tw + 18;
      }
      g.textAlign = 'left';
      g.fillStyle = ink;
      const big = Math.min(36, rowH * 0.42);
      g.font = `bold ${big}px system-ui, sans-serif`;
      g.fillText(l.text, x0, y + (l.note ? rowH * 0.36 : rowH / 2));
      if (l.note) {
        // (A long note, Mr. Hughes's, set smaller to stay on the board.)
        let small = Math.min(24, rowH * 0.28);
        g.font = `${small}px system-ui, sans-serif`;
        while (small > 14 && g.measureText(l.note).width > Wc - x0 - 170) {
          small -= 1;
          g.font = `${small}px system-ui, sans-serif`;
        }
        g.fillStyle = soft;
        g.fillText(l.note, x0, y + rowH * 0.74);
      }
      if (l.price !== undefined) {
        g.textAlign = 'right';
        g.fillStyle = l.off ? '#8a8672' : l.price > purse ? '#c46a5a' : k === this.hover ? '#1d2a1c' : '#f2d36b';
        g.font = `bold ${big}px system-ui, sans-serif`;
        g.fillText(`${this.page === 'kinds' ? 'from ' : ''}£${l.price.toLocaleString('en-GB')}`, Wc - 40, y + rowH / 2);
      }
    });
    // The foot: what was just done, or how to work it.
    g.textAlign = 'center';
    g.font = msg ? 'bold 28px system-ui, sans-serif' : '24px system-ui, sans-serif';
    g.fillStyle = msg ? '#f2d36b' : '#9c967f';
    g.fillText(msg || 'Point at a line and click (VR: point and pull the trigger)', Wc / 2, Hc * (1 - ShopBoard.FOOT / 2));
    this.texture.needsUpdate = true;
  }
}

