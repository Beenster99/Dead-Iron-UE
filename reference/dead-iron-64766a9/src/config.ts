import type { FaunaKind } from './view/faunaView';
import type { Bird } from './audio/ambienceModel';
/**
 * Every tunable number in the game, with a note on what it does. Change things here, not
 * inline in the code. Units are SI unless said otherwise: metres, kilograms, seconds, radians
 * (degrees where a number is written `Deg`), newtons, newton metres.
 *
 * The truck's layout is in her own DESIGN FRAME: x to her right, y up from the ground she
 * stands on (at rest, on firm ground), z toward her tail (so forward is -z, as in three.js),
 * the origin on the ground midway between the axles.
 */
export const CONFIG = {
  /** The simulation ticks at this rate whatever the display does (core/loop.ts). */
  /** Each tick the truck is moved in `substeps` smaller steps (240 a second): her tyres and driveline are stiff. */
  /** A truck standing dead with nobody at her, still for `sleepAfter` s, is not stepped until something is done to her (sim/simulation.ts). */
  /** `frameSnap`: a frame's time within this share of the headset's own frame interval (1/72 s on the Quest) is taken as exactly that interval, so the truck's drawn pose between ticks never wobbles (App.frameTime). */
  tick: { rate: 60, maxTicksPerFrame: 4, substeps: 4, sleepAfter: 4, frameSnap: 0.15 },

  xr: {
    /** Render-target scale; 1.0 is the headset's recommended resolution. */
    framebufferScale: 0.85,
    /** Fixed foveation 0..1 (sharper middle, cheaper edges). */
    foveation: 0.7,
    /** Quest 3 can run 72 / 90 / 120 Hz; the target for this game is a steady 72. */
    targetFrameRate: 72,
    /**
     * The foveation governor (app/xrGovernor.ts): when frames run long, foveation is raised a step
     * (up to `max`) and eased back after a long calm. A window is half a second.
     */
    governor: { on: false, max: 1, raise: 0.25, lower: 0.1, slowFactor: 1.2, calmFactor: 1.05, slowWindows: 2, calmWindows: 60 },
    /**
     * Playing seated (owner, 17 Nov 2026: "sitting down in real life, and you jump out the truck,
     * you're at sitting height"). On foot in VR, when you get out of a truck or put the headset
     * on, your real eyes are measured: lower than `seatedBelow` m off the floor, you are lifted
     * so your eyes are at `standEye` m, a standing person's. Stand up for real (eyes more than
     * `stoodUp` m above where the lift puts them, for `stoodFor` s) and the lift is taken off.
     * Crouching to look under a truck is not undone: it is measured only at those moments.
     */
    /** The jump button (A) within `near` m of a truck's bed or deck (spec.loadFloor) lands you up on it; up there the floor follows your feet, eased at `speed` m/s (owner, 21 Nov 2026: he could not get onto the bed to put equipment in it). */
    bedHop: { near: 1.4, speed: 3 },
    /** The frame rate on your wrist (view/wristCard.ts): with the readout on, in VR on foot, a card `width` m wide `above` m over the left hand, written every `every` s. */
    wrist: { width: 0.12, above: 0.07, every: 0.25 },
    /**
     * The hands' lasers (view/handLaser.ts; owner, 23 Nov 2026): a line from a free hand, shown only
     * while it is on something clicked from a distance (the menu card, the barn's board, a plan
     * board's sheet) within `range` m; `width` m thick, a dot of `dot` m radius where it lands;
     * `colour`, its `opacity`, and how bright its far end is (`tail`, of the near end's). The boards
     * are looked for every `every` frames per hand, the menu card every frame. Off and on from the
     * menu's Settings (`deadiron.laser`).
     */
    laser: { range: 6, width: 0.0018, dot: 0.008, colour: 0xff3a2a, opacity: 0.9, tail: 0.3, every: 2 },
    seated: { seatedBelow: 1.35, standEye: 1.65, stoodUp: 0.25, stoodFor: 1.5 },
  },

  /** The renderer on a flat screen: at most this many screen pixels to a CSS pixel (a sharper picture costs more to draw). Set by the quality tier (CONFIG.tiers). */
  render: { pixelRatio: 2 },

  /**
   * QUALITY TIERS: one game, drawn in more or less detail by what it runs on (src/tier.ts).
   * `light` is for standalone headsets (the Quest 3 in its own browser) and tablets and
   * phones; `high` for a PC's browser, on its screen or with a PC VR headset. Chosen by the
   * device (the browser's name for itself), or on the first page, or `?tier=light|high`.
   *
   * THE RULE: a tier only changes how the world is DRAWN, never what it IS. The trucks, the
   * mud the wheels feel, the dig map, the trees that are solid and take the winch, the faults,
   * the parts and everything shared in a game together are the same in every tier, so a
   * Quest and a PC play in one room. `tests/tier.test.ts` refuses any setting here that the
   * simulation reads, and checks the light tier is the game's settings as they stand (the
   * numbers tuned on the Quest at 72 Hz).
   *
   * Each tier names the same settings, by their path in CONFIG; they are laid over CONFIG once,
   * after the place and its biome (world/region.ts), before anything is drawn. `hazeScale`
   * multiplies the biome's own haze (the snow country is mistier than the forest in both).
   *   render.pixelRatio      flat screen: screen pixels to a CSS pixel, at most
   *   xr.*                   the headset's picture: resolution scale, foveation (cheaper
   *                          edges), refresh rate asked for (a PC VR headset runs 90)
   *   terrain.detail         the ground's levels of detail by distance (finer nearer)
   *   terrain.treeRange      the plantation drawn out to (m)
   *   terrain.surfaceDetail.bumpTo, trackLines.fadeTo   the ground's close detail drawn out to (m)
   *   terrain.clutter.range, .max   tufts and stones round the eye: how far, how many
   *   scenery.bushRange      bushes and reeds drawn out to (m)
   *   scenery.smallRange     bridges' decks and field gates drawn out to (m) (W6)
   *   scenery.fauna          deer herds and bird flocks (each player's own, never shared)
   *   sky.clouds.layers      the clouds' picture read once (light) or twice (frayed edges)
   *   shadows.on, .size, .radius   the sun's shadows (PC1): on or off, the map's points a side, how far round you (m)
   *   post.tone, post.chain  light and colour (PC2): tone mapping; the flat screen's ambient occlusion and glow
   *   trees.look             the plantation as one cone (simple) or kinds of tree, swaying, to the haze (rich, PC3)
   *   grass.on               real grass round you, in the wind, lying down in wheel tracks (PC4)
   *   terrain.fine.on, terrain.rockFaces.on   finer near ground; crags and cracks on rock faces (PC5)
   *   air.on, air.hills.on   haze lying in the valleys and lit by the sun, mist; hills beyond the estate (PC6)
   *   dig.patch.span         the patch of ground round the eye drawn with its ruts as shapes (m; a multiple of 5)
   *   spray / splash / smoke .count   the most mud clods, water drops and smoke puffs in the air
   *   mirrors.pixels, .every, .samples, .minPixels   a working door mirror's picture: its size, how often, smoothing, the smallest thing in it
   *   smoke.look             the exhaust's smoke as soft dots (cheap) or lit, fraying billows
   *   splash.look            water thrown up as white dots (cheap), or lit streaks of spray with mist, foam, ripples and a bow wave
   *   waterLook.look         the burns and tarns flat-coloured (cheap), or lit: rippled, glinting, the sky in them
   *   net.detailRange, net.bake      how near another truck must be to be drawn with her small
   *                          parts, and to be drawn whole rather than as one baked shape (m)
   */
  tiers: {
    light: {
      label: 'Light (standalone headset, tablet)',
      hazeScale: 1,
      set: {
        'render.pixelRatio': 2,
        // (24 Nov 2026: a little under the recommended size and a stronger foveation, to hold 72 Hz; `?scale=` and `?fov=` try others.)
        'xr.framebufferScale': 0.85,
        'xr.foveation': 0.7,
        'xr.targetFrameRate': 72,
        'terrain.detail': [
          { every: 1, within: 60 },
          { every: 2, within: 160 },
          { every: 4, within: 360 },
          { every: 8, within: 800 },
          { every: 16, within: 1e9 },
        ],
        'terrain.treeRange': 420,
        'terrain.surfaceDetail.bumpTo': 40,
        'terrain.trackLines.fadeTo': 450,
        'terrain.clutter.range': 24,
        'terrain.clutter.max': [700, 260],
        'scenery.bushRange': 170,
        'scenery.smallRange': 450,
        'scenery.fauna.herds': 8,
        'scenery.fauna.flocks': 5,
        'sky.clouds.layers': 1,
        'shadows.on': false,
        'post.tone': 'none',
        'post.chain': false,
        'trees.look': 'simple',
        'grass.on': false,
        'workLights.ownLight': false,
        'terrain.fine.on': false,
        'terrain.finePatch.within': 34,
        'terrain.rockFaces.on': false,
        'air.on': false,
        'air.hills.on': false,
        'shadows.size': 4096,
        'shadows.radius': 160,
        'weather.view.drops': 900,
        'weather.view.box': 16,
        // (20 m since change set 250, the lighter ground: was 30. `?ground=old` brings 30 back.)
        'dig.patch.span': 20,
        'spray.count': 220,
        'spray.look': 'dots',
        'truckPaint.mudRich': false,
        'splash.count': 420,
        'splash.look': 'drops',
        'waterLook.look': 'flat',
        'smoke.count': 110,
        'smoke.look': 'dots',
        'restore.maskStep': 2,
        'mirrors.pixels': 256,
        'mirrors.every': 3,
        'mirrors.samples': 0,
        'mirrors.minPixels': 8,
        'net.detailRange': 9,
        'net.bake.parked': 28,
        'net.bake.moving': 95,
      } as Record<string, unknown>,
    },
    high: {
      label: 'High (PC, PC VR)',
      hazeScale: 1.5,
      set: {
        'render.pixelRatio': 2,
        'xr.framebufferScale': 1.0,
        'xr.foveation': 0.2,
        'xr.targetFrameRate': 90,
        'restore.maskStep': 1,
        'mirrors.pixels': 512,
        'mirrors.every': 1,
        'mirrors.samples': 4,
        'mirrors.minPixels': 3,
        'terrain.detail': [
          { every: 1, within: 100 },
          { every: 2, within: 260 },
          { every: 4, within: 560 },
          { every: 8, within: 1200 },
          { every: 16, within: 1e9 },
        ],
        'terrain.treeRange': 720,
        'terrain.surfaceDetail.bumpTo': 60,
        'terrain.trackLines.fadeTo': 700,
        'terrain.clutter.range': 38,
        'terrain.clutter.max': [1800, 650],
        'scenery.bushRange': 300,
        'scenery.smallRange': 800,
        'scenery.fauna.herds': 12,
        'scenery.fauna.flocks': 8,
        'sky.clouds.layers': 2,
        'shadows.on': true,
        'post.tone': 'neutral',
        'post.chain': true,
        'trees.look': 'rich',
        'grass.on': true,
        'workLights.ownLight': true,
        'terrain.fine.on': true,
        'terrain.finePatch.within': 70,
        'terrain.rockFaces.on': true,
        'air.on': true,
        'air.hills.on': true,
        'shadows.size': 8192,
        'shadows.radius': 160,
        'weather.view.drops': 2400,
        'weather.view.box': 24,
        'dig.patch.span': 40,
        'spray.count': 400,
        'spray.look': 'clods',
        'truckPaint.mudRich': true,
        'splash.count': 1600,
        'splash.look': 'spray',
        'waterLook.look': 'lit',
        'smoke.count': 180,
        'smoke.look': 'billows',
        'net.detailRange': 18,
        'net.bake.parked': 50,
        'net.bake.moving': 170,
      } as Record<string, unknown>,
    },
  },

/**
   * A TRIAL of a cel-shaded look (the owner, Nov 2026: "Do you think a shaded cell type of art
   * style would work for this game?"). On with the first page's tick box or `?style=cel`. Every
   * surface's light is cut into `bands` flat steps instead of shading smoothly, the sun is
   * made `sun` times stronger and the sky's even glow `glow` times weaker, so shapes read by
   * blocks of light and shade.
   *
   * Second go (the owner: "I don't get a cell shaded look with the check box, I get more pixel
   * shading"): the look is now made of three things together.
   *   flat colour  the truck's pixel paint (its grain and rust) and the ground's speckle are
   *                switched off, so every surface is one plain colour;
   *   bands        the light in `bands` steps, as before (2: lit or in shade);
   *   lampLeast    a lamp's light (headlamps, head torch) is stepped too, but any surface it
   *                reaches gets at least this share of a step, so a beam meeting the road at a
   *                shallow angle still lights it, fading with distance, instead of rounding
   *                down to nothing past a pool by the bonnet (owner, 23 Nov 2026; 0: as before);
   *   ink          a dark line round every solid thing (trucks, trees, buildings, rocks, deer,
   *                tools, people; not the ground, sky or water). Made by drawing those things
   *                a second time, slightly fattened, in `ink.colour`, showing only their far
   *                sides: what sticks out round the edge is the line. Its thickness is
   *                `ink.width` of the distance to it (so it is about the same on the screen
   *                near and far), never less than `ink.min` m nor more than `ink.max` m. This
   *                second drawing is the cost: roughly half as much again to draw.
   */
  cel: { bands: 2, sun: 2.0, glow: 0.5, lampLeast: 1, ink: { colour: 0x15140f, width: 0.0042, min: 0.0015, max: 0.8 } },

    /**
   * The view from behind (desktop, the O key; it is remembered). The camera stands back from
   * your eyes along the way you look: `back` m and `up` m higher on foot, a little to the
   * right (`side`) so you can see past yourself; in the seat `seatBack` and `seatUp`, to take
   * in the whole truck. It never goes lower than `clear` m above the ground. Zoomed between
   * `zoom` (shares of those distances) by the mouse wheel, a controller's D-pad up / down on foot
   * or its right stick held in with RT / LT in the seat, `zoomRate` a second.
   */
  /**
   * WORKING DOOR MIRRORS (view/mirror.ts; the owner's ask, 21 Nov 2026, for backing up). A
   * mirror is the world drawn once more, small, from your eye as seen in the glass, and worn by
   * the glass: one picture for both eyes in the headset, the small things left out of it. A test
   * for now: the Ranger's left mirror, the driver's side, drawn only while you sit in her.
   *   on        false: the glass is plain grey, as before (`?mirror=off` too)
   *   kinds     the kinds that have working mirrors, and which (`mirrorL`: her left, `mirrorR`: her right)
   *   pixels    the picture's long side (px) (a tier setting)
   *   every     drawn every this many frames: 3 at the Quest's 72 is 24 times a second (a tier setting;
   *             it was 2 until change set 254: the mirror's frames are the heavy ones, so fewer of them)
   *   samples   smoothing of its edges, 0 for none (a tier setting)
   *   minPixels anything that would be less than this across in its picture is left out of it (a tier setting)
   *   far       how far it sees (m): as far as the eyes, so the sky and the hills are in it
   *             (its narrow view leaves most of the world undrawn whatever the distance)
   *   toeDeg    how far each mirror's head is turned in toward the cab (a drawing number: a real
   *             one is set so the driver sees back down her side)
   */
  mirrors: { on: true, kinds: { ranger: ['mirrorL'] } as Record<string, string[]>, pixels: 256, every: 3, samples: 0, minPixels: 8, far: 2600, toeDeg: 20 },
  /**
   * SUN SHADOWS (docs/PC_SCENERY_PLAN.md stage PC1; view/sunShadows.ts). Drawing only; `on` is a
   * tier setting (off on the light tier, on for the PC). One map `size` points a side covering
   * `radius` m either side of you as the sun sees it (8192 over 160: a point every 4 cm), drawn
   * from `depth` m up the sun's line (so a hill or tree between the sun and you still casts);
   * the shadows fade out from `fadeFrom` of the way to its edge. `darkness`: how much of the
   * sun's light a shadow takes away (the sky's glow still lights it). `bias`, `normalBias`: the
   * usual small offsets that keep a surface from shadowing itself in speckles. `least`: below
   * this sun strength (deep dusk) nothing is cast. `recheck`: frames between looking over which
   * things cast and take shadows. `?shadows=off` in the address turns them off, to compare.
   */
  shadows: { on: false, size: 4096, radius: 160, depth: 600, fadeFrom: 0.75, darkness: 0.8, bias: -0.0003, normalBias: 0.05, least: 0.08, recheck: 90 },
  /**
   * THE PC'S TREES (docs/PC_SCENERY_PLAN.md stage PC3; view/treeField.ts, view/treeSway.ts).
   * Drawing only; `look` is the tier setting ('simple': the one-cone plantation in tiles, as on
   * the Quest; 'rich': kinds of tree by the country's `scenery.treeMix`). The full shapes within
   * `near` m (they cast the shadows, so at least `shadows.radius`), simple ones out to
   * `terrain.treeRange`, a few triangles each out to `far` m; sorted again each `resort` m you
   * move. `wind`: how far a crown's top moves (`amp`, m, at the tree's own size) and how fast
   * its slow swing goes (`speed`, radians a second). `colours`: what the kinds have of their own.
   */
  trees: {
    look: 'simple' as 'simple' | 'rich',
    near: 180,
    far: 2300,
    resort: 12,
    wind: { amp: 0.32, speed: 0.9 },
    colours: { pineBark: 0x8a5238, birchBark: 0xd9d5c9, birchBand: 0x3a3632, berries: 0xb8322a },
  },
  /**
   * GRASS YOU WALK THROUGH (docs/PC_SCENERY_PLAN.md stage PC4; view/grassField.ts). Drawing only;
   * `on` is the tier setting (off on the light tier; never in the snow country). A clump of
   * `blades` blades (each `width` across in the clump's own 1 m frame) in each square `cell` m a
   * side of open ground out to `range` m, `bare` of them left empty (more in broad drifts); grass
   * `height` m tall (least, most), rushes `rush` m where the softness is over `wetFrom`; none
   * steeper than `steepest` (the ground's facing's upward part). Worked out by squares of `chunk`
   * m (a whole number of cells), the copies gathered again each `step` m you move, at most
   * `max`. Under a tree's crown (within `canopy` m of a trunk of the usual size) only
   * `underTrees` of the clumps grow; none in a trail's or track's wheel lines. Where the rut picture is from `pressFrom` to `pressFull` dark (a wheel's mark to a
   * rut) the blades lie down to `flat` of their height. `wind`: the tips move `amp` (in the
   * clump's frame), in gusts `across` m apart running at `speed`. `?grass=off` to compare.
   */
  grass: {
    on: false,
    range: 26,
    cell: 0.28,
    chunk: 7,
    step: 1.5,
    blades: 7,
    width: 0.07,
    height: [0.2, 0.45] as [number, number],
    rush: [0.45, 0.85] as [number, number],
    wetFrom: 0.45,
    bare: 0.15,
    canopy: 3.2,
    underTrees: 0.12,
    steepest: 0.75,
    max: 26000,
    pressFrom: 0.05,
    pressFull: 0.3,
    flat: 0.85,
    wind: { amp: 0.12, speed: 1.8, across: 9 },
  },
  /**
   * THE AIR (docs/PC_SCENERY_PLAN.md stage PC6; view/airHaze.ts, view/terrainView.ts). Drawing
   * only; `on` and `hills.on` are tier settings (off on the light tier). `?air=off`, `?hills=off`.
   * - A low haze in the valleys: `density` per m at its base (the estate's heights `base` share up
   *   from the lowest), halving every `halve` m higher; thicker by `dawn.extra` (squared) at
   *   `dawn.peak` h after sunrise, gone `dawn.hours` either side; by `wet` times the weather's rain
   *   or fog; thinner by `noon` at midday.
   * - The sun's light in the haze: `glow` of its colour, looking towards it (`toward`: how
   *   narrowly; higher, a tighter patch round the sun).
   * - `hills`: rings of ground beyond the estate's edge at `rows` m out, rising after `start` m over
   *   `grow` m into low hills up to about `height` m, in smooth noise of `size` m.
   */
  air: {
    on: false,
    density: 0.0011,
    base: 0.2,
    halve: 40,
    dawn: { peak: 0.6, hours: 2.2, extra: 3 },
    wet: 1.6,
    noon: 0.5,
    glow: 0.45,
    toward: 6,
    hills: { on: false, rows: [0, 60, 120, 200, 300, 420, 560, 740, 960, 1250, 1650, 2500], start: 80, grow: 520, height: 230, size: 900 },
  },
  /**
   * LIGHT AND COLOUR (docs/PC_SCENERY_PLAN.md stage PC2; view/postChain.ts). Drawing only; the
   * tier settings are `tone` and `chain` (both off on the light tier).
   * - `tone`: 'neutral' rolls off light brighter than the screen can show, keeping colours ('none':
   *   cut off at white, as before); `exposure` scales the whole picture's light first (1.4: as
   *   bright on average as before, measured, since the curve takes a little off the darks). In VR too.
   * - `chain`: on a flat screen, the scene drawn into a picture (edges smoothed with `samples`)
   *   and then:
   *   - `ao`, ambient occlusion: corners, the ground under a truck and the inside of arches darker
   *     where the sky's light reaches less; looked for within `radius` m, `samples` directions,
   *     `thickness` (m) how deep a thing in front is taken to be, `falloff`/`exponent` how it
   *     thins with distance; `blend` how much of it is laid on (less in the cel look, whose shading
   *     is flat).
   *   - `bloom`: a glow round only what is brighter than `threshold` (1: white; the cel look's
   *     strong sun lights faces past white, so its threshold is higher), spread `radius`, at `strength`.
   * `?post=off` turns both off, to compare; the menu's Settings line turns the chain off.
   */
  post: {
    tone: 'none' as 'none' | 'neutral',
    exposure: 1.4,
    chain: false,
    samples: 4,
    ao: { radius: 0.9, exponent: 2, thickness: 1.2, falloff: 1, samples: 16, cel: { blend: 0.75 }, plain: { blend: 1 } },
    bloom: { radius: 0.45, cel: { strength: 0.2, threshold: 1.8 }, plain: { strength: 0.3, threshold: 1.1 } },
  },
  thirdPerson: { back: 3.4, up: 0.35, side: 0.55, seatBack: 10, seatUp: 2.2, clear: 0.5, zoom: [0.35, 3] as [number, number], zoomRate: 1.2 },

  /**
   * Camera views from the driving seat with a game controller (player/seatCamera.ts; Workboat
   * World's helm camera): Y cycles inside, orbit and flyby.
   *   orbit   `lengths` of her length off (at least `minDist` m), the right stick turning it
   *           round and up or down at `rate` rad/s between `pitchMin` and `pitchMax`, looking
   *           at her `up` lengths above her origin, eased over `tau` s, never nearer the ground than `clear` m
   *   flyby   the spot `ahead` m along her course, `offset` m to the side (alternating),
   *           `height` m above the ground there; a new spot once she is `behind` m past it or
   *           `maxDist` m off; the look eases over `lookTau` s
   *   zoom    the right stick held pressed in, and RT / LT: the orbit distance scaled between
   *           `zoomMin` and `zoomMax`, the flyby lens down to `fovMin` of its field of view,
   *           at `zoomRate` (per s, as a log); round her the right stick held in and pushed
   *           up / down zooms too. The orbit's stick pushed up looks up (the camera goes lower).
   */
  seatCamera: {
    orbit: { lengths: 2.0, minDist: 8, rate: 2.0, pitchMin: 0.04, pitchMax: 1.2, up: 0.25, tau: 0.25, zoomMin: 0.4, zoomMax: 3, clear: 0.6 },
    flyby: { ahead: 32, offset: 9, height: 1.6, behind: 12, maxDist: 90, lookTau: 0.12, fovMin: 0.3 },
    zoomRate: 0.9,
    /** The mouse wheel in those views: one notch zooms as `wheel` s held would (change set 262). */
    wheel: 0.15,
  },

  /**
   * Recovery to the yard (App.recoverHold, Simulation.recover): held for `hold` s. Desktop:
   * Backspace; a controller: View and Menu together; VR: both sticks pressed in; a touchscreen: its button.
   */
  recover: { hold: 2 },
  /**
   * CALLING THE YARD (app/yardRadio.ts; owner, 17 Nov 2026: "the ability to kind of spawn another
   * truck, so you can pull your truck over ... I got stuck"). The yard sends one of each kind
   * out to you, new and healthy, with her own recovery kit, to stand on clear ground `near` m
   * from you (the nearest place found, out to `far`): no closer than `clear` m to anything solid
   * or `apart` m to another truck, on ground no softer than `soft` and no steeper than `slope`
   * (rise over run). Calling a kind already out brings that same truck to you again (not while
   * anyone is in her). Each call costs `cost` (sim/rewards.ts). Her id is `truck-<idFrom + the
   * kind's place in the list>`: one of the players' own (the recovery kit, back to the yard).
   */
  /**
   * The yard's card in VR (app/yardRadio.ts): it shows over your left wrist when that hand is
   * held within `wristNear` m of your eyes and `wristAhead` m in front of them for `wristHold`
   * s, and goes when it has been down `wristLet` s; it hangs `above` m over the hand. A line is
   * touched with the right hand within `touchDepth` m of the card's face (pushed through it:
   * picked); on foot it can be pointed at from up to `pointReach` m and picked with the trigger.
   */
  // (`deskPointer`: desktop, how far down the card the pointer goes for each pixel the mouse moves, the card's height being 1: about 300 pixels from top to bottom.)
  /*
   * (The menu by the Y button, docs/CONTROLS_PLAN.md: stood `buttonAhead` m in front of the eyes
   * and `buttonBelow` m down, `buttonScale` times the wrist card's size; shut if you walk
   * `buttonLeave` m from it.)
   */
  /**
   * THE HORN (owner, 22 Nov 2026; sim/systems.ts `hornShare`, audio/truckAudio.ts): an old
   * electric horn on the battery. `dead`: below this share of a full battery's volts it will not
   * sound. Its sound: a buzz at `hz` (the diaphragm), dropping to `flatHz` on a battery about to
   * give out, through a band about `ring` Hz (the trumpet), at `level` at most.
   */
  horn: { dead: 0.55, hz: 410, flatHz: 330, ring: 2400, level: 0.16 },
  /** The driving HUD (app/drivingHud.ts; desktop and touchscreen, never VR): how many times a second its readings are redrawn. */
  hud: { rate: 15 },
  /** The menu (app/yardRadio.ts, App.menuLines): the snap turn's steps (degrees) its setting goes round; how long (s) its controls list stays up in VR. */
  menu: { snapTurns: [15, 30, 45, 90], helpFor: 25 },
  yard: { wristNear: 0.42, wristAhead: 0.12, wristHold: 0.35, wristLet: 0.6, above: 0.14, touchDepth: 0.05, pointReach: 1.2, deskPointer: 0.0033, buttonAhead: 0.45, buttonBelow: 0.12, buttonScale: 1.6, buttonLeave: 1.5 },
  /**
   * THE HOME BASE AND ITS SHOP (owner, 19 Nov 2026: "you start in the workshop on foot with no
   * vehicles ... through the shop, you spawn your vehicles, and they should have a cost ...
   * multiple colours ... fully restored, partially restored ... or a wrecked one ... fully
   * equipped, or ... a set of shelves where you have all your rescue equipment"; sim/shop.ts,
   * sim/barn.ts, app/shopBoard.ts).
   *   budget      the money a game starts with (£); `rich` with the first page's testing box or
   *               `?money=rich` (`?money=<n>` any sum).
   *   price       a kind bought fully restored (£). `condition`: what share of that she costs
   *               restored, running but rough, or a wreck that will not start; `wear`: the age
   *               (sim/decay.ts, 0 new .. 1 thirty years in a hedge) each of the last two is
   *               dealt between. A rough one runs and has all she needs; she only looks her age.
   *   kit         each thing on the shelves (£): the recovery kit and the shed's supplies. Her
   *               kind's whole kit (CONFIG.kit.loadout) bought with her costs their sum; taken
   *               from the shelves one at a time costs the same, and put back is paid back.
   *   part        a part ordered: `perKg` £ a kg of it, at least `least`; reconditioned, `recon`
   *               of that, and it comes looking `reconAge` old. It arrives on a pallet in the barn.
   *   most        bought trucks at once.
   *   liveries    the colours each kind comes in: `colour` her paint (none: as she is drawn), or
   *               a camouflage of `colour` with `camo`'s two in blotches `camoSize` m across. `base`:
   *               the colour she is drawn in, so a new colour keeps her light and shade.
   */
  shop: {
    budget: 6000,
    rich: 1000000,
    price: { ranger: 1200, surveyor: 1900, carrier: 2600, drover: 3400, scout: 800, wayfarer: 1500, thane: 9000, sixty: 2200, colossus: 5200, kelso: 450 } as Record<string, number>,
    condition: { restored: 1, rough: 0.55, wreck: 0.2 },
    wear: { rough: [0.4, 0.62], wreck: [0.72, 0.95] },
    kit: { link: 60, plank: 15, ramp: 45, shovel: 20, strap: 45, rope: 70, lash: 6, puller: 150, bag: 190, booster: 90, batteries: 110, jerry: 20, water: 5, engineOil: 15, drainPan: 12, oilFilter: 9, spray: 8, jack: 40, primer: 6, paint: 12, patchKit: 9, kitStarter: 25, kitCarb: 18, kitDistributor: 15, kitRadiator: 35, kitEngine: 380, brush: 4, hammer: 14, jetsuit: 600 } as Record<string, number>,
    part: { perKg: 2, least: 8, recon: 0.45, reconAge: 0.42 },
    /**
     * NEW PARTS RUN SHORT (owner, 24 Nov 2026: "it depends on the part"; sim/shop.ts `dealStock`): each
     * morning at `restock` o'clock (game time) the makers' stock is dealt again, and each family of part
     * (CONFIG.catalogue's, and `body` for a truck's body panels) is out for the day with its `chance`
     * (`default` for any not named). Out, it cannot be ordered new nor reconditioned (they come from the
     * same makers) until a morning finds it back. Add-ons (snorkels, the generator) never run short.
     */
    stock: {
      restock: 6,
      chance: { engine: 0.5, track: 0.5, gearbox: 0.4, injection: 0.4, axle: 0.3, starter: 0.25, radiator: 0.2, carburettor: 0.15, distributor: 0.15, wheel: 0.1, charging: 0.1, body: 0.15, default: 0.05 } as Record<string, number>,
    },
    /**
     * MR. HUGHES'S USED PARTS (owner, 24 Nov 2026; sim/shop.ts `usedOffer`): every part, always, off old
     * trucks, at `price` of a new one's. Each is worn and aged between `wear` (as a shop wreck is),
     * caked (`grime`), and carries one fault (two with `second`) from its family's list, but ONLY faults
     * a repair kit on the shelves mends (CONFIG.restore.kits `fixes`), so every one can be put right; a
     * part with no such fault comes tired but working. His note says plainly what is wrong.
     */
    used: { price: 0.25, wear: [0.6, 0.85] as [number, number], grime: 0.9, second: 0.3 },
    most: 8,
    /** The chance a wreck from the shop leaks from her radiator too, besides what stops her starting (run 2, P2). */
    wreckLeak: 0.3,
    /** The chance a wreck from the shop has something wrong in her running gear too (a jammed selector, brakes rusted on, a bad tyre or wheel: run 2, P5). */
    wreckRunning: 0.35,
    /**
     * Sending one of your trucks away from the board (owner, 19 Nov 2026: "a way to despawn a
     * truck in the shed"): only one standing at home, within `near` m of a bay or the yard's row,
     * stopped, with nobody aboard and nothing made fast to her. She fetches `back` of what her kind
     * costs in the condition she was bought in (a rough one if she came with the game), and the
     * kit and supplies still on her are paid back in full, as the shelves take them back.
     */
    sell: { back: 0.5, near: 6 },
    camoSize: 0.7,
    base: { ranger: 0x6b7252, surveyor: 0x6b7252, carrier: 0x6b7252, drover: 0x6b7252, scout: 0xbcae8a, wayfarer: 0x8c3b2e, thane: 0x6b7252, sixty: 0x4f5641, colossus: 0x6b7252, kelso: 0x8e2b22 } as Record<string, number>,
    liveries: {
      ranger: [{ name: 'Army green' }, { name: 'Highway yellow', colour: 0xd9a514 }, { name: 'Desert sand', colour: 0xc2a774 }, { name: 'Estate blue', colour: 0x3f5f7d }, { name: 'Camouflage', colour: 0x56603d, camo: [0x3d3326, 0x1f2119] }],
      surveyor: [{ name: 'Army green' }, { name: 'Survey white', colour: 0xd8d6cc }, { name: 'Camouflage', colour: 0x56603d, camo: [0x3d3326, 0x1f2119] }],
      carrier: [{ name: 'Army green' }, { name: 'Haulage blue', colour: 0x2f4e78 }, { name: 'Plant yellow', colour: 0xd9a514 }, { name: 'Camouflage', colour: 0x56603d, camo: [0x3d3326, 0x1f2119] }],
      drover: [{ name: 'Black', colour: 0x202224 }, { name: 'Camouflage', colour: 0x56603d, camo: [0x3d3326, 0x1f2119] }, { name: 'Army green' }, { name: 'Recovery red', colour: 0x9a2a20 }],
      scout: [{ name: 'Sand' }, { name: 'Bronze green', colour: 0x3e5238 }, { name: 'Marine blue', colour: 0x5d7f99 }, { name: 'Poppy red', colour: 0xa63a2a }],
      wayfarer: [{ name: 'Red' }, { name: 'Racing green', colour: 0x23432f }, { name: 'Ivory', colour: 0xd9d2bc }, { name: 'Black', colour: 0x202224 }],
      thane: [{ name: 'Army green' }, { name: 'Desert sand', colour: 0xc2a774 }, { name: 'Camouflage', colour: 0x56603d, camo: [0x3d3326, 0x1f2119] }],
      sixty: [{ name: 'Army green' }, { name: 'Haulage blue', colour: 0x2f4e78 }],
      colossus: [{ name: 'Army green' }, { name: 'Haulage blue', colour: 0x2f4e78 }, { name: 'Recovery red', colour: 0x9a2a20 }, { name: 'Desert sand', colour: 0xc2a774 }],
      kelso: [{ name: 'Workshop red' }, { name: 'Plant yellow', colour: 0xd9a514 }, { name: 'Machine grey', colour: 0x6d7378 }],
    } as Record<string, { name: string; colour?: number; camo?: [number, number] }[]>,
  },
  /**
   * WHEEL STRAPS (sim/lash.ts; owner, 21 Nov 2026): a transporter carries one for each wheel of what she
   * takes. A truck that has come home on her deck is held on the rails only while a strap is on every one
   * of her wheels (a tracked vehicle: one on each track); unstrapped, she is carried only while the
   * lorry moves slower than `slide` m/s, and past that she is let go, and slides. `reach`: how near a hand
   * must be to a wheel to put a strap on it (VR); `look`: the same for the desktop reticle, in degrees.
   * Paying the winch out is refused with the straps on.
   */
  lash: { slide: 1.2, reach: 0.55, look: 12 },
  /** (`refund`: one sent back from the menu within this many seconds of being called has her fee back: the wrong one called. sim/shop.ts `sendBack`.) */
  call: { near: 12, far: 40, clear: 3.2, apart: 9, soft: 0.35, slope: 0.18, cost: 25, idFrom: 11, refund: 120 },
  /**
   * PAY FOR THE WORK (sim/rewards.ts; owner, 17 Nov 2026: "gamify it"), in pounds, each once a
   * game: `runs` for getting a dead truck of yours running, `wreckRuns` for one of the trucks
   * in trouble; `marker` for each marker post up the road (one every `markerEvery` m from the
   * yard, reached within `markerReach` m by a truck being driven) and `farGate` for the far
   * gate; `home` for each truck in trouble brought home (by kind) and `allHome` when all are;
   * `scouted` for each truck in trouble brought home whose class of job (run 2, P6) the team
   * reported rightly while she still lay where she was found;
   * `oil` for each hinge oiled that was `oilFrom` dry or more. `banner`: how long the banner
   * stays up (s).
   */
  /**
   * A CRANE'S LOAD (run 2, P7; sim/hoist.ts): a part hung on a wrecker's hook by its lifting eye
   * swings on the cable as a pendulum, damped by `swingDamp` a second; resting on the ground or a
   * load floor it slides only against `groundGrip` (a second's decay). A guiding hand pushes it
   * toward itself as a spring of `guideStiff` N/m, damped `guideDamp` N s/m, at most `guideMost` N
   * (a person's steady push), for `guideFor` s after each nudge. Lowered with its eye within
   * `seatReach` m of an empty engine bay's eye and moving slower than `seatSpeed` m/s, it seats there.
   * The hook goes on a part's eye from within `eyeReach` m.
   */
  /**
   * RESTORATION (run 3; sim/restore.ts, tests/restore.test.ts). A part's surface is cut into
   * CELLS `cell` m on a side (in her design frame); the work done on it is kept by cell:
   * rusty (as she is), BARE metal, PRIMED, PAINTED. A tool works the cells within its `radius` (m)
   * of where it touches, each taking `time` seconds held there to change: the WIRE BRUSH (rust
   * to bare; anywhere), PRIMER and PAINT (cans: bare to primed, primed to painted; anywhere since
   * change set 270, the backpack's). Bare metal left `rerust` seconds rusts again (it dulls to rust
   * over that time). Painted over `done` of her surface, a part is restored: fresh paint, no rust.
   * `cans`: how many seconds of spray a can of primer or paint holds. Drawn: the work as a
   * small 3D picture over the part, each texel `maskStep` cells (2 here and on the light tier; the high tier, 1).
   */
  restore: {
    cell: 0.04,
    brush: { radius: 0.07, time: 0.5 },
    // (Change set 270: the primer and the paint are the backpack's, each player's own, and never run dry;
    // what they spray is charged as it goes, `cost` pounds a second: a shelf can's price over its `cans` seconds.)
    primer: { radius: 0.12, time: 0.25, cost: 0.05 },
    paint: { radius: 0.12, time: 0.3, cost: 0.1 },
    /**
     * S2, holes and dents. The ANGLE GRINDER (the barn's) as the brush, wider and faster, its
     * discs costing `cost` pounds a second of grinding; the WELDER (the barn's) lays a patch panel
     * over a hole's cells, rods and patch steel `cost` a second; the QUICK PATCH (filler, a can of
     * it from the shelves, anywhere) fills a small hole's cells; the HAMMER and DOLLY (the barn's)
     * beat a dent out where it is used, cracking any primer or paint there back to bare metal.
     * A part's holes are cells: where the RUST FIELD (sim/rustField.ts, change set 271: the same
     * smooth noise in the rules and the drawing, so holes are ragged, not squares) is lowest, over
     * `holeShare` of its surface at the most, by its rust-through. Past `saveable` rust-through it
     * cannot be saved (a new one); the quick patch takes only holes up to `smallHoles`. Spend is
     * charged in pounds as it mounts (`chargeEvery`). Its dents are out when `flatDone` of it is
     * beaten (where nothing has dealt its dents: the tests).
     */
    grinder: { radius: 0.1, time: 0.12, cost: 0.1 },
    /**
     * THE CORDLESS GRINDER (change set 283; owner, 27 Nov 2026: "The grinder can be battery powered
     * and batteries could be changed in the shed or on the generator"). Out of the workshop it runs on
     * its battery (`ItemState.amount`, 0..1): a full one grinds for `runFor` s; flat, it stops. In the
     * workshop it never runs down (the barn has its mains and charged packs). Its battery charges back
     * up on the bench (put away in the barn) in `shedFor` s, or with its charger plugged into a running
     * generator in `genFor` s (at the generator's full volts, by (volts / volts)^2), drawing `watts`;
     * nothing below `minVolts`. It cannot grind while it is on a generator's charger.
     */
    grinderBattery: { runFor: 300, shedFor: 90, genFor: 150, watts: 350, minVolts: 150 },
    // (The welder lays in a patch a hand across, the filler a smaller one: owner, 21 Nov 2026, a body's
    // dark gaps that would not go. At 6 cm a rusted-through body took minutes of welding square by
    // square: 1928 holed squares on a Ranger worn to 0.8.)
    welder: { radius: 0.12, time: 0.6, cost: 0.15 },
    patch: { radius: 0.1, time: 0.4 },
    /**
     * The hammer and dolly (change set 271; owner, 27 Nov 2026: "I can never get it fully flat"):
     * a dent is up to 17 cm deep, so the face meets her where she is pressed in, well off her
     * surface as made: it works the cells of her surface nearest where it strikes, within `reach`
     * m. A dent is beaten out as far as the cells of the panel it is in (within its radius, and
     * `slab` m of its face; the middle counted most) are: all of it once `dentFull` of them are.
     * Restored with what is left of her dents under `dentLeft` (as deep as they were), it is flat.
     * `strike`: a blow every so many seconds while you work (its sound and its chips).
     */
    hammer: {
      radius: 0.09, time: 0.35, reach: 0.22, slab: 0.12, dentFull: 0.8, dentLeft: 0.2, strike: 0.28,
      /**
       * WHERE TO HIT (change set 299; owner, 28 Nov 2026: "I'm not really getting good feedback where
       * to hit"): with the hammer in hand, every bit of her still pressed in is marked with a dot
       * on the metal as it was made (sim/restore.ts `dentMarks`, view/dentMarksView.ts: one draw
       * call), warm where it is deep (`deep`) and cool where little is left (`shallow`), and gone as
       * it is beaten flat. A dent's cells are marked while their share left is over `min`; a soft
       * body's bent node while bent more than `softMin` m (`softFull` m is a deep one). Shown within
       * `near` m of your eyes, at most `most` dots, worked out again every `every` s. A dot is
       * `size` m across on a dent's cell, `softSize` on a bent node, drawn `pull` m toward your eye
       * from the metal (so it shows over the hollow; what is truly in front still hides it). Within `hit` m of the hammer's face
       * (VR) or the point you look at (desktop) counts as hitting a dent: the strike rings dull and
       * heavy there (the sound and the hand's buzz), bright and light on straight metal.
       */
      marks: { near: 3.5, most: 1800, every: 0.2, min: 0.12, softMin: 0.008, softFull: 0.06, size: 0.022, softSize: 0.05, pull: 0.05, hit: 0.1, deep: 0xff4a1c, shallow: 0xffd24a, opacity: 0.85 },
    },
    /**
     * THE RUST FIELD (sim/rustField.ts): `coarse` the coarse noise's share, its patches about
     * 1/`coarseScale` m across, the fine noise's 1/`fineScale` m. Drawn, the fine edge is broken
     * up by `ragged` more (only the look). `rim`: how far up the field round a hole the metal is
     * eaten thin, dark and flaking (only the look).
     */
    field: { coarse: 0.62, coarseScale: 3.2, fineScale: 11, ragged: 0.03, rim: 0.05 },
    /**
     * WHERE RUST STARTS (change set 297; owner: "where paint is typically thin, or where two bits
     * of metal come together"; sim/rustField.ts `rustProne`). The rust field is lowered by up to
     * `strength` where rust starts (and raised by `strength` times `mean` elsewhere, so the shares
     * stay near what they were): within `edge` m of a panel's edge or seam (weight `edgeWeight`),
     * within `bottom` m of an upright panel's lower lip (`bottomWeight`), and low on her, fully
     * below `lowFrom` m and none above `lowTo` (`low`). `bloom`: surface rust's share of a part's
     * paint, none below `from` rust, `most` at the rustiest (the plain and cel looks both).
     */
    prone: { strength: 0.3, mean: 0.42, edge: 0.07, edgeWeight: 0.75, bottom: 0.16, bottomWeight: 1, lowFrom: 0.45, lowTo: 1.3, low: 0.35, bloom: { from: 0.08, most: 0.62 }, chips: 0.3 },
    /**
     * THICK RUST (change set 271; owner: "thick rust you take off with a grinder"): scale where
     * the rust field is low, round every hole and over `share` of the surface more at the rustiest
     * (from `from` rust; at most `most` of it in all). The wire brush works it at `brush` of its
     * speed (a scratch); the grinder at full speed. Drawn crusted, dark and flaking.
     */
    thick: { from: 0.35, share: 0.5, most: 0.85, brush: 0.08 },
    /**
     * PAINT COLOURS (change set 271; owner: "I'd like to be able to choose the colour"): the
     * colour card in the barn (`card`: in the barn's frame, x across, z back from its middle, y up;
     * its facing `yaw`), touched with a paint can, tints the can. The first is her own colour, as
     * she was painted. A part restored in one is that colour from then on (`PartLook.paint`).
     */
    colours: [
      { name: 'Her own colour' },
      { name: 'Army green', colour: 0x56603d },
      { name: 'Bronze green', colour: 0x3e5238 },
      { name: 'Racing green', colour: 0x23432f },
      { name: 'Desert sand', colour: 0xc2a774 },
      { name: 'Ivory', colour: 0xd9d2bc },
      { name: 'Survey white', colour: 0xd8d6cc },
      { name: 'Highway yellow', colour: 0xd9a514 },
      { name: 'Poppy red', colour: 0xa63a2a },
      { name: 'Recovery red', colour: 0x9a2a20 },
      { name: 'Estate blue', colour: 0x3f5f7d },
      { name: 'Marine blue', colour: 0x5d7f99 },
      { name: 'Machine grey', colour: 0x6d7378 },
      { name: 'Black', colour: 0x202224 },
    ] as { name: string; colour?: number }[],
    // (`ring`, change set 271: in VR, the other hand's trigger within this many m of the can in hand turns its tint ring to the next colour, anywhere.)
    card: { x: 5.6, y: 1.55, swatch: 0.13, gap: 0.035, columns: 7, reach: 2.6, touch: 0.09, ring: 0.12 },
    /**
     * WHAT THE TOOLS THROW OFF (change set 271; view/workEffects.ts, drawn only): at most `most`
     * bits in the air of each sort; sparks drawn `sparkSize` m across, dust and mist `dustSize`.
     * A second's worth, while a tool bites: the grinder's `sparks` (thrown at `speed` m/s) and
     * `dust`; the brush's `dust` on rust, `thick` on scale, `bare` on bare metal; the spray's `mist`
     * and `over`spray; the welder's `spatter` and `smoke`, its glare `glare` m across; the hammer's
     * `chips` at each blow; the filler's `crumbs`.
     */
    fx: {
      most: 600,
      sparkSize: 0.022,
      dustSize: 0.04,
      grinder: { sparks: 320, speed: 6, dust: 70 },
      brush: { dust: 60, thick: 25, bare: 6 },
      spray: { mist: 260, over: 40 },
      welder: { spatter: 90, smoke: 18, glare: 0.12 },
      hammer: { chips: 9 },
      filler: { crumbs: 14 },
    },
    holeShare: 0.3,
    saveable: 0.75,
    smallHoles: 0.45,
    chargeEvery: 5,
    flatDone: 0.6,
    /**
     * S3, mechanical rebuilds. THE PARTS WASHER (the workshop's: by the bench) cleans a part held
     * in it (within `wash.reach` m of its tank) in `wash.time` seconds from caked; a part comes off
     * a truck as grimy as it is worn. A REBUILD KIT (the shelves) used on a clean part (grime under
     * `wash.clean`), lying in the workshop, for `time` seconds of work, mends the faults it names
     * on a part of its family and leaves it `rebuilt` worn; the kit is used up. A dead coil has no
     * kit: it is replaced.
     */
    wash: { time: 8, reach: 1.1, clean: 0.25 },
    rebuilt: 0.1,
    kits: {
      kitStarter: { family: 'starter', fixes: ['weak', 'seized'], time: 8, name: 'brushes and bushes' },
      kitCarb: { family: 'carburettor', fixes: ['gummed'], time: 8, name: 'jets and gaskets' },
      kitDistributor: { family: 'distributor', fixes: ['points', 'cap'], time: 6, name: 'points and a cap' },
      kitRadiator: { family: 'radiator', fixes: ['leak'], time: 12, name: 'a new core' },
      kitEngine: { family: 'engine', fixes: ['compression', 'seized'], time: 30, name: 'rings, bearings and gaskets' },
    } as Record<string, { family: string; fixes: string[]; time: number; name: string }>,
    rerust: 900,
    done: 0.9,
    cans: 120,
    maskStep: 2,
    reach: 2.2,
    /**
     * S4, restored trucks. Her SHELL (her cab, frame and the metal that never comes off) is
     * worked as a part is, and its look is hers; it is restored painted over `shellDone` of it (some
     * of it is out of reach), and is never too far gone to weld. Her body's dents are pressed again as her
     * shell's are beaten out at most every `repress` seconds (it is the whole of her).
     */
    repress: 0.5,
    /**
     * WORK STANDS (sim/stands.ts; owner, 21 Nov 2026): a part clamped at working height, its middle
     * `height` m above the floor, turned round or tipped over `step` rad a press on desktop (VR:
     * as the hand turns). Parts up to `most` kg (not an engine). In the barn at `barn` (its own
     * frame: x across, z back from its middle); on a place with no barn at `bench` (m ahead of the
     * workbench, m to its right as you face it). Desktop: looked at within `reach` m. VR: a hand
     * within `grab` m of the clamp puts a part on, or takes hold to turn it.
     */
    stand: { height: 1.15, step: Math.PI / 4, most: 120, barn: [[-4.6, 4.3], [0.6, 4.3]] as [number, number][], bench: [[3.2, -2.6], [3.2, 2.6]] as [number, number][], reach: 3.2, grab: 0.5 },
    shellDone: 0.75,
  },
  /**
   * THE WORKSHOP CRANE PUSHED BY HAND (change set 222; sim/workCrane.ts; CONFIG.vehicles.kelso).
   * Her `handle` (design frame) is taken within `reach` m of the hand; while held, the player's
   * hand says where it wants the handle (each frame, lasting `hold` s), and she follows as a
   * trolley does: her legs' end trails behind the handle, turning her. At most `pace` m/s, less
   * with a load hung (`loadPace`: kg that halves it). She stops against another truck's posts
   * (her mast within `mast` m of one): her legs go under a truck, her mast does not. Your eyes
   * within `boxNear` m of her pump's box make her the truck whose buttons you work (App).
   */
  workCrane: { handle: [0, 0.95, -0.85], reach: 1.3, hold: 0.25, pace: 1.1, loadPace: 600, mast: 0.18, trail: 1.85, boxNear: 1.5 },
  /**
   * THE BARN'S OWN ENGINE CRANE (change set 243; owner, 24 Nov 2026: it "should be under a category
   * workshop equipment with the body panel stands", then "comes with the barn"): a Kelso stands in
   * every barn from the start, as the work stands do, never bought. `id` its id (not `truck-<n>`: not
   * one of your trucks, not a job); `at` where it stands in the barn's own frame (x across, z back
   * from the middle: in front of the shelves, left of the work stands), its legs toward the open side.
   */
  barnCrane: { id: 'crane-barn', at: [-8.6, 3.6] as [number, number] },
  // (`stretch`, change set 243: on a hand crane the chain's pull reaches her frame through the stretch of the chain and her
  // own frame, which smooths it over this many seconds; a rigid pull, its spikes from each tiny bob of her boom's head
  // kicked her frame and bobbed the head again, and she chattered with an engine hung on her.)
  hoist: { stretch: 0.25, jolt: 1.4, swingDamp: 0.35, groundGrip: 6, guideStiff: 900, guideDamp: 160, guideMost: 350, guideFor: 0.25, seatReach: 0.16, seatSpeed: 0.35, eyeReach: 0.6 },
  /**
   * HOW BAD A WRECK IS (run 2, P6; sim/severity.ts): every fault says what putting it right
   * takes (`FaultDef.needs`), and a truck in trouble is the worst of hers: the four CLASSES of
   * job, each with what the board says to bring. A made estate's trucks in trouble are dealt
   * three different classes from its seed (`estate`: which classes may be dealt; empty, none). A scout's
   * report of a truck's class stands once she has been moved `lockFrom` m from where she was found.
   */
  severity: {
    classes: [
      { name: 'Quick fixes', short: 'Mended with what a truck carries', bring: 'The tools in your backpack and her kit: fuel, water, oil, starting spray, the pump.' },
      { name: 'Carried parts', short: 'A part or two carried out to her', bring: 'The part she needs, from the board or off a truck of her size, and the spanner.' },
      { name: 'A crane job', short: 'A major part lifted in by a crane', bring: 'The Drover and her crane, the new part on a truck that can carry it, and two of you.' },
      { name: 'Low loader or tow', short: 'Not mended out there: carry or tow her', bring: 'Not mended out there: the Carrier to winch her onto its deck, or a tow home.' },
    ],
    estate: [1, 2, 3, 4] as number[],
    /** What is wrong with the track of an estate's tank (run 4, H2; fault ids, sim/faults.ts): one of these, by where she lies. */
    tank: ['thrownTrack', 'brokenTrack', 'seizedRoadWheel'] as string[],
    lockFrom: 25,
  },
  /**
   * WHAT THE ESTATE PAYS (sim/rewards.ts), once a game each. `reachedWithin` (run 2, P8): a dead
   * truck's clock starts when someone first comes this near her (m), and the pay for getting her
   * running says how long it took (for timing a diagnosis).
   */
  rewards: { runs: 50, wreckRuns: 75, marker: 20, markerEvery: 300, markerReach: 9, farGate: 100, home: { lost: 300, bogged: 200, rolled: 250, tank: 700, depot: 250, fell: 400, project: 250, donor: 300 } as Record<string, number>, allHome: 250, found: 40, foundWreck: 60, scouted: 60, oil: 5, oilFrom: 0.4, banner: 3.5, reachedWithin: 6 },

  /**
   * PARTS THAT COME OFF (docs/RENOVATION_PLAN.md; sim/parts.ts, app/partHands.ts, app/bolting.ts).
   * A part held on by its weight and a pin comes off with a hand (step R2); a bolted or screwed
   * one once its bolts are out (step R3): the spanner for bolts, the screwdriver for screws,
   * held to each for `boltTime` seconds (a sound truck's .. a wreck thirty years in a hedge's:
   * by her decay's age). A part put back on goes on loose, and its bolts go back in the same way.
   * `boltReach`: how near the VR tool's tip must be to a bolt (m); `boltLook` and `boltAngle`:
   * how far off (m) and how squarely (degrees) desktop's eye takes one; `boltNear`: bolts are
   * shown on trucks this near you (m) while you hold the tool for them.
   * `reach`: how near a VR hand must be to a part (m) to take it, and `fitReach` to its place
   * on a truck for it to go on; `look`: how far off desktop's eye takes one (m); `oneHand`:
   * kg above which one VR hand only drags a part along the ground (two hands lift it).
   */
  parts: {
    boltTime: [1.5, 2] as [number, number],
    boltReach: 0.08,
    /** VR: a part within this of the tool's tip (m) is the one the guide shows (it glows, its fixings ringed). */
    focusReach: 0.3,
    boltLook: 2.4,
    boltAngle: 5,
    boltNear: 7,
    /**
     * The parts yard (step R4; view/partsView.ts `buildYard`): beside the shed, `gap` m from its
     * side, rows `width` m long, `space` m between parts, each on a pallet `pallet` m high.
     */
    yard: { gap: 1.2, width: 12, space: 0.45, pallet: 0.12 },
    reach: 0.3,
    fitReach: 0.45,
    look: 3.2,
    oneHand: 20,
    /**
     * Places no truck has on her as she comes (change set 214; owner, 23 Nov 2026, of the
     * Ranger's bed: "the tent over the top and the decorative wheel... not useful"): her load (a
     * crate, a coil of rope and a spare that was only drawn) and her canopy hoops with the rolled
     * tilt. Her bed is clear for what you carry. Nor do the parts yard or the board have them
     * (`inStock`). They stay places of her register, so no other place's dealing moves.
     */
    leftOff: ['load', 'hoops'] as string[],
    /** kg above which no hands lift a part at all (run 2, P7: an engine): it goes on a crane's hook. */
    handMost: 150,
    /**
     * CARRYING (run 2, P8; sim/cargo.ts): a part on a load floor takes the room its shape takes
     * lying down; it may hang `overhang` m over the floor's edge, `tail` m over her tail (a long
     * thing sticking out over the tailgate); parts lie `gap` m apart at least;
     * a place is looked for in steps of `step` m outward from where it was put; turning it a
     * quarter to fit counts as `turnCost` m further off. STACKING (change set 214, owner: "fill
     * the bed"): with no clear floor left a part goes on top of others, its top no more than
     * `high` m above her floor (about a bed side and a half: three wheels flat), with `held` of
     * its footprint or more over what it rests on (things within `even` m of the highest count
     * as holding it); each metre up counts as `liftCost` m further off, so it goes on the lowest pile near, and
     * each tenth of it not over what holds it up a tenth of `squareCost` m (piles go square).
     * Curved shells NEST (the places named in `nests`, either side): one on another of its family
     * adds only `nest` of its height to the pile, as wings stacked in a yard do. A part overlapping
     * another by no more than `edge` m is beside it, not on it (a pile's edges lean together).
     */
    cargo: { overhang: 0.06, tail: 0.6, gap: 0.01, step: 0.08, turnCost: 0.3, high: 1.2, held: 0.5, even: 0.08, liftCost: 1.5, squareCost: 2, nest: 0.3, edge: 0.06, nests: ['wing', 'bonnet', 'door'] as string[] },
  },

  /**
   * ENGINE DESIGNS THAT ARE NO KIND'S OWN (engine swaps, the prep: change set 188). An engine
   * part carries which design it is (`FittedPart.make`: a kind's id, or one of these), and a
   * truck runs on the design in her engine slot, whatever her kind: her `specOf(t)` is her
   * kind's with this `engine` in place of her own and these `slots` (the parts that go with
   * it: a petrol engine's carburettor, plugs, distributor and coil; no injection pump) laid
   * over hers (sim/specs.ts `engineMake`). A catalogue part with no `make`, new off the board,
   * is the design here whose `part` it is, else her own kind's.
   *
   *   petrolFour  the Lochaber Scout's PETROL four of run 2, P4 to change set 187 (she is a
   *               diesel since change set 188, owner: "make her a diesel like the Land
   *               Cruiser"): a 3.4 litre four, 230 N m at 1400, about 68 hp at 2600, lit by a
   *               spark (engine.ignition, sim/ignition.ts). Kept whole, with its faults and the
   *               spark tester, to be swapped into a truck once a swapped engine is drawn.
   */
  engines: {
    petrolFour: {
      name: 'Petrol four (3.4 litre)',
      part: 'engine:petrol-light',
      engine: {
        fuel: 'petrol',
        torqueCurve: [
          [0, 0],
          [200, 60],
          [500, 128],
          [900, 212],
          [1400, 230],
          [1900, 222],
          [2300, 206],
          [2600, 186],
          [3000, 130],
        ],
        idleRpm: 620,
        maxRpm: 2700,
        inertia: 0.32,
        friction: 11,
        frictionPerRpm: 0.019,
        starter: { torque: 85, freeRpm: 300, fireRpm: 130, fireTime: 0.6 },
        stoppedDrag: 22,
        cylinders: 4,
      },
      slots: { engine: 'engine petrol light', fuelPump: 'fuelPump petrol', fuelFilter: 'fuelFilter petrol', injection: null, carburettor: 'carburettor petrol', plugs: 'plugs petrol', distributor: 'distributor petrol', coil: 'coil petrol' },
    },
  } as Record<string, { name: string; part: string; engine: Record<string, unknown>; slots: Record<string, string | null> }>,

  /**
   * THE PARTS CATALOGUE (run 2; sim/catalogue.ts, PLAN.md). The mechanical parts every vehicle
   * is made of, shared between the kinds: one entry per part, with a few variants only where
   * it matters (light and heavy, petrol and diesel, a dynamo or an alternator). A variant's
   * name is its TAGS, joined by '-': `starter:heavy` is a starter tagged `heavy`. Each kind
   * lists her SLOTS (`truck.slots`, `vehicles.<id>.slots`): a slot takes a part of its family
   * whose tags include every tag the slot names, so a heavy starter fits every heavy truck.
   *
   * What a part brings with it is ITS CONDITION: its wear and its faults (`TruckState.fit`).
   * What shows in the drive (her torque curve, her gearing, her starter's pull through her
   * own ring gear) stays her kind's: a sound heavy starter turns a Ranger as a Ranger's does
   * and a Drover as a Drover's does. (Simpler than every part carrying its own numbers, and
   * the tags keep the classes apart, so it is never far from true.)
   *
   *   name      in plain words (the hands' prompts, the board).
   *   variants  by tags: `mass` kg (what she weighs less without it, what a hand lifts),
   *             `price` £ new at the board (reconditioned: `shop.part.recon` of it).
   *   faults    the faults the model gives this part so far (each 0 none .. 1 at its worst).
   *             The other families are slots only until their piece of the plan is built.
   *
   * The starter's faults (sim/systems.ts `starterOn`): `weak`, worn brushes, put resistance
   * in its circuit: at 1 it is `worn` times the motor's own, so it draws little, the volts
   * hardly dip and she turns too slowly to fire. `seized`: its armature will not turn (above
   * a half): the solenoid pulls in with a clunk, it draws its full stall current (the volts
   * sag and hold) and nothing moves.
   *
   * The radiator's `leak` (0..1) and the fuel filter's `water` (0..1, how much of its glass bowl
   * is water): their numbers are the cooling's `leak` and the fuel system's `water`.
   */
  catalogue: {
    engine: { name: 'Engine', faults: ['compression', 'seized', 'water'], variants: { 'diesel-light': { mass: 230, price: 1400 }, 'diesel-heavy': { mass: 560, price: 2600 }, 'petrol-light': { mass: 170, price: 900 }, 'diesel-tank': { mass: 2100, price: 9500 } } },
    starter: { name: 'Starter motor', faults: ['seized', 'weak'], worn: 1, variants: { light: { mass: 8, price: 70 }, heavy: { mass: 19, price: 150 }, tank: { mass: 42, price: 420 } } },
    charging: { name: 'Charging', faults: [] as string[], variants: { dynamo: { mass: 12, price: 60 }, alternator: { mass: 7, price: 80 } } },
    battery: { name: 'Batteries (a pair)', faults: [] as string[], variants: { light: { mass: 30, price: 80 }, heavy: { mass: 64, price: 110 } } },
    radiator: { name: 'Radiator', faults: ['leak'], variants: { light: { mass: 14, price: 60 }, heavy: { mass: 34, price: 120 } } },
    fuelPump: { name: 'Fuel lift pump', faults: [] as string[], variants: { diesel: { mass: 2.5, price: 35 }, petrol: { mass: 1.5, price: 25 } } },
    fuelFilter: { name: 'Fuel filter', faults: ['water'], variants: { diesel: { mass: 1.5, price: 12 }, petrol: { mass: 0.3, price: 5 } } },
    injection: { name: 'Injection pump', faults: [] as string[], variants: { 'diesel-light': { mass: 14, price: 380 }, 'diesel-heavy': { mass: 28, price: 560 } } },
    carburettor: { name: 'Carburettor', faults: ['gummed'], variants: { petrol: { mass: 3, price: 90 } } },
    plugs: { name: 'Spark plugs (a set)', faults: ['fouled'], variants: { petrol: { mass: 0.5, price: 12 } } },
    distributor: { name: 'Distributor', faults: ['points', 'cap'], variants: { petrol: { mass: 2.5, price: 45 } } },
    coil: { name: 'Ignition coil', faults: ['dead'], variants: { petrol: { mass: 1.2, price: 25 } } },
    gearbox: { name: 'Gearbox', faults: ['jammed', 'stripped'], variants: { light: { mass: 45, price: 400 }, heavy: { mass: 160, price: 900 }, tank: { mass: 900, price: 4200 } } },
    axle: { name: 'Axle', faults: [] as string[], variants: { light: { mass: 70, price: 350 }, heavy: { mass: 280, price: 800 } } },
    track: { name: 'Track', faults: ['thrown', 'broken', 'seized'], variants: { tank: { mass: 2300, price: 1800 } } },
    wheel: { name: 'Wheel and tyre', faults: ['perished', 'noTyre', 'broken'], variants: { light: { mass: 25, price: 60 }, heavy: { mass: 95, price: 160 } } },
  },

  desktop: {
    eyeHeight: 1.7,
    /**
     * Climbing onto her (desktop, Space): from within `near` m of her front end or sides, onto
     * her front wing; up there you can walk about over her wings and bonnet as far back as
     * `behindAxle` m behind her front axle. Up and down at `speed` m/s.
     */
    climb: { near: 1.6, behindAxle: 0.9, speed: 3 },
    /** Eye height while crouching (C held): to look under the truck. */
    crouchHeight: 1.0,
    /** Crouch / stand transition speed (m/s). */
    crouchSpeed: 3,
    /**
     * LYING DOWN on your back (change set 238; owner, 24 Nov 2026: "lie down, but not like a
     * shooter game ... turn around so you can look up at the truck to do the sump and maybe get in
     * at the oil filter"): your eyes `eye` m off the ground, as on a mechanic's creeper; you look
     * any way, straight up too, and shuffle about at `pace` of a walk (no running). Lying, a
     * truck's body does not keep you out: you slide under her. Under her there is no room to get
     * up (within her body's outline, `margin` m in from its edge): slide out first.
     */
    lie: { eye: 0.3, pace: 0.4, margin: 0.1 },
    walkSpeed: 1.8,
    /** Shift: run (x walk speed). */
    runMultiplier: 2.4,
    /** Radians of view per pixel of mouse movement. */
    lookSensitivity: 0.0022,
    /**
     * In a cab on desktop, where you look stays where you left it while she stands still; once
     * she moves faster than `moving` m/s the look eases back to straight ahead (`yaw` 0,
     * `pitch`) over about `time` s, slowly, starting `after` s after the mouse last looked round,
     * so a glance while driving is still yours (owner, 21 Nov 2026, replacing the return after a
     * few seconds of change set 128: "the view should just stick where you're looking if you're
     * stopped, and return slowly to looking forward as soon as you start moving"). Not while a
     * hand holds a control (the mouse works that), nor in the views from outside her. `after` 0
     * and `moving` 0: never comes back.
     */
    lookReturn: { moving: 0.5, after: 0.8, time: 2.5, pitch: -0.12 },
    /** Free-fly debug camera (J): speed and its Shift multiplier. */
    flySpeed: 8,
    flyFast: 4,
    /**
     * "Use what you look at" (left click): the winch hook or an anchor is picked if it is
     * within `reach` m of your eyes and within `coneDeg` of where you look.
     */
    pick: { reach: 3.2, coneDeg: 22 },
    /**
     * Cab controls held by a sticky hand (click to put a hand on, click again to let go),
     * worked with W A S D: the wheel turns at `wheelTurnRate` of full lock a second; the gear
     * lever and the notched levers move a slot or a notch per key press.
     */
    sticky: { wheelTurnRate: 1.2 },
    /** In the seat with no hand on the wheel: A / D turn it at this rate (full lock per s), and W ramps the accelerator down at `pedalRate` per s. */
    keySteerRate: 1.1,
    pedalRate: 2.5,
  },

  locomotion: {
    /** VR left stick: walking speed at full push (m/s), run with the stick clicked in. */
    stickSpeed: 2.2,
    runMultiplier: 2.2,
    /** Right stick: snap turn in steps of this many degrees. */
    snapTurnDeg: 30,
    stickDeadzone: 0.25,
    /** How fast the feet follow the ground height (m/s): a slope feels like ground, not a lift. */
    groundFollow: 6,
    /**
     * Grab-the-world (VR, from Workboat World; player/worldGrab.ts): squeeze a free hand's grip
     * and pull. On foot you can pull yourself down to `lowest` m below the ground's height (to
     * look under the truck) or up to `highest` above it. In the seat you can shift up to
     * `seatReach` m from where you sat down: across the cab to look out of the far door, or
     * out of it (owner, 11 Nov 2026: nothing should block the grab).
     * Climbing (owner: "use the grabby hands climb to go higher onto the top of the cabin"):
     * hand over hand you can pull yourself up to `climb` m. Above `over` m you are over the
     * truck's bonnet and bed, so she no longer pushes you out and you can pull yourself
     * across onto her. Let go within `near` m of a truck's centre line and you stay up there;
     * let go anywhere else and you come back down to `highest` at `fall` m/s.
     */
    grab: { lowest: 1.2, highest: 0.6, seatReach: 2.5, climb: 3.4, over: 1.3, fall: 2.5, near: 1.7 },
    /**
     * Teleport (VR, the comfort option): push the right stick forward to aim (an arc from the
     * right hand, thrown at `speed` m/s, landing at most `range` m away), let go to move there.
     */
    teleport: { speed: 7.5, range: 12, stickForward: 0.7 },
    /**
     * A JUMP on foot (owner, 21 Nov 2026: "the player doesn't seem to have a crouch or a jump"):
     * thrown up at `speed` m/s against `gravity`, so about `speed`^2 / 2g high (0.4 m), and back
     * down on the ground or wherever you stood. Only from your feet (not mid-air). Desktop: Space
     * where there is nothing to climb; a controller, X the same; VR: A on the right controller.
     */
    jump: { speed: 2.8, gravity: 9.81 },
    /**
     * A CROUCH in VR by the stick (for playing seated, or to save your knees): the right stick
     * pulled back past `stickBack`, held, takes your eyes down `depth` m at `speed` m/s; let go
     * and you stand again. (Crouching for real works as ever.)
     */
    crouch: { depth: 0.75, speed: 2.5, stickBack: 0.7 },
    /**
     * LYING DOWN in VR by the stick (change set 238; desktop: `desktop.lie`): the right stick held
     * back for `after` s goes on down from the crouch until your eyes are `eye` m off the ground,
     * and you stay there with the stick let go (your hands are free to work under her); the stick
     * pulled back again, or a jump, gets you up. Lying for real works as ever.
     */
    lie: { after: 1.0, eye: 0.35 },
  },

  /**
   * Hands on controls (controls/InteractionSystem.ts): how near a hand must be to grab a
   * lever or the wheel (`grabRadius`) or to press a switch (`touchRadius`, from the grip or the
   * controller's tip), in metres; the desktop reticle's reach (`deskLetGo` m beyond it the
   * desktop hand lets go of a part worked on foot: you have walked away); and how long a
   * control ignores the state after we set it (ms).
   * The pointer (owner, Nov 2026: Workboat World's, "so that you can click switches without
   * having to have your hand right on it"): a hand not touching anything presses a switch,
   * button or bonnet panel along a short ray from the controller, `rayLength` m long (0 = off);
   * a pale blue beam shows while it is on one. Levers and the wheel are still hand-only.
   * In the seat the triggers are the pedals, so:
   *   `rayTriggerFree`  the beam takes a switch only while that hand's trigger is pulled less
   *                     than this (0..1): a trigger already braking stays the brake;
   *   `raySeatSpeed`    in the seat the pointer is off while she moves faster than this (m/s).
   */
  /** How far a car's one-piece bonnet lid lifts on its hinge at the windscreen (rad; positive lifts the nose up). The Scout and the Wayfarer. */
  lidOpen: 1.1,
  /**
   * THE CAB'S CONTROLS' SIZE (owner, 17 Nov 2026: "all the VR controls are slightly too big ...
   * the grab geometry, which is invisible, is big enough that it's easy to grab. The knob
   * itself doesn't need to be so big"; VTOL VR's cockpits the reference). Each kind of control
   * is drawn at this share of the size it was: `button` (44 mm caps to 29), `toggle` (its bat
   * 40 mm to 28), `pull` (a pull knob's width), `knob` (a lever's ball, 64 mm to 45), `gearKnob`
   * (72 mm to 48, a real gear knob's). A VR hand still takes hold of one by distance to its
   * handle (`interaction.grabRadius`, `touchRadius`), not by its drawn shape, so they are no
   * harder to take. For the desktop's aim and the VR pointer each has an unseen shape round it
   * (`grab`): a sphere `switch` m round a button, switch or pull knob; a capsule `lever` m
   * round the top of a lever's handle; round the gear stick's top `gearAlong` m, `gear` m, and
   * a hand anywhere along that top has the stick.
   */
  /**
   * (`steerLever`, change set 220: a tank's two steering levers, controls/SteerLever.ts: the
   * angle each stands at forward (`rest`, rad, + leaning back toward the driver) and pulled right
   * back (`back`); its grip's width (m); how far a pixel of mouse travel pulls it (of its travel).)
   */
  // `carHandbrake` (change set 285, controls/CarHandbrake.ts; the Scout's, `works.ts` `carHandbrake`): its
  // angle off (`rest`) and right up (`top`), rad up from flat; the ratchet's `teeth` between; the grip's
  // length over its front (m); `mouse` rad per pixel of the desktop hand.
  controls: { carHandbrake: { rest: 0.12, top: 0.72, teeth: 7, grip: 0.12, mouse: 0.004 }, steerLever: { rest: -0.12, back: 0.42, grip: 0.11, mouse: 0.006 }, button: 0.65, toggle: 0.7, pull: 0.75, knob: 0.7, gearKnob: 0.67, grab: { switch: 0.032, lever: 0.04, gear: 0.05, gearAlong: 0.13 } },
  // `pickReach`: desktop, how far (m) a thing to pick up may be from your eyes: a little more than
  // `desktopReach`, so a thing at the bottom of a chest or a locker is reached from beside it.
  // (`onTruck`: a tow eye, a tailpipe or a hose's end on or under a truck counts as looked at when your look meets her within this many m of it: they sit behind a bumper's lip or under her body. app/sight.ts `near`.)
  // (`seenTol`: how far behind the surface your look meets a thing may be and still be picked, m (a cap proud of its engine; app/sight.ts).)
  // (`stowedTol`: a thing stowed in a locker or on a floor is seen when your look lands within this of its middle, m: change set 237.)
  // `pendingMs`: a control you have just worked shows what you asked for, not what the world
  // still says, for this long (ms) or until the world agrees; for a joined player
  // `pendingJoinedMs` more, for the round trip to the host and back and the drawing delay
  // (docs/MP_BUGS_PLAN.md M3: at 600 ms alone a bonnet panel fell back shut and opened again
  // with 0.4 s of delay each way).
  interaction: { seenTol: 0.15, stowedTol: 0.2, onTruck: 0.7, sightNear: 15, pickReach: 3.0, grabRadius: 0.13, touchRadius: 0.09, rayLength: 1.5, rayTriggerFree: 0.05, raySeatSpeed: 1.5, desktopReach: 2.4, deskLetGo: 0.5, pendingMs: 600, pendingJoinedMs: 2400 },

  /**
   * Players' figures and your own hands (view/avatarView.ts, player/ownHands.ts: Workboat
   * World's avatar system): an upper body hung from the neck `neckDrop` m under the head,
   * `torsoLength` long, shoulders `shoulderHalf` either side and `shoulderDrop` down, arms of
   * `upperArm` and `forearm` m (the elbow worked out from the shoulder and the hand). The body
   * turns toward where they look at `bodyTurnRate` per s, never twisted more than
   * `maxTwistDeg`, and leans `lean` of the way over when the head is off the feet. Looks
   * (outfits) in view/avatarOutfits.ts.
   * `gesture.stick`: with the grip held on a free hand, the stick past this points a finger
   * (forward) or raises the middle one (back).
   * `handTurn`: how the hand sits on the controller. The hand's shape is drawn fingers forward
   * (-z), thumb up; WebXR's grip frame has -z along the handle toward the thumb, +x out of
   * the back of the right hand and +y back along the arm. So the shape is pitched forward about
   * x and nothing else. 40 degrees is the owner's own fit for these hands, made in Workboat
   * World's hand fit page on a Quest 3 (4 Nov 2026; the 90 worked out from the spec was wrong).
   * `twinDistance`: how far in front of you the twin stands (?twin=1).
   */
  avatar: {
    neckDrop: 0.13,
    torsoLength: 0.55,
    shoulderHalf: 0.18,
    shoulderDrop: 0.07,
    upperArm: 0.3,
    forearm: 0.29,
    /**
     * Legs (Workboat World's; owner, 11 Nov 2026: the non-VR avatar "needs legs, like you've got
     * in the boat game"): on desktop players only (a VR player's legs aren't tracked, so theirs
     * stay off). Thigh and shin (m), the hips' half width; the stride when walking: its length
     * (m) at walking pace, how high a foot lifts (m), and steps per metre walked.
     */
    thigh: 0.47,
    shin: 0.47,
    hipHalf: 0.09,
    stride: { length: 0.3, lift: 0.07, perM: 1.4 },
    bodyTurnRate: 4,
    maxTwistDeg: 50,
    lean: 0.5,
    gesture: { stick: 0.6 },
    handTurn: { pitchDeg: 40, rollDeg: 0, yawDeg: 0 },
    twinDistance: 1.6,
    /** The figure lies on its back (change set 240) when the head is under this high over the feet (m; lying down is `desktop.lie.eye`, a crouch 1.0). */
    lieEye: 0.6,
  },

  /**
   * The ground (sim/terrain.ts). For build steps 1 to 3 it is the proving ground
   * (world/provingGround.ts): a flat field with test lanes. `softness` runs from 0 (hard) to 1
   * (bog); the drawn ground's colours follow it.
   */
  terrain: {
    /** How far you can see (m): everything fades into the sky's grey by here. */
    haze: 1600,
    /**
     * The ground's levels of detail. A tile nearer your eyes than `within` (m) is drawn on
     * every `every`-th point of the 2.5 m grid (1: the very triangles the wheels run on; 16:
     * one point every 40 m). The last level is used out to the haze. Nearer levels: a
     * smoother hill and more triangles; the readout's last lines show the cost.
     */
    detail: [
      { every: 1, within: 60 },
      { every: 2, within: 160 },
      { every: 4, within: 360 },
      { every: 8, within: 800 },
      { every: 16, within: 1e9 },
    ],
    /**
     * Far off, a square block of this many tiles a side (5 x 120 m = 600 m) is drawn as one
     * piece at the two coarsest levels, in place of its tiles: far fewer separate pieces to draw.
     */
    blockTiles: 5,
    /**
     * LIGHTER GROUND (change set 250; owner, 24 Nov 2026: the Quest runs short of its frame rate,
     * and the number of separate things drawn is the likely limit there, not triangles).
     * `farFrom`: a block is drawn as one piece once all of it is beyond the reach of this level of
     * `detail` (counted from 0), at the coarser levels from there on. 2: beyond the second level's
     * reach (160 m on the light tier), at the same detail its tiles would have had, so it looks the
     * same; 3 was the old rule (beyond 360 m), when out there each 120 m tile, about 170 triangles,
     * was its own draw call. `square`: how far a tile or block is, for choosing its detail, is
     * measured to its own square (true); the old way (false) took its bounding sphere, which
     * reaches well past a square's corners, so tiles were drawn finer, and blocks kept in tiles,
     * further out than meant. `skirtSides`: the skirts that hide the cracks between tiles, facing
     * out only (1; a crack is only seen from the finer side, and the coarser tile's skirt faces
     * that way) or both ways (2, the old way). Measured from the barn yard of estate 4242 on the
     * light tier: the ground 57 draw calls and 69,000 triangles before, 33 and 57,000 after (with
     * the light tier's smaller rut patch, `dig.patch.span`). `?ground=old` in the address draws
     * the ground the old way, all four, to compare on the headset.
     */
    farFrom: 2,
    square: true,
    skirtSides: 1,
    /** How far a tile's skirt hangs below its edge (m): it hides the cracks between tiles at different levels. */
    skirt: 9,
    /** Beyond the surveyed field the ground is carried out level from its edge this far (m), into the haze. */
    apron: 2500,
    /**
     * The ground and the forest are drawn in square tiles of this many grid cells a side
     * (48 x 2.5 m = 120 m), so what is behind you or off to the side isn't drawn. Smaller
     * tiles: fewer triangles drawn, more separate pieces to draw.
     */
    tileCells: 48,
    /**
     * SMOOTH GROUND (owner, 22 Nov 2026: "still don't like these blocky bits"). With `on`, the
     * ground is lit by a facing worked out at each point from the heights round it, so a slope
     * shades evenly instead of each 2.5 m triangle (and each 40 m one far off) catching the light
     * on its own; and its steepness, which decides where the bare rock is, is read from the same
     * facing, so the rock's edge runs smoothly instead of in triangles. `span`: how many grid
     * points either side each facing is taken over near you; `farSpan`: the same on the far
     * blocks, in their own coarse steps (0.5 of an 8-point step: 4 points, 10 m); `levelSpan`: the same
     * for a near tile's coarser levels of detail (1: a whole step of its own); more is gentler. `wobble`: how far (in steepness) the rock's edge is
     * pushed up and down the slope by the patches' picture, so it is a ragged line, not a contour.
     * `strata`: steep rock is drawn in beds, a band `dark` (share of its colour) darker every
     * `height` m up the face, tilted by `tilt` (m up for each m east), so a cliff reads as rock
     * and not as one flat slab (0 dark: none); faded out by `fadeTo` m.
     * `?facets=on` in the address draws the ground faceted as before, to compare.
     */
    /**
     * FINER NEAR GROUND (docs/PC_SCENERY_PLAN.md stage PC5; view/terrainView.ts). Drawing only;
     * `on` is the tier setting (off on the light tier). Tiles nearer your eyes than `within` m are
     * drawn at half the survey's spacing (1.25 m), the points between on a smooth curve through
     * the survey's heights; the wheels still run on the survey. Beyond it the ordinary tiles' facings
     * are taken `span` survey points either side (coarser triangles there). `?fine=off` to compare.
     */
    fine: { on: false, within: 110, span: 2 },
    /**
     * FINE GROUND's drawing (Region.fine: the compact estate's technical ground, held every 0.5 m
     * in whole tiles; view/terrainView.ts). A tile that has it is drawn on its fine points when
     * nearer your eyes than `within` m (to its own square), else on the grid's as any tile. Each
     * such tile is about 18,000 triangles, so this is the dear end of the ground: a tier setting.
     */
    finePatch: { within: 34 },
    /**
     * ROCK FACES (plan stage PC5; view/terrainView.ts `CRAG`). Drawing only; `on` is the tier
     * setting. Bare rock broken into crags from the detail picture read from all three sides at
     * `scale` m and `fine` m: facets `light` lighter and `dark` darker, and thin cracks `crack`
     * dark, fading out by `crackTo` m. `?rock=off` to compare.
     */
    rockFaces: { on: false, scale: 9, fine: 3.3, light: 0.14, dark: 0.18, crack: 0.5, crackTo: 260 },
    smooth: { on: true, span: 1, levelSpan: 1, farSpan: 0.5, wobble: 0.07, strata: { height: 8, dark: 0.2, tilt: 0.12, fadeTo: 900 } },
    /** The plantation's trees are drawn out to this many metres from your eyes (they are specks in the haze beyond). */
    treeRange: 420,
    /**
     * The ground's close detail (view/groundDetail.ts, terrainView.ts): one small picture made
     * in code, repeated over the hill, read at two sizes. It costs no triangles, only a few
     * looks into the picture for each point drawn. `on`: false draws the ground as before.
     *   tuft      one repeat of the tufts and stones every this many metres; `tuftDepth`: how
     *             much lighter and darker the tufts are (a fraction of the grass's colour).
     *   patch     one repeat of the heather and bracken patches every this many metres.
     *   heather   how much of the drier hill is heather (0 none .. 1 most), and how much of the
     *             sloping ground is `bracken`.
     *   stones    one repeat of the stones in gravel and on bare rock every this many metres.
     *   bump      how strongly the tufts and stones catch the light as if they stood up from the
     *             ground (0: flat), out to `bumpTo` m from your eyes and fading to nothing there.
     *   wind      gusts going over the grass: a lighter sheen `sheen` (a fraction) in bands
     *             `across` m apart, moving at `speed` m/s toward `from` (degrees, from north).
     */
    surfaceDetail: { on: true, tuft: 2.6, tuftDepth: 0.26, patch: 70, heather: 0.4, bracken: 0.3, stones: 1.3, bump: 0.55, bumpTo: 40, wind: { sheen: 0.07, across: 34, speed: 6, from: 250 } },
    /**
     * CRISP GROUND (docs/GROUND_LOOK_PLAN.md, stage G1; view/terrainView.ts). The ground's map is
     * one value per 2.5 m, which blended between squares smears every edge. With this on, where
     * the ground is a made surface (gravel, tarmac, a track's bare earth) the map holds the
     * DISTANCE to that surface's edge instead (in steps of `step` m): a distance is a straight
     * slope between grid points, so the edge is drawn as a clean line at any distance from the
     * eye, wobbled `wobble` m so it is not ruler-straight. The shade under the trees is drawn
     * with a clean edge where the trees' shade passes `shade` (and darker past `shadeDeep`); and
     * in the cel-shaded look wet ground and moor grass go in flat tones with clean borders.
     */
    crisp: { on: true, step: 0.05, wobble: 0.14, shade: 0.3, shadeDeep: 0.7 },
    /**
     * UNEVEN GROUND AT YOUR FEET (plan stage G5; view/groundPatch.ts): the fine patch of ground
     * round the eye gains a little unevenness of its own, up to `height` m (kept under 3 cm, so
     * it never disagrees with what the wheels feel: they read the survey), in lumps about
     * `lump` m across; `stretch`: how much longer the lumps are across the wind than along it
     * (1: round tussocks; the snow country's drifts are long). Not on made surfaces, nor where
     * wheels have pressed the ground. It fades to nothing at the patch's rim. `light`: the
     * light falls on it as if the lumps were this many times taller (the cel look's light goes
     * in bands, and 3 cm of shape would not cross one; the shape itself stays 3 cm).
     * OFF: tried on 15 Nov 2026 and it could not be seen in either look, in either country, at
     * midday or toward dusk; left here switched off rather than drawn for nothing.
     */
    rough: { on: false, height: 0.03, lump: 1.7, stretch: 1, light: 5 },
    /**
     * DARKER GROUND WHERE THINGS MEET IT (plan stage G6). `foot`, `footDark`: the ground within
     * the deepest of a tree's shade (the map's shade over `foot`: a couple of metres round the trunk)
     * is darker by this much. `rocks`, `spread`: under each rock a dark disc, this dark and
     * this many times the rock's own radius (view/contactShade.ts: one draw call for all of them).
     */
    contact: { on: true, foot: 0.74, footDark: 0.24, rocks: 0.26, spread: 1.3 },
    /**
     * THINGS STANDING ON THE GROUND near you (plan stage G4; view/groundClutter.ts; the owner:
     * "sparse"). Within `range` m of the eye, one point in every `cell` m square of the ground
     * may carry something, by a fixed rule (the same for every player):
     *   tufts, rushes  on open ground, the share of squares with a tuft of grass (`tuft`: its
     *               height, a range, m), or where the ground is wetter than `wetFrom` a rush (`rush`)
     *   stones      the share with a stone (`stone`: its size, a range)
     *   pebbles     on gravel and a track's earth, the share with a small stone (`pebble`)
     *   tips        in the snow country: the share with dead grass through the snow (and
     *               stones are then small clumps of snow)
     * `max`: the most blades and the most lumps drawn at once (two draw calls whatever the
     * count); the set is made again when you have moved `step` m. `?clutter=off` leaves it out.
     */
    clutter: { on: true, range: 24, cell: 1.5, step: 2, wetFrom: 0.45, tufts: 0.42, rushes: 0.55, tuft: [0.14, 0.3], rush: [0.3, 0.55], stones: 0.07, stone: [0.07, 0.24], pebbles: 0.12, pebble: [0.03, 0.07], tips: 0.2, max: [700, 260] },
    /**
     * MARKS UNDERFOOT in the cel-shaded look (plan stage G2; view/terrainView.ts): the close
     * detail drawn as flat dabs, not soft noise. From the detail picture's tufts, where they are
     * over `fleck` a darker fleck (`dark` of the colour), under `pale` a paler one (`light`); on
     * gravel, pebbles the same way (`pebble`: how strong). All fade out between `fadeFrom` and
     * `fadeTo` m from the eye. One more picture read for each ground pixel.
     */
    /**
     * RELIEF (view/terrainView.ts; owner, 25 Nov 2026: "you can't see the bumps in a gravel
     * road, it is a flat colour"). The ground's shape is painted onto its colour from the
     * survey's own slope (one picture read, nothing more drawn):
     *   face    ground rising away from you is this much lighter for each unit of slope (rise
     *           over run) along your line of sight, ground falling away darker;
     *   hollow  a hollow is darker and a crest lighter, by this much for each unit the facing
     *           changes in a metre;
     *   most    never more than this share lighter or darker;
     *   hill    the share of it off the made ground (gravel, tarmac, a track's earth get it all);
     *   fadeFrom, fadeTo   full within the first, none beyond the second (m from the eye).
     *   steepest the steepest slope the shading's picture can hold (rise over run): the survey's
     *           slope and its hollows are kept as a picture, four bytes a grid point, so that the fine patch of
     *           ground round the eye and every level of detail are shaded alike (change set 256).
     */
    relief: { on: true, face: 2.2, hollow: 10, most: 0.42, hill: 0.3, fadeFrom: 45, fadeTo: 80, steepest: 0.5 },
    marks: { on: true, fleck: 0.6, pale: 0.36, dark: 0.17, light: 0.09, pebble: 0.3, fadeFrom: 26, fadeTo: 46 },
    /**
     * SNOW ON THE GROUND (plan stage G3; on in the snow country: CONFIG.biomes.snow). Drawn, not
     * felt: the wheels read the snow's depth from the softness as before.
     *   ripple, rippleTone  wind ripples across open snow: lines `ripple` m apart lying across
     *               the wind (`surfaceDetail.wind.from`), broken up, in the shade colour by this much
     *   drift       big drifts: a second flat tone of snow over areas tens of metres across
     *   shade, lee  the blue-grey of snow out of the light, and how much of it the slopes
     *               facing away from the wind take
     *   tips, tipsOn  dead grass and heather tips through thin snow, under the trees and on
     *               steep ground: their colour, and how much of each fleck shows
     *   packed      a wheel mark in snow: packed, darker and bluer; `ridge`: the snow thrown
     *               up beside it, this much brighter
     *   cover       how much of a made surface's gravel the snow hides (owner, 15 Nov 2026:
     *               "yes hide the gravel in deep snow"): 1 all of it but the wheel marks,
     *               less leaves ragged patches of it showing
     */
    snow: { on: false, ripple: 0.85, rippleTone: 0.1, drift: 0.07, shade: 0xb4c4d8, lee: 0.14, tips: 0x8c8258, tipsOn: 0.75, packed: 0x8f9fb3, ridge: 0.07, cover: 0.82 },
    /**
     * The wheel marks drawn along the tracks and the side trails (view/groundDetail.ts): read
     * out to `reach` m from a way's middle line, in steps of `step` m. `gauge`: how far apart the
     * two marks' middles are; `mark`: how wide each is; `fringe`: how far out from the middle
     * the grass beside a trail is worn. `fadeTo`: drawn out to this many metres from your eyes.
     */
    trackLines: { reach: 6, step: 0.04, gauge: 1.62, mark: 0.4, fringe: 2.3, fadeTo: 450 },
    colours: {
      grass: 0x6f8f4a,
      grassDry: 0x8a9455,
      /** Rough moor grass and rushes (the open hill, and wetter ground). */
      moor: 0x7d7a48,
      /** Under the plantation: needle litter underfoot, and the forest's dark green from far off. */
      forestFloor: 0x54482f,
      forestFar: 0x2e4630,
      sea: 0x4f6672,
      /** Standing water in a bog's ruts: the grey sky in it. */
      puddle: 0x7d8b90,
      /** A track's bare earth starts to show as wet earth at this softness, and is all mud by `mudFull`. */
      mudFrom: 0.14,
      mudFull: 0.5,
      /** The same for the open hill, which keeps its grass until it is a good deal wetter. */
      hillMudFrom: 0.56,
      hillMudFull: 0.9,
      gravel: 0x8d877a,
      concrete: 0x9a9890,
      /** Softness 0.5 and 1: wet earth, then black peat. */
      soft: 0x5c4a33,
      bog: 0x2e261c,
      sky: { horizon: 0xcfd6da, zenith: 0x8fa3b5 },
      /** The country beyond the estate, seen on the skyline (view/skyView.ts): the nearer hills, the far mountains, and what lies on the mountains' tops (snow; null: nothing). */
      backdrop: { near: 0x566b52, far: 0x66788a, cap: 0xdfe6ea as number | null, cloud: 0xffffff },
      /**
       * Bare rock on steep ground: it shows from a steepness of `rockFrom` and is all rock by
       * `rockFull` (steepness: 0 on the level, 0.13 at 30 degrees, 0.29 at 45, 1 on a wall).
       */
      /** Heather on the drier hill (brown-purple out of flower), and bracken on the slopes (gone rust-brown). */
      heather: 0x6a5651,
      bracken: 0x8c6a3f,
      rock: 0x6f6b63,
      rockFrom: 0.3,
      rockFull: 0.45,
      /** What the wheels throw up. */
      spray: 0x3a2f22,
      /** The daylight: the sun's colour and strength, and the sky's and the ground's glow (strength). */
      light: { sun: 0xfff4e2, sunPower: 1.3, sky: 0xd2dce4, ground: 0x8c8f78, glow: 1.9 },
    },
  },

  truck: {
    /** Which kind of vehicle this is (sim/specs.ts), and what she is called. */
    id: 'ranger',
    name: 'Tarbert Ranger',
    /**
     * The instrument panel (view/truck/dials.ts, sim/gauges.ts). The rev counter reads to
     * `revMax` rpm: green from the first to the second of `revGreen` (where she pulls best),
     * amber from `revAmber`, red from `revRed` (the governor's top is `engine.maxRpm`). The
     * water gauge is green up to `tempWarn` deg C, amber to the boil (`cooling.boilAt`), red
     * beyond; at `tempWarn` the red WATER lamp lights: back off, or she boils. The amber OIL
     * lamp lights below `oilWarn` bar; the red CHARGE lamp while the master switch is on and
     * she is not running. The panel's own lamps light the faces `lit` bright with the master on.
     * A big truck's tyre gauge (central tyre inflation) reads `tyreBar` bar at road pressure.
     */
    // (`inclineEase`: how fast the inclinometer's silhouettes settle, per second (a liquid-damped instrument); `inclineRed`: degrees past which its scale is red, roll and pitch.)
    dash: { revMax: 3000, revGreen: [900, 1900], revAmber: 2300, revRed: 2550, tempWarn: 98, oilWarn: 1.0, lit: 0.85, tyreBar: 3.6, inclineEase: 2.5, inclineRed: { roll: 30, pitch: 35 } },
    /** The cooling fan's turns for each turn of the engine (its belt's pulleys). */
    fanRatio: 1.25,
    /**
     * Is she found under a tarpaulin that has to be pulled off first? Off for now (owner, 10 Nov
     * 2026: "it will only be needed when we find stuff later"); the sheet and its code are kept.
     */
    foundUnderTarp: false,
    /**
     * Leaning out of the driver's window (desktop, a held key: in VR you just lean): how far
     * the eye moves from the driving position (design frame, m: out to her left, down, forward),
     * and how long the move takes (s). It puts the head just outside the door, over the step.
     */
    leanOut: { offset: [-0.9, -0.06, -0.3], time: 0.3 },
    /** How far a cab door swings open (degrees). */
    doorOpenDeg: 68,
    /**
     * Her SLOTS (the catalogue's, `CONFIG.catalogue`; sim/catalogue.ts): what she is made of, as
     * the family and the tags a part must have to go in each. `wheel` is one slot per wheel.
     * Every kind lists all her own (another kind's slots are laid over a copy of these: null
     * for one she has not got).
     */
    slots: {
      engine: 'engine diesel heavy',
      starter: 'starter heavy',
      charging: 'charging dynamo',
      battery: 'battery heavy',
      radiator: 'radiator heavy',
      fuelPump: 'fuelPump diesel',
      fuelFilter: 'fuelFilter diesel',
      injection: 'injection diesel heavy',
      gearbox: 'gearbox heavy',
      axleFront: 'axle heavy',
      axleRear: 'axle heavy',
      axleRear2: null,
      wheel: 'wheel heavy',
    } as Record<string, string | null>,
    /** All up, empty (kg): a 7-tonne 4x4 cargo truck. */
    mass: 7000,
    /**
     * Her centre of mass (design frame): low between the frame rails and forward of the middle,
     * because the engine sits over the front axle and the bed is empty. It puts about 59 % of
     * her weight on the front axle, which is why she is poor in mud in rear-wheel drive.
     */
    com: [0, 1.15, -0.35],
    /**
     * Moments of inertia about the centre of mass (kg m2), from a box of her size: `pitch`
     * about her x axis, `yaw` about y, `roll` about z. A low roll inertia with soft springs is
     * what makes the cab wallow.
     */
    inertia: { pitch: 26000, yaw: 27000, roll: 6500 },

    /** Axles: `z` along her, `halfTrack` out to the wheel's middle. Wheels are FL, FR, RL, RR. */
    axles: {
      front: { z: -1.95, halfTrack: 0.95 },
      rear: { z: 1.95, halfTrack: 0.95 },
      /** A six-wheeler's second rear axle (her rear bogie is `rear` and this, geared together); null: she has four wheels. */
      rear2: null as null | { z: number; halfTrack: number },
    },
    /**
     * TRACKS (run 4; sim/vehicle.ts): null for a vehicle on wheels. A tracked vehicle stands on
     * her ROAD WHEELS, one spring and ray each as a truck's wheels are, at `stations` (z along
     * her, each side), `halfTrack` out to the track's middle; `wheel.radius` is then the road
     * wheel's with the track under it. What makes them a track:
     *  - all one side's road wheels turn as one (the track joins them), so the driveline has
     *    three things that spin: the engine and the two tracks (`inertia` each: the track, its
     *    sprocket and wheels, kg m2);
     *  - she STEERS BY HER TRACKS. The steering gear makes the two tracks' speeds differ by
     *    the steering position times engine speed / `steerRatio` (as the regenerative steering
     *    boxes of British tanks did: the same difference in every gear, so she turns tighter
     *    in a low gear and spins about her middle in neutral), with up to `steerTorque` N m at
     *    the sprockets to hold it; at rest the same gear holds the tracks together (she runs
     *    straight). The power one track gives up goes to the other, through the engine's row
     *    of the equations: nothing is lost in a brake;
     *    SINCE CHANGE SET 220 she is steered by TWO LEVERS (owner: "the tank still steers bad, get
     *    rid of the tiller"): in gear a lever pulled back slows its own track to (1 - cut) of the
     *    other's, the cut being the lever's pull to the power `leverCurve` (2: half back cuts a
     *    quarter, a turn of about 10 m; right back stops that track and she pivots on it). So she
     *    turns on a radius set by the lever, whatever the gear, and backing she swings as a car
     *    does. The engine-speed steering above is now hers in NEUTRAL only (the turn on the spot).
     *    Both levers back together brake her. (`TruckState.levers`; intents `leverL`, `leverR`;
     *    `steer` moves them for the keys, a stick or a controller.)
     *  - a track's plates are `width` m wide and bear along its whole run, so a station's
     *    share of ground is `width` x the stations' pitch: her ground pressure is LOW for her
     *    weight, and she settles no deeper than a truck (sinkage goes by pressure);
     *  - its grousers bite: soft ground costs it grip as if spread `spread` times (as a
     *    tyre let right down is); sideways it slides more easily than along (`sideMu` of
     *    its grip), which is what lets her skid round;
     *  - but turning SCRUBS: the ends of the tracks go sideways over the ground, and that
     *    tears it as wheelspin does (`scrub`: how much of the sideways slide counts as slip
     *    for digging; whatever her ground pressure, and on grass down to `tear` m, deeper
     *    than a spinning tyre tears turf), which is where a tank's deep marks come from;
     *  - the marks are pressed `press` places across the track's width.
     * `brake`, `hand`: the brakes' torque on each track (N m). `trainDrag`: the drag of her
     * final drives and gear train turning in their oil (N m at the sprockets, on the two tracks'
     * mean speed): small, but it is all that stops her wandering off as she turns on the spot
     * in neutral, when nothing else ties the tracks' mean speed to anything.
     *
     * TRACK FAULTS (run 4, H2; on her `trackL` / `trackR` slots, sim/faults.ts). A track that is
     * THROWN (off its sprocket) or BROKEN (a link parted) drives nothing: that side's road
     * wheels roll free on the ground, `offRolling` times as hard as on their track, and its
     * brake holds nothing. A thrown track goes back on by SLACKENING its tensioner (the nut at
     * the idler, with the spanner) and creeping her straight (`walkSteer`: the steering within
     * this of the middle; no faster than `walkSpeed` m/s at the sprocket) for `walkOn` m, which
     * the sprocket's teeth take the track up over; then the tensioner is done up again. A track
     * left SLACK and driven is thrown when it scrubs sideways faster than `throwScrub` m/s for
     * `throwTime` s (a turn on the spot, a hard turn at speed). A broken track wants a spare link
     * and pin first, and is then a thrown one. A SEIZED ROAD WHEEL does not turn: its track is
     * dragged over it (her steering gear holds her straight against it, so she labours rather than pulls), up to `wheelSeized` N m at the sprocket; penetrating oil on its hub
     * frees it by `oilFrees` a squirt.
     */
    track: null as null | { stations: number[]; halfTrack: number; width: number; inertia: number; steerRatio: number; leverCurve: number; steerTorque: number; trainDrag: number; offRolling: number; walkOn: number; walkSteer: number; walkSpeed: number; throwScrub: number; throwTime: number; wheelSeized: number; oilFrees: number; spread: number; sideMu: number; scrub: number; tear: number; press: number; brake: number; hand: number },
    /** She has no winch (a tank): no hook to take, no winch lever. */
    noWinch: false,
    /**
     * A TRAILER (run 4, H3; sim/vehicle.ts): null for anything with an engine. A drawbar
     * trailer stands on her own wheels (so any truck may pull her, by the tow hook at its tail)
     * and is drawn along by a DRAWBAR `bar` m long, pinned to her front axle's turntable at
     * `pivot` (design frame) and dropped over the truck's rear tow hook. In the model the bar
     * is a stiff rod (`stiffness` N/m, `damping` N s/m: it pushes as well as pulls) between
     * those two points, and her front wheels steer to where the bar points (up to
     * `steering.maxDeg`), so she follows round a bend and can be reversed, with care. She is
     * coupled by hand, at her bar, when a truck's tow hook is within `reach` m of the bar's
     * eye. Her brakes are the towing truck's (an air line); standing alone she has her own
     * parking brake. Her winch turns with the towing truck's engine (a drive taken off it).
     * She has no cab, engine or controls, and nobody rides in her.
     */
    /** (Owner, 21 Nov 2026: "the coupling should work based on proximity". She COUPLES HERSELF when a truck's tow hook comes within `reach` m of her bar's eye, ahead of her, the truck going no faster than `coupleSpeed` m/s; the eye then slides home on the hook at `settle` m/s, so there is no jolt. The button on her headboard lets her go, and she will not couple again until the truck has drawn `clear` m off.) */
    trailer: null as null | { pivot: number[]; bar: number; reach: number; stiffness: number; damping: number; coupleSpeed: number; settle: number; clear: number },
    /**
     * A SOFT BODY (sim/softBody.ts; owner, 22 Nov 2026: "soft body physics for one of the
     * vehicles as a test", then "apply it to all vehicles"; change sets 170 and 177): her shell
     * (the outline in `damage.skins.<kind>`) a lattice of point masses on her rigid chassis, which
     * bends where she lands and keeps the shape. Her own settings, only what differs from the
     * shared ones (CONFIG.softBody, where every number is explained): her grid's `spacing` (m),
     * and `strength` (her yields' multiplier). Null: none, her dents from the damage skin
     * (CONFIG.damage, the knocks): the tank. Every other kind has one.
     */
    soft: { spacing: 0.2 } as null | { spacing?: number; reach?: number; patch?: number; room?: number; strength?: number },
    /**
     * A deck that carries another truck (a transporter's: sim/deck.ts); null: she has none.
     * `rail`: the line the casualty's wheels run up, as points [z, height] in the lorry's
     * design frame from the ramps' foot on the ground to the deck (flat from the last point
     * forward). `stop`: how far forward her leading axle goes (the headboard). `capacity`:
     * the heaviest truck she is rated for (kg: used by the access ratings; a heavier one that is
     * winched up simply finds the winch short of the pull). With her ramps let down the line
     * is a SURFACE the wheels run on, as wide as her body (change set 154); a truck whose
     * leading axle comes within `home` m of the headboard (the winch's drum stops her short of it: the straps draw her the rest), within `side` m of the centre line
     * and lined up with her to `alignDeg`, is strapped down (`carried`), brought square over
     * `settle` s. Paid out, the straps let her down the deck on the winch's brake and let her go as a truck on the ramps once her trailing axle is `letGo` m past the crest of the ramps. `rampUpDeg`: how far the ramps fold up from lying down the slope.
     */
    /**
     * Where her recovery kit is carried (design frame), where it can be seen and reached from
     * the ground: the planks on edge in brackets along the outside of the bed's left side
     * (the first plank's middle; the rest stack outward two deep, then a second row above),
     * and the shovel clipped along the right side, with the strap and block and the coiled rope hung either end of it.
     */
    // (`bag`: the lifting bag, rolled, where each kind carries one bought from the shelves: on the Ranger her bed's floor just behind her tool chest (which stands at the headboard since change set 229). Change set 223: it had a place only on the Scout.)
    kitStow: { plank: [-1.25, 1.66, 1.8], shovel: [1.25, 1.8, 1.8], strap: [1.27, 1.62, 2.75], rope: [1.27, 1.62, 0.85], bag: [0.55, 1.61, 1.25], ramp: [0.75, 1.47, 2.5] } as { plank: number[]; shovel: number[]; strap: number[]; rope: number[]; lash?: number[]; puller?: number[]; bag?: number[]; ramp?: number[] },
    /** The floor parts off a truck can be carried on (sim/parts.ts `stowPart`): x within ± `x`, z between `z`, at height `y` (design frame, m); null: she has nowhere open to carry them. The Ranger's: her cargo bed. */
    loadFloor: { x: 1.08, z: [0.4, 3.2], y: 1.47 } as null | { x: number; z: number[]; y: number },
    /**
     * Where she carries the repair gear (the shed's supplies: booster pack, batteries, cans), when
     * it is not her load floor; null: her load floor. Any of it goes on any of the players' trucks
     * (owner, 19 Nov 2026: "put the full repair gear in the boxes on the trucks"), in rows across
     * the floor in the order it was put on (view/itemsView.ts `stowSpot`).
     */
    stores: null as null | { x: number; z: number[]; y: number },
    /**
     * Her lockers (owner, 19 Nov 2026: "inside the lockers would be better for the gear"): each
     * the inside of a box (`box`: x0, x1, y0, y1, z0, z1, design frame, m) with a door that opens
     * (`door`: `left` or `right`, a side door hinged upright at its front edge; `top`, a lid hinged
     * at its front edge). The repair gear goes in through an open door and stands inside in a row
     * (view/itemsView.ts `lockerSlots`); shut, it is out of sight and out of reach. What does not
     * fit goes on her store floor. The Ranger's: a tool chest across the front of her bed.
     */
    /** How far the Ranger's tailgate swings down when let down (deg about its hinge along the bed's tail). */
    gateOpenDeg: 100,
    lockers: [{ box: [-1.0, 1.0, 1.47, 1.98, 0.37, 0.99], door: 'top' }] as { box: number[]; door: 'left' | 'right' | 'top'; place?: string }[], // (at the front of her bed, against the headboard: owner, 23 Nov 2026, change set 229; her old load, when she carries it, behind it)
    /**
     * A crane (a wrecker's: sim/vehicle.ts `jibHead`); null: she has none, and her winch's cable
     * leaves by `winch.fairlead`. A jib `length` m long on a king post at `pivot` (design
     * frame). It SLEWS (turns about the upright; 0: straight out over her tail; to
     * `slewMaxDeg` either way, at `slewRate` degrees a second) and LUFFS (its angle above
     * level, within `luffDeg`, at `luffRate`; it starts at `startDeg`). The winch's cable
     * runs over its head: the hoist. The hook hangs `hookDrop` m below the head when it is
     * home. The jib moves only with the engine running (her hydraulics), and holds where it
     * is left. The hoist's cable pays out from the head: the hook hangs `hookDrop` m below it
     * at the least and is let down on its cable to the ground (sim/winch.ts).
     *
     * `legs`: her two stabiliser legs (outriggers), one each side, worked by two held buttons
     * on the crane's box (sim/vehicle.ts). Each slides out sideways `reach` m on its beam, then
     * its jack goes down up to `drop` m, at `rate` m/s, with the engine running. Its foot is a
     * stiff spring on the ground (`stiffness` N/m, `damping` N s/m, `mu` its grip): the jack
     * stops pushing down once the foot carries `set` N (the relief valve: it takes some of her
     * weight off the springs, not lift her off her wheels), and from then on holds; when the
     * crane leans her over, the leg on that side takes the load. `at`: her right leg's foot,
     * stowed (design frame); the left is its mirror.
     */
    crane: null as null | {
      pivot: number[];
      length: number;
      slewMaxDeg: number;
      luffDeg: number[];
      startDeg: number;
      stowDeg: number;
      slewRate: number;
      luffRate: number;
      hookDrop: number;
      /** How fast the hoist lets the empty hook down from the jib's head, or winds it back up to hang there (m/s, the engine running): the drum's own speed at tick-over is a few cm a second, and an empty hook comes down on the drum's brake. */
      hookSpeed: number;
      legs: { at: number[]; reach: number; drop: number; rate: number; set: number; stiffness: number; damping: number; mu: number };
      /** Worked by hand (a workshop crane's pump and chain: CONFIG.vehicles.kelso): no engine needed. */
      hand?: boolean;
    },
    /** Tyres on a transporter's steel ramps and deck (sim/deck.ts): the tyre's own grip times this (chequer plate, a little wet). */
    deckGrip: 0.85,
    /** How far the ramps and deck reach out past a lorry's body on each side (m): they are as wide as her platform, which a wheel's width and a driver's aim need (sim/deck.ts). */
    deckEdge: 0.3,
    /** The ramps' guide kerbs (sim/deck.ts, change set 154): the ramps flare `deckFlare` m wider each side at their foot, so a truck that arrives a little off the line is funnelled on, and a wheel is held `kerb` m inside the surface's edge, the truck eased sideways at `rate` a second (as a real low loader's side rails hold her on: without them a dead truck winched up by an eye off her centre line, which every kind has, crabs across the ramp and drops off its edge). */
    deckFlare: 0.8,
    deckKerb: { kerb: 0.15, rate: 6 },
    deck: null as null | { rail: number[][]; stop: number; capacity: number; side: number; alignDeg: number; settle: number; home: number; letGo: number; rampUpDeg: number },
    /**
     * Big tyres that fill the wings (owner, Nov 2026: "fill the arches a bit better"): 1.22 m
     * across, 0.36 wide. The body's height off the ground doesn't depend on this (the springs'
     * mountings are worked out from it), and the axles' reduction below was raised in step
     * with it, so her speed in each gear and her pull at the tyre are as they were.
     */
    wheel: {
      radius: 0.61,
      width: 0.36,
      /** A wheel, hub and half-shaft's inertia about the axle (kg m2). */
      inertia: 20,
    },
    /**
     * Suspension: one ray per wheel, straight down from a point on the chassis, with a spring
     * and a damper along it. `maxLength` is the spring fully extended (the wheel hanging),
     * `minLength` the bump stop. The springs are soft (the body bounces at about 1.4 Hz front,
     * 1.6 Hz rear) and lightly damped (about a quarter of critical), so she rocks on the brakes
     * and wallows over ruts. `bumpStiffness` is the tyre and bump rubber once a spring is
     * right up. The mounting points' heights are worked out so that she sits level on firm
     * ground with each axle `wheel.radius` up (sim/vehicle.ts, wheelMounts).
     */
    suspension: {
      /**
       * Tilted further than this from the upright (the cos of the tilt: 0.25 is about 75 degrees),
       * a wheel's ray no longer reaches the ground; past it she lies on her tyres' outer faces
       * (and her body), which grip as her body does (sim/vehicle.ts). Before 22 Nov 2026 nothing
       * stood for the tyres' faces, and a truck on her side rested at the edge of this on her lower
       * tyres' springs, which then point nearly sideways: they pushed her slowly across the ground.
       */
      sideways: 0.25,
      maxLength: 0.45,
      minLength: 0.1,
      front: { stiffness: 160000, damping: 9000 },
      rear: { stiffness: 145000, damping: 7200 },
      bumpStiffness: 900000,
      bumpDamping: 20000,
    },
    /**
     * Steering: the front wheels turn up to `maxDeg` (the inner one; the outer less, so both
     * roll round the same centre), following the steering wheel at `rate` of full lock per
     * second (heavy, unassisted). The wheel is `turns` lock to lock.
     */
    steering: { maxDeg: 34, rate: 1.1, turns: 2.5 },

    /**
     * The engine (sim/engine.ts): a slow, naturally aspirated six-cylinder diesel of about 8.2
     * litres, of the kind the army's trucks of the 1960s carried.
     *
     * `torqueCurve`: the torque she gives at the flywheel at full fuel (N m) against revs
     * (rpm), as a maker would publish it: 560 N m at 1400, about 150 hp at 2600 (it was set
     * higher in Nov 2026, with a taller axle: the owner found her "too slow and deliberate").
     * Each vehicle has her own (CONFIG.vehicles). For a turbocharged engine it is the curve
     * once the turbocharger has caught up (`turbo`); until then she gives less.
     *
     * `friction` + `frictionPerRpm` x revs: what it takes to turn her over (N m): the pistons'
     * and bearings' friction, pumping the air through, and the fan, the dynamo and the pumps.
     * It is what slows her when you lift off, and what holds the truck back in gear (engine
     * braking). The fuel makes it up first, so the curve above is what is left over at the
     * flywheel. Worked out as a real diesel's: about 1.5 bar of the cylinders' pressure at
     * 1000 rpm, rising to 2.5 bar at full revs. (Until Nov 2026 it was about half that, and
     * with a heavy flywheel, lifted off in neutral, she took nine seconds to fall back to
     * idle: the owner, "the engine spools down slowly after releasing the throttle".)
     * `inertia`: crank, flywheel and clutch (kg m2).
     *
     * The governor holds the revs the throttle asks for (`idleRpm` to `maxRpm`), giving full
     * fuel once she is `droopRpm` below them. Torque falls away fast below about 300 rpm (too
     * slow to burn well), so an overloaded engine's revs collapse; below `stallRpm` she dies.
     * `stoppedDrag`: the compression that holds a stopped engine (and the truck, left in gear).
     *
     * `turbo`: a turbocharger (`gain` 0: none, as hers). The exhaust drives it, so it gives
     * nothing until she is both turning and burning fuel: its steady boost rises from nothing
     * at `spoolRpm` to full at `fullRpm` at full fuel (part fuel is as so many fewer revs).
     * The turbine spins up with time constant `rise` s and coasts down over `fall` s. Full
     * boost lets her burn `gain` more fuel than she could breathe without it; until it has
     * caught up she gets only the air she has, so she pulls less than her curve (turbo lag),
     * and the fuel the governor gives her beyond that air is black smoke.
     */
    engine: {
      torqueCurve: [
        [0, 0],
        [150, 145],
        [300, 335],
        [600, 465],
        [1000, 535],
        [1400, 560],
        [2000, 510],
        [2600, 410],
        [3000, 300],
      ],
      idleRpm: 560,
      maxRpm: 2700,
      droopRpm: 130,
      stallRpm: 90,
      inertia: 2.0,
      friction: 42,
      frictionPerRpm: 0.042,
      turbo: { gain: 0, spoolRpm: 900, fullRpm: 1400, rise: 0.7, fall: 1.5 },
      stoppedDrag: 70,
      /**
       * The starter (step 4 will feed it from the batteries): its torque at a standstill
       * (N m at the crank), falling to nothing at `freeRpm`. She fires once she has turned
       * faster than `fireRpm` for `fireTime` s.
       */
      starter: { torque: 330, freeRpm: 260, fireRpm: 120, fireTime: 0.7 },
      cylinders: 6,
      /**
       * Starting from cold (sim/engine.ts): for `warmTime` s after she catches, cylinders
       * miss (up to `missCold` of them at first), so the revs stumble up and the idle is
       * lumpy before it settles. Stopped, she forgets it over `coolTime` s.
       */
      firstStart: { warmTime: 6, missCold: 0.42, coolTime: 600 },
      /**
       * A WORN ENGINE: low compression (run 2, P3; the engine part's fault `compression`, 0..1,
       * how much of her compression is gone, each cylinder its own share of it). Less squeeze:
       * she spins over more freely on the starter (`dragLess` of her stopped drag gone at 1), but
       * the air is not squeezed hot enough to light the diesel until she turns faster: the speed
       * she must turn at to fire goes up by `fireRise` times at 1 (less once she is warm: a worn
       * engine starts hot when it will not start cold). Running: `power` of her torque lost at 1,
       * cylinders missing cold (`missCold`), oil got past the rings and burnt (`oilUse` of the
       * sump a second at idle revs, more with the revs; grey smoke, `smoke`). Dealt: `dealt`.
       */
      worn: { dragLess: 0.5, fireRise: 1.6, power: 0.4, missCold: 0.5, oilUse: 0.00006, smoke: 0.45, dealt: [0.55, 0.8] as [number, number] },
      /**
       * AN OLD ENGINE'S SMOKE (sim/systems.ts `exhaustSmoke`), by the wear of the engine in her
       * (the engine part's `wear`: her own is as worn as she is, a rebuilt one `restore.rebuilt`).
       * At `clean` wear or less she burns clean; from there to worn right out (1) she gains:
       *   haze   a steady grey-blue haze running warm (oil past rings and guides, dribbling
       *          injectors): this much white at worst, a third as much black with it;
       *   puff   black each time the rack opens: this much at worst when the fuel setting has
       *          jumped `step` or more ahead of what her burning has caught up with, which
       *          follows the rack in about `lag` s (so a puff clears in a second or so);
       *   early  black under load starting this much of the rack sooner than a sound engine's 0.8;
       *   sound  the share of that full-fuel black an engine in good order still makes (the
       *          rest comes with wear: flooring a clean engine from idle is a wisp, not a cloud).
       *   coldSound  the share of an old engine's white cloud at a cold start that one in good
       *          order makes;
       *   petrol the share of a diesel's fuel smoke (cold, floored, opened up) a petrol engine
       *          shows: her mixture is metered. Her oil haze is not reduced;
       *   size   the least and most her exhaust is drawn beside the Ranger's (`exhaustSize`: by
       *          the square root of her best torque over the Ranger's: a small engine pumps less gas).
       */
      oldSmoke: { clean: 0.15, haze: 0.14, puff: 0.85, step: 0.3, lag: 0.5, early: 0.2, sound: 0.3, coldSound: 0.3, petrol: 0.25, size: [0.5, 1.7] as [number, number] },
      /**
       * A SEIZED ENGINE (the engine part's fault `seized`): the crank will not turn at all: the
       * most torque her friction will stand before it turns (N m). Nothing a starter or a tow
       * can put on it. (A clutch slips first: towed in gear, her wheels drag the clutch round.)
       */
      seizedDrag: 60000,
      /**
       * STARTING SPRAY (owner, 20 Nov 2026: "spray Easy Start into the carburetor or the air
       * intake ... a key part of starting old vehicles"; the game's own can, sim/items.ts `spray`).
       * Ether drawn in with the air (`systems.ether`, in seconds of spray): it lights at a far
       * lower squeeze than diesel, so while there is some in her a cylinder fires once she turns
       * faster than `fireRpm`, whether or not diesel is reaching her, and she will catch at
       * `fireLess` less than the speed she would otherwise need. Each cylinder's firing on it
       * gives `torque` of her full torque, and each intake stroke uses `use` of it; standing, it
       * blows away at `evaporate` a second. Too much (above `knockAbove`): it all goes off at
       * once, a hard KNOCK, and each knock takes `wear` off her compression (the engine's fault).
       * The can holds `can` seconds of spray.
       */
      ether: { fireRpm: 50, fireLess: 0.6, torque: 0.35, use: 0.06, evaporate: 0.25, knockAbove: 2.5, wear: 0.002, can: 40 },
      /**
       * A DROWNED ENGINE (W2): water drawn in through the air intake (under the water's surface,
       * or under the bow wave she pushes: sim/vehicle.ts) while the engine turns: `ingest` of a
       * cylinder's worth per thousand revolutions a minute each second, more the deeper the
       * intake. Water does not squeeze: past `lockAt` she is HYDRAULICALLY LOCKED, stops dead
       * and will not turn (the engine part's fault `water`). Locked while she was turning
       * faster than `bendRpm`, a connecting rod bends: `bend` of her compression gone for good.
       * The fix: crack the injectors (the spanner; on a petrol engine, the plugs out) and turn
       * her over: each revolution blows out `expel` of the water. Cracked, nothing fires.
       */
      drown: { ingest: 0.5, lockAt: 0.12, bendRpm: 1100, bend: 0.3, expel: 0.06 },
      /**
       * THE COMPRESSION GAUGE (run 2, P3): what a sound cylinder squeezes to on the starter
       * (bar), reached once she turns at `fullAt` rpm; a cylinder reads less by its share of her
       * wear (each cylinder's share, 0.5 to 1 of `compression`, dealt from her id).
       */
      compressionBar: { sound: 30, fullAt: 150 },
      /**
       * DIESEL OR PETROL (run 2, P4). A diesel lights her fuel by the heat of compression and is
       * stopped by cutting the fuel (the stop lever). A PETROL engine lights it with a SPARK: the
       * coil makes it from the batteries' 24 V each time the distributor's points open, the
       * distributor's rotor sends it round its cap to each plug in turn, and the plug fires it.
       * She is stopped by her ignition (the master switch: no spark); her carburettor's bowl is
       * kept full by a mechanical pump driven off the engine; and she wants her CHOKE (the knob
       * that is the stop on a diesel) to start cold.
       *   spark     the ignition: below `lowVolts` at the coil the spark weakens, gone at `noVolts`
       *             (flat batteries sagging under the starter); a spark weaker than `fires` does
       *             not fire a cylinder. Faults (sim/faults.ts): the coil's `dead`; the
       *             distributor's `points` (dirty, burnt: the spark weakens to nothing at 1) and
       *             `cap` (cracked: the spark tracks to earth, cylinders miss in spells, all of
       *             them at 1); the plugs' `fouled` (the share of the set that will not fire,
       *             each plug its own).
       *   choke     cold (her `warm` below `coldBelow`) with the choke in, the mixture is too thin
       *             to catch: she must turn `coldFire` times faster than she can; running cold, her
       *             cylinders miss `coldEven` of a diesel's cold misses with the choke out (rich: she
       *             fires evenly), `coldThin` of them with it pushed in too soon. Choke out when she is
       *             warm: too rich: black smoke (`richSmoke`) and cylinders missing (`richMiss`).
       *   carb      the mechanical pump fills the carburettor's bowl (`systems.primed`) as she
       *             turns: `refill` of a bowl a second at 150 rpm, from the tank. A GUMMED
       *             carburettor (run 3, S3: old fuel gone to varnish in its jets) fills `gumFill`
       *             as fast at its worst, and starves her: her cylinders miss `gumMiss` of the time
       *             at tick-over, fewer as she is opened up (none from `gumClears` rpm).
       *   points    cleaning the points with the screwdriver at her open distributor: `clean` of
       *             their dirt a second.
       */
      fuel: 'diesel' as 'diesel' | 'petrol',
      ignition: {
        spark: { lowVolts: 20, noVolts: 15, fires: 0.35 },
        choke: { coldBelow: 0.5, coldFire: 2.4, richSmoke: 0.5, richMiss: 0.25, coldEven: 0.3, coldThin: 1.5 },
        carb: { refill: 0.3, gumFill: 0.25, gumMiss: 0.55, gumClears: 1800 },
        points: { clean: 0.3 },
        /** Faults dealt: how dirty the points, how cracked the cap, how many plugs fouled. */
        dealt: { points: [0.85, 1] as [number, number], cap: [0.55, 0.85] as [number, number], fouled: [1, 1] as [number, number], gummed: [0.7, 1] as [number, number] },
      },
    },
    /**
     * The batteries and the starter's supply (sim/systems.ts). Two 12 V batteries in series.
     *   restVolts   volts at rest, flat and fully charged.
     *   internal    the pair's internal resistance when full, as a fraction of the starter's
     *               own; it rises as charge falls (divided by charge^`internalPower`), which is
     *               why a tired battery shows nearly full volts at rest and collapses on load.
     *   dropOutVolts  below this at the terminals the starter's solenoid can't hold in: it
     *               clicks, drops out, and tries again every `clickPeriod` s.
     *   crankDrain  charge used per second at the starter's stall current.
     *   chargeRate  charge put back per second by the dynamo above `chargeRpm`, showing
     *               `chargeVolts`. A battery never holds more than its `health`.
     *   flat        the flat-batteries fault: a worn-out pair (`health`), charged to somewhere
     *               in `charge` (the low end only clicks, the high end groans round).
     */
    electrics: {
      restVolts: [21.0, 25.4] as [number, number],
      internal: 0.15,
      internalPower: 1.5,
      dropOutVolts: 9,
      clickPeriod: 0.42,
      crankDrain: 0.004,
      chargeRate: 0.004,
      chargeRpm: 650,
      chargeVolts: 27.6,
      flat: { health: 0.22, charge: [0.06, 0.3] as [number, number] },
    },
    /**
     * Fuel (sim/systems.ts). The tank (litres), and the line from it through the lift pump and
     * filter to the injection pump, which holds `line` litres and can be part air (`primed`).
     *   stroke      what one full stroke of the hand primer moves (litres). With the filter's
     *               bleed screw open the air goes out ahead of the fuel; with it shut the
     *               primer only squeezes the air, and gets no further than `shutLimit`.
     *   fireAt      below this much fuel in the line none reaches the injectors: no smoke, no
     *               firing. `solidAt`: from here up it is as good as bled (what is left works
     *               itself out, `selfPurge` per second running).
     *   air         in between she runs but hunts: slugs of air come through and cylinders
     *               miss, more of them the faster fuel is being drawn (`missBase` + `missLoad`
     *               x rack x rpm / 1000, times the air), in spells about `spell` firings long.
     *   dryDraw     with the tank dry and the engine turning, the lift pump draws the line
     *               empty at this rate (per second).
     *   bsfc        fuel burnt, kg per kW h at the flywheel; `idleBurn` litres an hour ticking over.
     */
    fuelSystem: {
      capacity: 120,
      start: 60,
      /** Left standing, the fuel gauge's sender has stuck: the gauge reads this whatever is in the tank. */
      /** Litres left in the tank of the truck abandoned out on the hill. */
      abandonedTank: 22,
      stuckSender: 0.3,
      line: 0.4,
      stroke: 0.03,
      shutLimit: 0.4,
      fireAt: 0.5,
      solidAt: 0.95,
      selfPurge: 0.02,
      air: { missBase: 0.8, missLoad: 3.5, spell: 40 },
      dryDraw: 0.08,
      bsfc: 0.25,
      idleBurn: 1.2,
      /** The seized stop lever: how much one full push or pull frees it with penetrating oil on it, and without. */
      stopWork: { oiled: 0.13, dry: 0.004 },
      /**
       * WATER IN THE FUEL FILTER (run 2, P2; the filter's fault `water`: how much of its glass
       * sediment bowl is water, which lies under the diesel). Below `reach` it is under the
       * outlet and does no harm. Above it, slugs of water go to the pump with the fuel and the
       * cylinders they reach miss (as air does: `missBase` + `missLoad` x rack x rpm / 1000,
       * times how far above `reach`, in spells); from `drowned` up the pump gets nothing but
       * water: she cranks and smokes white (the mist of it) and never fires.
       * The DRAIN TAP under the bowl, open, lets it out at `drain` of a bowl a second: the water
       * first, then fuel (`drainFuel` litres a second from the tank); and the line draws air in at
       * the filter at `drainAir` a second all the while it is open, so it wants bleeding after.
       * Dealt: somewhere in `dealt`.
       */
      water: { reach: 0.45, drowned: 0.85, missBase: 1.2, missLoad: 4, drain: 0.12, drainFuel: 0.03, drainAir: 0.012, dealt: [0.72, 1] as [number, number] },
    },
    /**
     * Cooling (sim/systems.ts): one lump of iron and water, heated by the engine's work and
     * cooled by the radiator. Every kind's radiator is sized for her own engine (change set
     * 254, `coolingOf`): the numbers marked "per Ranger" are for an engine of `design.refKw`
     * and scale with her rated power.
     *   capacity    heat to warm engine and coolant one degree (J/K, per Ranger). `speedUp`:
     *               the whole thing runs this many times faster than life (a real one takes
     *               twenty minutes to warm; the slice is twenty minutes long).
     *   shaftToCoolant  heat into the coolant per watt at the flywheel; `frictionToCoolant`
     *               per watt her own friction takes (the pistons' and bearings' heat goes into
     *               the water; the fan's and the dynamo's does not); `idleHeat` W more at idle
     *               revs (per Ranger), rising with the revs.
     *   design      THE RADIATOR'S SIZE (change set 260; owner, 25 Nov 2026: "a brand new one
     *               ... should be able to take quite a lot of punishment"). A maker sizes it so
     *               her full power at her rated revs, standing (fan only), holds the coolant at
     *               `temp` on a hot day of `ambient` deg C. Ours are days of `cooling.ambient`,
     *               so a sound truck flat out sits at her thermostat. Until then every kind but
     *               the tank had one radiator, good for about 90 kW: the Drover makes 215 and
     *               boiled on a long climb unladen.
     *   air         the air through her core: her fan's, as her revs over her rated, and the
     *               road's, `ramFull` m/s giving as much as her fan at rated revs; together
     *               (as root sum of squares); she sheds (that ^ `power`) of her rated shedding.
     *   labour      LABOURING: full fuel at low revs puts more of the fire's heat into her
     *               walls (each fire sits longer against them): the heat from her work times
     *               (rated revs / revs) ^ `power`, at most `most`. With her fan and pump slow
     *               too, a truck lugging a heavy tow at the bottom of her revs runs hot, sound
     *               or not; change down and keep her revs up, and she cools.
     *   worn        a worn engine (compression lost, gas past her rings) puts this much more
     *               of her heat into the water at full wear; the general wear of an old engine
     *               counts `wornShare` of that.
     *   oilShare    her oil carries some of the heat to her sump: an empty sump puts this much
     *               more into the water (in proportion as she is short of full).
     *   oldOilFriction  oil (or its filter) worn out thickens to sludge: her friction is up by
     *               this at the end of its life.
     *   clogged     a radiator worn to the end (scale in the tubes, the fins full of muck)
     *               sheds this much less; a new or restored one is clean.
     *   stoppedUa   what she sheds per degree with the engine stopped (W/K, per Ranger). The
     *               thermostat opens from the first of `thermostat` to the second (deg C).
     *   levelPower  a radiator part full sheds (level ^ this) of that: low coolant leaves
     *               the top of the core dry.
     *   boilAt      above this she boils coolant away (`boilOff` of the full charge per
     *               second per 10 degrees over).
     *   derate      she loses power from the first of these to the second (deg C), down to
     *               `derateTo` of it; at `seizeAt` she nips up and stops, and won't fire
     *               again until she is below `restartBelow`.
     *   start       the coolant she starts the game with (always low: the spec).
     */
    cooling: {
      ambient: 12,
      capacity: 380000,
      speedUp: 4,
      shaftToCoolant: 0.77,
      frictionToCoolant: 0.33,
      idleHeat: 2500,
      design: { ambient: 30, temp: 100, refKw: 110 },
      air: { ramFull: 14, power: 0.7 },
      labour: { power: 0.6, most: 2 },
      worn: 0.35,
      wornShare: 0.15,
      oilShare: 0.15,
      oldOilFriction: 0.25,
      clogged: 0.22,
      stoppedUa: 60,
      thermostat: [78, 88] as [number, number],
      levelPower: 1.5,
      boilAt: 106,
      boilOff: 0.004,
      derate: [108, 122] as [number, number],
      derateTo: 0.4,
      seizeAt: 122,
      restartBelow: 100,
      start: 0.45,
      /**
       * A LEAKING RADIATOR (run 2, P2; the radiator's fault `leak`, 0..1): coolant lost a second
       * at leak 1: `cold` standing, `hot` running with the system hot and under pressure (from
       * the thermostat opening, `thermostat[0]`, to the boil). It drips from under her nose.
       * Dealt: somewhere in `dealt`.
       */
      leak: { cold: 0.0005, hot: 0.0025, dealt: [0.5, 1] as [number, number] },
    },
    /**
     * Oil (sim/systems.ts). Pressure follows the revs (`barAtIdle` at idle) up to the relief
     * valve (`reliefBar`), takes `buildTime` s to come up after a start, thins when she is hot
     * (down by `hotThin` at 120 deg C), and falls away as the sump empties below `lowLevel`.
     */
    oil: {
      reliefBar: 4.5, barAtIdle: 2.2, buildTime: 1.8, hotThin: 0.3, lowLevel: 0.3, start: 0.55,
      /**
       * OIL STARVATION (change set 241; owner, 24 Nov 2026: "if you let all the oil out of the
       * engine, or an oil leak, the engine should heat up and seize eventually"). With her oil
       * pressure under `starveBelow` of her idle pressure (running: a drained sump, a dry pump, a
       * worn-out sludge), her metal runs on metal: how starved she is, 0 to 1, is how far under.
       * Starved, she heats `starveHeat` W more, at idle, than she should (the cooling can't keep up);
       * and her bearings scuff (the engine part's `scuff`, 0..1, kept on the part: a new engine
       * has none) at `scuffRate` a second at idle, faster as she revs: scuffed she drags `scuffFriction`
       * times her own friction more. Fully scuffed she seizes solid (the part's `seized` fault, as the
       * wrecks' seized engines: not mended by cooling, only by an engine). At full starvation and
       * idle that is about a minute and a half.
       */
      starveBelow: 0.35, starveHeat: 70000, scuffRate: 0.011, scuffFriction: 1.5,
      /**
       * AN OIL LEAK (the engine's fault `leak`, 0..1: a sump plug whose washer has failed): oil
       * level lost a second at leak 1, standing (`standing`) or running (`running`, at idle revs:
       * the pump pushes it out, more as she revs). A full sump is gone in about four minutes of
       * running at leak 1. The plug out and back in (with its washer) puts it right.
       */
      leak: { standing: 0.0003, running: 0.004 },
    },
    /**
     * The automatic clutch (the slice has no clutch pedal). It can carry `capacity` N m when
     * fully in. Pulling away, it takes up over `takeUpTime` s and eases off if the revs sag
     * toward `biteRpm` below idle + `biteBand`, so she doesn't stall moving off. Once it has
     * locked it stays locked while there is any accelerator: lug her up a hill or into mud in
     * too high a gear and the engine stalls, as it should. Foot off, it lets go when the
     * revs fall to idle + `releaseAboveIdle` (so she rolls to a stop without stalling), and
     * above that it stays in, for engine braking; more than `brakeOut` of foot brake lets it go
     * at once (in the low gears the flywheel, through the gearing, outweighs the truck). With the engine stopped it is in: left in
     * gear she is held on compression, and she can be bump-started.
     */
    clutch: { capacity: 1000, takeUpTime: 0.8, biteRpm: 420, biteBand: 260, releaseAboveIdle: 130, throttleOn: 0.05, brakeOut: 0.25 },
    /**
     * The gearbox (each kind her own): `gears` is R, N, then her forward gears (4, 5 or 6: the
     * gate grows a plane for each pair), a two-speed transfer box (`lowRange` multiplies the
     * ratio), and the axles' own reduction (`axle`: the differential times the hub reduction).
     * The gears' own losses are counted in the engine's friction.
     *
     * Set for realism (the owner, 16 Nov 2026, docs/GEARING_PLAN.md: the trucks crawled up the
     * estate's climbs stuck in third, the gaps between four gears too wide and the tops too low;
     * "go for realism"): each kind's top in top gear at her governed revs is her real
     * counterpart's; her first gear pulls as before; her forward gears are evenly stepped
     * between (each ratio the same multiple of the next); and her low range is set so first in
     * low is still a walking-pace crawl.
     *
     * The Ranger (a 1960s army 4x4): five forward gears, a step of 1.6 between each, 70 km/h
     * flat out in fifth; first in low range about 3.5 km/h at full revs, with more pull at the
     * tyres than her own weight (so in mud it is grip that runs out, never torque). (Until Nov
     * 2026 four gears, 6.0 / 3.1 / 2.1 / 1.0 on an axle of 9.6: 65 km/h in fourth.)
     */
    gearbox: { gears: [-6.6, 0, 6.49, 4.07, 2.55, 1.6, 1.0], lowRange: 3.08, axle: 8.87 },
    /**
     * What her differential lock locks (sim/vehicle.ts): always the rear axle (both rear axles
     * on a six-wheeler); with `front`, the front axle's too, from the same lever. Locked in front
     * she steers heavily and pushes straight on in a turn (both front wheels must turn together),
     * so it is for getting through, not for driving about. (Owner, 21 Nov 2026: the Scout locks
     * front and back, "because they need to be able to get places".)
     */
    /**
     * A two-hinged bonnet (owner, 21 Nov 2026): each side panel lifts on its hinge at the shoulder,
     * and then, clicked again, that half of the top folds up with it about the centre hinge, by
     * `bonnetFoldAngle` rad, so the engine lies open from above (the injectors, the top of the
     * block); clicked again, it folds down and shuts. False on a kind whose bonnet is not so made.
     */
    bonnetFold: true,
    bonnetFoldAngle: 1.75,
    diffLock: { front: false },
    /**
     * Brakes: the foot brake's torque at full pedal on each front / rear wheel (N m), about
     * 0.6 g on firm ground; the handbrake on each rear wheel. `seized`: what a brake that has
     * rusted on holds a wheel with (a wreck's: sim/decay.ts); it wears free over `freeAfter` m
     * of the wheel being dragged round.
     *
     * A HANDBRAKE THAT DOES NOT HOLD (change set 229; the fault `slackHandbrake`, sim/faults.ts): its
     * shoes worn and its cable stretched, the lever comes right up and holds only (1 - slack) of
     * `hand`, the slack dealt between `slack`. Each turn of the spanner on its adjuster (under her,
     * at the drum behind her transfer box) takes up `adjust` of it.
     */
    // `bite` (change set 285, a car's handbrake pulled part way: controls/CarHandbrake.ts): the share of
    // its travel where its shoes first touch, and where it is fully on (the first click or so does
    // nothing, as a car's; four or five of seven hold her). A truck's lever is only off or right up.
    brakes: { front: 7350, rear: 5100, hand: 9050, seized: 3400, freeAfter: 14, slack: [0.85, 1] as [number, number], adjust: 0.25, bite: [0.2, 0.7] as [number, number] },

    /**
     * Tyres (sim/vehicle.ts). `mu`: grip on hard ground (bar-tread tyres on gravel); the
     * ground's softness takes it down (mud, below). Drive and braking force build up to the
     * grip limit over `slipPeak` of slip (wheel speed against ground speed), cornering force
     * over `anglePeak` (the tangent of the slip angle); below `lowSpeed` m/s both are worked
     * out as if she were doing `lowSpeed`, which keeps the sums steady at a crawl. A wheel
     * spinning or locked keeps at least `minSide` of its grip for holding her sideways.
     * `bristle*`: at a standstill the tread grips like a stiff brush (`bristleStiffness` N/m per
     * unit of load on the wheel in units of her quarter weight), so she holds on a slope with
     * the brakes on instead of creeping; it lets go over `bristleRelax` m of rolling.
     * `rolling`: rolling resistance on hard ground, as a fraction of the wheel's load.
       * A tyre down on pressure (`WheelState.pressure`, 1 at road pressure .. 0 flat) sits
     * `flatDrop` m lower when flat. Let down, it spreads: its footprint is longer by
     * `footprint` x (1 - pressure), so it presses the ground less (sinks and digs less) and its
     * grip suffers less on soft ground; that is why the big trucks let their tyres down for mud
     * (`ctis`). It costs on hard going: it rolls 1 + `flatDrag` x (1 - pressure)^2 times as hard
     * (the flexing sidewall). Below `rim` it is down on its rim: grip lost, by `flatGripLoss`
     * when quite flat.
     */
    tyre: { mu: 0.8, slipPeak: 0.12, anglePeak: 0.14, lowSpeed: 1.0, minSide: 0.3, bristleStiffness: 700000, bristleRelax: 0.06, rolling: 0.015, flatDrop: 0.15, flatGripLoss: 0.4, flatDrag: 6, footprint: 1.1, rim: 0.2 },
    /**
     * THE RUNNING GEAR'S FAULTS AND THE WHEEL CHANGE (run 2, P5; sim/faults.ts, sim/vehicle.ts).
     *   perishedLeak  a perished tyre (its wheel's fault `perished`, 0..1) loses this much of its
     *                 pressure a second at 1: the foot pump puts it back, for a while.
     *   A tyre gone (`noTyre`) or a wheel broken (`broken`): it will not hold air at all, and wants
     *   the spare.
     *   drum          a wheel off: her corner comes down on its brake drum, this much of her wheel's
     *                 radius, which skids rather than rolls (`drumGrip`).
     *   jam           a jammed gear selector (the gearbox's fault `jammed`): each try at the gear lever
     *                 frees it this much, with penetrating oil on the selector (`oiled`), or without (`dry`).
     *   jack          the jack under an axle end: pumped up `lift` m a second, let down `lower` m a
     *                 second, from `under` m below the axle (as it is set there: 0 is just touching
     *                 it with her on her wheels) to `most` m above; it holds her corner as stiffly as `stiffness` x her
     *                 weight per metre, damped `damping` x her mass per second.
     *   dealt         how bad the faults are dealt.
     */
    running: {
      perishedLeak: 0.006,
      drum: 0.42,
      drumGrip: 0.5,
      jam: { oiled: 0.22, dry: 0.02 },
      /**
       * (docs/JACK_PLAN.md: VR pumping, the hands' side only.) `perMetre`: seconds of `lift` a metre of the
       * handle's down stroke is worth (0.6: a 30 cm stroke lifts her about 1.5 cm, as a bottle jack's);
       * `pullOut`: how far (m) the gripped handle is drawn out sideways to take the jack away.
       */
      jack: { lift: 0.08, lower: 0.12, most: 0.32, under: 0.2, stiffness: 120, damping: 12, foot: 0.06, perMetre: 0.6, pullOut: 0.3 },
      dealt: { perished: [0.6, 1] as [number, number] },
    },

    /**
     * Mud. Each wheel reads the ground's softness (0 hard, 1 bog) under it.
     *  - Grip falls from `tyre.mu` by `muLoss` x softness, and builds over more slip
     *    (`slipPeakSoft`, `anglePeakSoft` at softness 1): you need wheelspin to get any drive.
     *  - Sinkage: a wheel standing on soft ground sinks `staticSink` x softness m (under her
     *    normal load). Spinning digs it in, `digRate` m per metre of slip, to at most
     *    `maxSink` x softness; ground harder than `digFrom` doesn't dig. Rolling on to fresh
     *    ground it comes back up over `recoverLength` m of travel.
     *  - Resistance: the mud in front of a sunk wheel pushes back on the truck with
     *    (`dragSoft` x softness + `dragSink` x sinkage / `maxSink`) of the wheel's load, more
     *    as she goes faster (x 1 + speed x `dragSpeed`), and half as much against sliding
     *    sideways (the rut's walls). Turning a wheel in it takes torque too (`churnSoft`,
     *    `churnSink`, the same way), which loads the engine.
     * The numbers are set so that a 7-tonne truck gets through softness 0.6 in four-wheel
     * drive but not in rear-wheel drive, and beds down in softness 1 whatever she does.
     */
    mud: {
      muLoss: 0.52,
      slipPeakSoft: 0.45,
      anglePeakSoft: 0.35,
      staticSink: 0.15,
      maxSink: 0.42,
      digRate: 0.03,
      digFrom: 0.15,
      recoverLength: 1.6,
      dragSoft: 0.1,
      dragSink: 0.45,
      dragSpeed: 0.15,
      churnSoft: 0.1,
      churnSink: 0.15,
      /**
       * TURF (owner, 17 Nov 2026: driving over grass "wasn't leaving any damage or tracks ...
       * especially if you're doing wheel spins"). On grass (not a track's gravel, tarmac or
       * earth) the ground is marked even where it is too firm to dig: a rolling tyre flattens a
       * track `press` m deep into it (for the ground's memory and the look; she rides as before),
       * and a tyre spinning or dragged tears the turf up, down to `tear` m, at `rate` m a second
       * for each unit of slip. On ground soft enough to dig, the mud's own digging goes deeper.
       *
       * THE SOIL UNDER THE TURF (owner, 23 Nov 2026: trucks "should be able to dig in wherever
       * they are in the maps on the grass ... if you keep going, you ground out on your axles,
       * and then you're really stuck"). A tyre SPINNING on grass (its tread going round faster
       * than the ground goes by under it: a locked skid slides and only tears the turf) throws
       * the soil out from under itself, wherever it is: `soil.rate` metres deeper for each metre
       * of tread spun past the ground, from `rate[0]` on bone-dry firm grass (softness 0) to
       * `rate[1]` on grass of softness `wet` and over (the weather's wetness counts: rain makes
       * it dig faster). Spin slower than `spinFrom` m/s (a tyre taking up the drive, or creeping
       * at idle) digs nothing. Softer than `mud[0]` the ground is mud rather than wet grass, and the
       * mud's own sinking and digging (above, tuned on the proving ground's lanes and the estates'
       * bogs) take over: this digging fades out by `mud[1]`. Tread going faster than `spinMost` m/s past the ground digs no faster
       * (it only throws slurry). It goes down to `deep` of her wheel's radius likewise (less for a
       * tyre let down, by its spread): down to her hubs, past where her axles' ends come down on
       * the ground beside the hole (`body.axleEnd`): keep spinning and she grounds out, her weight
       * comes off her wheels, and she wants the shovel, planks, the winch or another truck.
       * Rolling, the tread hardly gets ahead of the ground (a few per cent), so it digs nothing
       * worth having and she climbs out of the little it does as she rolls on (`recoverLength`).
       * A wheel down in such a hole (deeper than the rut ahead of it and than the turf and mud
       * alone would sink it) has its wall to climb to get out: held back by its load times the
       * step's geometry, sqrt(h(2R - h)) / (R - h) for a hole h deep, times `wall` (soil gives
       * and crumbles), at most `wallMost` times its load. That is what keeps her in: it is free
       * to roll on the level, and costs nothing for a wheel that has not dug.
       * Tracked vehicles are left out (their own scrubbing, `track.tear`).
       */
      turf: { press: 0.012, tear: 0.07, rate: 0.012, soil: { rate: [0.006, 0.022] as [number, number], spinFrom: 0.15, spinMost: 3, wet: 0.5, mud: [0.5, 0.65] as [number, number], deep: [0.88, 1] as [number, number], wall: 0.5, wallMost: 2.5 } },
    },

    /**
     * The chassis touching the ground (a roll-over, or grounding out): points on her body
     * (design frame) pushed out of the ground by a stiff spring, with friction `mu`.
     */
    body: {
      /**
       * Her outline to other solid things. `rub`: the points round her at bumper height that
       * posts and trees stop (five across each end at `ends` z, out to `half`; five along
       * each side at `sides` x, out to `length` either way from `mid`; all at height `y`). `posts`: what
       * she is to another truck and to someone on foot: upright posts down her middle at
       * these z, each `postRadius` m.
       */
      rub: { ends: [-3.3, 3.35], half: 1.1, sides: 1.15, length: 2.2, mid: 0, y: 0.85 },
      posts: [-2.3, 0.2, 2.6],
      postRadius: 1.25,
      /**
       * What keeps someone on foot out of her: posts of `footRadius` down her middle at the z
       * in `footVR` (her cab and bed only, so you can step in beside the engine). On desktop
       * the engine itself is solid too (`footEngine`: narrow posts along it, `r` m each), and
       * nothing else of her front: not the wheels, the wings or the bumper, so you can walk in
       * past a front wheel and stand at the engine (owner, 15 Nov 2026).
       */
      footVR: [0.25, 1.4, 2.55],
      footEngine: { z: [-2.55, -2.05, -1.6], r: 0.42 },
      footRadius: 1.0,
      points: [
        [-1.1, 0.75, -3.3],
        [1.1, 0.75, -3.3],
        [-1.15, 0.9, 3.35],
        [1.15, 0.9, 3.35],
        [-1.05, 2.65, -1.3],
        [1.05, 2.65, -1.3],
        [-1.05, 2.65, 0.1],
        [1.05, 2.65, 0.1],
        [-1.15, 1.85, 3.35],
        [1.15, 1.85, 3.35],
        [-1.0, 1.75, -3.0],
        [1.0, 1.75, -3.0],        // The axles' differential housings: what catches on the ridge between deep ruts.
        [0, 0.38, -1.95],
        [0, 0.38, 1.95],
      ],
      stiffness: 500000,
      damping: 50000,
      mu: 0.5,
      /**
       * Her body's grip on the ground where it touches (rolled over, or grounded): each touching
       * point takes hold where it lands and is held there by a spring of `grip` N/m for each kg of
       * her, up to `mu` of its load; beyond that it slides (as a tyre's bristles do). Before (to 21
       * Nov 2026) it was only a drag of 20000 N per m/s a point, under which a 7 t truck on her side
       * slid at a steady 9 kN pull, a tenth of what holds her (found with the hand winch).
       */
      grip: 150,
      /**
       * HER AXLES' ENDS (owner, 23 Nov 2026: dig in and "you ground out on your axles"): upright,
       * a point on each axle `inboard` m in from the tyre's inner face and `tube` m below the
       * hub's middle (the bottom of the axle casing), riding with the wheel. It touches the
       * ground (as her other body points do: pushed up, gripping) only when that wheel has sunk
       * far into its own hole: about her wheel's radius less `tube` and the mud pushed up beside
       * the rut. Then the axle carries her weight, not the wheel, and the wheel spins free.
       */
      axleEnd: { inboard: 0.35, tube: 0.08 } as { inboard: number; tube: number } | null,
    },
    /** Air drag: force = `drag` x speed squared (N per (m/s)2). */
    /**
     * IN WATER (W2; sim/vehicle.ts). Her body as a box between her bumpers' ends, `half` her
     * rub width across, from `bottom` to `top` m above the ground she stands on, sampled at 18
     * points. Wholly under water it buoys her up by `float` of her weight (tyres, tanks, the
     * cab's air: a truck that is not built to float still loses half her grip in deep water);
     * the water drags on whatever of it is under (`drag`: N per (m/s)^2 for the whole box
     * under, against the current, so a current pushes her downstream). Driven through water,
     * she pushes a bow wave `bow` x (her speed through it, m/s)^2 high up her front: what
     * reaches her engine's air intake (works.ts `engine.intake`) drowns the engine
     * (`engine.drown`). Wade slowly. `bowDepth`: the bow wave is never higher than this many times the water's depth (change set 244: a Scout drowned in an 11 cm ford at speed).
     */
    water: { float: 0.45, bottom: 0.45, top: 1.95, drag: 2600, bow: 0.04, bowDepth: 1 },
    drag: 3.2,

    /**
     * The front winch, driven from the engine. The cable (`maxCable` m of it) runs out through
     * the `fairlead` in the bumper; the hook hangs at `hookRest` when it is home. With the
     * engine running the lever winds in at `speed` m/s at `speedRpm` revs (faster with more
     * revs) or pays out. The cable pulls with at most `pull` N: past that the winch's safety
     * clutch slips and the cable creeps back out. `stiffness`, `damping`: the cable's
     * stretch. The hook goes on an anchor within `hookReach` m of it; carried further than
     * the cable reaches, it is pulled from your hand. Winding takes engine power
     * (`efficiency`), so she labours on a hard pull.
     */
    /**
     * Where another truck's winch hook can go on her (design frame): the tow hooks at her
     * front and rear, a chassis rail each side, and the cab roof's edge each side. A pull on
     * the low ones tows her; a pull on a side or roof point of a truck lying over is what
     * rights her (the higher the point above the ground she lies on, the less pull it takes).
     * The front ones are her TOWING EYES under the bumper, right (`front`) and left (`frontLeft`), not her winch's fairlead
     * (owner, 21 Nov 2026: a rescuing truck's hook went on the casualty's winch, by her own
     * hook, and was then hard to take back: "make those towing eyes or strong points on the
     * chassis winchable points and not the winch itself"). Every kind with a winch at her
     * front does the same. Any of these takes the hook: to tow her, pull her out, or right her.
     * (The rear one stays in the middle: a trailer's drawbar couples there.)
     */
    towPoints: {
      front: [0.84, 0.8, -3.44],
      frontLeft: [-0.84, 0.8, -3.44],
      rear: [0, 1.0, 3.42],
      left: [-1.14, 1.15, 0.6],
      right: [1.14, 1.15, 0.6],
      roofLeft: [-1.08, 2.62, -0.6],
      roofRight: [1.08, 2.62, -0.6],
    },
    winch: {
      fairlead: [0, 1.0, -3.3],
      hookRest: [0, 1.0, -3.45],
      maxCable: 45,
      minCable: 0.8,
      speed: 0.22,
      speedRpm: 1000,
      pull: 80000,
      stiffness: 500000,
      damping: 60000,
      hookReach: 0.9,
      efficiency: 0.6,
    },

    /**
     * The driver's eye (design frame): over the left-hand seat. Climbing in puts your head
     * there, facing forward (VR: wherever your head really is when you press the button).
     */
    driverEye: [-0.5, 2.33, -0.42],
    /** Where her exhaust ends (design frame): the smoke comes from here. */
    exhaust: [1.16, 3.03, -1.44],
    /**
     * The RAIN CAP on her vertical stack (view/stackCap.ts; owner, 23 Nov 2026): a steel flap
     * `size` m (width, thickness, length; drawn as a round flap `width` across, change set 280) hinged on the back edge of the pipe's mouth (`hinge`,
     * design frame), lifted by her exhaust. `pipe`: the stack's bore radius (m); `litres`: her
     * engine's swept volume, breathed every two turns; `hot`: how much the gas has swollen leaving
     * her at no fuel and at full; `rho`: hot exhaust's density (kg/m3); `plate`: the flap's weight
     * per area (kg/m2: 1.5 mm steel); `pulse`: how much of the flow comes in each cylinder's puff
     * (the rest steady); `most`: the widest it opens (rad, about 80 degrees); `damp` (1/s): the air
     * and the hinge; `bounce`: what is left of its speed when it drops back onto the pipe. Null:
     * no capped vertical stack (a tailpipe under her, or a plain stack).
     */
    stackCap: { hinge: [1.16, 3.016, -1.385], size: [0.11, 0.008, 0.11], pipe: 0.042, litres: 5.8, hot: [1.8, 3.0], rho: 0.6, plate: 12, pulse: 0.7, most: 1.4, damp: 6, bounce: 0.3 } as null | { hinge: number[]; size: number[]; pipe: number; litres: number; hot: number[]; rho: number; plate: number; pulse: number; most: number; damp: number; bounce: number },
    /**
     * HER SNORKEL (an add-on: no truck has one as she comes; the shop's board sells one made for
     * each kind; sim/parts.ts `addon`, tests/snorkel.test.ts). A pipe that takes her engine's air
     * from high up: fitted, water (and her bow wave) drowns her engine only when it reaches the
     * snorkel's `head`, not her own intake under the bonnet (works.ts `engine.intake`). Drawn
     * (view/truck/snorkel.ts) as a pipe `radius` m round through `pipe` (design frame, from
     * where it leaves her body up to its head); `cap`: a RAM head facing forward (a car's, up
     * her windscreen pillar to her roof) or a MUSHROOM pre-cleaner (a lorry's, a short riser
     * beside her bonnet, lifting her air above the wings). Held by clamp blocks at `clamps`
     * (each against her body, a strap to the pipe, one bolt in its outer face). `mass` kg;
     * `price` £ new at the board (sim/shop.ts `partPrice`; its own page, Snorkels).
     * The Ranger's stands at her left front corner, clear of her exhaust stack on her right.
     */
    snorkel: {
      pipe: [[-0.66, 1.5, -1.47], [-0.98, 1.5, -1.47], [-0.98, 2.22, -1.47]],
      head: [-0.98, 2.3, -1.47],
      cap: 'mushroom',
      radius: 0.055,
      clamps: [[-0.98, 1.43, -1.47], [-0.98, 2.0, -1.4]],
      mass: 9,
      price: 140,
    } as null | { pipe: number[][]; head: number[]; cap: 'mushroom' | 'ram'; radius: number; clamps: number[][]; mass: number; price: number },
    /**
     * HER WORK LIGHTS (owner, 24 Nov 2026: "light over the working deck in the back"): the big
     * trucks' lamps that light the deck or the ground behind the cab, switched by WORK on the
     * dash (works.ts `cab.work`; intent `workLights`; desktop key `workLights`). Each lamp: the
     * point on her body its bracket stands on (`mount`), the middle of the lamp (`at`) and the
     * point it is aimed at (`aim`), all in her design frame. The light they make together is
     * `CONFIG.workLights`'s. Null: none (the Ranger and the small kinds). `on`: the part of hers
     * (sim/parts.ts) they stand on, if one that comes off: they go with it, and are out while it is
     * off (change set 269).
     */
    workLights: null as null | { lamps: { mount: number[]; at: number[]; aim: number[]; on?: string }[]; on?: string },
    /** Her planks are carried lying flat side by side (on a roof rack), not on edge in a rack on her side. */
    kitFlat: false,
    /**
     * A cab that TIPS forward to get at the engine under it (a cab-over's; null: she has a
     * bonnet instead). It hinges across her at `hinge` (height and z, design frame) and tips
     * `deg` degrees, at `rate` degrees a second. Tipped, her engine is open as a bonnet with
     * both panels up is (it IS `TruckState.bonnet`, both sides at once), and nobody can
     * climb in; with anyone aboard it will not tip.
     */
    cabTilt: null as null | { hinge: number[]; deg: number; rate: number },
    /**
     * CENTRAL TYRE INFLATION (the big trucks; owner, 12 Nov 2026), worked by the AIR lever in
     * the cab (TruckState.ctis: -1 let air out, 0 hold, 1 pump up). Letting down runs at
     * `deflate` of full pressure a second, to no lower than `floor` (the system stops there:
     * the tyre stays on its bead). Pumping up takes air from the engine's compressor, so only
     * with the engine running: `inflate` a second at `ratedRpm`, less at lower revs. Null: none.
     * (What a tyre's pressure does to her is `tyre`'s `footprint`, `rim`, `flatDrag`.)
     */
    ctis: null as null | { inflate: number; deflate: number; floor: number; ratedRpm: number },
    /** Where you stand after getting out: beside the driver's door. */
    exit: [-2.1, 0, -0.6],
    /** The passenger's eye, and where they stand when they get out (design frame): the driver's, mirrored to her right side. */
    passengerEye: [0.5, 2.33, -0.42],
    exitPassenger: [2.1, 0, -0.6],
    /** Within this of the cab (m), A / X (VR) or E (desktop) climbs in. */
    boardReach: 3.2,
    /** Where you stand to climb in, by each door (design frame, on the ground): the driver's, the passenger's. */
    doors: { driver: [-1.4, 0, -0.6], passenger: [1.4, 0, -0.6] },
    /**
     * Riding (player/rideComfort.ts, after Workboat World's newer model): you are fixed in the
     * cab, and your body and neck steady your head a little. `body`: your head stays upright
     * against her rocking by at most about `leanDeg` degrees, and the seat and your spine
     * take up at most about `heaveM` m of her bounce, both through a spring-damper of time
     * constant `tau` s; a jump of more than `jumpM` m is her being moved, not her motion.
     * Bounce is measured from a reference following her height over `heaveReference` s.
     * `vrCoupling`, `desktopCoupling`: 0 is that; 1 is rigid to the cab (nothing steadied).
     * Bigger `leanDeg` / `heaveM`: a steadier view but the cab moves more round you; smaller:
     * you move more with the cab. Your hands stay on her, so the controls don't move under
     * them. On the desktop the view goes rigid over `desktopRigidTime` s while the pointer is
     * on a control (so it holds still under it).
     */
    ride: { vrCoupling: 0, desktopCoupling: 0, body: { leanDeg: 3, heaveM: 0.03, tau: 0.12, jumpM: 1 }, heaveReference: 4, desktopRigidTime: 0.4 },
    /**
     * Cab shake (view/truckView.ts): what is drawn rocks about her length with each firing
     * stroke, by `idle` rad running light, plus `load` at full fuel and `miss` when cylinders
     * are missing (the cold start, air in the fuel); it dies away toward `fadeRpm`. `crank`:
     * on the starter. The view itself is never shaken.
     */
    shake: { idle: 0.0016, load: 0.0018, miss: 0.006, crank: 0.003, fadeRpm: 1500 },
    /** Haptics while driving: the wheel buzzes with engine load and wheelspin (0..1 strengths). */
    haptics: { idle: 0.04, load: 0.25, slip: 0.5 },
  },

  /**
   * THE SOFT BODY'S SETTINGS (sim/softBody.ts; change sets 170 and 177), tuned on the Lochaber
   * Scout and laid under every kind's own `soft` (`truck.soft`, `vehicles.<id>.soft`: null for a
   * kind with none, the tank; otherwise only what differs: her grid's `spacing`, her `strength`).
   *
   * What is modelled. Her chassis is the rigid body it always was (wheels, driveline, winch,
   * water). Her SHELL is a lattice of nodes every `spacing` m over her outline's top, sides, ends
   * and the steps between, each a point mass (her shell is `share` of her mass), held to its HOME
   * on the chassis by a spring and damper (`edge` where two faces meet, pillars and folds, stiff;
   * `panel` in a panel's middle, soft) and to its neighbours within `reach` spacings by BEAMS
   * (XPBD compliance `beam.compliance` m/N: the sheet; much stiffer than ~1e-5 and two passes no
   * longer settle them). The ground, trees and rocks push the nodes out as a stiff one-sided
   * spring and damper (`ground`, felt from `skin` m off, reckoned on no more than `deepest` m),
   * solved with each node's home spring; friction `friction` of the push, before the sheet pulls
   * and again on what it drags; a node resting (slower than `stickSpeed` m/s) held to its spot.
   * Soft ground gives way (its spring less by `give` of its softness). Another truck or a gate
   * (rough posts down her middle) meets her shell only closing faster than `othersSpeed` m/s.
   * PLASTIC: a home spring stretched past its yield (`yield` along her surface's normal there,
   * `shear` times that along her surface: sheet bends far more easily than it shears; both times
   * her `strength`) pulls no harder: its home moves (bent for good); a beam strained past
   * `beam.stretch` / `squash` takes its new length; no home goes more than `room` m from where it
   * was made. Her chassis points her shell covers are drawn in by `room`, the hard stop behind it.
   *
   * SCALED by her nodes' mass: every per-node number (springs, dampers, the ground's spring, the
   * beams' compliance the other way, `crunch`) is for a node of `refNode` kg, the Scout's; a node
   * on a 20 t lorry behaves as a Scout's does, only heavier, so her shell carries her and crumples
   * about as far from the same fall, and her step is as steady. Lengths are not scaled.
   *
   * Fixed steps (her own 4 a tick), `iterations` passes of the beams. SLEEP: in `patch` m cubes,
   * stepped only within `margin` m of something solid (or next to one that is), asleep after
   * `sleepTicks` ticks quiet (slower than `sleepSpeed` on her); all asleep, looked over once a tick.
   * Stepped at all only with a player within `wakeNear` m of her or aboard her: otherwise she
   * stands on her chassis's points at full size, her shell frozen as bent. Nothing bends in her
   * first `settle` s (a node made in the ground is let off as deep as it began).
   * Her bent shape is `TruckState.soft`, made at most every `publish` s while she is bent; nodes
   * moved less than `least` m left out. A crunch is heard at most every `crunchGap` s, once the
   * bending since the last passes `crunch` J. The hammer beats a bend out by up to `beat.rate`
   * m/s within `beat.reach` m.
   */
  softBody: {
    spacing: 0.14,
    reach: 1.8,
    patch: 0.5,
    share: 0.1625,
    refNode: 0.333,
    edge: { k: 120000, yield: 0.05, damp: 2000 },
    panel: { k: 10000, yield: 0.03, damp: 160 },
    shear: 4,
    strength: 1,
    beam: { compliance: 3e-5, stretch: 0.012, squash: 0.004 },
    ground: { k: 2000000, damp: 3000, skin: 0.002, deepest: 0.05 },
    room: 0.22,
    iterations: 2,
    friction: 0.5,
    stickSpeed: 0.1,
    othersSpeed: 1.5,
    give: 0.6,
    margin: 0.12,
    sleepTicks: 30,
    sleepSpeed: 0.04,
    publish: 0.25,
    least: 0.003,
    crunch: 10,
    crunchGap: 0.12,
    settle: 1,
    wakeNear: 80,
    treeHeight: 2.2,
    beat: { reach: 0.16, rate: 0.12 },
  },
  /**
   * DYNAMIC DAMAGE (sim/damage.ts, docs/DAMAGE_PLAN.md; owner, 21 Nov 2026: "I just rolled down a
   * huge hill and want to see crumpled body panels"; "somewhat forgiving dents").
   *
   * Each kind has a DAMAGE SKIN: her outline as stations along her (`skins.<kind>`: z, top,
   * half-width, bottom, m, design frame; between stations straight lines), measured from her
   * drawing. Points are spread over it every `spacing` m: along her top edges, her top, her sides
   * and her two ends, each with the way out of her there. They only FIND where she is hit; her
   * own 14 contact points (truck.body.points) still carry her, so her handling is unchanged.
   *
   * A HIT is a skin point going into the ground, or into a tree or a rock below `treeHeight` m,
   * closing on it faster than `threshold` m/s (about a 0.8 m drop: forgiving, so kerbs, ruts
   * and a bounce over a crest leave nothing). The energy the panel there takes is
   *   E = ½ · mass · share · (v² − threshold²) · (1 − soft · ground softness)
   * (`share` of her weight behind that corner, split between the places hit at once; soft
   * ground gives way and takes some), and the dent is E / (`crush` × her mass in tonnes) m deep
   * (J per m of dent for each tonne she weighs: a heavy lorry's panels are heavier steel, so a
   * fall dents each kind about alike), at most `deepest`, and
   * `radius` (m, smallest and largest) across, wider the deeper. Nothing under `least` m deep.
   * Hits within `merge` m of a dent she has deepen it (by `deepen` of the new one's depth) rather
   * than add another; she keeps at most `most` dents (the next merges into the nearest).
   * `perTick`: the most new places one tick may dent (her worst). A kind with no skin (the tank:
   * armour) takes no dents.
   */
  damage: {
    threshold: 4.0,
    share: 0.5,
    soft: 0.6,
    crush: 20000,
    least: 0.012,
    deepest: 0.16,
    radius: [0.22, 0.6] as [number, number],
    merge: 0.3,
    deepen: 0.6,
    most: 40,
    perTick: 3,
    spacing: 0.35,
    treeHeight: 2.2,
    skins: {
      ranger: [[-3.4, 1.0, 1.15, 0.75], [-3.0, 1.85, 1.2, 0.85], [-1.45, 1.9, 1.2, 0.85], [-1.37, 2.65, 1.1, 1.1], [0.14, 2.65, 1.1, 1.1], [0.27, 2.4, 1.2, 1.4], [3.35, 2.4, 1.2, 0.9]],
      surveyor: [[-3.4, 1.0, 1.15, 0.75], [-3.0, 1.85, 1.2, 0.85], [-1.45, 1.9, 1.2, 0.85], [-1.37, 2.65, 1.1, 1.1], [0.14, 2.65, 1.1, 1.1], [0.36, 2.3, 1.17, 1.1], [1.55, 2.3, 1.17, 1.1], [1.6, 1.5, 1.17, 1.1], [4.05, 1.5, 1.17, 0.9]],
      carrier: [[-3.4, 1.0, 1.15, 0.75], [-3.0, 1.85, 1.2, 0.85], [-1.45, 1.9, 1.2, 0.85], [-1.37, 2.65, 1.1, 1.1], [0.14, 2.65, 1.1, 1.1], [0.32, 1.3, 1.2, 1.0], [7.3, 1.3, 1.2, 0.7]],
      drover: [[-3.45, 3.0, 1.25, 0.85], [-3.2, 3.3, 1.27, 1.0], [-1.5, 3.3, 1.27, 1.0], [-1.4, 1.55, 1.25, 1.3], [0.0, 1.55, 1.25, 1.3], [0.05, 2.15, 1.25, 1.3], [2.35, 2.15, 1.25, 1.3], [2.45, 1.55, 1.25, 1.3], [4.85, 1.55, 1.25, 0.9]],
      scout: [[-1.9, 0.95, 0.84, 0.55], [-1.72, 1.12, 0.84, 0.6], [-0.55, 1.19, 0.84, 0.6], [-0.45, 1.9, 0.8, 0.6], [1.8, 1.95, 0.8, 0.6], [1.85, 1.2, 0.8, 0.5]],
      wayfarer: [[-2.13, 0.9, 0.92, 0.5], [-2.05, 1.14, 0.9, 0.62], [-0.55, 1.14, 0.9, 0.62], [-0.3, 1.82, 0.9, 0.62], [2.62, 1.82, 0.9, 0.62], [2.68, 1.2, 0.9, 0.5]],
      colossus: [[-3.9, 1.1, 1.4, 0.85], [-3.7, 2.1, 1.4, 1.3], [-1.25, 2.1, 1.4, 1.3], [-1.2, 3.05, 1.25, 1.4], [0.8, 3.05, 1.25, 1.4], [1.0, 2.36, 1.42, 1.5], [4.1, 2.36, 1.42, 1.5], [4.2, 1.1, 0.6, 0.85]],
      sixty: [[-4.7, 1.85, 1.7, 0.95], [-4.5, 1.25, 1.7, 0.95], [4.9, 1.25, 1.7, 0.95]],
    } as Record<string, [number, number, number, number][]>,
    /**
     * How her view draws a dent (view/truck/wreckage.ts `knockDents`): `crumple` smaller hollows
     * and bulges scattered over it (a buckled panel, not a spoon's dint), each `sub` of its
     * radius across and `subDepth` of its depth, `bulge` of them pushed OUT; a dent wider than
     * `crushFrom` m has a flat floor over `crushFlat` of it (a roof or bonnet landed on square).
     * Where a dent reaches, her panels are cut into triangles no longer than a third of the
     * dent's width, between `edge` m (finest, coarsest), so it has points to press (her panels are
     * big flat faces with points only at their corners). `redraw`: at most so often (s) her shape
     * is pressed again while she is taking knocks. In
     * VR, seated in her, it waits until you get out: from the cab you cannot see her outside
     * (owner), and a tumble is no time to see a stutter.
     * A soft body's bend (sim/softBody.ts; `pressSoft`) cuts her faces finer only where it curves
     * across them: where a face's edge, bent, would sag more than `softTol` m off the straight
     * line between its ends, down to edges of `softEdge` m. Her bends are drawn a little each
     * frame, at most `budget` ms of it, never all at once (the stall the owner felt on the Quest).
     */
    look: { budget: 3, softTol: 0.01, softEdge: 0.07, edge: [0.05, 0.1] as [number, number], crumple: [3, 7] as [number, number], sub: [0.25, 0.45] as [number, number], subDepth: [0.3, 0.6] as [number, number], bulge: 0.3, crushFrom: 0.42, crushFlat: 0.45, redraw: 0.5 },
  },
  /**
   * Settling flush faces (view/settle.ts; owner, 21 Nov 2026, the z-fighting along her sides):
   * where two of a vehicle's parts have faces facing the same way on one plane (within
   * `plane` m) that overlap by `minOverlap` m² or more, the one with less area there is pulled
   * back into itself by `step` m (a step more under each bigger face that has itself gone
   * back); a part with less than `step / most` of depth behind the face is moved back whole.
   * Faces under `minArea` m² are ignored. Up to `passes` times over (a part moved on one plane
   * may meet another on the next).
   * 2 mm is far below what the eye sees and enough for the depth buffer out to about 40 m,
   * beyond which she is drawn as her one baked shape (CONFIG.net.bake).
   */
  settle: { step: 0.002, plane: 0.0015, minArea: 1e-6, minOverlap: 2e-6, most: 0.4, passes: 4 },
  /**
   * The truck's paintwork (view/pixelPaint.ts, Workboat World's pixel painting): small
   * images made in code and painted on her flat panels. `strength`: how strongly they show
   * (0 plain colours .. 1 full). `tileMetres`: how much surface one repeat of each 64-pixel
   * image covers (m): army paint at 1.6 m is 40 pixels a metre. `weathering`: how much of
   * the rust in them shows, 0 as new .. 1 abandoned for years. `rust` and `mud`: their colours.
   * Mud builds up on her as she churns through soft ground: the wheels at `wheelDirtRate`
   * per metre of wheelspin at softness 1 (and a tenth of that just rolling through it), the
   * body at `bodyDirtRate`. Water washes it off again (`splash.wash`, `splash.bodyWash`).
   *
   * WHERE THE MUD GOES (docs/EFFECTS_PLAN.md FX1). `mudLook`: `spatter`, thrown up round and
   * behind each wheel in spots (both tiers), or `line`, the old tide line from the ground up
   * (kept to compare: the menu's setting, `?mud=line`). `mudRich` (a tier setting, the PC's):
   * fine specks as well as blots, and clean streaks where water has run it down. Each wheel
   * throws mud onto her at `thrownRate` per metre of wheelspin at softness 1 (a tenth of that
   * rolling). Mud is thrown wet and dark and dries to `mudDry` in about `mudDryIn` s; rain keeps
   * it wet and washes `rainWash` of a full coat a second at its heaviest.
   */
  truckPaint: {
    strength: 1,
    tileMetres: { army: 1.6, chassis: 1.2, rust: 1.2, planks: 1, canvas: 0.32, chequer: 0.4, machinery: 1.2, rubber: 0.8, mat: 0.5, core: 0.4, crackle: 0.5, bare: 0.8 },
    weathering: 1,
    /** Moss, on a wreck's upward faces (sim/decay.ts: `mossFrom`). */
    moss: 0x4f6a2c,
    rust: 0x6a3d24,
    mud: 0x4a3a28,
    mudDry: 0x8f8068,
    wheelDirtRate: 0.05,
    bodyDirtRate: 0.012,
    mudLook: 'spatter' as 'line' | 'spatter',
    mudRich: false,
    thrownRate: 0.035,
    mudDryIn: 300,
    rainWash: 0.0015,
  },

  /**
   * Ruts (view/ruts.ts): a `size` x `size` texture covering `span` m square that follows the
   * truck. Each wheel on ground softer than `from` paints its track, darker the softer the
   * ground and the deeper it has sunk; the ground shader darkens there and shades the rut's
   * edges so it looks pressed in. The ground's mesh is never changed.
   */
/** The trees' and posts' colours (view/sceneryView.ts): bark, a winch tree's crown, a conifer's three tiers from the bottom up. */
  scenery: {
    /**
     * The plantation's trees are solid and take the winch's hook and the tree strap, as the
     * winch trees do (owner, 17 Nov 2026): every one of `plantAnchorSize` or more of the drawn
     * size (the young trees round a wreck in the bushes are less, and stay neither); a trunk
     * `plantTrunk` m round per unit of size (the drawn trunk's foot is 0.2).
     */
    plantAnchorSize: 0.7,
    plantTrunk: 0.25,
    /**
     * The gates' arches (view/sceneryView.ts): square posts `post` m, the beam's underside
     * `height` m up (clear of the tallest truck), the board `board` m (wide, high) hung `hang` m
     * below it. The marker posts up the road (sim/rewards.ts): `height` m, `off` m right of the
     * track's middle, a round board `disc` m across with its number.
     */
    gate: { post: 0.26, height: 5.2, hang: 0.25, board: [3.0, 0.85] as [number, number] },
    marker: { height: 1.35, off: 3.6, disc: 0.62 },
    wood: 0x6b5a44,
    bark: 0x4a4034,
    leaf: 0x3f5a35,
    conifer: [0x2f4a30, 0x35523a, 0x3a5a3e],
    /**
     * Which kinds of tree grow in this country, by share (the PC's trees, CONFIG.trees; each
     * biome lays its own over this). The forest country: a spruce plantation with pine and birch.
     */
    treeMix: { spruce: 0.7, pine: 0.18, birch: 0.12, oak: 0, rowan: 0 } as Record<string, number>,
    /** Buildings: stone walls, slate and tin roofs, the mast's steel. Their footprints (width across the front, depth: m) are also what the truck runs into. */
    stone: 0x8b8880,
    slate: 0x4a4f57,
    tin: 0x8a5a3c,
    steel: 0x9aa0a4,
    footprint: { house: [7.5, 5], barn: [10, 6.5], bothy: [5.5, 4], hut: [3.2, 3], ruin: [6.5, 4.5], mast: [1.2, 1.2], byre: [5.6, 9.6], cairn: [2.2, 2.2] },
    /** Bushes and reeds: their colours, and how far off they are drawn (m). */
    bush: 0x5d7a3a,
    bushFlower: 0xc9b23a,
    reed: 0x9a8f58,
    bushRange: 170,
    /** (W6) Small things on the estate (a bridge's deck, a field gate) are not drawn beyond this (m): a tier setting. */
    smallRange: 450,
    /** Running and standing water; where a burn falls steeper than `fallSlope` it is white water. */
    water: 0x5f8795,
    whiteWater: 0xe8f1f4,
    fallSlope: 0.28,
    /**
     * Animals (view/faunaView.ts; for the look of the place: they are not solid and not shared
     * between players). `herds` of `herdSize` deer graze within `graze` m of their herd's
     * place; when a truck or a person comes within `shy` m the herd runs from it at `run` m/s
     * until it is `safe` m off. `flocks` of `flockSize` birds wheel overhead, `height` m up
     * (a range), in circles `circle` m across (a range), their wings `birdSpan` times a crow's.
     * `kinds`: a country's own animals (view/faunaView.ts `FaunaKind`: which, how many herds of how
     * many, coat, the steepest ground and the band of height they keep to, how fast they run);
     * empty, `herds` of `herdSize` red deer in `deer`'s coat. The tier's `herds` scales the kinds
     * (8 is as given).
     */
    fauna: { herds: 8, herdSize: 6, graze: 16, shy: 60, run: 9, safe: 150, deer: 0x8a6a48, kinds: [] as FaunaKind[], flocks: 5, flockSize: 5, height: [50, 130], circle: [35, 90], bird: 0x23262a, birdSpan: 1 },
  },

  /**
   * BIOMES: the kinds of country a made estate can be (world/biome.ts). Each is a set of
   * changes laid over the settings above before the estate is made: the land's shape
   * (`made`), the ground's and sky's colours and the haze (`terrain`), the trees (`scenery`), its own `air` (the PC's valley haze, CONFIG.air),
   * and `grip`, which multiplies the tyres' grip on hard ground. `forest` changes nothing: it
   * is the settings as they stand. Chosen on the first page; in a shared game it goes with
   * the room's code (its first figure: world/seed.ts).
   *
   * `snow`, the snowy mountain: higher, steeper country with rock showing on its steep
   * faces and no trees above `treeLine` of its height. Softness there is SNOW: its depth is
   * the same number the mud model reads, so a wheel sinks in it, ploughs it, packs it into
   * ruts that carry the next wheel, and beds down in a drift as it would in a bog. The open
   * hill lies under a fair depth everywhere (`firm` 0.3), deeper on flats and deep in the
   * hollows where it drifts; a track is packed snow (0.1); and everything is more slippery.
   */
  /** (W4) "By the estate number" (the first page's country): `share` of seeds mix a second country's ground in, `weight` of the way toward it. */
  biomeMix: { share: 0.4, weight: 0.5 },
  biomes: {
    forest: { label: 'Forest hills', grip: 1, made: {}, terrain: {}, scenery: {} },
    /**
     * OPEN MOORLAND (W4): high, bare, wet. Hardly a tree; broad tops; the flats and hollows are
     * PEAT, which a wheel sinks into deep and slowly (spongy: it grips a little better than mud
     * until it is churned, then it lets go); mires on the hill track; earth tracks, not gravel.
     */
    moor: {
      label: 'Open moorland',
      grip: 0.97,
      mud: { muLoss: 0.6, staticSink: 0.22, maxSink: 0.58, digRate: 0.04, dragSink: 0.55, churnSink: 0.2 },
      made: {
        ground: { hill: [90, 220], lumps: 22, rough: [0.8, 0.3] },
        landforms: { kinds: ['peak', 'mesa', 'peak', 'terraces'], count: [2, 4] },
        hazards: { order: ['mire', 'ditches', 'mire', 'washout'], boulders: { tries: 1200 } },
        softness: { firm: 0.36, patch: 0.1, flat: 0.22, dip: 0.72, burn: 0.85, verge: 0.3 },
        track: { softness: 0.22 },
        trees: { cover: 0.93, treeLine: 0.4 },
        bushes: { byTracks: 2200, byWater: 2600 },
      },
      terrain: {
        haze: 1900,
        colours: { grass: 0x7d8248, grassDry: 0x948a58, moor: 0x6e6a40, heather: 0x6b4d55, bracken: 0x8a6438, soft: 0x4e3e2a, bog: 0x30261a, gravel: 0x6e604a, hillMudFrom: 0.6, rock: 0x77736b, backdrop: { near: 0x6a6a4c, far: 0x707e8c, cap: null, cloud: 0xf4f4f2 } },
      },
      scenery: { treeMix: { birch: 0.45, rowan: 0.3, pine: 0.25, spruce: 0, oak: 0 }, bush: 0x5e5a36, bushFlower: 0x8a5a7a, reed: 0x8c8250, water: 0x4c5f63 },
    },
    /**
     * A RIVER VALLEY (W4): a broad green valley with a big river down it, wide silt flats
     * either side that go soft in rain, broadleaf woods on the lower slopes, gentler hills.
     */
    valley: {
      label: 'River valley',
      grip: 1,
      mud: { muLoss: 0.56, dragSoft: 0.13, churnSoft: 0.13 },
      made: {
        burns: { westBed: [40, 70], eastBed: 4 },
        ground: { floorMain: 120, floorSide: 18, hill: [80, 200], reach: [300, 560], bedMain: [14, 2.6] },
        water: { main: 1.5, current: [1.2, 0.45] },
        landforms: { kinds: ['peak', 'terraces', 'mesa', 'peak'], count: [2, 3] },
        hazards: { order: ['mire', 'washout', 'ditches'] },
        softness: { flat: 0.2, burnBank: 14, burn: 0.8 },
        bridges: { share: 0.7 },
        trees: { cover: 0.3 },
      },
      terrain: {
        colours: { grass: 0x58a048, grassDry: 0x7aa456, moor: 0x6e8448, forestFloor: 0x4c4430, forestFar: 0x2f4f2e, soft: 0x5f4e36, heather: 0x6f6050, bracken: 0x88703f },
      },
      scenery: { treeMix: { oak: 0.35, birch: 0.3, rowan: 0.15, pine: 0.2, spruce: 0 }, leaf: 0x4a6e35, conifer: [0x3a5a34, 0x46683c, 0x4d6e3e], bush: 0x5f8a3a, water: 0x5a7f78 },
    },
    /**
     * AN OLD QUARRY (W4): grey rock country worked for stone and left: benches cut into the
     * hills, flooded pits, spoil heaps; firm, rocky ground (good grip, little mud), loose rock
     * everywhere, rockfalls on the tracks; pale gravel tracks; few trees.
     */
    quarry: {
      label: 'Old quarry',
      grip: 1.06,
      mud: { staticSink: 0.1, digRate: 0.02 },
      made: {
        ground: { lumps: 48, lumpsFrom: 160, rough: [1.6, 0.5] },
        landforms: { kinds: ['terraces', 'crater', 'terraces', 'mesa', 'crater'], count: [4, 5] },
        hazards: { order: ['rockfall', 'washout', 'rockfall', 'ditches'], boulders: { tries: 7000, steep: 0.3, size: [0.6, 2.8] } },
        softness: { firm: 0.16, patch: 0.05, flat: 0.06, dip: 0.4, burn: 0.55 },
        track: { softness: 0.02 },
        trees: { cover: 0.8, treeLine: 0.6 },
        bushes: { byTracks: 2400 },
      },
      terrain: {
        colours: { grass: 0x848c70, grassDry: 0x9a9a84, moor: 0x8c8a74, heather: 0x7a706a, bracken: 0x8e7a58, gravel: 0xb4b0a6, soft: 0x6e6658, bog: 0x3e3a34, rock: 0x93908a, rockFrom: 0.14, rockFull: 0.24, backdrop: { near: 0x6c7060, far: 0x7a8490, cap: null, cloud: 0xffffff } },
      },
      scenery: { treeMix: { birch: 0.5, pine: 0.3, spruce: 0.2, oak: 0, rowan: 0 }, bush: 0x6a7448, stone: 0x9a968e, water: 0x4f7380 },
    },
    /**
     * AN ABANDONED MILITARY BASE (W4): an old training area: a concrete apron with its huts
     * and a mast, fir plantations in blocks, tank ditches and washed-out tracks, grey-green.
     */
    base: {
      label: 'Old training area',
      grip: 1,
      made: {
        camp: { on: true },
        landforms: { kinds: ['mesa', 'terraces', 'peak', 'crater'], count: [3, 4] },
        hazards: { order: ['ditches', 'washout', 'ditches', 'mire'], ditches: { count: 7, depth: 0.42 } },
        softness: { firm: 0.28 },
        trees: { cover: 0.36 },
      },
      terrain: {
        colours: { grass: 0x7a8250, grassDry: 0x8a8a5e, moor: 0x747450, gravel: 0x7e7a70, concrete: 0xa09e96, heather: 0x645452, bracken: 0x7e6a42 },
      },
      scenery: { treeMix: { spruce: 0.55, pine: 0.3, birch: 0.15, oak: 0, rowan: 0 }, conifer: [0x2a4230, 0x2f4a34, 0x34503a], bush: 0x56703c },
    },
    /**
     * A COASTAL STRIP (W4): low hills down to a sea loch: the estate's lowest ground is under
     * the sea; a sandy shore and dunes; SAND (a wheel rolls on firm sand, but it drags, and a
     * spinning wheel digs itself in fast); windblown, few trees; sandy tracks.
     */
    coast: {
      label: 'Coastal strip',
      grip: 1,
      mud: { muLoss: 0.36, dragSoft: 0.3, dragSink: 0.6, digRate: 0.07, staticSink: 0.08, churnSoft: 0.25 },
      made: {
        burns: { westBed: [35, 60], eastBed: -12 },
        ground: { hill: [60, 170], lumps: 18, lumpsFrom: 120, rough: [1.3, 0.4] },
        landforms: { kinds: ['mesa', 'peak', 'terraces'], count: [2, 3] },
        hazards: { order: ['washout', 'mire', 'washout', 'ditches'] },
        sea: { on: true },
        softness: { firm: 0.26, flat: 0.14 },
        trees: { cover: 0.75, treeLine: 0.55 },
      },
      terrain: {
        haze: 2200,
        colours: { grass: 0x7d9455, grassDry: 0x9fa06a, moor: 0x8a8a58, soft: 0xb8a57c, bog: 0x6e604a, gravel: 0xb0a488, heather: 0x76625c, bracken: 0x9a7e50, sea: 0x3f6a7a, sky: { horizon: 0xd6e0e6, zenith: 0x8ab0c8 } },
      },
      scenery: { treeMix: { pine: 0.55, birch: 0.3, rowan: 0.15, spruce: 0, oak: 0 }, bush: 0x6c8448, reed: 0xb0a06a, water: 0x4f7f8c },
    },
    snow: {
      label: 'Snowy mountain',
      grip: 0.8,
      /**
       * Snow is not mud (the owner, in the first snow: "even in low gear, I could hardly move
       * at all"). It takes less of the tyres' grip for its depth, piles up less in front of a
       * wheel, and a spinning wheel digs into it more slowly: so driven with care, in low
       * range and four-wheel drive, she keeps going across it and up a fair slope; it is still
       * slippery, and a deep drift still stops her.
       */
      mud: { muLoss: 0.3, dragSoft: 0.05, dragSink: 0.24, churnSoft: 0.05, churnSink: 0.08, digRate: 0.02, staticSink: 0.12 },
      /** (What falls is snow: the ground's wetness is the snow's depth, so a fall deepens it. Drawn as slow flakes.) */
      weather: {
        kinds: { showers: { label: 'snow showers' }, steady: { label: 'steady snow' }, heavy: { label: 'heavy snow' } },
        view: { fall: 1.6, streak: 0.12, wetDark: -0.06, dryPale: 0 },
        // (Snow lies: the burns hardly rise with it.)
        flood: { fill: 0.08 },
      },
      made: {
        burns: { westBed: [110, 190], sideRise: [0.1, 0.16] },
        ground: { hill: [220, 500], reach: [330, 560], lumps: 46, floorMain: 70 },
        track: { softness: 0.1 },
        softness: { firm: 0.3, patch: 0.07, flat: 0.1, dip: 0.5, burn: 0.5, verge: 0.24, ford: 0.4 },
        trees: { treeLine: 0.5, cover: 0.5 },
      },
      terrain: {
        haze: 1300,
        snow: { on: true },
        // (Drifts: longer lumps lying across the wind.)
        rough: { lump: 2.4, stretch: 3 },
        colours: {
          grass: 0xe9eef2,
          grassDry: 0xdfe7ee,
          moor: 0xd2dde8,
          forestFloor: 0xcdd5d6,
          forestFar: 0x5f7269,
          puddle: 0x8fa3b0,
          gravel: 0xbdbab2,
          soft: 0xc6d2de,
          bog: 0xa9bacb,
          hillMudFrom: 0.5,
          hillMudFull: 0.85,
          heather: 0xdde4ea,
          bracken: 0xd5dde4,
          rock: 0x78777c,
          rockFrom: 0.2,
          rockFull: 0.33,
          spray: 0xe6ecf2,
          sky: { horizon: 0xdde4ea, zenith: 0x9fb4c8 },
          backdrop: { near: 0xc9d3dc, far: 0xaebccb, cap: 0xf4f7fa, cloud: 0xf2f5f8 },
          light: { sun: 0xfff8ee, sunPower: 1.45, sky: 0xdfe8f2, ground: 0xc4ccd6, glow: 2.0 },
        },
      },
      scenery: { treeMix: { spruce: 0.65, pine: 0.35, birch: 0, oak: 0, rowan: 0 }, leaf: 0x55685a, conifer: [0x2c4633, 0x4f6a59, 0xdfe7ea], slate: 0xdfe6ea, bush: 0x7c8676, bushFlower: 0xe6ecef, reed: 0xb5ae8c, water: 0x9cc0d2, fauna: { deer: 0xb9aa94 } },
    },
    /**
     * THE LONG ROUTE (docs/long-map-audit.md): not a country but a MAP of its own, in forest
     * country: one glen route of about 10 km folded into the estate's square, with gates that
     * cannot be driven round (`made.long`, below). It is on the Country list so that a room's
     * code carries it to joiners. What it changes of an estate: a narrower glen floor and
     * steeper, lower hills (the walls are `long.wall`); a wider, deeper river (deep enough to
     * drown any truck but the wrecker on the wrong line) and no bridges; no landforms, trails,
     * places or mires (each would be a way round a gate); the plantation close in and dense.
     */
    /** The trial ground (world/trialGround.ts): not an estate but a quarry with three trial sections (`trialGround`, above). Listed here so the first page offers it and a room's code carries it; its settings are the forest's. */
    trial: { label: 'Trial ground (test map)', grip: 1, made: {}, terrain: {}, scenery: {} },
    long: {
      label: 'Long route (test map)',
      grip: 1,
      made: {
        long: { on: true },
        ground: { floorMain: 52, hill: [80, 140], reach: [170, 250], lumps: 18, bedMain: [7, 2.7] },
        water: { main: 1.9, ford: 0.34 },
        bridges: { share: 0 },
        landforms: { count: [0, 0] },
        hazards: { order: ['rockfall', 'washout', 'ditches'], every: [260, 420], boulders: { tries: 2900, steep: 0.5 } },
        trails: { spurs: 0, shortcuts: 0 },
        places: { depot: { tries: 0 }, view: { count: 0 }, oldRoad: { reach: 0 } },
        trees: { within: 62, cover: 0.3, spacing: 10 },
        bushes: { byTracks: 3600, byWater: 1400 },
        anchors: { every: 120 },
      },
      terrain: {},
      scenery: {},
    },
    /**
     * THE COMPACT GLEN (world/compact.ts, `compact` below; docs/COMPACT_ESTATES_PLAN.md): not a
     * country but a designed MAP of its own, 1.44 km square, in forest country. LAST in this list:
     * a room's code carries a country by its place here, so nothing before it may move.
     */
    glen: { label: 'Compact glen (test map)', grip: 1, made: {}, terrain: {}, scenery: {} },
    /**
     * SADDELL, KINTYRE (world/saddell.ts; change set 268, the pilot of real places): not a country
     * but a real, surveyed PLACE, 3 km square, baked ahead by tools/terrain/. LAST in this list,
     * for the same reason. No wrecks are placed on it yet.
     */
    saddell: { label: 'Saddell, Kintyre (real ground, pilot)', grip: 1, made: {}, terrain: {}, scenery: {} },
    /**
     * THE ALPINE LOOP, COLORADO (world/alpine.ts; change set 278, the first overlanding place,
     * docs/REAL_PLACES_PLAN.md R5): a real, surveyed PLACE, a corridor 4.1 by 6.3 km from Animas
     * Forks up to Engineer Pass, baked ahead by tools/terrain/. LAST in this list, for the same
     * reason as the two before it. High mountain, mostly above the tree line: alpine turf, scree and
     * bare rock (rock shows from a gentler steepness than in the forest), stony tracks, spruce low
     * down (the place file plants them only below the tree line); firm, stony ground.
     */
    alpine: {
      label: 'Alpine Loop, Colorado (real ground)',
      grip: 1.03,
      mud: { staticSink: 0.12, digRate: 0.025 },
      made: {},
      terrain: {
        haze: 2600,
        colours: { grass: 0x76804c, grassDry: 0x958e62, moor: 0x7c7656, heather: 0x7a6a5c, bracken: 0x8c7a52, gravel: 0xa39b8e, soft: 0x5c5040, bog: 0x3a3428, rock: 0x8d8880, rockFrom: 0.16, rockFull: 0.3, backdrop: { near: 0x6a6f5c, far: 0x7f8c9c, cap: 0xe6ebef, cloud: 0xffffff } },
      },
      // (Its life: elk in the high meadows, bighorn sheep on the steep ground above them, mule deer lower down; ravens and golden eagles.)
      scenery: {
        treeMix: { spruce: 0.85, pine: 0.15, birch: 0, oak: 0, rowan: 0 },
        bush: 0x5a6a3c,
        stone: 0x8e8a84,
        water: 0x4f6f78,
        fauna: {
          kinds: [
            { animal: 'elk', herds: 4, size: 8, coat: 0xa07c52 },
            { animal: 'sheep', herds: 3, size: 6, coat: 0x8a7a62, steep: 0.9, above: 3550 },
            { animal: 'mule', herds: 2, size: 4, coat: 0x8f7f6c, below: 3700 },
          ],
          flocks: 4,
          flockSize: 2,
          birdSpan: 1.6,
          height: [40, 160],
        },
      },
    },
    /**
     * THE RUBICON TRAIL, CALIFORNIA (world/rubicon.ts; change set 287, docs/REAL_PLACES_PLAN.md):
     * a real, surveyed PLACE, 9.2 by 6.6 km of the Sierra Nevada from Ellis Creek over Walker Hill,
     * the Little Sluice, Buck Island and Rubicon Springs to the top of Cadillac Hill, baked ahead by
     * tools/terrain/. LAST in this list, for the same reason as the ones before it. Granite country
     * at 1,850 to 2,500 m: bare pale slabs and boulders (rock shows from a gentle slope), decomposed
     * granite for gravel, thin dry grass; open woods of Jeffrey and lodgepole pine with red fir
     * (drawn as pine and spruce); manzanita for the bushes, with its pink flowers; firm, gritty ground.
     * Its life: mule deer, black bears (as often brown or cinnamon as black there), ravens and hawks.
     */
    rubicon: {
      label: 'Rubicon Trail, California (real ground)',
      grip: 1.05,
      // (The Sierra's dry, clear air: little haze lies in its valleys. The PC's, CONFIG.air.)
      air: { density: 0.00025, base: 0.08 },
      mud: { staticSink: 0.1, digRate: 0.02 },
      made: {},
      terrain: {
        haze: 3200,
        colours: { grass: 0x7e7f52, grassDry: 0xa89a6c, moor: 0x857a5a, heather: 0x80705c, bracken: 0x96845a, gravel: 0xbdb099, soft: 0x6a5a44, bog: 0x3e3a2e, rock: 0xb3aea4, rockFrom: 0.13, rockFull: 0.26, backdrop: { near: 0x5d6a4e, far: 0x8796a6, cap: 0xe9edf0, cloud: 0xffffff } },
      },
      scenery: {
        treeMix: { pine: 0.72, spruce: 0.28, birch: 0, oak: 0, rowan: 0 },
        conifer: [0x34492f, 0x3d5435, 0x4a6040],
        bush: 0x5f6e44,
        bushFlower: 0xd8a0a8,
        stone: 0xb0aba2,
        water: 0x3f6a72,
        fauna: {
          kinds: [
            { animal: 'mule', herds: 6, size: 4, coat: 0x8c7c68, steep: 0.45 },
            { animal: 'bear', herds: 2, size: 1, coat: 0x2a211b, steep: 0.5, run: 0.75 },
            { animal: 'bear', herds: 1, size: 1, coat: 0x7a5232, steep: 0.5, run: 0.75 },
          ],
          flocks: 4,
          flockSize: 2,
          birdSpan: 1.3,
          height: [40, 120],
        },
      },
    },
    /**
     * THE YUNGAS ROAD, BOLIVIA (world/yungas.ts; change set 287): a real PLACE, 6 by 4.4 km of the
     * Coroico valley's wall, the old North Yungas road's upper 11 km from Chuspipata, baked ahead by
     * tools/terrain/ from the Copernicus 30 m surface model (there is no metre survey of Bolivia).
     * LAST in this list, for the same reason as the ones before it. Andean cloud forest below about
     * 3,150 m (broadleaf: drawn as oak, alder (birch) and small trees (rowan), with a few
     * podocarps (spruce); bushes in red fuchsia flower), wet green puna grass above; dark wet rock;
     * the road's own earth and mud, softer and slipperier than the mountains' gravel. Thick air.
     * Its life: llamas on the puna by Chuspipata, the spectacled bear in the forest, condors wheeling high.
     */
    yungas: {
      label: 'Yungas Road, Bolivia (real ground)',
      grip: 0.94,
      // (Cloud forest: the valley full of mist below the road. The PC's, CONFIG.air.)
      air: { density: 0.0016, base: 0.35, halve: 120 },
      made: {},
      terrain: {
        haze: 1500,
        colours: { grass: 0x5a8040, grassDry: 0x7d8a52, moor: 0x6a7a4c, heather: 0x6a6450, bracken: 0x7a7a44, gravel: 0x8f8270, soft: 0x5a4632, bog: 0x3a3022, rock: 0x6e6a62, rockFrom: 0.2, rockFull: 0.38, backdrop: { near: 0x3f5a3a, far: 0x7c8c92, cap: 0xdde3e6, cloud: 0xf2f4f5 } },
      },
      scenery: {
        treeMix: { oak: 0.4, birch: 0.2, rowan: 0.25, spruce: 0.15, pine: 0 },
        leaf: 0x3d6a32,
        conifer: [0x2e4a2c, 0x34522f, 0x3a5a34],
        bush: 0x3f7034,
        bushFlower: 0xc8384a,
        reed: 0x8a9a58,
        stone: 0x77726a,
        water: 0x5a7a70,
        fauna: {
          kinds: [
            { animal: 'llama', herds: 2, size: 5, coat: 0xd8c8aa, steep: 0.45, above: 3080 },
            { animal: 'llama', herds: 1, size: 4, coat: 0x6a4a34, steep: 0.45, above: 3080 },
            { animal: 'bear', herds: 2, size: 1, coat: 0x1e1a16, steep: 0.8, below: 3000, run: 0.7 },
          ],
          flocks: 3,
          flockSize: 2,
          birdSpan: 3,
          height: [90, 260],
          circle: [70, 170],
          bird: 0x16181a,
        },
      },
    },
  },

  /**
   * THE COMPACT GLEN (world/compact.ts; owner, 26 Nov 2026: "more detail in a smaller map",
   * "interesting, challenging journeys to get to these wrecks"; docs/COMPACT_ESTATES_PLAN.md).
   * One designed map: a glen `size` m square, its ground held every `cell` m, and every `fine` m
   * in the drawing tiles (`tile` grid cells a side) its technical ground touches (Region.fine).
   *   coarse     the grid the land's big shape is worked out on (m), then curved up to `cell`.
   *   hill       the valley sides rise toward this much above the water (m, a range over the
   *              map), most of it within `reach` m; `lumps` m of hillocks from `lumpsFrom` m out.
   *   gorge      the river's gorge: walls `height` m rising over `run` m from the water.
   *   rough      the open ground's unevenness (m) at 28 m, 9 m and 3 m across; `crag` more on steep ground.
   *   water      how deep each burn stands in its channel (m), by its name; `ford`: the depth
   *              left over a crossing, by the class of route; `current` (m/s).
   *   road, track, line   THE THREE CLASSES OF ROUTE. `half`: half its width (m); `grade`: the
   *              steepest it is built (rise over run); `smooth`: the length its height is evened
   *              over (m); `shoulder`, `batter`: its edge, and how far a cutting's side lies
   *              back per metre of depth; `strength`: how much of the ground under it is made
   *              to its line (1: a built bench; less: wheel marks over the ground as it lies);
   *              `soft`: its softness (null: the ground's own); `surface`: 1 gravel, 3 earth,
   *              0 none; `clear`: no tree nearer its middle than this (m). `terrace`: the land's
   *              big shape is eased toward the way's line this far either side (m; 0: not at all).
   *              `pitch`, `rest`: the lengths (m, ranges) of its technical pitches and of the
   *              easy ground between; `hard`: how hard its pitches are (0 to 1, a range);
   *              `kinds`: what they are, in turn.
   *   stamps     the technical ground's shapes, each (easiest, hardest): `ledges` rock steps
   *              `rise` m high every `run` m; `holes` under one wheel line then the other,
   *              `depth` deep, `radius` across, `pitch` apart, `line` m from the middle;
   *              `rocks` rounded rocks `height` high, `radius` across, one in every `each` m;
   *              `roots` ridges across `height` high, `width` through, every `pitch` m;
   *              `ruts` two wheel ruts `depth` deep; `washout` a gully across, `depth`
   *              deep and `width` wide; `camber` the way tilted across (`tilt`);
   *              `slabs` rock slabs `length` long each tilted up to `tilt`; `tussocks` hummocks `height` high every `pitch` m.
   *   lane       a pitch's shapes reach this far either side of the middle (m), fading over `laneFade`.
   *   squeeze    on a scout line, a pair of boulders this far apart (m), of radius `squeezeRock`.
   *   trees      `spacing` apart (m) where the woods' noise is over `cover`; none above `treeLine` m or on ground steeper than `steep`.
   *              Beyond `near` m from any way the woods thin (over `fade` m, by `thin` of the noise): the trees are
   *              kept where they are driven through. On the light tier they are drawn out to `range` of
   *              `terrain.treeRange` (in a small wooded glen nothing is seen further off, and all of it is in range).
   *   bog        a bog's softness; `landing`: a level gravel pad's half length and half width (m).
   *   ring       the pencilled ring on the map round each wreck (m across).
   */
  compact: {
    size: 1440,
    cell: 1,
    fine: 0.5,
    tile: 48,
    coarse: 6,
    hill: [42, 84],
    reach: [210, 360],
    lumps: 9,
    lumpsFrom: 110,
    gorge: { height: 13, run: 22 },
    rough: [1.5, 0.5, 0.14],
    crag: 0.7,
    water: { river: 0.95, side: 0.3, ford: { road: 0.3, track: 0.35, line: 0.5 }, current: [0.9, 0.5] },
    road: { half: 2.25, terrace: 36, grade: 0.09, smooth: 26, shoulder: 2.4, batter: 1.8, strength: 1, soft: 0.03 as number | null, surface: 1, clear: 5.5, pitch: [0, 0], rest: [1e9, 1e9], hard: [0, 0], kinds: [] as string[] },
    track: { half: 1.55, terrace: 16, grade: 0.18, smooth: 10, shoulder: 1.4, batter: 1.5, strength: 0.92, soft: 0.1 as number | null, surface: 3, clear: 3.1, pitch: [22, 34], rest: [55, 85], hard: [0.1, 0.4], kinds: ['ruts', 'ledges', 'roots', 'washout', 'rocks', 'camber'] },
    line: { half: 1.15, terrace: 0, grade: 0.38, smooth: 4, shoulder: 1.2, batter: 1.2, strength: 0.7, soft: null as number | null, surface: 0, clear: 1.75, pitch: [26, 42], rest: [24, 40], hard: [0.5, 0.95], kinds: ['holes', 'ledges', 'rocks', 'roots', 'slabs', 'camber', 'washout'] },
    stamps: {
      ledges: { rise: [0.16, 0.42], run: 3.4 },
      holes: { depth: [0.28, 0.62], radius: 1.05, pitch: 2.5, line: 0.8 },
      rocks: { height: [0.18, 0.5], radius: [0.5, 1.0], each: 1.1 },
      roots: { height: [0.1, 0.24], width: 0.55, pitch: 2.3 },
      ruts: { depth: [0.14, 0.4] },
      washout: { depth: [0.45, 1.0], width: 3.6 },
      camber: { tilt: [0.14, 0.32] },
      slabs: { length: 4.5, tilt: [0.12, 0.3] },
      tussocks: { height: [0.2, 0.34], pitch: 1.5 },
    },
    /** What a pitch's ground is made of (the ground's surface kinds: 1 stone, 3 bare earth; none: left as the way's own), so worked ground is seen coming and its shapes are shaded in full (`terrain.relief`). */
    bare: { ledges: 1, rocks: 1, slabs: 1, washout: 1, holes: 3, roots: 3, ruts: 3 },
    lane: 2.6,
    laneFade: 1.3,
    squeeze: 2.15,
    squeezeRock: 0.75,
    trees: { spacing: 7.5, cover: 0.6, treeLine: 112, steep: 0.75, near: 45, fade: 60, thin: 0.16, range: 0.62 },
    bog: 0.94,
    landing: [9, 6],
    ring: 70,
  },

  /**
   * A MADE PLACE (world/generate.ts): an estate worked out from a seed number. Metres throughout.
   *   size, cell   the estate's side, and the game's grid (as the surveyed place had: 2.5 m).
   *   coarse       the grid the land's big shape and the tracks' lines are worked out on.
   *   burns        the main burn's bed falls from `westBed` (a range) at the west edge to
   *                `eastBed` at the east; `sides`: how many side burns (a range), each
   *                `sideLength` long, its bed rising `sideRise` m per metre from its join.
   *   ground       the valley's flat floor is `floorMain` / `floorSide` wide either side of a
   *                burn; beyond it the side rises toward `hill` m (a range, varying over the
   *                estate), most of it within `reach` m (a range); hillocks of up to `lumps` m
   *                come in over `lumpsFrom` m from the water; `rough`: fine roughness (m) at
   *                34 m and 11 m. `round`, `roundFrom`: the tops are rounded off over this many
   *                metres, beginning this far from a burn. `bedMain`, `bedSide`: a burn's channel, half-width and depth.
   *   track        `maxGrade`: the gradient a track's line avoids going over (rise over run;
   *                `gradeCost` is how dear going over it is, `sideCost` a side slope,
   *                `fordCost` crossing within `fordClear` m of a burn). A line may bend at most
   *                `maxTurnDeg` in one 25 m step (`turnCost`: how much it would rather not), and
   *                going back over ground another track uses costs `reuseCost`.
   *                `buildGrade`: the track as built is never steeper than this: where the
   *                ground is, it runs in a cutting or on a bank, whose sides are laid back
   *                `batter` m for each metre of depth (to `shoulderMax`). `round`: how far its
   *                corners are rounded (m). `width`, `shoulder`, `smooth`, `softness`,
   *                `softSpread`: its bench, as for the surveyed place's. `gate`: the far gate
   *                is this far from the yard as the crow flies and this much above it, and
   *                the track to it wants to be `length` long. `topReach`: the track goes on
   *                from the gate to the highest ground within this.
   *   layout       along the hill track: the truck stands `yard` m along it on a level pad of
   *                `yardRadius`; the bench `benchAt` m along and `benchSide` m to its left;
   *                the yard gate at `gate` m; the soft stretch between the fractions `soft`
   *                of the way to the far gate (softness `softness`); the bog begins at the
   *                fraction `bog` and is `bogLength` long (`bogSoftness`).
   *   softness     the open ground's, from the lie of the land (as tools/terrain did for the
   *                surveyed place): `firm` on a slope, plus `flat` on the level (slopes under
   *                `flatSlope`), plus up to `dip` in a hollow `dipDepth` below the ground
   *                within `dipAcross`; `patch`: random unevenness; `verge`: beside a track;
   *                `burn`: in a burn's bed, easing over `burnBank` m; `ford`: where a track crosses one.
   *   anchors      a tree to winch from every `every` m of track, `off` m to one side and the other in turn.
   *   trees        the plantation: `spacing` apart, within `within` m of a track and `clear`
   *                of it (and of water), in blocks `block` m across covering where the
   *                blocks' noise is over `cover` (lower: more forest); none above `treeLine` of the estate's height.
   */
  /**
   * THE TRIAL GROUND (world/trialGround.ts; owner, 25 Nov 2026: trial sections "with more detailed
   * ground, so that they're more of a test for the truck", first as "a trial separate map to
   * test"): Country "Trial ground (test map)" on the first page, or `?place=trial`. A quarry
   * `size` m square, its ground held every `cell` m (an estate's: 2.5 m), at height `base`, its
   * faces rising `rim.height` m over the last `rim.from` m. A road along the south at z = `road`
   * (the yard behind it); three SECTIONS north from it to z = -`end`, at `x`, each winding
   * `swing` m to either side every `wave` m, its ELEMENTS laid in turn from `first` m along it,
   * `gap` m of level ground between, each entered through a numbered gate (`gateWidth` between
   * solid posts). `hard` (0 to 1) is the section's: each element's numbers are (easiest, hardest).
   *   twister  `holes` holes in the wheel lines, left and right in turn, `pitch` m apart along
   *            the course and `line` m either side of its middle, `depth` deep, `radius` across;
   *   steps    `count` rock ledges up, `rise` m each every `run` m, a top `top` m, and down again;
   *   logs     `count` half-round humps across the course, `height` high, `width` through, every `pitch` m;
   *   rocks    `count` rounded rocks in the ground over `length` m, `height` m, `radius` m;
   *   mound    an earth mound `height` m high, its faces at `grade` (rise over run), a top `top` m;
   *   camber   the course tilted across (`tilt`) for `hold` m, eased over `ramp` m;
   *   mud      a hollow `depth` m deep, `length` m long, `softness` soft;
   *   ditch    a V across the course `depth` m deep, `width` m from lip to lip.
   * The ground's drawing in tiles of `tileCells` points a side here (an estate's 48 would make
   * 24 m tiles: too many draw calls).
   */
  trialGround: {
    size: 240,
    cell: 0.5,
    base: 20,
    rim: { from: 14, height: 9 },
    road: 76,
    end: 96,
    swing: 10,
    wave: 85,
    first: 6,
    gap: 4,
    gateWidth: 3.6,
    tileCells: 96,
    sections: [
      { x: -70, hard: 0.2, name: 'easier', elements: ['logs', 'twister', 'camber', 'steps', 'mud', 'mound'] },
      { x: 0, hard: 0.6, name: 'harder', elements: ['rocks', 'twister', 'ditch', 'mound', 'camber', 'steps', 'logs'] },
      { x: 70, hard: 1, name: 'hardest', elements: ['twister', 'mound', 'rocks', 'ditch', 'steps', 'camber', 'mud', 'logs'] },
    ] as { x: number; hard: number; name: string; elements: string[] }[],
    twister: { holes: 6, pitch: 2.6, line: 0.95, depth: [0.4, 0.75], radius: 1.1 },
    steps: { count: 3, rise: [0.25, 0.42], run: 2.4, top: 3 },
    logs: { count: 4, height: [0.2, 0.34], width: 0.9, pitch: 3 },
    rocks: { count: 14, height: [0.28, 0.52], radius: [0.6, 1.0], length: 15 },
    mound: { height: [2.2, 3.6], grade: [0.4, 0.58], top: 3 },
    camber: { tilt: [0.22, 0.36], hold: 12, ramp: 4 },
    mud: { depth: 0.35, length: 12, softness: 0.86 },
    ditch: { depth: [0.7, 1.25], width: 4.5 },
  },

  made: {
    size: 3000,
    cell: 2.5,
    coarse: 25,
    burns: { westBed: [60, 95], eastBed: 6, sides: [3, 5], sideLength: [800, 1500], sideRise: [0.07, 0.11] },
    ground: { floorMain: 45, floorSide: 10, hill: [110, 300], reach: [280, 520], lumps: 34, lumpsFrom: 260, round: 75, roundFrom: 90, rough: [1.1, 0.35], bedMain: [5, 1.8], bedSide: [2.5, 0.7] },
    /**
     * WATER WITH DEPTH (W2): how deep the water stands in each burn's channel as designed (m:
     * `main` the river, `side` the side burns), and the FORDS: where a track crosses a burn it
     * goes down to a ford on the bed, with `ford` m of water over it (no deeper than the burn
     * itself), its approaches no steeper than `fordGrade`. `current`: the water's speed at
     * the middle of the main burn and a side burn (m/s), as designed; a spate quickens it by
     * up to `spate` times. (The channels were 1.1 m deep before W2; the river's is now 1.8.)
     */
    /**
     * BRIDGES (W3; world/generate.ts, sim/bridges.ts). Where a track crosses the river, `share`
     * of the crossings are bridged (the rest are fords), chosen by where the crossing is. A
     * bridge is a deck `width` m wide from bank to bank (no longer than `span` m: a crossing that would be longer is a ford) (its ends `bank` m beyond the channel, then `land` m onto the built track),
     * `thick` m deep, that the wheels stand on. Its WEIGHT LIMIT (tonnes, on the plate at each
     * end) is one of `limits`, each with its chance. What it carries is the load of the wheels
     * on it at that moment; over the limit it strains (`strain` of its life a second for each
     * tenth over) and it fails at once past `snap` times the limit: the deck drops into the
     * river with whatever is on it. The load is smoothed over `settle` s: a wheel's bounce onto
     * the deck does not break it, the weight that stays on it does. Beside each bridge, an old
     * FORD: a trail leaving the track `ford.from` m before it, out `ford.out` m to one side,
     * down to a ford `width` m wide (its curve passes about half `out` from the bridge) and back (what a tank, or a lorry over the limit, takes).
     */
    bridges: { share: 0.6, span: 40, land: 3, bank: 1.5, ford: { from: 16, out: 26, width: 4 }, width: 4.4, thick: 0.4, limits: [[7.5, 1], [18, 2], [40, 1.5], [80, 1]] as [number, number][], strain: 0.06, snap: 1.6, settle: 0.4 },
    water: {
      main: 0.95,
      side: 0.25,
      ford: 0.32,
      fordGrade: 0.12,
      current: [0.9, 0.4],
      spate: 2.5,
      /** (Drawing only) the depth posts at each ford (view/fordView.ts): `out` m either side of the track's middle, banded every `band` m to `height`, `width` square. */
      post: { out: 3.4, band: 0.25, height: 1.5, width: 0.09 },
    },
    track: {
      maxGrade: 0.11,
      gradeCost: 14,
      maxTurnDeg: 50,
      turnCost: 0.6,
      reuseCost: 3000,
      buildGrade: 0.15,
      batter: 1.6,
      shoulderMax: 14,
      sideCost: 3,
      fordCost: 400,
      fordClear: 28,
      round: 14,
      width: 4.2,
      shoulder: 3.5,
      smooth: 22,
      softness: 0.04,
      softSpread: 2.5,
      gate: { distance: [420, 950], climb: [50, 120], length: [880, 1250] },
      topReach: 1300,
    },
/**
     * LANDFORMS (generate.ts 2b): `count` of them (a range) besides the gorge, each at least
     * `fromBurn` m from a burn, `edge` m inside the estate's edge and `apart` m from the next.
     *   peak      `height` m higher than the hill it stands on, `radius` across its foot.
     *   mesa      a level top `height` m up, `radius` across, with a cliff `cliff` m wide round it.
     *   crater    a rim `rim` m high round a hollow `depth` m deep, `radius` over all.
     *   terraces  steps `step` m high over a hillside `radius` across.
     *   gorge     `length` of the main burn shut in by walls `wall` m high that begin `floor` m
     *             from the water and are at their height `rise` m further out; the high ground runs back `outer` m.
     */
    landforms: {
      /** (W4) Which kinds, shuffled by the seed and taken in turn: a country may weight them by listing one more than once. */
      kinds: ['peak', 'mesa', 'crater', 'terraces', 'peak', 'mesa'],
      count: [3, 5],
      fromBurn: 330,
      edge: 420,
      apart: 620,
      peak: { height: [170, 330], radius: [420, 640] },
      mesa: { height: [55, 110], radius: [200, 320], cliff: 55 },
      crater: { rim: [60, 105], depth: 30, radius: [300, 400] },
      terraces: { step: 26, radius: [380, 560] },
      gorge: { length: [450, 700], wall: [45, 85], floor: 24, rise: 70, outer: 420 },
    },
    /**
     * WHAT LIES ON THE TRACK beyond the far gate (generate.ts 4b): something every `every` m
     * (a range), none within `clearOfEnd` m of its top.
     *   rockfall  `count` boulders `spacing` m apart, `size` (radius, m), set `off` m to one side of the middle and the other in turn.
     *   washout   `count` holes `spacing` apart, `depth` deep, `off` to one side and the other.
     *   ditches   `count` water bars across the track, `spacing` apart, `depth` deep.
     *   mire      `length` m of soft ground of softness `softness`.
     *   boulders  loose rocks on the hill: `tries` places are tried, kept where the ground is steeper than `steep` (rise over run) and `clear` m from a track; `size` (radius).
     */
    hazards: {
      /** (W4) The kinds, in turn from a start dealt by the seed. */
      order: ['rockfall', 'washout', 'ditches', 'mire'],
      every: [230, 380],
      clearOfEnd: 90,
      rockfall: { count: 6, spacing: 9, size: [0.5, 0.95], off: [1.25, 1.9] },
      washout: { count: 7, spacing: 5, depth: [0.3, 0.5], off: 1.25 },
      ditches: { count: 5, spacing: 7.5, depth: 0.32 },
      mire: { length: 26, softness: 0.78 },
      boulders: { tries: 2600, steep: 0.42, clear: 10, size: [0.6, 2.4] },
    },
    /** Buildings stand on a levelled pad of this radius (m). Bushes: `byTracks` are tried along the tracks, `off` m to one side; `byWater` reeds are tried within `bank` m of a burn. */
    buildings: { pad: 7 },
    /**
     * PLACES WORTH FINDING (W5; generate.ts stage 7), on their own random stream:
     *   depot     a concrete yard of `radius` m off a track, levelled where within `rise` m,
     *             `clear` m from the yard and the wrecks; a shed and a hut; a truck left in front.
     *   view      `count` viewpoints, the highest points by a track or trail, `apart` m apart:
     *             a cairn `off` m from the line; found within `reach` m.
     *   oldRoad   from a track (within `reach` m, at least `shortest` m long) down to the river where no crossing is within
     *             `clear` m, no steeper than `steepest`; its wheel marks `softness`; a field gate
     *             `gateAt` m along it, `gateWidth` wide; at the bank a bridge of `width`, fallen
     *             in, and the truck that went in with it.
     */
    places: {
      depot: { radius: 22, rise: 5, clear: 220, tries: 900, softness: 0.06 },
      view: { count: 2, apart: 700, off: 10, reach: 16 },
      oldRoad: { reach: 750, clear: 50, shortest: 20, fromYard: 260, steepest: 0.26, softness: 0.3, gateAt: 8, gateWidth: 4.2, width: 4, limit: 7.5 },
    },
    /** (W4) The old camp (the military base's country): `on`; an apron of `radius` m beside a track, levelled where the ground is within `rise` m, `fromYard` m or more from the yard, `huts` round it; its concrete's softness. */
    camp: { on: false, radius: 34, rise: 6, fromYard: 260, huts: 6, softness: 0.04, tries: 900 },
    /**
     * (W4) The sea (the coastal country's): `on`; the estate's east edge (where the river runs
     * out) is a shore: over the last `band` m (all of it by `full` of the way across) the open ground is cut down toward `depth` m under
     * the sea's `level` (m above the estate's lowest point), the tracks kept at their height (as
     * causeways), and the yard and the trucks in trouble kept `keep` m clear; sand (`sand`
     * softness) up to `beach` m above the sea.
     */
    sea: { on: false, band: 420, full: 0.6, depth: 5, level: 1.5, keep: 60, beach: 2.5, sand: 0.45 },
    /**
     * SIDE TRAILS (generate.ts stage 6): old ways off the built tracks, never graded: two wheel
     * marks over the ground as it lies, drawn with grass between them and dashed on the map.
     *   spurs, shortcuts   how many of each, at most. A spur runs from a track out to somewhere:
     *                      a landform, a cairn on a high top, a shieling's ruin by a burn. A
     *                      shortcut crosses the neck of a long loop of a track.
     *   maxGrade .. reuseCost   how a trail's line is found, as for `track`, but it may climb
     *                      steeper and bend tighter, and fords are cheap.
     *   softFrom, softCost ground softer than `softFrom` costs `softCost` x the excess more a
     *                      metre: a trail skirts the worst bog, as a shepherd would.
     *   steepest, dig      nowhere steeper than `steepest` (rise over run): where the ground is,
     *                      the trail is dug in or banked up, but by no more than `dig` m; where it
     *                      would need more, a spur ends at the foot of the climb and a shortcut is not laid.
     *   packed             its wheel marks are this much firmer (a fraction off the softness).
     *   spur               its goal is `[min, max]` m straight from the nearest track; never within `yardClear` m of the yard.
     *   shortcut           across a loop at least `loop` m round by the track, whose ends are
     *                      `gap` m apart (a range) and at least `ratio` times as far round; laid
     *                      only if it is shorter than `saves` of the way round.
     *   clear              no bush or plantation tree is left within this of a trail (m).
     */
    trails: { spurs: 3, shortcuts: 2, maxGrade: 0.2, gradeCost: 8, maxTurnDeg: 65, turnCost: 0.35, sideCost: 2, fordCost: 40, fordClear: 28, reuseCost: 3000, softFrom: 0.5, softCost: 6, steepest: 0.3, dig: 2.2, packed: 0.15, spur: [150, 900], yardClear: 150, shortcut: { loop: 400, gap: [80, 320], ratio: 3, saves: 0.6 }, clear: 3 },
    bushes: { byTracks: 5200, off: [5.5, 42], byWater: 1800, bank: [2.5, 11] },
        /** The second truck, abandoned: she stands on the hill track `lostFromEnd` m short of its top end; the map's pencilled ring is `lostRing` m across and is put up to `lostOff` m off her. The game ends when she is stopped within `homeRadius` m of where the first one stood. How she is found differs with the estate (plan step D3): on the track; in an old byre `byreOff` m to one side of it, nose out; or `bushOff` m off it with `bushes` bushes and `saplings` young trees grown up round her. */
    lost: { fromEnd: 26, ring: 260, off: 90, homeRadius: 40, byreOff: 15, bushOff: 13, bushes: 16, saplings: 5 },
    /**
     * The recovery jobs (generate.ts stage 5b): two more trucks in trouble, each to be got out
     * and brought home to the yard. The map has a pencilled ring `ring` m across for each, put
     * up to `off` m off her.
     *   bog     one drove off a valley road into a bog and is down to her axles: she stands
     *           `off` m from the road in a pocket of bog `radius` m across (softness
     *           `softness` in its middle), at least `fromYard` m from the yard, on ground no
     *           steeper than `slope`. Winch trees stand on the firm ground between her and the road.
     *   rolled  one went off the hill track beyond the far gate and lies on her side `off` m
     *           below it, where the ground falls `drop` m (least, most) in that distance,
     *           at least `clear` m beyond the gate and short of the track's end.
     */
    // (`tank`, run 4 H2: a TANK left out on open ground, well off every built way: between `off` m of the nearest, `fromYard` m or more from the yard, on ground no steeper than `slope`, `clear` m from the other jobs; found by trying `tries` places on a random stream of its own, so nothing else on the estate moves.)
    jobs: { tank: { off: [90, 260], fromYard: 400, slope: 0.1, clear: 150, tries: 800 }, ring: 200, off: 60, bog: { off: 21, radius: 11, softness: 0.97, fromYard: 220, slope: 0.09 }, rolled: { off: 11, drop: [1.6, 5.5], clear: 70 } },
    /**
     * THE BARN (sim/barn.ts): the home base on a made estate, an open-fronted steel barn on a
     * level pad beside the road through the yard, its front `gap` m from the road's middle line,
     * `width` m along the road and `depth` m back, eaves `eaves` m and ridge `ridge` m up; the pad
     * blends into the hill over `margin` m. Inside, `bays` places for trucks side by side
     * `bayWidth` m apart, each truck's middle `bayIn` m in from the open front, nose out; more
     * stand in the yard in front of it. Along the back wall: the equipment shelves, the bench,
     * the shop board, and the pallets where ordered parts arrive.
     */
    barn: {
      gap: 4.6, width: 26, depth: 15, eaves: 4.6, ridge: 6.2, margin: 5, bays: 4, bayWidth: 5.6, bayIn: 4.0,
      /**
       * THE INSPECTION PIT (change set 284; owner, 27 Nov 2026: "a pit in the shed garage"; world/pit.ts).
       * A walk-in pit down the middle of bay `bay`, so a truck parked over it can be worked on from
       * underneath standing up. In the barn's own frame: from `from` to `to` m back from the barn's
       * middle (+ toward the back wall; the open front is at -depth / 2), `width` m across, `depth` m
       * deep below the slab; `steps` treads `run` m long at its back end climb out, each the same
       * rise. It is narrower than any truck's track, so her wheels straddle it; driven in crooked, a
       * wheel drops in (a plank across it carries a wheel, as anywhere). Its ends are kept a 4 m grid
       * square inside the walls (the drawing hides the ground in its mouth: view/sceneryView.ts).
       * In it (feet more than `deep` m below the floor) you are kept between its walls, `body` m
       * from them, and a truck over you is not in your way. `on` false: no pit.
       */
      pit: { on: true, bay: 1, from: -3.4, to: 3.4, width: 0.75, depth: 1.65, steps: 5, run: 0.3, deep: 0.9, body: 0.22, rim: 0.12 },
    },
    /**
     * THE LONG ROUTE (world/generate.ts, where `on`; docs/long-map-audit.md). The route is
     * designed first and the ground fitted to it:
     *   legs, legLength, legGap   the glen's axis: `legs` straights `legLength` m long (a range),
     *                `legGap` m apart, joined by half-circle bends; each wanders `wiggle` m to
     *                either side over `wiggleLength` m. Half the seeds turn it end for end.
     *   grade        how the glen's floor climbs along the axis (rise over run, each a range):
     *                `glen` up the home glen (to `climbFrom` of the way), `climb` up to the upper
     *                glen (to `climbTo`), `upper` to the pass (at `pass` of the way), `down` beyond.
     *   river        water runs on the axis from the start to `river[0]` of the way (its source)
     *                and again from `river[1]` to the end: one river each side of the pass.
     *                (The ground is fitted on a 25 m grid, so a floor is level to about 25 m short of the half-width given.)
     *   wall         beyond the floor the glen's sides rise `height` m (a range, by the place)
     *                in `run` m: steeper than a truck can cross or climb.
     *   trackOff     the track runs this far from the river (m); `startOff` and `startWide`:
     *                further, and the floor wider, round the yard (room for the barn).
     *   gate         a rock bar: the floor `wide` m to each side there; a lane leaves the
     *                track's line over `lead` m; the bar is `bar` m high (a range), `length` m
     *                thick, its faces `barRun` m from foot to top; a notch `lane` m to each
     *                side of a lane's middle; `apart`: lanes' middles this far apart.
     *   bog          a lane's wallow: `length` m and `softness` (each: easiest, hardest), `dip` m
     *                deep; anchor trees `beyond` m past each end, and along it every `every` m.
     *   ford         a lane out over the river and back: `extra` m deeper than `water.ford` (easiest, hardest).
     *   rocks        a lane over the bar: up `share` of its height at `grade` (easiest,
     *                hardest) in steps `step` m high, boulders `rock` (radius) beside it.
     *   ledge        a lane across the bar's face: `cross` fall across it (rise over run:
     *                easiest, hardest), `half` m to each side of its middle, `share` of the bar's height up.
     *   crossing     where the track changes bank: the shallow line crosses over `long` m of
     *                the glen, the deep line over `short` m, `deep` m of water on it (easiest, hardest).
     *   gully        a washout: `depth` m (easiest, hardest), its floor `floor` m to each side;
     *                the built line's sides at `easy` (rise over run), everywhere else `steep`; its floor's `softness`.
     *   gates        the gates in order: what, where along the axis (a share, moved up to
     *                `jitter` by the seed), and for a bar its lanes (the first is the built track's).
     *   endGate      the far gate stands this far short of the route's end (m).
     */
    long: {
      on: false,
      legs: 4,
      legLength: [1760, 1840],
      legGap: [690, 710],
      wiggle: [25, 55],
      wiggleLength: [420, 700],
      grade: { glen: [0.01, 0.015], climb: [0.035, 0.045], upper: [0.014, 0.02], down: [0.02, 0.026], climbFrom: 0.19, climbTo: 0.29 },
      pass: 0.69,
      river: [0.45, 0.8],
      wall: { height: [56, 70], run: 42 },
      trackOff: 22,
      startOff: 44,
      startWide: 92,
      gate: { wide: 86, lead: 70, bar: [6.5, 8.5], length: [50, 70], barRun: 7, lane: 3.6, apart: 26 },
      bog: { length: [26, 50], softness: [0.85, 1], dip: 0.6, beyond: 6, every: 14 },
      ford: { extra: [0, 0.22] },
      rocks: { share: 0.75, grade: [0.13, 0.19], step: 0.6, rock: [0.45, 0.8] },
      ledge: { cross: [0.2, 0.3], half: 3, share: 0.45 },
      crossing: { long: 96, short: 26, deep: [0.6, 0.8] },
      gully: { depth: [2.6, 3.8], floor: 3, easy: 0.14, steep: 0.5, softness: 0.6 },
      jitter: 0.012,
      gates: [
        { kind: 'bar', at: 0.085, lanes: ['bog', 'ford'] },
        { kind: 'crossing', at: 0.135, lanes: [] },
        { kind: 'bar', at: 0.23, lanes: ['rocks', 'bog'] },
        { kind: 'gully', at: 0.57, lanes: [] },
        { kind: 'bar', at: 0.66, lanes: ['bog', 'rocks'] },
        { kind: 'bar', at: 0.87, lanes: ['ledge', 'ford'] },
      ] as { kind: 'bar' | 'crossing' | 'gully'; at: number; lanes: string[] }[],
      endGate: 60,
      /**
       * THE SIDE BRANCHES, each a small glen of its own off the main one (its floor `wide` m to each side, `mouth` where it meets the main glen):
       *   dead   a dead end with a wreck at its head: it leaves the track at `at` of the way
       *          (moved up to `jitter`), `length` m long, climbing at `grade`, bending `lean` rad at most.
       *   loop   a shortcut over the ridge from `at` of the way to the next leg, with a gate of
       *          its own: a STAIR of rock steps (`step` m high) over the middle `stair` of its
       *          length (from, to: shares), which takes `share` of its whole climb.
       */
      dead: { at: 0.05, length: [290, 350], grade: 0.08, lean: 0.5, wide: 16, head: 38, mouth: 34 },
      /** (`hard`: the branch too hard for the starting truck: off the track at `at` of the way, straight across the river by a ford `depth` m deep (over the Scout's air intake, under the Ranger's), and `length` m up the far side to an old depot.) */
      hard: { on: true, at: 0.925, length: [240, 285], grade: 0.07, lean: 0.5, wide: 16, head: 38, mouth: 34, depth: 1.16 },
      loop: { at: 0.155, sway: 30, wide: 9, mouth: 34, stair: [0.3, 0.62], share: 0.72, step: 0.6 },
    },
    layout: { yard: 14, yardRadius: 15, benchAt: 8, benchSide: -8.5, gate: 46, soft: [0.34, 0.43], softness: 0.58, bog: 0.72, bogLength: 38, bogSoftness: 0.9 },
    softness: { firm: 0.3, patch: 0.07, flat: 0.1, flatSlope: 0.14, dip: 0.55, dipDepth: 1.6, dipAcross: 70, verge: 0.22, burn: 0.72, burnBank: 7, ford: 0.5 },
    anchors: { every: 46, off: 6.4 },
    /** (`cover`: the share of the ground near the tracks left WITHOUT plantation; `treeLine`: none above this share of the highest ground.) */
    trees: { spacing: 11, within: 110, clear: 9, yardClear: 24, block: 260, cover: 0.42, treeLine: 1 },
  },

  /**
   * Voice between the players (net/voice.ts; Workboat World's numbers). Each voice is heard:
   *   near (proximity)       from their head, in 3D: full within `nearFull` m, fading to
   *                          nothing at `nearMax` (a voice across the yard, not across the hill)
   *   VHF (one channel)      while they press to talk on their handheld, heard by everyone
   *                          within `radioRange` metres through the radio: no direction, cut
   *                          down to the radio's narrow band (`radioLowHz`..`radioHighHz`) and
   *                          a little overdriven (`radioDrive`). The hill between you is not
   *                          modelled. Past `staticFrom` of the range a hiss comes up, to
   *                          `staticMax` at the edge. A radio that's transmitting hears nobody.
   *   squelchS / squelchGain the short burst of noise as a transmission starts and ends.
   *   retryS                 a call that failed is tried again after this (s).
   *   answerS                a call with no voice coming after this (s) is dropped and tried again.
   */
  voice: {
    nearFull: 2,
    nearMax: 22,
    radioRange: 5000,
    radioLowHz: 350,
    radioHighHz: 2800,
    radioDrive: 3,
    radioGain: 0.9,
    staticFrom: 0.6,
    staticMax: 0.08,
    squelchS: 0.12,
    squelchGain: 0.25,
    retryS: 5,
    answerS: 8,
    /** Your own handset's talk button (audio/handsetAudio.ts): the switch's click and the squelch burst after it. */
    handset: { clickHz: 2200, clickGain: 0.5, squelchS: 0.09, squelchGain: 0.18 },
  },
  /**
   * The handheld VHF everyone carries with voice chat on (player/radioHandset.ts). VR: clipped
   * high on your left shoulder at `shoulder` (metres from your head: right, up, forward, turned
   * with your heading); grip it within `grabRange` (m) to take it, hold the trigger to talk,
   * let go and it clips back on. You can't see it there, so a free hand coming within reach
   * gets a short tick in the controller (`nearPulse`: strength 0..1, ms). Desktop: hold B to talk.
   */
  radio: {
    shoulder: [-0.19, -0.2, -0.04] as [number, number, number],
    grabRange: 0.18,
    nearPulse: [0.3, 18] as [number, number],
    onAvatar: [-0.16, -0.06, -0.1] as [number, number, number],
  },
  /**
   * The paper map (view/paperMap.ts), pinned up in the shed and tucked into the dash's rail.
   *   pixels    the printed square's side (the picture is made once, at the start).
   *   contour   metres between contour lines (every fifth is heavier); `tintTop`: the height at which the land's tint is at its brownest.
   *   wetFrom   ground softer than this is tinted blue, more the softer.
   *   mark      the "you are here" arrow's length, as a fraction of the sheet's side.
   *   shed, cab the two sheets' sizes (m). `hold`: on desktop the sheet held up to read is this far from your eyes and this big (m).
   */
  /**
   * THE WORKSHOP SHEETS (view/workshopGuide.ts; owner, 21 Nov 2026): one printed sheet for each
   * big job, `width` m wide and `aspect` times as tall, `pixels` across as printed; hung in a row
   * `spacing` m apart (each step's picture `icon` px square), their middles `height` m above the floor: on the barn's right-hand side
   * wall (`barnWall`: how far back from the barn's middle the row's middle is), or on a place with
   * no barn on a board of its own beside the workbench (`byBench`: m behind it, m to its right as
   * you face it). Desktop: looked at from within `reach` m, a click takes one down to read, held
   * `hold.distance` m before the eyes, `hold.size` m wide.
   */
  guide: { width: 0.9, aspect: 1.414, pixels: 1024, icon: 150, spacing: 1.0, height: 1.6, barnWall: 0, byBench: [0.8, 12] as [number, number], reach: 3.5, hold: { distance: 0.5, size: 0.5 } },
  // (`hand`: the size of the map you carry in VR, m.)
  map: { pixels: 1536, contour: 20, tintTop: 340, wetFrom: 0.45, shed: 1.25, cab: 0.4, hand: 0.42, hold: { distance: 0.5, size: 0.62 }, mark: 0.013 },
    /**
     * (The rut picture, view/ruts.ts.) Besides depth and wetness, any mark at all shows as at
     * least `mark` dark once `markDepth` m deep (a flattened track through grass), and from
     * `torn[0]` m deep to `torn[1]` the ground shows `earth` (turf torn up: bare soil).
     */
    ruts: { size: 512, span: 64, from: 0.12, darkest: 0.6, mark: 0.32, markDepth: 0.012, torn: [0.025, 0.06] as [number, number], earth: 0x5a4632 },
  /**
   * The dig map (sim/dig.ts): the ground remembers where wheels have pressed it down, so ruts
   * stay, are run in again, hold the wheels and leave a ridge between them.
   *   cell      its grid (m). It must equal the rut picture's (`ruts.span` / `ruts.size`), which is a copy of it.
   *   tile      points along a tile's side (a tile is made the first time a wheel enters it).
   *   unit      one step of depth (m): a byte holds 255 of them, which must cover `truck.mud.maxSink`.
   *   tread     half the width a tyre presses (m).
   *   from      sinkage less than this leaves no mark (m): firm ground keeps no ruts, and costs no memory.
   *   ahead     a wheel reads the ground this far in front of itself (m), where it has not yet pressed.
   *   churnFrom, churnFull
   *             COMPACTED OR CHURNED. Ground pressed once carries the next wheel at the rut's
   *             floor without ploughing again, so a second pass (and the rear wheels in the
   *             fronts' ruts) meets less drag: that holds up to softness `churnFrom`. From
   *             there to `churnFull` the benefit falls away to nothing: a bog is stirred to
   *             soup, not compacted, and its ruts only make her sit lower.
   *   slump     and a bog's rut slumps back behind the wheel: only (1 - `slump`) of the depth is kept.
   *   compact, compactDepth
   *             Pressed ground is firmer too: in a rut `compactDepth` m deep or more the tyre
   *             feels the softness less by this fraction (more grip, less digging in). Not in bog, as above.
   *   hold, holdMax
   *             A RUT HOLDS THE WHEEL: across the wheel, the ground's slope into the rut
   *             (depth's change per metre) x `hold` x the wheel's load pushes it toward the
   *             deeper side, up to `holdMax` of its load. She tramlines, and has to be steered out.
   */
  dig: {
    cell: 0.125,
    tile: 64,
    unit: 0.002,
    tread: 0.18,
    from: 0.008,
    ahead: 0.55,
    churnFrom: 0.6,
    churnFull: 0.85,
    slump: 0.6,
    compact: 0.3,
    compactDepth: 0.08,
    hold: 0.6,
    holdMax: 0.22,
    /**
     * MUD PUSHED UP beside a rut: in a band `bermWidth` m wide outside the tread the ground
     * is raised by up to `berm` of the rut's depth (drawn, and felt by the chassis and your
     * feet; the wheels' own reckoning is on the pressed depth alone).
     */
    berm: 0.3,
    bermWidth: 0.25,
    /** At most this many 8 m tiles are kept (8 KB each: 1000 is 8 MB, about 8 km of ruts); past it the longest untouched weathers away. */
    maxTiles: 1000,
    /** Your feet follow the ruts and the mud beside them, eased over this many seconds (0: feet stay on the surveyed ground). */
    feetEase: 0.15,
    /**
     * WATER in a bog's ruts (drawn only): where the ground is soft enough to churn
     * (`churnFrom`..`churnFull`) a rut this dark in the rut picture (0..1) and darker shows as standing water.
     */
    waterFrom: 0.5,
    waterFull: 0.8,
    /**
     * The ground patch (view/groundPatch.ts): ruts as real shapes round where you are.
     *   on     false: ruts are only the picture, as before it (saves the triangles).
     *   span   the patch's width (m): a multiple of `snap`. Its cost is (span / cell) squared x 2 triangles, always (20 m: 8,192; 30 m, before change set 250: 18,432).
     *   cell   its grid (m): it must divide the surveyed ground's 2.5 m. Finer: crisper rut walls, more triangles.
     *   snap   it steps to keep up with your eyes in moves of this (m): a multiple of 5 m.
     *   fade   the dug depth fades to nothing over this far in from its rim (m), so the rim meets the surveyed ground.
     *   drop   the surveyed ground's own points under the patch are dropped this far out of the way (m): more than any rut's depth.
     */
    // (`budget`: ms a frame spent making the patch's next place as you move, change set 230: it is drawn where it was until the next is ready.)
    patch: { on: true, span: 20, cell: 0.3125, snap: 5, fade: 3, drop: 1.2, budget: 1 },
  },
  /**
   * Tools and supplies (sim/items.ts, app/toolkit.ts).
   *   cans      litres in the jerry can of diesel, the can of water and the can of engine oil,
   *             and how fast each pours (litres a second). `radiator` and `sump`: litres that
   *             fill the radiator, and that take the oil from empty to the full mark.
   *   bench     where the workbench stands (x, z, and its heading), beside where she is found.
   *   reach     how near a hand must be to take a thing (m); `fitReach`: how near the open
   *             locker the booster pack or the charged batteries must be let go to go on;
   *             `pourReach`: how near above an open filler a can's spout must be.
   *   pourTilt  a can pours when tipped past this (degrees from upright).
   *   spanner   its jaws within `reach` m of the bleed screw, a turn of the wrist of `turnDeg`
   *             opens or shuts it. `sprayReach`: the oil can's nozzle to the stop lever.
   *   backpack  VR: a grip squeezed with the hand behind the head (`behind` m back of the
   *             eyes, no lower than `below` m under them) opens the tools `ahead` m in front
   *             of you, `spread` m apart; they close again after `open` s.
   *   boosterSlipSpeed  she drives off with the booster's leads on: above this (m/s) they pull off.
   */
  tools: {
    cans: { jerry: 20, water: 10, engineOil: 5, pour: { jerry: 2.5, water: 1.2, engineOil: 0.5 }, radiator: 18, sump: 12 },
    reach: 0.22,
    fitReach: 0.6,
    pourReach: 0.3,
    pourTilt: 55,
    spanner: { reach: 0.1, turnDeg: 45 },
    /**
     * WHERE THE THING IN YOUR HAND GOES (change set 231; app/workSpots.ts, view/workSpotsView.ts):
     * with a tool or a can in hand, every place on the truck beside you that it works at is ringed
     * (seen through her), and the first of each kind tagged with its name and what to do there.
     * `near`: shown for places within this of your eyes (m); `ring`: the ring's radius at 1.5 m
     * (m; it grows with distance), `pulse` how much it breathes, `beat` how often (a second);
     * `faint`: its opacity where something is shut over it; `tag`: the tag's height at 1.5 m (m);
     * `aimDeg`: desktop, a place within this of your look is named on the line at the bottom.
     */
    spots: { near: 3.5, ring: 0.04, pulse: 0.25, beat: 0.8, faint: 0.4, tag: 0.085, aimDeg: 6, colour: 0x6fe0c8 },
    sprayReach: 0.2,
    // (`rowUp`: the backpack's things hang in two rows, the first this far (m) over the second: change set 270.)
    backpack: { behind: 0.05, below: 0.25, ahead: 0.5, spread: 0.2, open: 12, rowUp: 0.2 },
    boosterSlipSpeed: 1.5,
    /** The foot pump: a tyre's pressure gained per second of pumping on desktop (0 flat .. 1 right), and per stroke of the trigger in VR; how near its hose must be to the wheel (VR, m). */
    pump: { perSecond: 0.11, perStroke: 0.07, reach: 0.5 },
    /** Desktop, on foot: the mouse wheel takes the next tool once it has turned `notch` (the browser's wheel units: one click of a mouse's wheel is about 100) and not more often than every `every` s (a touchpad's flick sends many). */
    wheel: { notch: 50, every: 0.15 },
    /**
     * HOW THE TOOLS MOVE AS THEY WORK (drawn and heard only: none of it changes what a tool does
     * to the truck; docs/TOOLS_REVIEW.md stage T2). Times in seconds, angles in degrees.
     *   spanner      each pull of the spanner on a bolt: `pull` s through `arcDeg` (the bolt head
     *                turns with it), then `back` s to swing back and seat again with a clink. On
     *                desktop the tool swings about its jaws by the whole arc; in VR, where your
     *                hand holds it, by `vrArcDeg` about the handle. A bolt on a truck older than
     *                `squealFrom` (her decay's age, 0..1) squeals on each pull, louder the older.
     *   screwdriver  a twist of `twistDeg` over `twist` s, then a re-grip of `regrip` s.
     *   bolt         a bolt (screw) rises `lift` (`screwLift`) m out of its hole as it is undone,
     *                and when it is free, falls away for `fall` s.
     *   needle       the meter's needle and the pump's gauge: a spring of `hz` cycles a second
     *                and `zeta` of critical damping (below 1 it swings past and settles).
     *   pump         desktop: a stroke every `beat` s while you hold the click; each stroke
     *                takes `down` s to tread and the rest to spring back. The gauge's needle is
     *                knocked `kick` (of full scale, a second) by each stroke. `ground`: on
     *                desktop the pump is set down this far from the valve while you pump.
     *   oil          a squirt is `drops` drops, `flight` s in the air; the lever stays wet for
     *                `wetFor` s after it is oiled, dripping every `drip` s.
     *   canTilt      desktop: the time a can takes to tip to pour (a time constant, s).
     *   takeOut, putAway  desktop: a tool coming up into view, going down out of it (s).
     */
    motion: {
      spanner: { pull: 0.42, back: 0.22, arcDeg: 38, vrArcDeg: 8, squealFrom: 0.45 },
      screwdriver: { twist: 0.34, regrip: 0.18, twistDeg: 100 },
      bolt: { lift: 0.016, screwLift: 0.007, fall: 0.7 },
      needle: { hz: 2.2, zeta: 0.32 },
      pump: { beat: 0.75, down: 0.2, kick: 1.6, ground: 0.5 },
      oil: { drops: 9, flight: 0.22, wetFor: 90, drip: 1.8 },
      canTilt: 0.12,
      takeOut: 0.3,
      putAway: 0.16,
      /**
       * Desktop: THE TOOL REACHES OUT TO THE WORK (change set 298; owner, 28 Nov 2026: "the tool
       * actually stretches out, or your arm stretches out to bring the tool in contact"). While the
       * click works a restoration tool (brush, grinder, welder, hammer, primer, paint, filler) on a
       * part, the tool in your hand is drawn out on a stretching arm until its working end is on the
       * spot you look at, and springs back when you let go. Drawing only: the work is as before.
       * `outHz` / `backHz`: the spring's speed going out and coming back (Hz); `zeta` its damping
       * (under 1 overshoots: the rubber band); `touch`: how far off the surface the working end stops
       * (m); `spray`: a can's nozzle stands this far back (m); `shoulder`: where the arm starts, in
       * the camera's frame (m: right, up, back); `sleeve`: its colour; `thick`: its radius at the
       * shoulder and wrist (m), thinned as it stretches down to `thin` of that; `showFrom`: the arm is
       * drawn once the tool is this far out of its rest place (m).
       */
      reach: { outHz: 3.2, backHz: 2.2, zeta: 0.45, touch: 0.01, spray: 0.18, shoulder: [0.24, -0.42, 0.05] as [number, number, number], sleeve: 0x3c4a3a, thick: [0.042, 0.03] as [number, number], thin: 0.45, showFrom: 0.04 },
    },
  },
  /**
   * THE RECOVERY KIT (sim/kit.ts; the owner's brief, Nov 2026): gear carried on the truck for
   * getting her, or a mate's, unstuck. Every piece has a real `mass` (kg).
   *
   * `perTruck`: what each player's truck carries. `reach`: how near a hand must be to take a
   * piece (VR, m); `look`: how far off you can click one (desktop, m). `stowReach`: let go
   * within this of where the kit is stowed on a truck, a piece is put back on her (m).
   *
   * PLANKS. A plank on the ground is a firm strip: a wheel on it rides on its top, grips
   * wood (`mu`, against the tyre's own on firm ground) and does not dig. It lies on the
   * ground as it is, ruts and all, and SPANS a hollow between its ends: that is how a pair
   * bridges a ditch.
   *   Sinking: it spreads a wheel's load over far more ground than the tyre, so it settles
   *   only `spread` of what the tyre would there, and on soft ground creeps further down at
   *   `creep` m per second of standing load times the softness, to at most `maxSink`.
   *   Cracking: lying on the ground it takes `groundLoad` N from one wheel; spanning a gap
   *   deeper than `gap` m under the wheel, only `bridgeLoad`. Over that it loses `crackRate`
   *   of its strength per second for each time over (twice the limit: gone in 1/crackRate s);
   *   above `fatigueFrom` of the limit it tires at `fatigue` per second. At nothing it
   *   breaks, and a broken plank holds nothing up.
   *   `snap`: let go within this of a wheel (m), it is wedged against that tyre, in line with
   *   the truck, `tuck` m of it under the tyre's edge.
   *
   * THE SHOVEL. A stroke takes a spadeful out of the ground at the blade (the dig map,
   * sim/dig.ts: `depth` m at the middle of a round patch `radius` m across, first off any
   * mud pushed up there); the spadeful is then thrown, and lands as a heap of the same
   * shape (first filling any rut there). One stroke each `stroke` s. `digReach`,
   * `throwReach`: how far from you (desktop, m). `blade`: how far along the shovel its blade
   * is from the hand (VR, m).
   *
   * THE TREE STRAP AND SNATCH BLOCK. The strap goes round a tree or a post, with a pulley (the
   * block) on it. The winch cable passed through the block runs fairlead - block - hook, at
   * one tension all along (sim/winch.ts). Hooked back onto your own truck, two lines pull
   * her: twice the pull at half the speed. Hooked onto something else, the pull comes from
   * round the corner. The block, and so the strap, carries both lines' pull added as
   * vectors: twice the line pull when they lie side by side, less as the angle between them
   * opens. Over `rating` N (less as it wears, down to `worn` of it) the strap parts. Above
   * `fatigueFrom` of that it wears at `fray` per second. `reeveReach`: how near the hook
   * must be to the block to pass the cable through (m). `rigReach`: how near an anchor the
   * strap must be let go to go round it (VR, m).
   *
   * THE KINETIC ROPE. A stretchy rope between two trucks' tow hooks, `length` m slack. It
   * pulls only when stretched: `stiffness` N per m of stretch, and `damping` (N per m/s)
   * takes some of the bounce out. A run-up stores the towing truck's motion in the rope and
   * gives it to the stuck one as a long pull far above what her tyres could give. It
   * breaks at `strength` N (less as it frays, down to `worn` of it); above `frayFrom` of
   * that it frays at `fray` per second times how hard it is pulled. With seven tonnes
   * against a truck that will not move, about 3 m/s of run-up gives 40 kN, 5 m/s 70 kN
   * (and frays it), and 5.5 m/s (20 km/h) breaks a new rope; against one that rolls after
   * her it takes about half as much speed again.
   * `hookReach`: how near a tow hook the rope's end must be to go on (VR, m).
   */
  /**
   * The inventory (sim/items.ts `packItem`, app/inventory.ts; owner, 20 Nov 2026; sizes and
   * weights, 22 Nov 2026, docs/CONTROLS_PLAN.md 11 to 15: "you shouldn't be able to carry
   * everything ... slots based on size and weight").
   *   hotbar   the keys of the hot bar on desktop: the BELT. A key holds a backpack tool or a
   *            SMALL thing. 1 is not one of them: it empties your hands; 4 is the drone's
   *            (change set 281, the owner: "one doesn't empty your hand").
   *   packKg   what the backpack takes (kg), small and medium things; LARGE things are carried
   *            in the hands only, one at a time, and put away are set down at your feet.
   *   kinds    each thing's size and its weight empty (kg): its real one, near enough. A can's
   *            contents add `density` kg a litre (diesel, water, oil).
   *   heavyKg  over this much in your hands (kg) you walk at `heavyPace` of your speed and
   *            cannot run or jump; a full jerry can is about 21 kg. Null: nothing you carry
   *            slows you (change set 270, the owner: "I don't want that any of them slow down
   *            the player"). (Pushing a generator or a workshop crane still goes at their pace.)
   */
  inventory: {
    /**
     * The five categories' colours (docs/RESCUE_KIT_EASE_PLAN.md 6.2, I4, change set 219): the barn's
     * shelf tags and section signs, and the Tab panel's headings, so a thing's colour says what it is
     * for wherever you meet it. `kit` the recovery kit (yellow, as the old recovery tags), `tool` the
     * hand tools on your belt, `supply` what is used up (as the old repair tags), `equipment` the heavy
     * things kept on a truck, `part` what goes on a truck (as the old restoration tags).
     */
    colours: { kit: '#e8c34a', tool: '#a8cf86', supply: '#ece4cb', equipment: '#e59a52', part: '#b9cfe0' } as Record<'kit' | 'tool' | 'supply' | 'equipment' | 'part', string>,
    hotbar: ['Digit2', 'Digit3', 'Digit5', 'Digit6', 'Digit7', 'Digit8', 'Digit9', 'Digit0'],
    packKg: 15,
    /**
     * STOWAGE on a truck (change set 270; view/itemsView.ts `holdsOf`, `stowLayout`): her lockers and
     * her store floor are cut into cells `cell` m a side, and a thing takes the cells its drawn box
     * takes, `gap` m clear of its neighbours and the walls. `headroom`: how tall a thing may stand on
     * her store floor (m): inside a closed body, up to her roof; on an open bed or deck, `default`.
     */
    stow: { cell: 0.05, gap: 0.01, headroom: { default: 1.5, scout: 1.0, wayfarer: 0.95 } as Record<string, number> },
    heavyKg: null as number | null,
    heavyPace: 0.7,
    density: { jerry: 0.84, water: 1, engineOil: 0.9, drainPan: 0.9, jetsuit: 0.84 } as Record<string, number>,
    kinds: {
      multimeter: { size: 'small', kg: 0.5 },
      spanner: { size: 'small', kg: 0.4 },
      oilcan: { size: 'small', kg: 0.5 },
      pump: { size: 'medium', kg: 2.2 },
      screwdriver: { size: 'small', kg: 0.2 },
      gauge: { size: 'small', kg: 0.8 },
      tester: { size: 'small', kg: 0.2 },
      tyreGauge: { size: 'small', kg: 0.2 },
      booster: { size: 'large', kg: 9 },
      batteries: { size: 'large', kg: 50 },
      jerry: { size: 'large', kg: 4 },
      water: { size: 'large', kg: 1.5 },
      engineOil: { size: 'medium', kg: 0.5 },
      drainPan: { size: 'large', kg: 2.5 },
      oilFilter: { size: 'small', kg: 0.6 },
      spray: { size: 'small', kg: 0.4 },
      jack: { size: 'large', kg: 12 },
      brush: { size: 'small', kg: 0.3 },
      primer: { size: 'small', kg: 0.5 },
      paint: { size: 'small', kg: 0.5 },
      grinder: { size: 'medium', kg: 2.5 },
      welder: { size: 'large', kg: 16 },
      hammer: { size: 'small', kg: 1.5 },
      lance: { size: 'large', kg: 2 },
      charger: { size: 'large', kg: 9 },
      lamp: { size: 'large', kg: 6 },
      patchKit: { size: 'small', kg: 0.4 },
      kitStarter: { size: 'small', kg: 0.8 },
      kitCarb: { size: 'small', kg: 0.4 },
      kitDistributor: { size: 'small', kg: 0.3 },
      kitRadiator: { size: 'medium', kg: 6 },
      kitEngine: { size: 'large', kg: 12 },
      link: { size: 'medium', kg: 8 },
      // (The jet suit, dry: CONFIG.jetSuit. Its diesel is weighed by `density`.)
      jetsuit: { size: 'large', kg: 28 },
    } as Record<string, { size: 'small' | 'medium' | 'large'; kg: number }>,
  },
  /**
   * The laser pointer's tags (sim/tags.ts, view/tagView.ts; owner, 19 Nov 2026). Held (VR: the
   * right controller's A; desktop: T on foot), a beam shows where it points, up to `range` m;
   * let go (VR) or pressed (desktop), the place is tagged for everyone for `life` s. Up to
   * `perPlayer` each; tagging within `clear` m of one of your own takes it away. Each player's
   * tags are in one of `colours`, by the order they joined. `pin`: the marker's height (m).
   */
  tags: { range: 80, life: 120, perPlayer: 3, clear: 1.5, pin: 1.6, colours: [0xff5a36, 0x3fb4ff, 0xffd23a, 0x7ee05a, 0xd77bff, 0xffffff] },
  /**
   * THE PLAN BOARD (docs/PLAN_BOARD_PLAN.md PB1; sim/planBoard.ts, view/planBoardView.ts,
   * app/planHands.ts, app/planDesk.ts): a sheet each player rolls out at a site, a photograph of
   * it from straight above, drawn on by everyone.
   *   size        the sheet's side (m); `margin`: the strip along its foot for the VR buttons (m).
   *   shot        the photo is a DRONE's (owner: "the drone should be the camera"): one taken
   *               with its camera within `nadir` degrees of straight down is a survey shot, the
   *               ground under it, as wide as its camera sees from its height (kept within
   *               `least` to `most` m). `site`: how far (m) from a board a shot may be to go on
   *               it. `blank`: m across a board shows with no shot yet (plain paper, the grid).
   *   lay         how far (m) in front of you it may be laid; on a surface tilted more than
   *               `steep` (degrees) it goes on the ground in front of you instead, standing level
   *               on folding trestle legs `table` m high (clear of the grass).
   *   pens        the pens' colours; `width`: a line's width on the sheet (m).
   *   step        a new point only this far (m, on the ground) from the last; `most`: points in a
   *               line, `lines`: lines on a board (the oldest go); `send`: s between a drawing
   *               player's intents.
   *   grid        the photo's grid (m on the ground).
   *   photo       the photograph's pixels (square), and the height (m) it is taken from above
   *               the site's highest point.
   *   touch       VR: the controller's tip within this (m) of the sheet draws; `ray`: or its
   *               pointer on the sheet within this (m).
   *   reach       desktop: the sheet looked at within this (m) is clicked to lean over it.
   *   marks       s between redraws of the live marks (trucks, players).
   *   map         YOUR MAP rolled out from your hand on foot (change set 294, docs/MAP_FEATURE_PLAN.md M1):
   *               the barn's map table carried. `ground`: its side (m) on its legs on the ground,
   *               `on`: on a bonnet or a roof; `ghost`: the pale sheet's opacity that shows where it will lie.
   */
  /**
   * THE DRONE'S PHOTOS, IN THE GAME ONLY (sim/photos.ts, view/photoWall.ts; owner, 23 Nov 2026:
   * never saved to the device; seen at home by everyone). `most`: how many are kept (the oldest
   * go); `pixels`: each picture's width and height as drawn by each player's own game.
   * `wall`: the photo wall on the barn's back wall, high above the parts pallets: `x` across the
   * barn's frame (world/barnPlan.ts), `y` its middle's height above the floor, `cols` x `rows`
   * frames, each `w` m wide (as high as the picture's shape), `gap` m apart. Each player's game
   * draws a photo once, the moment it first hears of it, at most one a frame.
   */
  photos: {
    most: 6,
    pixels: [512, 288] as [number, number],
    wall: { x: 9.2, y: 2.55, cols: 3, rows: 2, w: 1.05, gap: 0.14 },
  },
  plan: {
    size: 0.8,
    margin: 0.09,
    shot: { nadir: 40, least: 15, most: 300 },
    site: 200,
    blank: 60,
    lay: 3,
    steep: 35,
    table: 0.75,
    pens: [0xe0352b, 0x1f6fe0, 0xf2c21b, 0x161616],
    width: 0.005,
    step: 0.25,
    most: 400,
    lines: 120,
    send: 0.08,
    grid: 10,
    photo: { pixels: 1024, above: 120 },
    touch: 0.035,
    ray: 2.5,
    reach: 3,
    marks: 0.2,
    map: { ground: 1.2, on: 0.8, ghost: 0.35 },
  },
  /**
   * The GPS on each cab's dash (change set 288; view/gpsUnit.ts), in the paper map's place (owner:
   * "like an old school navigation GPS device"): a 1990s unit's liquid crystal screen.
   *   size       its screen (m, across and up; the case is a little bigger), scaled by the cab's lettering.
   *   pixels     the screen's pixels (big and square, as a real one's).
   *   hz         redrawn this many times a second (the old screens stepped; and it is cheap); only
   *              while you are within `awake` m of her.
   *   range      metres across the screen standing still, and at `rangeSpeed` (m/s) or faster.
   *   chartCell  the map under it is printed once, this many metres a pixel; `contour` its contours (m);
   *              `budget` ms of that printing a frame until it is done.
   *   jump       moved further than this (m) between refreshes (put back at the yard): the trail starts again.
   *   trail      the way she has come: a point each `every` m, the newest `most` kept.
   *   shades     the screen's four shades, lightest first.
   */
  gps: {
    size: [0.2, 0.15] as [number, number],
    pixels: [240, 180] as [number, number],
    hz: 5,
    awake: 12,
    jump: 60,
    range: [320, 1200] as [number, number],
    rangeSpeed: 15,
    chartCell: 4,
    contour: 20,
    budget: 3,
    trail: { every: 8, most: 600 },
    shades: [0xaab58c, 0x84906a, 0x5a6444, 0x262d1c],
  },
  /**
   * THE MAP TABLE (docs/REAL_PLACES_PLAN.md R3; sim/planBoard.ts `stepPlans` makes it, view/planBoardView.ts
   * draws it, sim/routeMeasure.ts measures a line on it): the whole place printed (the paper map's own
   * picture) on a table in the barn, a plan board that nobody owns and nobody rolls up. Everyone draws on
   * it with the plan board's pens; rumours show as rings and wedges; the line chosen is measured and graded
   * for each kind of vehicle.
   *   on       made where there is a barn.
   *   size     the printed square's side on the table (m): the plan board's sheet scaled up to it.
   *   at       its middle in the barn's own frame (world/barnPlan.ts: x across, z toward the back wall).
   *   height   the table top above the barn floor (m).
   *   step     a drawn line's points at least this share of the map's span apart (the board's 0.25 m
   *            would fill a line in a hundred metres); `most` points a line.
   *   pixels   the overlay's side (the rumours, the chosen line's marks, the buttons): one picture.
   *   measure  every: the line sampled each `every` m of map; pitch: the steepest pitch measured over
   *            `pitch` m; ford: water deeper than this (m) is a ford; soft: ground softer than this
   *            (0..1, as the weather has it) counts as soft; settle: a line is measured once it has not
   *            grown for this long (s), so nothing is worked out while it is being drawn.
   *   card     the measure's card standing at the table's head (m), and its picture's width (px).
   *   colours  a rumour's ring: a project, a donor, and a wreck found.
   *   zoom     looking closely at the table on a screen (change set 288; app/planHands.ts PlanDesk,
   *            view/mapDetail.ts): most  the closest zoom (times the whole sheet); step  one wheel
   *            notch or key press zooms this many times; from  past this zoom the part in view is
   *            printed again from the ground itself; pixels  that print's width at most (px);
   *            rough  its first quick pass is this many times coarser; budget  ms of printing a
   *            frame; contours  [m a pixel or less, contour interval m], closest first (the
   *            printed sheet's own `map.contour` beyond).
   */
  mapTable: {
    on: true,
    size: 1.4,
    at: [3.0, 5.4] as [number, number],
    height: 0.82,
    step: 1 / 600,
    most: 1500,
    pixels: 1536,
    measure: { every: 4, pitch: 10, ford: 0.12, soft: 0.6, settle: 0.6 },
    card: { width: 1.15, height: 0.72, pixels: 1024 },
    colours: { project: 0xd9661a, donor: 0x3b6a8f, found: 0x2e8b3a },
    zoom: { most: 12, step: 1.4, from: 1.6, pixels: 640, rough: 4, budget: 6, contours: [[0.6, 2], [1.5, 5], [3, 10]] as [number, number][] },
  },
  /**
   * THE FIELD GENERATOR (docs/GENERATOR_PLAN.md GE1; sim/generator.ts, view/generatorModel.ts,
   * app/generatorHands.ts): an ex-army welder-set, a small single-cylinder air-cooled diesel and an
   * alternator on a wheeled frame. The machine is a loose part of kind `generator` (carried, lying,
   * on a truck's bed, on a crane's hook as any part is); its engine is modelled here:
   *   mass, price   kg; £ on the board.
   *   tank, sump    litres of diesel and of oil it holds; `oilLow`: a share of the sump below which
   *                 its low-oil switch stops it after `oilTrip` s of running.
   *   inertia       the flywheel and crank (kg m2).
   *   governed      the speed its governor holds (rpm); `gain`: the rack per rpm short of it.
   *   torque        the crank's torque at full rack, firing (N m: about 7.5 kW at 3000).
   *   friction      [a, b]: friction a + b * rpm (N m), always.
   *   compression   the drag of compressing its cylinder (N m) while it does not fire and the
   *                 decompressor is shut: a hand cannot turn it fast against that.
   *   fireFrom      it fires only turning faster than this (rpm): the charge must be hot enough.
   *   fuelFull      litres a second at full rack and governed speed (sfc about 250 g/kWh).
   *   lineFill      the line's share filled a second from the tank (it is gravity-fed); `lineLitres`
   *                 what the line holds (it empties into the engine once the tank is dry).
   *   cord          the pull-start: its pulley's `radius` (m), the cord's `length` (m), the most a
   *                 pulling hand drives it (`force`, N), how fast the recoil winds it back (m/s),
   *                 and at what share of its length the decompressor drops (`release`).
   *   volts         what it gives at governed speed (V), only above `excite` rpm.
   */
  generator: {
    mass: 115,
    price: 1350,
    tank: 12,
    sump: 1.6,
    oilLow: 0.35,
    oilTrip: 3,
    inertia: 0.08,
    governed: 3000,
    gain: 0.004,
    torque: 24,
    friction: [1.6, 0.0011] as [number, number],
    compression: 15,
    fireFrom: 200,
    fuelFull: 0.0006,
    lineFill: 0.4,
    lineLitres: 0.03,
    cord: { radius: 0.05, length: 0.9, force: 380, recoil: 2.5, release: 0.7 },
    volts: 230,
    excite: 1500,
    /**
     * Pushing it on its wheels (app: your walking pace while it is in your hands): its wheels' rolling
     * resistance is `roll` of its weight on firm ground, plus `sink` of its weight for each unit of the
     * ground's softness (its narrow wheels cut in); a person pushes it with up to `push` N and `power` W.
     * Your pace is what that power drives against that resistance, at most your walk; none once the
     * resistance is more than you can push.
     */
    wheels: { roll: 0.05, sink: 0.55, push: 320, power: 220 },
    /**
     * GE2, POWER FROM IT (docs/GENERATOR_PLAN.md): a power tool's `lead` (m) plugs into one of its two
     * sockets; carried further than that, it pulls out. A tool draws `watts` while it works; the draw is
     * a load on the crank (power over its turning speed), so the governor opens the rack, the revs sag
     * and the smoke darkens. THE BREAKER is a heat model: its heat goes toward (draw / `rated`)^2 with
     * time constant `tau` s and trips it at 1; pushed back in once cooled below `reset`.
     * THE WELDER (`weld`): out of the workshop it works only on a generator giving at least `minVolts`;
     * its arc lays the patch at (volts / `volts`)^2 of its rate.
     */
    lead: 15,
    breaker: { rated: 3500, tau: 20, reset: 0.8 },
    weld: { watts: 4200, minVolts: 150 },
    /**
     * GE2, THE BATTERY CHARGER: clamped on a truck's batteries (her battery locker open, as the booster
     * pack) with its lead in a running generator, it puts `rate` of a full charge back a second at the
     * generator's full volts (by (volts / volts)^2), up to what her batteries can hold, drawing `watts`;
     * nothing below `minVolts`. (Flat to full in about three minutes: quicker than a real one, so it is
     * worth doing in play.)
     */
    charger: { watts: 600, rate: 0.006, minVolts: 150 },
    /**
     * GE2, THE WORK LAMP: put down on the ground with its lead in a running generator, it lights at
     * (volts / volts)^2 of its brightness (none below `minVolts`), drawing `watts`. After dark, on foot, the
     * lit one nearest you within `near` m takes the game's one extra light (the head torch's: App.updateLamp,
     * so it costs the Quest nothing more): a flood `height` m up its stand, tilted down `tiltDeg`, its beam
     * `angleDeg` wide, `intensity` and `range` m.
     */
    lamp: { watts: 500, minVolts: 100, near: 25, height: 1.35, tiltDeg: 22, angleDeg: 55, intensity: 14, range: 30 },
    /**
     * THE SMALL GENERATOR (change set 283; owner, 27 Nov 2026: "a smaller portable generator that
     * fits in the scouts and powers the welder and work light when on the road. The big gen is too
     * complex and I can't start it in VR. The new one should still need fuel but that's all"). A
     * compact diesel set in a tube cage, carried by its two handles (no wheels), place `small` of the
     * loose-part kind `generator`: every rule of the big one (fuel, governor, volts, sockets, breaker)
     * with these numbers laid over the big one's. What differs:
     *   - ELECTRIC START, one button: pressed while it stands still, its starter turns it for up to
     *     `starter.crankFor` s (torque `starter.torque` N m falling to none at `starter.free` rpm),
     *     and lets go once it has caught (above `starter.dropAt` rpm). Pressed while it turns, the
     *     button stops it (its fuel shut off). No cord, no decompressor, no stop lever. Its starter's
     *     battery is kept up by its own alternator, so it is no upkeep.
     *   - NO OIL TO KEEP: its sump is sealed for life (it is never low); the low-oil switch never acts.
     *   - It is smaller: `mass` kg (two hands lift it in VR, as any part over `parts.oneHand`), a
     *     `tank` of litres, and a breaker `rated` to carry the welder alone all day (the welder and
     *     the lamp together trip it in about a minute; the welder and the charger sooner).
     * `loadout.scout.smallGen` puts one on each Scout's load floor (sim/cargo.ts `stowSpares`).
     */
    small: {
      mass: 28,
      price: 650,
      tank: 5,
      inertia: 0.05,
      torque: 22,
      friction: [1.0, 0.0008] as [number, number],
      compression: 10,
      fuelFull: 0.0005,
      breaker: { rated: 4500, tau: 20, reset: 0.8 },
      starter: { torque: 30, free: 900, crankFor: 3, dropAt: 1000 },
      /** Litres in its tank as it comes on a Scout (one bought on the board comes dry). */
      comesWith: 3,
    },
  },

  kit: {
    perTruck: { plank: 4, shovel: 1, strap: 1, rope: 1 },
    /**
     * WHAT EACH KIND GOES OUT WITH (owner, 18 Nov 2026: "the Tarbert ... should have all of that kit
     * that's in the shed by default. All of the trucks should have some of the recovery kit ... the
     * wreckers, because they have the big crane, they shouldn't be able to take out all the kit ...
     * you have to kind of choose a combination of trucks"). `supplies`: the shed's things she carries
     * on her load floor, one of each named (sim/items.ts); `kit`: her recovery kit, how many of each
     * (sim/kit.ts). A kind not named carries `perTruck` and no supplies.
     */
    loadout: {
      // (`spare`: a real spare wheel for her own wheels rides on her bed, a part she carries: docs/RESCUE_KIT_EASE_PLAN.md 6.5, I3.)
      ranger: { supplies: ['booster', 'batteries', 'jerry', 'water', 'engineOil', 'spray', 'jack'], kit: { plank: 4, shovel: 1, strap: 1, rope: 1, ramp: 2 }, spare: true },
      surveyor: { supplies: ['spray', 'jack'], kit: { plank: 2, shovel: 1, strap: 1, rope: 0 } },
      carrier: { supplies: ['jerry', 'spray', 'jack'], kit: { plank: 2, shovel: 0, strap: 1, rope: 1, lash: 6 } },
      drover: { supplies: ['spray', 'jack'], kit: { plank: 0, shovel: 0, strap: 1, rope: 0 } },
      // (Owner, 21 Nov 2026: "the scouts should be as independent as possible": a hand winch, to right herself or pull out from a tree.)
      scout: { supplies: ['jerry', 'water', 'spray', 'jack'], kit: { plank: 2, shovel: 1, strap: 0, rope: 1, puller: 1, bag: 1 }, smallGen: true },
      wayfarer: { supplies: ['jerry', 'water', 'engineOil', 'spray', 'jack'], kit: { plank: 0, shovel: 1, strap: 1, rope: 1 } },
      // (A tank carries a shovel and a tow rope on her hull, and nothing else: no jack lifts her.)
      thane: { supplies: ['link'], kit: { plank: 0, shovel: 1, strap: 0, rope: 1 } },
      // (A trailer carries nothing of her own.)
      // (A low trailer carries the wheel straps for what she takes.)
      sixty: { supplies: [], kit: { plank: 0, shovel: 0, strap: 0, rope: 0, lash: 6 } },
      kelso: { supplies: [], kit: { plank: 0, shovel: 0, strap: 0, rope: 0 } },
      colossus: { supplies: ['jerry', 'spray', 'jack'], kit: { plank: 2, shovel: 1, strap: 1, rope: 1 } },
    } as Record<string, { supplies: string[]; kit: Record<string, number>; spare?: boolean; smallGen?: boolean }>,
    reach: 0.32,
    look: 3.0,
    stowReach: 1.5,
    /**
     * Putting a piece back on the truck (owner, 18 Nov 2026: "it's not really clear where the
     * click spot is to put the planks back, or the rope, or the block and tackle"). While you
     * carry a piece, its place on the nearest of the players' trucks within `near` m is ringed
     * (`ring` m across, seen through anything, pulsing pale `colour`) and a plank's place shows
     * a pale plank; once letting go (VR) or a click (desktop) would put it back, the ring turns
     * `ready` and stops pulsing. Desktop: it is put back when you are within `look` m of the
     * ring and looking within `angle` degrees of it. VR: within `stowReach` of it with the hand;
     * a plank held low is for the ground, unless the hand is within `close` m of its place.
     */
    home: { near: 15, ring: 0.3, colour: 0xd8e6f0, ready: 0x6fe07a, look: 4.5, angle: 24, close: 0.9 },
    /** The next step marked (app/kitHands.ts `markNext`; owner, 23 Nov 2026): an amber ring of `ring` m radius on the nearest place within `near` m of you (VR: your hand) where the hand winch or the lifting bag's hose goes next, or a lying bag's hose end to take. */
    next: { ring: 0.09, colour: 0xffb43a, near: 8 },
    /**
     * The rigging guide (view/riggingGuide.ts): while the strap and block are rigged, a ring
     * `ring` m round the next thing to go to, and dots `dot` m across every `spacing` m
     * flowing to it at `flow` m/s, in `colour`. `strapNear`: the tree or post ringed for the
     * strap in your hand is the nearest within this (m); `hookNear`: with a strap up, the winch's
     * hook is ringed while you are within this of it (m).
     */
    guide: { colour: 0xf2d36b, ring: 0.28, dot: 0.022, spacing: 0.3, flow: 0.7, strapNear: 12, hookNear: 25 },
    /**
     * ONE WAY TO RIG, the aim (docs/RESCUE_KIT_EASE_PLAN.md K1; sim/rigAim.ts): a carried end goes on
     * the place within `cone` degrees of the way you look and `reach` m of you, the nearest to the
     * middle of the look. `rings`: how many places are ringed at once (faint; the one aimed at, bright);
     * `faint`: the opacity of those rings.
     */
    aim: { cone: 14, reach: 14, rings: 24, faint: 0.35 },
    /**
     * PACK UP (docs/RESCUE_KIT_EASE_PLAN.md K2; sim/kit.ts `packUpKit`): from the menu beside a truck,
     * every piece of kit within `near` m of her that is doing no work goes home on her.
     */
    packUp: { near: 30 },
    /** The posts and trees looked at for a hook or the strap: those within this of you (m). (Thousands of trees: only the near ones.) */
    anchorNear: 30,
    /**
     * HER KIT, LISTED (owner, 22 Nov 2026: "getting it out the truck is hard"; docs/RESCUE_KIT_EASE_PLAN.md
     * K2). Within `near` m of a truck's middle (the nearest that carries kit), her kit is listed by kind:
     * desktop, in the Tab panel (a click takes one in your hands); VR, in a row under the backpack's ring
     * (grip one), each drawn `ringScale` of its size (a plank would not fit: default 1). Q (desktop) with a
     * piece in hand puts it back on her, within `near`. Each piece still hangs where it always did, and is
     * still taken there.
     */
    list: { near: 7, ringRow: 0.5, ringSpread: 0.4, ringScale: { plank: 0.12, ramp: 0.25, shovel: 0.3, strap: 1.3, rope: 0.7, lash: 1.3, puller: 0.4, bag: 0.6 } as Record<string, number> },
    plank: { mass: 22, length: 2.4, width: 0.32, thick: 0.06, mu: 0.62, soft: 0.02, spread: 0.2, creep: 0.012, maxSink: 0.3, groundLoad: 70000, bridgeLoad: 26000, gap: 0.05, crackRate: 2.5, fatigueFrom: 0.7, fatigue: 0.03, snap: 1.3, tuck: 0.2 },
    /**
     * DRIVE-UP RAMPS (change set 229; owner, 23 Nov 2026: "a set of ramps built into the supply
     * so that you can drive up a ramp and do work underneath it. But the ramps also double as a
     * way of stopping a vehicle if its handbrake's broken and you're on a hill"). Pressed steel,
     * one per wheel, carried as a pair. Each rises from its toe over `slope` m to a flat top
     * `height` m above the ground, and ends in a stop `stop` m higher over its last `stopLen` m
     * (`length` m in all, `width` m across). The wheels read its surface as they read a plank's
     * (sim/kit.ts `plankTop`); a tyre meeting one of its edges (the stop, the tall end) is
     * pushed back along the line from that edge to the wheel's centre, as a round tyre against
     * a kerb is (`rampHold`), so driven or rolled at its tall end it is a chock. `mu`: the tyre's
     * grip on its chequered top. `rated`: what one ramp takes from one wheel (N); over it, it
     * bends (`crackRate` of its strength a second for each time over) and a bent ramp holds
     * nothing up. On soft ground its feet settle (`spread` of a tyre's sinkage, creeping at
     * `creep` to at most `maxSink`). In the hands: let go within `snap` m of a wheel, it is laid
     * in line with her, on that side of the tyre: pointing away from the wheel, its toe `toe` m
     * ahead of the tyre's contact (to drive up); pointing at it, its tall end just touching the
     * tyre (a chock). `across`: how far a tyre's middle may be off a ramp's middle line and still
     * meet its edges (m).
     */
    ramp: { mass: 16, length: 1.25, width: 0.38, height: 0.28, slope: 0.72, stop: 0.1, stopLen: 0.06, mu: 0.8, rated: 40000, crackRate: 0.5, fatigueFrom: 0.85, fatigue: 0.005, spread: 0.25, creep: 0.004, maxSink: 0.08, snap: 1.6, toe: 0.1, across: 0.25 },
    strap: { mass: 12, rating: 170000, worn: 0.5, fatigueFrom: 0.8, fray: 0.05, reeveReach: 1.2, rigReach: 1.0 },
    rope: { mass: 9, length: 9, stiffness: 28000, damping: 5000, strength: 75000, worn: 0.5, frayFrom: 0.6, fray: 0.25, hookReach: 0.6 },
    shovel: { mass: 3, depth: 0.08, radius: 0.38, stroke: 0.6, digReach: 2.9, throwReach: 4.5, blade: 0.95 },
    /**
     * THE HAND WINCH (sim/handWinch.ts; owner, 21 Nov 2026: the scouts should rescue themselves,
     * "some hand ratchet system where they'd be able to attach it to a tree at a certain angle and
     * winch it in"): a lever-worked wire-rope puller. Its body is slung round a tree or post by its
     * own short sling; its wire's hook goes on any of a truck's tow points (her roof rails too, for
     * righting her). Each swing of its lever draws in (or, on the other lever, lets out) `stroke` m
     * of wire, on any truck's tow point; a swing that would make the wire pull past `shear` N breaks
     * its lever's shear pin (a little over its rating `rated`, 1.6 t: enough to right a light 4x4,
     * not a truck) and the winch is out of action (owner, 23 Nov 2026). One swing at most every `strokeTime` s. The wire is `cable` m long; the hook comes
     * no nearer the body than `minCable`. It is a spring that only pulls, `stiffness` N/m damped
     * `damping` N s/m (the wire and the sling stretching), and parts over `strength` N.
     * `mass`: kg. `slingReach`: VR, how near the hand to a tree for the trigger to sling it (m);
     * `hookReach`: to a tow point for the hook to go on. The lever: `lever` m to its handle, swung
     * `swing` rad either side of upright; a stroke counts each time it is swung past `strokeAt` rad
     * from upright on the other side; `grab`: a VR hand takes its handle from this near (m).
     * Desktop: held left click on a lever works it a swing every `deskStroke` s.
     */
    puller: { mass: 24, rated: 16000, shear: 20000, stroke: 0.05, strokeTime: 0.35, cable: 20, minCable: 0.8, stiffness: 60000, damping: 6000, strength: 50000, slingReach: 1.0, hookReach: 0.6, lever: 0.8, swing: 0.75, strokeAt: 0.4, grab: 0.16, deskStroke: 0.55 },
    /**
     * THE LIFTING BAG (sim/liftBag.ts; owner, 21 Nov 2026: "like an airbag that you can put under
     * [a scout] when it's on its side ... use the exhaust"): an exhaust jack. A rubberised bag
     * `length` m long that blows up to a round tube `diameter` m across, laid flat under her where
     * her body is off the ground; its hose (`hose` m) on a running engine's tailpipe fills it. What
     * goes in is her exhaust: each cylinder swept `cylinder` m3 a turn, half the turns blowing out
     * (a four-stroke), so a tick-over fills it slowly and revs fill it fast; against the bag's
     * pressure it slows, and the engine can push no harder than `engineMost` Pa over the air. Its
     * relief valve lets out anything over `relief` Pa. Squashed to a height under her, a tube's
     * section is two half-circles joined by a flat (`squash`): the flat is what presses on her, so
     * the force (pressure x that area) is great low down and falls away as it rises: it lifts high
     * only what is light. `damping` (N s/m) and `grip` (its rubber against her: of the force) steady
     * her on it. With the hose off it lets down (`vent`, a share of its gas a second). The hose
     * comes off if pulled past its length. `mass`, kg; `look`: how far off desktop's eye takes
     * a tailpipe (m); `reach`: VR, how near the hand.
     */
    bag: { mass: 14, length: 1.1, diameter: 0.75, flat: 0.03, hose: 6, cylinder: 0.00055, engineMost: 70000, relief: 50000, damping: 4000, grip: 0.5, vent: 0.25, look: 3, reach: 0.6 },
  },
  /**
   * A game controller on desktop (player/gamepad.ts; the scheme is in README.md).
   * `deadzone`: slack round a stick's middle that is ignored. `lookRate`: how fast the right
   * stick turns the view at full push (rad/s). `steerCurve`: the left stick's steering is its
   * push raised to this power, so small movements near the middle are fine ones.
   * `triggerDead`: a trigger pulled less than this is let go.
   */
  /**
   * `runStick`: on foot, the left stick pushed this far (0..1, past the dead zone) runs. (Owner, 21 Nov
   * 2026: the left stick's click is now the ping, so running is the stick pushed right over.)
   */
  // (`tap`: LB let go within this many seconds, with no combo pressed while held, is its own press: gear down, the last tool. Held longer or with a combo it is the modifier: player/gamepad.ts.)
  gamepad: { deadzone: 0.15, lookRate: 2.2, steerCurve: 1.7, triggerDead: 0.06, runStick: 0.9, tap: 0.35 },
  /**
   * Multiplayer (src/net/, Workboat World's): the host sends the world, and each player their
   * head and hands, `rate` times a second; a joined player draws the host's world
   * `interpDelay` s in the past, between two snapshots, so it moves smoothly. `trucks`: how
   * many trucks stand in the yard in a hosted game (one each for three mates); on your own
   * there is one, unless the address says ?trucks=2 or 3. `spacing`: metres between them.
   * `detailRange`: a truck that is not yours is drawn without her small parts (levers,
   * switches, needles, the parts under the bonnet) beyond this many metres from your eyes.
      * `bake`: a truck that is not the one you are at is drawn as ONE baked shape (her body,
   * wheels and panels as she stands, simplified: view/truckView.ts `setFar`) when she is
   * further than `parked` m and standing with nobody aboard, or further than `moving` m
   * whatever she is doing; she is the full truck again inside `back` of that distance.
   * `background`: the host's world goes on while its page draws nothing (app/App.ts
   * `backgroundTick`: a page behind another tab, minimised or covered draws no frames): a clock
   * in a worker ticks `rate` times a second and, once no frame has been drawn for `after` s,
   * steps the world and sends it; each tick's time is taken at most `most` s (a laptop asleep
   * does not come back to minutes of world run at once).
   * `quiet`, `late` (s; change set 272, net/netLog.ts): a joined player's game says so in words
   * when nothing has come from the host for `quiet` s, or its world arrives `late` s later than
   * the fastest one has.
   */
  net: { rate: 20, interpDelay: 0.12, trucks: 3, spacing: 4.6, detailRange: 9, bake: { parked: 28, moving: 95, back: 0.82 }, background: { rate: 60, after: 0.25, most: 0.5 }, quiet: 1.5, late: 1 },
  /**
   * HER MERGED SHAPE NEAR (change set 274; view/truckMerge.ts; owner, 27 Nov 2026: fewer draw
   * calls while she is driven, every part workable while she is worked on). A truck nobody is
   * working on is drawn as a few merged meshes instead of a couple of hundred. She is shown in
   * her own parts again while you are on foot within `near` m of her body (or have a hand on one
   * of her controls), and whenever something merged on her changes; the merged shape is made
   * again once she has stood still `settle` s. A part that changes `restless` separate times is
   * left out of it for good. `off`: never merged (also `?merge=off`).
   */
  merge: { near: 2.5, settle: 0.5, restless: 3, off: false },
  /**
   * THE PRESSURE WASHER (effects FX1; the owner: "a hand tool to wash the trucks back at the
   * barn"): its lance on the bench, its hose `hose` m long from the machine under it; it washes
   * what it meets within `reach` m of the nozzle, taking `rate` of a full coat of mud a second
   * where it hits square and within `spot` m (less to `spot` x 2.5). Its JET (view/washJet.ts,
   * every tier): a sheet from a fan nozzle `jet.nozzle` m wide, spreading at `jet.fanDeg` degrees,
   * and a splash `jet.splash` m across where it meets something.
   */
  /**
   * THE OIL CHANGE (change set 233; owner, 23 Nov 2026: "a drip pan underneath it and you undo a sump
   * plug, and then you fill it up with fresh oil and you put an oil filter in"; sim/oilChange.ts).
   *   age     her oil wears `perHour` of the way to sludge for each hour she runs at tick-over (more
   *           as she revs); `start` what each condition's truck starts with (a wreck's also by her age:
   *           `byAge` x the decay record's age). Worn oil thins her pressure by `sludge` x age squared, a
   *           clogged filter by `clog` x its age squared (the OIL dial is the readout).
   *   drain   the share of a full sump that runs out each second: from the plug hole (`sump`, the
   *           first of it fast, slowing as the level falls: x (level + 0.2)), and from where the filter
   *           sits with it off (`filter`), `running` times as fast with the engine turning (the pump
   *           pushes it out).
   *   pan     the drain pan holds `litres`; more runs over onto the ground. `under`: it catches what
   *           falls within this of her sump plug (m, across the ground).
   *   reach   desktop: how far off the sump plug, the filter and the place under her can be clicked (m).
   */
  oilChange: {
    age: { perHour: 0.03, start: { healthy: 0, stuck: 0.35, rolled: 0.35, other: 0.8 } as Record<string, number>, byAge: 0.9, sludge: 0.3, clog: 0.25 },
    drain: { sump: 0.05, filter: 0.008, running: 4 },
    pan: { litres: 16, under: 0.45 },
    reach: 2.6,
  },
  wash: { hose: 18, reach: 4, rate: 0.9, spot: 0.45, jet: { nozzle: 0.006, fanDeg: 25, splash: 0.7 } },
  /**
   * Mud thrown by spinning wheels. `look` (a tier setting): `dots`, the light tier's
   * (view/mudSpray.ts): at most `count` plain dots in the air, `rate` a second per m/s of slip at
   * softness 1, living `life` s. `clods`, the PC's (view/mudClods.ts, docs/EFFECTS_PLAN.md FX1),
   * by `pc`: at most `count` lit lumps, `rate` a second per m/s of slip, from the first of `size`
   * to the second across (m; most are near the first), each gone after `life` s if it has not
   * landed; drawn out along its motion by `streak` s of it; the air's `drag` (per s on the
   * finest; less on bigger ones). Where one lands it may leave a splat on the ground: every one
   * over `splatFrom` m and `splatShare` of the rest, `splatSize` times the clod across, at most
   * `splats` of them, no more opaque than `splatOpacity` (a smear over the ground, not a hole in
   * it: owner, 23 Nov 2026, "the mud is still very obvious"), each drying and gone in `splatLife` s.
   */
  spray: { look: 'dots' as 'dots' | 'clods', count: 220, rate: 26, life: 1.1, pc: { count: 900, rate: 70, life: 3, size: [0.02, 0.11] as [number, number], streak: 0.03, drag: 1.4, splats: 300, splatLife: 40, splatFrom: 0.06, splatShare: 0.1, splatSize: 3, splatOpacity: 0.5 } },
  /**
   * Water thrown up by a wheel in a burn or a tarn (app/App.ts markGround, sim/water.ts): at most
   * `count` drops of `size` m, `colour`, living about `life` s. Each wheel in the water throws
   * `rate` drops a second for each metre of depth times each m/s she goes, out to its side and
   * up; a wheel running into water faster than `plunge.speed` m/s throws `plunge.drops` more at
   * once. The water washes the mud off her tyres at `wash` a second (of a fully muddy tyre)
   * going through at walking pace, more the faster; and off her body at `bodyWash` a second
   * where it stands over the mud's line on her (TruckView.washBody), its share of that lower:
   * a caked body is clean after about 15 s through water up to her doors at a walk, a
   * splashed sill after a few seconds through a ford.
   */
  splash: {
    count: 420,
    size: 0.15,
    colour: 0xe4edf2,
    rate: 260,
    life: 0.9,
    plunge: { speed: 1.4, drops: 60 },
    wash: 0.12,
    bodyWash: 0.05,
    /**
     * How it is drawn, a tier setting (view/waterSpray.ts): `drops`, the light tier's (the
     * Quest's), white points, one draw call; `spray`, the PC's, everything in `pc`.
     */
    look: 'drops' as 'drops' | 'spray',
    /**
     * The PC's water (view/waterSpray.ts), all drawing, nothing the simulation reads:
     *   drops   each drop a lit streak drawn along its motion, `size` m across (smallest,
     *           largest), stretched by `streak` s of its own travel; `more` times as many as the
     *           light tier throws (smaller), at `opacity`. A drop falling back onto water leaves
     *           a ripple ring (bigger drops more often: `ring` the share at the largest).
     *   mist    fine spray thrown with them: `share` puffs a drop, lit and fraying as the smoke
     *           is (view/exhaustSmoke.ts's billows), `count` at most, swelling from the first of
     *           `size` to the second (m), living about `life` s, at `opacity`, rising `rise` m/s.
     *   foam    patches of foam and ripple rings lying on the water: at most `count`; foam lives
     *           about `life` s, spreads from the first of `size` to the second (m) and breaks up
     *           into lace as it goes; rings live `ringLife` s, widening to `ringSize` m. Foam
     *           drifts with the current. Thrown at a wheel in water (`perDrop` patches a drop).
     *   wake    a truck moving through water leaves foam down her sides (`side` patches a second
     *           per m/s per side) and churned water behind her (`stern`), and laps at her sides
     *           standing still (`lap` rings a second).
     *   bow     the wave she pushes up her leading end, its height the model's own (CONFIG.truck
     *           .water.bow x her speed through the water squared, less in shallow water, as
     *           sim/vehicle.ts reckons what reaches her intake), at most `most` m, eased over
     *           `ease` s; drawn as a sheet `grid` points round and out, hugging her end and
     *           running back down her sides `back` of her length, its crest spreading out at the
     *           Kelvin angle (`spread`, the tangent: 19.5 degrees), white where it breaks (from
     *           `foamFrom` m high). Up to `waves` trucks at once have one. Above
     *           `mistFrom` m it throws mist off its crest.
     */
    pc: {
      drops: { size: [0.02, 0.075] as [number, number], streak: 0.035, more: 2.2, opacity: 0.9, ring: 0.5 },
      mist: { share: 0.07, count: 200, size: [0.2, 1.2] as [number, number], life: 1.1, opacity: 0.3, rise: 0.25 },
      foam: { count: 700, life: 4.5, size: [0.35, 1.5] as [number, number], ringLife: 1.2, ringSize: 0.9, perDrop: 0.05 },
      wake: { side: 3.5, stern: 5, lap: 1.2 },
      bow: { most: 1.3, ease: 0.35, grid: [33, 10] as [number, number], back: 0.6, spread: 0.354, foamFrom: 0.12, waves: 4, mistFrom: 0.3 },
    },
  },
  /**
   * The burns' and tarns' surface (view/waterView.ts), a tier setting: `flat`, the light tier's,
   * one colour with bands of light drifting downstream; `lit`, the PC's: small ripples (a made
   * picture, `ripple` m across, two layers, carried downstream at the current's speed, the tarns'
   * by the wind at `wind` m/s), the sky's colour reflected more at a glancing look (Fresnel,
   * `reflect` at the most), the sun's glint off the ripples (`glint`, its sharpness `shine`),
   * and white water on falls broken up into moving foam.
   */
  waterLook: { look: 'flat' as 'flat' | 'lit', ripple: 2.4, wind: 0.35, reflect: 0.75, glint: 0.6, shine: 60 },
  /**
   * Smoke at the exhaust stack (view/exhaustSmoke.ts; how much and what colour is the engine
   * model's, sim/systems.ts): at most `count` puffs, `rate` a second at full density, each
   * living about `life` s, swelling from the first of `size` to the second (m across), no
   * more opaque than `opacity`. A puff leaves at `rise` m/s (more with the revs), is slowed
   * by the air (`drag` per s) to a gentle `buoyancy` m/s, and drifts on the `wind` (m/s: east, south).
   * `mouth`: the top of the stack in the truck's design frame. Smoke the model gives less
   * than `faint` of is drawn thinner in proportion, down to nothing (a worn engine's haze).
   * An exhaust that ends lower than `tailBelow` m is a tailpipe: its smoke leaves backward, not up.
   *
   * `look` (a tier setting): `dots`, soft round points (the light tier: the Quest), or
   * `billows`, lit, turning, fraying sprites of lumpy cloud (the PC), which take their own
   * `billows` numbers: at most `count` puffs, `rate` a second, living about `life` s, swelling
   * from the first `size` to the second (m across), `opacity` at most, thinning once wider
   * than `dilute` times its first size (the same smoke in more air); the air's swirl
   * stirring the plume at `swirl` m/s, each puff turning up to `spin` rad/s; `erode`, how much
   * of a puff's thin parts have frayed away by the end of its life; `texture`, the pixels
   * across each of the four puff pictures.
   */
  smoke: {
    look: 'dots' as 'dots' | 'billows',
    billows: { count: 520, rate: 75, life: 4.2, size: [0.18, 2.6] as [number, number], opacity: 0.85, dilute: 6, swirl: 0.8, spin: 0.35, erode: 0.7, texture: 128 },
    faint: 0.3,
    tailBelow: 1.5,
    count: 110, rate: 38, life: 2.6, size: [0.14, 1.1] as [number, number], opacity: 0.55, rise: 2.2, drag: 1.6, buoyancy: 0.5, wind: [0.9, 0.3] as [number, number], mouth: [1.16, 3.03, -1.44] as [number, number, number],
  },

  /**
   * THE OTHER KINDS OF VEHICLE (sim/specs.ts): each is given as what differs from the Ranger
   * (`truck`, above), laid over a copy of her numbers. A list (the torque curve, the body's
   * points) replaces hers whole.
   *
   * `surveyor`, the Carrick Surveyor: a heavy six-wheeled recovery tractor of the 1950s (an
   * original design, of the kind and character of the heavy recovery tractors of that time;
   * no real maker's). First form: she shares the Ranger's cab, bonnet and front axle, and is
   * her own from the cab back: a long frame on a two-axle rear bogie, a recovery body and a
   * jib. Nearly ten tonnes, a bigger slower-revving engine geared low (about 50 km/h flat
   * out), a 15 tonne winch on 60 m of cable.
   */
  vehicles: {
    surveyor: {
      stackCap: { litres: 9.6 }, // (the Ranger's stack and cap, her bigger engine blowing through it: view/stackCap.ts)
      id: 'surveyor',
      // Her slots (CONFIG.catalogue: see the Ranger's `truck.slots`).
      slots: { engine: 'engine diesel heavy', starter: 'starter heavy', charging: 'charging dynamo', battery: 'battery heavy', radiator: 'radiator heavy', fuelPump: 'fuelPump diesel', fuelFilter: 'fuelFilter diesel', injection: 'injection diesel heavy', gearbox: 'gearbox heavy', axleFront: 'axle heavy', axleRear: 'axle heavy', axleRear2: 'axle heavy', wheel: 'wheel heavy' },
      // Central tyre inflation (sim/systems.ts): the cab's AIR lever lets the tyres down for soft ground and pumps them back up from the engine's compressor.
      ctis: { inflate: 0.035, deflate: 0.05, floor: 0.3, ratedRpm: 1800 },
      name: 'Carrick Surveyor',
      mass: 9800,
      com: [0, 1.2, 0.45],
      inertia: { pitch: 46000, yaw: 48000, roll: 8600 },
      axles: { rear: { z: 2.05, halfTrack: 0.95 }, rear2: { z: 3.32, halfTrack: 0.95 } },
      suspension: { front: { stiffness: 205000, damping: 11500 }, rear: { stiffness: 150000, damping: 7600 } },
      // A 12.2 litre six, naturally aspirated (the 1950s): 830 N m at 1300, about 210 hp at 2300.
      engine: {
        torqueCurve: [
          [0, 0],
          [150, 230],
          [300, 500],
          [600, 705],
          [900, 800],
          [1300, 830],
          [1800, 770],
          [2300, 640],
          [2700, 470],
        ],
        inertia: 3.0,
        frictionPerRpm: 0.068,
        maxRpm: 2400,
      },
      clutch: { capacity: 1450 },
      // (Five gears, a step of 1.6: 55 km/h flat out, a 1950s recovery tractor's; first in low about 2.6 km/h.)
      gearbox: { gears: [-6.8, 0, 6.7, 4.16, 2.59, 1.61, 1.0], lowRange: 3.16, axle: 10.03 },
      brakes: { front: 9800, rear: 5200, hand: 7200 },
      // Her winch is the recovery winch on her deck (its drum over the bogie), its cable up over the
      // sheave at her jib's head and down to the hook at her tail: she pulls from behind, as the
      // recovery tractors of her kind did (owner, 23 Nov 2026: "the tow hook on the back ... should be
      // a working one"). Worked from the IN / OUT box at her tail (view/truck/works.ts). The
      // Ranger's front she shares still carries a drum, not hers to work.
      winch: { fairlead: [0, 3.59, 4.55], hookRest: [0, 1.75, 4.6], pull: 150000, maxCable: 60, speed: 0.18 },
      towPoints: { rear: [0, 1.0, 4.08] },
      // Her kit on her open deck over the bogie, behind the locker body (change set 217; owner: "the planks cover the cargo box, the planks could be over the wheels", and the strap's block and the hand winch were "just floating there", hung off a bed side she has not got): the planks on edge along its left edge, the rope, strap, hand winch and shovel along its right.
      kitStow: { plank: [-0.98, 1.64, 2.75], shovel: [1.0, 1.75, 3.35], strap: [1.0, 1.62, 2.2], rope: [1.0, 1.6, 1.75], puller: [1.0, 1.6, 2.65], bag: [-0.5, 1.61, 3.75] },
      loadFloor: null, // (her box body is shut)
      // (Her work lights: on top of her locker body at its back, over her open deck and her jib's hook.)
      workLights: { lamps: [1, -1].map((s) => ({ mount: [0.9 * s, 2.26, 1.42], at: [0.9 * s, 2.36, 1.47], aim: [0.3 * s, 1.47, 3.8] })), on: 'lockers' },
      stores: { x: 0.8, z: [2.55, 3.85], y: 1.47 }, // (her repair gear: the open deck over the bogie, behind the winch's drum)
      // Her locker body behind the cab: a locker each side, its door on her side.
      // (`place`: the part of the register the locker is in, change set 300: off, it is gone with it.)
      lockers: [
        { box: [-1.12, -0.07, 1.47, 2.26, 0.4, 1.51], door: 'left', place: 'lockers' },
        { box: [0.07, 1.12, 1.47, 2.26, 0.4, 1.51], door: 'right', place: 'lockers' },
      ],
      body: {
        rub: { ends: [-3.3, 4.0], half: 1.1, sides: 1.15, length: 2.9, y: 0.85 },
        posts: [-2.3, 0.2, 2.2, 3.4],
        footVR: [0.25, 1.4, 2.55, 3.6],
        points: [
          [-1.1, 0.75, -3.3],
          [1.1, 0.75, -3.3],
          [-1.15, 0.9, 4.0],
          [1.15, 0.9, 4.0],
          [-1.05, 2.65, -1.3],
          [1.05, 2.65, -1.3],
          [-1.05, 2.65, 0.1],
          [1.05, 2.65, 0.1],
          [-1.15, 2.3, 2.3],
          [1.15, 2.3, 2.3],
          [-1.0, 1.75, -3.0],
          [1.0, 1.75, -3.0],
          [0, 3.7, 4.3],
          [0, 0.38, -1.95],
          [0, 0.38, 2.05],
          [0, 0.38, 3.32],
        ],
      },
    },
    /**
     * THE LOMOND CARRIER: a six-wheeled plant lorry that carries a casualty home (plan step
     * T1; an original design: a later, plainer lorry than the old army trucks, of the kind
     * that moves diggers about). First form: the Ranger's cab and front on a long frame, a
     * flat steel deck with a sloping tail, two folding ramps, and a winch at the deck's head
     * that pulls BACKWARDS, up the deck. She is 10.6 m long and turns wide: a lorry for the
     * estate's roads, not its bogs.
     */
    carrier: {
      stackCap: { litres: 8.9 }, // (the Ranger's stack and cap, her bigger engine blowing through it: view/stackCap.ts)
      // (Her soft body: upside down she rests on her small cab, whose steel is heavier than her nodes' share of her alone gives. CONFIG.softBody.)
      soft: { strength: 1.6 },
      id: 'carrier',
      // Her slots (CONFIG.catalogue: see the Ranger's `truck.slots`).
      slots: { engine: 'engine diesel heavy', starter: 'starter heavy', charging: 'charging alternator', battery: 'battery heavy', radiator: 'radiator heavy', fuelPump: 'fuelPump diesel', fuelFilter: 'fuelFilter diesel', injection: 'injection diesel heavy', gearbox: 'gearbox heavy', axleFront: 'axle heavy', axleRear: 'axle heavy', axleRear2: 'axle heavy', wheel: 'wheel heavy' },
      // Central tyre inflation (sim/systems.ts): the cab's AIR lever lets the tyres down for soft ground and pumps them back up from the engine's compressor.
      ctis: { inflate: 0.035, deflate: 0.05, floor: 0.3, ratedRpm: 1800 },
      name: 'Lomond Carrier',
      mass: 9500,
      com: [0, 1.15, 1.5],
      inertia: { pitch: 82000, yaw: 84000, roll: 9000 },
      axles: { rear: { z: 4.5, halfTrack: 0.95 }, rear2: { z: 5.8, halfTrack: 0.95 } },
      // (Rear springs for seven tonnes on the deck: she rides hard empty.)
      suspension: { front: { stiffness: 205000, damping: 11500 }, rear: { stiffness: 250000, damping: 12500 } },
      steering: { maxDeg: 40 },
      // A 9.6 litre turbocharged six (a later lorry's): 880 N m at 1300 once the turbocharger is
      // up, about 230 hp at 2300; below 900 rpm only what she breathes without it.
      engine: {
        torqueCurve: [
          [0, 0],
          [150, 170],
          [300, 330],
          [600, 500],
          [900, 640],
          [1300, 880],
          [1800, 840],
          [2300, 700],
          [2700, 520],
        ],
        inertia: 2.6,
        frictionPerRpm: 0.062,
        maxRpm: 2400,
        turbo: { gain: 0.55, spoolRpm: 800, fullRpm: 1300, rise: 0.7, fall: 1.5 },
      },
      clutch: { capacity: 1450 },
      // (Six gears, a step of 1.55: 80 km/h flat out, a 1980s plant lorry's; first in low about 3 km/h.)
      gearbox: { gears: [-9.2, 0, 9.04, 5.82, 3.75, 2.41, 1.55, 1.0], lowRange: 2.95, axle: 6.9 },
      brakes: { front: 9800, rear: 6000, hand: 8500 },
      // The deck winch: at the headboard, its cable running aft along the deck to the hook, which hangs at her tail (where you can reach it from the ground).
      winch: { fairlead: [0, 1.72, 0.85], hookRest: [0, 1.25, 7.05], pull: 100000, maxCable: 30, speed: 0.2 },
      towPoints: { rear: [0, 0.8, 7.32] },
      // (The wheel straps hang along the deck's right side, behind the headboard.)
      kitStow: { plank: [-1.16, 1.52, 3.2], shovel: [1.16, 1.5, 3.2], strap: [1.1, 1.5, 4.9], rope: [1.1, 1.5, 1.4], lash: [1.12, 1.5, 2.3], bag: [-0.65, 1.51, 0.8] },
      loadFloor: { x: 1.0, z: [1.3, 5.8], y: 1.37 }, // (the deck, ahead of the ramps)
      // (Her work lights: on brackets off the back of the cab, high up, along her deck.)
      workLights: { lamps: [1, -1].map((s) => ({ mount: [0.78 * s, 2.5, 0.15], at: [0.78 * s, 2.5, 0.3], aim: [0.4 * s, 1.37, 3.8] })), on: 'cabBack' },
      // A long locker under the deck each side, between the cab and the bogie (her deck is for a truck, and her winch's cable runs along it).
      lockers: [
        { box: [-1.0, -0.6, 0.74, 1.26, 2.2, 3.6], door: 'left' },
        { box: [0.6, 1.0, 0.74, 1.26, 2.2, 3.6], door: 'right' },
      ],
      deck: {
        rail: [
          [9.7, 0],
          [7.3, 0.95],
          [6.0, 1.35],
        ],
        stop: 2.15,
        capacity: 8000,
        side: 0.9,
        alignDeg: 35,
        settle: 0.8,
        home: 0.9,
        letGo: 1,
        rampUpDeg: 100,
      },
      body: {
        rub: { ends: [-3.3, 7.3], half: 1.1, sides: 1.2, length: 5.3, mid: 2.0, y: 0.85 },
        posts: [-2.3, 0.2, 2.6, 4.9, 6.6],
        footVR: [0.25, 1.4, 2.55, 3.7, 4.85, 6.0],
        points: [
          [-1.1, 0.75, -3.3],
          [1.1, 0.75, -3.3],
          [-1.2, 0.8, 7.3],
          [1.2, 0.8, 7.3],
          [-1.05, 2.65, -1.3],
          [1.05, 2.65, -1.3],
          [-1.05, 2.65, 0.1],
          [1.05, 2.65, 0.1],
          [-1.2, 1.4, 6.0],
          [1.2, 1.4, 6.0],
          [-1.0, 1.75, -3.0],
          [1.0, 1.75, -3.0],
          [0, 0.38, -1.95],
          [0, 0.38, 4.5],
          [0, 0.38, 5.8],
        ],
      },
    },
    /**
     * THE WETHERBY DROVER: a six-wheeled forward-control wrecker (plan steps V4 and V5; an
     * original design of the kind of the army's medium and heavy recovery lorries of the
     * 1960s to 80s; no real maker's name, badge or exact shape). Laid out to that kind's real
     * proportions (they are 8.2 to 9.1 m long, 2.5 m wide, 3.1 to 3.5 m high and 21 to 25 t
     * laden, on 15 or 16 inch section tyres on 20 inch rims, with 225 to 300 hp; she has 290): 8.3 m
     * bumper to tail, 2.5 wide, 3.12 to the cab's roof, 17.5 t, 1.28 m tyres, a 4.8 m
     * wheelbase to the middle of her bogie. Nothing of her is the Ranger's: her frame,
     * engine, running gear, cab and body are drawn for her (view/truck/drover.ts,
     * droverCab.ts; her works: view/truck/works.ts).
     *
     * Her cab stands over the engine and the front axle and TIPS forward to open the engine
     * (`cabTilt`); the driver sits 0.3 m ahead of the front axle, eyes 2.78 m up. Her crane
     * stands over the bogie: travelling, the jib lies forward along her with its head behind
     * the cab; to work, it is slewed round over her tail.
     */
    drover: {
      stackCap: null, // (no capped stack of the Ranger's: view/stackCap.ts)
      id: 'drover',
      // Her slots (CONFIG.catalogue: see the Ranger's `truck.slots`).
      slots: { engine: 'engine diesel heavy', starter: 'starter heavy', charging: 'charging alternator', battery: 'battery heavy', radiator: 'radiator heavy', fuelPump: 'fuelPump diesel', fuelFilter: 'fuelFilter diesel', injection: 'injection diesel heavy', gearbox: 'gearbox heavy', axleFront: 'axle heavy', axleRear: 'axle heavy', axleRear2: 'axle heavy', wheel: 'wheel heavy' },
      // Central tyre inflation (sim/systems.ts): the cab's AIR lever lets the tyres down for soft ground and pumps them back up from the engine's compressor.
      ctis: { inflate: 0.035, deflate: 0.05, floor: 0.3, ratedRpm: 1800 },
      name: 'Wetherby Drover',
      mass: 17500,
      com: [0, 1.4, 1.0],
      inertia: { pitch: 105000, yaw: 108000, roll: 17000 },
      axles: { front: { z: -1.95, halfTrack: 1.0 }, rear: { z: 2.15, halfTrack: 1.0 }, rear2: { z: 3.55, halfTrack: 1.0 } },
      wheel: { radius: 0.64, width: 0.4, inertia: 32 },
      // Springs for her weight (about 1.5 Hz), with a truck's stiff bump rubbers.
      suspension: { front: { stiffness: 320000, damping: 16500 }, rear: { stiffness: 255000, damping: 13000 }, bumpStiffness: 2200000, bumpDamping: 45000 },
      steering: { maxDeg: 38 },
      drag: 4.6,
      // A 14 litre turbocharged six, a 1980s heavy recovery truck's: 1160 N m at 1300 once the turbocharger is up, about
      // 290 hp at 2300; a big slow turbine, so she is slow to come on boost. (Until 16 Nov 2026 an 11 litre of 225 hp, a
      // 1960s one's: with 17.5 tonnes to move she could not better about 20 km/h up the estate's climbs, the owner's
      // "crawls around"; docs/GEARING_PLAN.md.)
      engine: {
        torqueCurve: [
          [0, 0],
          [150, 250],
          [300, 480],
          [600, 730],
          [900, 940],
          [1300, 1160],
          [1800, 1080],
          [2300, 900],
          [2700, 680],
        ],
        inertia: 3.2,
        frictionPerRpm: 0.08,
        maxRpm: 2400,
        turbo: { gain: 0.5, spoolRpm: 800, fullRpm: 1300, rise: 0.85, fall: 1.7 },
      },
      clutch: { capacity: 1450 },
      // (Six gears, a step of 1.56: 80 km/h flat out, a 1980s six-wheeled recovery truck's; first in low about 3 km/h.)
      gearbox: { gears: [-9.5, 0, 9.28, 5.95, 3.81, 2.44, 1.56, 1.0], lowRange: 2.87, axle: 7.24 },
      // About 0.6 g on firm ground: 14.5 kN m on each front wheel, 9.7 on each of the four rear.
      brakes: { front: 14500, rear: 9700, hand: 11300, seized: 6000 },
      // The hoist: the cable runs from the drum on the deck up over the jib's head (`crane`), so `fairlead` and `hookRest` here are not used.
      winch: { pull: 110000, maxCable: 40, minCable: 0.6, speed: 0.16 },
      towPoints: { front: [0.75, 1.12, -3.38], frontLeft: [-0.75, 1.12, -3.38], rear: [0, 1.0, 4.9], left: [-1.25, 1.2, 0.6], right: [1.25, 1.2, 0.6], roofLeft: [-1.2, 3.1, -2.3], roofRight: [1.2, 3.1, -2.3] },
      driverEye: [-0.55, 2.78, -2.25],
      passengerEye: [0.6, 2.78, -2.25],
      exit: [-2.3, 0, -2.45],
      exitPassenger: [2.3, 0, -2.45],
      doors: { driver: [-1.6, 0, -2.45], passenger: [1.6, 0, -2.45] },
      cabTilt: { hinge: [1.56, -3.22], deg: 55, rate: 20 },
      exhaust: [1.05, 3.32, -1.15],
      // (Her snorkel: a riser out of her air cleaner behind the cab up past her roof, a mushroom on top; clamped to the cleaner, not the cab, which tips.)
      snorkel: { pipe: [[0.5, 2.3, -1.05], [0.5, 3.18, -1.05]], head: [0.5, 3.26, -1.05], cap: 'mushroom', radius: 0.07, clamps: [[0.62, 2.33, -1.05], [0.5, 2.33, -0.93]], mass: 14, price: 180 },
      kitStow: { plank: [-1.29, 1.74, 1.2], shovel: [1.29, 1.95, 1.2], strap: [1.3, 1.75, 2.05], rope: [1.3, 1.75, 0.35], bag: [-0.4, 1.64, 2.55] },
      loadFloor: { x: 0.62, z: [2.5, 4.6], y: 1.5 }, // (the deck between her lockers)
      // (Her work lights: on the back pair of lockers, over the deck and the crane's post; the cab tips, so not on it.)
      // (Each on its own side's locker body, and gone with it: change set 300.)
      workLights: { lamps: [1, -1].map((s) => ({ mount: [0.97 * s, 2.12, 2.2], at: [0.97 * s, 2.23, 2.25], aim: [0.3 * s, 1.5, 4.0], on: s > 0 ? 'lockersR' : 'lockersL' })) },
      // Her locker bodies, three doors a side (view/truck/drover.ts DROVER_LOCKERS draws them hollow).
      lockers: [0.44, 1.2, 1.96].flatMap((z) => [
        { box: [-1.22, -0.73, 1.53, 2.12, z - 0.33, z + 0.33], door: 'left' as const, place: 'lockersL' },
        { box: [0.73, 1.22, 1.53, 2.12, z - 0.33, z + 0.33], door: 'right' as const, place: 'lockersR' },
      ]),
      // The crane: on a post over the bogie. `stowDeg`: where the jib lies travelling (180: forward along her).
      // Her legs: behind the crane and the bogie, 0.6 m out each side (a 3.5 m stance against her 2.4 m of tyres) and 1.1 m down, with 22 kN set on each (behind the bogie their lever is longer: at 30 kN, as when they stood beside it, they lifted her rear wheels off the ground) (owner, 18 Nov 2026: "there's no button to put the outriggers out").
      crane: {
        pivot: [0, 2.65, 3.5],
        length: 4.3,
        slewMaxDeg: 360,
        luffDeg: [8, 60],
        startDeg: 8,
        stowDeg: 180,
        slewRate: 12,
        luffRate: 6,
        hookDrop: 0.8,
        hookSpeed: 0.4,
        // (Just behind the bogie: at z 3.08, beside the crane, they stood stowed over the second axle's tyres, which came through them. 21 Nov 2026.)
        legs: { at: [1.17, 0.8, 4.55], reach: 0.6, drop: 1.1, rate: 0.2, set: 22000, stiffness: 3000000, damping: 120000, mu: 0.9 },
      },
      body: {
        rub: { ends: [-3.42, 4.85], half: 1.2, sides: 1.25, length: 4.1, mid: 0.7, y: 0.95 },
        posts: [-2.4, -0.9, 0.6, 2.1, 3.6],
        footEngine: { z: [-2.5, -2.0, -1.5], r: 0.45 },
        footVR: [0.3, 1.5, 2.7, 3.9],
        points: [
          [-1.2, 0.9, -3.42],
          [1.2, 0.9, -3.42],
          [-1.25, 0.95, 4.85],
          [1.25, 0.95, 4.85],
          [-1.2, 3.12, -3.1],
          [1.2, 3.12, -3.1],
          [-1.2, 3.12, -1.5],
          [1.2, 3.12, -1.5],
          [-1.25, 2.15, 0.2],
          [1.25, 2.15, 0.2],
          [-1.25, 2.15, 2.3],
          [1.25, 2.15, 2.3],
          [0, 3.05, 3.5],
          [0, 0.4, -1.95],
          [0, 0.4, 2.15],
          [0, 0.4, 3.55],
        ],
        stiffness: 1200000,
        damping: 120000,
      },
    },
    /**
     * THE LOCHABER SCOUT: a short-wheelbase utility 4x4 (owner, Nov 2026: "a smaller scout
     * vehicle", and then a picture: separate rounded front wings standing proud of a narrower
     * bonnet, the two lamps in one pale surround with the grille, a white hard top, tyres
     * standing out beyond the body). An original design of that kind (the short-wheelbase
     * utility 4x4s of the 1960s to 80s); no real maker's name, badge or exact shape. Laid
     * out to that kind's real proportions (the one in the picture's class: 3.84 m long,
     * 1.67 wide, 1.95 high on a 2.29 m wheelbase, about 1.5 to 1.7 t): 2.28 m wheelbase,
     * 1.42 m track, 0.8 m tyres, 3.8 m bumper to tail, 1.6 m over the body, 1.95 high, 1.6 t.
     * Nothing of her is the Ranger's: her engine (a four), running gear, cab and body are
     * drawn for her at her own size (view/truck/scout.ts; her works: view/truck/works.ts).
     */
    scout: {
      stackCap: null, // (no capped stack of the Ranger's: view/stackCap.ts)
      id: 'scout',
      // Her slots (CONFIG.catalogue: see the Ranger's `truck.slots`).
      // (A DIESEL four: she was a petrol four from run 2, P4 to change set 187, that engine kept as
      // `CONFIG.engines.petrolFour`; owner, 22 Nov 2026: "make her a diesel like the Land Cruiser".)
      slots: { engine: 'engine diesel light', starter: 'starter light', charging: 'charging dynamo', battery: 'battery light', radiator: 'radiator light', fuelPump: 'fuelPump diesel', fuelFilter: 'fuelFilter diesel', injection: 'injection diesel light', carburettor: null, plugs: null, distributor: null, coil: null, gearbox: 'gearbox light', axleFront: 'axle light', axleRear: 'axle light', axleRear2: null, wheel: 'wheel light' },
      name: 'Lochaber Scout',
      mass: 1600,
      com: [0, 0.7, -0.08],
      inertia: { pitch: 1750, yaw: 1900, roll: 600 },
      axles: { front: { z: -1.14, halfTrack: 0.71 }, rear: { z: 1.14, halfTrack: 0.71 } },
      wheel: { radius: 0.4, width: 0.26, inertia: 2.2 },
      // Soft, long-travel springs for her weight (about 1.5 Hz): she stands with 0.2 m of spring out of 0.3.
      suspension: { maxLength: 0.3, minLength: 0.08, front: { stiffness: 40000, damping: 2600 }, rear: { stiffness: 38000, damping: 2400 }, bumpStiffness: 200000, bumpDamping: 5000 },
      steering: { maxDeg: 36, rate: 2, turns: 3 },
      drag: 1.0,
      // A 3.4 litre four-cylinder DIESEL, naturally aspirated, indirect injection, as the 80s
      // utility 4x4s of her kind had (the type's published figures: 90 to 98 hp at 3500 rpm,
      // 217 to 226 N m at 2000 to 2200): here 226 N m at 2200 and 98 hp at 3500 at the flywheel,
      // governed at 3600. A small, quick-revving diesel: lighter flywheel and friction than the
      // trucks' big slow engines, a diesel's compression to turn over (her starter pulls harder
      // than the petrol four's did).
      engine: {
        fuel: 'diesel',
        torqueCurve: [
          [0, 0],
          [200, 55],
          [500, 140],
          [900, 186],
          [1400, 210],
          [2200, 226],
          [2800, 218],
          [3500, 200],
          [3800, 150],
        ],
        idleRpm: 650,
        maxRpm: 3600,
        inertia: 0.3,
        friction: 12,
        frictionPerRpm: 0.02,
        starter: { torque: 115, freeRpm: 290, fireRpm: 130, fireTime: 0.65 },
        stoppedDrag: 26,
        cylinders: 4,
      },
      clutch: { capacity: 400 },
      // (Her diff lock locks front and back: owner, 21 Nov 2026.)
      diffLock: { front: true },
      // (FIVE gears since her diesel (change set 188), as the 80s utility 4x4s of her kind had, evenly stepped
      // (1.62), on a 4.9 axle: first in low about 6.6 km/h at full revs, a short 4x4's crawl; fifth near
      // direct, 109 km/h at the governor on paper, and in the model she holds 97 km/h on the flat with
      // the revs at her best power (3500). Fourth is the hill gear now: 65 km/h at 3000 rpm. Her first
      // diesel's gearing (and the petrol four's) put top gear beyond what the engine could pull: owner,
      // 22 Nov 2026, "too high a fourth gear ... very hard to get it into fourth".)
      gearbox: { gears: [-6.3, 0, 7.0, 4.33, 2.67, 1.65, 1.02], lowRange: 2.4, axle: 4.9 },
      brakes: { front: 1200, rear: 780, hand: 1400, seized: 550 },
      tyre: { bristleStiffness: 220000 },
      // (Her rev counter for a diesel that revs to 3600: green where she pulls best.)
      dash: { revMax: 4000, revGreen: [1400, 3000], revAmber: 3300, revRed: 3500 },
      winch: { fairlead: [0, 0.6, -1.92], hookRest: [0, 0.6, -2.02], minCable: 0.6, pull: 20000, maxCable: 30, speed: 0.2, stiffness: 200000, damping: 20000 },
      towPoints: { front: [0.34, 0.6, -1.88], frontLeft: [-0.34, 0.6, -1.88], rear: [0, 0.5, 1.86], left: [-0.8, 0.7, 0.3], right: [0.8, 0.7, 0.3], roofLeft: [-0.76, 1.9, 0.5], roofRight: [0.76, 1.9, 0.5] },
      driverEye: [-0.38, 1.58, 0.3],
      passengerEye: [0.38, 1.58, 0.3],
      exit: [-1.5, 0, 0.0],
      exitPassenger: [1.5, 0, 0.0],
      boardReach: 2.4,
      doors: { driver: [-1.12, 0, 0.0], passenger: [1.12, 0, 0.0] },
      leanOut: { offset: [-0.6, -0.05, -0.2] },
      // A tailpipe under her right rear corner.
      exhaust: [0.6, 0.4, 1.86],
      // (Her snorkel: out of her right wing's back corner and up the front of her windscreen pillar to her roof, a ram head facing forward.)
      snorkel: { pipe: [[0.7, 1.0, -0.8], [0.86, 1.14, -0.7], [0.86, 1.86, -0.62]], head: [0.86, 1.92, -0.66], cap: 'ram', radius: 0.042, clamps: [[0.72, 1.02, -0.8], [0.86, 1.55, -0.53]], mass: 6, price: 110 },
      // The planks lie flat on two bars on her roof; the shovel along her left side; the strap and the rope hang on her right.
      // (Change set 270: her lifting bag in a cradle on her left side over the shovel, and drive-up ramps bought for her on her roof rack beside the planks: all her kit outside her.)
      kitStow: { plank: [-0.5, 2.03, 0.62], shovel: [-0.83, 1.1, 1.2], strap: [0.85, 1.02, 1.5], rope: [0.86, 1.04, 0.95], puller: [0.86, 1.0, 1.5], bag: [-0.95, 1.45, 1.35], ramp: [0.62, 2.0, 0.62] },
      loadFloor: { x: 0.66, z: [0.5, 1.7], y: 0.66 }, // (the floor behind the seats)
      lockers: [], // (her gear rides inside her, on the floor behind the seats)
      kitFlat: true,
      body: {
        rub: { ends: [-1.9, 1.84], half: 0.78, sides: 0.86, length: 1.45, mid: 0.0, y: 0.6 },
        posts: [-1.15, 0.1, 1.25],
        postRadius: 0.92,
        footEngine: { z: [-1.35, -0.95], r: 0.3 },
        footVR: [0.0, 0.75, 1.4],
        footRadius: 0.75,
        points: [
          [-0.78, 0.52, -1.9],
          [0.78, 0.52, -1.9],
          [-0.8, 0.52, 1.84],
          [0.8, 0.52, 1.84],
          [-0.74, 1.95, -0.45],
          [0.74, 1.95, -0.45],
          [-0.74, 1.95, 1.78],
          [0.74, 1.95, 1.78],
          [-0.84, 1.02, -1.6],
          [0.84, 1.02, -1.6],
          [0, 0.26, -1.14],
          [0, 0.26, 1.14],
        ],
        stiffness: 150000,
        damping: 15000,
      },
      // (Her shell's soft body, CONFIG.softBody, on a finer grid: she is small. The kind it was tuned on.)
      soft: { spacing: 0.14 },
      fuelSystem: { capacity: 55 },
    },
    /**
     * THE KINTAIL WAYFARER: a four-door station wagon 4x4 with a V8 (owner, Nov 2026: "an 82
     * Land Cruiser (inspired) scout, with V8"). An original design of the kind of the big
     * square Japanese 4x4 wagons of the early 1980s: no real maker's name, badge, grille or
     * exact panels. Laid out to that kind's published figures (2.73 m wheelbase, about 4.75 m
     * long, 1.80 wide, 1.80 to 1.85 high, 1.48 m track, 1.7 to 2.0 t, 7.50-16 tyres): 2.73 m
     * wheelbase, 1.47 m track, 0.8 m tyres, 4.74 m bumper to bumper, 1.80 wide, 1.82 high,
     * 1.95 t. Her own body, cab, running gear and V8 are drawn for her (view/truck/
     * wayfarer.ts; her works: view/truck/works.ts).
     *
     * Her V8 is a DIESEL (an eight-cylinder V of about 4.5 litres with a small turbocharger, some 130 hp and 330 N m),
     * so that her faults and their fixes are the diesel's like every truck's: the injection
     * pump and its stop lever, the lift pump's primer, the filter's bleed screw.
     */
    wayfarer: {
      stackCap: null, // (no capped stack of the Ranger's: view/stackCap.ts)
      // (Her shell's soft body on a finer grid than a truck's: CONFIG.softBody.)
      soft: { spacing: 0.16 },
      id: 'wayfarer',
      // Her slots (CONFIG.catalogue: see the Ranger's `truck.slots`).
      slots: { engine: 'engine diesel light', starter: 'starter light', charging: 'charging alternator', battery: 'battery light', radiator: 'radiator light', fuelPump: 'fuelPump diesel', fuelFilter: 'fuelFilter diesel', injection: 'injection diesel light', gearbox: 'gearbox light', axleFront: 'axle light', axleRear: 'axle light', axleRear2: null, wheel: 'wheel light' },
      name: 'Kintail Wayfarer',
      mass: 1950,
      com: [0, 0.76, -0.08],
      inertia: { pitch: 2900, yaw: 3100, roll: 760 },
      axles: { front: { z: -1.365, halfTrack: 0.735 }, rear: { z: 1.365, halfTrack: 0.735 } },
      wheel: { radius: 0.4, width: 0.21, inertia: 2.4 },
      // Soft, long-travel leaf springs for her weight (about 1.5 Hz).
      suspension: { maxLength: 0.3, minLength: 0.08, front: { stiffness: 48000, damping: 3100 }, rear: { stiffness: 46000, damping: 2900 }, bumpStiffness: 230000, bumpDamping: 5500 },
      steering: { maxDeg: 35, rate: 1.8, turns: 3.5 },
      drag: 1.3,
      // A V8 diesel: pulls from low down, about 135 hp at 3000.
      // A 4.5 litre V8 with a small turbocharger: 330 N m at 1900 once it is up, about 130 hp at
      // 3200; a small turbine, so it comes on quickly.
      engine: {
        torqueCurve: [
          [0, 0],
          [200, 80],
          [500, 170],
          [900, 240],
          [1400, 300],
          [1900, 330],
          [2400, 322],
          [3000, 310],
          [3400, 260],
        ],
        idleRpm: 600,
        maxRpm: 3200,
        inertia: 0.45,
        friction: 15,
        frictionPerRpm: 0.0234,
        starter: { torque: 120, freeRpm: 290, fireRpm: 130, fireTime: 0.65 },
        stoppedDrag: 32,
        cylinders: 8,
        turbo: { gain: 0.3, spoolRpm: 1000, fullRpm: 1700, rise: 0.5, fall: 1.2 },
      },
      clutch: { capacity: 560 },
      // (Five gears, a 1980s wagon's, a step of 1.56: 134 km/h flat out in fifth; first in low about 10 km/h at full revs.)
      gearbox: { gears: [-6.1, 0, 6.0, 3.83, 2.45, 1.56, 1.0], lowRange: 2.3, axle: 3.6 },
      brakes: { front: 1500, rear: 980, hand: 1750, seized: 650 },
      tyre: { bristleStiffness: 250000 },
      winch: { fairlead: [0, 0.6, -2.13], hookRest: [0, 0.6, -2.23], minCable: 0.6, pull: 25000, maxCable: 30, speed: 0.2, stiffness: 220000, damping: 22000 },
      towPoints: { front: [0.42, 0.45, -2.17], frontLeft: [-0.42, 0.45, -2.17], rear: [0, 0.52, 2.64], left: [-0.9, 0.72, 0.3], right: [0.9, 0.72, 0.3], roofLeft: [-0.84, 1.82, 0.6], roofRight: [0.84, 1.82, 0.6] },
      driverEye: [-0.42, 1.64, 0.34],
      passengerEye: [0.42, 1.64, 0.34],
      exit: [-1.6, 0, 0.0],
      exitPassenger: [1.6, 0, 0.0],
      boardReach: 2.5,
      doors: { driver: [-1.22, 0, 0.0], passenger: [1.22, 0, 0.0] },
      leanOut: { offset: [-0.62, -0.05, -0.2] },
      dash: { revMax: 4000, revGreen: [1000, 2600], revAmber: 3000, revRed: 3200 },
      exhaust: [0.62, 0.42, 2.62],
      // (Her snorkel: out of her right wing's back corner and up beside her windscreen pillar to her roof, a ram head facing forward.)
      snorkel: { pipe: [[0.85, 1.12, -0.82], [0.96, 1.24, -0.74], [0.96, 1.82, -0.58]], head: [0.96, 1.88, -0.62], cap: 'ram', radius: 0.045, clamps: [[0.86, 1.135, -0.82], [0.96, 1.5, -0.5]], mass: 7, price: 120 },
      // The planks lie flat on her roof rack; the shovel along her left side; the strap and the rope hang on her right.
      // (Change set 270: her lifting bag in a cradle on her left side behind the shovel, ramps on her roof rack: all her kit outside her.)
      kitStow: { plank: [-0.5, 1.885, 0.9], shovel: [-0.93, 1.08, 1.6], strap: [0.93, 1.05, 2.1], rope: [0.94, 1.07, 1.55], bag: [-1.05, 1.45, 2.15], ramp: [0.64, 1.855, 0.9] },
      loadFloor: { x: 0.76, z: [0.6, 2.5], y: 0.74 }, // (the load floor behind the back seats)
      lockers: [], // (her gear rides inside her, on the floor behind the seats)
      kitFlat: true,
      body: {
        rub: { ends: [-2.12, 2.64], half: 0.86, sides: 0.92, length: 2.1, mid: 0.26, y: 0.6 },
        posts: [-1.45, -0.3, 0.85, 2.0],
        postRadius: 0.95,
        footEngine: { z: [-1.65, -1.2, -0.8], r: 0.4 },
        footVR: [0.1, 0.95, 1.8],
        footRadius: 0.78,
        points: [
          [-0.84, 0.5, -2.12],
          [0.84, 0.5, -2.12],
          [-0.86, 0.5, 2.62],
          [0.86, 0.5, 2.62],
          [-0.84, 1.82, -0.3],
          [0.84, 1.82, -0.3],
          [-0.84, 1.82, 2.55],
          [0.84, 1.82, 2.55],
          [-0.9, 1.1, -1.9],
          [0.9, 1.1, -1.9],
          [0, 0.26, -1.365],
          [0, 0.26, 1.365],
        ],
        stiffness: 160000,
        damping: 16000,
      },
      fuelSystem: { capacity: 90 },
    },
    /**
     * THE STRATHMORE COLOSSUS (run 4, H3): a heavy ballast tractor, of the kind that drew tank
     * transporter trailers in the 1950s. An original design: no real maker's name, badge or
     * shape. Twenty tonnes with her ballast box full (the weight on her driven bogie is her
     * grip), six wheels on 1.4 m tyres, all driven with the front axle engaged, a straight
     * eight of 18 litres and about 330 hp, six gears and a low range, 45 km/h. She has the
     * pull and the brakes for the Cromarty Sixty with a tank on her: about ninety tonnes in
     * all. Too wide and heavy for a light bridge; her own drawing is view/truck/colossus.ts.
     */
    colossus: {
      stackCap: null, // (no capped stack of the Ranger's: view/stackCap.ts)
      id: 'colossus',
      name: 'Strathmore Colossus',
      mass: 20000,
      com: [0, 1.5, 0.6],
      inertia: { pitch: 125000, yaw: 132000, roll: 26000 },
      axles: { front: { z: -2.6, halfTrack: 1.2 }, rear: { z: 1.9, halfTrack: 1.2 }, rear2: { z: 3.4, halfTrack: 1.2 } },
      wheel: { radius: 0.7, width: 0.42, inertia: 55 },
      suspension: { maxLength: 0.4, minLength: 0.1, front: { stiffness: 420000, damping: 26000 }, rear: { stiffness: 480000, damping: 28000 }, bumpStiffness: 2500000, bumpDamping: 60000 },
      steering: { maxDeg: 32, rate: 0.9, turns: 3 },
      drag: 5,
      // A straight eight of 18 litres: 1400 N m at 1200, about 330 hp at 2000.
      engine: {
        torqueCurve: [
          [0, 0],
          [200, 400],
          [500, 950],
          [900, 1330],
          [1200, 1400],
          [1600, 1350],
          [2000, 1180],
          [2300, 850],
          [2500, 400],
        ],
        idleRpm: 500,
        maxRpm: 2200,
        inertia: 5,
        friction: 110,
        frictionPerRpm: 0.06,
        starter: { torque: 900, freeRpm: 250, fireRpm: 115, fireTime: 0.8 },
        stoppedDrag: 200,
        seizedDrag: 250000,
        cylinders: 8,
      },
      clutch: { capacity: 2400 },
      // (Six gears, evenly stepped, 47 km/h flat out in sixth; first about 6 km/h at full revs, and half that in low range: her crawl with ninety tonnes.)
      gearbox: { gears: [-7.2, 0, 7.9, 5.22, 3.45, 2.28, 1.51, 1.0], lowRange: 2.0, axle: 12.3 },
      brakes: { front: 30000, rear: 30000, hand: 40000, seized: 15000 },
      tyre: { bristleStiffness: 2000000 },
      winch: { fairlead: [0, 0.98, -3.9], hookRest: [0, 0.98, -4.02], maxCable: 60, pull: 200000, speed: 0.18, stiffness: 1200000, damping: 120000 },
      towPoints: { front: [0.7, 0.8, -3.94], frontLeft: [-0.7, 0.8, -3.94], rear: [0, 0.95, 4.22], left: [-1.4, 1.6, 2.5], right: [1.4, 1.6, 2.5], roofLeft: [-1.25, 3.05, -0.2], roofRight: [1.25, 3.05, -0.2] },
      driverEye: [-0.5, 2.55, -0.32],
      passengerEye: [0.5, 2.55, -0.32],
      exit: [-2.3, 0, -0.5],
      exitPassenger: [2.3, 0, -0.5],
      boardReach: 3.6,
      doors: { driver: [-1.6, 0, -0.5], passenger: [1.6, 0, -0.5] },
      leanOut: { offset: [-0.95, -0.06, -0.3] },
      exhaust: [1.1, 3.3, 0.9],
      // (Her snorkel: out of her bonnet's right side at its back and up beside her cab's front corner, a mushroom on top.)
      snorkel: { pipe: [[0.6, 1.9, -1.38], [1.0, 1.9, -1.38], [1.0, 2.62, -1.38]], head: [1.0, 2.72, -1.38], cap: 'mushroom', radius: 0.07, clamps: [[1.0, 1.82, -1.38], [1.0, 2.3, -1.25]], mass: 15, price: 190 },
      kitStow: { plank: [-1.45, 1.9, 2.5], shovel: [1.45, 2.0, 2.5], strap: [1.47, 1.8, 3.5], rope: [1.47, 1.8, 1.6], bag: [0.6, 2.5, 1.4] },
      // (The top of her ballast box carries the repair gear and loose parts.)
      loadFloor: { x: 1.3, z: [1.1, 4.0], y: 2.36 },
      // (Her work lights: standing on her cab's roof at its back edge, over her ballast box; lower down they hid her back window.)
      workLights: { lamps: [1, -1].map((s) => ({ mount: [0.95 * s, 3.05, 0.68], at: [0.95 * s, 3.15, 0.74], aim: [0.4 * s, 2.36, 3.0] })), on: 'roof' },
      lockers: [],
      body: {
        rub: { ends: [-3.9, 4.2], half: 1.3, sides: 1.45, length: 3.6, mid: 0.2, y: 1.0 },
        posts: [-2.9, -1.0, 1.0, 3.0],
        postRadius: 1.5,
        footVR: [-0.2, 1.6, 3.2],
        footEngine: { z: [-3.2, -2.5, -1.8], r: 0.5 },
        footRadius: 1.3,
        points: [
          [-1.4, 0.9, -3.9],
          [1.4, 0.9, -3.9],
          [-1.4, 0.95, 4.2],
          [1.4, 0.95, 4.2],
          [-1.25, 3.05, -1.2],
          [1.25, 3.05, -1.2],
          [-1.25, 3.05, 0.8],
          [1.25, 3.05, 0.8],
          [-1.4, 2.3, 4.1],
          [1.4, 2.3, 4.1],
          [-0.6, 2.14, -3.7],
          [0.6, 2.14, -3.7],
          [0, 0.45, -2.6],
          [0, 0.45, 1.9],
          [0, 0.45, 3.4],
        ],
        stiffness: 1500000,
        damping: 150000,
      },
      fuelSystem: { capacity: 450 },
    },
    /**
     * THE CROMARTY SIXTY (run 4, H3): a sixty-ton drawbar low trailer, of the kind tank
     * transporters towed in the 1940s and 50s. An original design: no real maker's name or
     * shape. A flat steel deck 1.15 m up and 3.4 m wide on a steering front axle and a
     * two-axle bogie (each "wheel" of the model is a row of twin wheels, 0.8 m of tread),
     * folding ramps at her tail, a winch at the deck's head, a drawbar at the front. 14 t
     * empty. She carries a truck or a tank winched up her ramps (`deck`, sim/deck.ts) and is
     * towed by any truck's rear hook (`trailer`, above at CONFIG.truck.trailer). Laden with a
     * tank she presses the ground about four times as hard as a Ranger: she wants a firm road.
     */
    sixty: {
      stackCap: null, // (no capped stack of the Ranger's: view/stackCap.ts)
      id: 'sixty',
      name: 'Cromarty Sixty',
      slots: { engine: null, starter: null, charging: null, battery: null, radiator: null, fuelPump: null, fuelFilter: null, injection: null, gearbox: null, axleFront: null, axleRear: null, axleRear2: null, wheel: null },
      mass: 14000,
      com: [0, 0.95, 0.5],
      inertia: { pitch: 105000, yaw: 118000, roll: 13000 },
      axles: { front: { z: -3.6, halfTrack: 1.2 }, rear: { z: 2.9, halfTrack: 1.2 }, rear2: { z: 4.1, halfTrack: 1.2 } },
      trailer: { pivot: [0, 0.75, -3.6], bar: 2.4, reach: 0.9, stiffness: 8000000, damping: 500000, coupleSpeed: 2, settle: 0.4, clear: 2 },
      noWinch: false,
      wheel: { radius: 0.5, width: 0.8, inertia: 30 },
      // (Stiff: 2 cm down empty, 10 with a tank on her.)
      suspension: { maxLength: 0.22, minLength: 0.05, front: { stiffness: 1300000, damping: 60000 }, rear: { stiffness: 1300000, damping: 60000 }, bumpStiffness: 6000000, bumpDamping: 150000 },
      steering: { maxDeg: 50, rate: 8, turns: 1 },
      drag: 5,
      brakes: { front: 40000, rear: 40000, hand: 60000, seized: 20000 },
      tyre: { bristleStiffness: 4000000 },
      deck: { rail: [[8.2, 0], [5.0, 1.15]], stop: -1.5, capacity: 60000, side: 0.6, alignDeg: 20, settle: 0.8, home: 0.9, letGo: 1, rampUpDeg: 100 },
      winch: { fairlead: [0, 1.45, -4.3], hookRest: [0, 1.45, -4.2], maxCable: 25, minCable: 0.6, speed: 0.14, pull: 260000, stiffness: 1500000, damping: 150000 },
      towPoints: { front: [0, 0.75, -3.6], rear: [0, 0.85, 5.05], left: [-1.7, 1.0, 0.5], right: [1.7, 1.0, 0.5], roofLeft: [-1.7, 1.2, 0.5], roofRight: [1.7, 1.2, 0.5] },
      exhaust: [0, 0.3, 0],
      snorkel: null,
      kitStow: { plank: [-1.75, 0.9, 0.5], shovel: [1.75, 0.9, 0.5], strap: [1.75, 0.9, 1.5], rope: [1.75, 0.9, -0.5], lash: [1.75, 1.0, -2.2], bag: [1.2, 1.29, -3.9] },
      loadFloor: { x: 1.5, z: [-4.3, 4.8], y: 1.15 },
      stores: null,
      lockers: [],
      boardReach: 0,
      body: {
        rub: { ends: [-4.7, 5.05], half: 1.6, sides: 1.72, length: 4.6, mid: 0.2, y: 0.9 },
        posts: [-3.6, -1.2, 1.2, 3.6],
        postRadius: 1.75,
        footEngine: { z: [], r: 0.1 },
        footVR: [-3.0, -1.0, 1.0, 3.0],
        footRadius: 1.6,
        points: [
          [-1.7, 0.95, -4.7],
          [1.7, 0.95, -4.7],
          [-1.7, 0.95, 5.05],
          [1.7, 0.95, 5.05],
          [-1.7, 1.2, 0],
          [1.7, 1.2, 0],
          [0, 0.55, -1.2],
          [0, 0.55, 1.0],
        ],
        stiffness: 2000000,
        damping: 200000,
      },
    },
    /**
     * THE KELSO ENGINE CRANE (change set 222; owner, 23 Nov 2026: "a mobile crane for this
     * workshop so I can install an engine without having to spawn in the big wrecker"; he chose
     * the rolling kind over a fixed gantry). The workshop's hand-hydraulic engine crane: two legs
     * on small wheels that run in under a truck's front, a mast with a boom raised by a hand pump
     * and its ram, a chain hoist, a counterweight and a push handle at the back. An original design.
     *
     * To the model she is a small vehicle with no engine (`trailer`, never coupled: `reach` 0),
     * so her hook, its load swinging under her boom's head, a guiding hand, an engine seated in
     * its bay and lifted out of one are all the wrecker's (sim/hoist.ts). Her `crane.hand`: her
     * boom (`jibUp` / `jibDown`) and chain (`hoistIn` / `hoistOut`) are worked by hand, no engine
     * needed, at `luffRate` and `winch.speed`; it does not slew. Her design frame's +z is along her
     * legs (where her boom reaches, slew 0); her handle is at -z. A player pushes her by her
     * handle (`CONFIG.workCrane`, sim/workCrane.ts); she is not solid to the trucks (her legs go
     * under them), nor they to her. Her lift is her hoist's `pull`: more than that (a truck's
     * engine still bolted in) and the chain slips; past her legs a heavy load tips her.
     */
    kelso: {
      stackCap: null,
      id: 'kelso',
      name: 'Kelso engine crane',
      soft: null,
      slots: { engine: null, starter: null, charging: null, battery: null, radiator: null, fuelPump: null, fuelFilter: null, injection: null, gearbox: null, axleFront: null, axleRear: null, axleRear2: null, wheel: null },
      // (Steel legs, mast and boom, and a counterweight of iron plates behind the mast: she stands with an engine hung out over her legs.)
      mass: 380,
      com: [0, 0.35, -0.25],
      inertia: { pitch: 160, yaw: 170, roll: 45 },
      // Her wheels: two at the legs' ends (`rear`, +z: out past where her hook hangs, so an engine hung over her legs does not tip her), two castors under her base (`front`).
      axles: { front: { z: -0.45, halfTrack: 0.42 }, rear: { z: 1.85, halfTrack: 0.38 } },
      trailer: { pivot: [0, 0.9, -0.85], bar: 1, reach: 0, stiffness: 0, damping: 0, coupleSpeed: 0, settle: 1, clear: 0 },
      noWinch: false,
      wheel: { radius: 0.075, width: 0.05, inertia: 0.02 },
      suspension: { maxLength: 0.04, minLength: 0.01, front: { stiffness: 220000, damping: 10000 }, rear: { stiffness: 220000, damping: 10000 }, bumpStiffness: 900000, bumpDamping: 20000 },
      steering: { maxDeg: 0, rate: 1, turns: 1 },
      drag: 0.5,
      brakes: { front: 120, rear: 120, hand: 160, seized: 60 },
      tyre: { bristleStiffness: 300000 },
      deck: null,
      // Her boom on the mast's head; luffed by the hand pump's ram from a little below level to 55 degrees.
      crane: {
        pivot: [0, 1.45, 0.02],
        length: 1.8,
        slewMaxDeg: 0,
        luffDeg: [-8, 55],
        startDeg: 10,
        stowDeg: 0,
        slewRate: 0,
        luffRate: 5,
        hookDrop: 0.25,
        hookSpeed: 0.12,
        legs: { at: [0.38, 0.06, 1.85], reach: 0, drop: 0, rate: 0, set: 0, stiffness: 0, damping: 0, mu: 0 },
        hand: true,
      },
      // The chain hoist: rated 2.5 t at the hook (a big engine and its gearbox, with room for a snatch; a truck's front, some 3 t and more, is beyond it), a few centimetres a second by hand; `speed` is its own (no engine).
      winch: { fairlead: [0, 1.45, 1.8], hookRest: [0, 1.2, 1.8], pull: 25000, maxCable: 2.2, minCable: 0.25, speed: 0.06, stiffness: 400000, damping: 20000 },
      towPoints: { front: [0, 0.9, -0.85] },
      exhaust: [0, 0.3, 0],
      snorkel: null,
      kitStow: { plank: [0, 0.3, 0], shovel: [0, 0.3, 0], strap: [0, 0.3, 0], rope: [0, 0.3, 0] },
      loadFloor: null,
      stores: null,
      lockers: [],
      boardReach: 0,
      body: {
        rub: { ends: [-0.9, 1.95], half: 0.45, sides: 0.5, length: 1.4, mid: 0.5, y: 0.15 },
        posts: [0],
        postRadius: 0.3,
        footEngine: { z: [], r: 0.1 },
        footVR: [-0.3],
        footRadius: 0.35,
        points: [
          [-0.42, 0.06, -0.55],
          [0.42, 0.06, -0.55],
          [-0.38, 0.05, 1.9],
          [0.38, 0.05, 1.9],
          [0, 0.4, -0.7],
          [0, 1.5, 0],
        ],
        stiffness: 300000,
        damping: 8000,
      },
    },
    /**
     * THE TORRIDON THANE (run 4): a heavy main battle tank of the 1960s and 70s, of the kind
     * of the British heavy tanks of that time. An original design: no real maker's name, badge
     * or exact shape. Laid out to that kind's published figures (about 55 t, 7.5 m of hull,
     * 3.5 m wide, 2.9 m to the turret roof, tracks 0.61 m wide at 2.72 m centres, six road
     * wheels a side, a 19 litre six of about 750 hp at 2100 rpm, six gears, 48 km/h).
     *
     * She is the first TRACKED kind (`track`, above at CONFIG.truck.track): she stands on
     * twelve road wheels, steers by her tracks, and at 55 t is far beyond any winch, crane or
     * deck in the game so far. Her engine is at the back under a deck lid (her "bonnet");
     * the driver sits in the middle of the bow with his head out of the hatch.
     * Her gun does nothing: she is a casualty, not a weapon.
     */
    thane: {
      stackCap: null, // (no capped stack of the Ranger's: view/stackCap.ts)
      // (Armour: no soft body.)
      soft: null,
      id: 'thane',
      name: 'Torridon Thane',
      // (Her own sizes of the big parts, `tank`: a truck's engine, starter or gearbox does not fit her. Her radiator and pumps are the heavy trucks'.)
      slots: { engine: 'engine diesel tank', starter: 'starter tank', charging: 'charging dynamo', battery: 'battery heavy', radiator: 'radiator heavy', fuelPump: 'fuelPump diesel', fuelFilter: 'fuelFilter diesel', injection: 'injection diesel heavy', gearbox: 'gearbox tank', axleFront: null, axleRear: null, axleRear2: null, wheel: null, trackL: 'track tank', trackR: 'track tank' },
      mass: 55000,
      com: [0, 1.2, 0.15],
      // (A box 7.5 m long, 3.5 wide and 2.4 high of her mass.)
      inertia: { pitch: 284000, yaw: 314000, roll: 82000 },
      // (Her first and last road wheels: what the rest of the game calls her axles.)
      axles: { front: { z: -2.4, halfTrack: 1.36 }, rear: { z: 2.4, halfTrack: 1.36 } },
      track: { stations: [-2.4, -1.44, -0.48, 0.48, 1.44, 2.4], halfTrack: 1.36, width: 0.61, inertia: 420, steerRatio: 40, leverCurve: 2, steerTorque: 110000, trainDrag: 3000, offRolling: 4, walkOn: 3, walkSteer: 0.2, walkSpeed: 1.2, throwScrub: 0.45, throwTime: 1.5, wheelSeized: 9000, oilFrees: 0.34, spread: 2.4, sideMu: 0.62, scrub: 1.5, tear: 0.16, press: 3, brake: 60000, hand: 70000 },
      noWinch: true,
      wheel: { radius: 0.4, width: 0.34, inertia: 12 },
      // Short, stiff bogie springs (about 1.5 Hz): 11 cm of her 34 taken up standing.
      suspension: { maxLength: 0.34, minLength: 0.08, front: { stiffness: 400000, damping: 26000 }, rear: { stiffness: 400000, damping: 26000 }, bumpStiffness: 4000000, bumpDamping: 100000 },
      steering: { maxDeg: 0, rate: 2.5, turns: 0.3 },
      drag: 7,
      // A 19 litre six: 2650 N m at 1400, about 750 hp at 2100.
      engine: {
        torqueCurve: [
          [0, 0],
          [200, 600],
          [500, 1500],
          [900, 2300],
          [1400, 2650],
          [1800, 2620],
          [2100, 2540],
          [2300, 2100],
          [2500, 1100],
        ],
        idleRpm: 600,
        maxRpm: 2200,
        inertia: 7,
        friction: 150,
        frictionPerRpm: 0.077,
        starter: { torque: 1500, freeRpm: 240, fireRpm: 110, fireTime: 0.8 },
        stoppedDrag: 320,
        seizedDrag: 400000,
        cylinders: 6,
      },
      clutch: { capacity: 4200 },
      // (Her cooling: the one rule since change set 260, her radiator sized for her own 540 kW.
      // Owner, 21 Nov 2026: "a brand new tank overheats very quickly": she had a truck's.)
      // (Six gears, stepped 1.54: 48 km/h flat out in sixth; first about 5.5 km/h at full revs. No low range.)
      gearbox: { gears: [-8.0, 0, 8.64, 5.61, 3.64, 2.37, 1.54, 1.0], lowRange: 1, axle: 6.6 },
      brakes: { front: 60000, rear: 60000, hand: 70000, seized: 30000 },
      // Steel plates with rubber pads: a little less grip on a hard road than a tyre, and they roll harder.
      tyre: { mu: 0.75, rolling: 0.03, bristleStiffness: 6000000 },
      winch: { fairlead: [0, 1.0, -3.8], hookRest: [0, 1.0, -3.85] },
      towPoints: { front: [0, 0.95, -3.82], rear: [0, 0.95, 3.72], left: [-1.7, 1.3, 0.3], right: [1.7, 1.3, 0.3], roofLeft: [-1.2, 2.85, 0.4], roofRight: [1.2, 2.85, 0.4] },
      driverEye: [0, 1.98, -2.35],
      passengerEye: [0.55, 3.15, 0.35],
      exit: [-2.5, 0, -2.3],
      exitPassenger: [2.5, 0, 0.3],
      boardReach: 4.2,
      doors: { driver: [-1.9, 0, -2.3], passenger: [1.9, 0, 0.3] },
      leanOut: { offset: [-0.25, 0.1, -0.2] },
      // Two pipes out of the back of her engine deck.
      exhaust: [0.6, 1.3, 3.84],
      snorkel: null,
      kitStow: { plank: [-1.72, 1.52, 1.2], shovel: [1.72, 1.5, -0.6], strap: [1.74, 1.42, 1.9], rope: [1.74, 1.42, 1.0], bag: [-0.5, 1.62, 3.6] },
      loadFloor: null,
      // (What repair gear she is given rides on her engine deck, as a tank's stowage did.)
      stores: { x: 0.85, z: [1.75, 3.3], y: 1.475 },
      lockers: [],
      kitFlat: false,
      dash: { revMax: 2600, revGreen: [1000, 1900], revAmber: 2100, revRed: 2250, tempWarn: 98, oilWarn: 1.0, lit: 0.85, tyreBar: 3.6 },
      body: {
        rub: { ends: [-3.75, 3.7], half: 1.6, sides: 1.76, length: 3.3, mid: 0, y: 1.0 },
        posts: [-2.6, -0.9, 0.9, 2.6],
        postRadius: 1.75,
        footEngine: { z: [1.6, 2.4, 3.1], r: 0.6 },
        footVR: [-1.5, 0.3, 2.2],
        footRadius: 1.7,
        points: [
          [-1.6, 0.9, -3.75],
          [1.6, 0.9, -3.75],
          [-1.6, 0.9, 3.7],
          [1.6, 0.9, 3.7],
          [-1.0, 2.9, -0.9],
          [1.0, 2.9, -0.9],
          [-1.0, 2.9, 1.2],
          [1.0, 2.9, 1.2],
          [-1.7, 1.7, -3.2],
          [1.7, 1.7, -3.2],
          [-1.7, 1.7, 3.5],
          [1.7, 1.7, 3.5],
          // Her belly plate.
          [-0.9, 0.5, -2.2],
          [0.9, 0.5, -2.2],
          [0, 0.5, 0],
          [-0.9, 0.5, 2.4],
          [0.9, 0.5, 2.4],
        ],
        stiffness: 4000000,
        damping: 400000,
      },
      fuelSystem: { capacity: 950 },
    },
  },
  /**
   * RUMOURED WRECKS (docs/REAL_PLACES_PLAN.md R2; the owner, 27 Nov 2026: "the vehicles are not
   * predefined on the maps ... I've heard a rumour that there's a truck in this condition, in this
   * location, this general direction"; sim/rumours.ts). On a real place (`Region.rumours`) no
   * wreck stands where the map says: each game deals `projects` nearly whole trucks and `donors`
   * wrecks worth only their parts from a pool of SITES worked out from the ground itself (`sites`:
   * a candidate every `step` m, kept if `margin` m in from the edge, `fromBarn` m or more from the
   * barn, `aboveSea` m above the sea, its ground no steeper than `slope` (rise over run), clear of
   * trees and solid things by `clear` m, and not on a track (none within `offTrack` m); by a track
   * if one is within `byTrack` m, in the trees if `wood` or more trees stand within 20 m). Dealt
   * at least `apart` m from each other. They are there from the start, unseen on the map.
   *
   * The radio (the menu's "The radio" page; works within `barnReach` m of the barn, or from any
   * cab seat) passes on one tip at a time when listened to, at most `open` tips not yet found at
   * once. A tip says which way from the barn and how far, roughly: the bearing it gives is up to
   * `skew` degrees off the truth, the wedge drawn `spread` degrees either side of it; the distance
   * up to `far` of it off, the wedge `depth` of it deep. A wreck is FOUND when anyone comes within
   * `findWithin` m of her (heard of or not); found pays `rewards.foundWreck`.
   * `ages`: a project's and a donor's decay range; `donorRolled`: share of donors on their side.
   * `kinds`: what kinds of vehicle the wrecks may be. On the paper map each tip is a pencilled wedge (`mapInk`), a found wreck a cross.
   */
  rumours: {
    projects: 3,
    donors: 2,
    sites: { step: 70, margin: 80, fromBarn: 350, aboveSea: 2, slope: 0.14, clear: 4.5, offTrack: 7, byTrack: 22, wood: 6 },
    apart: 400,
    barnReach: 30,
    open: 2,
    skew: 12,
    spread: 20,
    far: 0.15,
    depth: 0.35,
    findWithin: 35,
    ages: { project: [0.3, 0.65], donor: [0.8, 1] },
    donorRolled: 0.4,
    /** How long a tip stays on the notice board when heard (s). */
    say: 14,
    kinds: ['ranger', 'scout', 'wayfarer', 'surveyor', 'drover'],
  },
  /**
   * DECAY: how a wreck differs from the next (sim/decay.ts; docs/WRECKS_AND_VEHICLES_PLAN.md D1).
   * Each wreck's age is dealt within the range for how she came to be there (`ages`: one that
   * bogged was working lately; one that went over, a while ago; one left dead on the hill,
   * years). Age is how much of her paint has gone to rust (`rust`: at age 0, at age 1; your
   * own truck is drawn at `own`), how faded what is left is (`fade` at age 1), and past
   * `missingFrom` the chance that each door and bonnet side panel is gone (up to `missingMost`
   * at age 1). `liveries`: what she was painted, as a tint of the army green she is drawn in
   * (green, sand, grey-blue, oxide red). Age also lowers her water and her oil (sim/decay.ts).
   * `ages.start`: the trucks you start with are worn too (owner, 12 Nov 2026), each dealt her
   * own record anew every game; one with nothing wrong with her (the first page's box) only
   * looks her age: her tyres, brakes, water and oil are sound.
   */
  decay: {
    /**
     * SQUEAKY HINGES (owner, 17 Nov 2026: "make a bunch of different things squeaky, like the
     * doors ... and you can oil them"; sim/hinges.ts). Each hinge of a wreck is found dry, by
     * her age: 0 at `from` and below, rising to 1 (bone dry) at the oldest, each hinge
     * `spread` either way of that by its own luck. A dry hinge squeals as it is swung (the
     * doors, the bonnet's panels or lid) and her steering's kingpins as the wheel is turned;
     * each squirt of penetrating oil on it takes `perSquirt` off. Sound only: it opens as freely.
     */
    hinges: { from: 0.25, spread: 0.2, perSquirt: 0.7 },
    ages: { bogged: [0.05, 0.3], rolled: [0.25, 0.6], lost: [0.55, 1], start: [0.55, 1] },
    rust: [0.12, 1],
    own: 0.8,
    fade: 0.4,
    missingFrom: 0.35,
    missingMost: 0.75,
    /**
     * The other panels and fittings a wreck may have lost (plan step D2), each by its name in
     * the body's modules (view/truck/: `panel(...)`): gone with a chance that rises from
     * nothing at the age `from` to `most` at age 1. Nothing she needs to run and drive is here.
     */
    parts: [
      { id: 'load', from: 0.15, most: 0.9 },
      { id: 'hoops', from: 0.25, most: 0.8 },
      { id: 'lampL', from: 0.3, most: 0.55 },
      { id: 'lampR', from: 0.3, most: 0.55 },
      { id: 'tailgate', from: 0.4, most: 0.7 },
      { id: 'screenL', from: 0.45, most: 0.6 },
      { id: 'screenR', from: 0.45, most: 0.6 },
      { id: 'bedSideL', from: 0.5, most: 0.5 },
      { id: 'bedSideR', from: 0.5, most: 0.5 },
      { id: 'wingL', from: 0.55, most: 0.5 },
      { id: 'wingR', from: 0.55, most: 0.5 },
      { id: 'bonnetTop', from: 0.6, most: 0.5 },
      { id: 'rearWingL', from: 0.6, most: 0.4 },
      { id: 'rearWingR', from: 0.6, most: 0.4 },
    ],
    /**
     * Parts named after the list above was made (the parts register, sim/parts.ts, step R1),
     * gone with the same rule: mirrors, the front bumper, a one-piece windscreen. Dealt on a
     * stream of their own (`goneAtStart`), so the wrecks dealt before them are unchanged.
     */
    more: [
      { id: 'mirrorL', from: 0.3, most: 0.6 },
      { id: 'mirrorR', from: 0.3, most: 0.6 },
      { id: 'screen', from: 0.45, most: 0.6 },
      { id: 'bumper', from: 0.5, most: 0.3 },
    ],
    /**
     * Tyres and brakes (plan step D3). From the age `tyresFrom` each tyre may be down (the
     * chance rising to `tyresMost` at age 1): half of those soft (`soft`), half flat (`flat`).
     * Never missing. From `brakesFrom` each rear brake may have rusted on (to `brakesMost`).
     * `mossFrom`: moss begins on her upward faces at this age, and covers most of them at age 1.
     */
    tyresFrom: 0.3,
    tyresMost: 0.65,
    soft: 0.45,
    flat: 0.06,
    brakesFrom: 0.45,
    brakesMost: 0.7,
    mossFrom: 0.3,
    /** On this many estates in five the one left longest is another kind of vehicle than the Ranger (sim/simulation.ts): one of `wreckKinds`. (Named, so that a new kind of vehicle does not change which wreck an estate has.) */
    otherKinds: 2,
    wreckKinds: ['surveyor'],
    /** Rusted through: from the age `holesFrom` her big sheet panels (wings, bonnet, doors, bed sides) begin to have holes where the rust is, more of them to age 1. */
    holesFrom: 0.45,
    /**
     * WRECKAGE (view/truck/wreckage.ts; drawn only, for every kind of vehicle): `dents` how many
     * dents from age 0 to age 1, each `radius` m across and `depth` m deep (ranges; deeper the
     * older), put on her outer skin (within `skin` m of the outside of her); panes of glass gone
     * from age `glassFrom`, up to `glassMost` of them at age 1, and what is left grimed (`grime`:
     * how much more opaque the glass is at age 1, over `glassClear`, how opaque clean glass is;
     * both kept low: the owner, 21 Nov 2026, "make the glass clearer", it hid the way ahead). From `holesFrom` ALL her painted sheet metal can be rusted
     * through, not only the panels named for it.
     */
    wreck: { dents: [1, 9], radius: [0.28, 0.7], depth: [0.05, 0.17], skin: 0.22, glassFrom: 0.35, glassMost: 0.7, grime: 0.1, glassClear: 0.06 },
    liveries: [
      [1, 1, 1],
      [1.45, 1.3, 0.95],
      [0.8, 0.98, 1.3],
      [1.55, 0.72, 0.6],
    ],
  },
  /**
   * DAY AND NIGHT (view/skyView.ts; the clock is the world's: `WorldState.clock`, hours).
   *   length     real seconds for a whole day and night (1800: half an hour).
   *   start      the hour a game begins at.
   *   sunrise, sunset  the hours the sun comes over and goes under the horizon; at midday it
   *              stands `noonDeg` degrees up. It rises in the east and goes round by the south.
   *   The daylight is full with the sun `fullDeg` degrees up and gone with it `goneDeg` below
   *   the horizon (the twilight between). `dusk`: the sun's colour low down, and the glow on
   *   the horizon on its side of the sky as it rises and sets.
   *   night      what is left when it is gone: the sky's own glow is `glow` of the day's, in
   *              `colour`; the moon is a light of strength `moon` (the day's sun is about 1.3);
   *              the sky's colours. A game's night is a moonlit one: dark, not black.
   *   unlit      how bright the things that make their own colour (water, smoke, spray,
   *              birds) are drawn at night, against 1 by day.
   *   stars      how many.
   *   lamps      the truck's headlamps (switched in the cab; they want the master switch on):
   *              one beam from between them, `intensity` strong (candela-like: its light on
   *              the ground is intensity / distance^`decay`), reaching `range` m, `angleDeg`
   *              from its axis to its edge with a soft edge of `penumbra`, aimed `dipDeg` down.
   *              Only your own truck's beam lights the ground (one beam is all the headset
   *              is asked for); every truck's lenses glow.
   *   torch      on foot in the dark you have a head torch, on by itself below a daylight
   *              of `dark` (0 night .. 1 day): the same beam, weaker and wider.
   */
  /**
   * THE SKY'S FURNITURE (view/skyView.ts, view/cloudsView.ts).
   *   hills   the country beyond the estate, as two skylines drawn at the sky's distance: the
   *           nearer hills and the far mountains. Each: how high its tops stand above the
   *           horizon in degrees (least, most), how far off it is taken to be (m: as you
   *           climb, a nearer skyline sinks more), and how much of the haze's colour it has
   *           taken on (0 none .. 1 lost in it). `points`: how many round the horizon.
   *           `capFrom`: the far mountains' tops are capped (snow) above this share of
   *           their greatest height. Their shape comes from the estate's seed.
   *   clouds  drawn by a shader on one flat sheet `height` m above the estate's highest
   *           ground, kept over you out to `reach` m (thinning at its edge): a picture of soft
   *           noise `scale` m across, read `layers` times (1 or 2, a tier setting), cloud where
   *           it is over `cover` (lower: more cloud; a grey sky lowers it), the thick middles
   *           `shade` darker; drifting on the wind (`wind`: m/s east and south). `glow`: the
   *           share of their own colour they show whatever the light. Lit by the sun and the sky
   *           like everything else, so they redden at dusk and go dark at night.
   */
  sky: {
    hills: {
      points: 96,
      near: { deg: [0.8, 3.2], distance: 3200, haze: 0.5 },
      far: { deg: [2.5, 8.5], distance: 7000, haze: 0.72 },
      capFrom: 0.68,
    },
    clouds: { layers: 1, height: 380, scale: 2400, cover: 0.56, shade: 0.16, wind: [7, 2.5], reach: 2400, glow: 0.32 },
  },
  /**
   * ACCESS RATINGS AND RECOVERY PLANS (W3; sim/access.ts). How a stretch of the way to a wreck
   * is graded for a vehicle (0: nothing to it): `mud` per unit of softness beyond what she
   * needs (`firmWheels`, `firmTracks`: tracks spread her weight); `grade` per unit of climb
   * beyond `easyGrade` (doubled on soft ground; tracks: `gradeTracks` beyond `easyTracks`, a tank climbs far steeper); water to `wade` at her wading depth (her air
   * intake's height times `wadeShare`), and deeper than that `drown` (and more for each metre
   * over); a bridge over its limit `strain` for each tenth over, and `collapse` past its
   * snapping load; `offTrack` for leaving the track to reach her (beyond `onTrack` m), `trail`
   * on a trail's wheel marks. A route's rating is its worst stretch: under `ratings[0]` easy,
   * then fair, hard, very hard, and extreme from `ratings[3]`. The network's points are `node`
   * m apart, lines joined where they come within `meet` m. A truck tows one at least
   * `towShare` of her own mass; a tractor pulls the low trailer laden if she is `pullShare` of it.
   * The last stretch to a wreck is tried from the `approaches` nearest points of the network;
   * within `winchReach` m of one (a winch's cable) she may be winched to it instead: `winch`, and
   * `winchGrade` per unit of the pull's slope. Still worse than hard: CROSS-COUNTRY, the easiest
   * way over the open ground on a grid of `cross.step` m out to `cross.radius` m round her.
   * The board's and the radio's lines are worked out one at a time, `lineGap` s apart.
   */
  access: { node: 10, meet: 8, onTrack: 12, mud: 6, firmWheels: 0.3, firmTracks: 0.55, grade: 25, easyGrade: 0.08, easyTracks: 0.3, gradeTracks: 10, wade: 1.5, wadeShare: 0.8, drown: 8, strain: 2, collapse: 40, offTrack: 0.6, trail: 0.4, ratings: [0.6, 2, 5, 20], towShare: 0.35, pullShare: 0.22, approaches: 12, cross: { step: 12, radius: 360 }, winchReach: 45, winch: 3, winchGrade: 2, lineGap: 0.25 },
  /** (W6) The frame-rate check (App.startBench): at each place `settle` s to settle, then four ways for `face` s each. */
  bench: { settle: 2, face: 2.5 },
  /**
   * WEATHER AND WET GROUND (run 3, piece W1; src/sim/weather.ts). The weather is a run of
   * SPELLS (each a kind and a length in game hours), dealt ahead from the world's own random
   * number by `difficulty`'s weights, so the forecast is what will come. Rain wets the ground
   * everywhere; the ground's wetness (0 bone dry .. 1 waterlogged) is world state, one number
   * for open ground and one under the trees (rain is the same everywhere on a 3 km estate, so
   * two numbers ARE the whole map's wetness: a point's is the two blended by its tree cover).
   * Game hours: `day.length` s of play is 24 of them (75 s an hour), so a spell is minutes.
   *   kinds       `rain` 0..1 (heavy = 1), `cloud` 0..1 (how grey the sky is and how much the
   *               sun is lost), `fog` 0..1 (how close the haze comes), `hours` a spell's length
   *               (range). Showers rain in bursts: on for `burst` of each `period` h.
   *   difficulty  the chance of each kind for the next spell: `settled` (easy), `changeable`
   *               (normal), `wet` (hard). A spell is never followed by itself.
   *   ground      `normal`: the wetness the estate was designed at (its softness map is the
   *               ground at this wetness, so nothing changes until the weather does); `soak`:
   *               how fast heavy rain wets open ground (a share of what is left to wet, per h);
   *               `catch`: the share of the rain that gets through the trees; `dryOpen`,
   *               `dryForest`: drying (a share of the way back to `dry`, per h, halved under a
   *               full grey sky); `dry`: the driest the ground gets.
   *   soften      wetter than normal, soft ground gets softer: `rise` of the way to bog at
   *               waterlogged (soft ground goes first: `softFirst`); drier than normal it is
   *               firmer by `firm` per unit; `surface`: how much each surface takes it (grass,
   *               gravel, tarmac, bare earth).
   *   flood       the burns and tarns: `rise` m higher at full spate; spate climbs at `fill`
   *               per h in heavy rain and falls by `fall` of itself per h. The water spreads
   *               up to `widen` m beyond the channel's drawn edge as it rises.
   *   cover       tree cover for the wetness, counted on a grid of `cell` m: `full` trees in a
   *               cell is full forest.
   *   forecast    how many hours ahead the yard's forecast reads.
   *   view        (drawing only; the tiers set `drops` and `box`) rain streaks: `drops` in a
   *               box `box` m round the eyes, falling at `fall` m/s, `streak` m long; `fogFar`:
   *               how far you see in thick fog (m); `wetDark`: how much darker soaked ground is
   *               drawn; `dryPale`: how much paler bone-dry grass is.
   */
  weather: {
    kinds: {
      dry: { label: 'dry', rain: 0, cloud: 0.15, fog: 0, hours: [3, 8] },
      showers: { label: 'showers', rain: 0.75, cloud: 0.55, fog: 0, hours: [2, 5], burst: 0.4, period: 0.7 },
      steady: { label: 'steady rain', rain: 0.45, cloud: 0.85, fog: 0.25, hours: [2, 6] },
      heavy: { label: 'heavy rain', rain: 1, cloud: 1, fog: 0.4, hours: [1.5, 4] },
      fog: { label: 'fog', rain: 0, cloud: 0.7, fog: 1, hours: [1.5, 4] },
    },
    difficulty: {
      settled: { label: 'Settled (easy)', dry: 6, showers: 2, steady: 0.6, heavy: 0.2, fog: 1 },
      changeable: { label: 'Changeable', dry: 3, showers: 3, steady: 1.5, heavy: 0.8, fog: 1 },
      wet: { label: 'Wet (hard)', dry: 1.2, showers: 3, steady: 3, heavy: 2.2, fog: 1 },
    },
    start: 'changeable',
    ground: { normal: 0.35, soak: 0.4, catch: 0.55, dryOpen: 0.07, dryForest: 0.028, dry: 0.08 },
    soften: { rise: 0.85, softFirst: 0.6, firm: 0.9, surface: [1, 0.5, 0, 1] },
    flood: { rise: 0.5, fill: 0.45, fall: 0.3, widen: 2.5 },
    cover: { cell: 50, full: 18 },
    forecast: 14,
    view: { drops: 900, box: 16, fall: 9, streak: 0.55, fogFar: 160, wetDark: 0.22, dryPale: 0.35 },
  },
  /**
   * WORK LIGHTS (owner, 24 Nov 2026), the light they make: one wide flood from between a truck's
   * lamps (`CONFIG.truck.workLights`), aimed at the middle of where they point, lit while WORK
   * and her battery master switch are on.
   *   colour, intensity, range, decay, penumbra   as the headlamps' (CONFIG.day.lamps)
   *   angleDeg   the flood's half-width (deg): wide, to cover her deck
   *   near       on foot, the nearest truck with them lit within this many metres is lit by them
   *   ownLight   a TIER setting. false (the Quest): no light more than before; the game's one extra
   *              light goes, in the seat, to the headlamps first and then the work lights; on foot,
   *              to the nearest of the work lights and a generator's work lamp, else the head torch.
   *              true (the PC): the work lights have a light of their own beside it.
   *   size       the lamp's housing, wide by high by deep (m); `lens` its glass's radius (m)
   */
  workLights: { colour: 0xfff4dc, intensity: 45, range: 16, decay: 1, penumbra: 0.6, angleDeg: 55, near: 20, ownLight: false, size: [0.2, 0.14, 0.1], lens: 0.055 },
  day: {
    length: 1800,
    start: 10,
    sunrise: 6,
    sunset: 20,
    noonDeg: 52,
    fullDeg: 10,
    goneDeg: 7,
    dusk: { sun: 0xffb37a, horizon: 0xf0a070 },
    night: { glow: 0.2, colour: 0x8ea4c6, ground: 0x2b3038, moon: 0.3, moonColour: 0xbfd0ea, horizon: 0x1c2533, zenith: 0x080b14 },
    unlit: 0.22,
    stars: 700,
    lamps: { colour: 0xfff0cf, intensity: 95, range: 90, angleDeg: 27, penumbra: 0.7, decay: 1, dipDeg: 5, at: [0, 1.52, -3.2] },
    torch: { intensity: 7, range: 24, angleDeg: 34, dark: 0.3 },
  },
  /**
   * THE JET SUIT (docs/JET_SUIT_PLAN.md; owner, 27 Nov 2026): the Ardvreck jet suit, our own
   * design. Small turbines on the back and on each forearm; the triggers throttle the arms, the
   * back follows their mean; an arm's thrust is along where its hand points, reversed. Flown by
   * the wearer's own game (src/jetsuit/flight.ts), like the drone.
   *   pilot, dry   kg: the wearer, and the suit with an empty tank (its diesel: `density` kg/l)
   *   tank         litres of diesel it holds; `comesWith` what one off the barn's shelves starts with (sold
   *                there at `CONFIG.shop.kit.jetsuit`, change set 292; carried on any vehicle's stores)
   *   arm, back    full thrust of each group (N): two turbines on each arm, two on the back
   *   idle         a turbine's spool at idle (0..1 of full speed); `idleThrust` its share of full thrust there
   *   tauUp/tauDown how fast the spool follows the throttle (s, first order): a small turbine takes
   *                about two seconds from idle to full and less to run down
   *   startFor     s from lighting up to idle; `stopFor` s to run down to nothing after shutting down
   *   burn         litres a minute at full thrust, all six; `idleBurn` its share at idle.
   *                About 8 minutes' hover on a full tank (the owner: "a little bit more than" the
   *                real suit's 3 to 5)
   *   cdA          drag area (m²) sideways and `cdAUp` up and down; `rho` air (kg/m³)
   *   aimTilt      deg the VR controller's pointing is turned down to be the pod's exhaust (owner, 28 Nov
   *                2026: 90, so the exhaust comes out of the front of your fist, as a fist held up points up)
   *   yaw          turning by the arms' thrust (owner, 28 Nov 2026: "one forward, one back, and twist"): the
   *                pilot's `inertia` about the vertical (kg m², body, suit and arms out), `damp` (N m per
   *                rad/s: the body dragging and the pilot's own stiffening, so a small twist turns slowly and
   *                stops when let go), `most` deg/s at the most. Arms out 0.4 m, one full forward, one full
   *                back: about 100 deg/s
   *   desk         desktop: throttle `rate` a second held, arms swing to `armDeg` at `armRate` deg/s; with a
   *                controller's left stick at `padArmRate` (a thumb asks quicker than a key; owner, 28 Nov
   *                2026: either trigger is the throttle for both arms, the left stick the arms, the right looks)
   *   hardLanding  m/s down at touchdown said as a hard landing; `trunk` m up a tree trunk is solid
   *   burnEvery    s between the fuel burnt being sent to the host
   *   wearReach    VR: m from your chest the suit is put on with the trigger; `switchReach` m
   *                from the start switch on the left pod a right finger works it
   *   flame        drawn flames: `length` m at full thrust, `radius` m
   *   sound        its turbines, computed (change set 292, audio/jetSuitProcessor.js; small model-aircraft
   *                turbines, the owner's note): `gain`; `ref` m at which it is full volume; `full` Hz of the
   *                shaft flat out (112 000 rpm); `blades` of the compressor wheel (their whine, faded above
   *                `top` Hz); `roarHz` the jet's roar's pitch flat out; `lightOff` the share of idle spool
   *                where the kerosene lights off; `detune` how far apart a pair's two engines run; a compressor
   *                on its output (owner, 28 Nov 2026: flat out it "overwhelms the Quest speakers"): above `knee`
   *                of full scale the level rises only a `ratio`th as fast (flat out about 4 dB quieter than before)
   */
  jetSuit: {
    pilot: 80,
    dry: 28,
    density: 0.84,
    tank: 14,
    comesWith: 14,
    arm: 440,
    back: 660,
    idle: 0.35,
    idleThrust: 0.03,
    tauUp: 0.8,
    tauDown: 0.45,
    startFor: 3,
    stopFor: 2.5,
    burn: 2.2,
    idleBurn: 0.12,
    cdA: 0.8,
    cdAUp: 0.45,
    rho: 1.225,
    gravity: 9.81,
    aimTilt: 90,
    yaw: { inertia: 6, damp: 200, most: 120 },
    desk: { rate: 0.6, armDeg: 32, armRate: 70, padArmRate: 200 },
    hardLanding: 4,
    trunk: 6,
    burnEvery: 1,
    wearReach: 0.45,
    switchReach: 0.12,
    flame: { length: 0.55, radius: 0.045 },
    sound: { gain: 0.55, ref: 4, full: 1870, blades: 7, top: 15000, roarHz: 1400, lightOff: 0.6, detune: 0.006, knee: 0.15, ratio: 3 },
  },
  /**
   * The drone (drone/; Workboat World's, as the owner asked: "the handheld drone with the same
   * functionality as in the boat game"). A small camera quadcopter of the game's own design,
   * carried in the backpack, launched from the hand and flown from its camera: to scout the
   * track ahead, find the other truck, and take pictures.
   *
   * Flight (flight.ts): it holds its place when let alone (as a drone does, on its satellite
   * fix), and goes where the sticks ask at up to `speedMs` (m/s) across, `sportMs` with sport
   * held (scouting ahead), `cineMs` in cine (slow, for the shots); up and down at `climbMs`
   * (`cineClimbMs` in cine); its heading turns at up to `yawDegS` (`cineYawDegS`). It gets
   * there at `accelMs2` (m/s2; `cineAccelMs2` in cine), so a start, a stop or a turn is eased,
   * and it tips into its moves (up to `tiltDeg`) as a quadcopter does. Never lower than
   * `minAltM` over the ground, nor higher than `maxAltM` over the ground under it, nor further
   * than `rangeM` from you (its radio's reach). Its battery lasts `batteryS` real seconds of
   * flight; under `lowShare` it says so, and empty it flies itself home. Coming home it flies
   * at `sportMs` until `arriveM` from your hand. (It does not hit trees or buildings.)
   *
   * Its camera (the gimbal): held level whatever the drone is tipped to, its tilt from
   * `gimbalMinDeg` (straight down) to `gimbalMaxDeg`, its pan and tilt eased over `gimbalS`
   * (`cineGimbalS` in cine) for smooth shots; `fovDeg` wide (desktop; in VR the headset's).
   * `hud`: the home point's mark `markSize` of its distance across (the same size on the screen
   * near or far); the strip `stripW` m wide, `stripOut` m ahead of your eye and `stripDown` m
   * below it, redrawn `redrawHz` times a second. (Its photos: CONFIG.photos, in the game only.)
   * `hold`: where it sits in front of you in the hand on desktop (camera frame, m).
   */
  drone: {
    speedMs: 12,
    sportMs: 22,
    cineMs: 4,
    climbMs: 5,
    cineClimbMs: 1.5,
    yawDegS: 100,
    cineYawDegS: 30,
    accelMs2: 9,
    cineAccelMs2: 2.5,
    tiltDeg: 25,
    minAltM: 0.6,
    maxAltM: 150,
    rangeM: 2000,
    batteryS: 900,
    lowShare: 0.2,
    arriveM: 1.2,
    gimbalMinDeg: -90,
    gimbalMaxDeg: 20,
    gimbalS: 0.25,
    cineGimbalS: 0.9,
    fovDeg: 80,
    hud: { markSize: 0.05, stripW: 0.56, stripOut: 1.1, stripDown: -0.36, redrawHz: 5 },
    hold: [0.26, -0.2, -0.55],
  },
  audio: {
    /** Beyond this many metres the truck isn't heard. */
    range: 250,
    /**
     * The engine's voice (audio/engineVoice.ts): loops cut from recordings of real diesels,
     * driven by the engine model. I can measure a recording but not listen to it, so these are
     * set from measurements and want the owner's ear:
     *   loops     the recordings, slowest first. `rpm`: the engine speed at which the loop
     *             plays as recorded (a judgement from its measured beat: 21.75 beats a second
     *             taken as her idle, the others in proportion). Lower a loop's `rpm` and that
     *             part of the range sounds faster and higher; raise it and it sounds slower
     *             and deeper. `gain`: its share of the mix.
     *   rate      how far a loop may be slowed or sped (1 = as recorded).
     *   light     her loudness running with no fuel (overrun), against 1 at full fuel.
     *   motored   her loudness turning without firing (cranking, running down), at idle speed.
     *   load      the "working hard" layer: `gain` at full fuel, rising as fuel^curve; its
     *             pitch follows the revs as (rpm / `rpm`)^follow.
     *   tone      the top is rolled off above `light` Hz with no fuel, opening to `full` Hz
     *             at full fuel: she barks when the governor opens up.
     *   bass      a lift of `db` below `hz` (the recordings are old film sound, thin down low).
     *   starter   its loop plays as recorded at `rpm` of cranking speed (lower = it sounds
     *             faster), within `minRate`..`maxRate`.
     *   gearClunk the gear lever's recorded clunk.
     *   missDip   how far her voice drops for a cylinder that misses (cold, or air in the
     *             fuel): 0 not at all .. 1 silent for that beat. `click`: the starter
     *             solenoid's click on flat batteries (computed).
     *   beat      each cylinder's firing as its own blow, computed and laid over the
     *             recordings (audio/engineBeat.ts). `gain`: how loud the layer is. Each blow
     *             is a `thump` (at `thumpHz`: the block and stack; small speakers lose it), a
     *             `bark` (at `barkHz`: the exhaust) and a `knock` (noise at `knockHz`: the
     *             diesel's click, which carries the beat on the headset's speakers).
     *             `uneven`: how unlike the cylinders are (0 all alike: an even purr; more: a
     *             lope that repeats every two turns). `light`: a blow's strength with no fuel,
     *             against 1 at full. The layer fades from `fadeFrom` rpm to a share `atSpeed`
     *             of itself at `fadeTo`, where the blows run together. `duck`: how far the
     *             recordings step back at idle to let the beat through (0 not at all).
     *   synth     true: the computed engine sound instead (also what plays if the recordings
     *             fail to load; ?sound=synth in the address does the same).
     *   pipes     THE DIESEL'S PIPES (audio/pipesProcessor.js, from the owner's digger game,
     *             Muckabout): her firing computed cylinder by cylinder and blown through a
     *             manifold and an exhaust stack that ring as organ pipes do, with a silencer
     *             that opens with the load. It carries the beat and the bark under load; the
     *             recordings stay under it, quieter, for their whine and breath; the starter
     *             is still the recorded one. `on`: false gives the recordings and the computed
     *             beat as before (?sound=loops; ?sound=pipes gives the pipes with no recordings
     *             but the starter's). `gain`: how loud the pipes are. `loops`: how much of the
     *             recordings is left under them (1 all), `roar`: how much of the recorded
     *             "working hard" layer. `pipe`: the stack's length, m (longer rings lower).
     *             `size`: each kind's engine against the digger's six (bigger: every note
     *             lower). `turbo`: how loud a turbocharger's whistle and rush are at full
     *             boost (the boost is the engine model's, sim/turbo.ts: a kind without a
     *             turbocharger has none). `miss`: how much of a blow is left when a cylinder
     *             misses.
     *             `exhaust`: EACH KIND'S OWN EXHAUST, as drawn (owner, 19 Nov 2026: "the exhaust
     *             pipes are not the same design. So I'd like them to have slightly different
     *             exhaust notes"). Measured along her drawn pipe in m: `down` from the manifold
     *             to the silencer, `run` from the manifold to the tip; her pipe's `bore`
     *             (radius, m); her `silencer` box (radius, length, m); her `outlet` (`stack`:
     *             a vertical stack up by the cab, open to the sky, bright and barking; `tail`: a
     *             tailpipe low at her back under the body, darker, the chuff muffled by the
     *             ground and the body); `banks`: a vee engine's twin downpipes joined under her,
     *             the farther bank's this much longer (m), so its pulses arrive late and the
     *             two banks beat against each other (the V8's burble); `clatter`: how loud her
     *             combustion knock and injector tick ring her block (1 as the digger's; less on
     *             a four, whose fewer firings each stand out on their own: the Scout's
     *             "clicking", 19 Nov 2026). What follows (audio/truckAudio.ts `exhaustVoice`):
     *             the stack and manifold ring at lengths in step with her `run` and `down`
     *             against the Ranger's (`ref`: the Ranger keeps the voice the owner chose);
     *             a narrower pipe rings less and duller; a smaller silencer passes more of the
     *             bark (its cut-off goes as the box's volume to the -0.2), a tail outlet less.
     *             The Surveyor and the Carrier stand on the Ranger's front and its stack: theirs.
     */
    engine: {
      volume: 1.0,
      loops: [
        { name: 'idle', rpm: 560, gain: 1.0 },
        { name: 'low', rpm: 920, gain: 1.0 },
        { name: 'mid', rpm: 1400, gain: 0.9 },
        { name: 'high', rpm: 2250, gain: 1.0 },
      ],
      rate: { min: 0.25, max: 1.6 },
      /**
       * With the computed pipes on: above `from` times the fastest recording's rpm the
       * recordings fade, to `keep` of themselves at `to` times it, and the pipes carry the
       * voice (a small engine's top revs would play a loop far faster than it was recorded,
       * and its short turn is heard going round).
       */
      highFade: { from: 0.95, to: 1.18, keep: 0.12 },
      light: 0.55,
      motored: 0.7,
      load: { gain: 0.7, curve: 1.3, rpm: 1500, follow: 0.5 },
      tone: { light: 3200, full: 10000 },
      bass: { hz: 150, db: 5 },
      starter: { rpm: 200, minRate: 0.3, maxRate: 1.3, gain: 0.55 },
      gearClunk: 0.9,
      missDip: 0.6,
      click: 0.6,
      beat: { gain: 1.0, thump: 1.0, thumpHz: 92, bark: 0.8, barkHz: 270, knock: 0.9, knockHz: 1800, uneven: 0.22, light: 0.5, fadeFrom: 800, fadeTo: 2000, atSpeed: 0.25, duck: 0.3 },
      synth: false,
      pipes: {
        on: true,
        gain: 0.6,
        loops: 0.6,
        roar: 0.5,
        pipe: 1.7,
        size: { ranger: 1.1, surveyor: 1.2, carrier: 1.2, drover: 1.25, scout: 0.85, wayfarer: 0.95, thane: 1.5, sixty: 1, colossus: 1.35, kelso: 0.5 } as Record<string, number>,
        ref: 'ranger',
        exhaust: {
          // Down under the cab's front corner, up a stack beside the windscreen: a long silencer in its guard, a rain flap on top.
          ranger: { down: 1.56, run: 3.23, bore: 0.045, silencer: [0.105, 0.76], outlet: 'stack', banks: 0, clatter: 1 },
          surveyor: { down: 1.56, run: 3.23, bore: 0.045, silencer: [0.105, 0.76], outlet: 'stack', banks: 0, clatter: 1 },
          carrier: { down: 1.56, run: 3.23, bore: 0.045, silencer: [0.105, 0.76], outlet: 'stack', banks: 0, clatter: 1 },
          // Short and fat: out of the two-part manifold and straight up behind the cab, a big silencer half-way up.
          drover: { down: 1.21, run: 2.73, bore: 0.045, silencer: [0.11, 0.8], outlet: 'stack', banks: 0, clatter: 1 },
          // A thin pipe under the floor, a small silencer, out at her right rear corner.
          scout: { down: 1.59, run: 2.73, bore: 0.024, silencer: [0.07, 0.45], outlet: 'tail', banks: 0, clatter: 0.45 },
          // Twin downpipes from the two banks, joined under the floor (her left bank's 0.2 m longer), a mid silencer, a long tail.
          wayfarer: { down: 1.72, run: 3.97, bore: 0.026, silencer: [0.08, 0.6], outlet: 'tail', banks: 0.2, clatter: 0.9 },
          // (A tank's: short fat pipes straight out of her tail from a big six.)
          colossus: { down: 1.4, run: 2.6, bore: 0.06, silencer: [0.13, 0.7], outlet: 'stack', banks: 0, clatter: 1 },
          thane: { down: 1.0, run: 1.6, bore: 0.07, silencer: [0.15, 0.6], outlet: 'tail', banks: 0, clatter: 1 },
        } as Record<string, { down: number; run: number; bore: number; silencer: number[]; outlet: 'stack' | 'tail'; banks: number; clatter: number }>,
        turbo: 0.7,
        miss: 0.15,
      },
    },
    /**
     * The smaller noises (audio/truckAudio.ts), all computed and all driven by the model. Each
     * `gain` is how loud; 0 turns one off. Not listened to by their author: set by guess.
     *   whine   the gears' whine: its pitch is the propeller shaft's turns a second times
     *           `teeth`; louder with road speed and the torque going through.
     *   fan     the fan's roar, coming in from `from` deg C to full at `full`.
     *   rattle  tin and glass buzzing at a slow, lumpy idle.
     *   creak   the leaf springs working over rough ground (0 since change set 246: audio/groundProcessor.js makes the creak now).
     *   pour    a can glugging into a filler.
     *   tick    hot iron ticking as it cools, stopped, above `from` deg C.
     *   squeal  the drum brakes' squeal (audio/brakeSqueal.ts): with a brake on and its wheel
     *           turning, from `from` m/s at the tread, worst at `worst`, gone by `gone`; a
     *           note of `pitch` Hz, up to `sharpen` higher with a hard pedal, wavering by
     *           `waver` once a turn of the wheel.
     *   water   a truck going through a burn (view: CONFIG.splash): the wash of water round her
     *           wheels, louder the deeper and faster (`gain`), and a `plunge` (a deep thump and
     *           a burst of spray, `gain`) when a wheel runs into the water fast.
     *   hinge   a dry hinge squealing as it swings (sim/hinges.ts): `gain` at its loudest, a
     *           door's or a panel's note `pitch` Hz, the kingpins' lower `kingpin` Hz; the note
     *           sticks and slips, wavering by up to `flutter` of itself.
     *   tools   the hand tools' sounds as they work (app/toolkit.ts, app/bolting.ts): the
     *           spanner's clink, a rusty bolt's squeal, the freed bolt's tink, the oil's squirt,
     *           the pump's wheeze, the probes' click, a tool taken out; all at `gain`.
     */
    // (`fuel`, change set 232: the fuel system worked by hand. `stroke`: how far the priming lever must go down, in full swings, for one
    // stroke's sound (a diaphragm's thunk, and what comes out of an open bleed screw); `creak`: the seized stop lever squeals each this much
    // worked; `trickle`: the loudness of the glass bowl draining from its open tap; `spurt`: of what blows from cracked injector nuts as she turns;
    // `oil`: of her old oil running out of the sump plug's hole or the filter's seat, the oil change.)
    // (`tools.work`, change set 271: the restoration tools' own computed sounds, audio/toolProcessor.js, heard full at `tools.ref` m from the work.)
    layers: { whine: { gain: 0.035, teeth: 13 }, fan: { gain: 0.16, from: 90, full: 108 }, rattle: 0.05, creak: 0, pour: 0.12, tick: { gain: 0.12, from: 75 }, squeal: { gain: 0.045, from: 0.12, worst: 1.4, gone: 7, pitch: 1850, sharpen: 0.12, waver: 0.025 }, water: { gain: 0.32, plunge: 0.8 }, tools: {
        gain: 0.5,
        work: 0.6,
        ref: 1.5,
        /**
         * (change set 301; owner, 28 Nov 2026: the computed grinder "sounds hollow, as if inside something", the welder
         * "like bubbles", the panel hammer "like somebody playing the xylophone".) The hand tools are REAL RECORDINGS
         * (CC0: public/audio/CREDITS.md), cut by tools/audio/make_tools.py into `base` (one MP3 a set; the pieces'
         * places in `tools.json`), chosen by the owner on the listening bench, by what each is for; null: that sound
         * stays the computed one (audio/toolProcessor.js, audio/truckAudio.ts `toolSound`).
         *   grinder  the disc biting steel (a loop), faded in by how hard it bites; `spin` the disc running free (a
         *            loop) whose speed follows the motor: it runs up in about `spinUp` s and coasts down in `coast` s,
         *            dragged `drag` of its speed when pressed in; `idle` its loudness while biting (the bite covers it)
         *   welder, brush, spray  loops, while the tool works (`fade` s in and out); brush and spray quieter while
         *            nothing is done (`idle`)
         *   dent, straight  the hammer's blow on a dent and on a straight panel, chosen by how bent the panel is
         *            there (`dent` over 0.35); a strong blow takes a strong piece
         *   clink, ratchet, squeal, drop, pump  one piece each time (the spanner on the nut, the ratchet's click, a
         *            rusty thread giving, a nut or bolt dropping free, a stroke of the foot pump), cut to `most` s
         * `gain`: each set's loudness; every piece is played a few hundredths off its own speed (`spread`).
         */
        samples: {
          base: 'audio/tools/',
          sets: {
            grinder: 'grind-D' as string | null,
            spin: 'spin-A' as string | null,
            welder: 'weld-A' as string | null,
            brush: 'brush-B' as string | null,
            spray: 'spray-B' as string | null,
            dent: 'hit-D' as string | null,
            straight: 'hit-A' as string | null,
            clink: 'clink-A' as string | null,
            ratchet: 'ratchet-A' as string | null,
            squeal: 'squeal-A' as string | null,
            drop: 'drop-C' as string | null,
            pump: 'pump-C' as string | null,
          },
          gain: { grinder: 0.8, spin: 0.5, welder: 0.7, brush: 0.6, spray: 0.5, dent: 0.9, straight: 0.8, clink: 0.6, ratchet: 0.5, squeal: 0.35, drop: 0.5, pump: 0.6 } as Record<string, number>,
          most: { clink: 0.6, ratchet: 0.25, squeal: 0.7, drop: 1.5, pump: 0.9 } as Record<string, number>,
          spinUp: 1.2,
          coast: 2.5,
          drag: 0.08,
          idle: 0.3,
          fade: 0.04,
          spread: 0.04,
        },
      }, fuel: { stroke: 0.7, creak: 0.3, trickle: 0.09, spurt: 0.12, oil: 0.11 }, hinge: { gain: 0.09, pitch: 780, kingpin: 420, flutter: 0.35 } },
    /**
     * The rest of the truck (change set 245, made again in change set 246: the owner found the
     * first too synthetic). audio/chassisModel.ts works out what happened from her wheels and
     * springs; audio/groundProcessor.js computes the sound of each thing the way the thing makes
     * it (stones as single collisions, lugs tapping the tyre, blows ringing her body's own notes);
     * audio/chassisSound.ts mixes it for where you are. None listened to by its author.
     *   hit       a spring compressing faster than `from` m/s is a blow (as hard as it gets by `full`
     *             m/s): the bump rubber when the spring is right up (within `stop` m of
     *             `suspension.minLength`), a landing when the wheel was in the air for `air` s or more,
     *             else a knock of the tyre on a stone (a load jump of `step` times the wheel's share).
     *   topout    the spring running out to full length faster than `from` m/s: the axle's clank.
     *   cool      s between two blows of one kind (so a rough patch is a run of knocks, not a roar).
     *   lash      the driveline's slack taken up or let go: a jump of the torque through the clutch of
     *             `from` N m is a faint clunk, `full` N m a hard one.
     *   creak     (change sets 265 and 276; the owner after the trial ground: "the creaking of the chassis
     *             moving around and the creaking of the suspension", lighter on the small trucks, deeper on
     *             the heavy ones; and of 265's, "too synthetic", so NEXT works the friction out.) Each joint
     *             is a small mass on a spring pressed against a face dragged past it, stepped every sample
     *             (small and stiff, as steel on steel: the owner of the first try, heavy and soft, "underwater",
     *             "not metallic and dry", "think of a creaky bed with metal springs")
     *             (audio/groundProcessor.js `creaks`): static friction holds it until its spring is wound
     *             `slip` mm of the joint's travel (at her standing load), then it springs back at `hz` (its
     *             own note, `damp` of critical damping) against sliding friction, which falls from static
     *             toward its least over `stribeck` m/s of slip. `play`: mm of the joint's own give each way
     *             (a bush winding up, the pack bending before its leaves slide): no sliding, so no creak,
     *             until her movement has taken that up, and again after each turn-round. `hz` and `slip` are a Ranger's: a heavier
     *             truck's joints are lower and hold longer by the cube root of her mass (`size`: the least
     *             and most that may be). `leaf`: the leaves of a spring pack rubbing, one at each end of her,
     *             dragged at that end's spring speed and pressed by its load. `shackle`: its dry bush, the
     *             same. `mount`: her body on its mounts, dragged by her frame's twist (the front axle's
     *             tilt against the rear's changing). `cab`: her cab's mounts, the same. `gain`: each one's
     *             share. `grip`: sliding friction as a share of static, [greased, dry]: near 1 nothing
     *             catches. `heal`: how much harder a joint holds after standing a second, [new, worn].
     *             `rough`: how uneven a rusty slip is.
     *             `hull`: how much of the twist a tank's hull has. `ease`: s over which the springs' speeds
     *             are eased. `wear`: how worn and dry her joints are, [new, a wreck], by her decay record's
     *             age (a restored shell's, if younger). `fresh` (change set 296; the owner: "if it's a new
     *             vehicle, creaking should be less"): how loud her creaks are by wear, `least` of them on a
     *             new truck, rising evenly to all of them at `full` wear and over (a rusty one creaks as before;
     *             her knocks and bumps are not touched). Loudness: `levels.creak` (springs), `levels.frame` (body and cab).
     *   rattle    loose things shaking with how rough it is (from `from` of the roughness), once she
     *             is moving faster than `speed` m/s.
     *   slide     a tyre giving up its grip: the tread's slip or her sideways travel past `from` m/s,
     *             right away by `full` more.
     *   wind      the air past her, from `from` m/s to all of it at `full`.
     *   lug       the spacing of her tyres' lugs (m): the tread's hum is speed / this.
     *   levels    how loud each thing is, 1 as its author set it (0 turns one off): `stones` every
     *             grain under the tyres (gravel, earth, grass), `tread` the lugs' hum, `rumble` the
     *             road coming up through her, `slide` what sliding adds, `squelch`, `blows`, `creak`, `frame`,
     *             `rattle`, `scrape`, `wind`. `gain` is all of them.
     *   cab       in her cab with the doors shut, what comes through the AIR (tyres, stones, mud,
     *             water) is heard at `air` of itself and dull (nothing much above `cut` Hz), while
     *             what comes through her STRUCTURE (rumble, thumps) is `structure` times what it is
     *             outside (`outside`); a door open lets `door` of the difference back in.
     */
    chassis: {
      gain: 1,
      hit: { from: 0.45, full: 2.5, stop: 0.02, air: 0.12, step: 0.8 },
      topout: { from: 0.9 },
      cool: 0.07,
      lash: { from: 180, full: 800 },
      creak: {
        leaf: { hz: 850, slip: 0.15, play: 10, damp: 0.03, stribeck: 0.05, gain: 1 },
        shackle: { hz: 1300, slip: 0.07, play: 6, damp: 0.02, stribeck: 0.03, gain: 0.6 },
        mount: { hz: 650, slip: 0.25, play: 12, damp: 0.04, stribeck: 0.06, gain: 1 },
        cab: { hz: 1200, slip: 0.1, play: 8, damp: 0.03, stribeck: 0.04, gain: 0.7 },
        grip: [0.93, 0.5],
        heal: [0.15, 0.7],
        rough: 0.008,
        hull: 0.15,
        ease: 0.06,
        wear: [0, 1],
        fresh: { least: 0.06, full: 0.6 },
        size: [0.6, 2],
      },
      /**
       * (change set 276; the owner, after three computed voices: "too synthetic".) The creaks and the hard hits are
       * REAL RECORDINGS of metal (CC0: public/audio/CREDITS.md), cut into short pieces by tools/audio/make_creaks.py
       * into `base` (one MP3 a set, the pieces' places in `creaks.json`). The sets are the owner's choices on the
       * listening bench (27 Nov 2026), by what each is for; null: that sound is not played. The friction joints above
       * are the PLAYER, not the voice: a joint letting go `on` times a second or more (a Ranger's; a heavier truck's
       * joints let go slower, so by her `creakSize`) sounds a piece of its set, as loud as its slips are frequent up to
       * `full` a second, a strong piece for a hard joint; while it slips the piece goes on, and when it stops the piece
       * fades in `release` s. After a piece the joint rests about `rest` s (the leaves', the frame's), so the creaks
       * come as separate notes with quiet between. Pieces are played slower and lower for a heavy truck (1 / her creak size), each a few
       * hundredths off (`spread`). `gain`: each set's loudness (`creak`, `frame` levels still apply).
       * A blow up into a bump stop or a landing (the `mag` of `hit`, 1 a hard one) plays the metal BANG from `bang`,
       * her RATTLE from `rattle` (cut short after `ring` s, more for a hard hit), and her LOAD jumping from `load`
       * (only when she carries parts or kit: `cargoKg`). The stop's own thud is the computed one, as before (the owner
       * chose none of the recorded thuds).
       */
      samples: {
        base: 'audio/chassis/',
        sets: { leaf: 'leaf-metal', shackle: null as string | null, frame: 'frame-girders', bang: 'bang-shed', rattle: 'rattle-truck', load: 'load-scrap' },
        on: 12,
        full: 140,
        release: 0.08,
        spread: 0.04,
        rest: [0.06, 0.45],
        gain: { leaf: 0.25, shackle: 0.15, frame: 0.22, bang: 0.7, rattle: 0.45, load: 0.4 },
        hit: { bang: 0.3, rattle: 0.5, load: 0.7, full: 1.3, ring: [0.25, 0.6] },
        cargoKg: 1,
        /**
         * (Change set 296; the owner: "if you forget to bolt on panels properly... you should get some kind of noises".)
         * A part on her with bolts out (`TruckState.unbolted`) rattles and clunks as she goes: `Feel.loose` is the bolts
         * out over each part's bolts, times its mass over `kg` (a mirror hardly, a door or a bonnet all of it), summed to 1.
         * Pieces of the `rattle` set (cut short to `len` s) start at `rough` a second on rough ground and `speed` a second
         * at 10 m/s, times `loose`, at least `gap` s apart, at `gain`; a hard hit on her stops adds a `bang` piece at
         * `bang` (the loose panel slamming).
         */
        loose: { kg: 15, rough: 16, speed: 2.5, gap: 0.05, len: [0.06, 0.2], gain: 0.4, bang: 0.45 },
      },
      rattle: { from: 0.2, speed: 1 },
      slide: { from: 1.2, full: 4 },
      wind: { from: 5, full: 22 },
      lug: 0.09,
      levels: { stones: 1.5, tread: 1, rumble: 1, slide: 1, squelch: 1, blows: 1, creak: 1, frame: 1, rattle: 1, scrape: 1, wind: 1 },
      cab: { air: 0.4, cut: 700, structure: 1.5, outside: 0.6, door: 0.6 },
    },
    /**
     * The world's own sound (audio/ambience.ts, on the ambient bus; audio/ambienceModel.ts works out
     * how much of each there is; audio/natureProcessor.js computes the wind, the trees, the burn's
     * bubbles and the shore's waves). Not listened to by its author.
     *   wind    always there, its level from the weather (`rain` and `cloud` raise it, fog stills it),
     *           from the lie of the land (a crest is windier than a hollow: `crest` m above the
     *           ground round about is full), sheltered by trees (`shelter` of it gone under full
     *           cover); `gust` is how far its gusts swing, `cab` how much gets in to a cab.
     *   trees   leaves and needles in the wind, `gain`.
     *   burn    running water, `gain` at the water's edge; it can be heard `range` m, in spate
     *           `flood` times louder, a fast burn (`current` m/s) busier; beyond `far` m only its wash.
     *   shore   a tarn's lapping and the sea's waves, `gain` and `range` the same way.
     *   birds   calls a minute in full day over trees (`rate`), fewer on open ground (`open`),
     *           none in the rain's `quiet` and above or in a gale (`windy`), most at dawn and dusk
     *           (`dawn`); heard from `near` to `far` m away; `owls` a minute at night under trees;
     *           `echo` is how much of the place's own echo a far call carries, `echoTime` its length (s).
     *   cab     in a cab the world is heard at `gain` of itself, with nothing much above `cut` Hz.
     *   Each biome's own: `biomes.<id>` sets `birds` and `wind` (times) and `water` (times).
     */
    ambience: {
      wind: { gain: 1, base: 0.3, rain: 0.35, cloud: 0.12, fog: 0.18, crest: 25, shelter: 0.65, gust: 0.5, cab: 0.5 },
      trees: { gain: 1 },
      burn: { gain: 0.5, range: 140, flood: 1.8, current: 1.2, far: 45 },
      shore: { gain: 0.5, range: 220 },
      birds: { gain: 0.09, rate: 3.5, open: 0.4, quiet: 0.7, windy: 0.85, dawn: 2, near: 12, far: 90, owls: 0.8, echo: 0.5, echoTime: 1.3 },
      cab: { gain: 0.5, cut: 1100 },
      biomes: {
        forest: { birds: 1, wind: 1, water: 1 },
        snow: { birds: 0, wind: 1.35, water: 0.35 },
        moor: { birds: 0.7, wind: 1.3, water: 1 },
        valley: { birds: 1.2, wind: 0.7, water: 1.2 },
        quarry: { birds: 0.3, wind: 1, water: 0.8 },
        base: { birds: 0.3, wind: 1.1, water: 0.8 },
        coast: { birds: 0.6, wind: 1.3, water: 1 },
        // (The real places far from Scotland: their own birds, and the great horned owl at night.)
        alpine: { birds: 0.5, wind: 1.35, water: 1, calls: { chickadee: 0.5, thrush: 0.6, warbler: 0.4 }, owl: 'horned' },
        rubicon: { birds: 0.9, wind: 1, water: 1, calls: { chickadee: 1, thrush: 0.7, warbler: 0.6 }, owl: 'horned' },
        yungas: { birds: 1.3, wind: 0.8, water: 1.2, calls: { tinamou: 0.6, thrush: 1 }, owl: 'tawny' },
      } as Record<string, { birds: number; wind: number; water: number; calls?: Partial<Record<Bird, number>>; owl?: 'tawny' | 'horned' }>,
    },
    /** The pay chime (audio/chime.ts): struck `notes` (Hz) `step` s apart, each ringing `ring` s, at `gain`; a big sum adds one more note above. */
    chime: { notes: [784, 1175], step: 0.11, ring: 0.9, gain: 0.12 },
  },
} as const;
