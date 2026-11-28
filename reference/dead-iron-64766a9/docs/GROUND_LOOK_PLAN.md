# The ground's look: a plan

The owner, 15 November 2026, with a picture of the snow country from the track: "I want to improve on this low resolution look on the ground. I'd like you to come up with a plan to make it look much better on the ground, a little bit more detailed within the performance budget."

**The owner's answers (15 Nov 2026): G1 go; the cel look first; sparse. G1 is built (change set 77); G2 and G3 (change set 78), with the gravel hidden under snow as the owner chose.** Each stage is small, has its own switch in `CONFIG.terrain`, and can be judged on the headset before the next.

## Why it looks low resolution now

Read from the code (`view/terrainView.ts`, `view/groundDetail.ts`) and the picture:

1. **What the ground is made of is known only every 2.5 m.** The ground's map (softness, gravel, forest) is one value per 2.5 m square, blended smoothly between squares. So the edge of the track's gravel, the yard, the litter under the trees and the wet patches are all soft smears two or three metres wide. Those are the grey-brown blurs across the track in the picture.
2. **The cel-shaded look, which is the default, has the close detail switched off.** The tufts, stones, bumps and wind sheen (change set 55) are drawn only in the plain look. In the cel look the ground near you is one flat colour with those smears on it: soft blurs in a picture whose everything else has crisp edges and ink lines. That mismatch is most of the "low resolution" impression.
3. **Snow has nothing of its own.** The snow country is the summer shader with white colours. No drifts, no wind ripples, no grass poking through, no packed wheel marks.
4. **Nothing stands on the ground near you** but trees, rocks and bushes many metres apart. Between them it is a bare painted surface.
5. Shade under the trees is the same 2.5 m smear (the soft grey blobs under the conifers).

The ground's shape is not the problem: the mesh near you is already fine (a 30 m patch at 31 cm), and the wheel marks along the tracks are already drawn exactly, from a trick worth reusing (below).

## The budget

The ground fills most of the picture, so what matters on the Quest is the work done for each pixel of it, then draw calls. Today in the cel look each ground pixel reads four small pictures (the ground map, the patches, the ways, the ruts). The rules for this plan:

- at most **two more picture reads** per ground pixel, and those only within about 40 m of the eye;
- at most **two more draw calls** in all (stage G4's tufts and their ink);
- no new lights, no shadow maps, no second drawing of the scene;
- every stage switchable, so the owner can read the frame rate on the headset's readout with it on and off. No frame rate is claimed from here.

## Stages

| | What | What you would see | Cost |
|---|---|---|---|
| **G1** (built) | **Crisp edges where the ground changes.** For gravel, yard and forest edge, store *how far it is to the edge* on the 2.5 m grid instead of *how much gravel is here* (the same trick the wheel marks use: a distance is a straight slope, so it stays exact between grid points). The shader then draws the edge as a clean line, wobbled a few centimetres by the detail picture so it looks drawn by hand. In the cel look the remaining blends (wetness, moor grass) become two or three flat tones with clean borders instead of a smear | The track and yard have a sharp, slightly ragged edge; shade under trees is a crisp dappled shape; no more blurs | No extra reads (it replaces values in pictures already read). An afternoon to judge |
| **G2** (built) | **Close detail in the cel look, drawn as flat marks.** Not the plain look's soft noise, but dabs: clumps of grass as small darker flecks, stones on the gravel as flat pebbles with a light side, a broken centre strip of grass along the tracks. Fading out by about 40 m (the picture's own smaller copies do that, with no shimmer) | Texture underfoot and on the track that matches the ink-line style | One more read, near the eye only |
| **G3** (built for snow; the forest's roots and moss not) | **Each country its own ground.** Snow: long wind ripples and drift edges across open ground (lines following the wind, from the detail picture stretched), blue-grey in the hollows and the lee of slopes, dead grass and heather tips poking through thin snow near trees and on steep ground, wheel marks packed darker and bluer with the snow thrown up beside them. Forest country: needle litter and root lines under the trees, moss on wet ground | Snow that reads as snow rather than white paint | No more reads: the same pictures, used differently per country |
| **G4** (built, sparse) | **Things standing on the ground near you.** A ring of small low-poly pieces within about 25 m of the eye, moved with you: grass tufts, rushes on wet ground, stones on gravel, in snow small drifts and tufts poking through. All one instanced mesh, placed by a fixed rule from the ground's own map (so every player sees the same, and they are where the map says grass or gravel is), shrinking to nothing at the ring's edge so none pop. Drawn only: the wheels do not feel them | The biggest single change: the ground has things on it, with ink lines, that slide past as you drive | One draw call, two with ink lines; about 8 000 triangles. The count is one number to turn down |
| **G5** (tried, could not be seen, switched off) | **Small shapes in the fine ground near you.** The 30 m fine patch gains a few centimetres of its own unevenness (snow drifts, tussocks) from the same rule as G3's lines, so the silhouette at your feet is not flat. Kept under 3 cm so it never disagrees with what the wheels feel | Low sun picks out drifts; the ground's edge against a wheel is uneven | None per pixel; the patch is already rebuilt as you move |
| **G6** (built: rocks and trees; not buildings) | **Darker ground where things meet it.** A soft dark ring at the foot of each tree, rock and building, written into the ground's map once when the estate is made | Trees and rocks sit on the ground instead of floating on it | None (written into a picture already read) |

Suggested order: **G1, then G2 and G3 together, then G4.** G1 removes the fault in the picture; G2 and G3 give the texture; G4 is the big step and the only one with a cost worth measuring. G5 and G6 are polish.

## How each would be checked

- Pictures from fixed views in headless Chromium, before and after, in both countries and both looks, by day and at dusk.
- Triangles and draw calls from the engineer's readout at the heaviest views (the yard, the farm).
- The owner on the Quest with each stage's switch on and off, reading the frame rate from the readout's last line.

## Questions for the owner

1. **The cel look first?** The plan assumes the default cel-shaded look is the one to make good; the plain look would get G1 and G4 too but keeps its own soft detail.
2. **How much on the ground in G4:** sparse (a tuft every couple of metres, as on a grazed hill) or thick (rough moor)? Sparse is cheaper and reads cleaner with ink lines.
3. **Snow depth:** should deep snow hide the track's gravel altogether away from the wheel marks, so the track is two dark lines in white? It would look right, and make the tracks harder to follow.
