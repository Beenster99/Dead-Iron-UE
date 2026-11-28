import { afterEach, describe, expect, it } from 'vitest';
import { promptHtml } from '../src/app/promptBar';
import { rebind, resetKeys } from '../src/core/keybindings';

/** The prompts for the device in use (owner, 22 Nov 2026: "contextual control help based on keyboard or controller in use"). */
const caps = (html: string): string[] => [...html.matchAll(/>([^<>]+)<\/span>/g)].map((m) => m[1].trim()).filter(Boolean);

describe('the prompts at the foot of the screen', () => {
  afterEach(() => resetKeys(null));

  it('with the keyboard: the key as a cap, the words after', () => {
    const html = promptHtml(['Left click: take the hook     F: climb in'], 'keys', false);
    expect(caps(html)).toEqual(expect.arrayContaining(['Left click', 'take the hook', 'F', 'climb in']));
  });

  it('with a controller: each key swapped for the button for that action, on foot and in the seat', () => {
    const foot = caps(promptHtml(['Left click: take the hook     F: climb in     Q: put it away'], 'pad', false));
    expect(foot).toEqual(expect.arrayContaining(['A', 'Y', 'B']));
    expect(foot).not.toContain('F');
    const seat = caps(promptHtml(['Steering wheel  ·  mouse  ·  click or Q: let go', 'master switch off (I)', 'I: master switch'], 'pad', true));
    // (In the seat Q lets go: the controller's Y; I is the master: LB + B.)
    expect(seat).toEqual(expect.arrayContaining(['A', 'Y', 'LB', 'B']));
  });

  it('the starter, lamps, stop knob and horn show their LB combinations too, in the words of a line', () => {
    const seat = caps(promptHtml(['engine stopped: start her (hold E)', 'L: lamps     H: horn     Shift: gear up'], 'pad', true));
    expect(seat).toEqual(expect.arrayContaining(['hold', 'LB', 'A', 'X', 'RB']));
    expect(seat).not.toContain('E');
    expect(seat).not.toContain('L');
  });

  it('follows the player\'s own keys', () => {
    rebind('board', 'KeyG', null);
    expect(caps(promptHtml(['G: climb in'], 'pad', false))).toContain('Y');
  });

  it('leaves plain words alone', () => {
    expect(caps(promptHtml(['The view from behind (V: back to your own eyes; mouse wheel: nearer, further)'], 'pad', false))).toEqual(['The view from behind (V: back to your own eyes; mouse wheel: nearer, further)']);
  });
});
