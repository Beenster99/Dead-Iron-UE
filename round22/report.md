# Round 22 (201f4b5a), stopped part way: the PC was paused at the owner's request

Steady rain and 15b's showers view were finished. Fair noon was cut short, and storm dusk, dawn-glen and noon-yard never ran.
Seed 1797673806, -DINoLightning, 1280x720, switched live in one game. Ground patch albedo 0.094.
Budget, steady rain: base 2,555, haze 2,591, ground 394 cd/m2, global 8,243 lux.

| di.FogEmissive | base | haze | ground (lux) | strip N / S | 15b darkest row | emissive read back |
|---|---|---|---|---|---|---|
| as it is (1) | 2,643 (1.03) | 2,090 (0.81) | 275 (9,160; 1.11x) | 220 / 213 | **1,634** | 2,680 2,548 2,745 |
| 0 | 2,573 | 1,343 | 257 (8,550) | 39 / 31 | 1 | 0 |
| 0.7 | 2,692 | 1,862 | 287 (9,560) | 205 / 160 | 1,326 | 1,876 1,784 1,921 |
| as it is, again | 2,697 | 2,089 | 288 (9,590) | 227 / 213 | 1,634 | 2,680 2,548 2,745 |

Read back each picture: ambient scale 0 0 0; the atmosphere's height fog contribution 0.073 in steady rain and 0.024 in showers; sky light 0.28. No picture clipped more than 0.1%.

- **The strip is gone.** 15b's darkest row went from 43 to 1,634, and north / south from 137 / 85 to 220 / 213.
- **The ground is now on budget**, with the sky light at 0.28: 275 cd/m2, 9,160 lux, 1.11x (round 21: 786, 3.2x).
- **Haze is 0.81 of the budget.** It was 0.59, and with FogEmissive 0 it is 0.52.
- With the emissive off, the fog has nothing left to light it: the ambient scale is 0 and the sun term is tiny. So the strip comes back black (1).

## Finished after the pause (16:07 to 16:18, same 201f4b5a)

| moment | measure | round 22 | before / target |
|---|---|---|---|
| fair noon | base / haze / ground (lux at albedo 0.098) | 3,307 / 6,078 / 2,442 (78,100) | round 21: 3,257 / 6,134 / 2,414. Unchanged |
| dawn-glen as it is | top third / glen / ratio / clip (> 0.985) | **0.787 / 0.198 / 3.97x / 0.0%** | PT 0.62 / 0.25 / 2.5x |
| dawn-glen di.FogSunThrough 0 | same | 0.868 / 0.162 / 5.36x / 5.0% | the same as round 21 |
| noon-yard as it is | shed floor / back wall / yard / sky | 0.0366 / 0.0422 / 0.608 / 0.633 | |
| noon-yard r.VolumetricFog 0 | same | 0.0338 / 0.0336 / 0.608 / 0.630 | |
| storm dusk (19.9) | base / haze / ground cd/m2 | 11.6 / 9.9 / 1.5, brightest 35 | emissive 11.0 10.9 12.2 |
| night (21.5) | | all under 0.01 cd/m2 | emissive 0.003 |

- **Noon:** unchanged. Emissive 0, the ambient scale is back (1.42 1.32 1.24), and the height fog contribution is 0.825 (the sun through the clear sky).
- **Dawn:** sun-through-cloud takes the clipping away and moves the fog 0.87 -> 0.79 and the glen 0.16 -> 0.20. It is still above the PT top third, and the ratio is 4.0x against 2.5x.
- **Noon-yard:** volumetric fog adds +0.11 stops to the shed floor and +0.33 to the back wall. The yard and sky are unchanged (0.00 / +0.01). So volumetric fog explains only about a quarter of the floor's +0.40.
  - Boxes, on a 640x360 grid scaled up: floor rows 201-211, cols 250-490; back wall rows 130-190, cols 300-420; yard rows 260-360.
  - Medians are of the sRGB-decoded PNG.
- **Storm dusk and night:** nothing glows wrong. Dusk's emissive (11) matches its haze (9.9), and at night it is 0.003. There was no roof in these views, so the fog under a roof is checked only through the shed above. See dusk/dusk_night_glance.png.
