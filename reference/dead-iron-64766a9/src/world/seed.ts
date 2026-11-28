/**
 * Which place this game is played in, settled BEFORE the game's code loads (the ground is
 * read once, as the game starts: world/region.ts). The first page (main.ts) fills this in:
 * a seed for a made estate (your own choice, or in a shared game the room's code, so
 * everyone in the room makes the same estate without sending it).
 */
/** (`weather`: how wet the weather is to be, a key of CONFIG.weather.difficulty: the host's choice; a joiner takes the host's weather from the world.) */
export const PLACE: { seed: number | null; biome: string | null; cel: boolean; weather: string | null } = { seed: null, biome: null, cel: true, weather: null };

/** A seed from whatever was typed: a whole number 1..99999 (anything else: null). */
export function seedFrom(text: string | null | undefined): number | null {
  const v = Math.floor(Number(text));
  return text && Number.isFinite(v) && v >= 1 && v <= 99999 ? v : null;
}

/**
 * In a shared game the room's code carries the kind of country too. The first nine kinds are
 * its first figure, 1..9 (`count` kinds in turn while there are nine or fewer). Kinds after the
 * ninth (the maps of their own: the compact glen, Saddell...) have a first figure 0 and are
 * told apart by the SECOND figure: 0 the tenth, 1 the eleventh, and so on. So a joiner makes
 * the host's place from the code alone.
 */
export function biomeIndexOfCode(code: string, count: number): number {
  if (!/^[0-9]/.test(code)) return 0;
  const first = Number(code[0]);
  if (first > 0 || count <= 9) return (first === 0 ? 9 : first - 1) % count;
  return 9 + ((/^[0-9]$/.test(code[1] ?? '') ? Number(code[1]) : 0) % (count - 9));
}

/** A five-figure room code for a host whose country is number `index` of `count`. */
export function roomCodeFor(index: number, count: number, random: () => number = Math.random): string {
  if (index >= 9) {
    // (A code is also the game's number, which is never 0: the last three figures are 001..999.)
    const seconds = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9].filter((d) => d % (count - 9) === index - 9);
    return `0${seconds[Math.floor(random() * seconds.length)]}${String(1 + Math.floor(random() * 999)).padStart(3, '0')}`;
  }
  const firsts = [1, 2, 3, 4, 5, 6, 7, 8, 9].filter((d) => (count > 9 ? d - 1 : (d - 1) % count) === index);
  return `${firsts[Math.floor(random() * firsts.length)]}${String(1 + Math.floor(random() * 9999)).padStart(4, '0')}`;
}
