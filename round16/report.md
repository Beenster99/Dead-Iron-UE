# Round 16: horizon strip, dusk brightness, speckle (a82240da)

Copy C, seed 1797673806, -DINoLightning. Editor compiled, weather assets PASS, MPC check PASS (59).

## Brightness and colour

| cd/m2 (times the budget) | base | haze | ground | base colour |
|---|---|---|---|---|
| steady rain, 11:00 | **2550 (1.00)** | 1355 (0.52) | 659 (1.67) | 6643 K, Duv -0.0002 |
| storm dusk, 19:54, 60 s after the jump | **8.6 (1.08)** | 2.3 (0.29) | 2.0 (2.0) | 7047 K, Duv 0.0000 |

- **The easing fix works:** the fill sent at dusk was 6.0 both one minute after the jump and 55 s later. That is the budget's 8.4 x 0.71.
- Overcast night: base 0.00066 cd/m2, dark blue, no coloured glow. Ground and hills can still be made out.
- Noon cumulus: shading and dark bases kept, fill 0.

### Storm dusk without the fill (cloud_fill_share 0, on the PC only, put back)

Base 0.1 cd/m2 against 8.6, so **the fill is about 99% of the dusk base**. Without it the view is dark and purple (base 10800 K, Duv -0.013).
The two runs' budgets differ a little (8 and 11), as the first had gone through cumulus before.

## Horizon strip: still there

Same view as round 15b, from 150 m up:

| | darkest row | rows under 200 cd/m2 |
|---|---|---|
| 15b | 19 | 4 |
| 16 | 43 | 6 |

In steady rain it reads about 100 cd/m2, between about 1400 in the cloud above and 900 below. What each layer does to it:

| switched off | darkest row |
|---|---|
| nothing | 102 |
| fog (showflag.fog 0) | 100 |
| the high cloud sheet | 103 |
| the clouds (r.VolumetricCloud 0) | the whole sky is this dark, 15 to 68 |

- **It is not the fog**, so the fog ambient change could not remove it.
- It is the bare sky showing between the hard lower edge of the cloud and the haze under it. With the clouds off the whole sky is that dark.
- Likely reasons, not tested: the cloud is drawn only so far out and stops short of the horizon, and the sky atmosphere behind it is lit by the beam that deck_beam_cut takes to 2%.
- Ways to test: bring the sky atmosphere's light back up under a deck, or take the cloud's far edge out past the horizon (its tracing distance; our code sets no value for it).

## Speckle: the cloud march, fixed to the screen

Five frames about 0.28 s apart, camera still.

| looking up | speckle | the next frame matches | frame 1 to 5 |
|---|---|---|---|
| as it is | 1.35 | 0.87 at the same place | 0.84 at the same place |
| no fog | 1.39 | 0.86 | 0.83 |
| no cloud | 0.48 | 0.36 | |

- **It is on the cloud, not the fog.** Switching the fog off changes nothing.
- **The pattern does not change from frame to frame, and it stays at the same place on the screen** while the cloud's own shapes drift 3.7 pixels. Averaging the five frames leaves 1.28 of 1.35; changing noise would fall to 0.60.
- It is fine grain, 1 to 2 pixels wide, with no lines. At 30 degrees up it is the same (1.09).
- So it looks like the march's start offset for each pixel. The shader does change it over 8 frames (VolumetricCloud.usf 801 and 804), but what is left after blending keeps the same pattern. More blending over time will not remove it. More view samples, or less brightness change per march step, should. Not tested.
