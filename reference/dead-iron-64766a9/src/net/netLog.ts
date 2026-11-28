/**
 * THE SHARED GAME'S LOG (change set 272; the owner, 27 Nov 2026: trucks and players vanishing in
 * shared games, "loads of multiplayer errors", and none of it reproduced here). What each machine
 * notices of the link and of the world it is sent, in plain words: a truck or a player gone from
 * the host's world, the host's world late or silent, a player who left and why, a truck drawn
 * with almost nothing. The newest lines are on the menu's Debug page (`App.menuLines`), each new
 * one is said on screen for a few seconds, and all go to the console. So the next time something
 * vanishes the game says what it saw, in the headset too.
 */
export interface NetNote {
  /** The page's clock (s) when it was noted. */
  at: number;
  text: string;
}

const MOST = 12;
const lines: NetNote[] = [];
const listeners: ((n: NetNote) => void)[] = [];
/** The same thing is said at most once in this long (s), so a flapping link does not flood the screen. */
const QUIET = 20;
const saidAt = new Map<string, number>();

const clock = (): number => (typeof performance !== 'undefined' ? performance.now() / 1000 : 0);

/** Notes `text`, at most once per `QUIET` s for the same `key` (by default the words themselves). */
export function netNote(text: string, key = text): void {
  const at = clock();
  const was = saidAt.get(key);
  if (was !== undefined && at - was < QUIET) return;
  saidAt.set(key, at);
  const n = { at, text };
  lines.push(n);
  if (lines.length > MOST) lines.shift();
  console.warn(`Dead Iron (shared game): ${text}`);
  for (const f of listeners) f(n);
}

/** The newest notes, oldest first. */
export function netNotes(): readonly NetNote[] {
  return lines;
}

/** Called with each new note (App: says it on screen). */
export function onNetNote(f: (n: NetNote) => void): void {
  listeners.push(f);
}
