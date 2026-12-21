# Races on bikes

Motorbikes plan M7. Point to point races across the map, any route, on bikes only.

## Setting one up

Open the CB at the shed's set or in a cab, then the **Race** page.

- **Set the start**, **Set the finish** or **Add a point between**, then click on the paper map. Points between
  (up to eight) must be passed in order, within 25 m of each.
- The page shows the straight-line distance and the height climbed along the straight lines between the points.
- Every player can change the design. Any change means everyone agrees again.
- Each player says **Ready** on foot, from the shed's set (not from a cab: the race puts you on a bike where you
  stand). Once everyone in the game is ready, everyone is put on a bike at the start: their own if they ride one,
  else a free one from the lean-to, else a new Corvano. They are lined up 3 m apart facing the first point, held on
  the brakes.
- A five second countdown, then **GO**. Any route. First to the finish wins.

## On screen

- The clock, and your next point (or the finish) with its distance and bearing.
- The ghost: if there is a best time for this start and finish, a white ring shows where that run was at this
  moment.
- At the end, for half a minute: the places and times, and the awards (fastest, top speed, biggest jump, longest
  wheelie, most crashes). A new best time is said.
- **Call it off** on the Race page ends it early (everyone out).

## The replay

The map draws every rider's route in their own colour: an X where they came off, a ring where they were stuck. During
the race it grows with the clock. Afterwards, the Race page's **Replay** slider scrubs it from start to finish.
Positions are taken twice a second.

## Best times

The host's save keeps the best time for each start and finish pair (points rounded to 20 m, points between
included) with its route, which is the ghost. Section `races`.

## Code

- Rules (no Unreal): `Source/DeadIron/Sim/Race/Race.h` (Design, Race::Step, Results, Awards, Bests). Test:
  `SimTest/Race/race_test.cpp`.
- Game: `Source/DeadIron/Race/DIRaceSubsystem` (host side, the replicated `ADIRaceState`, HUD `DrawRace`, the
  controller's `UDIRaceHands`), `Race/SDIRacePage` (the CB page). Map drawing and the map click are in
  `Chart/SDIChart.cpp`. Bikes are held at the start by `ADIBike::SetHeld`.
