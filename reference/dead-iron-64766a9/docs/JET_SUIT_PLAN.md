# The jet suit (owner, 27 Nov 2026)

The owner: "a jetpack that the player can put on. A transportable one that they can put in the back of a scout or a truck ... the same principle as the Gravity Industries one: some small radio-controlled jet engines ... triggers to control how much throttle, and you use the position, the vector of your arms, to control where you go ... Fuel consumption should be a little bit more than the actual one. Like the endurance."

Our own design, no maker's name: **the Ardvreck jet suit**. A back unit with two small turbines and a 14 litre tank, and a pod on each forearm with two more. It burns diesel, so it is filled from the jerry can.

## What is modelled

- **The pilot is a point mass** standing upright: 80 kg of pilot, 28 kg of suit dry, and the fuel (0.84 kg a litre). The body is not tipped by the thrust: in VR your own body is the attitude, and tipping the view would make you ill. That is a comfort choice, and it is the one place this suit is easier than the real one.
- **Six turbines in three groups** (left arm, right arm, back). Each group's spool `N` (0..1 of full speed) follows its throttle with lag: `tauUp` going up and `tauDown` coming down (a small turbine takes about two seconds from idle to full). Thrust goes as `(N² - idle²) / (1 - idle²)` of full, plus a little at idle. Lit up, the turbines take `startFor` seconds to reach idle. With the fuel gone they flame out and run down.
- **Throttle:** the left trigger is the left arm's, the right trigger the right arm's. The back follows the mean of the two, as the real suit's does.
- **Vectoring:** an arm pod's thrust is along your forearm, toward the elbow, so its exhaust points where your hand points. Arms straight down, you go up. Swing your hands back and you go forward; out to one side and you go the other way. In VR the exhaust comes out of the front of your fist, along the forearm past the knuckles (`aimTilt` 90 from the controller's pointing: owner, 28 Nov 2026); the back's thrust is straight up.
- **Turning by thrust vectoring** (owner, 28 Nov 2026: "point one forward, one back, and twist"): each arm's thrust acts where that hand is, so opposite sideways pushes twist you about the vertical, against a yaw inertia and damping (`CONFIG.jetSuit.yaw`), in the air only. VR only: on desktop both arms swing together.
- **Air:** drag `½ ρ CdA v²`, with a bigger area sideways than up or down. Gravity is the walking jump's, 9.81.
- **Endurance (the owner's "a little bit more"):** about **8 minutes of hovering** on a full tank, against the real suit's 3 to 5. Full thrust burns `burn` litres a minute, idle `idleBurn` of that.
- **The ground:** you land when your feet meet it. A landing faster than `hardLanding` m/s is said; flying into a tree trunk pushes you off it.

## Data and where it lives

- Numbers: `CONFIG.jetSuit` (`src/config.ts`), with a comment each.
- **The flight** (`src/jetsuit/flight.ts`): plain numbers, no drawing, stepped by the game of whoever wears it, like the drone. Your body is yours: the host does not step it. `tests/jetSuit.test.ts` flies it in Node.
- **The suit as a thing** (`ItemKind` `jetsuit`, category equipment, large): its fuel is `ItemState.amount` (litres). Since change set 292 (owner, 28 Nov 2026) it is bought off the barn's shelves (`CONFIG.shop.kit.jetsuit`) and stowed on any vehicle as other equipment is; no truck goes out with one. Worn, it is `place: 'worn'`, `holder` you.
- **Intents:** `suitWear` (value 1 put on one lying on the ground, 0 take off and set down at `args` x, z, yaw), `suitBurn` (litres burnt, sent about once a second while lit), `suitPour` (`ref` `suit|can`: diesel from a jerry can into it, lying on the ground or in your other hand).
- **Pose:** `PlayerPose.jet` [left, right, back] spools, so everyone sees your flames.
- **Drawing** (`src/view/jetSuitView.ts`): the worn suit for each player wearing one: the back unit (one merged mesh), two arm pods (one each, they move with the hands) and three flames (one shared glowing material). Six draw calls a worn suit, none when nobody wears one. The suit lying or stowed is one more mesh in `view/itemsView.ts`.
- **Controller** (change set 293, owner): either trigger is both arms' throttle, the left stick swings the arms (`desk.padArmRate`), the right stick looks, LB + X lights and shuts down, B takes it off.
- **Sound** (change set 292; `src/audio/jetSuitProcessor.js`, `src/audio/jetSuitAudio.ts`, `CONFIG.jetSuit.sound`): computed, as small model-aircraft turbines make it (the owner's choice over recordings): shaft howl, blade whine, the jet's roar as eddy grains, the flame's flicker, the starter and the light-off.
- **Hands** (`src/app/jetSuitHands.ts`): putting on, lighting up, the throttles and the arms, the readout.

## Controls

**VR.** Set the suit down on the ground. A hand on it and the trigger: it is on. The start switch is on top of your left forearm pod: touch it with your right hand and pull the trigger to light up (again to shut down). The triggers are the throttles. Point your hands where you want the exhaust to go. On the ground with it shut down and the turbines stopped, the same switch held for a second takes the suit off and sets it down at your feet. A card over your left fist (worn, on foot) shows the fuel and says all this as it applies.

**Desktop.** Set the suit down on the ground, look at it and left click: it is on (X picks it up). Worn and shut down on the ground, Q takes it off and sets it down in front of you. Worn, X lights it up or shuts it down. Space and C hold the throttle up and down (it stays where you leave it), W A S D swing both arms (back to go forward, and so on), the mouse turns you. A controller: the triggers are the throttles, the left stick the arms.

**Test hook.** `app.jetSim(seconds, throttle, armsX, armsZ)` flies you that long at once, on a fixed step, from where you stand, and returns where you got to, your speed and the fuel left.

## Not in this piece

- Collisions with buildings and trucks in the air (the ground and tree trunks only).
- Damage to the pilot: there is none in the game.
