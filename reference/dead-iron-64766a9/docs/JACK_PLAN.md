# The jack: a plan to make it easier to use

**The owner answered on 23 Nov 2026 (section 4a). J1 to J3 are built (change set 234).**

The owner, 23 Nov 2026: "The jack's quite hard to use because the lever to pump the jack doesn't always point outwards, and you can't always see under the axle to put the jack in. It needs to be improved."

The jack is the barn's trolley jack (`ItemKind` `jack`, `CONFIG.truck.running.jack`; run 2, P5). It lifts an axle end so a wheel can come off: set under her (intent `jackOn`), pumped up or let down (intent `jack`), taken away once she is down with the wheel tight. The model (a stiff support force on the axle in `stepTruck`) is sound; what is hard is the hands' side (`app/toolkit.ts`).

## 1. Why it is hard now (from the code)

**The pump handle points the wrong way.** However the truck stands and whichever wheel it is under, the handle points toward her nose: from the jack, 12 cm inboard of the wheel line, to a point 25 cm in front of the tyre (`toolkit.ts`, the fitted jack's pose and `takeable`). So:
- under a **rear** wheel the handle lies under her body, between the axles, out of sight from outside and hard to reach;
- under a **front** wheel it lies under the front wing, in front of the tyre;
- the place you grip it (to pump or to take the jack away) is that hidden end.

**Placing it needs a point you cannot see.** On desktop, the carried jack goes under the wheel whose axle end you look at; but the "axle end" it tests is the middle of the wheel, inside the tyre, and the aim also asks that the point be in sight (`app/sight.ts`, so nothing behind what you look at is picked). The tyre is in the way, so looking right at the wheel often picks nothing, or a different wheel. In VR the jack must be brought within 50 cm of that hidden middle.

**Little to say what is happening.** The prompts are right ("Hold left click: pump the jack up"), but nothing shows where it will stand before you set it, nor when the wheel has come clear of the ground (the moment you can take the nuts off).

## 2. The plan: three check-ins

### J1: the handle out to the side, where you stand

- The jack goes in **from her side**, under the axle just inboard of the wheel, as a trolley jack is slid in; its handle **sticks out sideways**, away from her, past the tyre's outer face by about 0.6 m and rising a little toward its end: always on the side you work from, in front of you.
- The grip (to pump, to take it away) is at the handle's end, out in the open beside the wheel.
- On a truck standing on a slope or in a rut, the handle's end is kept above the ground there.
- Desktop: looking at the handle's end takes the click, as now, but it is now in plain view. VR: the trigger at the handle's end pumps, as now; it is now where your hand is.

### J2: setting it under her by looking at the wheel

- Carrying the jack, **look at a wheel** (any part of the tyre or rim) within reach: that wheel is chosen. Nothing hidden needs to be in sight.
- A **pale jack** shows where it will stand under that axle end, handle out to your side, before you click (as the pale plank shows where a plank will lie). The wheel is ringed.
- VR: bring the jack near the wheel (within about 0.7 m of the tyre) and pull the trigger: the pale jack shows first, as on desktop.
- A wheel that already has a jack, or one the jack cannot go under (her tank's road wheels, a wheel off), says why on the bottom line instead of nothing.

### J3: seeing what it is doing

- While pumping: the ram rises (as now) and the bottom line says how it stands: "the tyre still takes her weight", then "The wheel is clear of the ground: lift it off" once it is (from the model: the wheel's contact). With its nuts still tight it says so (they undo only while she stands on the wheel, the game's rule) and offers to let her down.
- Letting her down: "Letting her down", then "Down: the jack can come away".
- A soft click in the hand (VR buzz, a sound on desktop) with each stroke of the handle.

## 3. Cost on the Quest

The pale jack is one more mesh shown only while you carry the jack. Nothing else draws more. No new dependency.

## 4. Questions for the owner

1. **The handle:** straight out to the side (as described), or angled toward the end of the truck you are nearer, so it is clear of a door or a step?
2. **Pumping on desktop:** keep holding the left button (as now), or move the mouse up and down to work the handle, stroke by stroke, as the hand winch's lever is worked?
3. **Pumping in VR:** keep the trigger held at the handle (as now), or grip the handle and pump it up and down with your arm, as a real one?
4. **Soft ground:** should a jack on soft ground sink under her weight until a plank is put under it (the recovery kit's planks), or stay as now (it does not sink)?

## 4a. The owner's answers (23 Nov 2026)

1. **A jack point, as in real life**: "there should be a jack point at some place where the handle sticks out to the side, as it would in real life. Just do it like in real life." So each wheel has a jacking point on her axle (just inboard of the wheel, under the axle tube or spring seat), the jack goes under it from her side, and its handle sticks out to that side.
2. **Desktop: keep holding the left button** to pump; no up-and-down strokes.
3. **VR: pump it like a real one**: grip the handle and work it up and down with your arm; each stroke lifts her a little.
4. **No sinking into soft ground** for now.

## 5. Stages and tests

| | What | Test |
|---|---|---|
| J1 | The handle out to the side; its grip there | Jack up each wheel of a Ranger and a Scout: the handle is always beside you, outboard of the tyre |
| J2 | Set by looking at the wheel; the pale jack and the ring; reasons | Set the jack under a rear wheel from where you stand, without crouching to see the axle |
| J3 | Words for the lift, the click per stroke | Pump until "The wheel is clear", take the wheel off, put it back, let her down |
