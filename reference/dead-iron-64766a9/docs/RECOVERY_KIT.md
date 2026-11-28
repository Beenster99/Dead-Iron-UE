# Recovery kit

The owner's brief (11 November 2026), kept as given, with where each part stands. The record of what was built and how it was checked is in `PROGRESS.md`.

## The brief

The truck carries recovery gear in its bed, so getting stuck becomes a hands-on puzzle rather than a fail state. The same kit can free the player's own truck or a mate's.

### Under the wheels

- Planks or sleepers: wedged in front of spinning wheels for grip. They crack or sink if overloaded. A pair can bridge a narrow ditch.
- Gravel: shovelled from a bag or the bed into a rut. Slower, but it leaves a firm patch that stays for the next truck.
- Brash: branches cut from nearby trees and laid across soft ground. Free, but weaker than planks.
- Sand ladders: light and reusable, but they skid on wet clay.
- Shovel: digs out a bellied axle, clears in front of the wheels, and levels ground for the jack.

### Lifting

- High-lift jack: lifts one wheel out of a hole so it can be packed underneath. Slow and unstable on purpose.
- Bottle jack with a jacking plate: steadier on soft ground, but lifts less.

### Pulling

- Tree strap and snatch block: used with the front winch. The block doubles the pull or redirects it round a corner.
- Ground anchor: a spike driven into firm ground, or a plank buried as a deadman where there is nothing to tie to.
- Kinetic recovery rope: one truck snatches another free with a run-up. Too much speed snaps it.
- Tow chain: for towing a broken-down truck home.

### Rules

- Every item has a real weight and takes space in the bed. Weight adds to sinkage and fuel use, so packing before a route is a real choice.
- Kit wears out: planks crack, ropes fray, gravel runs out. The landscape offers improvised substitutes such as branches, fence posts and loose rocks.
- Outcomes come from the physics, not from a scripted success. Wheel force is weighed against grip, anchor strength against pull, and strap angle against the anchor.
- In VR, long items need two hands, items snap into place under wheels, and the shovel throws material where the player aims it.

### First pass

Build planks, the shovel, the tree strap with snatch block, and the kinetic rope first. Together they cover grip, digging, winching and truck-to-truck recovery.

## Where it stands

| Part | State |
|---|---|
| Planks | **Built** (change set 44): grip, no digging, settle and sink in soft ground, span a ditch, tire, crack and break. Not yet: spat out by a spinning wheel |
| Shovel | **Built** (change set 44): a spadeful out, a spadeful thrown; the ground keeps it. In this model it matters under the axles and in ruts, less in front of a wheel |
| Tree strap and snatch block | **Built** (change set 45): double line (twice the pull, half the speed), pulling round a corner, the block's load from the angle between the lines, wear and parting. Not yet: anchors that fail; the strap on any tree |
| Kinetic rope | **Built** (change set 45): slack, stretch, the same pull on both trucks, fraying, snapping with too much speed |
| Gravel, brash, sand ladders | Not built |
| High-lift jack, bottle jack | Not built |
| Ground anchor, deadman | Not built |
| Tow chain | Not built (a truck can already be towed on another's winch cable) |
| Weight and space | Each piece has its `mass` in `CONFIG.kit`; the truck does not feel it yet, and there is no packing choice yet |
| Wear | Planks tire and break; the strap wears and parts; the rope frays and snaps. No spares yet: a broken piece stays broken for the game |
| Improvised substitutes | Not built |
| VR: two hands for long items | A second hand steers a plank; one hand is still enough |
| VR: snapping under wheels | **Built**: let go low by a wheel, the plank is wedged against the tyre |
| VR: the shovel throws where aimed | **Built**: the way the shovel points, further the higher |
