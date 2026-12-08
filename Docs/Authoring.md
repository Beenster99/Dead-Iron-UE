# Hand-made Unreal assets (quality plan stage Q0)

Policy (the person, 8 Dec 2026): best quality is the default. Things that are properly made by hand
in the Unreal editor (effects tuning, lighting set-ups, physics assets, animation, sound graphs,
materials that need the graph editor) are made there, on Si-Beast, and kept in this repository.
"A script cannot make it" is never a reason to build something lesser.

## Where they live

| Path | What |
|---|---|
| `Content/Authored/` (`/Game/Authored` in Unreal) | Every hand-made asset. Tracked, stored in **Git LFS** (`.gitattributes`). |
| the rest of `Content/` | Built by the `Tools/` scripts or imported. Not tracked (`.gitignore`). |

One folder per area: `Authored/Lighting`, `Authored/Niagara`, `Authored/Physics`,
`Authored/Materials`, `Authored/Animation`, `Authored/Audio`, `Authored/Levels`. Names follow
Unreal's prefixes (`NS_`, `M_`, `MI_`, `PHYS_`, `ABP_`, `MS_` ...) with `DI` after the prefix, as the
built assets do (`NS_DIRain`).

## Rules

1. **Build scripts never write there.** No `Tools/` script and no editor C++ builder may delete,
   create or save over `/Game/Authored`. They may load and place authored assets.
   CI: `Tools/authored/check_authored.py` (workflow `authored.yml`).
2. **Only `Content/Authored` is tracked**, and only through LFS. The same check fails a raw
   `.uasset`/`.umap` or one outside that folder.
3. **Code finds authored assets by path, and says so when one is missing.** A missing authored
   asset is an error in the log and in the test that covers the feature, never a silent fallback to a
   cheaper look.
4. **Built then hand-tuned:** when a script-built asset (say `NS_DIRain` from
   `DIWeatherNiagaraBuilder`) needs hand tuning, move it into `Authored/`, delete its builder code in
   the same PR, and point the game at the new path. Otherwise the next rebuild throws the tuning away.
5. **One editor at a time on Si-Beast.** The Releases, rain/Niagara and quality threads share the PC.
   Check nobody else is driving Unreal before opening it.
6. **Commit with the change that uses it**: the asset, the code that loads it, and the test, in one PR.
7. **Judged on screen.** A visual asset is finished when it has been seen in a capture against a
   reference, then by the person in a build. Tests passing is not enough.

## The route from the editor to GitHub

Si-Beast holds the working copy the packaging uses. Once it is signed in to GitHub (one-time, the
person approves it in their browser):

```
git lfs install                       # once per machine (Git for Windows ships git-lfs)
git switch -c claude/<topic>          # from an up-to-date main
# ... make or change assets under Content/Authored in the editor, save all ...
git add Content/Authored Source Tools Docs
git commit -m "..."
git push -u origin claude/<topic>
```

The cloud thread then opens the PR. Until the PC is signed in, editor assets cannot travel: the
text-patch route the PC uses for code (`git format-patch`) is only for source files.

Pulling: `git pull` on Si-Beast brings authored assets with it (LFS fetches them). Close the editor
first; Unreal holds open assets locked.

LFS budget: GitHub Free gives 10 GiB storage and 10 GiB download a month. Large source textures
(scans) go in only at the resolution the game uses.

## What every brief carries (quality checklist)

Every plan and thread brief in this project states:

- **Best approach chosen:** the Unreal system and method, and that it is the highest-quality one.
- **Cheaper options offered:** each with what is lost and saved. Silence means best.
- **Named means used:** any system the person or a plan named is used; a swap needs their yes.
- **Editor work:** what is made by hand in the editor, and where under `Content/Authored`.
- **Reference:** the photos or game stills the result is compared with on screen.
- **Frame rate:** 60 fps is a limit; meet it by making the best approach efficient or adding a
  quality setting, never by dropping to a cheaper method.
- **Result line:** whether the best approach was delivered, and if not, exactly what was not.
