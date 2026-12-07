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
