# Water's marks and water that changes

Owner: the wetness thread ("Add wetness, washing and floods"), stages W4 and W5 of the water plan
(`Docs/Water.md` has W0, W2 and W3; the truck sim has W1, wading). Folders: `Source/DeadIron/Sim/Wet/`
(plain C++), `Source/DeadIron/Wet/` (Unreal), `SimTest/Wet/`, `Tools/wet/` (the trucks' material nodes).
It also has small, marked parts in other areas' files, agreed with their owners: the rut picture's
puddle channels and the wet tracks in `Tools/ue_build_ground.py`, `Ground/RutPatch.cpp` and
`Ground/GroundMemorySubsystem.*` (ground), and the wet nodes' calls in `Tools/ue_build_vehicle_materials.py`
(vehicle looks) and `Tools/ue_build_workshop.py` (paint).

Everything here is one surface: nothing is laid over the paint or the ground, no decals, no water
planes, so there is nothing to z-fight.

## What the player sees

- **A wet line on the truck.** After a ford the paint, steel, canvas, wood and tyres are dark and glossy
  up to where the water reached, a little higher at speed (the bow wave). The edge is ragged; as she
  dries over a game hour or so the wet draws down from the top, lingering in runs where water drains.
  Rain wets her all over and beads on what faces the sky. Under a roof (the workshop, a shed, a bridge)
  the rain doesn't reach her.
- **Wheels wet all round.** A wheel turns, so once the water has reached it the whole tyre and rim are
  wet, not a level band at the bottom; it dries in patches (the tread's hollows last) with runs down it
  while she stands (`Tools/wet/tyre_wet.hlsl`, on wheel meshes only: custom primitive data 35 `WetWheel`).
- **Fords wash her.** Below the water the fresh mud comes off in seconds, faster in a running burn,
  and then some of her old grime and dust (up to 70 %, never all). Above the water it stays.
- **Mud caked on.** Spinning in soft ground throws mud up her sides, thickest at the sills, up to the
  wheel arches and tailing off above. Pale and matt when dry, dark when wet. Rain rinses some off;
  a ford takes it off.
- **Wet tyre tracks.** Out of a ford or a puddle, her tyres print dark wet tracks on the bank, fading
  as the tyres dry (a third as dark after 30 m) and as the prints dry in the air (sun and wind fast,
  fog and rain slow). On ground already wet with rain they barely show.
- **Puddles in the ruts.** Rain fills the ruts you dig, to one flat level across each hollow. A third
  full on ordinary ground (bog's deep ruts always held water), brim full when the ground is
  waterlogged or in a downpour, empty in a dry spell. Peat and bog hold it; a firm stony track lets
  most drain away. Rain rings spread on them. Tyres that go through come out wet.
- **Floods.** Rain raises the burns hour by hour. A hill burn comes up within the hour of a downpour
  and is down again by morning; Saddell Water gathers the whole glen, rises two or three hours behind
  the rain, higher (to 1.2 m), and stays up into the evening. The yard ford is easy in the morning,
  impassable by mid afternoon in a day of heavy rain, and easy again the next morning (tested).
- **Ford danger.** Each ford is easy, risky or impassable, from its depth against what a truck can
  wade and from depth x speed (the current's push). `di.Fords` lists them; jobs and the radio can ask.

## How it works

### The marks on a truck (`Sim/Wet/BodyWet.h`)

The host steps one `FBodyWet` per truck ten times a second: `WetLine` (m above her ground line, the
highest the water and her bow wave reached since she was dry), `Wet` (0..1 below it), `RainWet`, and
`Dirt`, eight bands of 25 cm from her ground line up (below 0 washed cleaner than her own grime, down
to -0.7; above 0 fresh mud, up to 1). Inputs (`FBodyWetIn`): the water over her ground line now, her
bow wave, the flow past her, the rain, a roof, how fast things dry, and her wheels' slip and speed in
soft ground. Real seconds drive the water's and the wheels' work; game hours drive drying and rain.

Numbers (`FBodyWetConfig`): dry in 1.2 game hours on an ordinary day; fresh mud off at 0.08 a second
in still water and as much again per m/s of flow; grime at 0.012 a second likewise; the wheels cake
0.0008 a second per m/s of slip x softness and 0.00025 per m/s of speed x softness (0.11: slowly, so how
muddy she is says how long she has been in it: all four spinning in a bog, caked in about six minutes; a soft
field at 30 km/h, half in ten and caked in twenty; 0.10 caked her in two seconds); washed paint dulls back at
0.03 a game hour.

Her ground line and up are the truck sim's design frame (`ADITruck::DesignFrame()`); the water up her
body is the truck sim's own `WaterLine()` and `BowWave()` (Docs/VehicleSim.md "Water"), or the water at a
wheel's foot if that stands higher (the sim doesn't wade in puddles). Only clean water washes (the sim's water
line, a burn, a loch, the sea: `WaterNow`); a rut's puddle is muddy (`Puddle`) and only wets her (0.10's
puddles washed her mud off as fast as her wheels threw it on, so it kept disappearing). Slip and softness come
from her drawn wheels.

**On the wire** `FBodyWetWire`, twelve bytes a truck (`ADIWetState::Bodies`, sent when a byte changes,
4 times a second at most).

**In the materials** (`Tools/wet/wet.hlsl`, `Tools/wet/wet_nodes.py`): `UDIWetSubsystem` sets each part
mesh's custom primitive data 10-24 on every machine:

| Index | Name | What |
|---|---|---|
| 10-13 | `WetPlane` | her up in the part's own frame, and her ground line's offset along it (cm) |
| 14 | `WetLine` | cm above her ground line the water reached |
| 15 | `WetAmount` | how wet below it |
| 16 | `WetRain` | wet all over from rain |
| 17-24 | `WetDirtLo`, `WetDirtHi` | the eight dirt bands |
| 35 | `WetWheel` | 1 on a wheel's mesh: wet all round by `tyre_wet.hlsl` (fed into STATE as `Tyre`), and mud all round it |

(0-9 are the tyre squash's, `Docs/VehicleLook.md`.) The plane is worked out per part, so the line is
level with her body whatever the part's own transform; only parts that move on her (wheels, axles) are
set again each frame, the rest when the marks change. A dry, clean truck costs nothing. A loose part or
one on the bench has no data and looks exactly as before. Washing lowers the paint's `Grime` and a bare
surface's `Dust` before their own look is worked out; the wet, mud and beads go over the look after.

### Wet tyre tracks (`Sim/Wet/WetTracks.h`)

A look only, so each machine keeps its own from the wheels it draws. 512 x 512 cells of 25 cm (128 m)
round the viewer, toroidal like the rut picture (cells coming in are wiped). Each cell holds how dark the
print was laid and the game clock then (RG16F texture), and the ground's material fades it by the clock
itself, so nothing ticks over the grid. A tyre is soaked by 2 cm of water over its foot (a ford or a
puddle) and keeps `exp(-d / 30 m)` of it.

The ground's `MF_GroundRuts` reads it through texture parameter `WetTex` (set on every ground MID by
`UGroundMemorySubsystem::SetWetTexture`, the rut patch's included) and `MPC_Ground` `WetWindow`
(middle cm, half width cm, clock) and `WetDry` (drying rate, fade hours, cell cm, cells).

### Puddles that gather (`Sim/Wet/PuddleWater.h`, 19 Dec 2026)

The person: "After it has rained for a while puddles should develop in the ruts on the roads."

Within 48 m of the viewer the water is worked on the dig map's 12.5 cm grid, in its 8 m tiles, wherever the
ground has been changed (ruts, berms, the worn ways). Rain falls in (8 mm an hour at Rain 1; once the ground is soaked
through, `Puddle::Soaked(WetOpen)` from 0.65 to 0.95, up to 2.5 times that for what runs in off the ground beside), each pass moves a share of every drop in the water's surface to the lower
neighbours, so it runs down the ruts at about 2 m a second and stands **level** in their low places. Brim full,
it spills over the lowest lip onto turf, which takes it. Firm ground soaks it away (4 mm an hour at
holding 0.2, a pressed rut floor being tight; twice that under 10 cm of water), bog keeps it (drying only, 0.4 mm
an hour). So a couple of hours of heavy rain leave **separate puddles** between the humps along a rut; only a
long downpour on soaked ground joins them into one strip, and as it soaks away they part again (the person's
choice, 19 Dec). They last from a day or two on a firm track to days in a bog. No ground plants grow in the worn
ways' wheel tracks (`ADIFoliageCover`, pressed over 1.2 cm at a plant's root or out to 0.85 of its model's half width), so no grass stands through the water. `UDIWetSubsystem::PuddleStep` runs it every quarter second off the
game thread (4 passes, the weather's own time), and redraws the tiles whose water changed by 1 mm.

The rut picture's **A is now the water standing at each point** (m); its surface is R + A. Further out than 48 m,
and for a tile coming into range, the old reckoning gives it: the hollow (the deepest press within two texels)
`x 0.75 x fill x holding`, with the fill now `(WetOpen - 0.3) / 0.5 + 0.1 x Rain`: next to nothing at the usual
wetness (0.35), over half after a long rain, full waterlogged. (Until 19 Dec it was a third full at the usual
wetness and topped up at once by a downpour.) G is still 1 + how well the ground holds water.

On screen (`MF_GroundRuts`, its new `Water` output): the base ground's Nanite displacement lifts to the water's
surface so a puddle is flat, the ground's own detail (gravel, grass, the mud's clods, tread) goes under it, rain
rings about 5 cm across spread on it when it rains, its water is silty brown in churned ground and peat dark elsewhere, mirror
smooth, and its shore is soaked dark. `UDIWetSubsystem::PuddleDepth(x, z)` answers the same water for splashes
and tyres. Water reads as standing water from about 1 cm (thinner, the wet shore). Tests: `SimTest/Wet/puddle_test.cpp`, `SimTest/Map/puddle_road_test.cpp` (the estate's own worn ways: 2 h of heavy rain about 60% of the wheel tracks under water in puddles under 3 m, 10 h strips, 8 h later separate again); on the PC `Tools/ground_test.ps1` ends with hours of heavy rain on its
ruts (the clock run fast) and logs `ground:puddles` with `puddle_top.png` and `puddle_low.png` in Saved/GroundTest.

### Floods (`Sim/Wet/Spate.h`)

The weather's single `Flood` rises everywhere at once. Here each class of watercourse is a Nash cascade
(a short chain of linear stores: the hydrologists' unit hydrograph), fed by the rain running off
(25 % of it on bone dry ground, all of it waterlogged):

| Class | features.json | Stores x lag | Most rise | Current |
|---|---|---|---|---|
| Burn | `stream` | 2 x 0.35 h | 0.6 m | the water query's |
| River | `river` (Saddell Water) | 4 x 0.9 h | 1.2 m | the water query's |

The host steps it in game hours; the two floods (0..1) go out as two 16-bit numbers. On every machine
`UDIWetSubsystem` turns off the water query's own flood-from-weather and calls
`FEstateWater::SetStreamFlood(stream, flood, most)` for each burn, so the truck sim, the drawn water and
the fords agree. `MPC_Ground.Spate` carries (burn rise m, river rise m, burn flood, river flood) for the
drawn water's lift. (The weather's own `Flood` still drives its report and `MPC_Weather.FloodRise`.)

### Ford danger (`Sim/Wet/FordDanger.h`)

`Level(depth, speed, wader)`: impassable over her wading depth or over her push (depth x speed, m²/s);
risky over half her wading depth or 0.45 of her push; else easy. The radio's and jobs' standard is a
light estate truck (0.6 m, 1.0 m²/s). Every machine works the levels out each second from the water
query at each ford, logs `DI WET: <ford> is <level>` when one changes and fires
`UDIWetSubsystem::OnFordChanged`. `FordReport()` gives one line for a radio or job sheet,
`FordLevelFor(ford, wader)` the level for a given truck.

## Console

- `di.Fords`: each ford's depth, current and danger, and how full the ruts are.
- `di.Spate <burn 0..1> [river 0..1]` (host): put the burns and the river in spate now; they fall back
  with the weather.
- `di.WetLook 0|1`: hide or show the puddles and wet tracks (for telling them from the ground's own wet look).

## Tests

`SimTest/Wet` (`wet_test`, 78 checks): the wet line and bow wave, drying in sun and rain, a roof; caking
in a bog, washing by height in running and still water, rain rinsing, washed paint dulling back; the
wire; wet tracks laid, fading along the ground and with time, the window wiping, no print across a
jump; puddle fill, holding, a flat level across the hollow; the spate's timing for burn and river;
the danger rule; and a day of the estate's own weather (dry morning, heavy rain from 10:00, steady to
17:00) taking the yard ford from easy to impassable (about 12:30) and back to easy (about 23:00).

On the PC (the stage-end run): compile `Wet/`, `Ground/` and the materials (`ue_build_ground.py`,
`ue_build_workshop.py`, `ue_build_vehicle_materials.py` with no shader errors in `MF_GroundRuts`,
`M_GroundPatch`, `M_DIVehiclePaint`, `M_DIVehicle_*`); the estate log's `DI WET:` lines (six fords
easy); after `di.Spate 1 1` they read impassable; a fly-round of a puddled rut and a wet truck for
z-fighting.
