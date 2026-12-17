# The front end: menus, settings, key bindings and saved games

Owner: the front end thread ("Build front end menus and settings"). Copied across from torque-shed-ue
(`Coop/TorqueMenuPawn`, `Coop/TorquePlayerController`'s menu pages, `Coop/TorqueSettings`,
`Coop/TorqueKeys`, at 456b80e) and adapted to Dead Iron: PC flat screen, first person, trucks.

| Where | What |
|---|---|
| `Source/DeadIron/UI/DIMenus.*` | `SDIFrontMenu`: the title and the Esc menu, every page, and the hands-off check (`-DITitleTest`) |
| `Source/DeadIron/Game/DISettings.*` | `FDISettings`: every setting, kept in `GameUserSettings.ini` `[DeadIron.Settings]`, and how each goes on the game |
| `Source/DeadIron/Game/DIKeys.*` | `FDIKeys`: every rebindable action, two keys each, `[DeadIron.Keys]` (only what differs from the defaults) |
| `Source/DeadIron/Game/DISaveGames.*` | `UDISaveGames`: numbered saved games (Game 1, Game 2...) in `Saved/SaveGames/DeadIron_<n>.sav` |
| `Source/DeadIron/Sim/Front/FrontRules.*`, `SimTest/Front/` | The plain rules: day lengths, the start date as the weather's hours, the weather presets, game numbers, key clashes |
| `Tools/menu_test.ps1` | The PC check, two runs (below) |

## The menu tree (Torque Shed UE's, with Dead Iron's online)

- **Title** (over the estate): Start Solo, Host Game, Join Game, Make a Map, Settings, Help, Exit, and the build's version.
  - **Start Solo**: Map (only the finished, baked maps: the Saddell estate for now. The yard and the proving ground are test maps, never offered),
    New Game, Load Game, Delete Game (asks first), Back.
  - **Host Game**: Map, New Game, Load Game, Open my router (UPnP), Back. Friends join by address, friend
    code (with EOS) or from the network's list.
  - **Join Game**: IP address, Join, Friend code, Join with the code (with EOS), the games on this network, Back.
  - **Make a Map** (Docs/MapBaker.md): Name, Place, Pick on a map (OpenStreetMap's Britain beside the panel: Size,
    Distances, Zoom, Pick the middle of the view, Use this place, Back; UI/SDIMapPicker), Size, Distances, Seed, Bake (its progress while it runs, Stop
    baking), My maps (each: Play it solo, Export, Open the maps folder, Delete), Import a map (the .dimap files in
    Documents\Dead Iron maps), Help. Maps you made are in Start Solo's and Host Game's Map choice; friends who
    join fetch a hosted one from the host (Docs/MapBaker.md "Hosting").
- **Esc** in a game: Continue, Save game (host or solo), Settings, Help, how friends join / who's here and
  the date, time and weather, Return to title (saves first), Exit game (saves first).
- **Settings**: Graphics, Sound, Gameplay, Controller, Profile, Debug, Help.
- **Continue** (on the title once there is a saved game): the newest one, solo, on its own map.

**Everything the person plays is reached from these menus**, never from a command-line switch or the
console (the person's rule, 28 Nov 2026). The `-DI...` switches are for the automated checks only; a
feature a player should reach gets a menu row (the map on Start Solo / Host Game, the truck's starting
state in Gameplay, the controller's buttons in Key bindings).

Every page is rows: Up / Down or the mouse picks, Left / Right or the row's arrows change, Enter chooses, Esc
goes back (a pad's D-pad, A and B too). A change is saved and put on the game at once. **Help is never the
menu's**: its key (F1 unless rebound) opens the help at `menus` or `settings`, and every page has a Help row
where Torque Shed's layout has room for one.

## The look (8 Dec 2026)

The quality audit found the menus "developer-grade": Unreal's default font on a plain dark box. The person said
yes to bringing them up to a shipped game's, in keeping with the 1970s workshop. The pages are now drawn by
**CommonUI and UMG widgets made in code** (`Source/DeadIron/UI/Front/DIMenuWidgets.*`); `SDIFrontMenu` keeps
everything else as before: the rows (`BuildRows`), the keys and the pad, the focus, the sounds' moments and
the hands-off check (`-DITitleTest`). `UDIMenuView` reads the menu's rows every frame and remakes its row
widgets only when the page's shape changes (as `MakeWidgets` did).

| Piece | Look |
|---|---|
| The panel | An olive painted steel plate (a CC0 scan with its chips and rust runs), tiled at its own size, a dark rolled edge, a screw head in each corner |
| Title | **Stardos Stencil**, off-white paint; the build stamped under it; a yellow painted rule |
| Rows | Each label on **embossed label tape** (Dymo): black, **red when picked**, grey when it can't be used; **Barlow Condensed**, spaced capitals |
| Values | Painted Barlow Condensed on the plate, `<` and `>` beside a choice; a toggle is a **panel lamp** lit amber; sliders a thin groove with a painted thumb; key bindings are **key caps**; typed boxes a strip of manila card |
| Headings | Yellow stencil-paint capitals |
| Hint | Typed (**Courier Prime**) on a **manila card** under the plate, a fixed size, tipped a little |
| Keys | Along the bottom in the controls used last: the keyboard's, or an Xbox or PlayStation pad's buttons |
| Moving | Rows fade in one after another on a new page (only fading); hover changes colours only |
| Sounds | A switch detent on moving, a toggle snapping on choosing, a value stepped, a tool drawer shutting on going back |

`UI/Front/DIStyle` holds the faces (runtime fonts made from `Data/UI/Fonts`, as the engine makes its own
Roboto), the surfaces (`Data/UI/Textures`), the palette and the sounds (`Data/UI/Sounds`). The HUD, the
prompts above the hot bar, the hot bar, the dash panel, the hands' read-outs, the loading splash, F1 help,
the reports page and Make a Map's picker use the same faces. The in-world papers (manuals, the board, the
charts) keep their own print.

CommonUI's own input routing (its viewport client and input data) is not used: the menu keeps its own keys,
pad and mouse handling, which already follow the device in use. Its buttons, styles and user widgets are.

## Settings

- **Graphics** (Torque Shed's whole tab): window mode (borderless by default), resolution, monitor, VSync, frame rate limit, HDR,
  brightness, field of view, the frame rate counter; upscaler (DLSS by default with NVIDIA's plugin on an RTX card, TSR everywhere else), render
  resolution, **Hold 60 fps** (dynamic resolution, 14 ms budget, for headroom under 16.6 ms, never below half the screen), anti-aliasing,
  sharpening, DLSS ray reconstruction (on by default with DLSS), frame generation and Reflex (with the plugin, both off by default); the quality preset (Low to Cinematic, and
  Performance: High without Lumen) and each scalability group on its own, texture filtering, draw distance (50 to 150%: r.ViewDistanceScale, di.FoliageCull for the ground plants and di.TreeNearScale for the trees' full models, all live),
  volumetric fog and clouds, ambient occlusion, character shadows; bloom, motion blur, depth of field, lens
  flares, chromatic aberration, film grain, vignette.
  **Defaults hold 60 fps on the PC**: Epic, TSR at Quality (67%), Hold 60 on. Automated runs keep the
  project's own settings unless given `-DISettings`, so frame-rate runs compare like with like.
- **Sound**: Master (the audio device's volume), Engines, Sound effects, World. Each loaded sound is put in one
  of three sound classes made in code by where it comes from (`/Game/Vehicles` and the engine layers: engines;
  `/Game/Weather` and the sky's thunder: world; everything else: effects), so no other area's code changes.
- **Gameplay** (the host's in co-op; joined players see them greyed): **Start date** (day, month, year,
  Reset to Dead Iron's 7 September 2026), **Start time** (a slider, quarter hours), **Day/night cycle**,
  **Day length** (10 minutes to a real day; the default is a real 24 hours, `DefaultDayMinutes`; Dead Iron's is 30; a settings file older than format 3 still on 30 takes the new default), **Weather**: Dead Iron's own dealing
  (changeable, settled, wet) or a sky held (dry, showers, steady rain, heavy rain, thunderstorm, fog). On the
  title they are the next new game's; in a game the host's change the weather at once (`ADIWeather::SetDateTime`,
  `SetTimeScale`, `SetWeatherNow` for a year, `SetDifficulty`), and it replicates to everyone as before.
  (The truck's condition is no longer a setting: it is picked when she is ordered, Docs/Shop.md "The
  Vehicles chapter".)
- **Controller**: mouse and stick sensitivity, invert look, steering dead zone and response, **Key bindings**
  (every action, two keys and its controller button each, clashes shown; Reset to defaults), **Controller
  check** (the pad's sticks, triggers and buttons live).
- **Profile**: name (shown over you in co-op) and colour (the overalls; sent as `?DIColour=` and given by the
  host's game mode, or the host's next free one).
- **Debug** (for testing, the person's ask 2026-11-30): **Max my money** (the purse to £1,000,000, a ledger
  line "Debug: max my money") and **Max my rep** (reputation to the last tier's: every tier open), through
  `UDIContractSubsystem::HostMaxPurse/HostMaxReputation` (`Book::MaxPurse/MaxReputation`). Host or solo only;
  disabled at the title and for guests. Buttons only, never a switch.

## Key bindings

`FDIKeys` lists every key the game reads for play. The on-foot and driving controls (Enhanced Input made in
code) map with `FDIKeys::MapInto` and remap when `FDIKeys::OnChanged` fires; the hands' tools (kit, fix,
workshop, recovery) read with `DI_PRESSED(Action)` / `DI_DOWN(Action)`. A new key in any area: add a row to
`EDIKey` and the table in `DIKeys.cpp` and read it through `FDIKeys` (and list it in a help topic's `keys:`).
Esc on the keyboard is fixed (always the menu).

**The controller** (the person, 28 Nov 2026: "use the controller mappings as used in Dead Iron original"):
each action has a pad button too, the defaults Dead Iron's (`App.ts` `PAD_SEAT` and its LB combos, the
README's "Xbox controller"): on foot A works and opens (the one pair allowed to share), X jumps, Y gets in,
B puts away, right stick click crouches, RB / LB tap the next / last thing on the hot bar, D-pad up help,
Menu the menu; driving RT / LT the pedals, B handbrake, RB / LB tap gears, D-pad up range, left 4WD, right
diff lock, View the camera, Y out, Menu help, and LB held + B master, + A starter (hold), + Y stop, + D-pad
up / down hand throttle, + Menu the menu. **LB is Dead Iron's modifier**: held, the other buttons are a
second set and a combo never also does its plain button's job; LB alone counts as a tap (0.35 s, nothing
pressed meanwhile). Help and Menu are both places' and have one button for each (`FDIKeys::PadSlots`).
Read with `FDIKeys::PadDown` / `PadJust` / `PadValue(PC, Action, bDriving)`, which keep those rules;
`PadAxisKey` gives a trigger's analog key for Enhanced Input. The sticks are not bindings. Saved after the
two keys in the same `[DeadIron.Keys]` line (`J,,Gamepad_FaceButton_Left,` and `LB+` for a combo); a
line from before keeps the pad's defaults. On the page: choose the controller box, then press the button
(hold LB first for a combo; LB let go alone binds LB); Esc or Delete on the keyboard, or ten seconds,
stop it. The controller's behaviour (sticks, triggers, prompts) is the controller thread's, on this layer.

## Saved games

New Game numbers the game (one past the highest) and saves it once the map and its weather are up; it
saves by itself every five minutes of play, on Esc > Save game, on Return to title and on Exit. Only the
host (or a solo player) saves. A save holds the map, when, how long played, the build, the weather's whole
state (clock, spells dealt, ground wetness, burns, clock speed) and one section per registered system:

```cpp
UDISaveGames::RegisterSection(TEXT("trucks"),
	[](UWorld* World, TArray<uint8>& Out) { /* write */ },
	[](UWorld* World, const TArray<uint8>& In) { /* read back, host only, once the map is up */ });
```

**The trucks** (section `trucks`, Vehicle/DITruckSaves, 0.13.0: "continuing an existing game deletes my
trucks"): every truck the players own (`ADITruck::OwnedTag`: ordered at the shed, or the start's) by its actor
name, kind, variant, where it stands, how it was found and its age; its sim's lasting state (switches, fuel,
oil, water, batteries, tyres, rusted brakes, parts in its slots with their wear and faults); its teardown
(parts off, bolts out or slack, panels open, cab up); every part's finish (rust, grime, blast, paint, filler,
dents, plates); its fixing's caps, plugs, taps, bleed screw and stop lever; what it's hitched to. The text
format is Sim/Front/TruckSave (SimTest/TruckSave checks every field comes back). The trucks section loads
first, since vehicle upgrades, leaks, diagnosis and severity key theirs by truck name. A truck comes back
stopped, its batteries in and no booster on (the kit isn't saved). Owned trucks the level stood that the
save hasn't got (the start Ranger) are taken away. Jobs' and wrecks' trucks aren't saved: their own systems
stand them again.

Other areas add their own sections (grep `RegisterSection`); what has none comes back as in a new game.

## Command line and checks

**The menu never moves on hover**: hovering only changes colours. The panel and its hint box have fixed sizes
(`PanelWidth`, the hint 64 px high), so a longer or wrapped hint can't grow it. Keep new widgets to the same rule.


- `-DITitleTest=<steps>`: the menus' hands-off check (steps in `UI/DIMenus.h`). It starts at the title even
  though it is a `-DI` switch, never writes the player's settings, keys or games (its games are `DITest_<n>`),
  and leaves the window alone.
- `Tools/menu_test.ps1 -Editor ...UnrealEditor.exe`: run 1 goes through every Settings page (each row
  stepped on and back), rebinds a key, sets the Gameplay page, opens and shuts help, starts a new game on the
  estate, checks the weather took the date, time, day length and fog, changes the weather from Esc and saves;
  `still` hovers every row of the title, Settings, Graphics and Key bindings and fails if the panel changes size;
  run 2 loads it, checks the weather came back, returns to the title and deletes it. Ends "MENU TEST: PASS".
- SimTest `front_test` (CI): the plain rules.

## The pointer over menus and panels

Whatever `ADIPlayerController::PutUp` puts up (menus, help, and panels such as the parts book, noticeboard and
manuals) gets the mouse through `GiveMenuTheMouse`: the pointer shown, any mouse capture let go at once, and the
character's walking and looking held. `PlayerTick` checks this every frame while something is up and gives the
mouse back if it was lost (a panel opened by the left mouse used to leave the press's capture with the game: no
pointer, and the mouse still turning the view behind, 0.19.0). `ADICharacter::Look` and `ADITruck::OnLook` also
ignore the mouse while a menu is up, whatever Unreal's ignore-look count says.
