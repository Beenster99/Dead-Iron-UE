import { APP_BUILD } from './build';
import { CONFIG } from './config';
import { biomeIndexOfCode, PLACE, roomCodeFor, seedFrom } from './world/seed';
import { applyTier, chooseTier, detectTier, isTier, TIERS } from './tier';

/**
 * The landing page: your name, then start. The game itself loads after the choice (so the
 * page appears at once, and three.js stays cached between visits).
 *
 * On your own; or host a room for friends (three trucks in the yard, a five-figure code on
 * screen for them to type); or join theirs by its code. Multiplayer is Workboat World's:
 * peer to peer, the host's game the real one.
 *
 * `?solo=1` starts straight away (the headless checks use it), `?host=1` hosts, `?join=12345`
 * joins; `?name=` sets the name.
 *
 * The tick box is for testing the driving without the mending: every truck starts with
 * nothing wrong, warm and full (the tests' `healthy` truck). It is the host's choice in a
 * shared game. (`?fault=sound` in the address does the same.)
 */
const NAME_KEY = 'deadiron.name';
/** The testing tick box ("a truck with nothing wrong with her"), remembered between visits. */
const WORKING_KEY = 'deadiron.workingTruck';
/** The voice chat tick box: off until you tick it (it asks for the microphone), then remembered. */
const VOICE_KEY = 'deadiron.voice';
/** The last estate number played on your own, offered again. */
const SEED_KEY = 'deadiron.seed';
/** The kind of country last chosen. */
const BIOME_KEY = 'deadiron.biome';
// (W4: and 'any', the country by the estate number. A room code's first figure carries which, of these.)
const BIOME_IDS = [...Object.keys(CONFIG.biomes), 'any'];

// Arriving already in VR from another page (where the browser supports WebXR navigation):
// the browser says so with `sessiongranted`, long before the game is ready, so it is noted
// here and the Enter VR button pressed once it exists. (The pattern from Workboat World.)
let xrGranted = false;
const enterGrantedVR = (): void => {
  if (!xrGranted) return;
  const app = (window as unknown as { app?: { renderer: { xr: { isPresenting: boolean } } } }).app;
  const button = document.getElementById('VRButton');
  if (!app || !button) return;
  setTimeout(() => {
    if (!app.renderer.xr.isPresenting) button.click();
  }, 600);
};
(navigator as Navigator & { xr?: EventTarget }).xr?.addEventListener?.('sessiongranted', () => {
  xrGranted = true;
  enterGrantedVR();
});

const menu = document.getElementById('menu')!;
const nameEl = document.getElementById('name') as HTMLInputElement;
const note = document.getElementById('note')!;
const workingEl = document.getElementById('working') as HTMLInputElement;
const richEl = document.getElementById('rich') as HTMLInputElement;
const timeEl = document.getElementById('time') as HTMLSelectElement;
const truckEl = document.getElementById('truck') as HTMLSelectElement;
const voiceEl = document.getElementById('voice') as HTMLInputElement;
const seedEl = document.getElementById('seed') as HTMLInputElement;
const celEl = document.getElementById('cel') as HTMLInputElement;
const softEl = document.getElementById('soft') as HTMLInputElement;
const biomeEl = document.getElementById('biome') as HTMLSelectElement;
// How wet the weather is to be (CONFIG.weather.difficulty; sim/weather.ts): `?weather=` overrides it.
const weatherEl = document.getElementById('weather') as HTMLSelectElement;
for (const [id, d] of Object.entries(CONFIG.weather.difficulty)) weatherEl.add(new Option(d.label, id));
weatherEl.value = CONFIG.weather.start;
// The quality tier (CONFIG.tiers, src/tier.ts): by the device unless chosen here; `?tier=` overrides both.
const tierEl = document.getElementById('tier') as HTMLSelectElement;
tierEl.add(new Option(`Chosen by the device (this one: ${CONFIG.tiers[detectTier(navigator.userAgent, navigator.maxTouchPoints ?? 0)].label})`, ''));
for (const id of TIERS) tierEl.add(new Option(CONFIG.tiers[id].label, id));
for (const id of BIOME_IDS) biomeEl.add(new Option(id === 'any' ? 'By the estate number (sometimes two mixed)' : CONFIG.biomes[id as keyof typeof CONFIG.biomes].label, id));
document.getElementById('build')!.textContent = `build ${APP_BUILD}`;
try {
  nameEl.value = localStorage.getItem(NAME_KEY) ?? '';
  workingEl.checked = localStorage.getItem(WORKING_KEY) === '1';
  voiceEl.checked = localStorage.getItem(VOICE_KEY) === '1';
  // (The cel-shaded look is the game's look (owner, 11 Nov 2026): on unless it was turned off here since then.)
  celEl.checked = localStorage.getItem('deadiron.plainLook') !== '1';
  // (The bendable bodywork: as the menu's switch was last left, change set 210; on unless turned off.)
  softEl.checked = localStorage.getItem('deadiron.soft') !== 'off';
  timeEl.value = localStorage.getItem('deadiron.time') ?? 'cycle';
  // (Since the barn and its shop, 19 Nov 2026: none by default; you buy them there.)
  truckEl.value = localStorage.getItem('deadiron.startTruck') ?? '';
  richEl.checked = localStorage.getItem('deadiron.rich') === '1';
  if (!timeEl.value) timeEl.value = 'cycle';
  seedEl.value = localStorage.getItem(SEED_KEY) ?? '';
  const was = localStorage.getItem(BIOME_KEY);
  if (was && (BIOME_IDS as string[]).includes(was)) biomeEl.value = was;
  const weatherWas = localStorage.getItem('deadiron.weather');
  if (weatherWas && weatherWas in CONFIG.weather.difficulty) weatherEl.value = weatherWas;
  const tierWas = localStorage.getItem('deadiron.tier');
  if (isTier(tierWas)) tierEl.value = tierWas;
} catch {
  /* no storage */
}

async function begin(mode: 'solo' | 'host' | 'join' = 'solo', code?: string): Promise<void> {
  const name = nameEl.value.trim().slice(0, 16) || 'Driver';
  try {
    localStorage.setItem(NAME_KEY, name);
    localStorage.setItem(WORKING_KEY, workingEl.checked ? '1' : '0');
    localStorage.setItem(VOICE_KEY, voiceEl.checked ? '1' : '0');
    localStorage.setItem('deadiron.plainLook', celEl.checked ? '0' : '1');
    localStorage.setItem('deadiron.soft', softEl.checked ? 'on' : 'off');
    localStorage.setItem('deadiron.time', timeEl.value);
    localStorage.setItem('deadiron.startTruck', truckEl.value);
    localStorage.setItem('deadiron.rich', richEl.checked ? '1' : '0');
    localStorage.setItem('deadiron.weather', weatherEl.value);
    if (tierEl.value) localStorage.setItem('deadiron.tier', tierEl.value);
    else localStorage.removeItem('deadiron.tier');
  } catch {
    /* no storage */
  }
  // The estate, settled before the game's code loads (the ground is read once, as it starts):
  // on your own, the number in the box (or a new one); in a shared game, the room's code, so
  // everyone in the room makes the same estate. A host's room code is chosen here for that.
  PLACE.cel = celEl.checked;
  {
    const w = new URLSearchParams(location.search).get('weather');
    PLACE.weather = w && w in CONFIG.weather.difficulty ? w : weatherEl.value;
  }
  // The quality tier's settings, laid on before any of the game's drawing is made (drawing only: players on different tiers share one game).
  applyTier(chooseTier());
  // The kind of country: yours to choose on your own or as host (`?biome=` in the address
  // overrides the box); a host's code carries it in its first figure, and a joiner reads it from there.
  const asked = new URLSearchParams(location.search).get('biome');
  const chosen = asked && (BIOME_IDS as string[]).includes(asked) ? asked : biomeEl.value;
  if (mode === 'host') code = roomCodeFor(Math.max(0, (BIOME_IDS as string[]).indexOf(chosen)), BIOME_IDS.length);
  PLACE.biome = mode === 'join' ? BIOME_IDS[biomeIndexOfCode(code ?? '1', BIOME_IDS.length)] : chosen;
  try {
    if (mode !== 'join') localStorage.setItem(BIOME_KEY, chosen);
  } catch {
    /* no storage */
  }
  PLACE.seed = mode === 'solo' ? (seedFrom(new URLSearchParams(location.search).get('seed')) ?? seedFrom(seedEl.value) ?? 1 + Math.floor(Math.random() * 99999)) : seedFrom(code);
  try {
    if (mode === 'solo') localStorage.setItem(SEED_KEY, String(PLACE.seed));
  } catch {
    /* no storage */
  }
  note.textContent = mode === 'join' ? 'Joining...' : mode === 'host' ? 'Opening a room and making its estate...' : `Making estate ${PLACE.seed}...`;
  try {
    const { App } = await import('./app/App');
    // The bendable bodywork (sim/softBody.ts `SOFT`, the menu's Debug switch): the box, or off with `?soft=off` (not kept).
    if (new URLSearchParams(location.search).get('soft') === 'off') (await import('./sim/softBody')).SOFT.on = false;
    const app = await App.create(document.body, { name, mode, code, working: workingEl.checked, rich: richEl.checked, time: timeEl.value as 'cycle' | 'day' | 'night', truck: truckEl.value, voice: voiceEl.checked || new URLSearchParams(location.search).has('voice') });
    menu.remove();
    app.start();
    (window as unknown as { app: typeof app }).app = app;
    enterGrantedVR();
  } catch (e) {
    note.textContent = `Couldn't start: ${e instanceof Error ? e.message : String(e)}`;
  }
}

document.getElementById('solo')!.addEventListener('click', () => void begin());
document.getElementById('host')!.addEventListener('click', () => void begin('host'));
const codeEl = document.getElementById('code') as HTMLInputElement;
document.getElementById('join')!.addEventListener('click', () => {
  const code = codeEl.value.trim();
  if (!/^\d{5}$/.test(code)) {
    note.textContent = 'A room code is five figures.';
    return;
  }
  void begin('join', code);
});
const params = new URLSearchParams(location.search);
if (params.has('name')) nameEl.value = params.get('name') ?? nameEl.value;
if (params.has('solo')) void begin();
else if (params.has('host')) void begin('host');
else if (/^\d{5}$/.test(params.get('join') ?? '')) void begin('join', params.get('join')!);
