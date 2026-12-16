# Welding plates over rust holes

The person (2026-11-30): "I want the welder as a stand alone unit like we have it, it can be plugged into the mains
at the yard and also into the bigger generator in the field (it shorts out the small generator). To make it work
you need plates of steel. A plate of steel is a 3D object which needs to be added to the shop for purchase. The
steel is a basic size, say 30cm by 30cm. When you have it in hand it changes its shape to suit the hole you are
pointing towards (this makes it easier rather than having to measure). It sticks over the hole and you can then
run the welder along its edges to fix it over the hole. This is an alternative way of fixing a hole." And: "It may
be that we need to make our own generators as the one from fab is just a static part."

The other way to fix a hole is body filler (Docs/Condition.md, `Sim/Condition/Filler.h`).

## In the game

1. Buy the **Welder** upgrade on the noticeboard (its welding cart stands in the shed) and **steel plates** from the
   parts book's consumables (a 30 x 30 cm sheet of 1.5 mm steel, £4, delivered to the delivery area as a thing to
   carry).
2. Blast the rusted panel back to bare metal (a weld won't take on rust or old paint), on her or lifted off.
3. Plug the welder in: its 3-pin plug lies by the cart. A wall socket in the shed, or the **field generator** out
   of it. The **small generator** (2 kW) trips the moment the arc is struck (the welder draws 3.5 kW welding).
4. Take a plate in hand and look at a hole: the plate shows cut to that hole, in orange, lying flush on the panel
   where it will go. From then it is yours to place (the person, 0.16.0: "freeform for the user to move, resize and
   rotate into position"): it follows the look over the panel, the **mouse wheel** makes it bigger or smaller,
   **right mouse + wheel** (AltWork) turns it (5 degrees a notch) and **Shift + wheel** (Run) makes it longer and narrower. It must cover
   a hole and stay on the panel. Left mouse sticks it on. Never more steel than the 30 cm plate (a strip up to 90 cm
   long); a hole bigger than that wants more than one plate.
   The plate is laid **flush**: draped over the panel's own triangles, bent to its curve (a door's swell, a wing's
   roll), so all four of its edges sit on the metal and can be welded (0.16.0's flat plate stood off a curved door).
5. Take the welder's torch (left mouse on it; it hangs on the cart, on a 4 m lead). Hold left mouse with the look on
   the plate's edge and walk it along: each edge is welded in eight runs. Once 90% of the runs are laid
   (`autoDoneShare`), the rest run in by themselves. Welded all round, the plate closes the hole it was cut for.
   Plate every hole and the panel is sound. Pin holes (4 cm across or less) don't want plates.
   The weld is drawn as a real MIG bead: a raised crown of overlapping ripples (chevrons along the run) that glows
   yellow-white as it is laid, cools through orange and dull red in a few seconds, then through straw and blue
   to grey steel (`bead` in weld.json). The welder sounds: the arc striking, its crackle while it runs, and its
   snap as it breaks (stand-ins until ElevenLabs takes replace them: Data/Sounds/Workshop/CREDITS.md).
6. Primer and paint wait until every plate on the panel is welded all round. Painted over, the plates take the paint.

The welding cart is carried as any shed equipment (one click picks it up, the next puts it down at the orange square,
Docs/Gear.md) and rides a truck's bed or deck out to a job with the field generator.

## The rules (Sim/Weld)

`Sim/Weld/Plate.h` (plain C++, `SimTest/Weld`): the open spots of a part (where the paint material's rust field, at
points `sampleCm` apart over its sheet metal, is under its hole cut: the holes found are the holes drawn), `Fit`
(the plate cut to the hole nearest the look, on the face toward you), the stick check, the four edges of eight runs,
`HolesLeft` (biggest first, pin holes left out) and `Settle` (no hole left: `Holes` 0). `Sim/Weld/PartPlate.h`: a
plate as kept with the part's finish (`PartFinish::Plates`, `FDIPartFinish::Plates`) in the part's own frame, so it
goes wherever the part goes; `PlatesBeforePrimer` (`Sim/Workshop/Finish.cpp` Check).

`Data/Weld/weld.json` (hand-edited): the plate's sizes, the reach, the run's time, the welder's draw (`arcW`
3500, `idleW` 40) and its torch's lead.

## Power

The welder is a plugged thing as the work lights are (`Lights/DIWorkPower`, Docs/Lights.md "Power"): its plug in
a wall socket, a generator's outlet, in a hand or coiled; out of its lead's reach it pulls out. Each generator is a
kind (`Data/Lights/lights.json` power: the flat numbers are the small one, `generators.field` the field one):

| Kind | Prop (our own model) | Upgrade | Rated | Tank |
|---|---|---|---|---|
| small generator | `small_generator` | Generator (£240) | 2 kW | 6 l |
| field generator | `field_generator` | Field generator (£900) | 6 kW | 20 l |

A trailer workshop fit-out's generator counts as a field generator. Both models are made by
`Tools/upgrades/make_upgrade_models.py` (Data/Upgrades/Models); the old Poly Haven `portable_generator` is gone
from the shed.

## In Unreal (Source/DeadIron/Weld)

- `ADIWelder`: one per welding cart (`Prop:portable_welding_cart`), host-spawned, following the cart on every
  machine; its plug and lead, its torch and the torch's lead, the arc's glare. Replicated: power, plug, who holds
  the torch, the arc.
- `UDIWeldHands` (on every character): the plate in hand (the cut shown, stuck by `ServerStick`), the torch
  (`ServerWeld` every 0.2 s while left mouse is held on an edge; the first send strikes the arc, so a small
  generator has tripped before any run is laid), the welder's plug. The host checks everything again.
- `UDIWeldSubsystem`: the welders, the hands, `weld.json`, each part's open spots (kept per part and cut).
- `UDIWeldSubsystem::PlaceOn`: the plate placed freely (`Sim/Weld/Plate.h` `PlaceFree`: over the hole under it,
  its size clamped), then draped on the panel (`Sim/Weld/Drape.h` `DrapeOn`: a grid of rays down the plate's face on
  to the part's triangles, misses filled from their neighbours) and laid on its mean normal (`LieOn`); refused if
  it hangs off the panel (the player's own shape only: the automatic cut is trimmed to the metal under it,
  `TrimToPanel`, and always goes on, or a hole on a lip thinner than `smallestCm` could never be closed). Drapes are cached; `SimTest/Weld` checks the drape on every truck's doors (flush within
  2.5 mm, every run found where it lies).
- `DIConditionLook`: one procedural mesh a part (`WeldPlates`): per plate a section for the draped plate
  (`PlateOf`, /Game/Weld/M_DIWeldPlate: blasted steel or the panel's paint) and one for its beads (`BeadOf`: the
  rippled crown, the run each corner belongs to, and in UV1 when it was laid). /Game/Weld/M_DIWeldBead
  (`Tools/weld/ue_build_weld.py`, the "weld" builder) glows by black-body colour from the laid time.
- Co-op: everything goes through the host; the plates replicate with the part's finish.

## The check

`-DIWeldTest` (`Weld/DIWeldTest`, `Tools/weld/weld_test.ps1` on the PC): the upgrades granted, the cart carried
to a ranger, her door rusted through and blasted, the small generator tripping on the arc, a plate stuck and
welded on the field generator (finishing itself at 90%, the arc heard), plate after plate until the door is sound,
the plates drawn (draped plates and hot beads), and the torch's lead pulling it back 10 m off. Logs
`DI TEST PASS weld`.

**Effects (8 Dec 2026):** the arc's sparks, spatter, fume and pool glow are the hand-authored Niagara system `NS_DIWeld` (Docs/WorkshopFx.md). **14 Dec 2026:** plates and beads are the draped procedural meshes above (the instanced boxes are gone).
