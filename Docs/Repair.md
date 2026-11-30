# Dent and bend repair

Tapping out dents and pulling bends straight (the person, 2026-11-28: "I think we should gamify this a
little and not make it too hard or possible to screw up, can you simplify?"). The plan:
https://claude.ai/artifact/FCgJeGdD7mFSWGLXQqovob (R1 tap out dents, R2 pull bends straight, R3 make it
matter). The one rule throughout: **work only ever makes a part better.** Left out on purpose: high
spots, spring-back, cracking, the torch, the straightedge, guide coat and welding.

Dents themselves (where they come from, how they are drawn, the chipped paint round them) are
Docs/Condition.md's. This page is what you do about them.

## Playing it

| Tool in hand | Where | Key | What it does |
|---|---|---|---|
| Body hammer (`hammer`) | at a marked dent (on her, or a loose part) | Left mouse held | taps steadily (one every 0.45 s) |
| | | Left mouse clicked in time (every 0.32 s, give or take 0.09) | taps harder: x1.5, and +0.15 more for each in time in a row (up to 4) |
| Portable ram (`ram`) | a bent part on a truck, a small bent loose part (45 kg or less), her track rod | Left mouse click | one pump |
| Jack | a bent part on a truck, her track rod | Left mouse held | pushes it straight (0.35 of a full bend a second) |
| Empty hands, carrying a bent loose part | the bench press | E | lays it in the press |
| Empty hands | the bench press with a bent part in it | Left mouse click | one pump of the handle |
| (none) | a winch's hook on a truck's tow point, or her own on a post or tree with her brakes on | wind in | pulls the part nearest it straight while the cable is over 2.5 kN |

Both tools are in the backpack (Tab) like the body filler: put them on a hot bar key. Keys are the
player's bindings (Settings > Controller > Key bindings: Work, Interact). The jack's other work (wheels and
sills) stays the workshop's; repair claims the aim only when there is something nearer of its own.

With the hammer in hand every dent within 4.2 m that faces you and can be seen is marked on the HUD (up
to 48) as contour lines lying on the panel, square to the way the dent goes in (the person, 2026-11-30:
"something like contour lines in red/orange/green to show where the dent is"): a green ring at 0.85 of
its radius while there is any dent, an orange ring at two thirds of that while a quarter of a deep dent or
more is left, and a red ring at a third while more than half is left. The one you're aiming at is drawn
bolder. They are drawn on the canvas, not on the metal, so they never z-fight.

Sounds (Repair/DIRepairSound.cpp, all Dead Iron's or the workshop's own): a tap is Dead Iron's `hit-D`
(thud) blended into `hit-A` (ring) by the dent's depth; a dent out is `hit-A` pitched up (the ding); a
panel done is said on screen; pumps are `pump-C`; the winch creaks (`jack_creak`); a part reaching
straight clunks (`drop-C` low with `hit-D`). The person tapping or pumping hears it at once; everyone else
hears the host's.

## The rules (plain C++, `Source/DeadIron/Sim/Repair/`, tested by `SimTest/Repair/`)

- **A tap** (`Tap`) takes a share of the dent it lands in (the one whose middle it is nearest, within its radius plus 15 cm):
  16% of its depth times the swing's strength, at least 4 mm. It never adds depth anywhere. A dent under
  6 mm is out: its depth goes to 0 but it stays on the list, flat, so the paint cracked off round it stays
  cracked (the person: chipped paint does not come back). `Tidy` drops flat dents once their chips are
  primed over. When less than 2 cm of dent is left on the panel in all, it finishes itself.
- **The swing** (`Swing`, a `Hammer` per player): held taps every 0.45 s; a click within 0.09 s of the
  beat after the last tap is "in time". No faster than one tap every 0.12 s. Each player has their own
  swing, so two players on one panel just both take dents out.
- **A bend** is `PartFinish::Bend` (0 straight to 1). `Straighten` takes an amount off and clamps at 0;
  it reports when it reached straight (the clunk). It can't go past straight. Amounts: press 0.26 a pump,
  ram 0.18 a pump, jack 0.35 a second, winch 0.3 a second at 12 kN, in proportion from 2.5 kN.
- **What bends**: bumper, door, grille, bonnet, wing, rear wing, bed side, tailgate (`Bendable`). An old
  wreck (Age 0.6 and up) may come with bends (`DealBends`); a knock deeper than 6 cm bends what it dents,
  fully at 16 cm (`BendFromKnock`). A bend is drawn as one wide, flat-floored push in at one end of the
  part (`BendDents`), pressed into the part's twin with its dents (Condition/DIConditionLook.cpp).
- **The track rod** is not a part of the register: it is the truck sim's fault `trackRod` / `bent`, which
  pulls her steering by 0.12 of lock to her left at full bend (Sim/Vehicle/Truck.cpp). A knock low at her
  front (under 0.8 m, within a metre of her front axle, from ahead or below) bends it, fully at 7 cm deep
  (`RodFromKnock`); an old wreck
  (Age 0.6 and up) may come with it bent (`DealRod`).
- **Worth** (`Worth`): 1 for a straight part with no dents; dents take up to 0.3 (all of it at 30 cm of
  dent in all), a bend up to 0.4. For the shop's prices.

## In the game (`Source/DeadIron/Repair/`)

- `UDIRepairSubsystem` (every machine finds the presses, actors tagged `DIBodyPress`; the host adds
  `UDIRepairTruck` to every truck and `UDIRepairHands` to every character, deals rods, bends rods from
  knocks passed on by `UDIConditionSubsystem::PutKnock`, straightens parts under a winch's pull and keeps
  what lies in each press: a loose part stowed on it).
- `UDIRepairTruck`: her track rod's bend, replicated, kept in step with her sim's fault.
- `UDIRepairHands`: the owner's machine looks, marks, prompts and asks; the host checks the player is
  within 4.5 m and has the tool, then does it by Sim/Repair's rules and sends the finish to everyone.
- The bench press: `Tools/shed/make_shed_models.py` `body_press` (a 30 t H-frame press with V-blocks on
  its bed at 1.0 m), placed by `Data/Shed/layout.json` in the shed's west bay, in front of the workbench; it is the shed's "Bench press" upgrade (Docs/Upgrades.md), hidden and refused by `IsPress` until bought.
- The tools' models: `Tools/tools/blender_hand_tools.py` `hammer` (a planishing body hammer, hickory
  shaft) and `ram` (a portable hydraulic ram kit: pump, hose, ram, spreader), baked to `Data/Tools/`.

## The hands-off check

`Tools/repair_test.ps1` runs the game with `-DIRepairTest -DIFault=healthy` (Repair/DIRepairTest.h): a
Ranger ordered at the noticeboard; the hammer clicked in time at her dented left door until every dent
is out (none ever grows, the chips stay); the ram pumped at her bent track rod until straight (her
steering's pull gone); her winch hooked on a post ten metres ahead and wound in with her brakes on until
her bent bumper is straight; a bent grille pumped straight in the bench press; 60 fps or better while
tapping. It is part of the stage-end run (/mnt/project-files/map/stage-end-run.md).
