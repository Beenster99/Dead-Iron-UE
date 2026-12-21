# Round 20: the strip is the height fog; the ground gets 3x its light (5627bc67)

Copy C, seed 1797673806, -DINoLightning, 1280x720. Each test was switched live in the same game and put back. Show flags were set on the measuring capture as well as the screen.

**Round 16's "it is not the fog" was wrong.** That test set ShowFlag.Fog 0 on the screen only, and the capture I measure with keeps its own show flags, so it still drew the fog.

## The numbers

| steady rain | base | haze | ground | strip north / south (darkest row) | 15b's view, showers: darkest row | sky factor | clipped, top third |
|---|---|---|---|---|---|---|---|
| as it is | 2,643 (1.03) | 1,532 (0.59) | 789 (2.00) | 137 / 85 | 45 | 9.2 / 50 | 0.0 to 0.1% |
| **Fog off** | 2,685 | 2,842 | 870 | **403** / 90 | **2,744** | | 0.1% |
| Atmosphere off | 3 | 232 | 873 | 54 / 83 | 0 | | 0.0% |
| di.AerialDeck 0.3 | 2,725 | 1,817 | 843 | 140 / 87 | 48 | | 0.0% |
| di.AerialDeck 0 | 2,812 | 1,958 | 847 | 150 / 94 | 48 | | 0.0% |
| di.HazeTrim 1.56 | 2,680 | 1,571 (0.61) | 884 | 141 / 87 | 59 | | 0.0% |
| as it is, again | 2,699 | 1,530 | 782 | 134 / 86 | 45 | | 0.0% |

Budget, steady rain: base 2,555, haze 2,591, ground 394 cd/m2 (closed 0.93). The sky factor is 9.2 in steady rain and 50 in 15b's showers.

## 1. What makes the strip: the height fog

- With the fog off, 15b's view has no strip: its darkest row goes from 45 to **2,744**, with the far ground at about 5,400 behind it. North goes from 137 to 403. South, where a hill fills the view, barely moves.
- The aerial perspective scale does nothing to it: 48 and 48 against 45 at 0.3 and 0. So it is not the atmosphere's aerial perspective.
- **Atmosphere off** takes the cloud with it (base 3 cd/m2), so it tells nothing about the strip.
- di.HazeTrim 1.56 moves it very little: 45 to 59, and haze only 1,532 to 1,571. So the fog's light there is mostly not the ambient term HazeTrim scales. My reading, not tested: the fog's far distance is lit by the cut sun (its directional inscattering, or volumetric fog lit by the beam), or the far ground is simply hidden behind thick fog with too little light of its own.

## 2. HazeTrim 1.56

Strip 141 / 87 / 59, haze 1,571 (0.61 of the budget), base 2,680, ground 884. **It does not lift the haze to the budget** (it gives 2.5%, not 56%). Ground 884 lies within the 782 to 884 this game wanders through.

## 3. Ground: too much light, not a pale material

- The ground patch's base colour, read linear by a SceneCapture in BaseColor mode, is **0.094** (rgb 0.083, 0.103, 0.036). That is greener and darker than the budget's 0.15. The sky reads 0, as it should.
- Light on the ground = 789 x pi / 0.094 = **26,400 lux** (per pixel 24,800 to 28,300). **The budget's global light is 8,243 lux, so the ground gets 3.2 times its light.**
- It is not the material. With the budget's 0.15, the right albedo would make it brighter still.
- In 15b's view the ground's base colour is 0.27 (paler, drier grass and rock).
- No grey card or known-albedo object was in view.

## 4. The sky factor in the showers view

**DeckCutNow is 0.02 there.** At every picture the sun read 240 lux (120,000 x 0.02) and the sky factor 50.0. Round 19 read the factor 25 s after the weather change, before the deck had closed in the game. That reading was too early, not a fault.

## dawn-glen (light_ref.ps1, seed 1, quality 3, no path tracing)

Sun 120,000 lux, sky factor **1.000**, closed 0.00 (tau 18.4) all through the moment. The picture clips **0.4%** of all pixels and 0.8% of the top third.
With this setup the factor does not touch dawn, and I do not see 60 to 70% clipping. If the lighting thread's figure is from the path-traced picture or another setting, that would explain the difference.
