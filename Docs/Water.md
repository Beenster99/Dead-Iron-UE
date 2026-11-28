# Water

Owner: the water thread ("Make water react to trucks"). Folders: `Source/DeadIron/Sim/Water/` (plain C++),
`Source/DeadIron/Water/` (Unreal), `SimTest/Water/`, `Tools/water/`, `Data/Water/`. The stage plan is
W0 to W5 (this page grows with each): W0 the water contract (done), W2 the reactive surface, W3 spray,
splash and sound are this thread's; W1 wading is the truck sim's, W4 marks and W5 floods and puddles the
wetness thread's.

What it is: surface water, a height field. Burns, rivers, lochs and the sea each have a surface, a depth
and a current; nothing pours into a cab or sloshes in a trailer.

## The water contract (W0)

`Sim/Water/Water.h`, namespace `DeadIronSim`, the sim's frame (metres, x east, z south, y up):

```cpp
struct WaterHere { double Surface, Depth, CurrentX, CurrentZ; };   // m, m, m/s east and south
class IWater { public: virtual bool At(double X, double Z, WaterHere& Out) const = 0; };  // false: no water
```

One question for everything that wades, floats, splashes or ripples. It never allocates (each wheel,
the body and the ripples ask it many times a step) and any flood is already in it.

### The estate's water: FEstateWater

`Sim/Water/EstateWater.h` is Dead Iron's `waterAt` (`reference/dead-iron-64766a9/src/sim/water.ts`)
over the estate's bake (`Data/Maps/Estate/features.json`):

- **Burns and rivers**: a ribbon either side of each line, half-width `width / 2 + 0.8` m (the same as
  the drawn ribbon in `Tools/map/make_terrain.py`), the surface the baked water line, linear along each
  stretch. Past the channel (`width / 2`) only where that surface stands over the ground. The nearest
  stretch decides.
- **The current**: downstream along the stretch, fastest at the middle, slack at the edges (1 - t²).
  At the middle it is Manning's `D^(2/3) S^(1/2) / n` from the stretch's depth (water minus bed) and its
  slope over 7 points, with n = 0.07 (a shallow, bouldery upland burn), clamped to 0.12..1.6 m/s; so
  the steep shallow burns race and the flat river pools drift. A spate quickens it up to 2.5 times
  (Dead Iron's `spate`), never past 3.2 m/s.
- **Lochs**: flat at their level wherever the ground is under it within their reach. **The sea**:
  wherever the ground is under sea level (0.59 m).
- **Depth** is to the terrain (`FEstateGround::SurveyHeight`), not to a bridge's deck: a wheel on a deck
  stands above the water, so it is dry.
- **Floods**: each burn has its own flood 0..1 (`SetStreamFlood(stream index in features.json, flood,
  most rise)`; `SetFlood` sets all). In flood it stands most rise x flood higher (default 0.5 m, the
  weather's `FloodRise`; the floods thread's spate gives a hill burn about 0.6 m, Saddell Water 1.2 m) and
  spreads up to 2.5 m beyond its ribbon where its banks are low. Lochs rise with the mean flood.
  `FloodVersion()` is bumped on every change.
- `Fords`: the six fords, each with the index of its burn; `StreamAt(x, z)`; `DesignCurrent(stream, point)`.

The six fords as designed and at full spate (from `SimTest/Water`):

| Ford | Depth | Current | In spate |
|---|---|---|---|
| Abhain a Chnocain (-255, -2789) | 0.22 m | 0.12 m/s | 0.72 m, 0.30 m/s |
| a burn (2625, 1213) | 0.22 m | 1.52 m/s | 0.72 m, 3.2 m/s |
| a burn (-1305, 4722) | 0.23 m | 1.60 m/s | 0.73 m, 3.2 m/s |
| Saddell Water (4979, 383) | 0.55 m | 1.13 m/s | 1.05 m, 2.8 m/s |
| Saddell Water, the yard's ford (2950, -1650) and (2941, -1648) | 0.55 m | 0.72 m/s | 1.05 m, 1.8 m/s |

### In Unreal: UDIWaterSubsystem

`Source/DeadIron/Water/DIWaterSubsystem.h`, on every machine. When the estate's ground has loaded
(`ADIEstate`) it loads `FEstateWater` over the terrain, with the weather's `FloodRise` and `FloodWiden`.
Each tick it sets every burn's flood from `ADIWeather`'s `Flood`, unless a per-burn spate model has
called `SetFloodFromWeather(false)` and sets them itself (the wetness and floods thread, W5).
`UDIWaterSubsystem::WaterOf(this)` is the `IWater*` to ask, null on levels with no water (the yard,
the proving ground). Log category `LogDIWater`: "The estate's water: N burns, N lochs, 6 fords".

## Tests

`SimTest/Water` (`water_test`): the water loads; each of the six fords has 8 cm to 1.2 m of water
running 0.1 to 1.6 m/s, half a metre deeper and much faster in spate; the current runs downhill; one
burn in flood leaves the others alone; the yard and quarry are dry, the sea and lochs are water; a
question takes well under 5 us (0.2 us in CI).
