---
id: loading
title: Loading and the first minute
section: Getting started
order: 7
keys:
keywords: loading, load, splash, shaders, compiling, stutter, hitch, slow start, fps, frame rate, first minute, warm up, waiting, progress bar, pop-in
covers: Docs/Loading.md
---
When the game starts, and when you press **Start Solo**, host or join a game, a **DEAD IRON** splash covers the screen with a bar while the estate gets ready behind it.

## What it waits for

1. **Joining the game**: in co-op, your character from the host.
2. **Loading the land around you**: the ground, the shed, the trucks and the trees near you.
3. **Preparing shaders**: your graphics card's programs for everything in view, with how many are left. The first start after a new version takes longest; later starts are quicker.
4. **Bringing in the textures**: the sharp versions of what you can see.
5. **Settling the light**: a moment for the lighting and shadows to build, until the frame rate is steady.

Then it fades and the controls are yours. Done this way, the first minute of play runs at full frame rate instead of stuttering while all of that happens in front of you.

> While the splash is up, keys, the mouse and the controller do nothing. Each step has a time limit, so a slow PC is never stuck behind it.

See also [[settings]] (if the frame rate is low later on) and [[coop]].
