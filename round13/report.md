# Round 13: 34f3bf5c on Si-Beast, 19 Dec 2026

Editor compiled; `weather assets PASS`; `mpc check PASS` (59 looked at); the four `-DISkyRainTest` cases PASS.

## Speckle and vertical edge (steady rain, 11:00, `-DINoLightning`)

| Case | ms_dull | ground_light | Speckle looking up | Speckle on the moor, textured side | Grainy vertical edge |
|---|---|---|---|---|---|
| A (as pushed) | 1.0 | 1 | 4.60 | 3.35 | yes |
| B | 1.0 | 0 | 0.48 | 0.67 | no |
| C | 0.2 | 1 | 4.66 | 3.30 | yes |
| D | 0.2 | 0 | 0.49 | 0.63 | no |

Speckle is the spread of the fine detail, in levels of 255 (round 12: 5.1; round 11: 0.5).
`cloud_ground_light` 1 brings both faults; `cloud_ms_dull` makes no measurable difference in this scene.
B and D still have a faint, smooth change of brightness at the same place (about 2 levels), with no grain.
The edge was judged by eye: the step in brightness is much the same in all four. It is hardest in `lightref_A.jpg`.

Pan (90 degrees in 12 s, 5 frames, 15 degrees up): in A and C the speckle is there in every frame, but its pattern
does not match from one frame to the next, either at the same pixels or shifted. So it is fixed to the screen only
while the camera is still. Frames 3 s apart cannot show how it moves between them.

## Cloud base against the light budget (cd/m2)

Read from a scene capture before exposure and tone mapping; budget from the Describe line. The capture's ground comes
out at about 0.7 of the budget's, so its scale is about right.

| Case | Base, shed view | Base, moor | Haze | Ground |
|---|---|---|---|---|
| Budget | 2555 | 2555 | 2591 | 394 |
| A | 153 | 150 | 811 | 294 |
| B | 48 | 39 | 749 | 284 |
| C | 151 | 149 | 827 | 283 |
| D | 47 | 39 | 754 | 278 |

## Storm hitches (over 30 ms, lightning on)

31 in the 40 s storm case. 18 are the test's own screenshots (up to 174 ms). The other 13:
- 1 of 480 ms: RutPatch (467 ms on the game thread). It also ran once in the steady case (463 ms).
- 9 of 31 to 76 ms: the render thread waiting on view visibility.
- 1 of 40 ms: garbage collection.
- 2 of 31 ms: nothing large; DIWeatherFx is the biggest part, about 8.5 ms.

TickLightning and StormCells have no stat of their own, so they cannot appear by name. The sky actor (DISky) that runs
them is not in any hitch listed, so the 60 ms cost is gone. Other editors were running on the PC.

## Rain shafts at storm-dusk

(a) The grainy pinkish-white column and the grain along the hill are still there, and they are cloud, not shafts: with
the shafts hidden within one run the picture is the same (0.65 levels average difference); with the clouds off both go.
`storm_dusk_shafts` and `storm_dusk_noshafts` are separate runs with different random weather, so compare `shafts/` instead.
There was no grain on the left of the sky in these pictures.

(b) Whether the shaft colour matches the cloud base: not answered. 8 shafts were active at dusk but none can be seen in this view.

## Notes
- Without `-DIWeatherSeed` each run picks its own seed. A, B and C had the same light budget anyway; D did not, so it was
  run again with A's seed (1797673806) and then matched.
