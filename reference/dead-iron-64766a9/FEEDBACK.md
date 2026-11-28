# FEEDBACK

The owner's playtest notes, newest first. Each run starts by reading this.

## 23 Nov 2026
- "The tank still steers bad, so get rid of the tiller steering and implement the two levers steering. And when you use mouse and keyboard or controller to steer, then it obviously just needs to move the levers in the appropriate way." (Change set 220: two sprung steering levers, each slowing its own track; the keys and sticks move them.)

## 22 Nov 2026
- "Make the help at the bottom of the screen better, ie contextual control help based on keyboard or controller in use." (Change set 239.)
- "Selecting things is always tricky with selecting things behind what I want to pick always being possible ... pick the thing you are looking at and can see." (Change set 180.)
- "Crouch should be default as a toggle." (Change set 179.)
- "My friend wants configurable key mapping for his special needs. Add it as something somewhere in the settings menu." (Change set 178.) Also: the outside camera's up and down "feels wrong", then "scratch that ... I think it's okay" (left as it is).
- "An inclinometer for roll and pitch as an instrument inside the cab ... a HUD ... for the non-VR players ... gear, speed, RPM, pitch, roll ... it's just a tiny bit of text down the bottom." Then: "that HUD should only be for when you're in external view." (Change set 172.)
- "More controls on the Xbox controller ... modifiers, just like Farming Simulator ... start the engine might be like left bumper and A ... keep the basic layout as it is from GTA ... start the engine, lights ... horn." Then: teleport "only teleports when you're not inside a vehicle ... left bumper and then left and right on the D-pad, and that frees up the D-pad for other more important things like windscreen wipers, lights, horn". (Change set 171.)
- "UX clean up and refactor." Then: "I had asked for a few things in other chats that got lost along the way, i.e. inventory with sizes and graphical UX, and a controls clean up and a menu with settings and debug and yard options." (Change set 160: the controls and the menu. The inventory with sizes and pictures is the next piece: docs/CONTROLS_PLAN.md 11 to 15.)

## 21 Nov 2026
- VR: "I can't get onto the bed of the truck ... I want to put it in the bed." (Change set 159: A beside a bed lands you on it.)
- "Add some straps we can take from the low loader and put on the wheels of the transported truck." (Change set 155.)
- On the controls plan: "it looks like an improvement"; the rarely used things (call the mechanic, settings, anything for a debug menu) should go on a menu opened by the left Quest controller's menu button. (Added to docs/CONTROLS_PLAN.md; not built.)
- "Do it for the loader and the trailer transporter now here": physics all the way up the ramps of the Carrier and the Sixty, instead of rails. (Change set 154.)
- A picture of a restored panel with black patches: "I tried hammering, welding, but they didn't disappear." (Change set 153: they are holes rusted through; the welder now patches a hand-sized area, and the prompt counts what is left.)
- "You pick it up with the left mouse button and then you press the left mouse button again to use it ... the right click puts it down ... anywhere." (Change set 151.)
- "I couldn't open the boot" of the Scout. (Change set 152.)
- The rescuing truck's hook went on the casualty's winch: tow on her towing eyes instead (no bridle: perhaps a bridle as kit to buy later). (Change set 150.)
- "No scroll bar appears on the home page on Quest." (Change set 149.)
- "I don't see the nuts ... to undo for the injectors." (Change set 147: each injector's nut ringed and undone with the spanner.)
- A six-wheeler half up the low trailer: "Can't winch it on more than this, the winch stopped." (Change set 148: decks took four-wheelers only.)
- "When the menu is open with the N key, you should be able to just use the mouse to pick things." (Change set 145.)
- The Ranger's bonnet "should be a double hinged bonnet": a second click folds that half up about the centre hinge. (Change set 146.)
- Pictures: a jack still in the hand after letting go. (Change set 144: its model stayed on the camera once the jack was put back on the shelves; change set 143: a let-go missed while the right button is held.)
- "Everything I pick up still sticks in my hands ... the recovery gear ... on desktop." (Change sets 143 and 144.)
- "Change the way non-VR players interact with everything": the boat game's elastic grabby hands; hold the mouse (a controller's RT on foot) to grab, let go to drop. (Change set 139.)
- Handbrake too far back in the big cabs; shelf gear sticks in the VR hand with no way to put it back; "a good remapping of controls ... a plan"; the gear to look like the real thing (the jack: a handle). (Change set 137; the plan is docs/CONTROLS_PLAN.md.)
- The inventory: slots by size and weight; a utility belt of hand tools; one 20 l can carried at a time, big things go into the truck's storage; the inventory graphical, pictures of the models. (Planned: docs/CONTROLS_PLAN.md.)
- Space just a jump, and jump up onto things; the help screen too long; keys more standard, as popular games (V or C for the view, not O).
- "The things in the shelves ... needs better labeling. I can't tell what's what. And I couldn't figure out how to get a jack ... the player doesn't seem to have a crouch or a jump ... you can move the tag button to one of the joysticks." Then: "make sure you put in a crouch as well." (Change set 136: shelf tags; jacks on the shelves; a jump; a VR stick crouch beside the existing ones; the VR pointer on the right stick held in.)
- "Can you also add front and back diff lock? When the diff lock is used on the scouts, it should lock front and back because they need to be able to get places." (Change set 135: `diffLock.front`, on for the Scout.)
- "If I spawn in a brand new tank, it overheats very quickly ... it says the radiator's boiled." (Fixed, change set 134: she had a truck's radiator; she has her own now.)

## 21 Nov 2026
- (Run 4, H3) "The coupling should work based on proximity. So if you're close enough, the coupling just goes on." (Done: the trailer couples herself when a truck's tow hook comes within `trailer.reach` of her bar's eye, ahead of her, the truck going slowly; the button now only lets her go.)

## 20 Nov 2026
- (Run 4, H1) "Tank turns too slowly." (`track.steerRatio` 70 to 40: a full turn on the spot in about 9 s at 1800 rpm, where it took 17; about 27 s at tick-over. Her turning goes by engine speed: more revs turn her faster.)
- (P1) "barn works, starter swap works, start piece 2". Before that: "no barn to buy things"; "just need a shop and space for parts and trucks on every map" (fixed, change set 108).
- "Something that's been forgotten in the specification is the ability to spray Easy Start into the carburetor or the air intake, which seems to be a key part of starting old vehicles." (Planned into P3 as **starting spray**: "Easy Start" is a real product's name, so the game's can is its own.)
- Check in regularly so I can test; don't do a whole big task in one go (I had a bad experience when the whole task was attempted at once).
