# Loading and the first minute

Owner: thread "Load and warm shaders behind splash". Files: `Source/DeadIron/UI/DILoadingScreen.*`,
`Tools/load_test.ps1`, `Tools/release/pso_cache.ps1`, the PSO lines in `Config/DefaultEngine.ini`.

## Why the start was slow

The person, 2026-11-30: "why is the game so low fps at the start?". Up to 0.6.0 the game opened straight
onto the estate with nothing in front of it, and **Start Solo** handed over a character the moment the
title shut. Everything below then happened in play, all at once:

| Cause | What it did |
|---|---|
| PSO compiles | `r.PSOPrecaching` starts compiling a thing's pipeline states when it loads, and `r.PSOPrecache.ProxyCreationWhenPSOReady` hides it until they're done. So the yard filled in piece by piece while every CPU core compiled. No bundled PSO cache was shipped for what precaching misses. |
| World Partition | The title's camera is high over the yard; the yard's own cells (shed, trucks, props) only streamed in when the player stood there. |
| Textures and Nanite | Streamed up from their lowest mips in the first seconds. |
| Lumen, distance fields, virtual shadow maps | Built from nothing: several heavy frames on any card. |

## 18 Dec 2026: the splash over the running game is off

The person, playing 0.20.1: "it sits there waiting for stable frames - for a long time. Please remove it and
just load the game." `UDILoadingScreen::Begin` now only reads the menu files (`FDIStyle::Warm`) and returns
(`DILoadingDetail::bWarmOverlay = false`). What is left is the movie player's splash during a blocking map
load. The waits described below are kept in the code, unused.

## What the game does now

- **During a blocking map load** (the game's start, hosting, joining, leaving to the title) Unreal's movie
  player shows the splash: DEAD IRON, "Loading the game files" and a bar (no % figure there: how far a
  blocking load has got is not known). `UDILoadingScreen::PrepareForLoad`
  readies it before each load (`UDISession::Travel`, `PreLoadMap`).
- **Once the map is in** (`PostLoadMapWithWorld`) the same splash stays over the running game, solid. The
  game goes on drawing underneath, so it warms exactly what the player will see. It waits, in order, for:
  1. the player (a joined game's character from the host; 20 s at most),
  2. the land around the player: World Partition's streaming complete and every streaming level shown (60 s),
  3. the shaders: PSO precache requests and the bundled cache's precompiles at 0, **every one** (the person,
     15 Dec 2026: the splash goes only "when the game and all shaders have completed", so the menus and play
     never stutter). Its limits are only safety nets: 600 s, or 45 s with the count not coming down at all
     (stuck, not slow). The bundled cache compiles in its fast batch mode while the splash is up,
  4. the textures the view wants (15 s),
  5. the estate set out and the light settled: 90 frames in a row faster than 50 fps, all of the above ready
     for a second, no PSO waiting for 2 s (120 s, never with shaders still compiling). In 0.18.0 the limit
     was 8 s and the counts were read in the first frame, before anything had spawned, so every wait passed
     at once and the person got the title menu at 4 fps while the estate's far recovery wrecks were still
     being made (1-2 s a frame). Now no wait passes before 30 frames have been drawn.
  Then it fades out in 0.35 s and gives the controls back: to the title's menu if it's up, else to play.
  Never more than 720 s in all, and never less than a second.
- **What it shows** (15 Dec 2026, a plain screen for now; a designed one can come later): DEAD IRON, the
  step and what is loading ("Step 3 of 5: compiling shaders"), a bar with its percentage, how many are left,
  and the build ("Version 0.18.0 (build 39)", `DINetVersion::BuildName`) in the bottom right corner.
- **The menus are warmed too**: `FDIStyle::Warm` reads the menu fonts (measuring their letters at the menu
  sizes), the plate and card scans and the click sounds behind the splash, so the first page, hover and
  click don't stall.
- **Start Solo** (the title is drawn over the play map, so there's no load) puts the same splash up over
  the yard until the cells around the player, their PSOs and textures are ready.
- While the splash is up it takes the keyboard, the mouse and the pad: nothing reaches the title, the
  Esc menu, help or the character.
- Test runs (any `-DI` switch, Docs/coop.md) skip it, so the other checks time their steps as before.
  The editor never shows it.

## The bundled PSO cache

What precaching misses is recorded and shipped. `Tools/release/package.ps1` runs the loading check a second time with
`-logPSO` (the first, measured run goes without it: logging can cost frames); `Tools/release/pso_cache.ps1` expands every recording kept so far against the cook's shader
stable keys (`[DevOptions.Shaders] NeedsShaderStableKeys=true`) into
`Build/Windows/PipelineCaches/PSO_DeadIron_PCD3D_SM6.spc` on the PC (not tracked), which the **next**
package cooks in. `r.ShaderPipelineCache.ExcludePrecachePSO=1` keeps precached states out of the recording.
An out-of-date cache is harmless: states it no longer knows are skipped.

## The check

`Tools/load_test.ps1 -Game <exe>` (`-DILoadTest`): the game started as a player starts it, the title's
splash waited for, Start Solo, the play splash waited for, then the first minute of play with a slow look
round the yard, every frame timed. It logs how long each splash took and the minute's average fps, 1% low,
worst frame and hitches over 50 ms (and every 10 s: fps, game thread, render thread and GPU ms, and
which way the player faced, so a slow minute says what it is bound by), then `DI TEST PASS load` or `DI TEST FAILED load: <why>`.

Passes on: the title within 180 s of starting, play within 60 s of Start Solo, 60 fps average, a 1% low
of 50 fps or better, at most 3 frames over 50 ms. `package.ps1` runs it after the other checks and reports
it as a warning, not a failure, until its first run on the PC shows what the first minute really is.
