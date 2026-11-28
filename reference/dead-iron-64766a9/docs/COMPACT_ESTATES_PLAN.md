# Compact estates: smaller maps, finer ground, journeys worth the drive

The owner (26 Nov 2026), after the trial ground (change set 261): "I'd like [the main maps] to be much more intricate or intimate. I don't need to drive 10 minutes around a map. I'd rather have more detail in a smaller map." Then: "I don't really want a trial to be part of the map ... I want interesting, challenging journeys to get to these wrecks and to be able to recover them. There might be one or two tracks that are just for the scouts ... shortcuts to go and sight and assess the wreck ... not made for the big trucks. Some routes might be for driving with a trailer, which needs to be a little bit easier, but they might be longer." And: maps "more beautiful, more interesting, more intimate ... interesting to drive in with a slow off-road truck".

The first map built to this plan is **Glen Luath** (`src/world/compact.ts`, Country "Compact glen (test map)", change set 266). It is designed by hand, to find out what works. The generator that makes such glens from a seed is the stage after the owner has driven this one.

## What was measured

Today's estates are 3 km square on a 2.5 m grid: 11 to 18 km of built track, the jobs 0.3 to 2.7 km from the yard. The trial ground holds its ground every 0.5 m. Making the estate generator's ground at other sizes (session machine, one seed):

| Estate | Grid | Time to make | Memory |
| --- | --- | --- | --- |
| 3 km (today) | 2.5 m | 3.8 s | 80 MB |
| 1.5 km | 1 m | 3.8 s | 105 MB |
| 1.2 km | 0.5 m | 9.1 s | 370 MB |
| 1.5 km | 0.5 m | 13.7 s | 390 MB |

A Quest is several times slower than the session machine and has far less memory to spare, so 0.5 m everywhere is not affordable on a map big enough to be an estate. **The owner chose the compromise (option D): a 1 m grid everywhere, and 0.5 m ground only where the technical ground lies.**

## What makes a slow journey interesting

1. **The ground asks a question every 20 to 50 m.** Which line, which gear, lock in or not, a wheel on the rock or beside it. A track that asks nothing for 300 m is a commute.
2. **Rhythm.** A hard pitch, then a breather with something to look at, then another. All hard is as dull as all easy.
3. **Short sightlines.** Corners, crests, trees and banks close by, so the next thing is found, not seen from a kilometre off. Slow feels fast when things are near.
4. **Close scenery.** Trunks at the mirror, a burn beside the wheel, a rock face at the window. Big empty views are for the tops.
5. **Real choices between routes.** The short way is hard or narrow; the easy way is long. Which is right depends on what you are driving and towing.
6. **Limits that are physical, never signs.** A gap between two boulders a Scout fits through and a Ranger does not. A bridge with a weight limit. A grade a trailer will not climb.
7. **Different questions.** Steps, cross-axle holes, side slope, roots, loose rock, soft ground, water. Not the same obstacle at different sizes.
8. **A recovery is a journey in stages.** Find her (the scout's job, by the short lines), get the right truck to her (by the tracks), bring her out (by the road, on a deck or a bar). Landings by the road are where that last stage starts.

## Three classes of route

| | Estate road | Truck track | Scouts' line |
| --- | --- | --- | --- |
| For | lorries, the trailer, anything | Ranger-sized trucks, a lorry with care | the Scout (the Wayfarer at a squeeze) |
| Width | 4.5 m | 3.1 m | 2.3 m, squeezes of 2.15 m between boulders |
| Steepest | 9 % | 18 % | 38 % |
| Surface | gravel | earth | two wheel marks in the grass |
| Water | always a bridge (weight limit) | fords | fords |
| Technical ground | none | short, mild pitches, long rests | long, hard pitches, short rests |
| Length | the long way round | direct | the shortcut |

Every wreck can be reached by more than one class, and the road passes a landing within winching or carrying distance of each.

## Glen Luath, as built

1.44 km square. A river runs east to west through a wooded gorge with a fall; a side burn comes down a glen from the north; a tarn sits in a hollow to the south. The barn and yard are in the south-east.

- **The estate road** (1.66 km, never over 9 %): from the yard west along the south bank, over three 40 t bridges, to the foot of the side glen. Four landings beside it.
- **Truck tracks:** the Shelf track (0.95 km along the north side above the gorge), the Allt Dubh track (0.5 km up the side glen to the shieling), the Tarn track (0.4 km to the tarn and the bothy).
- **Scouts' lines:** the Falls line, the Creag line (over the crag to the shieling, the short way to the truck on the hill), the Burn line, the Knoll wood line, the Moss line.
- **Three trucks to recover:** one bogged on the moss, one on her side below the shelf, one dead by the shieling.
- **38 technical pitches**, each 22 to 42 m, on 0.5 m ground: rock ledges, cross-axle holes, rock gardens, roots, ruts, washouts, side slope, slabs, and tussocks on the moss. Their ground is bare rock or earth, so they are seen coming.

## Stages

- **C1 (built, change set 266):** fine ground in tiles (`Region.fine`), Glen Luath by hand, for the owner to drive.
- **C2:** his notes on C1: how hard, how long, how it looks, the frame rate on the Quest.
- **C3:** the generator: glens like this from a seed (water first, then the three classes of route, then pitches), with the route classes checked by driving each in the model, as the long route's validator does.
- **C4:** the countries (snow, moor, coast) on compact estates; whether compact estates replace the 3 km ones or sit beside them (the owner's call after C2).

## Open questions for the owner

1. Is 1.44 km the right size, or smaller still?
2. Are the scouts' lines hard enough, and the truck tracks too mild?
3. Should a scout's line ever be barred to her going one way (a drop she can descend and not climb)?
4. Beside the 3 km estates, or instead of them?
