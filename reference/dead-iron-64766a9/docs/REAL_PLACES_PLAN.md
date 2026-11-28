# Real places and rumoured wrecks: the plan

The owner, 27 November 2026, after driving the big, small (Glen Luath) and long made maps: "I want to return to real world maps", as in the boat game: really interesting real areas with lots of off-road tracks, baked ahead. And the wrecks are not on the map: a radio in the barn or the cab passes on rumours, as barn finds are found in driving games; you read the map, plan together, and go and look, across country if that is the short way.

The full plan is the owner's document: https://claude.ai/artifact/23hyvpdEhAdc86owuGHPhs . This file is its record in the repository.

## His answers (27 Nov 2026)

- **Pilot on Saddell.** Built: change set 268.
- **Places:** famous overlanding ground, any country, where an open survey of about 1 m exists.
- **Size and shape:** the session's call for the best game; longer drives are fine; a place need not be square: "a corridor of interesting driving".
- **Resolution:** not 1 m everywhere. Fine where the survey shows rough, technical ground; coarse where it is "a general bumble along a forest road".
- **The loop:** restore a wreck and sell her, and the better restored the more she fetches. Some wrecks nearly whole. Parts missing: some bought, some only to be had from another wreck (unbolt it where she lies, or bring the donor home).
- **Planning:** the plan board grown into a map table for route planning together, as in the boat game.
- **OpenStreetMap** may be allowed in the workspace's network settings. (A cloud environment "Dead Iron maps" that allows it was made; a session must be started on it.)

## Places checked (27 Nov 2026)

The survey stores answer from a session without any setting: the United States' 1 m (`prd-tnm.s3.amazonaws.com`, `StagedProducts/Elevation/1m/Projects/`), Canada's federal 1 m mosaic (`canelevation-dem.s3.ca-central-1.amazonaws.com/hrdem-mosaic-1m/`), New Zealand's (`nz-elevation`), Scotland's (`srsp-open-data`). 1 m tiles were found for:

| Place | Character | Survey |
|---|---|---|
| Alpine Loop, San Juan Mountains, Colorado (Engineer Pass, Cinnamon Pass, Animas Forks) | old mine roads over high passes, shelf roads, creek fords, mine ruins | `CO_SanLuisJuanMiguel_2020_D20`, tile `13_x27y421` |
| Rubicon Trail, Sierra Nevada, California | granite slabs and boulders, nearly all technical | `CA_SierraNevada_B22`, tile `10_x73y432` |
| Moab, Utah | bare slickrock, ledges, sand: needs a desert look | `UT_WestEast_B22`, `UT_FEMA_FS_FlamingGorge_2020_B20` |
| South Chilcotin, British Columbia | forestry and mining roads, alpine meadows | federal mosaic `2_4`, at the point tried |

Not in the federal store: the Whipsaw Trail (British Columbia has its own store, not reached). Iceland's highland roads have only 2 m. Recommended first: the Alpine Loop, as a corridor of about 9 km. None has yet been looked at as ground, nor its mapped tracks counted.

## Stages

1. **R1, Saddell baked again (the pilot).** Built, change set 268: `tools/terrain/fine.py`.
2. **R2, rumours on Saddell.** A pool of sites, projects and donors dealt from it, tips on the radio (barn and cab), a Tips page, contours on the map, finding. Built: change set 275 (`sim/rumours.ts`).
3. **R3, the map table.** The place on a table in the barn; everyone draws; rumours as pins and sectors; a drawn route measured (length, climb, steepest pitch, fords) and graded per kind of vehicle (`sim/access.ts`). Built: change set 277 (`CONFIG.mapTable`, `sim/routeMeasure.ts`).
4. **R4, strip and sell.** For each kind a list of parts no longer made (never new in the shop; Mr. Hughes now and then); the wrecks dealt so that every part a project lacks is on a donor of her kind somewhere; found wrecks and what is still on them kept on the map; a sale page with a buyer's sheet.
5. **R5, the first overlanding place,** as a corridor, and a list of places on the first page. **Built (change set 278): the Alpine Loop, Colorado, the Engineer Pass road from Animas Forks, a corridor 4.1 by 6.3 km (`tools/terrain/requests/alpine.json`).** **Then (change set 287): the Rubicon Trail, California (9.2 by 6.6 km, `requests/rubicon.json`), and the upper 11 km of the old Yungas road, Bolivia, from the Copernicus 30 m surface model (`requests/yungas.json`, `tools/terrain/copernicus.py`: the first place with no metre survey), each with its own animals and birds.**
6. **R6, places dressed from data:** trees where they are (the survey's surface model), walls, fences, gates, mapped buildings and ruins.
7. **R7, the made maps:** kept as choices or retired, the owner's call.

## What R1 found

- The mapped lines of tracks lie up to 7 m off the real benches. `fine.py` moves the paint onto the bench in the fine squares; the right place for it is `build.py`, before the bench is cut, for every way, once the map's lines can be fetched.
- Under dense plantation the survey's ground is the surveyor's own flat triangles between the few returns that reached the ground: rough by the measure, but not real roughness.
- Still open: one fine spacing a place (the engine holds 0.5 m or nothing; a middle step of 1 m would halve the cost where 0.5 m is not needed); the file is 4.9 MB as sent.
