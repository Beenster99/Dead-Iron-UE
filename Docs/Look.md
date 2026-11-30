# What you are looking at

The person (30 Nov 2026): "when i roll my mouse over an object its should be described to me in the tooltip
section". On foot, the box's first line names the thing the look meets within 3.5 m and says a short line about
it, above whatever the hands say can be done with it.

- `Data/Look/look.json` (hand-edited): the words, keyed `prop:<shed prop>` (Data/Shed/placed.json, the actors
  Tools/shed/ue_shed.py tags `Prop:<prop>`), `kit:<item>` (Data/Kit/items.json), `kind:<vehicle kind>`,
  `class:<actor class without its A>` (the hoist, work lights, the contract board). One short line each
  (96 characters at most), saying nothing of the mouse or a click: it shows on a pad too.
- `Sim/Look/Describe` (plain C++): `Book` reads them; `OfPart` says a truck's part from her parts register
  (its label, on which truck, opens and shuts if hinged, how many bolts or screws hold it and which tool takes
  it off); `Humanise` and `FirstSentence` for what has no entry of its own (a shed upgrade's prop is said
  from Data/Upgrades/upgrades.json, its name and the first sentence of what it gives).
- `Look/DILookDescriber`: from `ADIHUD::DrawHUD`, on foot with no menu or pack up: a visibility trace from the
  eye (not you, nor what you carry), then every shown part of the trucks near by against its own triangles
  (`DIPartShapes::Trace`: her parts have no collision), the nearest wins. `FDIPrompts::Describe` puts the line
  first in the box (pale blue), kept whatever else is said. In a seat the cab's controls say their own labels.
- Checks: `SimTest/Look` (`look_test`): every shed prop, tool, supply, vehicle kind and gear kind described,
  each line short and free of mouse words, every part of every truck said; `-DIStartTest` step
  `start:look-said`: at the Ranger's door, the box's first line is what she is.
