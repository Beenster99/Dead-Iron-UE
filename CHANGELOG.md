# Changelog

Every playable build of Dead Iron UE, newest first. Versions are `0.MINOR.PATCH` until the game is
finished enough to call 1.0 (how they're picked: [Docs/Releases.md](Docs/Releases.md)). Each build
also has a build number, counted up by every package on the PC, so two packages of the same version
can still be told apart. The player's side of this list is the F1 help's "What's new".

## 0.24.0 (build 48, 31 December 2026)

New since 0.23.0 (build 47): the Lochaber Scout is a short two-door hardtop and the Kintail Wayfarer a long station wagon with a raised safari roof, alpine windows and one wide rear window (#724). Checks: the 4K drive check changes up out of first gear, so it covers more of the estate (#764); the controller check uses the shipped look settings (#168). Known: short checks only (3 starts passed; sound, co-op, props, bikes and 4K play not run); 13 hitches over 50 ms in the load check; the freeze of 0.7 to 1.4 s just after a truck appears for a job is still there.

## 0.23.0 (build 47, 26 December 2026)

New since 0.22.0 (build 45): Codex's graphics and performance work: smoother riding and driving at 4K Epic (ground cover, tree collision, ruts, wet tracks and part shapes no longer built in one frame, more texture memory on big cards, idle mirrors not drawn), steadier night skies and stars, short single lightning flashes, finer rust, paint chips and bolts on every truck, a softer torch and headlamp spill, night rain and mist toned down, and "Always dry" clearing the snow; the shed's own colours, fog, glare and moonlit night shadows (#774). A new setup starts with brightness 0.9, sharpness 0.75, bloom 0.5, draw distance 200%, and motion blur, head motion, camera shake and "Hold 60" off; saved settings are kept. Build 46 was the same version with a graphics card hang while the estate loads; build 47 fixes it (#778). Known: 4K Epic 1% lows under 40 fps outdoors (drive 37, rain 34, night 33; averages 50, 45, 49); a freeze of 0.7 to 1.4 s just after a truck appears for a job; a 0.28 s hitch in the shed; 11 hitches over 50 ms in the load check; one unexplained freeze at launch in a trial package, not seen in build 47's 16 starts.

## 0.22.0 (build 45, 21 December 2026)

New since 0.21.0 (build 44): the motorbikes grow up: air pitch control and tricks, the rider's view with a speedo and HUD, respawn on the bike and ragdoll falls, the recce job sheet with beacons on the map, point-to-point races, bikes that get muddy and a starter (#766); four bought bikes in the lean-to: Ducati Multistrada V4, KTM 1390 Super Adventure, Kawasaki KLR 650 and KLE 500, the Kawasakis' rear shocks moving (#769, #770); forest blocks laid out from the tracks and burns, with rides along the contour or fall line (#763); the paper map prints in the background, so no startup freeze (#765); tyre treads point forward on top on every truck (#768); the parts book and telephone glow no longer blow out white (#767); cloud fill, fog and sky light from one light budget (#771). Known: 4K Epic 1% lows under 40 fps outdoors (drive 35, rain 28, night 27; averages 45, 42, 42), 18 hitches over 50 ms in the load check.

## 0.21.0 (build 44, 19 December 2026)

New since 0.20.2 (build 43): every Fab ground plant on, with gorse, broom, juniper and bramble grown in PVE and true clover and cotton grass colours (#751); field gateways every 220 m of dry-stone wall (#756); story scenes and landmarks with Fab surfaces and objects (#755); scanned dead logs (#757); the map's roads, tracks, trails, walls and bike jumps as sharp top layers with a key (#758); bike fixes from the 0.20.2 ride: getting on with a controller, puddles, the view kept (#749); parts can be put down on rough ground in the field (#752); the Gunner's and Drover's yellow and green trim no longer show the checker (#727); the engine sound builder replaces its assets again (#747); the 4K play check drives the estate track (#748); no freeze when a truck appears (dented looks and part shapes made off the main thread), lighter ground shadows, and at Epic a softer sun shadow and ground detail that fades with distance (#750); puddles that gather in ruts after a long rain, run downhill and soak away (#753); the hand winch, strap and hook go round any tree, stump, boulder or fence post, the lifting bag works under an upright truck, bogs let trucks make slow progress, and the Colossus reaches 40 mph (#754). Known: the estate's first seconds froze for up to 4 s while the paper map printed (sound check failed, a friend's join was slow); 4K Epic 1% lows under 40 fps outdoors (drive 36, rain 30, night 31; averages 46, 41, 43).

## 0.20.2 (build 43, 19 December 2026)

New since 0.20.1 (build 42): the 2-second freeze every 5 s is gone (weather map repaint, #731), along with a lightning hitch (#740) and a rut redraw hitch in rain (#744); off-road motorbike riding, no beaching in deep bog (#729, #741); wildlife seen at a distance (#730); one picture lighting: night floor, darker night exposure, softer bloom and flare, no snow sparkle, night eye outside lamps (#733, #745), light from the drawn cloud (#739); high cloud sheet, cloud bases and rain shaft light (#740); scanned trees round the shed (#734); each Fab plant its own material (#743); tyre prints only under the tyre (#735); a rev-matching blip on downshifts (#736); estate story scenes and landmarks (#728); no waiting splash, the game just loads (#732); the Season setting replaced by the start date (#738); a release gate that plays the package at 4K Epic: shed, drive, rain and night (#737, #742). Known: outdoor frame rate at 4K Epic below 40 fps 1% low; single jolts when trucks appear; the bike fell in the bog in the check; the Gunner's shop scuttle checker.

## 0.20.1 (build 42, 18 December 2026)

Same as 0.20.0 with the Corvano MX's meshes in: 0.20.0 shipped the bike invisible because its import wasn't on the build list (#725). Known: the Gunner's shop scuttle shows the checker on one slot; co-op crouch and 12 load hitches over 50 ms as in 0.20.0.

## 0.20.0 (build 41, 18 December 2026)

New since 0.19.0 (build 40): the Corvano MX motorbike and bike trails, sheep trails, burn crossings and jumps (#715, #718); the Morvern Gunner's own body, forward-control cab, GS exterior and its own faults (#711, #701, #704, #722, #699); lighting with path-traced references, one exposure model, Lumen tiers and frame generation (#707); real weather records and live weather, one source for cloud and rain (#709); the estate environment: ground types for the whole map painted with the new Megascans surfaces, no tiling grid (#706, #716, #720), forest replanting with block ages, rides and windblow (#710, #714), rocks, scree and dead wood following the felling map (#708, #713, #717, #719, #721), ground plants with bilberry, lingonberry, nettle and wood anemone (#712), larch shoots and a bare winter larch (#687); a hand winch (#695), a lifting bag for rolled trucks (#698), a hand compass on K (#694); ratchet straps lash to the floor or roof bars (#689); the winch hook rest is a big orange ring (#690); deeper ruts in soft ground (#692) and arch mud round the tyre (#691); the parts book order slip down the right (#697), the pointer stays over panels (#702), less buying and a listening rod that plays what it hears (#696); every workshop manual redone (#700); jacks lift a parked truck (#703); the loading splash draws again (#688); the props check skips the Water plugin's helpers (#687); dark-patch diagnostics (#705).

## 0.19.0 (build 40, 16 December 2026)

New since 0.18.0 (build 39): the Morvern Gunner becomes a petrol V8 with carburettor, distributor and plugs (#613); walls, fences and ruins on every map, rocks and soft ground edges on baked maps (#662); worn roads with sharp tread, crossing prints and ten vehicles' passes (#680, #684); bogs leave arches, flaps and treads very muddy, mud lumps stay in treads (#678, #666); anti-roll bars on the big trucks and the Gunner (#677); Surveyor III A-frame gantry (#672), air brake and bent prop shaft sounds (#683), wreck stories (#685); engine sound centred in the cab, fuller Kintail revs, quieter chassis knocks (#668, #673); let-down tyres fold and bow out, with foot pump and hiss sounds (#667, #676, #679); a powerful pressure washer (#670); Mr Hughes's scrap skip in the yard (#663); the loading screen holds until the menu is smooth (#665); co-op players always have a body, the friend's feet find the floor (#664, #660); oil wets rust dark; Drover and Surveyor driver's windows wound up (#661); Kintail tail window and satin factory paint (#675); jump onto beds from behind and onto high bed edges (#674, #681); wider torch beam (#682); ratchet strap drawn over strapped loads (#671); map and CB buttons look pressable (#669); hoist test fix (#647).

## 0.18.0 (build 39, 16 December 2026)

New since 0.17.0 (build 38): engine sounds that follow the driver with a Real/Simulated switch in Settings (#649, #629, #658); Despatch calls to the cab, a CB in every truck, co-op Despatch (#657); loading screen that waits for shaders (#655); rivers in their banks, thinning grass, worn map roads (#644, #645); mud lumps, streaks and ground drag (#648, #633, #637); rain out of cabs (#631, #632); Surveyor III only Surveyor (#643), Wetherby crane truck (#640), Carrier lashing points (#636), Wayfarer and Scout fixes (#642, #628, #650), softer big-truck springs (#646), speedometer (#641); blasting/paint on dents (#626), door creaks and slams (#654), foot pump deflates (#656), engine crane orders (#651), parts book per truck (#653); diesel job pay, breakage and floating (#588); map grid and ruler (#623); fixes #624, #625, #627, #630, #634, #635, #638, #639.

## 0.17.0 (build 38, 15 December 2026)

Water plugin sea, lochs and rivers and the new terrain (#558), engine plan (#612), welding (#617), rain and cab fixes (#619), night lighting (#620), shed speed (#618, #621), Thane removed (#622).

## 0.16.0 (build 37, 14 December 2026)

Niagara workshop effects (#556), Surveyor III air brakes and drivetrain faults (#611, #597), the Morvern Gunner (#610).

## 0.15.0 to 0.15.3 (builds 33-36, 10-12 December 2026)

All sounds from ElevenLabs (#600), car transporter and towbars (#595); 0.15.1 silent idle fix and every-sound check (#601); 0.15.2 winch launches and overheating (#603), misfire smoke (#604); 0.15.3 every truck's engine from recordings (#606, #607), wreck rust holes (#608).

## 0.14.0 (build 32, 10 December 2026)

New since 0.13.0 (build 31): the game loop, new vehicles and discovery (parts book, manuals, fault board), and fixes from the build 31 playtest.

## 0.13.0 (build 31, 9 December 2026)

New since 0.12.0 (build 30):
- Trucks on Unreal's Chaos physics, now fast again: parked and far trucks rest asleep, and the trailer spawn crashes are fixed.
- Loose things, ropes and cables as Chaos bodies; cargo, canvas and straps.
- Wear maps load without stalling; fixes from the build 30 test run.

## 0.12.0 (build 30, 8 December 2026)

New since 0.11.0 (build 29):
- The Blender-rebuilt (V2) trucks are the only trucks: every truck and the box trailer.
- Cab interiors restyled; cab light with its switch, wipers as parts, rain on the windscreen.
- Rain and snow: rain stops under roofs, snow lies outside the shed, slush and ice.
- Engine access changes, recorded tool sounds with room reverb, and the AI despatcher on the CB.
- The Carrick Surveyor III pilot (V3) with its own engine sound.
- Fixes from the build 26-29 test runs.
- The camera has a body: the eyes bob as you walk and dip as you land, your head is thrown about in the cab
  under braking, in bends and over bumps, the engine and the road shake the cab, and the view widens at speed.
  Settings > Graphics > Head motion and Camera shake turn them down. Wide screens see more at the sides.

## 0.11.0 (builds 18-29, 2-7 December 2026)

New since 0.10.0:
- Fallen trees lie across some rumoured wrecks (most often in the woods): the wreck won't move until you winch
  the tree off it.
- Rumoured wrecks on the CB: the call gives a bearing in degrees and a distance (from your cab if you take
  it out on the road). Wrecks are harder to find: in an old shed (walk in to find it; it comes out the front
  only), in the trees, half buried, in pieces with parts lying round or gone, burnt out, or flooded. Survey
  one with the clipboard (left click a part): each part graded from Do nothing to Full restoration with its
  worth, and the whole wreck's range narrowing as you go, then whether to take it whole or strip it.
- Shed and yard (the 3 Dec playtest list): a new workbench with three drawers that things can be put down on;
  a wall clock in place of the stove and kettle (left click: on an hour, E: on a day); eight fluorescent
  tubes spread under the roof that glow on the light switch; real yard floodlights on their own switch; a
  gutter on the roof edge, a downpipe and a new water butt round the corner; the timber stack outside;
  planks lie on the shed floor and stack; the hardstanding half as deep; the wall sockets all on top of the
  blockwork; the fault-finding board white; the hose, the tyre rack and the job card clipboard removed.
- The Lochaber Scout rebuilt in Blender (the vehicle rebuild's pilot), its roof back at its old height
  and the player a little smaller to fit; today's Scout stays the one ordered. `Side by side.bat` parks
  today's and the rebuilt one in pairs in every condition; `Rebuilt trucks.bat` orders the rebuilt one.
- Dents crumple with a sharp crease that cracks the paint open and rusts.
- The ground has no holes and a real ground's colours, on the estate and every baked map.
- Hoist: the arrow keys move it, the mouse wheel works the hook.
- Leak puddles have their own wet look (diesel's rainbow sheen), never the grey checker.
- Tooltips say which part comes off or goes on first.
- Mud builds up slowly, so how muddy a truck is shows how long it has been in the mud; a fine spray, not big
  globs, up its back and sides; rut puddles no longer wash it off; none inside the cab, a little in the engine bay.
- Things put on a shelf lie square to the rack, clear of its uprights.
- An undone sump plug opens the sump; the wrench and screwdriver go to the ring pointed at; the ram and
  jack see a bent track rod behind the grille; a field press in a trailer can be worked; a carried
  piece no longer bumps things; a call back's narrower wedge and pay show at once.
- Fixes from 0.10.0's checks across the haul, washer, bay, blaster, weld, water, stand, worklight,
  diesel, drain, fix, plug, recce, recovery, upgrades and light tests; tests stop soon after a failure,
  and a quick test run on each build with the full suite every 3 days.

## 0.10.0 (2 December 2026)

Build 17, from main 5e9312c7 plus #392's compile fixes. Exe:
`G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.10.0\Windows\DeadIronUE-0.10.0.exe`, 4.92 GB. Gate: props, start,
hoist, sound, pit, pad, co-op, push, smooth and load passed; shop, bay, torque and wash failed. Suite:
32 passed, 23 failed; fixes for them on main for 0.11.0.

New since 0.9.0:
- The shed is a metre taller, with its hanging dome lamps back; taller trucks go on the hoist whole.
- Mud sits where it should: round the arches, behind the wheels, patchy on the sills, with runs and
  spatter, not a band.
- The pressure washer takes mud off where the jet hits, not her wheels all at once.
- Open fillers look hollow; the dipstick lifts straight out, goes back in, shows wet oil and has one head.
- Blast and paint: fine dust, the whole part painted, dust on the ground; colour keys off Z. The look
  pass: a fine misty stream, pitted rust, flaking old paint and bright peened steel coming up.
- Make a Map shows real progress bars while it bakes; the baked ground holds its frame rate.
- Old copies of our new parts are gone from the trucks' meshes.
- Fixes from 0.9.0's checks: the hoist remote's left click, the torque wrench on a bolt, the hammer on a
  dent at a panel's edge, misted glass only on windows, and a steadier chase camera.

## 0.9.0 (1 December 2026)

Build 16, from main a5562e4 plus one test compile fix (#365). Exe built 21:00 UK:
`G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.9.0\Windows\DeadIronUE-0.9.0.exe`, 4.91 GB. Gate: props,
start, sound, pit, pad, co-op, push, smooth and load passed; hoist, shop, bay and torque failed. Suite
paused at 22:08 with 13 passed and 15 failed; fixes for all on main for 0.10.0.

New since 0.8.0:
- Blast, prime and paint a part anywhere in the shed: pick it up, hold it up and turn it. The blast
  and paint rooms are gone. Grit, rust and overspray pile up under the work, and the paint shows rust
  pits, scoured edges and misty first passes. Priming and painting finish by themselves at 80 %.
- Wheels come off once their nuts are out (left click with the wrench in hand).
- The pressure washer is easy to find, sprays on RT, washes where you look, with a lighter mist.
- Mud streaks show in the game.
- Prompts show only the tool in hand, and the thing looked at is named at the pointer.
- Manuals ring the fixing points and say what comes off first.
- The Carrier: a carried truck stays on the deck and its wheels roll; the battery locker no longer
  floats on any truck.
- The fuel tank's sediment trap stands beside the tank, so the fuel line's end can be reached.
- Open fillers show a hole going down; misted cab glass stays see-through.
- The fault-finding board's words fit their boxes; the shed roof lamps glow again.
- Fixes from 0.8.0's checks: dipstick rings drawn properly, the hoist takes a front bumper again.

## 0.8.0 (1 December 2026)

Build 15, from main 52a3080 plus three UE 5.8 compile fixes and a shader cache fix (all on main in
#343). Exe built 15:00 UK: `G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.8.0\Windows\DeadIronUE-0.8.0.exe`,
4.9 GB. Gate: start, sound, pit, pad, co-op, smooth, mud, load and push passed. Failed: props
(dipstick rings grey cubes, #347), hoist (front bumper, #346), bay (test, #344), shop shelf-place
(test, #345).

New since 0.7.1:
- The overhead hoist is a travelling bridge that moves on three axes; with several lifting eyes in
  reach, the hook takes the nearest one that can come out.
- The fault-finding board is bigger, sits behind bay 2, and shows a flow chart in the manuals' style.
- Workshop: a dipstick; bolts turn the right way; the oil can squirts; the sandblaster reaches further,
  shows bare metal and finishes a part by itself at 80 %; a battery locker and a live multimeter;
  filler caps are real separate parts; wheel nuts on every wheel, names over bolt rings and bolted
  mirrors.
- The wash bay's pressure washer is real; mud has more shape and flicks off the wheels in splatters,
  and wheels get wet all round.
- Push vehicles in the yard too, and a little on soft ground.
- Workshop manuals for every vehicle on a shelf in the shed; the fault-finding panel opens her manual
  at the fault's page.
- Open and shut doors from the driver's seat; the Wayfarer's tail door drops open; the fourth wall's
  roller doors work.
- Put anything portable in a truck or on her roof; pick up the under light; no free planks or ropes.
- The parts book is easy to click.
- The Carrier: a bumper winch hook, slatted ramps that move, and ramp buttons on her side.
- Lie down with Z; spray colours on , and .; no stray shadow at a truck's door.
- The Scout's and Wayfarer's raised roofs meet their cabs; the hardstanding runs across the whole
  shed front, flush with the yard; bay numbers read 1 to 4 from the door; the pit cover rests on the
  pit.
- Smoother driving at speed (wheels, chase camera); the day lasts a real 24 hours by default.
- Fixes: the shovel digs again; the jack in hand is in view.

## 0.7.1 (1 December 2026)

Build 14, from 7540c1e plus the crash fix (#309). Exe built 08:26 UK:
`G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.7.1\Windows\DeadIronUE-0.7.1.exe`, 4.76 GB.
Gate: crash gone; sound, pit, pad and co-op passed. Failed: props (pit cover floats), start (jack in
hand), hoist (rocker cover in the way), push (start Ranger far from the shed), shop (the test hosted an
uncooked map), bay (brake lamps). All fixed on main for 0.8.0. First shader cache recorded.

Fixes to 0.7.0:
- The game no longer crashes on the Estate after loading (a truck's faults were dealt from a spec
  that had gone; #309).
- Mud on the trucks has definition: a crisp, ragged edge that stands proud of the paint, flicks of mud
  thrown out round each wheel arch (splats with streaks, and fine specks), and it dries in patches. Wheels
  and tyres are wet (and muddy) all the way round, not in a band at the bottom.

## 0.7.0 (1 December 2026)

Build 13, from main 5b39394 plus four UE 5.8 compile fixes. Exe built 07:34 UK:
`G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.7.0\Windows\DeadIronUE-0.7.0.exe`, 4.76 GB.
Don't play it: it crashes on the Estate just after loading. Gate: sound passed; props (the pit cover
floats), start (jack in hand) and hoist (engine eye) failed; pit, pad, co-op and push failed from the
crash.


New to play since 0.6.0:
- Two new working trucks: the Thane drives on tracks, steered by two levers (with a wide-track
  upgrade), and the petrol Scout can be converted to diesel (engine swap, parts, a contract).
- Vehicle upgrades V4 to V6: gauges, heater, wireless and roof rack; towing kits, cranes and lifting,
  a rear winch, the Carrier's deck, the Sixty low trailer, ground, crew and workshop kits; tiers,
  prices, a build sheet and a scripted career.
- Workshop: oil changes and coolant flushes; oil and water leaks drip and pool; spark and glow plugs;
  welding plates over rust holes; dents shown as contour lines; bolts you can see; caps unscrew and
  cans pour; real models for the recovery kit and every delivery.
- Shed: four numbered bays, a delivery area outside, water deliveries, upgrades for the shed itself
  (fourth wall, lean-to, hoist, pit, rooms, wash bay, tools) and a tea stove; nothing just for show.
- Map baker: pick the place on a map of Britain, see the bake's progress, finds on made maps.
- Help: a "What's wrong with her?" page on F1. Hands grip tools properly; a shorter avatar; climb
  onto the bonnet in one press; stand up out of a truck on her side; D-pad down zooms out in the
  truck; a loading screen that waits for the world to be ready.
- Push a vehicle by hand: one person for a small one, two for a big one.
- Fault finding: a whiteboard in the shed with a job card and charts. Tests write their own answers,
  and a truck can have several faults at once. Running gear faults (charging and lamps, clutch and
  gearbox, axles, brakes, steering and suspension) come with 341 running gear parts modelled on every
  wheeled truck, plus fault sounds, drips, warning lamps and wear by age. Gear oil and brake fluid,
  level plugs and brake bleeding. Faults on special machines too (tracks, winches, cranes, trailers,
  fitted kit). Engine faults with seven test tools (oil pressure gauge, spark tester, timing
  light, feeler gauges, compression tester, listening rod, thermometer), and oil leaks you can trace
  to their source.
- Fixes: a new truck comes sound; taller cab roofs on the Wayfarer and Scout.

## 0.6.0 (30 November 2026)

Build 12, from main 423399b plus UE 5.8 compile fixes (landed in #260). Exe built 15:48 UK:
`G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.6.0\Windows\DeadIronUE-0.6.0.exe`, 4.59 GB.
Known issues: upgrade wheels drawn grey; the gate was stopped early while the person used the PC.
Co-op, pit and pad passed; props (49 grey shapes on trucks), start (water in the filter on a new
truck), sound (no verdict) and hoist (engine eye) failed; climb and shop didn't run.

New to play since 0.5.2:
- Vehicle upgrades V0 to V4: fitting points, wheels and running gear, engine, fuel, electrics and the
  wading kit, recovery gear, a cab kit; real hooks and steel lifting eyes.
- Tools and shed: a digital torque wrench replaces the spanner; axle stands; lie on the floor and roll
  about on a creeper; delivery shelves, a Shelving upgrade and a ringing telephone; work lights plug
  into wall sockets or the generator; the sandblaster stops when let go; wheel nuts; hoist chains meet
  bumpers and the engine eye.
- What you look at is named in the prompt box; every sound carries only so far.
- Spark plugs and glow plugs: the Scout is a petrol four again (choke on the stop knob) with four spark
  plugs; every diesel has a glow plug per cylinder. Each is a part you screw out, carry and put in, sold in
  the parts book; a fouled or burnt-out plug carries its fault, and a new one mends it.
- Oil changes and coolant flushes: oil and coolant age as she runs, and old oil wears her engine. Undo
  her sump plug or open her radiator's brass drain tap over a drain tub; tip the full tub into a waste
  drum, and the parts van takes the drum's waste when it calls. What isn't caught is spilt.
- Fixes: dash needles drawn properly; the pit; a new game has no free grit or primer; the upgrades
  page lists only what is on sale; in co-op, parts put down lie on the floor for the guest.

## 0.5.2 (30 November 2026)

Build 11, from main e5687de. Exe built 13:21 UK:
`G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.5.2\Windows\DeadIronUE-0.5.2.exe`, 4.56 GB.
Known issues: the gate was stopped early while the person played; props failed on the dash needles
(fixed by #222), the pit test failed, and the co-op check failed because the test itself hosted an
uncooked map on a busy port (fixed by #231).

Fixes to 0.5.1:
- The estate ground draws properly again. 0.5.1's ground material didn't compile, so it showed the
  grey checker, the pit looked filled and trucks looked sunk.
- Water colour and the restored bridges; cab dial faces and the chase camera coming back behind her;
  engine and winch levers that move; the pit check.

## 0.5.1 (30 November 2026)

Build 10, from main 72f77f8 plus the lever import fixes. Exe built 12:28 UK:
`G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.5.1\Windows\DeadIronUE-0.5.1.exe`, 4.55 GB.
Known issues: the estate ground is the grey checker (the material didn't compile), so the pit looks
filled and trucks look sunk; old bridges; the gate failed on props (dash needles counted as boxes),
hoist, pit and pad.


Fixes to 0.5.0 for co-op play:
- The parts book orders New and Rough runner trucks again (not only "Won't run").
- The contract pinboard's notes and pins are the shed's own models, not grey shapes; the cab dials
  have their faces (cooked).
- The inspection pit is open (no ground drawn in it).
- Workshop: one click picks a part up and the next puts it down. Push the trailer by hand, climb a
  truck's side, the winch hook on left click.
- The release now checks that a friend can join (host and joiner) and that the parts book sells, for
  both, in the packaged game.

## 0.5.0 (30 November 2026)

- Cabs: working dials in every cab and a centred driving panel; truck lamps and brake lamps; cab
  mouse controls; the chase camera's zoom and ease back.
- The shed: painted bays and a working inspection pit; the noticeboard holds only contracts, with an
  order book for the rest; the parts book orders vehicles in four conditions.
- Leaning into the engine bay (bending from the hips), clickable engine levers, the winch hook on show;
  left click opens, shuts and switches as well as picking up and putting down.
- Wet grass in rain: darker with a little sheen. Water: foam only on white water, no standing water
  slabs mirroring hills.
- Fixes from 0.4.0 builds 7 and 8: UE 5.8 compile fixes, the start check's jack, the sound check on
  the estate, the weather builder keeping its materials.

## 0.4.0 (30 November 2026)

- Make a Map: the map baker bakes a real square of Britain into a map pack (ground, bridges, water,
  trees and ground plants, the shed and its yard), from a menu in the game; host a made map and
  joiners fetch it.
- First person with a full body seen from your own eyes, hands on the wheel.
- Carry, push and put down: one rule for every held thing.
- Work lights in the field, plugged into the generator and taken out on a truck; the shed's sockets.
- The starting shed starts empty: its equipment and supplies are bought. Second-hand vehicles and
  parts orders by CB radio.
- Every remaining Dead Iron truck sound, and a horn.
- Looks: clearer glass, clear burns with the bed showing, soft banks, soft billowing exhaust smoke,
  smooth mud with droplet spray, the Wayfarer's roof and windows, the estate ground and distant hills,
  a draw distance setting.
- Controller: buttons for the second work, the hook, the foot winch and the backpack; right stick lifts
  the chase camera; prompts show the keys or buttons of the device in use.
- The PC's 0.3.0 compile and build fixes; the floating generator.

Build 7: commit d889c84 plus two tool-script fixes (#155), packaged on Si-Beast 30 November 2026 to
`G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.4.0-b7\Windows\DeadIronUE-0.4.0-b7.exe` (4.52 GB, 5,223
packages). Build 6 (`DeadIronUE-0.4.0`) failed the placeholder check on the mud globs. 81 fps average
on the estate at 1440p (worst frame 33 ms); the baked map's 1% low is 68 fps.

Known issues (the release's packaged checks failed):
- Start: the jack doesn't come to hand, so the start-and-drive check stops there; she may not start.
- Sound: 6 of 7 trucks make none of their own sounds and nothing reaches the speakers on the estate.
- Hoist: the hook reads 0 kg when holding.
- Pad: looking up is inverted; the DualSense step needs one plugged in.
- Also: the Ranger has 4 parts hidden, the avatar's eye is 22 cm off the camera, 2 work lights stand
  instead of 3, pushing fails, the water is still opaque, the rut patch reads back black.

## 0.3.0 (29 November 2026)

- Only the Saddell estate ships; the title sits over it. A lonely shed with an empty yard, a
  noticeboard to order your vehicle, and a light switch.
- The shed business: paid contracts on the noticeboard (two clocks, one purse, tiers by reputation),
  40 shed upgrades bought with the team's money, the parts book with ordering and delivery, used and
  reconditioned parts from Mr Hughes and selling to him, grit, primer and paint that run out.
- The job director, CB radio call-ins and a paper map; recce and job classes; carrying loose parts in
  truck beds and the box trailer.
- Workshop: a blast room and a paint room, a remote-controlled overhead hoist, a modelled folding
  engine crane, work lights, workbench, tool board and axle stands that do things; blasting and paint
  that stay for everyone; ringed bolts; dent and bend repair.
- Parts: axles, springs and propshafts, injection pump, lift pump, fuel filter, dynamo and fan come off.
- Condition: rust where it really starts, rust-through holes filled with body filler, dents from
  knocks, chipped paint that rusts, a steel load bed, a frame that rusts.
- Starting and driving: she starts by default (Dead Iron's hidden fault is a setting), prompts on one
  band above the hot bar, the jack with ten jacking points, the cab view at Dead Iron's seat with
  clickable cab controls.
- Looks and sound: coloured exhaust smoke with plume, steam and heat haze; mud flung off the tyres and
  caking the trucks; wind, trees, rain and birds; no white-out towards the sun; the estate ground's
  layers from pictures; each hand tool its own material.
- PlayStation pads (DualSense, DualShock 4) and an in-game pad check.
- Fixes from the 0.2.0 run (UE 5.8, clouds keep their material, the wheel rim, the water and recovery
  tests).

Build 3: commit e107d80 plus about 95 local UE 5.8 compile fixes (landed in #133), packaged on Si-Beast
29 November 2026 to `G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.3.0\Windows\DeadIronUE-0.3.0.exe`
(4.30 GB, 3,956 packages, 0 errors; 144 fps average, worst frame 36 ms).

Known issues: 17 placeholders on the estate (9 checker-pattern props, the trucks' exhaust puffs as grey
spheres, the portable generator floating 41 cm); the start, sound, hoist and pad checks didn't run.

## 0.2.0 (28 November 2026)

- Water: trucks feel fords, burns and floods and the water feels them (ripples, bow wave, wake), with
  spray, splashes and the water's sounds; drowned engines, water in the fuel and damp starters to fix.
- Wet trucks, washing off mud, wet tyre tracks, puddles filling ruts, burns in spate.
- The box trailer: tow it and load kit in it.
- Front end: title and Esc menus, Settings, rebindable keys, saved games, Dead Iron's pad layout.
- A proper start: in the barn with an upright Ranger outside; L rights a rolled truck. The yard and
  estate barns fitted out with real models; a release fails if it ships a placeholder.
- Everything the code loads by path is cooked (the real truck, sky, ground, water and sounds).
- Real hand tools: the nine hot bar tools (spanner, screwdriver, trolley jack, multimeter, penetrating
  oil, foot pump, sandblaster, primer gun, spray gun) modelled in Blender with baked PBR materials and
  LODs, in your hand and lying in the world.
- The PC's fixes from packaging 0.1.0.

Build 2: commit 735bb25 plus the PC's local compile fixes, packaged on Si-Beast 28 November 2026 to
`G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.2.0\Windows\DeadIronUE-0.2.0.exe` (4.14 GB, cook 0 errors;
149 fps average, worst frame 8.9 ms in the launch check). Title: "Version 0.2.0 (build 2)".

Known issues:
- The box trailer is a grey box with cylinder wheels: its model wasn't imported on the PC, so the
  release's placeholder check failed on it (PROPS TEST: FAILED, 5 placeholders in each of Yard, Estate,
  Proving, all the trailer).
- The estate's ground is untextured blue-grey.
- One shed prop (the rusted wheel rim) is missing; the distant ferry hut and a tabletop prop have no
  materials.
- Automated tests: the water test fails (the Ranger drives backwards) and the recovery co-op test
  times out after the guest leaves. Spawn, fix and help-picture tests pass; the estate ran at 87.8 fps
  (worst frame 14.6 ms) at 1440p.

## 0.1.0 (28 November 2026)

The first playable build: the end of Stages 0 to 3, with recovery, the estate and the workshop
arriving early.

- First-person co-op (one player hosts, friends join by address, on the LAN or with the router opened).
- The Ranger truck: Dead Iron's truck sim, sounds and model, driven from the seat.
- Mud and ruts that remember where you drove.
- The estate: Saddell, Kintyre, 10 km square, with tracks, fords, bog, forests and moor plants.
- Day, night and weather.
- Find, fix and start: three starting faults, the bench, the hot bar and backpack.
- The workshop: taking trucks apart, the engine crane, sandblasting, priming and painting.
- Recovery: winch, hook and cable, towing and righting, planks, shovel, strap and block, kinetic rope,
  and three recovery jobs.
- In-game help on F1.

Build 1: commit 094afe6 plus the PC's local compile and cook fixes (landing in the repo), packaged
on Si-Beast 28 November 2026 to `G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.1.0\Windows\DeadIronUE-0.1.0.exe`
(3.74 GB, 3,888 packages cooked, 0 errors; 186 fps average in the yard at 1080p).

Known issues:
- The engine's running sound (`/Game/Fix/Sounds/MS_Engine`) was never built, so she may run quietly.
- The F1 help's pictures haven't been taken yet ("picture to come").
- The title says "Build 1": "Version 0.1.0 (build 1)" arrives with the next build (PR #43 landed after it was compiled).
