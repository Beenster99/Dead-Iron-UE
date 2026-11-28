import { KEYS, codeName, type KeyAction } from '../core/keybindings';

/**
 * THE PROMPTS AT THE FOOT OF THE SCREEN, for the device in your hands (owner, 22 Nov 2026: "make
 * the help at the bottom of the screen better, ie contextual control help based on keyboard or
 * controller in use").
 *
 * The game's prompts are written for the keyboard and mouse, as "Left click: take the hook" or
 * "F: climb in", several to a line, three or more spaces apart. This draws each as a key cap (or a
 * controller's coloured button) and what it does; and with a controller in use (the last thing
 * touched: App `inputMode`) it swaps each key for the controller's button for the same action
 * there (on foot or in the seat), found by the key's ACTION in core/keybindings.ts, so a key the
 * player has moved still finds its button. A key with no button of its own is left as it is.
 * On a touchscreen the words are kept as they were (its buttons are named on the screen).
 */
export type InputMode = 'keys' | 'pad' | 'touch';

/** Each action's controller button(s), in the seat and on foot (App.ts's layout, change sets 104 and 171). */
const PAD_FOOT: Partial<Record<KeyAction, string>> = {
  use: 'A', board: 'Y', putDown: 'B', jump: 'X', tag: 'LS', map: '↓', view: 'View', menu: 'Menu', hint: 'LB+B',
  teleportPrev: 'LB+←', teleportNext: 'LB+→', crouch: 'RS', lie: 'LB+RS', recover: 'View+Menu', jetSuit: 'LB+X',
};
const PAD_SEAT: Partial<Record<KeyAction, string>> = {
  starter: 'LB+A', handbrake: 'B', gearUp: 'RB', gearDown: 'LB', range: '↑', fourWD: '←', diffLock: '→', lights: 'LB+X',
  master: 'LB+B', stop: 'LB+Y', winchIn: 'X', winchOut: '↓', horn: 'LB+RB', board: 'Y', putDown: 'Y', view: 'View',
  menu: 'LB+Menu', airUp: 'LB+RS', airDown: 'LB+LS', handThrottleUp: 'LB+↑', handThrottleDown: 'LB+↓', lean: 'LS',
  lookAhead: 'RS', teleportPrev: 'LB+←', teleportNext: 'LB+→', recover: 'View+Menu',
};
/** The mouse's words, as a controller's. */
const MOUSE: Record<string, string> = { 'left click': 'A', click: 'A', 'hold left click': 'hold A', 'right click': 'B', 'mouse wheel': 'RB / LB', 'hold right button': 'RS' };

/** A controller button's colour (the familiar ones), or none. */
const COLOUR: Record<string, string> = { A: '#3f9a4a', B: '#c8321f', X: '#2f6db5', Y: '#d9a02b' };

/** Whether a prompt's front part (before its colon) names a control, not words. */
function isControl(part: string): boolean {
  const p = part.trim().toLowerCase();
  if (!p || p.length > 26) return false;
  return p.split(/\s+or\s+|\s*\/\s*|\s*,\s*/).every((t) => /^(hold )?(left click|right click|right button|click|mouse wheel|space|tab|esc|enter|backspace|shift\+?[a-z]?|caps lock|f\d{1,2}|[a-z0-9]|[\[\];',./\\`=-]|[←→↑↓]|num \S+)$/.test(t));
}

/** The keyboard's key named `name` (as `codeName` gives it) for an action that works here, if any. */
function actionOf(name: string, seated: boolean): KeyAction | null {
  const here = seated ? 'seat' : 'foot';
  let found: KeyAction | null = null;
  for (const a of Object.keys(KEYS) as KeyAction[]) {
    const w = KEYS[a].where;
    if (w !== here && w !== 'both') continue;
    if (KEYS[a].codes.some((c) => codeName(c).toLowerCase() === name.toLowerCase())) {
      // (One that is this place's own before one that works anywhere.)
      if (w === here) return a;
      found ??= a;
    }
  }
  return found;
}

/** A control's words as the device in use names it. */
function translate(part: string, mode: InputMode, seated: boolean): string {
  if (mode !== 'pad') return part;
  return part
    .split(/(\s+or\s+|\s*\/\s*)/)
    .map((t) => {
      const low = t.trim().toLowerCase();
      if (!low || /^(or|\/)$/.test(low)) return t;
      if (MOUSE[low]) return MOUSE[low];
      // ("hold E": the starter's own button, held.)
      const hold = /^hold /i.test(t.trim());
      const name = hold ? t.trim().slice(5) : t.trim();
      const a = actionOf(name, seated);
      const pad = a ? (seated ? PAD_SEAT : PAD_FOOT)[a] : undefined;
      return pad ? (hold && !pad.startsWith('hold ') ? `hold ${pad}` : pad) : t;
    })
    .join('');
}

const esc = (s: string): string => s.replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]!);

/** One control drawn as caps: "LB+A" as two caps joined by a plus; "hold A" as "hold" and a cap. */
function caps(control: string, mode: InputMode): string {
  return control
    .split(/(\s+or\s+|\s*\/\s*)/)
    .map((t) => {
      const s = t.trim();
      if (!s) return '';
      if (/^(or|\/)$/i.test(s)) return `<span style="opacity:0.7;margin:0 3px">${s === '/' ? '/' : 'or'}</span>`;
      const hold = /^hold /i.test(s);
      const body = hold ? s.slice(5) : s;
      const keys = body.split('+').map((k) => cap(k.trim(), mode));
      return `${hold ? '<span style="opacity:0.8;margin-right:3px">hold</span>' : ''}${keys.join('<span style="opacity:0.7;margin:0 2px">+</span>')}`;
    })
    .join('');
}

function cap(k: string, mode: InputMode): string {
  const colour = mode === 'pad' ? COLOUR[k] : undefined;
  const round = mode === 'pad' && /^[ABXY]$/.test(k);
  const bg = colour ?? 'rgba(236,228,203,0.95)';
  const fg = colour ? '#fff' : '#1d2a1c';
  return `<span style="display:inline-block;min-width:${round ? 20 : 16}px;padding:0 ${round ? 0 : 6}px;height:20px;line-height:20px;border-radius:${round ? '50%' : '5px'};background:${bg};color:${fg};font:800 12px system-ui,sans-serif;text-align:center;text-shadow:none;box-shadow:0 1px 2px rgba(0,0,0,0.6);vertical-align:1px">${esc(k)}</span>`;
}

/**
 * The bar's HTML for these lines (each a prompt or several, three or more spaces apart).
 * A part that is not "control: words" is shown as plain words.
 */
export function promptHtml(lines: string[], mode: InputMode, seated: boolean): string {
  return lines
    .map((line) =>
      line
        .split(/\s{3,}|\s+·\s+/)
        .map((seg) => {
          const m = /^([^:]{1,26}):\s+(.*)$/.exec(seg.trim());
          if (!m || !isControl(m[1])) return `<span>${inline(seg.trim(), mode, seated)}</span>`;
          return `<span style="white-space:nowrap">${caps(translate(m[1], mode, seated), mode)} <span>${esc(m[2])}</span></span>`;
        })
        .join('<span style="display:inline-block;width:22px"></span>'),
    )
    .join('<br>');
}

/** Words with a key in brackets in them ("master switch off (I)"): the key drawn as a cap, the device's own. */
function inline(text: string, mode: InputMode, seated: boolean): string {
  return text
    .split(/(\([^()]{1,26}\))/)
    .map((part) => {
      const m = /^\(([^():]{1,26})\)$/.exec(part);
      return m && isControl(m[1]) ? caps(translate(m[1], mode, seated), mode) : esc(part);
    })
    .join('');
}

/** The top line's short list (the controls, the menu, the map, your view) for the device in use, as HTML. */
export function topHtml(mode: InputMode, seated: boolean, keyOf: (a: KeyAction) => string): string {
  const pairs: [string, string][] =
    mode === 'pad'
      ? seated
        ? [['Menu', 'the controls'], ['LB+Menu', 'the menu'], ['View', 'the camera']]
        : [['↑', 'the controls'], ['Menu', 'the menu'], ['↓', 'the map'], ['View', 'your view']]
      : [[keyOf('toggleHelp'), 'the controls'], [keyOf('menu'), 'the menu'], [keyOf('map'), 'the map'], [keyOf('view'), 'your view']];
  return pairs.map(([c, w]) => `<span style="white-space:nowrap">${caps(c, mode)} ${esc(w)}</span>`).join('<span style="display:inline-block;width:14px"></span>');
}
