# Deformable ground: is it feasible, and a plan

The owner (10 November 2026): "I'd like a lightweight deformable terrain. The texture effect you've got is pretty good today, but I'd like you to assess the feasibility of that, come up with a plan." **All three stages are built** (PROGRESS.md, change sets 14, 16 and 17; Stage 2's cost on the Quest is still to be measured). Of Stage 3: berms, water as a colour in bog ruts, and old ruts weathering away past a limit; not footprints.

## Short answer

Yes, in a light form, and in stages. The part that changes how she drives (ruts that stay, that a second pass rides in, that hold the steering and can ground her belly on the ridge between them) is cheap and can be done without drawing anything new. The part that makes the ruts real shapes you can see the edge of is also feasible on the Quest, but only in a small patch round the truck, and its cost has to be measured on the headset before it is kept.

What I would not build: changing the surveyed ground's own mesh, or a block (voxel) ground. The survey grid is 2.5 m; a rut is 0.36 m wide. Making the whole grid fine enough is hundreds of times the triangles and memory.

## What there is today

- **Sinkage belongs to the wheel, not the ground** (`sim/vehicle.ts`, `w.sink`). A wheel on soft ground sinks, digs deeper if it spins, and rises again as it rolls onto fresh ground. The ground forgets: drive the same line twice and it is new ground each time.
- **Ruts are a picture** (`view/ruts.ts`): 512 x 512 points over a 64 m window that follows the truck, darkening the wheel tracks. Leave the window and they are gone. Other players' trucks don't share it.

## The idea: a dig map

One new piece of world state: **how far the ground has been pressed down, in centimetres, on a fine grid (about 0.25 m), kept only where wheels have been.** It is stored in small squares (16 m, 64 x 64 bytes, 4 KB each) made the first time a wheel enters them. A kilometre of track driven once is about 60 squares, a quarter of a megabyte. Ground height everywhere becomes *survey height minus dig depth*.

## Stages

### Stage 1: the ground remembers (physics only). Small; one change set.

- A wheel's sinkage is pressed **into the map** instead of being kept on the wheel: where she has been, the ground is lower and stays lower.
- Pressed ground is **compacted**: a second pass down the same ruts sinks less and rolls easier, as on a real track. Spinning still digs deeper, to the same limit as now.
- **Ruts hold the wheels:** the side slope of the rut is read by the tyre, so she tramlines in her own ruts and has to be steered out of them.
- **The ridge between the ruts is real:** in deep ruts the axles ground on the middle. (As built this needed two contact points under the differentials: the chassis had none under her belly.)
- The picture of the ruts is drawn **from the map**, so ruts are still there when you come back, and everyone sees everyone's.
- Multiplayer: the host owns the map and sends only the points that changed (a few dozen bytes a tick while a truck is moving in mud); a player joining gets the whole map once.
- Runs in Node, so the tests can drive the same line twice and check the second pass is easier, and that a deep rut grounds her.
- Cost on the headset: none to speak of (a few look-ups a wheel a step; one small texture upload when the ruts change).
- Risk: ray-cast wheels dislike sharp steps. The map is read averaged over the tyre's contact patch, and pressed in gradually, which is what stops it shaking.

### Stage 2: ruts you can see the shape of. Medium; one change set, then a headset measurement.

- A **fine patch of ground** about 32 m square under the truck you are in or nearest to, on a 0.25 to 0.33 m grid (about 20,000 triangles, one more piece to draw), pushed down by the dig map in the graphics chip. The survey's own triangles are not drawn where the patch covers them.
- Rut walls then have real edges against the light, the wheels sit in them rather than through a flat surface, and the mud's far lip shows from the cab.
- Other trucks' ruts outside your patch stay as the picture (Stage 1).
- Cost: about a fifth more triangles in the yard view. **This is the stage to measure on the Quest** before deciding to keep it; if it costs frames, the patch shrinks or the grid coarsens (`config` knobs).
- Risk: the join between the patch and the coarse ground needs care (a faded edge) or it shows as a line.

### Stage 3: only if wanted

- Mud pushed up beside the rut (berms), instead of simply vanishing.
- Water standing in deep ruts in bog.
- Ruts weathering out over time (also the way to cap memory on a long session: the oldest squares fade first).
- Footprints.

## Recommendation

Do Stage 1 next: it is where the driving changes, it is cheap, and it carries no risk to the frame rate. Try it in the headset. Then decide on Stage 2 with the frame-rate numbers in hand.

## Questions for the owner

1. Should ruts last the whole session, or weather out (and how fast)?
2. Should a second pass be easier (compacted, as on a forestry track) or harder (churned to soup, as in a bog)? The honest answer is both, by softness: firm-ish ground compacts, bog churns. I would build it that way unless told otherwise.
3. Is pushing mud up at the sides (Stage 3) wanted for the look, or is pressed-in enough?
