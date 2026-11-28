# Location: Machrie Moor, Isle of Arran

The owner's brief for the real place (given 9 November 2026, answering the spec's first open question). It is for **build step 5** (real terrain, yard and track). Steps 1 to 3 run on the proving ground (`src/world/provingGround.ts`).

Generate the yard and track from real terrain at Machrie Moor on the west side of Arran, along the Moss Farm Road track.

## Area

- Bounding box: OS grid NR 892 318 (south-west) to NR 912 336 (north-east), about 2.0 km x 1.8 km.
- Playable slice: the eastern 600-800 m of the track, ending at the ruined Moss Farm. The rest of the box is backdrop.
- Track waypoints (British National Grid):
  - Road gate on the A841: about NR 895 330 (estimate, verify on map)
  - Moss Farm Road cairn: NR 9006 3265
  - Moss Farm ruins (the yard): about NR 907 324

## Terrain data

- Source: Scottish Land LiDAR Programme, 2025 capture, from remotesensingdata.gov.scot.
- Target grid: 50 cm bare-earth terrain (DTM) for the playable slice, 2 m or coarser for the backdrop.
- If the published DTM is coarser than 50 cm, grid the LAZ point cloud (10 points per square metre) to 50 cm using ground-classified points.
- Use the surface model (DSM) only to place trees, walls and buildings.
- Fill water and gaps, and smooth lidar noise, before meshing.
- Check the licence and add the required Crown copyright attribution before anything is published.

## Layout

- The yard is the ruined farm at the east end: roofless stone buildings, an open-fronted shed for the truck, a workbench, a gate.
- The drive runs west from the yard, back down the track toward the road, and ends at a field gate.
- Follow the real track line from OpenStreetMap. Flatten the track bed slightly so that ruts come from the game, not from lidar noise.

## Softness map

- Hand-paint for this slice, guided by the real ground.
- Firm (0.0-0.2): stony track bed near the farm, rough pasture.
- Soft (0.4-0.6): the low stretch of track with standing water.
- Bog (0.8-1.0): one moorland hollow that the track crosses. This is the winch section.

## Dressing

- Open moor with heather and rough grass, dry-stone walls, wire fences, sheep, and the Arran hills as a distant backdrop.
- The standing stones and cairns are scenery only. Fence them off so the truck cannot reach them.
- Weather: overcast, wet ground, puddles in the track.

---

## Notes for step 5 (from the session that built steps 1 to 3)

Nothing here has been built yet. These are things found while the brief was fresh.

- **The game is ready for it.** A place is one data shape (`src/world/region.ts`: a height grid, a softness map on its own finer grid, a surface map, anchors, signs, gates). The proving ground fills that shape by code; Machrie Moor will fill it from a pipeline, and nothing that reads it should need to change. The softness map is already "brush strokes painted over the ground" (`STROKES` in `provingGround.ts`); the real place's hand-painting can be the same list, in its request file.
- **The pipeline to start from** is Big Timber's `tools/terrain/` (itself after Workboat World's coast pipeline): requests in `tools/terrain/requests/<place>.json` hold the bounding box, hand edits and layout; it fetches OpenStreetMap and height data and writes `src/world/<place>.json`. It uses Copernicus 30 m heights. For this brief the height source changes to the Scottish lidar, which is 60 times finer, so the fetch and gridding steps are new work; the OpenStreetMap half (the track line, walls, fences, buildings) carries over.
- **Grid sizes to settle.** The proving ground uses 2 m height cells (wheels and feet read the same triangles as are drawn). 50 cm over the playable slice is 16 times the points per area: for a 800 m x 300 m strip that is about 1 million points, too many to draw as one mesh on the Quest. The likely answer is 50 cm heights for the *simulation* under the wheels (cheap: it is only a lookup) and a drawn mesh that is fine near the track and coarse away from it. To be designed at step 5, and flagged to the owner then.
- **Softness numbers.** The brief's bands (firm 0.0-0.2, soft 0.4-0.6, bog 0.8-1.0) match the model as tuned: on the proving ground the soft section is about 0.6 (stops her in rear-wheel drive, passes in four-wheel drive) and the bog 0.85 to 1.0 (beds her down whatever she does; the winch gets her out). Ground below about 0.15 doesn't rut or dig.
- **Reaching the data (checked from the cloud session, 9 Nov 2026):** `remotesensingdata.gov.scot` and its open-data store answered; the public OpenStreetMap query service (Overpass) did not answer from here, so the track line may need a mirror or the way Big Timber's pipeline fetches it. Not yet checked: which lidar phase covers this box, the exact file layout, and the licence text (the brief asks for the Crown copyright attribution before anything is published; the landing page's small print is where Big Timber puts its map credits).
- **The waypoint marked "estimate"** (the road gate, NR 895 330) is to be verified on the map at step 5.

## The place as built: Saddell, Kintyre (owner, 10 November 2026)

(The owner chose this in place of Machrie Moor, and it is built: PROGRESS.md, change set 9. What follows is the note made when it was first raised.)

With a map of the ground behind Saddell on the east coast of Kintyre: "I'm thinking of this area to test in, with a larger Kintyre peninsula eventually."

What the map shows: Saddell village and Saddell Bay on the B842; Saddell Water; forest (conifer plantation) over most of the hill; several forest tracks climbing from the shore road, by long hairpins, to about 200 to 300 m on the shoulders of A' Chruach (343 m); wind turbines and their service tracks on the tops to the west.

Not yet settled (see PROGRESS.md, Open questions): whether this replaces Machrie Moor for the slice; which track is the slice's; where the yard and shed stand; what terrain data covers it (to check: Scottish LiDAR phase coverage on Kintyre; otherwise OpenStreetMap tracks and Copernicus heights, as Big Timber's pipeline uses, which is coarse for a track's ruts but fine for the hill's shape).

## The wider Kintyre (owner, 10 November 2026: "go ahead with the wider Kintyre")

Built as one continuous piece: British National Grid 176000 to 179000 east, 630000 to 633000 north (survey tiles NR76 to NR78 by 30 to 32), which is the hill behind Saddell from the Kilbrannan Sound to the tops. To take in more of the peninsula, widen `field` in `tools/terrain/requests/saddell.json`, fetch the extra 1 km tiles, and rebuild. Each square kilometre adds about 0.23 MB to the download, so beyond a few more the ground will have to be fetched in pieces (not built). See PROGRESS.md, change set 13.
