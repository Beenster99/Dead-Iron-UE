# Round 21: the ground's excess is the sky light; HazeDeckBack barely moves the haze; dawn fog is not the ambient term (be28f2f1)

Copy C, seed 1797673806, -DINoLightning, 1280x720, each case switched live in one game and put back. Sky factor 1.000 everywhere (d0bf4e2b took effect). Albedo of the ground patch 0.094 (steady), 0.098 (noon).

## Steady rain (budget: base 2,555, haze 2,591, ground 394 cd/m2, global 8,243 lux; closed 0.93, sun 2,168 lux)

| case | base | haze | ground (lux on it) | strip N / S | clipped |
|---|---|---|---|---|---|
| as it is (HazeDeckBack 1) | 2,619 | 1,525 | 786 (26,300) | 137 / 85 | 0.1% |
| HazeDeckBack 0 | 2,577 | 1,528 | 834 (27,900) | 133 / 86 | 0.0% |
| **SkyLightTrim 0.31** | 2,677 | 1,410 | **290 (9,700)** | 68 / 40 | 0.1% |
| SkyLightTrim 0.5 | 2,671 | 1,439 | 434 (14,500) | 86 / 51 | 0.1% |
| Lumen GI off (method 1 -> 0) | 2,738 | 1,532 | 825 (27,600) | 144 / 91 | 0.1% |
| sun off (ShowFlag.DirectionalLights 0) | 2,659 | 1,539 | 861 (28,800) | 133 / 80 | 0.0% |
| as it is, again | 2,677 | 1,522 | 776 (26,000) | 133 / 87 | 0.1% |

- **The ground's 3.2x is the sky light.** The ground follows SkyLightTrim almost in proportion: 0.31 gives 290 cd/m2 (0.37 of 786), 9,700 lux, about 1.2x the budget. GI off and sun off change nothing beyond noise.
- The strip darkens with the sky light too (137 -> 68), so the far ground in it is sky-lit ground seen through the fog.
- **HazeDeckBack does not reach the haze**: 1,525 against 1,528. In 15b's showers view (factor 50 there) it moves the darkest row only 22 -> 43 (rows 124-140: 1,901 ... 43 ... 616 against 1,887 ... 22 ... 625). The fog ambient it scales is a small part of what lights the far fog.

## Fair noon (closed 0.00, sun 120,000 lux; budget base 10,071, haze 6,681, ground 2,474)

| | base | haze | ground (lux) | clipped |
|---|---|---|---|---|
| HazeDeckBack 1 | 3,257 | 6,134 | 2,414 (77,200) | 0.1% |
| HazeDeckBack 0 | 3,336 | 5,936 | 2,394 (76,500) | 0.0% |

Nothing changed: the cut is 1 there. Ground 0.98x the budget and haze 0.92x. The base box reads 0.32x, but in fair weather it may hold blue sky rather than cloud base, so it is not a like-for-like reading.

## Dawn-glen (light_ref.ps1, seed 1, Q3, no path tracing, 4K): five short runs, one setting each

Median linear luminance of the PNG (sRGB decoded, as the lighting report reads it). Glen = lower half. Targets: top third 0.62, glen 0.25, 2.5x.

| run | top third | glen | top / glen | clipped (> 0.985) all / top third |
|---|---|---|---|---|
| HazeTrim 1 | 0.868 | 0.162 | 5.4x | 5.0% / 6.4% |
| HazeTrim 0.7 | 0.867 | 0.163 | 5.3x | 6.4% / 9.1% |
| HazeTrim 0.5 | 0.867 | 0.164 | 5.3x | 5.7% / 8.9% |
| r.VolumetricFog 0 | 0.853 | 0.119 | 7.1x | 1.4% / 2.0% |
| ShowFlag.Fog 0 (all fog) | 0.714 | 0.359 | 2.0x | 0.0% / 0.0% |

- **HazeTrim does nothing at dawn either** (0.868 / 0.867 / 0.867).
- Volumetric fog adds to the near glen (0.119 -> 0.162) and to the clipping, not to the top third.
- With all fog off the top third drops to 0.71 and the glen rises to 0.36. So **the top third's brightness is the height fog's own inscatter**, not its ambient term and not the volumetric fog. That leaves the fog's directional inscattering (sun at 1.4 deg) or its inscattering colour / sky-atmosphere contribution. I did not split those two.
- The cvar runs passed through -ExecCmds; the log echoes only ShowFlag.Fog, but the vfog0 and fog0 pictures show their settings took. HazeTrim is a live cvar read each tick, so I expect it took too, but its log gives no proof.
