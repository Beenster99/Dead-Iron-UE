---
id: loading
title: Loading and the first minute
section: Getting started
order: 7
keys:
keywords: loading, load, splash, shaders, compiling, stutter, hitch, slow start, fps, frame rate, first minute, warm up, waiting, progress bar, pop-in
covers: Docs/Loading.md
---
When the game starts, and when you press **Start Solo**, host or join a game, a **DEAD IRON** splash covers the screen while the estate gets ready behind it. It shows which step it is on and what is loading, a bar with how far along it is in per cent, and the game's version and build in the bottom right corner.

## What it waits for

1. **Joining the game**: in co-op, your character from the host.
2. **Loading the land around you**: the ground, the shed, the trucks and the trees near you.
3. **Compiling shaders**: your graphics card's programs for everything in view, with how many are left. It waits for every last one, so the menus and the first minute don't stutter. The first start after a new version takes longest; later starts are quicker.
4. **Loading textures**: the sharp versions of what you can see.
5. **Setting out the estate**: the game finishes its own start-up (the trucks and wrecks out on the estate, the lighting and shadows) and waits until the frame rate is smooth, so the menu is smooth when it appears.

The menus' lettering, pictures and click sounds are loaded behind it too. Then it fades and the controls are yours. Done this way, the first minute of play runs at full frame rate instead of stuttering while all of that happens in front of you.

> While the splash is up, keys, the mouse and the controller do nothing. Each step has a safety limit, so a PC is never stuck behind it for good. The shaders' limit is long (ten minutes, or 45 seconds with none finishing), because they are the step that matters most.

See also [[settings]] (if the frame rate is low later on) and [[coop]].
