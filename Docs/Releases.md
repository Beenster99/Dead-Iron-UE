# Releases and version numbers

Owner: the releases thread ("Releases"). Files: `VERSION`, `CHANGELOG.md`, `Tools/release/`, this page.

## The version

`MAJOR.MINOR.PATCH`, kept in one place: the `VERSION` file at the repository's root (just `0.1.0`).

- **0.x** until the game is finished enough to call 1.0.
- **MINOR** goes up for a build with new things to play (normally once per stage, or when the person
  asks for a build after new features have landed): 0.1.0, 0.2.0, ...
- **PATCH** goes up for a build that only fixes the one before it: 0.1.1, 0.1.2, ...
- **Build number**: every package on the PC gets the next one (1, 2, 3, ...), counted in
  `G:\Dev\Dead-Iron-UE-Builds\builds.txt`. It tells two packages of the same version apart and goes
  into the co-op check, so only the very same build can join.

The releases thread bumps `VERSION` and adds the `CHANGELOG.md` entry in a pull request before a
build is packaged, then records the commit built, the exe's path and the known issues there once it
has packaged. Git tags and GitHub releases can't be made from the cloud sessions, so `CHANGELOG.md`
is the record; a `v<version>` tag on the commit it names can be added by hand at any time.

## Where it shows

- The exe and its folder: `G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.1.0\Windows\DeadIronUE-0.1.0.exe`.
  A second package of the same version (no bump) goes to `DeadIronUE-0.1.0-b<build>` so nothing is
  overwritten.
- The title menu and the foot of the F1 help: "Version 0.1.0 (build 1)" (`DINetVersion::BuildName`).
  In the editor, with no `Data/build.json`, it reads `VERSION` and says "Version 0.1.0, a dev build".
- The F1 help's "What's new" topic, headed by version, and `CHANGELOG.md`.

## Packaging (on Si-Beast)

After the levels are built (the stage-end run, `/mnt/project-files/map/stage-end-run.md`):

```
powershell -ExecutionPolicy Bypass -File G:\Dev\Dead-Iron-UE\Tools\release\package.ps1
```

It reads `VERSION`, picks the build number, writes `Data/build.json`
(`{"version", "round", "commit", "built", "local_changes"}`; git-ignored, staged with `Data/`), runs
`BuildCookRun` (Development, Win64, pak, archive), renames the small top-level launcher `DeadIron.exe`
to `DeadIronUE-<version>.exe` (it starts `DeadIron\Binaries\Win64\DeadIron.exe`, which keeps its
name), writes a `README.txt`, launches it once with `-DIPerf=30` and ends with
`DI RELEASE PASS: <exe> <GB> GB` or `DI RELEASE FAILED: <why>`. Options: `-Config Shipping`,
`-NoLaunch`, `-Out <folder>`, `-Engine <folder>`.

## Each release

Posted in the project's "Releases" thread: the version, where the files are on Si-Beast, what's new,
what's known broken, and the controls if they changed. The same notes go in `CHANGELOG.md`. The game
itself isn't uploaded to GitHub (a packaged build is several GB, over GitHub's 2 GB a
file), it stays on Si-Beast.
