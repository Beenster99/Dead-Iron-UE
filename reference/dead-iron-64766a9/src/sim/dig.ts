import { CONFIG } from '../config';
import { len2 } from '../core/math';

/**
 * THE DIG MAP: the ground remembers where wheels have pressed it down.
 *
 * How far the ground has been pressed below the survey's surface, in steps of `unit` m, on a
 * fine square grid (`cell` m: the rut picture's own grid, so the picture is a straight copy
 * of this). It is kept only where wheels have been, in small square tiles made the first
 * time a wheel enters one (64 x 64 points, 8 m square); everywhere else the depth is 0.
 *
 * Beside the depth each point has a second number: how far mud has been PUSHED UP there (the
 * berm either side of a rut: what the wheel pressed out has to go somewhere). A tile is its
 * 4096 depths and then its 4096 berm heights, 8 KB.
 *
 * So that a long day's driving cannot fill the memory, there are at most `maxTiles` tiles:
 * past that, the tile no wheel has touched for longest goes back to surveyed ground (old
 * ruts weather away), and its key goes in `forgot` for the drawing and for other players' copies.
 *
 * What it is for (sim/vehicle.ts): a wheel presses its sinkage into the map as it goes, and
 * reads the map ahead of itself, so ruts stay where they were made, the next wheel or the
 * next pass runs in them, their walls hold the wheels, and the ridge between them is still
 * at its old height for the axles to catch on.
 *
 * It is not part of the world's snapshot (it would be megabytes, 20 times a second). The
 * simulation owns it; in multiplayer the host sends only the new presses (`outbox`), and a
 * player who joins gets the whole map once.
 */
const D = CONFIG.dig;
const N = D.tile;
const KEY = 32768;

export class DigMap {
  private readonly tiles = new Map<number, Uint8Array>();
  private lastKey = NaN;
  private lastTile: Uint8Array | null = null;
  /** Presses since the host last sent them: x and z in centimetres and the depth in units, three numbers each. */
  outbox: number[] = [];
  /** Where the map has changed since the drawing last looked (x, z in metres, two numbers each). */
  touched: number[] = [];
  /** Tiles that have weathered away since anyone last looked (their keys). */
  forgot: number[] = [];
  /** When each tile was last pressed (a count of presses), to find the oldest. */
  private readonly lastPressed = new Map<number, number>();
  private presses = 0;
  /** Counts up each time the map is wiped (a new game), so a copy elsewhere knows to wipe too. */
  epoch = 0;

  private tile(ti: number, tj: number, make: boolean): Uint8Array | null {
    const key = (ti + KEY) * 65536 + (tj + KEY);
    if (key === this.lastKey && (this.lastTile || !make)) return this.lastTile;
    let t = this.tiles.get(key) ?? null;
    if (!t && make) this.tiles.set(key, (t = new Uint8Array(2 * N * N)));
    if (make) this.lastPressed.set(key, this.presses);
    this.lastKey = key;
    this.lastTile = t;
    return t;
  }

  /** Whether any wheel has been within the rectangle x0..x1, z0..z1 (world m): a tile of the map lies on it. Cheap: for the drawing, to skip ground nobody has dug. */
  anyIn(x0: number, z0: number, x1: number, z1: number): boolean {
    if (!this.tiles.size) return false;
    const span = N * D.cell;
    for (let tj = Math.floor(z0 / span - 0.5 / N); tj <= Math.floor(z1 / span + 1 / N); tj++)
      for (let ti = Math.floor(x0 / span - 0.5 / N); ti <= Math.floor(x1 / span + 1 / N); ti++) if (this.tiles.has((ti + KEY) * 65536 + (tj + KEY))) return true;
    return false;
  }

  /** The depth at grid point (i, j), in units (0 where no wheel has been). */
  at(i: number, j: number): number {
    const ti = Math.floor(i / N);
    const tj = Math.floor(j / N);
    const t = this.tile(ti, tj, false);
    return t ? t[(j - tj * N) * N + (i - ti * N)] : 0;
  }

  /** The ground's change of height at grid point (i, j), in units: mud pushed up, less the depth pressed down. */
  private change(i: number, j: number): number {
    const ti = Math.floor(i / N);
    const tj = Math.floor(j / N);
    const t = this.tile(ti, tj, false);
    if (!t) return 0;
    const k = (j - tj * N) * N + (i - ti * N);
    return t[N * N + k] - t[k];
  }

  /**
   * How far the ground's surface at (x, z) now stands above the survey (m; negative in a rut,
   * positive on the mud pushed up beside one), blended between the grid's points. For the
   * drawing, feet, and the chassis. (The wheels read `depthAt`: what has been pressed firm.)
   */
  heightAt(x: number, z: number): number {
    if (!this.tiles.size) return 0;
    const fx = x / D.cell - 0.5;
    const fz = z / D.cell - 0.5;
    const i = Math.floor(fx);
    const j = Math.floor(fz);
    const u = fx - i;
    const v = fz - j;
    return ((this.change(i, j) * (1 - u) + this.change(i + 1, j) * u) * (1 - v) + (this.change(i, j + 1) * (1 - u) + this.change(i + 1, j + 1) * u) * v) * D.unit;
  }

  /** How far the ground at (x, z) has been pressed down (m), blended between the grid's points. */
  depthAt(x: number, z: number): number {
    if (!this.tiles.size) return 0;
    // (Grid point i is at (i + 0.5) x cell: the middle of the rut picture's texel i.)
    const fx = x / D.cell - 0.5;
    const fz = z / D.cell - 0.5;
    const i = Math.floor(fx);
    const j = Math.floor(fz);
    const u = fx - i;
    const v = fz - j;
    return ((this.at(i, j) * (1 - u) + this.at(i + 1, j) * u) * (1 - v) + (this.at(i, j + 1) * (1 - u) + this.at(i + 1, j + 1) * u) * v) * D.unit;
  }

  /**
   * A tyre presses the ground at (x, z) down to `depth` m: every point under its tread is
   * lowered to that if it was higher (ground once pressed does not spring back), tapering
   * off over one grid step at the tread's edge.
   */
  press(x: number, z: number, depth: number): void {
    const units = Math.min(255, Math.round(depth / D.unit));
    if (units <= 0) return;
    const xc = Math.round(x * 100);
    const zc = Math.round(z * 100);
    this.presses++;
    if (this.apply(xc, zc, units)) this.outbox.push(xc, zc, units);
    // Too many tiles: the one longest untouched weathers away.
    while (this.tiles.size > D.maxTiles) {
      let oldest = -1;
      let when = Infinity;
      for (const [key, at] of this.lastPressed) if (at < when) [when, oldest] = [at, key];
      this.forget(oldest);
      this.forgot.push(oldest);
    }
  }

  /**
   * A shovel's stroke at (x, z) (CONFIG.kit.shovel). `fill` false: a spadeful comes out, first
   * off any mud pushed up there, then out of the ground. `fill` true: a spadeful lands, first
   * filling what has been pressed or dug down there, the rest as a heap. Sent to other
   * players with the presses (its depth is told apart by being 1000 or 2000 more).
   */
  spade(x: number, z: number, fill: boolean): void {
    const units = Math.round(CONFIG.kit.shovel.depth / D.unit) + (fill ? 2000 : 1000);
    const xc = Math.round(x * 100);
    const zc = Math.round(z * 100);
    if (this.apply(xc, zc, units)) this.outbox.push(xc, zc, units);
  }

  private applySpade(xc: number, zc: number, code: number): boolean {
    const fill = code >= 2000;
    const units = code - (fill ? 2000 : 1000);
    const cx = xc / 100 / D.cell - 0.5;
    const cz = zc / 100 / D.cell - 0.5;
    const r = CONFIG.kit.shovel.radius / D.cell;
    let changed = false;
    for (let j = Math.ceil(cz - r); j <= Math.floor(cz + r); j++) {
      for (let i = Math.ceil(cx - r); i <= Math.floor(cx + r); i++) {
        const d = len2(i - cx, j - cz) / r;
        // (A rounded patch: all of it at the middle, none at the edge.)
        let amount = Math.round(units * (1 - d * d));
        if (d >= 1 || amount <= 0) continue;
        const ti = Math.floor(i / N);
        const tj = Math.floor(j / N);
        const t = this.tile(ti, tj, true)!;
        const k = (j - tj * N) * N + (i - ti * N);
        // What comes off first: the heap (digging) or the hollow (filling); then the other grows.
        const [first, then] = fill ? [k, N * N + k] : [N * N + k, k];
        const off = Math.min(t[first], amount);
        t[first] -= off;
        amount -= off;
        if (amount > 0 && !t[first]) t[then] = Math.min(255, t[then] + amount);
        changed = true;
      }
    }
    // (The drawing redraws a tread's width round each touched point: a spadeful is wider, so it is told of five.)
    if (changed) {
      const o = CONFIG.kit.shovel.radius * 0.6;
      this.touched.push(xc / 100, zc / 100, xc / 100 - o, zc / 100, xc / 100 + o, zc / 100, xc / 100, zc / 100 - o, xc / 100, zc / 100 + o);
    }
    return changed;
  }

  /** A tile goes back to surveyed ground. */
  forget(key: number): void {
    if (!this.tiles.delete(key)) return;
    this.lastPressed.delete(key);
    this.lastKey = NaN;
    this.lastTile = null;
    this.wiped = true;
  }

  /**
   * The same, from the numbers in an `outbox` (so a copy elsewhere comes out point for point
   * alike). Under the tread the ground goes down to the depth (and any mud pushed up there
   * before is flattened); in a band `bermWidth` wide outside it, on ground not itself
   * pressed, mud is pushed up to `berm` of the depth at the tread's edge, falling to nothing.
   */
  apply(xc: number, zc: number, units: number): boolean {
    if (units >= 1000) return this.applySpade(xc, zc, units);
    const cx = xc / 100 / D.cell - 0.5;
    const cz = zc / 100 / D.cell - 0.5;
    const r = D.tread / D.cell + 1;
    const band = D.bermWidth / D.cell;
    const out = r + band;
    let changed = false;
    for (let j = Math.ceil(cz - out); j <= Math.floor(cz + out); j++) {
      for (let i = Math.ceil(cx - out); i <= Math.floor(cx + out); i++) {
        const dist = len2(i - cx, j - cz);
        if (dist > out) continue;
        const down = Math.round(units * Math.min(1, r - dist));
        const up = dist > r ? Math.round(units * D.berm * (1 - (dist - r) / band)) : 0;
        if (down <= 0 && up <= 0) continue;
        const ti = Math.floor(i / N);
        const tj = Math.floor(j / N);
        const t = this.tile(ti, tj, true)!;
        const k = (j - tj * N) * N + (i - ti * N);
        if (down > 0) {
          if (down > t[k]) {
            t[k] = down;
            changed = true;
          }
          if (t[N * N + k]) {
            t[N * N + k] = 0;
            changed = true;
          }
        } else if (!t[k] && up > t[N * N + k]) {
          t[N * N + k] = up;
          changed = true;
        }
      }
    }
    if (changed) this.touched.push(xc / 100, zc / 100);
    return changed;
  }

  /** Every tile, for a player who has just joined: its key and its numbers. */
  all(): [number, number[]][] {
    return [...this.tiles].map(([key, t]) => [key, Array.from(t)]);
  }

  /** Replaces the map with a copy sent by `all()`. */
  load(tiles: [number, number[]][], epoch: number): void {
    this.clear();
    this.epoch = epoch;
    this.wiped = true;
    for (const [key, t] of tiles) {
      this.tiles.set(key, Uint8Array.from(t));
      this.lastPressed.set(key, 0);
    }
  }

  /** The ground as surveyed again (a new game). */
  clear(): void {
    this.tiles.clear();
    this.lastPressed.clear();
    this.forgot.length = 0;
    this.lastKey = NaN;
    this.lastTile = null;
    this.outbox.length = 0;
    this.touched.length = 0;
    this.epoch++;
    this.wiped = true;
  }
  /** Set when the map is wiped or replaced: the drawing must start its picture again. */
  wiped = false;

  /** How many tiles there are (8 KB each). */
  get size(): number {
    return this.tiles.size;
  }
}
