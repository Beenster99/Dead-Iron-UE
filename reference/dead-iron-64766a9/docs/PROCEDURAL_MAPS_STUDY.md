# Procedural maps: a study

The owner (10 November 2026): "I'm rethinking the real-world maps, and I'd like you to do a little study into procedural maps. And of course, you'll be able to put things in that make the maps more interesting, various features and things for the player to do."

**Stages 1 and most of 2 are built** (PROGRESS.md, change sets 22, 25 and 26: made estates, biomes, landforms, a round trip, hazards on the track, the second truck): the owner chose one estate of 3 km per seed, any off-road country, and to drop real ground. Two throwaway prototypes were made to test the idea (below); their code is not in the repository.

## Short answer

It fits this game well, and the code is already shaped for it: a place is plain data (`Region`, `src/world/region.ts`), and everything else (the ground's drawing at five levels of detail, softness, the dig map, the paper map, the tests) reads that data and does not care where it came from. A generator is one more function beside `saddell()` and `provingGround()`.

The catch is the one the prototypes found: **land made from random noise and then given tracks looks wrong and drives badly.** The way that works is the other way round: **design the map first (valleys, burns, tracks, the places things happen), then make the ground fit the design.** That is more work than "noise plus a path", and it is what I recommend.

## What the real map costs us, and what a made one gives

| | Real (Saddell, LiDAR) | Made by the game |
|---|---|---|
| Download | 2.1 MB for 9 km2, and growing with area | Nothing: a seed number |
| Multiplayer | Everyone downloads the same file | The host sends the seed; everyone makes the same map |
| Tracks | Where the map has them, at the gradients they have | Where we want them, at gradients we choose |
| Bogs, fords, climbs | Where the land has them (few on the tracks) | Placed for the drive |
| Things to do | Have to be fitted to what is there | The map is made round them |
| Variety | One place per download | A new place per seed; good seeds can be kept and named |
| Looks | Unmistakably real | Believable at best; stylised (see "The honest limit") |
| Tuning | A rebuild from 150 MB of survey tiles | Change a number, reload |

## What the prototypes showed

Both: 3 km square on a 5 m grid, a hill rising from a sea on one side, in Python (slow: 35 to 40 s; the same work in the game's own language would be a second or two on desktop and needs measuring on the Quest).

1. **Noise, then a path.** Layers of random noise for height; streams where enough ground drains; tracks as the cheapest path from a yard to a top, where steepness costs. Result: lumpy, maze-like ground with no real valleys (random noise has hollows everywhere, so water has nowhere to go and streams are scraps), and a track that still took 1 in 2 in places because the ground between two points was simply too rough for any gentle line to exist.
2. **Noise, fill the hollows, cut valleys where water gathers, then a path.** The big shape improved (a hill, a coast, a main valley). But filling hollows leaves dead-flat ground, and water routed across flat ground on a grid runs in straight parallel lines; cutting valleys along them gave a hillside of ruled diagonal grooves. This is a well-known failing of the quick method, and fixing it properly (real erosion simulation) is slow to run and hard to steer.

The lesson is not that it can't be done. It is that the order matters.

## The approach I recommend: design first, ground second

1. **The skeleton.** From the seed: a coast or valley floor, a main burn with a few branches (a tree of lines running downhill by construction), one or two ridges, and a handful of *sites* (the yard, and the places things happen: see the list below).
2. **The tracks,** laid between the sites as lines with a gradient we set (say never steeper than 1 in 7, with hairpins where the climb needs them), crossing burns at chosen fords or bridges.
3. **The ground, fitted to both.** Height at any point is worked out from how far it is from the nearest burn and the nearest ridge (valley sides that steepen away from the water, as glaciated Scottish ground does), plus gentle noise for texture. Because the burns were laid first, all water runs to them: no hollows, no grooves. Then the tracks are graded in as benches, with the same code that grades OpenStreetMap's tracks into Saddell now (it would be moved from the Python tool into the game).
4. **Softness,** from the lie of the land as now (wet in dips and on flats, firm on slopes: that rule carries over unchanged), plus bogs, fords and soft stretches placed on the tracks on purpose.
5. **Cover:** plantation in blocks with straight edges and rides, clear-fell, open moor above a tree line, rough grazing by the shore.
6. **Things,** placed at the sites.

Every step is a pure function of the seed, so it runs in Node, and the tests can check any seed: the yard is level, every site can be reached, no track is steeper than the limit, there is at least one bog and one tree to winch from beside it.

## Things to put in it

Marked by what they need: **data only** (can be placed with what the game has now), or a **new system**.

Obstacles on the drive
- A bog on the track, with trees to winch from (data only: this is the slice's).
- A long steep climb with hairpins; a narrow shelf track on a side slope (data only).
- A washed-out stretch: ruts and holes cut into the track before you arrive (data only: the dig map can be pre-pressed).
- A soft ford: the track drops through a burn's bed (data only, as mud). **Water with depth**, wading, a drowned engine: new system.
- A fallen tree across the track, to be winched aside: **new system** (a movable object).
- A broken bridge with a way round through the burn; a gate that is shut: new system, small.

Places to go
- The mast on the top; a bothy; a ruin; a quarry; a log landing; a sheep fank; a jetty on the shore; standing stones on a moor (the first brief was Machrie Moor). Data only, as scenery and map names.

Things to do
- **More dead iron:** a second vehicle somewhere on the map, marked roughly on the paper map, to be found, got going or towed home with the winch (towing is now built). This is the natural next game, and what the owner meant by "when we find stuff later". Needs: a second kind of vehicle or a second truck with a different fault, and an ending at the yard instead of the far gate.
- Fetch and carry: fuel, a battery, a part, from one site to another in the cargo bed. **New system** (cargo).
- Recover a friend: multiplayer, already possible with the winch.
- A round of the estate against the clock or on a fuel allowance: data only.

## How it would sit in the code

- `src/world/generate.ts`: `generate(seed, options) -> Region`. `?place=made&seed=1234`, and a seed box on the first page. `Region` gains the track lines and the sites (the paper map and the hints can then name them).
- The grading and softness steps move from `tools/terrain/build.py` into the game's own code, so the real place and the made ones share them.
- Multiplayer: the seed goes in the welcome message. No map data is sent.
- Saddell stays as a place you can choose, unless the owner wants it gone; the proving ground stays for the tests.
- Time to make a map: to be measured on the Quest before promising (1.4 million heights on the present grid). If it is slow, the map is made at a coarser grid first and refined round the tracks, or made in the background while the first page is up.

## The honest limit

A made hill will not pass for a real one side by side with LiDAR. Real ground has a history (ice, rivers, peat) that shows in every contour. What can be got is ground that is *plausible and good to drive*: valleys that drain, slopes that make sense, tracks that look engineered. In a low-poly game seen from a cab that is likely to be enough, but it should be judged from a prototype in the game, not from this page.

A middle way, if the real character matters: **keep a real hill's big shape and make the rest** (our own tracks, bogs, sites and jobs on Saddell's ground). It keeps the download, but gives nearly all of the control.

## Stages

1. **A made place you can drive** (one change set): skeleton, one track from a yard to a far gate with a bog on it, fitted ground, softness, plantation, behind `?place=made&seed=`. Tests on a set of seeds. The paper map works at once. **Decide here, in the headset, whether it looks good enough.**
2. **A whole estate** (one or two change sets): the track network, burns and fords as mud, sites as scenery, the seed in multiplayer and on the first page, a short list of good named seeds.
3. **Things to do** (its own brief): the second dead vehicle to find and bring home first; then cargo, water with depth, fallen trees, as wanted.

## Questions for the owner

1. One estate of about 3 km at a time (new seed, new estate), or ground that goes on as you drive? The first is far simpler; rivers and tracks have to be planned as a whole.
2. Should it still be recognisably the west of Scotland (sea, glen, plantation, moor), or is any good off-road country fair game?
3. Keep Saddell as a choice, use it as the big shape under a made map (the middle way), or drop real ground?
4. Which of the things to do comes first? I would take the second dead vehicle.
