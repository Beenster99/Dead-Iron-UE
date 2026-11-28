# One map (owner, 28 November 2026)

The owner: "look at the implementation of maps again ... a planning table where you take a picture from the drone ... a map table in the shed ... the map from your hand tools ... collapse these into kind of one feature ... a little bit contextual." In a seat it is "just the small map ... with no additional functionality". On foot "you should be able to sort of point it somewhere on the ground and roll out the table ... from the same functionality ... so it doesn't need to be hidden in the menu". On the table there is the routing, as on the barn's table, "but I'd like there to be a pen that appears so you know that you're drawing something". You zoom and pan it "just by dragging and zooming with the controllers or the mouse". There is also "the ability to switch to sort of planning mode ... on the map, or ... take photograph like before".

## What there is now (three things)

| | Where | What it shows | How it is worked |
|---|---|---|---|
| The paper map | Your hand (desktop M or its hot bar key; VR the backpack's ring after the drone, not in a seat); the shed wall | The whole place, printed once (`view/paperMap.ts`) | Read only. In a seat on desktop M holds it up; in VR it cannot be taken in a seat. |
| The plan board | Rolled out by its own key (G) or the menu's line, on a bonnet or on legs (`sim/planBoard.ts`, change set 202) | Plain paper with a 10 m grid until the drone's photo straight down comes onto it | Drawn on with four pens; undo, clear and roll up along its foot; desktop leans over it. |
| The map table | Fixed in the barn, nobody's (change set 277) | The paper map whole, rumour rings, the newest line measured and graded per kind | The same pens; NEXT LINE; desktop leans over it and zooms and pans (change set 288). No zoom in VR. |

The plan board and the table are already one thing to the simulation: both are `PlanBoard`s, and their lines are kept in world metres. What divides them is what the sheet shows and how you get one out.

## What it becomes

**One map, the one you carry.** What it does depends on where you are:

- **In a seat (driver or passenger), it is the small map only.** You hold it up and read it, as the paper map now. Desktop M stays. In VR it can now be taken from the ring in a seat too (today it can't), and it opens as the small sheet in your hand. It has no pens and no table. The GPS on the dash stays as it is.
- **On foot, it is also the table.** With the map in your hand, point at the ground (or a bonnet) and a pale sheet shows where it will lie. Click, or pull the trigger, and it rolls out there as your table. No menu and no separate key: the G key and the menu's line go (or stay as plain shortcuts: question 2). Roll it up with its ROLL UP button, or by taking the map back in hand from it.
- **The table is the barn's table, carried.** The same sheet everywhere: the map of the place with your lines, the rumour rings, the trucks and people as marks, the newest line measured and graded. The barn's table stays where it is, the same thing already rolled out, nobody's.

**On the table:**

- **Routing, with a pen you can see.** Draw as on the barn's table. A pen appears where you draw: in VR a pencil on the controller's tip once it is over the sheet, and on desktop a pen drawn at the mouse while you lean over it. Its colour is the chosen pen's.
- **Zoom and pan by hand.**
  - VR: grip the sheet with one hand and drag to pan. Grip with both hands and pull apart or together to zoom, as you would stretch a picture on a phone.
  - Desktop (leaning over it): drag with the right button to pan and use the wheel to zoom. This is the same as change set 288, now on every table.
  - Zoomed in, the map is printed again from the ground, finer, as on the barn's table now.
- **Two modes, MAP and PHOTO,** switched by a button along its foot.
  - MAP is the map, zoomable.
  - PHOTO is the drone's photo straight down, as the plan board does now. Fly the drone over the site with its camera straight down, take a photo, and it comes onto the table.
  - The lines are on the ground in metres, so they show in both modes, each in its place.

## Pieces (each lands on its own, to be played)

| | Piece | What the owner can test |
|---|---|---|
| M1 | **Rolled out from your hand.** The map in your hand on foot, aimed at the ground or a bonnet: a pale sheet where it will lie, and a click or the trigger rolls out your table there, showing the MAP: the whole place, your lines, the rumours, the marks, the measured line. ROLL UP, or taking the map back, rolls it up. In a seat, the small map only, now in VR too. The old plan board's photo goes to M3. | Walk out of the barn with the map in hand, roll it out on the ground, draw a route, read its grading, roll it up. Sit in a truck: the map is only the small one. |
| M2 | **Zoom, pan and the pen.** The table zoomed and panned in VR by gripping it (one hand drags, two hands stretch), on desktop as now, every table, the finer print when close. The pen in the hand or at the mouse. The view the same for everyone at that table (question 1). | Zoom into the track ahead with two hands and draw the line through the bog with the pencil you can see. |
| M3 | **MAP and PHOTO.** A button switches the table to the drone's photo of where it lies (as the plan board did) and back. The lines are on both. | Photograph a wreck from the drone, switch the table to PHOTO, plan the winch line, switch back to MAP to plan the drive home. |

## What it costs

There are no new draw calls in a seat. A table out is the board's few draw calls, as now. The finer print is a few rows a frame, within a budget, as on the barn's table. In VR the zoomed sheet is redrawn only when it is moved or a line changes, never every frame.

## Questions for the owner

1. **Should one view be shared by everyone at a table?** If one player zooms, the others see it zoom too. Recommended: yes, so you are both looking at the same piece of ground when you talk about it. The other way is each player's own zoom.
2. **Should the G key and the menu's "Roll out the plan board" go?** Recommended: they go, so there is one way, the map in your hand.
3. **How big should the sheet be on the ground?** The plan board was 0.8 m and the barn's table is 1.4 m. Recommended: 1.2 m on legs on the ground and 0.8 m on a bonnet.
