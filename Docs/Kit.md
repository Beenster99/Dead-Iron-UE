# The kit: hot bar, backpack and carried things

Owner: the "Find, fix and start" thread. Folders: `Source/DeadIron/Sim/Kit/` (plain C++: the item table and
the pack's rules), `Source/DeadIron/Kit/` (Unreal), `Data/Kit/items.json`. Ported from Dead Iron's desktop
design at 64766a9 (`src/app/inventory.ts`, `src/sim/items.ts`, `CONFIG.inventory`).

## What a player has

- **Tools**, always to hand: every row with `"category": "tool"` (each player has their own set).
- **The pack**: small and medium things put away (a can of engine oil), up to `packKg` (15 kg).
- **The hands**: one tool, or one thing of the world carried (an `ADIKitItem`: a jerry can, the booster
  pack), or nothing. Another area can mark the hands busy with something that isn't an item.
- **The left hand**: the torch (0.13.0, the person: "When using a torch it should be held in the left hand to
  allow the right hand to switch switches and continue to interact with things"). Taken from the hot bar or the
  backpack it goes in the left hand (`TorchInLeft()`, replicated), on; the right hand keeps whatever it had and
  works as ever. Its key again, or key 1 with the right hand empty, puts it away. It is drawn at the right hand's
  place mirrored (`LeftHandMesh()`), his left hand round it (`UDIAvatarComponent::LeftHandToTorch`, the right
  hand's hold mirrored), and lights where he looks (`Fix/DIFixHands`). The fault-finder's torch checks take it
  from the left hand when the right holds nothing that tests there. `-DIWorkLightTest` checks it ("torch").

Large things (a jerry can, the batteries, the booster pack) are carried in the hands only. The cans of
fluid are drawn see-through with their fluid sloshing (`Kit/ADIFluidCan`), and a truck's filler cap taken
off is a thing in the hands too (`Fix/ADIFillerCap`): Docs/Fix.md "Caps, cans and pouring". Equipment
and parts live on a truck or the bench and never go in the pack.

## Keys on foot

| Key | What |
|---|---|
| **1** | Empty your hands (a carried thing is put down at your feet; a part or the crane let go) |
| **2 ... 9, 0** | The hot bar: takes its tool or packed thing in hand; again puts it away. Defaults: 2 spanner, 3 screwdriver, 4 jack, 5 multimeter, 6 penetrating oil, 7 foot pump, 8 sandblaster, 9 primer gun, 0 spray gun |
| **I** | The backpack panel: click a tile to take it in hand; point at one and press 2 to 0 to put it on that key (kept on this machine in GameUserSettings.ini, `[DeadIron.HotBar]`). Tab or Esc shuts it |
| **Left mouse** | With empty hands, pick up the thing you look at; carrying, put it down where the orange square shows (unless something you look at uses the click: `TakeWorkPress`; Docs/Gear.md) |
| **G** | Put down what you carry, at the square |
| **Mouse wheel** | Carrying: the square further / nearer |
| **Q** | Put what you carry in your pack (if it fits) |

## For other areas

- Add your things as rows in `Data/Kit/items.json` in your own pull request: `id`, `name`, `category`
  (tool, supply, equipment, part, kit), `size`, `kg`, optionally `density` and `capacity` (a can), `owner`,
  and `actor` (a class path such as `/Script/DeadIron.DIPlank`) for a thing that subclasses `ADIKitItem`.
- `ADIKitItem` host hooks: `OnTaken(APawn*)`, `OnLaid(const FTransform&)`, `OnFitted(AActor*, FName Spot)`;
  `BuildShape()` to draw your own model. `ADIKitItem::SpawnKind(World, Kind, Transform, Amount)` makes one.
- `UDIKitComponent::Of(Pawn)`: `InHand()` (a tool's id or None), `Carrying()`, `HandsEmpty()`,
  `HandsBusyWith()`. On the host: `HostTake`, `HostDropCarried`, `HostReleaseCarried` (the thing has gone
  somewhere else: fitted, used up), `HostSetTool`, `SetHandsBusy(By)` / `ClearHandsBusy(By)` and the
  `BusyLetGo` delegate (key 1 while busy).
- Pointing: an area whose hands work on something nearer than a truck part calls `ClaimAim(Dist, By)` on
  the owner's machine each frame (tick in `TG_PrePhysics`); the workshop leaves anything nearer to it.
- The workshop's hands take their tool from the kit (spanner, screwdriver, jack, blaster, primerGun,
  sprayGun; anything else in hand and they do nothing), and mark the hands busy (`workshop`) while
  they carry a part or push the crane.

Console (host): `DI.Give <kind> [amount]` puts a thing in your hands, or a tool in hand.

## The penetrating oil can's spray

The person, 1 Dec 2026: "penetrating oil needs to squirt oil from the nozzle and make a sound". With the
oil can (`oilcan`) in hand, left mouse held anywhere (no menu or pack open, not sat in a truck) squirts it:
`UDIKitComponent` keeps `bSquirt` (the owner's machine says, `ServerSetSquirt`, replicated to the others,
the host clears it if the can isn't in hand) and every machine but a dedicated server shows it through
`Kit/DIOilSquirt`:

- a thin amber jet (`Sim/Jet/Jet`, `EJet::Oil`: narrow, slower than grit, drooping under gravity,
  sticking where it lands, a little mist), drawn by `Jet/ADIJetFx`, from the in-hand mesh's `Nozzle`
  socket (the straw's end: `Tools/tools/blender_hand_tools.py` writes it into `Data/Tools/tools.json`;
  a mesh imported before that uses the straw's end from its bounds), along the player's aim;
- its sounds, new layers of their own (`Tools/workshop/make_oil_sounds.py`, `Data/Sounds/Workshop`):
  `oil_squirt_on_0` (the actuator's click), `oil_squirt_0` looped while held, `oil_squirt_off_0`.

What the oil does (the stop lever, a wheel's studs) is still the fix and machine hands'. Checked by
SimTest/Jet (the oil jet) and fix_test steps `squirt` and `squirt-stops`.
