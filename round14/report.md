# Round 14: cloud light from the budget (ce987f75)

Copy C, seed 1797673806, -DINoLightning. **Partial:** stopped early to free memory for 0.20.2.

`fill/` is the build as it is (cloud_fill_share 1.0). `nofill/` is the same run with cloud_fill_share 0, changed on the PC only and put back.

Build: editor compiled (196 s), weather assets PASS, MPC check PASS (59 materials and functions).

## Steady rain, 11:00 (budget tau 61.7, closed 0.93)

| cd/m2 | budget | fill | fill / budget | nofill | round 13 A |
|---|---|---|---|---|---|
| base | 2555 | 11330 | **4.43** | 48 | 153 |
| haze | 2591 | 7032 | 2.71 | 757 | 811 |
| ground | 394 | 6990 | 17.7 | 278 | 294 |

| speckle | fill | nofill | round 13 A |
|---|---|---|---|
| looking up | **1.58** | 0.48 | 4.60 |
| moor, left | 0.59 | 0.55 | 0.75 |
| moor, right | 0.94 | 0.67 | 3.35 |

- Base target (within 30%): missed, 4.4 times too bright. Speckle target (near 0.5): missed looking up (1.58), and 0.59 to 0.94 over the moor.
- The grainy edge is not seen in these views. A fine, even grain is still visible looking up, and a soft dark seam runs through the deck.

## The ratio

MPC_Sky's CloudFill settles at 2556 cd/m2, exactly the budget's base, so the value handed to the material is right. The picture then comes out 4.43 times brighter.
If the result scales in a straight line, the share that hits the budget in steady rain is about **0.22**: (2555 - 48) / (11330 - 48). That scaling was not tested.

## Other skies

| sky | budget base | fill | nofill | seen |
|---|---|---|---|---|
| dry cumulus, 12:00 | 9368 | brightest 1% of sky 49500 | 20200 | clouds flat white, no shading or dark bases; blue sky exposed darker; wisps not glowing |
| broken showers, 12:30 | 9535 | brightest 1% of sky 52800 | 14100 | the same, and the big shower clouds lose all their shading |
| storm, 19:54, 60 s after the jump | 8.8 | base 41 | 1.3 (taken about 25 s after) | clouds much brighter than the budget |
| overcast night, 23:00 | 0 | 2.98 looking up, down to 0.012 about 43 s later | 0 (black) | purple glow, fading |

- Cloud boxes in the cumulus and broken skies hold blue sky as well as cloud, so no base ratio is given for them.
- The `fill/dusk_*` and `fill/night_*` pictures were taken 15 to 60 s after the clock was jumped forward and the light was still falling, so they look brighter than a settled sky. Dusk settled is the 60 s figure above. A settled night was not measured.
- With the fill, a dark band sits along the far horizon under the overcast (steady, dusk).
- There is no separate drizzle weather in the game. Steady rain stands in for overcast drizzle.

## Why 4.4 times: not settled

After a jump to dusk the source reaches its final value in about 25 s, but the picture falls more slowly (dusk looking up was 2980 when the source was near 10). A loop would do both: the glowing cloud lights the sky light's live capture, which lights the cloud again. **This is a guess, not a result.**
- r.SkylightIntensityMultiplier 0 changed nothing (10725 to 10695, mean of the top third), but that setting may not reach the clouds.
- The direct test (sky light switched off) failed: a fault in my script meant it was never switched off. Those readings are thrown out.

## Not measured yet

- The sky light switched off, and cloud bottom occlusion at 1.
- Whether 0.22 gives the budget, in steady rain and in the other skies.
- A settled overcast night.
