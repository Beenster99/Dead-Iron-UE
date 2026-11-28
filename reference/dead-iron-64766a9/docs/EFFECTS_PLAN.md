# Effects: an audit, and a plan for shaders

The owner's ask (23 Nov 2026): "do an audit of the effects in the game. So water, smoke, heat, rust, dirt, mud, all these kind of things. And assess what has been done with shaders, particles, with its textures, because what I'm looking for is to upgrade overall the special effects in the game using shaders where appropriate. Come up with a plan for shaders and where I can apply them to improve the look of the game. Once I see the plan, I'll approve or review it."

**Status:** the owner's answers (23 Nov 2026): **start with mud; two tiers of every effect, the PC's and a cheap form for the Quest; mud stays until washed off by water, and there is to be a hand tool to wash trucks at the barn; both looks, cel and plain, tested.** **FX1 (mud) is built** (change set 195), with its washing tool, the pressure washer at the barn (change set 206). Next: FX2 (wet). The rest is not built.

(As first written:) a plan only. Nothing here is built. It sits beside `docs/PC_SCENERY_PLAN.md` (the world: shadows, light, trees, grass, ground, air), which it does not repeat: this one is about the **effects on and round the trucks and the weather**.

**How the audit was made:** by reading the drawing code (`src/view/`, `src/app/App.ts`, `src/app/toolkit.ts`) as it stands on the live branch at change set 194. No pictures were taken for it, so "how good it looks" below is judged from how each thing is made, not from looking at it.

## The words used

- **Shader:** a small program the graphics card runs for every point and every pixel of a thing as it is drawn. It decides the colour. Anything worked out in a shader costs the processor nothing, and can change every frame for free.
- **Particles:** many small things (drops, puffs, clods) each moved by the processor every frame and drawn together.
- **Texture:** a picture a surface wears. Every texture in this game is made in code at start-up; none is downloaded.

## The audit

| Effect | How it is made today | Verdict |
|---|---|---|
| **Exhaust smoke, steam** | PC: lit, turning, fraying sprites from a made cloud picture, sorted, one draw call (change sets 152, 176). Quest: soft round dots. How much and what colour is the engine model's. | **Good on PC.** Recently done. Nothing casts or takes a shadow from it. |
| **Water in burns and tarns** | One mesh. PC: a shader with sky reflection (more at a glancing look), sun glint on ripples, moving foam (change set 175). Quest: flat colour with drifting bands. | **Good on PC.** |
| **Water thrown by a truck** | PC: lit streak drops, mist, foam, ripple rings, a bow wave. Quest: white dots. | **Good on PC.** |
| **Water left behind** | Nothing. A truck comes out of a ford dry, leaves no wet tracks, sheds no water. | **Missing.** |
| **Mud thrown by wheels** | Brown **dots**, one draw call, both tiers. Thrown up and back from a spinning wheel; they vanish in the air or at the ground. No light on them, no shape, nothing left where they land. | **The weakest effect in a game about mud.** |
| **Mud and dirt on the truck** | In the paint shader: one number for the body and one for the wheels. The body browns **from the bottom up to a ragged line**; a wheel from the tread in. One flat brown. Washed off by wading. | **Basic.** No splatter where wheels throw it, no difference between wet mud and dried, no dust, no streaks when washed. |
| **Rust, faded paint, moss, holes** | In the paint shader: 64 x 64 pixel pictures made in code; where a picture says the paint is gone, rusty steel shows, more with age and more toward the sills; moss on up-facing faces; rusted-through holes. Restoration work (bare, primed, painted, welded) is a 3D picture per part. | **Good in character** (the crisp-pixel look). Flat: rust, bare steel, primer and fresh paint all take light the same way; no streaks, no relief. |
| **Glass** | A flat, unlit, see-through tint; grime makes it more opaque and browner. Missing panes are cut out. | **Basic.** No reflection of the sky, no rain on it, no dust, no wiper arc. |
| **Headlamps** | One spot light (your truck's, or your head torch) and a bright disc on each lens. PC flat screen adds a glow round bright things. | **Basic.** No visible beam in rain, fog or dust. |
| **Rain and snow falling** | Streaks placed wholly in a shader, one draw call; in the snow country they fall as snow. The ground darkens and softens with wetness; pressed ruts fill as puddles of one flat colour. | **Fair.** Nothing happens where a drop lands; nothing gets wet to look at except the ground's colour; the puddles do not reflect. |
| **Snow lying** | The snow country's ground has ripples, drifts, lee shade and packed wheel marks in its shader. | **Fair.** Trucks and roofs never whiten; wheels throw no powder. |
| **Dust** | Nothing, anywhere. | **Missing.** |
| **Heat** | Nothing: no shimmer over a stack or a hot engine, no glow. A boiling radiator steams (the smoke system) and the gauge reads it. | **Missing.** |
| **Leaks and drips** | A few small plain spheres falling (radiator leak, an oiled lever, the oil can's squirt). | **Basic**, and small on screen. |
| **Workshop tools** | The tools move, the bolts turn, the surface changes state under them. I found no sparks from the grinder, no arc or flash from the welder, no dust from the wire brush, no mist from the paint can. | **Missing** (as far as I found). |
| **The ground's own effects** | A large shader: hill colours, softness, ruts and their shaded edges, wheel marks, wind sheen on grass, wetness. On PC real grass lies down in wheel tracks. | **Good.** Covered by the scenery plan. |
| **Clouds, sky, shadows, tone, glow** | Shader clouds; sky by the hour; PC sun shadows, tone mapping, corner shading and glow. | **Good.** Covered by the scenery plan. |

**In one line:** the air and the water have had their PC upgrade. What is left behind is everything **on the truck's skin** (mud, dirt, wet, rust, glass), everything **the wheels throw that is not water** (mud, dust, snow), and **heat and sparks**, which do not exist yet.

## The plan

Each stage is a piece that can be tested on its own. The order is my recommendation: it starts with what the game is about.

Rules kept throughout:
- **Model, not script.** Every effect is driven by numbers the simulation already has (wheel slip, the ground's softness and wetness, speed, engine temperature, the weather). Where a new number is needed it is said below.
- **Drawing only**, so a tier setting each, PC first. The Quest keeps what it has unless a cheap form is named.
- **Both looks.** In the cel look each effect is cut to flat tones, as the smoke and clouds are.
- **No new dependency.** All of it is Three.js as installed.

| Stage | What you would see | How (where the shader goes) | Cost |
|---|---|---|---|
| **FX1: Mud that looks like mud** | Clods and strings of mud thrown off the tyres, lit and tumbling, with fine spatter; dark splats left on the ground where they land; **mud on the truck where the wheels actually throw it**: fans up the arches, along the sills, up the tail and the cab back, spotted rather than a tide line; wet mud dark and shiny, **drying over minutes to pale and matt**; rain and wading wash it down in streaks. | Particles: the dots become lit, stretched lumps (the water spray's method, in brown). The truck's paint shader gets a **mud pattern worked out per pixel**: distance behind and above each wheel, broken up by noise, in place of the bottom-up line; two more numbers per truck (how wet her mud is, how much has been washed). Ground splats go into the rut picture the ground already reads. | Particles: one or two draw calls. Paint shader: a few more sums per pixel on the truck. A cheap form of the splatter pattern could go to the Quest, since it replaces the present line rather than adding to it: to be measured on the headset. |
| **FX2: Wet** | In rain the trucks darken and **shine**; water beads and runs on paint and glass; puddles and wet ruts **reflect the sky**; drops make rings in puddles and small splashes on hard ground and on the bonnet; a truck out of a ford is wet to her waterline, **sheds water**, and leaves dark wet tracks that dry. | A wetness number per truck (from the rain falling on her and how deep she last waded: both are the model's). Paint shader: darker, with a sharp highlight from the sun and a little sky reflection. Ground shader: the puddles take the water's own lighting rule (`waterShade.ts`), and rain rings are drawn in the shader, not as particles. Wet tracks go in the rut picture. | Shader sums only, plus a small pool of splash sprites. |
| **FX3: Dust** | Wheels on dry gravel and dry earth raise tan dust that hangs and drifts on the wind, more with speed and far more with wheelspin; a dry track behind a moving truck; a **dust film** building on her paint and glass in dry weather, which rain washes. None when the ground is wet. | Particles: the smoke's billows, in the ground's own colour, lit the same way. Raised from the wheels by speed, slip, the surface under them and the ground's wetness. The film is one more term in the paint and glass shaders. | One draw call per truck that is raising dust. A dots form for the Quest is cheap. |
| **FX4: Paint, rust and steel that take the light** | Fresh paint with a soft shine and old paint chalky; bare ground steel bright and directional; primer dead flat; rust rough and dark with **streaks running down** from seams, bolts and holes; pitted edges that catch the light as relief; a restored truck visibly gleams beside a wreck. | The paint shader already knows, per pixel, whether it is paint, rust, bare, primed or painted. Give each its own shine and roughness, a streak pattern (noise stretched downward below rust), and relief worked out from the paint picture's own edges (no new pictures to store). | Shader sums only. PC. The pixel character is kept: this changes how the pixels are lit, not their size. |
| **FX5: Glass and lamps** | Windscreens that reflect the sky at a glancing angle and are clear straight through; rain drops and runs on the glass, a wiped arc if she has wipers; dust and grime with finger-clean patches; **headlamp beams you can see** in rain, fog, dust and smoke; a soft halo round a lit lens. | Glass: its own small shader (the water's reflection rule, plus drops and dust). Beams: a see-through cone per lamp whose brightness goes with the fog, rain and dust in the air. | Small. The beam cones are two draw calls for your own truck. |
| **FX6: Sparks, arcs and workshop air** | The grinder throws a fan of orange sparks that bounce and die; the welder's arc is a hard blue-white flicker that lights the panel and your hands, with a curl of smoke; the wire brush raises rust dust; the paint can blows a visible mist cone; hot weld metal glows and fades. | Particles: sparks as short lit streaks (the water drops' method, glowing, no light of their own). One small flickering light for the arc. Glow as a term in the work picture's shader (a welded cell remembers when it was made). | Small, and only while a tool is working. |
| **FX7: Heat** | Shimmer above the exhaust stack and over a hot bonnet, stronger when she is worked hard or boiling; a dull red glow on a manifold at night after a long pull. | Shimmer is a bending of the picture behind it, which needs the finished picture to read from: it fits into the PC's existing after-passes on a **flat screen only**. The glow is a term in the engine parts' material, by the model's temperature. | Shimmer: one more after-pass, flat screen only. **Not possible in the headset** the proper way (the same limit as corner shading and glow). Glow: free, everywhere. |
| **FX8: Snow that lies and flies** | In the snow country a standing truck whitens on her up-facing surfaces as it snows and sheds it when she moves or warms; wheels throw powder; breath-like vapour from a cold exhaust lingers longer. | Paint shader: the moss rule (up-facing faces) in white, by how long she has stood in falling snow. Powder: the dust's particles, white. | Shader sums and one draw call. |

### What I would not do, and why

- **Smoke and dust that cast shadows on the ground.** Costly for a small gain.
- **True reflections of the scene in paint, glass or puddles.** WebGL cannot do them at a usable speed. Reflecting the **sky's colours** is cheap and reads as wet or glassy, which is all that is wanted.
- **Fluid simulation for mud or water.** The model already says where mud and water are; the effects only need to draw it.
- **Heat shimmer in VR.** See FX7.

### How each stage would be checked

- Before and after pictures in headless Chromium, in both looks, by day and at dusk.
- Draw calls and triangles from fixed views.
- `tests/tier.test.ts` keeping the Quest's picture unchanged unless a Quest form is agreed.
- A setting on the menu to turn each off and compare.
- Desktop and VR test steps. Frame rates are the owner's to read (the frame-rate check on the yard radio).

## Questions for the owner (answered: see Status)

1. **Order.** Mud first, then wet, dust, paint and rust, glass and lamps, sparks, heat, snow? Or is something else nearer the top for you?
2. **Quest.** PC only, as with the scenery work, or do you want the cheap forms (mud splatter pattern, dust dots) tried on the Quest too?
3. **How dirty.** Should a truck's mud and dust persist for the whole game until washed (rain, a ford), or also be cleanable by hand at the barn (a hose or a bucket would be a new tool)?
4. **Look.** Both looks, or mainly the cel look as you chose for the scenery?
