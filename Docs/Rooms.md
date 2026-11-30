# The blast room and the paint room

Owner: the "Build blasting and paint rooms" thread. Folders: `Source/DeadIron/Sim/Rooms/` (plain C++,
tested in `SimTest/Rooms`), `Source/DeadIron/Rooms/` (Unreal), `Tools/rooms/`, `Data/Rooms/`,
`.github/workflows/rooms.yml`, `Tools/rooms_test.ps1`. Player side: help topic `blast-and-paint-rooms`.

The person asked (2026-11-28) for two rooms joined to the shed: one to hang parts off the trucks (on a
wire, as in torque-shed-ue, or on wall hooks) and sandblast them back to bare metal with a strong, tight
jet of grit; the other laid out the same way for primer and paint. Spraying is a mini game.

## Where they are

Behind the shed's back wall (the Yard barn, which the estate's shed is again), west of the middle, in the
shed's frame (Unreal cm, the barn's middle at x 0, y 1300, its floor at z 5): the **blast room** x -1190 ..
-690 and the **paint room** x -450 .. 50, both y 1900 .. 2400, 3.2 m to the roof. Each opens into the
shed through a doorway in the back wall, 150 x 245 cm, at x -1045 and x -200, clear of the bench, the
frame's columns and the tool chest (agreed with the shed thread); a clear way is kept to each door
(the layout check fails anything in it). The drill press moved to x -905 for the blast room's.

`Tools/rooms/make_rooms.py` makes everything from those numbers:

| Output | What |
|---|---|
| `Data/Shed/Models/room_blast_fittings.glb`, `room_paint_fittings.glb` | The wire across each room on its eye plates and turnbuckle, eight S-hooks on it 50 cm apart, a timber rail of seven hooks on the back wall, steel door frames and sill, the sign over each door; the blast room's floor grating and dust extractor grille, the paint room's ceiling strip lights |
| `Data/Shed/Models/blast_pot.glb`, `paint_extractor.glb` | The blast pot by the blast room's door with its hose on the wall; the paint room's filter wall and fan housing |
| `Tools/map/make_sites.py` `yard()` | On the estate the rooms' side and back walls are obstacle circles for the trucks (`obstacles_sites.json`) and their floors are kept clear of plants, like the barn's walls |
| `Data/Rooms/layout_rooms.json` | What `Tools/shed/make_layout.py` adds to each shed: the rooms' walls, floor and roof as shell blocks (skinned like the barn: box-profile sheeting outside the blast room, a light `booth_wall` in the paint room), the barn's back wall in five pieces round the doors (on the Yard map its level builder's one block is taken out), the fittings, a marker in each room, two lights in each, the clear ways |
| `Data/Rooms/rooms.json` | Each room as the game reads it: its inside, its doorway and its hooks, in its marker's frame |

`make_rooms.py --check` (the **Rooms** workflow) fails if any of that isn't what it makes, if a model has
two faces in one plane facing the same way, or if two shell blocks share a face plane where they overlap.
The shed's own check (`make_layout.py --check`) then checks them in the layout like any prop.

On the PC nothing new runs for the rooms themselves: `Tools/shed/ue_shed.py` builds the shell blocks and
places the fittings, markers and lights on both maps. `Tools/rooms/ue_rooms.py` builds the jets'
materials (below).

## Hanging parts

A loose part (`ADILoosePart`) carried into a room hangs on a free hook you look at (**Left mouse**). How
it hangs comes from its mesh's bounds (`Sim/Rooms PoseOf`): its thinnest side faces the way the hook does
(towards the door), its own up stays up unless that's its thin side (a bonnet lying flat hangs by its
long edge), and the middle of its top goes on the hook. On a wall hook it's held off the wall. The
**mouse wheel** at a hung part turns it an eighth at a time about the vertical (any tool in hand), so
its back and edges can be sprayed; **Left mouse** with empty hands takes it down.

Rules (`Sim/Rooms Hangers`, checked by the host): one part a hook; a hook on the wire takes 45 kg and the
wire 160 kg in all; a wall hook 30 kg; parts on neighbouring hooks are kept 4 cm apart (by their width
along the row); nothing so long it would sit on the floor. The wire sags a centimetre or so, more under
load (drawn taut in the model; `Hangers::Sag` for a later drawn wire).

What's on which hook is each loose part's own replicated state (`HangRoom`, `HangHook`, `HangTurn`), so
every machine knows and draws it; the host hangs and turns them (`UDIRoomsSubsystem::HostHang`,
`HostTurn`) on the hands' asking (`UDIWorkshopHands::ServerHang`, `ServerTurnHung`).

## The jets

`Sim/Rooms/Jet` throws what you see coming out of the gun (the coverage itself is the workshop's
`Coverage`, Docs/Workshop.md):

- **Grit**: 1400 streaks a second in a tight cone (about 4 degrees), fast; where they meet the surface
  they ricochet off weakly and 16 % turn into dust puffs that spread off the surface, slow, sink, settle
  on the floor and fade over two or three seconds. Capped at 1100 streaks and 320 puffs.
- **Paint**: a wider fan of fine droplets that stick where they land, 7 % of them coming back as a mist
  in the paint's colour that drifts off.

`ADIJetFx` draws one jet with two instanced meshes (streaks: stretched cubes along their flight; puffs:
spheres), two draw calls, a fixed pool. Every machine draws every firing player's jet from the
replicated firing and the jet's colour (`UDIWorkshopHands::JetColour`) and that player's aim (the
owner's own, the others' base aim rotation), meeting the job's own hit point on the sprayer's machine or
a line trace elsewhere. Materials `/Game/Rooms/M_JetStreak` and `M_JetPuff` (`Tools/rooms/ue_rooms.py`):
translucent, lit through the volume by the rooms' lights, colour and opacity per instance, the puffs
depth-faded where they meet a surface. Without them the jets aren't drawn (a warning says so).

## The air

Each room's air (`Sim/Rooms Air`) is stepped on every machine from who's firing in it: in the blast room
the dust builds about 0.03 a second while one blaster goes and settles slowly after (half a minute of
blasting fills the room; it clears in about a minute); in the paint room the fan keeps overspray to about
an eighth. `ADIRoomHaze` draws it as six big soft puffs filling the room (one instanced mesh, hidden when
clear). The host's air is the one a coat is judged in.

## Jobs in the rooms

When a coat or a blast is sent (`UDIWorkshopHands::ServerApplyJob`), the host asks the rooms
(`UDIRoomsSubsystem::HostAdjustJob`, `Sim/Rooms Check` and `Adjust`) before the workshop's own rules:

- blasting in the paint room is refused (the hands say so before you start, too);
- a blast in the blast room, or primer, paint or a coat in the paint room, is a **booth's** job
  (`Job.bBooth`: Torque Shed's +0.12 to the finish);
- a coat sprayed where the dust is over 0.15 loses up to 0.18 of its score ("grit settled in the wet
  paint") and gets no booth;
- anywhere else, as before.

## The mini game's gauge

While a priming or painting job is live (not blasting: the blaster has no mini game since 0.5.2), `UDIRoomsSubsystem::DrawGauge` draws, over the prompts: the tool's distance bar
(too close, the sweet spot, too far, from the tool's own `Coverage::Tool` numbers) with a mark where the
nozzle is now; how much is covered with the 90 % line; the finish it's coming out at (A to D from the
job's quality); and a warning when the dust is thick.

## 60 fps

Two draw calls a jet and one a room's haze; the pools are fixed, the particles are stepped in plain C++
(no allocation per particle once warm). The hands-off check measures the frame rate while blasting.

## Tests

- `SimTest/Rooms` (51 checks): the rooms as written (hooks inside, doors, a long door hangs clear of the
  floor); hanging rules (a taken hook, too close, too heavy, the wire's load, picking a hook by looking);
  how parts hang; the air filling and clearing; the rooms' rules for jobs, and that a booth coat comes
  out better; the jets (grit meets the panel and comes off as dust, never through it, caps held, it all
  settles, paint sticks with a little mist, it fades at its reach, the same seed throws the same jet).
- `Tools/rooms_test.ps1` on the PC (`-DIRoomsTest`, `Rooms/DIRoomsTest.h`): on the Yard (an editor test map;
  the same shed as the estate's), orders a Ranger at the noticeboard (no truck stands in a lonely shed),
  takes a rusty panel off her, hangs it on the blast room's wire, blasts it all over to bare metal at the sweet
  spot turning it on its hook (the workshop's real spray job), checks the jet was drawn, the dust rose
  and the frame rate held, moves it to the paint room, is refused grit there, primes and paints it,
  each a booth's job. Ends `ROOMS TEST: PASS` / `FAILED`; screenshots `rooms_blast.png`,
  `rooms_prime.png`, `rooms_paint.png` in `Saved/Screenshots`.
- The help's pictures `room-blast` and `room-paint` carry a light check (`Tools/help/help_shots.ps1`):
  the rooms mustn't be dark or blown out.
