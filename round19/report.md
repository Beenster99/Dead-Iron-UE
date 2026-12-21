# Round 19: the sky factor, and what brightens the ground (0d26825e)

Copy C, seed 1797673806, -DINoLightning, 1280x720. Editor compiled. Nothing here was timed. Each "times the budget" is against the budget line the game logged with that picture.

## The numbers

| run | darkest horizon row, cd/m2 | base | haze | ground |
|---|---|---|---|---|
| steady rain, as it is | north **137** (r18: 134), south **85** (r18: 88) | 2,677 (1.05) | 1,656 (0.64) | 808 (2.05) |
| same game, 40 km x2 shadow map forced on | | 2,623 (1.03) | 1,671 (0.64) | 845 (2.14) |
| same game, map back to 150 km x1 | | 2,653 (1.04) | 1,671 (0.64) | 875 (2.22) |
| same game, sky factor 1 instead of 9.2 | | 2,711 (1.06) | 1,650 (0.64) | 886 (2.25) |
| same game, sky factor back to 9.2 | | 2,722 (1.07) | 1,662 (0.64) | 857 (2.18) |
| **steady rain, fill 0.71** | | **2,184 (0.85)** | 1,368 (0.53) | **659 (1.67)** |
| 15b's view, showers | **45** (r18: 22) | | | |
| storm dusk, 19:54 | | 13.0 (1.18) | 4.3 (0.39) | 3.5 (1.75) |

Steady rain budget: base 2,555, haze 2,591, ground 394 cd/m2 (closed 0.93). Dusk: base 11, haze 11, ground 2.

## Horizon strip: not fixed

- In steady rain the game set the sky factor to **9.2** (1 / the deck cut of 0.108). The strip did not change: 137 and 85 against 134 and 88.
- The reason, from the engine's SkyAtmosphere.usf (lines 969 to 971): the factor only scales pixels where nothing else is drawn, the bare sky. The strip has something drawn behind it, the far ground or the sea, so the factor never reaches it. That pixel is lit through the aerial perspective, by the cut beam.
- With deck_beam_cut 0 in round 18 the beam lit that aerial perspective too, which is why that test cleared the strip.
- In 15b's view (showers) the game left the sky factor at **1.0**, although the budget logged closed 1.00. The strip there went from 22 to 45, within what other things move. Either the factor is not set in that weather, or it is set later than my reading.
- What would reach the strip: the aerial perspective's own light. For example, keep the beam uncut and cut the ground's light some other way, such as through the sky light, the ground materials, or a light channel. Not tested.

## Ground: it is the fill

- **Fill 0.71 against 0.87: ground 659 against 808 to 886, base 2,184 against 2,623 to 2,722.** The ground follows the fill.
- The forced 40 km map (845) and sky factor 1 (886) both land inside the 808 to 886 the same game wanders through when left alone. So neither the shadow map nor the sky factor raised the ground.
- My reading: the sky light is captured from the brighter cloud base, so more fill means a brighter base, a brighter capture, and a brighter ground. There is no fill value that puts both on the budget: 0.87 gives base 1.05 and ground 2.05, 0.71 gives base 0.85 and ground 1.67. The ground needs its own correction.

## Storm dusk

- Not blown out. The brightest sky row is 14.8 cd/m2, against 17.8 in round 16. The view below the horizon is 3.6 to 4.3, against about 2.
- The base is 13.0 against a budget of 11 (1.18). Neutral grey, with a faint violet at the far horizon to the north (see dusk_y000).
- The game's sky factor here was 50 (closed 1.00).

## Pictures

- steady/: steady_meas, steady_map40, steady_back, steady_sky1, steady_back2, strip_y000, strip_y180
- fill71/: steady_meas
- shaft/: shaft0_on, shaft0_off
- dusk/: dusk_up, dusk_30, dusk_meas, dusk_y000, dusk_y180
