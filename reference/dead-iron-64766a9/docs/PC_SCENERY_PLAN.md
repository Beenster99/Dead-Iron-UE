# PC scenery: a plan for more visual fidelity on the high tier

The owner's ask (22 Nov 2026): "more visual fidelity for PC players in the scenery; make a plan and I'll review."

**Status:** the owner's answers (22 Nov 2026): shadows first; the PC is an RTX 4080 or better; I choose the trees; the cel look first. **All six stages are built** (PC6, change set 203: haze lying low and lit by the sun, mist at dawn and in the wet, hills beyond the estate; the god-rays left out; PC5, change set 198: finer near ground on a smooth curve, crags and cracks on rock, and the rutted patch's lighting fixed on every tier; PC4, change set 186: grass round you, in the wind, lying down where wheels have been; PC3, change set 184: five kinds of tree by country, three bands by distance out to the haze, swaying; PC2, change set 183: neutral tone mapping in every picture, and on a flat screen ambient occlusion and a glow; PC1, change set 182: one 8192 sun shadow map over 160 m round you, fading at its edge, rather than cascades; see PROGRESS.md). The rest is not built yet.

## Where it stands

The 21 Nov assessment (NOTES.md) found this: every look was designed to the Quest's budget, and **the high tier only draws more and further, not better**. What the PC gets today over the Quest:
- longer draw ranges for ground detail, trees, bushes and clutter;
- more grass tufts and stones;
- lit smoke, lit water and spray (change set 175);
- a second layer in the shader clouds;
- finer mirror pictures.

What it does not get:
- **No shadows.** Nothing casts a shadow; trucks and trees stand on the ground without one, apart from a dark disc under rocks.
- **Plain lighting.** One sun, one sky glow, flat-shaded "low-poly" materials, no tone mapping (bright skies clip to white), no ambient shading in corners and under trucks.
- **Simple trees.** The plantation is one 26-triangle conifer (three open cones) repeated, with no movement, cut off at 720 m.
- **Ground near you that is a picture on 2.5 m triangles.** The tufts are painted on. Real grass is only the scattered clutter.
- **Hills beyond the estate** are two flat skyline strips.

Everything below is **PC (high tier) only**, set through `CONFIG.tiers.high` as the rules require. The Quest's picture does not change. Each stage is a piece you can test on its own. Everything uses parts of Three.js that are already installed (shadows, cascades, post-processing passes): **no new dependency**.

Two things to know first:
- **The smooth-ground and shader-cloud work (on this session's branch) is not on the live branch yet.** This plan builds on it, so it should go live first.
- **Frame rates can't be measured from a session** (only a software renderer is here). Each stage gets a switch on the menu's Settings page so you can turn it off and compare on your PC, and the frame-rate check (yard radio) gives the numbers.

## The stages, in the order I recommend

| Stage | What you would see | How | Cost on a PC |
|---|---|---|---|
| **PC1: Sun shadows** | Trucks, trees, buildings, rocks, the barn and you yourself cast shadows that move with the time of day; trucks sit *in* the ground instead of floating on it; a forest has shade under it; long shadows at dusk. The biggest single change. | Three.js's shadow map from the sun, in **cascades** (sharp near you, coarser far off, to about 300 m), following you. The ground and everything solid receives shadows. In the cel look the shadow becomes its own flat dark band, which suits the look. | The scene drawn once more per cascade from the sun (2 or 3 cascades). The most expensive stage; the setting is `shadows: off / near / full`. **PC VR**: both eyes share the shadow maps, so the cost is the same as on a flat screen. |
| **PC2: Light and colour** | Bright skies that no longer clip to white; a warmer sun and cooler shade; soft darkening in corners, under trucks, in wheel arches and between trees (ambient occlusion); a faint glow round the low sun and lit windows; slightly richer colour. | Tone mapping (cheap, all of PC including VR). On a **flat screen only**: a post-processing chain of ground-truth ambient occlusion (GTAO), a gentle bloom, and SMAA edge smoothing. | Tone mapping costs next to nothing. The post-processing chain costs a few milliseconds and is **desktop only**: in WebXR it breaks the headset's own picture handling and doubles the cost (the same rule the cel look learnt on the Quest). |
| **PC3: Trees that look like trees** | Fuller conifers with more tiers, drooping branches and a lit side; a few kinds per estate, with broadleaves (birch, oak, rowan) in the forest and valley countries; trees and bushes **swaying in the wind**, harder before rain; forest seen to the horizon instead of stopping at 720 m. | A detailed tree (about 300 triangles) near you, the present one in the middle distance, and beyond that **impostors**: a picture of the tree on a card that always faces you, drawn in one call. Wind as a sway in the trees' shader (no simulation). | Instancing keeps it to a few draw calls; the trees' triangles go up several times near you. The impostors make the far forest nearly free. |
| **PC4: Grass you can walk through** | Real blades of grass, heather and rushes round you (to about 40 m), leaning in the wind and pressed flat in the wheel tracks and the ruts; in snow, the tips poking through. | One instanced draw of blade clumps placed by the same rule as today's clutter (so all players see the same), bent in the shader by the wind, and read against the rut map so it lies down where wheels have been. Drawn only: the wheels do not feel it. | One or two draw calls and a few hundred thousand small triangles near you; the setting is the count. |
| **PC5: Finer ground and rock** | The ground near you no longer looks like it sits on 2.5 m triangles: small rises and hollows; cliffs with proper rock layering that follows the face instead of being painted from above; stones with real relief. | The ground's near tiles cut finer (a 1.25 m grid, with heights between the survey's points shaped by noise, *drawn only*: the wheels still read the 2.5 m survey, as now); rock textured "from three sides" so steep faces are not smeared; detail relief by normal maps made in code. | More ground triangles near you (about four times in the nearest ring); a few more picture reads per pixel. |
| **PC6: Air and distance** | Haze that is thicker in the valleys and lifts on the tops; the haze brighter towards the sun (light scattering in the air); far hills going blue-grey; low mist lying in the valleys at dawn and in rain; god-rays through gaps in the cloud. | Height fog and aerial perspective in the ground's and the sky's shaders (one rule shared by everything drawn, as the haze is now); the far skylines replaced by real low-detail hills round the estate, made from the same seed. | Cheap (shader maths); the far hills are one mesh. |

Things I considered and **would not do**, with the reasons:
- **Screen-space reflections, real-time global illumination, ray tracing.** WebGL cannot do them at a usable speed, and the game's look does not call for them.
- **Volumetric clouds.** Beautiful, but heavy per pixel for a sky you mostly look across, not up at. The shader layer is the right cost.
- **A separate PC engine (Godot).** Nothing here needs one (see `docs/GODOT_PORT.md`); all six stages are Three.js.

## How each would be checked

Each stage would get:
- before-and-after pictures in headless Chromium, in both looks and several countries: the barn, the forest, the farm, a cliff, a ford, dusk;
- triangles and draw calls from fixed views (the readout's last lines);
- `tests/tier.test.ts` keeping the light tier unchanged;
- a menu setting to turn it off and compare;
- test steps for desktop and PC VR.

The PC's frame rate is yours to read from the frame-rate check. I'd ask for a number after PC1, since shadows are the stage that could cost the most.

## Questions for you

1. **Order.** Shadows first (the biggest change, the biggest cost), then light and colour, then trees, grass, ground, air? Or would you rather start with something else?
2. **What PC?** Roughly what graphics card do you test on, and do you play PC VR as well as flat screen? This sets how far shadows reach and whether the cascades are 2 or 3.
3. **Cel look or plain on PC?** Should the PC work aim at both looks or mainly one? Shadows, trees and grass suit both; ambient occlusion and bloom are softer, so they mostly suit the plain look.
4. **Wind.** Trees and grass swaying is drawing only: is it fine that they follow the fixed wind the grass sheen, snow ripples and clouds already use (the weather model has no wind of its own)? Or should I add a wind to the weather first, so the smoke, the rain, the trees and the grass all agree?
5. **Broadleaf trees.** Birch, oak and rowan in the forest and valley countries, and the snow country's conifers kept? Any trees you particularly want on these estates?
