# The player's body

Owner: the avatar thread ("Build player avatar"). Folders: `Tools/avatar/`, `Data/Avatar/`,
`Source/DeadIron/Sim/Avatar/` (plain C++), `SimTest/Avatar/`, `Source/DeadIron/Avatar/` (Unreal).

First person with a whole body. Every player is the same worker: work jacket in their own colour, dark
trousers, boots, leather gloves, a knitted hat. You see your own arms, hands, legs and feet from your
eyes (and your shadow, head and all); the others see all of you and your name over you. MetaHumans are
for later: the body is on the UE5 mannequin's bones, so one can take its place.

## The model (`Tools/avatar/blender_avatar.py`)

Made in Blender from a script, like the hand tools (Docs/Tools.md), so it is rebuilt from the
repository and nothing is drawn by hand:

```
python3 Tools/avatar/blender_avatar.py           # Data/Avatar/worker.glb, avatar.json, Previews/
python3 Tools/avatar/blender_avatar.py --quick   # shapes and weights only, with a preview
```

- **Skeleton:** the UE5 mannequin's 66 bone names and parents (root, pelvis, spine_01-03, neck_01,
  head, clavicles, arms with their twist bones, every finger's three bones and metacarpals, thighs,
  calves, feet, balls), in an A pose, 1.81 m tall, the eye at 1.68 m. The game draws and poses him at
  0.93 of that (`Sim/Avatar` `BodyScale`: 1.68 m, the eye at 1.56 m, where `DICharacter`'s camera is;
  0.5.2 asked for him a bit shorter, and the vehicle rebuild (2 Dec 2026) smaller again, so he fits under
  the Scout's roof at Dead Iron's height instead of the roof being raised for him; every kind's seat in
  `Data/Avatar/seats.json` was refitted for him). The mesh's scale follows from the rest bones, so nothing is re-made.
- **Shapes:** lofted egg-shaped sections, not spheres and cylinders: limbs taper into each other at
  the joints and nothing is a ball at an elbow or knee. Each piece of clothing (jacket, trousers,
  boots, gloves, head, hat, eyes, brows) is its own shell, voxel-remeshed, smoothed and cut down to its
  own triangle budget, so each cloth edge is a clean line and faces never share a plane (no z-fighting).
  About 26,000 triangles.
- **Skinning:** each shell's vertices weighted to the nearest bones it may use (a glove only to the
  hand and fingers, the hat only to the head).
- **Textures:** one baked set, colour, ORM and normal, 2048 square. The jacket is a pale neutral and
  its mask is in the ORM's blue (nothing on him is metal): Unreal multiplies it by the player's colour.
- `avatar.json`: every bone's rest place, the eye, the height. The pose code in the game reads it.
- `Previews/` (not in git): front, side, back and three-quarter renders, with the jacket tinted.

## Into Unreal (`Tools/avatar/ue_import_avatar.py`)

```
UnrealEditor-Cmd <full path>/DeadIron.uproject -ExecutePythonScript="<full path>/Tools/avatar/ue_import_avatar.py"
```

Makes `/Game/Avatar/SK_Worker` (its own skeleton, LODs at a half and a quarter), `M_DIAvatar` (marked
for skeletal meshes) and `MI_Worker` with the three maps and a `Jacket` colour. `/Game/Avatar` is
cooked (`Config/DefaultGame.ini`). It ends `[DeadIron] avatar PASS` or `[DeadIron] avatar FAILED: why`.
It is a step of the stage-end PC run.

## The pose (`Sim/Avatar`, plain C++)

No animation assets: the pose is made in code each frame from what every machine already has of a
player, so nothing more goes over the network and it is the same for everyone.

- `AvatarBody`: the bones from `avatar.json` and the small quaternion maths (Hamilton, as `FQuat`).
- `AvatarPose` (`FPoser`): on foot a walk or run whose stride, step rate and lift follow the speed,
  feet planted while they bear weight, arms swinging against the legs, a lean into the pace; a crouch
  that bends the knees until the eye is at the camera's height; feet put down on the ground under each;
  legs tucked in the air; the look shared up the spine, neck and head. Leaning in over an engine bay or a
  wheel (`DICharacter` moves the eyes forward along a look down): he bends from the hips, seat back over
  his heels, until his eye is there, as far as a body reaches with straight legs (about 37 cm looking
  down); past that the copy under your eyes is nudged the rest. The lean is only on your own machine. Seated, the eye at the seat's
  eye. Hands: two-bone IK with the elbow kept down and out, the clavicle helping a long reach, the wrist
  turned to the target with half its twist in the forearm's twist bone, the fingers curled to the grip.
- `CabHands` (`FCabHands`): in a truck, both hands low on the wheel (twenty past eight and twenty to
  four, so from your own eyes your arms stay below her dash's switches), the rim across the fingers' roots, going round with
  the steering, each letting go and taking a new hold when it gets too far round (as a driver shuffles
  the wheel); the near hand to a lever or switch for a moment when it moves (gear, range, four-wheel
  drive, diff lock, handbrake, hand throttle, master switch, stop, starter held). Feet: the right on the
  throttle, across to the brake; the left on the clutch, down while a gear goes in. A tracked machine
  (no wheel): a hand on each lever. `Data/Avatar/seats.json`: each kind's cab floor under the heels, her
  seat cushion's top (he leans forward from the hips, back straight and face level, until his seat is on
  it), and `eyeUp`: how far her driver's eye is raised over Dead Iron's (`cabs.json`). Dead Iron's eye
  had no body under it and sat lower than a 1.8 m man's on her seat, so in 0.4.0 he sat through it; the
  raised eye is used by everything (the cab view's camera, clicking her controls, the pose) through
  `Vehicle/DITruck` `Cabs()`. Ranger, surveyor, carrier, drover and colossus +12 cm, wayfarer +9, scout +26.
  `eyeForward` moves it forward too where her wheel would otherwise be in his lap (0.5.2: the wayfarer's
  thighs came up through her rim): wayfarer +12 cm, scout -2.

`SimTest/Avatar` checks it on every kind of truck: standing, walking and running (no foot slipping
while it bears, the step lifting, the arms swinging), crouching, in the air, looking, hands reaching
targets (elbow down, wrist within limits), the wheel through lock to lock, every control, heels on
each cab's floor, his seat on each cushion and clear of its back (rays down and back from his pelvis
into her model), his thighs and shins clear of her wheel's rim, his hat under her roof (the wayfarer's
and scout's roofs are raised for him: `Tools/vehicles/raise_cab.py`, Docs/VEHICLES.md; the rebuilt Scout's,
"scout@rebuild", is back at Dead Iron's height with a lower seat: Docs/ScoutRebuild.md). A kind in another
look is checked on that look's model (Data/VehiclesRebuild/<kind>), with its own seat in seats.json.

## In the game (`Avatar/DIAvatarComponent`)

On every `DICharacter`. Each frame it gathers the player's speed, whether in the air, the camera's
height, the look's pitch and the ground under each foot (two short traces), or, when sat in a truck
(attached to her by boarding), her seat, her controls as every machine has them and the floor; then it
poses the mesh. It finds the mesh's own frame from its rest bones (up the spine, along the feet, his
right still his right), so the importer's axes don't matter.

- Two copies of one pose: **Body**, the whole man, drawn for everyone else and as your own shadow;
  **Self**, drawn only from your own eyes, with the head folded away and nudged so its eye sits at the
  camera. In the cab view the Self copy is in the seat; in the chase view you see the whole one.
- A tool in your hand: the right hand closes round its handle wherever the kit draws it (see "Tool
  grips" below).
- Getting in no longer hides you: you sit in her seat with your hands on her wheel, and nothing of you
  (name, tool) is left standing at her door.
- Bodies over 40 m from the camera are posed 20 times a second.
- Someone else's body stands on the floor under his capsule, whatever this machine's copy of the capsule
  says (0.5.2 co-op: the friend's body sank a little more after each crouch). `Tools/coop_test.ps1`'s
  `coop:crouch` crouches and stands both players three times and checks every body is on the floor,
  logging how far each capsule was off.
- Until `SK_Worker` is imported, the old stand-in shapes show instead. Only the stand-in shown casts a
  shadow (0.7.1: hidden, it still threw a man's shadow at a truck's door while he sat in her, since a
  hidden shadow is cast even by a shape that isn't drawn). `-DIAvatarTest` fails `avatar:stand` and
  `avatar:seat` if anything of the character but his body casts a shadow without being drawn.

## Tool grips (`Sim/Avatar/ToolGrip`, `SimTest/Avatar/grip_test`)

0.6.0's hand only put its palm by the Grip socket and bent the fingers a set amount, so some tools sat
in it at odd angles, fingers through them or the thumb the same way as the fingers. Now each tool's
handle is described by `Tools/tools/blender_hand_tools.py` (`HOLDS`, written to `Data/Tools/tools.json`
as `"hold"`): its cross-section a rounded rectangle about its middle (`mid`), square to the way the
thumb points (`along`), which way the palm lies (`palm`), how deep (`half`), how wide (`wide`) and how
round its corners (`round`); `slide` for a long flat thing held near one edge (the pump's pedal) and
`trigger` for a gun's trigger in front of its handle.

- `ToolView`: where each tool's Grip socket goes, before your eyes (from the camera) and as the others see
  it (from the capsule's middle, at his right side). `Kit/DIKitItem::ViewOf` uses it.
- `HoldTarget`: the hand's target on that handle. `DIAvatarComponent::HandToTool` gives it the socket's
  place each frame; a tool with no hold is held the old way.
- `FPoser::WrapFingers`: the palm on the handle, slanted 25 degrees across it as a hand closes on a bar;
  then each finger, bone by bone, goes round the handle's outline (grown by the finger's own thickness)
  in the fingers' way and the thumb round the other way, each bone's pad toward the handle, no joint
  bent past what a finger can (105 degrees, the thumb 80). A bone longer than the way round the corner
  lies along it.

`grip_test` (in the SimTest CI job) checks every tool on its real model (LOD0): the hold's outline is the
handle's surface where the hand goes; and before the eyes looking ahead, looking down at the work and
at his side as the others see him, each as placed and nudged a degree each way in pitch and roll (a grip
mustn't hang on a hair: the first try passed here and failed on GitHub's machines, whose sums differ in
the last digit; the wrist's limit is now reached smoothly rather than in quarter steps): the palm on it and the wrist bent no more than it can (77 degrees),
every finger's last two bones and tip on the surface and curled at least 60 degrees, no bone through the
model and each clear of it by a quarter of its thickness, and the thumb going round the other way. A tool
whose grip fails is fixed in its hold, its place, or its model (the primer gun's pot was moved ahead of
the trigger and the tree strap's block over the far side of its roll for this).

## The check (`-DIAvatarTest`, `Tools/avatar_test.ps1`)

```
powershell -ExecutionPolicy Bypass -File Tools\avatar_test.ps1 -Game "...\DeadIronUE-x.exe"
```

On the estate, playing the player's own character: `avatar:mesh`, `avatar:stand`, `avatar:walk`,
`avatar:crouch`, `avatar:seat` (a ranger stood nearby, got into, steered lock to lock), `avatar:leave`,
`avatar:crowd` (eight bodies: under 1.5 ms a frame together and 60 fps held). Pictures go to
`Saved/AvatarTest`. `AVATAR TEST: PASS` and exit code 0 only if every step passed.

## Known limits

- Out of a truck he stands upright, whatever her lean (`DICharacter` keeps only his heading off her).

- Dead Iron's dash switches sit further from the seat than an arm reaches; the hand goes towards them
  at full stretch.
- The truck's own steering wheel model doesn't turn yet; the hands go round its rim with the steering.
