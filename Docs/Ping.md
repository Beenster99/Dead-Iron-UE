# Ping and the compass

## Ping
The person, 3 Dec 2026: "Add ping in the same way as torque shed."

- **Middle mouse** (`EDIKey::Ping`, rebindable; anywhere, on foot or driving) marks the spot you look at, up
  to 300 m off, for everyone: a diamond in your player colour with your name and how far it is, held at the
  screen's edge when it is off screen, and a two-note chirp there. It lasts 12 s, fading at the end; your next
  ping takes the place of your last. At most one every half second.
- `Source/DeadIron/Ping/DIPing` (`ADIPing`, replicated, always relevant). `ADIPlayerController::ServerPing`
  asks the host; `ADIHUD::DrawHUD` draws every ping.
- Torque Shed's own ping wasn't read (another repository): this follows the usual co-op ping.

## The compass
The person, 3 Dec 2026: "Add a compass to the players tool set."

- Kit item `compass` (a tool: always to hand, in the backpack's tools). Model: `build_compass` in
  `Tools/tools/blender_hand_tools.py` (a brass pocket compass, its card's north along the tool's +x).
- In hand: a compass card across the top of the view (`ADIHUD::DrawCompass`): 120 degrees of it, the cardinal
  and half-cardinal points, the bearing you face under the orange lubber line. Bearings as the paper map's.

## The compass held up (hold K)
The person, 16 Dec 2026: "The compass needs to be easier to use. The player should be able to hold the K key and an
actual compass is brought up in hand so that we can just look at the compass. This should be accessible on foot and
also while driving."

- Key: `EDIKey::Compass` (K, held; anywhere: on foot, in the driving seat, in a passenger seat). No pad button by
  default (every button is taken in one place or the other); one can be given in Settings > Controller > Key bindings.
  The diff lock moved from K to **G** (beside R and T, range and four-wheel drive) so K does one thing in the seat.
- Read by `ADIPlayerController::PlayerTick` (not with a menu or the help up), shown at once on the player's own
  machine and sent to the host (`ServerCompass`), which sets `UDIHandCompass::bUp` (replicated) for the others.
- `Compass/DIHandCompass` (on `ADICharacter`; sat in a truck the character is still there, attached to it, so one
  component serves on foot and seated): two meshes, the case and the floating card.
  - Its owner's view: attached to the active camera of whatever is looked through (walker's eyes, cab, chase camera),
    placed by `Sim/Compass/HandCompass` `InView`: low and a little left, its face tipped up to the eye, the lubber mark
    away. Held nearer in a wide field of view and further in a narrow one, so it is the same size and place on the
    screen (Settings > Graphics > Field of view, 50 to 130), never nearer than 17 cm.
  - Others: in his left hand in front of his chest (`InFront`, from the avatar's eye).
  - The card: north (Unreal's -Y) brought into the case's frame, its angle about the case's face, followed by a damped
    spring (`FCardSwing`: 6 rad/s, damping 0.5: a little past and back, within 2 degrees in about 1.5 s; brought up
    35 degrees off so it is seen to swing). Up in 0.28 s, down in 0.22 s (`FRaise`).
- The avatar's left hand closes round it (`UDIAvatarComponent::LeftHandToCompass`, the compass's own hold mirrored as
  the torch's is): on foot, and in a seat letting go of the wheel.
- Models: `compassCase` and `compassCard` in `Tools/tools/blender_hand_tools.py` (the pocket compass in two, a
  red-orange lubber mark added at the case's front), "fitted" (not held tools of their own), imported as
  `/Game/Tools/SM_CompassCase` and `SM_CompassCard` by `Tools/tools/ue_import_tools.py compassCase compassCard`. Until
  then the whole compass (`SM_Compass`) stands in for the case, with no card of its own.
- Checks: `SimTest/Compass` (bearings, the swing at 30 to 144 fps, a bend, up and down, in view at every field of view
  and screen shape and out of it when down, the key, the models, the help).
