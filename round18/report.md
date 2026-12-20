# Round 18: cheaper cloud shadows, and the cause of the horizon strip (f6ccf77d)

Copy C. Editor compiled. No asset rebuild or MPC check: Tools and Content are unchanged since both passed at 0ef87b72.
The editor had one extra local log line (the budget's sun ray), never committed. Other copies were busy during the timed runs, so GPU figures only compare settings.

## Horizon strip: it is deck_beam_cut

Darkest row in cd/m2, from 150 m up:

| view | as it is | aerial perspective on cloud off | deck_beam_cut 0 |
|---|---|---|---|
| 15b's view | 22 | 19 | **903** |
| steady rain, north | 134 | 135 | **349** |
| steady rain, south | 88 | 88 | **193** |

- With deck_beam_cut 0 the black band is gone from both steady pictures and from 15b's view: the sky there runs into the haze.
- r.VolumetricCloud.EnableAerialPerspectiveSampling 0 brightens the far cloud a little but leaves the strip alone. So round 17's guess, that far cloud fades into a dark sky, was wrong. The strip is the bare sky atmosphere below the cloud, lit by the sun at 2%.
- deck_beam_cut 0 is not the fix by itself. In steady rain it also raises the ground from 838 to 1,039 (+24%) and haze from 1,645 to 2,305. The sky needs the full sun while the ground keeps the cut.

## Noon yard

| cloud shadow map | floor / yard | GPU a frame, 4K |
|---|---|---|
| 40 km x2 | **0.59** | 15.4 ms |
| 40 km x4 | **0.56** | 16.6 ms |
| 40 km x2, again | **0.59** | 15.4 ms |

- x2 saves about 1.2 ms and keeps nearly all of the fix (round 17: 0.84 with the 150 km map).
- SunThrough **0.829**, BeamClosed **0.000**, as expected.

## Steady rain

| cd/m2 (times round 16's budget, 2,555 / 2,591 / 394) | base | haze | ground |
|---|---|---|---|
| now, fill 0.87 | 2,598 (**1.02**) | 1,645 (0.63) | 838 (**2.13**) |
| round 17, fill 0.71 | 2,573 (1.01) | 1,801 (0.70) | 692 (1.76) |

- The base is on the budget with 4 view samples.
- **The ground is 21% brighter than in round 17.** In round 17, 4 samples alone did not do it (706). The coarse shadow map under the deck or the higher fill are the candidates; not tested.
- **Shadow pass: 0.96 ms, from 7.1 ms.** The whole frame at 1280x720, level, went from 13.7 to 7.5 ms.
- The log says "150 km (set) x1.0 resolution (set), coarse under a deck". When the test changed clock and weather it went to 40 km and back within half a second once.
- Speckle 0.40 looking up and 0.57 at 30 degrees, the same as round 17's test with 4 samples.

## View samples at 4K, looking up in steady rain

The player's settings, quality 3. 4 and 2 turn about in one game.

| | cloud pass | whole frame |
|---|---|---|
| 4 samples | 0.95, 0.99 ms | 12.4, 12.5 ms |
| 2 samples | 0.61, 0.61 ms | 12.2, 12.1 ms |

**4 samples cost about 0.35 ms a frame.** One capture of each (21.0 ms with 4, 19.7 ms with 2) is left out: every GPU pass was about twice as long, and copy D's game was running.

## What else was open (10 s samples)

| run | others |
|---|---|
| noon x2, x4, x2 again | B's headless builder throughout, a C++ compile in 1, 2 and 2 samples |
| steady rain | B's builder in 5 of 22, D's game in 15, a compile in 1 |
| 4K samples | D's game from 15:01:00 to the end, which covers every capture |

In steady rain, the looking-up capture was disturbed (its frame time ran from 7 to 13 ms), so the figures above are from the level one.
