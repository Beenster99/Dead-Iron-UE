# The in-game help (F1)

Owner: the help thread ("Build in-game F1 help"). Folders: `Source/DeadIron/Help/` (Unreal: the screen,
the pictures, their capture), `Source/DeadIron/Sim/Help/` (plain C++: topics, contents, search),
`SimTest/Help/`, `Data/Help/`, `Tools/help/`, `.github/workflows/help.yml`. **The topics themselves are
everyone's**: each area keeps its own up to date (below).

## What the player gets

**F1** anywhere (on foot, in a seat, over the title or the Esc menu; also a **Help** button on the Esc
menu) opens a full screen of help: a search box along the top, the **contents** (every topic by
section) or the **search results** down the left, and the topic on the right with its tables, tips,
pictures and blue links to other topics. **Back** (or Backspace) goes back; **F1** or **Esc** shuts it.
The contents' sections fold: each heading shows the section's name and how many topics it holds, and a
click opens it out or shuts it, so the contents read as an overview. At first only the section of the
topic help opens at is open; going to a topic in another section (a link, the search, Back) opens that
one. **Open all** and **Shut all** sit at the top. What is open is kept until the game is closed.
In a driving seat it opens at `driving`, otherwise at the last topic read (first time: `welcome`).
The HUD shows a small "F1 help" in the bottom right corner.

- **Co-op:** opening help is local to the player. It never pauses the host's game or anyone else's; your
  own character lets go of the controls while it is up. Alone it pauses, like the Esc menu.
- **Search** runs as you type: every word must be found, the last may be half typed, words are lightly
  stemmed ("winching" finds "winch"), titles, keys and keywords count most, a single letter only
  matches a key ("h" finds the topics that list H). Enter opens the best result.
- **Pictures** show when their file exists; until then a "(picture to come)" frame keeps their place,
  so a topic works before its pictures are taken.
- Topic files are read again each time help opens, so an edited file shows without restarting.
- Nothing is drawn or ticked while help is shut (no frame-rate cost in play).

## A topic file

One file per topic, `Data/Help/Topics/<id>.md` (the id is the file's name: lower case, digits, dashes):

```
---
id: winch
title: The winch and hook
section: Recovery
order: 1
keys: H, U, Y, 1
keywords: cable, tow, stuck, bogged
covers: Docs/Recovery.md
---
First paragraph: what it is, in a sentence or two (it is the search result's line).

![ranger-winch] A caption under the picture.

## A heading

- A bullet. An indented next line carries it on.
1. A numbered step.

| Key | What |
|---|---|
| **H** | Take the hook |

> A tip, in a box.

**bold**, `a key or command`, [[another-topic]] (its title as the link) or [[another-topic|other words]].
```

| Field | What |
|---|---|
| `id`, `title`, `section` | Required. Sections are ordered by `Data/Help/sections.txt`; a new one goes at the end until the help thread files it |
| `order` | Place within its section (low first), default 100 |
| `keys` | Every key the topic explains, as the player sees it: `1`, `Left mouse`, `Right mouse`, `Mouse wheel`, `Space`, `Left Shift`, `Left Ctrl`, `Tab`, `Esc`, `[`, `]`, `Up`, letters as capitals. The check below reads it |
| `keywords` | Other words a player might search with |
| `covers` | The `Docs/` pages this topic is the player's side of |

Write for a player, not a programmer: what they see, which key, what happens. No class names or file paths. A vehicle is
"it", never "she" or "her" (the check below fails a topic that says so; `Tools/help/it_not_her.py` turns a
topic over, then read it through).

## The convention: every feature comes with its help

**Each area adds or updates its help topic in the same pull request as the feature** (new keys, a new
tool, a new job, a change to what a key does). Then the help never falls behind the game.

`Tools/help/check_help.py` runs on every pull request (the **Help** workflow) and fails it when:

- a key the game reads (any `EKeys::X` under `Source/`, pad keys aside) is in no topic's `keys:`;
- a page in `Docs/` is in no topic's `covers:` (pages not for players are listed in `Data/Help/check.json`);
- a console command (`FAutoConsoleCommand`) is in no topic (they go in `console.md`);
- a topic won't parse or links to a topic that isn't there;
- a picture has no shot in `Data/Help/shots.json` to take it.
- a topic calls a vehicle "she" or "her" (topics about a real person, the despatcher, are in `check.json`
  `she_ok`).

`SimTest/Help` (in the SimTest workflow) reads every real topic with the game's own parser and checks
the contents and some searches a player would make. Run both before a pull request:

```
python3 Tools/help/check_help.py
cmake -S SimTest -B build/simtest && cmake --build build/simtest --config Release && ctest --test-dir build/simtest -C Release --output-on-failure -R help
```

The help has no "What's new": it stands alone for each release (the person, 15 Dec 2026), so a topic
says how the game is now, not what changed. The help thread reads new topics for tone and fills the gaps.

## Pictures

A picture in a topic, `![shot-id] caption`, is a shot in `Data/Help/shots.json`, taken on the PC by
`Tools/help/help_shots.ps1` (it rides along with the stage-end PC run). For each map with shots it runs
the game alone with `-DIHelpShots=all` (`Help/DIHelpShots.h`): first the help check (every topic shown
on the F1 screen, a few searches; `DI TEST PASS help:...`), then for each shot a camera where the shot
says, its console commands, the help opened if asked, and a PNG in `Saved/HelpShots/`. The script makes
1280-wide JPEGs in `Saved/HelpShots/ready/`; those go into `Data/Help/Shots/<id>.jpg` in the repository.
The game looks in `Data/Help/Shots` first, then `Saved/HelpShots` (so on the PC a picture shows as soon
as it is taken).

A shot:

| Field | What |
|---|---|
| `id`, `map` | Required. `map` is the level's name (`Yard`, `Proving`, `Estate`) |
| `subject` | What the camera is placed from: `class:DITruck` (the first actor of that class, by Unreal class name without its prefix letter), `tag:<tag>`, `near:<class>:<x>,<y>` (the one nearest that place, Unreal cm), `player`, `view` (the player's own eyes), or `at:` (then `from` and `look` are world cm) |
| `from`, `look` | The camera's place and where it looks, cm in the subject's own frame (a truck's nose is her -Y, her left -X) |
| `fov`, `wait`, `hud` | Field of view (60), seconds to wait first (2), keep the HUD (false) |
| `commands` | Console commands run first (`di.Weather showers`) |
| `help`, `search` | Open the help on that topic (the picture then has the UI), and type that into its search |

`-DIHelpCheck` alone runs only the help check (no pictures) and quits.
