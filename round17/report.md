# Round 17: noon shade, horizon strip, speckle (0ef87b72)

Copy C. Editor compiled, weather assets PASS, MPC check PASS (59). Other copies' programs were open in every timed run (listed at the end), so GPU figures only compare settings with each other.
The editor had one extra local log line (the budget's sun ray), never committed.

## Noon yard: the 40 km shadow map fixes the shade

light_ref.ps1, noon-yard, seed 1, 4K window, quality 3. Shed floor / sunlit yard, linear light from the picture. The boxes give 0.83, 0.55 and 0.47 on the lighting thread's own pictures, against their 0.82, 0.56 and 0.47.

| cloud shadow map | floor / yard | GPU a frame | cloud shadow pass (one profiled frame) |
|---|---|---|---|
| 40 km x4 | **0.55** | 17.7 ms | 3.6 ms |
| 150 km x1 | **0.84** | 15.3 ms | 0.5 ms |
| 40 km x4, again | **0.55** | 17.1 ms | 2.5 ms |
| 40 km x4, debug picture | 0.55 | 17.9 ms | 2.5 ms |
| lighting thread: map off / path traced | 0.56 / 0.47 | | |

- The 40 km map matches having no cloud shadow at all, so the grey noon is gone. What is left to 0.47 is not cloud shadow.
- It costs about **2 to 3 ms a frame at 4K**, and the profile puts it in the cloud shadow pass.
- Main's quality.json also changed sun shadows at quality 3 since the lighting thread's pictures; 150 km x1 still gives their 0.82 to 0.84.
- ShadowMap.Debug 1 only writes "Shadow Sample Count = 20.0" and draws a line. It does not show the map.

### The budget's sun ray at noon-yard

SunThrough **0.637**, BeamClosed **0.000**, ray cover 0.18 low and 0.06 middle, sun 41,563 lux, sky 18,251 lux, shade 0.31.

- BeamClosed is as expected. SunThrough is not about 1.
- The ray's 0.18 is about the sky's mean cover (19%), with the yard in full sun. So the painted map seems to give the average cover there and not whether a cloud is on the ray (my reading, not tested).
- Low and middle cover account for about 0.77. The other 0.83 or so is left for the high veil, so a clean gap would still not reach 1 here.
- Before the map is ready, the ray reads -1 and the cover overhead is used (0.615).
- In steady rain: SunThrough 0.006, BeamClosed 0.889.

## Cloud shadow cost in steady rain

**The cloud shadow pass takes 7.1 to 7.5 ms of a 12.6 to 14 ms frame at 1280x720.** It is the same in every run but one, which other games disturbed. There is no 150 km figure in rain to set it against. At noon the 150 km map took 0.5 ms.
Worth trying: cloud_shadow_res_scale 2 (a quarter of the texels), or fewer cloud_shadow_samples.

## Horizon strip: still there, but now only at eye level and below

The log says "cloud drawn out to 180 km (set)". From the ground, level view, cd/m2:

| degrees above eye level | 0.9 | 0.3 | -0.3 | -0.9 |
|---|---|---|---|---|
| drawn to 50 km | 767 | 603 | 377 | 569 |
| drawn to 180 km | 835 | 814 | 383 | 799 |

So the longer distance works down to eye level. From 150 m up the strip has not moved:

| view | darkest row, round 16 | round 17 | where |
|---|---|---|---|
| 15b's view | 43 | **18** | 0 to -0.6 degrees |
| steady rain | 102 | 115 | 0 to -0.4 degrees |

- In 15b's view the cloud fades steadily from 2,193 at 0.9 degrees up to 26 at eye level. That is a fade with distance, not a cut-off edge.
- Likely, not tested: the cloud there is 70 to 120 km away and is faded into the sky atmosphere, which is nearly black because deck_beam_cut takes its light to 2%.
- Quick tests, no build: r.VolumetricCloud.EnableAerialPerspectiveSampling 0, and deck_beam_cut 0 locally. If either clears the strip, that is the cause.

## Speckle: 4 view samples remove it

Steady rain, 1280x720, five frames, camera still.

| cloud_view_samples | speckle up | at 30 degrees | cloud pass up / level |
|---|---|---|---|
| 2 | 1.45 | 1.17 | 0.36 / 0.41 ms |
| **4** | **0.41** | **0.56** | 0.63 / 0.73 ms |
| 2, again | 1.43 | 1.18 | 0.38 / 0.41 ms |

- 0.41 is below the 0.48 measured with no cloud at all in round 16, so looking up nothing of the cloud's speckle is left.
- It costs about 0.3 ms at 1280x720. Whole-frame time moves by less than it wanders. At 4K it will cost more; not measured.
- **It also makes the deck base 18% darker** (2,122 against 2,573), so cloud_fill_share would need setting again.

## Drawing the cloud to 180 km

Looking up: cloud pass 0.37 ms at 50 km against 0.36 to 0.38 at 180 km, no difference. The level figure is unusable: two to three games from other copies were running then.

## Steady rain

| cd/m2 | base | haze | ground |
|---|---|---|---|
| round 16 | 2,550 | 1,355 | 659 |
| now | 2,573 | 1,801 | 692 |
| times round 16's budget (2,555 / 2,591 / 394) | **1.01** | 0.70 | 1.76 |

Haze is up mainly from the longer cloud distance: at 50 km it reads 1,291.

## What else was open (10 s samples)

| run | others |
|---|---|
| noon 40 km | B's builders throughout, D's game in 4 of 7 |
| noon 150 km | B's builders throughout, D's game in 2 of 7, a C++ compile in 1 |
| noon 40 km again | B's builder and D's game throughout |
| noon debug | B's builder and a game throughout |
| 2 samples | B's builder nearly throughout, D's game in 2 of 21, a compile in 1 |
| 4 samples | B's builder throughout |
| 2 samples again | B's builder throughout, D's game in 9 of 17, a compile in 5 |
| 50 km | B's builder and D's game throughout, E's games in 11 of 18, a compile in 1 |

The 150 km noon run's game thread took 35.9 ms a frame against 12 to 17 in the others. The cloud shadow pass was still 0.5 ms.
