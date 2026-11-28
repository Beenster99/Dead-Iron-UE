# The hand tools: a review, and a plan toward final quality

The owner, 15 November 2026: "do a review of the handheld tools and make both the 3D assets better, but also the animations. So basically try and start to get this towards kind of final game animations for this. They should be satisfying kind of animations when they work." And: "you can't roll the mouse wheel, is that correct, when you're in desktop mode?"

**Status:** reviewed (17 Nov 2026). The owner: "T1&2". **Stages T1 and T2 are built (change set 88, PROGRESS.md)**, with the multimeter as a needle meter (question 2 unanswered: easy to put back to digits). **T3 is built (change set 89)**: the gloved hand on desktop, the tool drawn over the world so it is never lost inside the truck, the mouse wheel choosing tools. The table below is how the tools were before.

## What there is now

Five tools in the backpack (VR: behind your head; desktop: keys 1, 2, 3, 5, 6) and five things on the workbench. Each is one small merged shape built in code (`view/itemsView.ts`); what each does is `app/toolkit.ts` (bolts and screws: `app/bolting.ts`). Pictures from the game were taken for this review: each tool held on desktop, and the bench.

| | shape now | how it reads | what it does, and what you see and hear |
|---|---|---|---|
| **Spanner** | a flat bar 2 cm wide with a small fork at one end | weak: a steel rule more than a spanner | on a bolt: held, it waggles side to side while the bolt's ring fills; the ratchet's click. The bolt head neither turns nor comes out: it goes from steel to pale. On the bleed screw: VR, turn your wrist; desktop, a click, and nothing moves |
| **Screwdriver** | a wooden-coloured handle, a steel shank, a flat blade | good | on a screw: it spins round and round while the ring fills; the click. The screw does not move |
| **Penetrating oil** | a tall blue can with a cone top and a long thin spout | an oil can, but large in view | a squirt on the stop lever: nothing to see, no sound (a buzz in the VR controller only); the lever does not look oiled |
| **Foot pump** | a red barrel standing up through two black boards (the base and the treadle), a straight hose | poor: it does not read as a foot pump | at a tyre that is down: VR, each trigger pull is a stroke; desktop, hold the click. Nothing on the pump moves; the hose does not go to the valve; no sound |
| **Multimeter** | a yellow case, a digital window, a knob | good | at the open battery box: two thin lines from the meter to the terminals and the reading in its window. No probes, no sound |
| **Cans** (diesel, water, engine oil) | a jerry can, a watering-can shape, a round oil can | good | over an open filler: VR, tip it; desktop, hold the click and it snaps tipped. A stream to the filler, and a pouring sound |
| **Booster pack, batteries** | a red box with a handle; two black batteries with a strap | good | fitted at the open battery box; the booster's leads are lines |

Across them all:
- **Desktop: no hand holds a tool.** It floats at the lower right of the view; it appears and vanishes at once when you take it or put it back. (The elastic hand for the cab's controls is not used for tools.)
- **Little moves when a tool works**, and nothing on the part it works on: the bolt, the screw, the oiled lever and the pumped valve all stay still. The model changes (the bolt is out, the lever frees, the tyre fills) but you do not see the work being done.
- **Few sounds**: the ratchet click for bolts and screws, and the pour.
- **The mouse wheel** (the owner's question): yes, on desktop it does not choose a tool. It only zooms the view from behind.

## What would make them satisfying

What a tool does well in a game like this: a clear moment of contact (it seats, with a click and a small settle); work you can see in proportion to effort (each pull turns the bolt by so much, and the bolt visibly backs out); and a clear finish (the bolt drops free, the needle settles, the tyre stands up). Each with a sound and, in VR, a pulse in the hand. All of it driven by the model, as everything here is (the rust sets how stiff a bolt is; the pressure sets the gauge).

## The plan

**Stage T1: the shapes.** Each tool redrawn at its real size and proportions, still original designs with no maker's marks, still one merged shape each (plus a moving part or two where a tool has them):
- **Spanner**: a combination spanner (a ring at one end, an open jaw at the other), 25 cm, forged shoulders, a slight angle to the ring.
- **Foot pump**: a proper foot pump, lying flat on its base, with a hinged treadle (the moving part), a round pressure gauge, and a coiled hose to a brass connector.
- **Penetrating oil**: a smaller pump oil can with a thumb lever (the moving part) and a brass spout.
- **Multimeter**: a period meter with a needle and a scale, not digits, if the owner likes (a 1960s workshop's), a range switch, and two probes on real leads that hang and swing.
- **Screwdriver**: kept; a fluted handle.
- **Cans, booster, batteries**: touches only: the jerry can's pressings and cap, the booster's leads and clamps as real cables.

**Stage T2: the work you see**, tool by tool, each with its sound:
- **Spanner on a bolt**: the jaws seat with a clink; each pull is an arc that eases in and out, the bolt head turns with it and comes out a little each turn, slower and with a squeal when the bolt is rusty; the last turn and the bolt drops into your other hand (VR) or onto the part's ledge. On desktop the same pulls play while the click is held.
- **Screwdriver**: a twist and a re-grip, not a spin; the screw turns and rises.
- **Oil can**: the thumb lever pressed, a squirt of drops arcing to the part, the part darkened wet and slowly drying, a drip.
- **Foot pump**: the pump set down by the wheel and the hose clipped on the valve with a snap; each stroke the treadle goes down and springs back, the gauge needle jumps, a wheeze; the tyre stands up as it fills (it already rounds out; it is made visible stroke by stroke). Desktop: strokes at a steady beat while the click is held.
- **Multimeter**: the probes go onto the terminals with a click and the needle swings, overshoots and settles on the reading.
- **Cans**: tipped smoothly (desktop too), the cap twisted off with its sound, the stream pulsing in glugs.
- **Taking out and putting away**: on desktop the tool comes up into view from below with a little overshoot and goes down when put back; in VR a soft sound and a pulse as it leaves the backpack.

**Stage T3: holding and choosing on desktop.** A gloved hand holding the tool you carry (the same hand as the cab's elastic hand, closed round the handle). The mouse wheel chooses tools on foot (1 2 3 5 6 and empty hands in turn); in the view from behind it still zooms.

**Cost on the Quest.** Each tool stays one shape, with one or two small moving parts while it is held; the drops (oil, fuel) are one instanced shape; the hand on desktop is not drawn in VR. A few more draw calls while a tool is in use, none otherwise. Sounds are computed, as the winch's are.

**Checks.** Pictures of each tool, held and at work, before and after; the tools' tests (`tests/tools.test.ts`) unchanged in what they prove (nothing here changes what a tool does to the truck, only what you see and hear); in the headset, the owner, for feel.

## Questions for the owner

1. **Which stage first?** Suggested: T1 and T2 together for one tool first (the spanner on a bolt, the one you use most), to judge the look and feel, then the rest.
2. **The multimeter**: a needle and a scale (a 1960s workshop's meter), or keep the digits?
3. **Desktop**: show a gloved hand holding the tool (T3)?
4. **The mouse wheel**: choose tools with it on foot (and zoom only in the view from behind)?
