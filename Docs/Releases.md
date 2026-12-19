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
- `CHANGELOG.md`, headed by version. (The F1 help has no "What's new": it stands alone for each release.)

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

## The play check

From 0.20.2 a build is only ready once it has been played as the person plays it (18 Dec 2026: 0.20.1
shipped a hitch every 4 s that the one-minute loading check, at 1080p, only called a warning).
`Tools/play_test.ps1 -Game <exe>` (package.ps1's `play` check, core, so on every build) starts the
packaged game with the player's own saved settings (`-DISettings`), the Epic preset and 4K
(`-DIQuality=3 -DIResX=3840 -DIResY=2160`; none of it is saved over theirs), from the title through
Start Solo, then `Game/DIPlayTest.h` plays about four and a half minutes, every frame timed:

| Part | What | Time |
| --- | --- | --- |
| `play:shed` | on foot in the shed and yard by day (11:00), walking and turning | 70 s |
| `play:drive` | a Ranger stood on the track nearest the yard (features.json `ways`), the player in her seat, started and driven along it and the ways it joins (aiming 15 m ahead, easing for bends, backing out when stuck) | 100 s |
| `play:rain` | heavy rain and thunder on the ground she churns, lamps on, still driving (19 Dec: rut patches remade in rain cost a 480 ms frame) | 60 s |
| `play:night` | the clock to 23:00, still raining, still driving | 60 s |

The first 3 s of each part settle. A part fails on a frame over 100 ms, a 1% low under 40 fps, or
repeating hitches: frames over 33 ms and 2.5x the part's median more often than once in 12 s, or four or
more at a steady beat. The drive also fails if she gets under 300 m along the track (0.20.2 drove off across country and was stuck in 16 m). The check's own Ranger spawn isn't timed. It takes the
screen at 4K for four to eight minutes, so it runs with the PC to itself, after the other checks.

## Test time

Measured on 0.9.0 and 0.10.0 (2 Dec 2026): the level builders take about 26 minutes, packaging about 4,
package.ps1's checks 15, and the other test scripts 45 to 55. A game starts in about 3 s, so the time is
the tests themselves. So a build runs only the tests that can have changed, and the whole suite runs
every 3 days (the person, 2 Dec 2026).

- **Quick run** (most builds): the core checks (props, start, sound, co-op, loading) every build, plus
  any test that failed or never passed on Si-Beast, plus every test whose areas changed since the commit
  it last passed on. Areas are in `Tools/release/tests.json`; a change to a test's own C++ check
  (`DI<Name>Test.h/.cpp`) only reruns the scripts that name it. A file no test names, or one everything
  uses (`Source/DeadIron/Game`, `Net`, `Config`), reruns every test.
- **Full run**: every test, when the last full run recorded on Si-Beast is 72 hours old or more (or
  `--full`).
- The Yard is an editor-only test map (only the Estate ships), so the tests that used to run on both
  maps (ground, spawn, stand, gear, worklight, weld, wash) run on the Estate only.
- **Fail fast**: every `*_test.ps1` dot-sources `Tools/release/failfast.ps1` and stops 60 s after its
  first `DI TEST FAILED` line instead of sitting out its timeout (0.9.0's director check failed after a
  minute and then waited 20 for the guest). `$env:DI_FAILFAST_GRACE` changes the 60 s; 0 turns it off.

On Si-Beast, after the builders:

```
python -I Tools\release\pick_tests.py pick --version <ver> --out G:\Dev\Dead-Iron-UE-Builds\pick-<ver>
  (writes steps-package.json: package.ps1 -Checks <picked>, and steps-tests.json: the rest, both in the
   runner's {name, file, args, timeoutMin} form; prints QUICK or FULL and why each test is in)
<runner> steps-package.json, then <runner> steps-tests.json
python -I Tools\release\pick_tests.py record --pick G:\Dev\Dead-Iron-UE-Builds\pick-<ver>\pick.json --logs <runner's logs folder>
  (stores in G:\Dev\Dead-Iron-UE-Builds\test-record.json the commit each test last passed on)
```

`package.ps1 -Checks all` (the default) still runs every package check. A new `*_test.ps1` must be added
to `tests.json` with the paths it checks: the Releases CI check (`pick_tests.py check`) fails otherwise.

## Builder time

The editor builders took about 26 minutes a build (2 Dec 2026), mostly re-importing art that hadn't
changed (the environment 6 minutes, the vehicles 5). /Content stays on Si-Beast between builds, so
`Tools/release/pick_builders.py` skips a builder whose inputs (`Tools/release/builders.json`) are the same
as when it last succeeded there. A builder still runs when its inputs changed, when one it comes after
runs (the estate after the environment, the shed after the estate), when what it makes is missing, when
it never succeeded or failed last time, when the project file or Config changed, and every 72 hours (all
of them). make_terrain and the MPC check run every build.

```
python -I Tools\release\pick_builders.py pick --out G:\Dev\Dead-Iron-UE-Builds\pick-<ver> [--python <python.exe>]
  (writes steps-builders.json for the runner, in order; prints why each builder runs or is skipped)
<runner> steps-builders.json
python -I Tools\release\pick_builders.py record --pick G:\Dev\Dead-Iron-UE-Builds\pick-<ver>\builders-pick.json --logs <runner's logs folder>
  (a builder whose step ended exit=0 with no FAILED line is stored in G:\Dev\Dead-Iron-UE-Builds\builder-record.json)
```

A builder that reads a new folder must list it in its `inputs`, and a new builder goes in
`builders.json` in its place in the order; `pick_builders.py --full` runs them all.

## Each release

Posted in the project's "Releases" thread: the version, where the files are on Si-Beast, what's new,
what's known broken, and the controls if they changed. The same notes go in `CHANGELOG.md`. The game
itself isn't uploaded to GitHub (a packaged build is several GB, over GitHub's 2 GB a
file), it stays on Si-Beast.
