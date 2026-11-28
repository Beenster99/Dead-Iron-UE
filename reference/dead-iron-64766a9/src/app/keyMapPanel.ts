import { FIXED, KEYS, changed, codeName, rebind, resetKeys, type KeyAction } from '../core/keybindings';

/**
 * YOUR OWN KEYS: the panel (owner, 22 Nov 2026: "my friend wants configurable key mapping for
 * his special needs ... somewhere in the settings menu"). Opened from the menu's Settings, Keys
 * (desktop). Every action that has a key, grouped as the help is (on foot, in the seat,
 * anywhere), with its key on a button: click the button, then press the key you want (Esc: leave
 * it as it was). A key another action has in the same place is swapped with it, and the panel says
 * so (core/keybindings.ts `rebind`). Reset puts every key back; the choice is kept in this browser.
 *
 * While it is open the mouse is let go (to click it) and no key reaches the game: its own
 * listener runs first and stops them. Done, or Esc with nothing being changed, shuts it; click
 * the view again to play.
 */
export class KeyMapPanel {
  private readonly root: HTMLDivElement;
  private readonly list: HTMLDivElement;
  private readonly note: HTMLDivElement;
  /** The action waiting for its new key, if any. */
  private waiting: KeyAction | null = null;
  open = false;

  constructor() {
    this.root = document.createElement('div');
    this.root.id = 'keyMap';
    this.root.style.cssText =
      'position:fixed;left:50%;top:50%;transform:translate(-50%,-50%);display:none;z-index:20;width:min(92vw,720px);max-height:86vh;overflow:auto;' +
      'padding:14px 16px;border-radius:12px;background:rgba(16,20,15,0.96);border:1px solid rgba(207,230,176,0.4);font:14px system-ui,sans-serif;color:#e8ead8;box-shadow:0 8px 30px rgba(0,0,0,0.5)';
    const head = document.createElement('div');
    head.style.cssText = 'display:flex;align-items:center;gap:10px;margin-bottom:6px';
    head.innerHTML = '<div style="font-weight:800;letter-spacing:1px;flex:1">YOUR KEYS</div>';
    const reset = button('Reset all', () => {
      resetKeys();
      this.say('Every key is back as it was.');
      this.draw();
    });
    const done = button('Done', () => this.close());
    head.append(reset, done);
    this.root.appendChild(head);
    const help = document.createElement('div');
    help.style.cssText = 'color:#b9b39c;font-size:12.5px;margin-bottom:8px';
    help.textContent = 'Click a key, then press the one you want. Esc leaves it as it was. A key already used in the same place swaps over. Kept in this browser. (Tab, Esc, Enter, the number keys, Ctrl, Alt and the Windows key are the game\'s and the browser\'s own.)';
    this.root.appendChild(help);
    this.note = document.createElement('div');
    this.note.style.cssText = 'min-height:18px;color:#f2d36b;font-size:13px;margin-bottom:6px';
    this.root.appendChild(this.note);
    this.list = document.createElement('div');
    this.root.appendChild(this.list);
    document.body.appendChild(this.root);

    // Before anything else hears a key: while open, every key is the panel's.
    window.addEventListener(
      'keydown',
      (e) => {
        if (!this.open) return;
        e.preventDefault();
        e.stopImmediatePropagation();
        if (e.repeat) return;
        if (!this.waiting) {
          if (e.code === 'Escape') this.close();
          return;
        }
        const action = this.waiting;
        this.waiting = null;
        if (e.code === 'Escape') {
          this.say('Left as it was.');
        } else {
          const out = rebind(action, e.code);
          if (out === 'reserved') this.say(`${codeName(e.code)} is kept by the game or the browser: choose another.`);
          else if (out) this.say(`${label(action)}: ${codeName(e.code)}. ${label(out)} took ${KEYS[out].codes.map(codeName).join(' / ')} in its place.`);
          else this.say(`${label(action)}: ${codeName(e.code)}.`);
        }
        this.draw();
      },
      { capture: true },
    );
    window.addEventListener('keyup', (e) => {
      if (!this.open) return;
      // (Space let go on a focused button would press it again. A key let go still reaches the game, or one held as the panel opened would stay down.)
      e.preventDefault();
    }, { capture: true });
  }

  show(): void {
    this.open = true;
    this.waiting = null;
    this.note.textContent = '';
    // (The mouse let go, so the panel can be clicked; click the view again to play.)
    try {
      document.exitPointerLock?.();
    } catch {
      /* none */
    }
    this.root.style.display = 'block';
    this.draw();
  }

  close(): void {
    this.open = false;
    this.waiting = null;
    this.root.style.display = 'none';
  }

  private say(text: string): void {
    this.note.textContent = text;
  }

  private draw(): void {
    this.list.replaceChildren();
    const groups: [string, string][] = [
      ['foot', 'On foot'],
      ['seat', 'In the seat'],
      ['both', 'Anywhere'],
    ];
    for (const [where, title] of groups) {
      const h = document.createElement('div');
      h.textContent = title;
      h.style.cssText = 'color:#b9b39c;margin:10px 0 4px;font-weight:700';
      this.list.appendChild(h);
      for (const a of Object.keys(KEYS) as KeyAction[]) {
        if (KEYS[a].where !== where || FIXED.includes(a)) continue;
        const row = document.createElement('div');
        row.style.cssText = 'display:flex;align-items:center;gap:10px;padding:3px 6px;border-radius:6px;background:rgba(255,255,255,0.04);margin-bottom:3px';
        const what = document.createElement('div');
        what.style.cssText = 'flex:1;font-size:13px;line-height:1.3';
        what.textContent = KEYS[a].description;
        const wait = this.waiting === a;
        const b = button(wait ? 'press a key…' : [...new Set(KEYS[a].codes.map(codeName))].join(' / '), () => {
          this.waiting = a;
          this.say(`Press the key for: ${label(a)}  (Esc: leave it)`);
          this.draw();
        });
        b.style.minWidth = '96px';
        if (wait) b.style.background = '#f2d36b';
        else if (changed(a)) b.style.borderColor = '#9fbf6a';
        row.append(what, b);
        this.list.appendChild(row);
      }
    }
  }
}

/** An action's description, cut to its first part, for the notes. */
function label(a: KeyAction): string {
  return KEYS[a].description.split(/[;:(.]/)[0].trim();
}

function button(text: string, onClick: () => void): HTMLButtonElement {
  const b = document.createElement('button');
  b.textContent = text;
  b.style.cssText = 'font:700 13px system-ui,sans-serif;padding:5px 10px;border-radius:6px;border:1px solid rgba(207,230,176,0.4);background:#2a3226;color:#efeadb;cursor:pointer';
  b.addEventListener('click', (e) => {
    e.stopPropagation();
    onClick();
  });
  return b;
}

