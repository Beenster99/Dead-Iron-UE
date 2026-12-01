# Smooth driving on screen

The person (1 December 2026, playing 0.7.1): "the fps stays solid but when I am driving it feels like
its stuttering, more noticeable at higher speeds".

A steady frame rate with uneven motion is judder: something on screen moved by an amount that followed
the length of the frame instead of the time that passed. It grows with speed because the error is a
share of each frame's travel.

## What was wrong (0.7.1)

| What | Why it judders |
|---|---|
| The chase camera's lag was Unreal's spring arm lag (`FMath::VInterpTo`). | It moves a share `Rate*Dt` of the gap each frame, so in steady driving it trails her by `Speed/Rate - Speed*Dt`. The `Speed*Dt` part is one frame's travel and changes with every frame's length: at 90 km/h and 80-90 fps she shook up to 3.4 cm a frame in front of the camera, and up to 73 cm on a hitch (SimTest/Smooth prints the numbers). |
| The host moved the trucks in the subsystem's own tick, after the rest of the world had ticked. | The spring arm (TG_PostPhysics), the body in the seat and the mud read her where she was drawn last frame, then she moved under them. |
| Her wheels, springs, steering and tyres were drawn as the last 60 Hz tick left them. | Her body is drawn between her last two ticks, but her wheels jumped once a tick under it (one frame in three at 85 fps had no change). |

## What it does now

- `Source/DeadIron/Sim/Smooth/` (plain C++, SimTest/Smooth): `TickClock` (the fixed 60 Hz tick and how far
  into the next one a frame is drawn), `ChaseLag` (the chase camera's lag, worked out exactly for a target
  moving steadily over the frame, so it trails her by `Speed/Rate` whatever the frame lengths), and
  `Judge` (the numbers both checks use).
- `UDITruckSubsystem` steps and draws every truck from `FDITruckStepTick`, a tick function at the head of
  TG_PrePhysics. Every truck's own tick waits on it, and her chase camera's arm waits on her tick, so
  everything that follows her in the frame sees her where she is drawn.
- `ADITruck::DrawBetween` draws her wheels, springs, steering, tyre squash, rpm and speed between two
  snapshots: the host's last two ticks, or a joiner's buffered pair (as before).
- `ADITruck::FollowChase`: in the chase view the arm stands in the world (absolute location) where
  `ChaseLag` puts it, rate 8/s as the spring arm's lag was; the arm's own lag is off. A jump over 20 m
  (righted, fetched) goes straight there. The cab view is unchanged: the arm rides her at her eye.

Frame pacing is the other half of smooth motion: with VSync off (the default) and no frame cap, 85 fps
on a 60 Hz or 144 Hz screen shows frames for uneven lengths of time. Settings > Graphics > VSync (or a
frame cap at the screen's rate) evens that out on screens without G-Sync or FreeSync.

## Tests

- `SimTest/Smooth` (CI): a truck at 25 m/s stepped at 60 Hz and drawn at steady 85 fps, uneven 80-90 fps,
  uneven with hitches, 144 Hz and 50 fps. Her drawn move must be each frame's time at her speed (0.1 mm)
  and the chase camera must hold her still in its view (1 mm a frame). The old spring arm lag is run
  alongside and must fail the same mark, so the check is known to catch it.
- `Tools/smooth_test.ps1` (`-DISmoothTest`, `Vehicle/DISmoothTest.h`), run by `Tools/release/package.ps1`
  as a gate: on the estate the player is put in a Ranger's seat and she is sent along a straight line at
  90 km/h, 60 m up, her pose taken off her sim so only the drawing is judged. At the end of every frame
  her drawn place and the camera's view of her are kept; from her seat and from behind, with frames as
  they come and with frames made uneven (0-9 ms held back, a 30 ms hitch every 50). Each look passes when
  her move each frame is the frame's time at her speed (5 mm) and she holds still in the camera's view
  (5 mm from her seat, 1 cm from behind).
