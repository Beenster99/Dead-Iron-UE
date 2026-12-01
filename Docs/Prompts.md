# Prompts for the device in use

The owner, 29 Nov 2026, playing 0.3.0 with a DualSense: "make the tooltips contextual to the controller
being used. They could be slightly larger and easier to read." Every hint and prompt shows the keys of
the device the player used last, switching as they do: the keyboard and mouse, an Xbox pad, or a
PlayStation pad, with the player's rebinds from Settings > Controller > Key bindings.

## The parts

| Where | What |
|---|---|
| `Source/DeadIron/Sim/Prompts/PromptText` | Plain C++: a line's tokens and keyboard names turned into caps for a device, the pads' button names (Xbox, PlayStation), LB combos, the place (on foot, in the seat). Tested by `SimTest/Prompts` (`prompt_test`). |
| `Source/DeadIron/UI/DIInputDevice` | Which device was used last: a Slate input pre-processor that sees every key, button, stick, trigger, mouse move and wheel before the game does (and passes them all on). A pad is PlayStation when `Pad/DIPlayStationPad` has a Sony pad open, else Xbox. |
| `Source/DeadIron/UI/DIPrompts` | The band of prompts above the hot bar (as before), now drawing each key as a cap: a key top with its name, Xbox's coloured A B X Y, PlayStation's shapes (cross, circle, square, triangle in their colours), L1 / R2 style shoulders and triggers, D-pad arrows. `DrawLine` draws any line that way for other HUD text (the kit's pack line, the help corner); `Resolve` gives a line as plain text (the backpack panel, the cab's dash, the tests). |

## Writing a prompt

Name the control with a token, the action's id in braces, through `FDIPrompts::Key`:

```cpp
K->SetPrompt(FString::Printf(TEXT("%s: pick up the %s"), *FDIPrompts::Key(EDIKey::Work), *Label));
// "Left mouse: pick up the jack", "A: ...", "Cross: ..."
```

Never `FDIKeys::Text` or a key's name in a prompt, and never `Text + " / " + PadText`: the token is
drawn as the one the player is using. Three tokens are not bindings: `{Steer}` (A / D, the left stick),
`{Walk}` (W A S D, the left stick) and `{Look}` (the mouse, the right stick).

Lines still written with keyboard names (0.1 to 0.3, and any added since) are read back to their
actions, so they follow the device too:

- the mouse: `Left mouse`, `left click`, `Right mouse`, `right-click`, `Mouse wheel` (the wheel is
  AdjustDown / AdjustUp: D-pad left / right on a pad);
- a key and a colon where a clause starts (the line's start, after two spaces, a `·`, a `(` or a `|`):
  `G: put it down`, `Q: in your pack`, `H: take the hook`, `F1: all the controls`, `wheel: choose`;
- `press E`, `hold F`.

A name is read as the action whose default key it is, where the player is (on foot or in the seat:
the left mouse is Work on foot and the cab's SeatWork in the seat), then as the one it is bound to now.

On a pad, an action with no pad button (the spray gun's , / . / B / N, the cab lever back in the seat)
is shown by its keyboard key, the only way to do it so far. (The second work button, the hook, the
winch at its box and the backpack got pad buttons on 30 Nov 2026: Docs/Controller.md.) An LB combo shows
as two caps: `L1 + Cross`.

## Size and reading

0.4.1 (the owner, 0.4.0: "always on the bottom (above the tools), in a highlight box so that they stand out
and a bigger font ... a toggle to switch on and off in the gameplay settings menu"): the prompts sit in one
box, centred just above the hot bar and the pack line, 85 % black with an amber outline all round. The text
scale is 1.55 at 1080p, 1.8 at 1440p and 2.25 at 4K (0.4.0: 1.32 / 1.55 / 1.9). Settings > Gameplay >
**Hints and prompts** (`FDISettings::bShowPrompts`, on by default) hides the box; `LastDrawn` is still
filled so the checks read the same either way.

## Checks

`prompt_test` (SimTest, every pull request) reads the game's actions and defaults from
`Game/DIKeys.cpp`, then checks tokens, the old keyboard names, both pads' names, combos, the seat's
buttons, rebinds, words that are not keys left alone, and that **every string in every file that adds
prompts**, shown on a PlayStation pad on foot and in the seat, no longer names the mouse or a click
(bar the right mouse in the seat, the cab lever back, which has no pad button).

## Only what fits the moment

The person, 1 Dec 2026, playing 0.8.0: "The tooltips need to be more contextual, they should only show the
buttons for the tool in hand. The mouse over should have text (at the pointer location) to describe the thing
you are looking at." Lines like "Her driver's door is on her left... press F" and "M: the CB set and the map"
showed while the player was doing something else.

`Sim/Prompts/PromptPick` (plain C++, `prompt_test`) decides what the box shows. Each line says its kind:

| Kind | Put by | Shown |
|---|---|---|
| Work | `FDIPrompts::Add`: what the tool in hand or the empty hands do to the thing looked at, the seat's controls | always (the newest six) |
| Place | `FDIPrompts::Place`: a hint for where the player stands (`{Board}: get in the driving seat` at a truck's door; the far door hint only while looking at that truck; `{Map}: the CB set and the map` only looking at the set) | on foot, with empty hands |
| Said | `FDIPrompts::Said`: what was said back, a CB call, a contract's news | the newest two |

"Holding" is the kit's hands not empty (a tool, a carried thing, hands busy) or a loose part carried
(`ADIHUD` sets it each frame with `SetHolding`). `prompt_test` fails if a place hint's words are put in the box
any way but `FDIPrompts::Place`.

The thing looked at is not in the box: it is named at the pointer (`DrawHover`, Docs/Look.md).

A vehicle is "it" in every line and in the pointer's label (the person's rule for the manuals, 1 Dec 2026,
now for the prompts too): `DeadIronPrompts::ItNotHer`, run by `Parse`, turns she / her / she's / herself into
it / its / it's / itself as the manuals' pass does (Tools/manual/make_preview.py), "her" before a noun as
"its", as the object as "it", tokens left alone. So the words in Source/ can stay as written.

In-game, `-DIStartTest` checks `start:prompts-for-tool`: with the jack in hand at the Ranger's sill the box has
no door or CB hint and no "she" or "her"; and `start:look-said`: the pointer names the Ranger, the box doesn't.
