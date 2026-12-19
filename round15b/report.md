# Round 15b: overcast brightness, dusk colour, rain shafts (b56b65dd)

Copy C, seed 1797673806, -DINoLightning. Editor compiled, weather assets built. The MPC check was not run again (last pass: 68f2abbf; the material has changed since).
The two settings below were changed on the PC only and put back.

## Steady rain, 11:00 (budget base 2555, haze 2591, ground 394 cd/m2)

| | base | haze | ground | speckle up | speckle moor, left / right |
|---|---|---|---|---|---|
| as pushed (fill / 3) | 3589 (1.40) | 2167 (0.84) | 2244 (5.69) | 1.32 | 0.59 / 0.93 |
| cloud_fill_share 0.71 | **2547 (1.00)** | 1571 (0.61) | 1618 (4.11) | 1.31 | 0.59 / 0.95 |
| 0.71 and sky_light_dull 1.0 | **2544 (1.00)** | 1343 (0.52) | **659 (1.67)** | 1.33 | 0.46 / 0.72 |

(In brackets: times the budget.)

- **Base:** 0.71 lands on the budget. Changing the sky light does not move it.
- **Ground:** sky_light_dull 1.0 takes it from 4.11 to 1.67 times. Much closer, but **not on the budget**. The budget's 394 assumes the ground gives back 15% of the light; 659 would be about 26%, so what is left may be this grass being brighter than the budget's ground. Not checked.
- **Haze:** now about half the budget.
- **Speckle** looking up does not follow the brightness: about 1.3 in all three, target 0.5.

## Colour

| | Kelvin | Duv | r/g | b/g |
|---|---|---|---|---|
| overcast base, steady rain | 6640 | -0.0001 | 1.05 | 1.08 |
| storm dusk base | 6855 | 0.0000 | 1.03 | 1.10 |
| storm dusk colour sent, round 15 | 4221 | -0.0217 | 1.92 | 1.09 |

**The pink-purple storm dusk is gone:** it is a neutral grey now.

## Storm dusk had not settled: the fill's easing depends on frame rate

A minute after the jump to 19:54 the game was still sending 111 cd/m2 for a budget of 9, where round 15 had already reached 8.8.
ADISky::Apply eases the fill by one frame's GetDeltaSeconds() x 0.5, but ADIWeather::Tick only calls Apply every 0.1 s (ApplyIn). So the 2 seconds in the comment becomes about 19 seconds here, and longer the faster the game runs.
Suggested: ease by the time since the last Apply (0.1 s or more), not the frame's.
The dusk brightness is therefore left out of this report. The colour does not depend on it.

## Rain shafts (showers, 12:00; shaft_light 0.13 in use)

Three shafts, each shown and hidden, read just above the horizon.

| shaft | base just above | shaft shown | same place, hidden | shaft / base |
|---|---|---|---|---|
| 12 km | 3609 | 2375 (6674 K) | 3195 (6630 K) | 0.66 |
| 20 km | 3315 | 1590 (6690 K) | 2089 (6630 K) | 0.48 |
| 33 km | 3611 | 2467 (6671 K) | 3295 (6630 K) | 0.68 |

- **On screen the colour matches:** within about 60 K of the base, both on the Planckian line (Duv -0.0001).
- Each shaft darkens what is behind it by about 25%, a faint grey curtain.
- The shaft's own colour is bluer and far darker than the base: 209 cd/m2 at about 10100 K. It only looks matched because it covers about 27% of what is behind it. A denser shaft would look dark and blue.
- The sky was closed for this (closed 1.00), so it is not a shaft in the open with clear sky behind it. That view is still to do.

## Black band along the horizon

From 150 m up, the shaft pictures show a hard, nearly black strip on the horizon: about 20 cd/m2, between about 2400 in the cloud above and 4600 in the haze below. It is there with the shafts hidden. It is the dark band seen since round 14, and much plainer from this height.
