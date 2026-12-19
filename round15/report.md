# Round 15: cloud light, second try (68f2abbf)

Copy C, seed 1797673806, -DINoLightning. Editor compiled, weather assets PASS, MPC check PASS (59 materials and functions).
The game uses `shaft_light` 0.13 (read from MPC_Sky while running).

**Partial:** the rain shaft colour is not measured yet (the GPU was needed elsewhere).

## Steady rain, 11:00 (budget tau 61.7, closed 0.93)

| cd/m2 | budget | round 15 | ratio | round 14 |
|---|---|---|---|---|
| base | 2555 | 10821 | **4.24** | 11330 |
| haze | 2591 | 6329 | 2.44 | 7032 |
| ground | 394 | 6649 | 16.9 | 6990 |

| speckle | round 15 | round 14 | round 14, no fill |
|---|---|---|---|
| looking up | 1.35 | 1.58 | 0.48 |
| moor, left / right | 0.60 / 0.95 | 0.59 / 0.94 | 0.55 / 0.67 |

Base and speckle (looking up) still miss their targets.

## Why it is 4.2 times too bright

Not the deck beam cut or its relight: that code was not in round 14's commit (ce987f75), which was already 4.4 times, and with the relight at 0 it is still 4.24.

The engine's VolumetricCloud.usf (about lines 1360 to 1402) loops over the multiple-scattering octaves and adds EmissiveLuminance in **every** octave, not only the first. With cloud_ms_octaves 2 there are three passes, and the later ones use an extinction cut by cloud_ms_occlusion (0.35), which makes their share larger.
The sum is 3.0 times for a thin march step, 3.8 at a step of optical depth 1, 4.3 at 1.5 and 5.6 at 3. The measured 4.24 sits inside that range. It is the same at dusk (4.24), where the light is 300 times weaker, so it is a fixed multiplier and not a feedback loop.
This comes from reading the shader and matching the figures. It has not been tested by changing the setting.

**Suggested: cloud_fill_share 0.236** (1 / 4.24). It depends on the octaves, cloud_ms_occlusion and the march step, so it needs setting again if those change.

## The ground needs a second fix

With the base right, the ground would still be about 4 times the budget (6649 x 0.236 = 1569, against 394). 2.5 of that is `sky_light_dull` 2.5, which brightens the sky light under a dull sky to make up for a dark deck. Now the deck carries its own light, it looks like the same light counted twice. Suggested: try 1.0. The last 1.6 or so is not explained.

## Other skies

| sky | budget base | measured | seen |
|---|---|---|---|
| cumulus, 12:00 | 9368 | brightest 1% of sky 19600 (round 14: 49500 with fill, 20200 without) | **shading and dark bases are back** |
| broken showers, 12:30 | 9535 | brightest 1% of sky 13700 (52800 / 14100) | **the same, shading kept** |
| storm, 19:54 | 8.8 | base 38 (4.24 times), ground 22 (21.6 times) | **strong pink-purple cast over sky and land** |
| storm, 22:00 | 0.0005 | 0.0023 | dark blue-grey, deck and land just readable |
| overcast night, 23:00 | 0.0005 | 0.0020 to 0.0024 | the same; **no purple glow** |

- The night and 22:00 budget figures are the fill the game sent (MPC_Sky), as the log rounds the budget to 0.
- The pink dusk comes from the fill's own colour: the budget sends 14.1 / 7.3 / 8.0 (red nearly twice the green), and the cloud shows the same, r/g 1.92.
- The dark band along the far horizon under the deck is still there in steady rain and at dusk.

## Stars and moon behind the storm cloud

Each view was read with the star dome shown and hidden. What differs is stars.

| 22:00 | clear spell (control) | storm |
|---|---|---|
| straight up, brightest star | 0.087 cd/m2 | 0.0003 (noise) |
| straight up, pixels over the noise | 9200 | 0 |
| four ways at 25 degrees | stars in all four | none seen |

- **Stars: pass at 22:00.** None show through the storm, and they do show in the gaps when it clears.
- At 19:54 the game draws no stars, clear or stormy, so dusk itself tests nothing.
- **Moon: not tested.** It was below the horizon at 19:54, 22:00 and 23:00 on this date.

## Not measured yet

- Rain shaft colour against the base above it.
- The moon behind cloud (needs a date with the moon up).
- cloud_fill_share 0.236 and sky_light_dull 1.0.
