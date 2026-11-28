# The long route: audit and design note

A first test of one long seeded map (the owner, 24 Nov 2026): 8 to 12 km of main route with side
branches, where the ground forces a choice at each obstacle. Map only: no new mechanics.

## What exists (read before changing anything)

- **The generator** (`src/world/generate.ts`): one pipeline, design first and ground second.
  Burns are laid (a skeleton of points, each with a bed height), the ground is fitted to them on
  a 25 m grid and smoothed up to 2.5 m, tracks are found by a cheapest-path search and graded in
  with cut and fill, softness comes from the lie of the land, then hazards, buildings, the barn,
  trees, wrecks, trails and places. Settings are `CONFIG.made`; a country (biome) is a set of
  changes laid over them before the estate is made (`world/biome.ts`).
- **Why players drive round everything today**: the search puts tracks on easy ground and the
  valley sides rise gently (about 40 % at most near the floor), so the open ground beside any
  obstacle is as drivable as the track.
- **Ground the wheels read**: heights, softness 0..1 (mud: sinkage, drag, grip, ruts kept in the
  dig map), surface kind (grass, gravel, earth), solid boulders (`Region.rocks`), every plantation
  tree solid and a winch anchor.
- **Water** (`sim/water.ts`): each burn has a surface, depth and current; tracks dip to fords;
  the vehicle floats, drags, and her engine drowns when her intake goes under. Intake heights:
  Scout 1.06 m, Ranger 1.62 m, Drover 2.26 m.
- **Faults and damage**: a drowned engine, dents from hits and rolls (the damage skin and soft
  body), tyres, running gear. All come from the model; the map only has to offer the occasion.
- **Recovery kit**: winch (30 m of cable), hand winch (20 m, the Scout's), planks, shovel, tree
  strap and snatch block, kinetic rope, ramps, lifting bag. Anchors are `Region.anchors` and the
  plantation trees.
- **Access grading** (`sim/access.ts`): the game's own rule for how hard a stretch is for a kind
  of vehicle (soft ground, climb, water against her intake). The validation uses the same numbers.
- **Quality tiers** (`src/tier.ts`): drawing settings only. The ground is drawn in tiles by
  distance, so cost follows the grid's size and the counts of trees, rocks and buildings.
- **Wrecks**: `Region.lost` and `Region.jobs`, made into trucks by `parkTrucks`.

## What the long route uses

Everything above, unchanged. The new map is a country of its own, "Long route", on the first
page's Country list (so a room's code carries it to joiners as it carries any country).

## What changes in the generator (extended, not forked)

With `CONFIG.made.long.on` the same pipeline is given a different design:

1. **Stage 1, the skeleton, is the route.** The glen's axis is laid first: four legs across the
   estate joined by three wide bends, about 10.5 km, with a height profile (up the home glen, a
   climb to an upper glen, over a pass, down a far glen). Its points are the skeleton the ground
   is fitted to, so stage 2 makes the glen round the route. Two rivers run on the axis, one each
   side of the pass.
2. **Stage 2 gains a wall term**: beyond the glen's floor the sides rise 36 to 50 m in 50 m (past
   any truck's tip angle), then the hill. With the existing plantation, boulders on steep ground
   and soft river banks, leaving the floor is possible but leads nowhere.
3. **Stage 3 skips the search**: the main track is the axis offset onto one bank; each gate's
   other ways through and each branch are more built tracks. All are graded in by stage 4 as
   before (so fords are made where a track crosses the river, by the existing code).
4. **Stage 4b gains set pieces**, stamped on the fine grid after the tracks are graded:
   - a **rock bar** across the glen with a notch for each way through: a **forest bog**, a
     **ford** (out over the river and back), **rock steps** over the bar, an **off-camber ledge**;
   - a **river crossing** where the track changes bank: a long shallow line and a short deep one;
   - a **washout**: a gully across the track, a steep direct line and a laid-back one.
   Difficulty (softness, depth, step height, length) rises with distance along the route.
   The existing rockfalls, holes and water bars are laid between gates for the driving.
5. **Stage 5 places anchors on purpose** at each bog (far end both sides, some along it), and
   the wrecks: the last one at the route's end, one up a dead-end branch, one beyond a deep ford.

Stages 6 and 7 (trails, places) are switched off by settings: a shortcut trail would be a free
way round a gate.

## Decisions

- **Size.** The route is folded into the same 3 km square and 2.5 m grid as an estate, so memory
  and drawing cost are those of an estate, already run on the Quest. No chunk loading is needed;
  the route is still built piece by piece along its axis (a gate is a self-contained stamp at a
  distance along it), which is what a chunked 30 to 60 km campaign would want.
- **The starting truck** is taken to be the cheapest the shop sells, the Scout (hand winch,
  planks, shovel, rope, lifting bag; wades 0.85 m). The shop is unchanged, so a player may buy
  a bigger one; the map cannot stop that without a new rule.
- **The hard branch is a deep ford** (about 1.15 m): over the Scout's intake, under the
  Ranger's. The wreck up the dead-end branch is a Ranger with a quick fault (class 1), so
  finding her opens it. `Region.jobs` gains an optional `cls` so a map can say that.
- **No bridges, landforms, trails or mires** on this map: each would be a way round a gate or
  an obstacle with a free verge.
- **Ruts** are left to the dig map (the ground remembers wheels); the 2.5 m grid cannot hold a
  rut. A bog is a hollow of deep soft ground between rock and trees.
- **Not built** (would need a mechanic): a start limited to one cheap truck, wrecks joining a
  convoy between sessions, a pre-rutted bog.
