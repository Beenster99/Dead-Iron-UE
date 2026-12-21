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
