# The camera's feel

Owner: the thread "Polish the camera and menus" (8 Dec 2026). The quality audit (Q1) found the camera
rigid: no head sway, no shake, a fixed field of view. The person said yes to bringing it up to the feel of
a shipped game, keeping every control as it is.

| Where | What |
|---|---|
| `Source/DeadIron/Sim/Camera/HeadMotion.*` | The sums (plain C++): the head on its neck in the cab, the walk's bob and landing, the chase view's speed feel, the engine's and the road's shake levels, the truck's jolts |
| `SimTest/Camera/` | Their check, at 60, 144, uneven and 30 fps |
| `Source/DeadIron/Game/DICameraFeel.*` | `ADIPlayerCameraManager` (the player controller's camera manager), its modifier `UDICameraFeel`, and the camera shakes |
| `Game/DICharacter` (`Lean`, `Landed`, `OnStartCrouch`) | The walk's bob, a landing's dip and the crouch eased, on the Eyes camera |
| `Vehicle/DITruck` (`CameraFeelFrame`) | The head in the cab, the road's buzz from her springs, the engine's level, the chase view's speed feel |

## What it does

- **On foot**: the eyes rise and fall with each footfall (1.6 cm at a walk, 3 cm at a run) and sway once a
  stride with a small roll; it eases in and fades with the pace, and stops in the air. Landing from a jump
  dips the eyes on the knees' spring (a step off a kerb doesn't). Crouching and standing ease the eyes down
  and up instead of jumping. Running widens the view by 4 degrees.
- **In the cab**: the head is a mass on a damped neck hung from the driver's eye, stepped in the world.
  Braking throws it forward and it rocks back as she stops, a bend leans it out, a bump leaves it low a
  moment; it tips and nods a little with the throw. The neck stops it at 8 cm forward, 7 cm sideways and
  5 cm up or down. The engine shakes the view by its revs (most cranking and at a lumpy idle, fewer cylinders
  more, a petrol less), the road by how fast her springs work, the winch hums while it hauls, and a clunk,
  knock, start, stall or a slipping winch jolts it once.
- **Behind the truck**: the view widens by up to 6 degrees and drops back 12% further at 25 m/s; the road's
  buzz comes through at a third.
- **The title**: a slow handheld drift on its turning camera.
- **Field of view**: Settings > Graphics > Field of view as before (on foot; the cab's moves by as much).
  The view now keeps its height on any screen shape (`AspectRatio_MaintainYFOV`): an ultrawide sees more at
  the sides instead of losing the top and bottom.

**Settings > Graphics > Head motion** (0 to 100%) scales every head movement and the view's widening;
**Camera shake** (0 to 100%) scales every shake. 0% on both gives the old still camera.

## Why it's built this way

- What moves the view's place (the bob, the head in the cab) moves the camera *component*, so the dot and
  what it picks stay together. Only rotations and the field of view are added in the camera modifier, and
  the shakes, which are a fraction of a degree, are Unreal's camera shakes on the camera manager.
- Everything is stepped so a frame rate change gives the same motion (the lesson of `Docs/Smooth.md`): the
  springs are sub-stepped at 1/240 s with the anchor moved evenly through each frame. A teleport (righted,
  fetched) or a hitch over a quarter second starts the head afresh rather than flinging it.
- The shakes are made in code from Unreal's perlin-noise shake pattern (EngineCameras plugin), so they need
  no editor assets. Unreal's newer Gameplay Cameras plugin was not used: it is still beta in 5.8 and needs
  camera rigs made in the editor; the camera manager, a modifier and camera shakes are the production way.

## Checks

- `SimTest/Camera` (camera_test): the head's direction and size under braking, in a bend and over a bump,
  the same at four frame rates, within the neck's reach; teleports and hitches; the walk's bob, cadence,
  fade, run widening, landing dip and crouch ease; the chase feel at two frame rates; the shake levels and
  that the jolt's event bits still match `Sim/Vehicle/Truck.h`.
- `ADITruck::CheckCabView` (the `:cab-view` step): the head's rest is at her driver's eye, and the camera is
  never further from it than the neck's reach.
