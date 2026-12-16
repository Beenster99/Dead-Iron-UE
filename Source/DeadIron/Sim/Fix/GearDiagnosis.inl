// RUNNING GEAR DIAGNOSES (D4, Docs/RunningGear.md): for each of GearFaults.inl's faults, what she does, what it
// is, and the steps to put it right, as Diagnosis.h's rows. Each is a "## " heading in its help topic
// (Data/Help/Topics/diagnose-charging, diagnose-clutch-gearbox, diagnose-axles, diagnose-brakes,
// diagnose-steering). Included at the end of Diagnosis.cpp (not built on its own).
namespace DeadIronFix
{
namespace GearDiagnosisDetail
{
void AddGearDiagnoses(std::vector<Diagnosis>& L)
{
	// ---- charging and lamps ----
	L.push_back({"wornDynamo", "Worn dynamo", "diagnose-charging", 70,
		"Her batteries keep going flat; running, the meter on her batteries reads no more than standing.",
		"Her dynamo's brushes are worn out: it charges nothing.",
		{"Run her at a fast idle and put the multimeter on her battery terminals: about the same as with her stopped, not the 27 V or so of a charge.",
			"Put the test lamp on the dynamo's output terminal, running: it stays dark (the dynamo makes nothing).",
			"Order a new dynamo (engine fittings) from the parts book. Bonnet open: unbolt the old one with the torque wrench and fit the new one."}});
	L.push_back({"deadRegulator", "Dead regulator", "diagnose-charging", 71,
		"Her batteries keep going flat; running, the meter reads no charge, yet the dynamo's own terminal lights the test lamp.",
		"Her regulator (the control box on the bulkhead) has failed: the dynamo makes power but none of it reaches the batteries.",
		{"Running, the multimeter on her batteries reads no more than standing.",
			"The test lamp on the dynamo's terminal lights: the dynamo is good, so the fault is after it.",
			"Order a new regulator from the parts book. Bonnet open: undo its two screws, lift it off, fit the new one."}});
	L.push_back({"overcharging", "Overcharging regulator", "diagnose-charging", 72,
		"Running, the meter on her batteries reads well over 28 V; her batteries smell of acid and hold less and less.",
		"Her regulator's points have stuck: the dynamo charges flat out and boils her batteries.",
		{"Run her and put the multimeter on her battery terminals: well over 28 V.",
			"Order a new regulator from the parts book and fit it (bonnet open, two screws).",
			"Her batteries may be spent by now: if she still won't hold a charge, fit a fresh pair."}});
	L.push_back({"blownFuse", "Blown lamp fuse", "diagnose-charging", 73,
		"Switch her lamps on: both headlamps dark, though everything else works.",
		"The fuse for her head and tail lamps has blown.",
		{"Lamps on: both dark. (One dark and one lit is a bulb, not this.)",
			"Open the fuse box on the bulkhead and put the test lamp across each fuse with the lamps switched on: the lamp fuse lights the test lamp on one side only.",
			"Take the blown fuse out of its clips and put a new one in (from the parts book; carry a few)."}});
	L.push_back({"deadBulb", "Dead headlamp bulb", "diagnose-charging", 74,
		"Lamps on: one headlamp lit, the other dark.",
		"That headlamp's bulb has gone.",
		{"Lamps on, walk round her front: one lamp is dark.",
			"Take the dark lamp off its screws, take the bulb out and look: its filament is broken. (The test lamp on the lamp's wire lights: the power gets there.)",
			"Fit a new bulb (from the parts book) and put the lamp back on."}});
	L.push_back({"badEarth", "Corroded earth strap", "diagnose-charging", 75,
		"Dim, yellow lamps, a sluggish crank though her batteries are charged, and a poor charge running.",
		"The braided strap that earths her engine to the frame is corroded through.",
		{"The multimeter on her batteries standing reads a good 24 V or more, yet she cranks slowly and the lamps are dim.",
			"Look at the earth strap from her engine to the frame: green and white with corrosion, its braid broken.",
			"Order a new earth strap from the parts book, unbolt the old one at both ends and fit the new one."}});
	// ---- clutch and gearbox ----
	L.push_back({"stuckClutch", "Clutch stuck to the flywheel", "diagnose-clutch-gearbox", 80,
		"After standing: put in gear she lurches off at once, and whenever she stops in gear she stalls.",
		"Her clutch plate has rusted to the flywheel. It frees with a jolt if you drive against the brakes.",
		{"Start her in neutral. Hold the brake hard (or the handbrake on), put her in first and give her plenty of revs for a few seconds.",
			"With a bang the plate lets go of the flywheel. She stops lurching, and the clutch frees as it should.",
			"If it won't free: a new clutch from the parts book (gearbox off first, clutch off the flywheel)."}});
	L.push_back({"slippingClutch", "Slipping clutch", "diagnose-clutch-gearbox", 81,
		"Under load the revs rise but she doesn't pick up speed; on a hill or a pull she just roars.",
		"Her clutch plate is worn thin and slips.",
		{"The stall test: on the flat, handbrake on and the foot brake hard, put her in top gear and bring the revs up: a sound clutch stalls her, a slipping one lets the engine keep running.",
			"Order a new clutch from the parts book.",
			"Take the gearbox off (it's heavy: the engine crane or the hoist), then the clutch off the flywheel, fit the new one and put the gearbox back."}});
	L.push_back({"wornReleaseBearing", "Worn clutch release bearing", "diagnose-clutch-gearbox", 82,
		"A rumbling squeal from between engine and gearbox while she runs with the clutch out; it stops when the clutch goes in.",
		"Her clutch release bearing is worn out.",
		{"Listen in neutral, then at a standstill in gear with the brake on (the clutch out): the squeal is only there with the clutch out.",
			"The listening rod on the bellhousing finds it, loudest there.",
			"Order a new release bearing. Gearbox off, the old bearing off its fork, the new one on, gearbox back."}});
	L.push_back({"lowGearboxOil", "Gearbox low on oil", "diagnose-clutch-gearbox", 83,
		"A whine from the gearbox in every gear, rising with her speed.",
		"Her gearbox is low on oil.",
		{"Under her: take out the gearbox's level plug with the torque wrench and feel inside: no oil at the bottom of the hole.",
			"Pour gear oil in from a can of gear oil until it runs out of the level hole, then put the plug back.",
			"Look under her for where it went: wet patches or drips under the gearbox mean a leak."}});
	L.push_back({"wornSynchro", "Worn synchromesh", "diagnose-clutch-gearbox", 84,
		"The gears crunch going in on the move, and she jumps out of gear when you lift off.",
		"The synchromesh rings in her gearbox are worn. Driven low on oil, they wear faster.",
		{"Drive and change up and down: a crunch going in. Lift off downhill: she pops out of gear.",
			"Dip the gearbox at its level plug: if it is low, top it up, but the damage is done.",
			"Order a new gearbox from the parts book and swap it with the engine crane or the hoist. Until then, hold the lever in gear downhill."}});
	// (V3 M7, Docs/V3.md: the research pilot's.)
	L.push_back({"bentTransferLinkage", "Bent range linkage", "diagnose-clutch-gearbox", 79,
		"The range lever or the front drive lever stops short and won't go in: no low range, no front drive, though high range drives as it should.",
		"The linkage from her range and front drive levers down to the transfer box is bent (a knock from underneath, a rock off the track).",
		{"Stopped, running, clutch down: move the range lever to low, then the front drive lever in. Each stops short of its notch and she won't take it.",
			"Under her, look along the rods from the levers to the transfer box on the back of her gearbox: one is kinked.",
			"Order a new gearbox from the parts book (her transfer box and its linkage come on it) and swap it with the engine crane or the hoist. Until then, keep her out of deep mud: she has only her rear wheels, in high range."}});
	// ---- axles and propeller shafts ----
	L.push_back({"wornJoint", "Worn universal joint", "diagnose-axles", 85,
		"A clunk underneath each time you go on or off the throttle, and a vibration at speed.",
		"A universal joint on a propeller shaft is worn.",
		{"Under her, in neutral with the handbrake off: take hold of the propeller shaft by the joint and twist it back and forth: a worn joint has play and clunks.",
			"Order a new universal joint from the parts book.",
			"Undo the joint's flange bolts with the torque wrench, take the old joint off and fit the new one."}});
	L.push_back({"bentPropShaft", "Bent propeller shaft", "diagnose-axles", 78,
		"A vibration through her that rises with her road speed, not the revs, and no clunk on and off the throttle.",
		"A propeller shaft is bent out of true, so it whirls as it turns.",
		{"Jack her rear wheels clear, start her and put her in first: watch the rear propeller shaft turn. A bent one wobbles along its length; a true one is a blur.",
			"Twist the shaft by hand at its joints: no play (a clunk would be a worn joint, not this).",
			"Order a new propeller shaft from the parts book. Undo its flange bolts at each end with the torque wrench and fit the new one."}});
	L.push_back({"rumblingBearing", "Worn wheel bearing", "diagnose-axles", 86,
		"A rumble that rises with her road speed, not the revs; one hub is hot after a run.",
		"One wheel's bearing is worn out.",
		{"After a run, feel each hub (or put the thermometer on it): one is much hotter than the rest.",
			"Jack that wheel off the ground. Take it top and bottom and rock it: it moves on the hub. Spin it by hand and listen (the listening rod on the hub): it rumbles.",
			"Order a new wheel bearing. Wheel off, brake drum off, the old bearing out, the new one in, drum and wheel back."}});
	L.push_back({"lowAxleOil", "Axle low on oil", "diagnose-axles", 87,
		"A whine from the back axle rising with her road speed, worst when you lift off.",
		"Her rear axle is low on oil.",
		{"Under her: take out the rear axle's filler plug with the torque wrench and feel inside: no oil up to the hole.",
			"Pour gear oil in from a can of gear oil until it runs out of the filler hole, then put the plug back.",
			"Look at the inside of each rear wheel for oil: a wet backplate means a leaking half shaft seal."}});
	L.push_back({"brokenHalfShaft", "Broken half shaft", "diagnose-axles", 88,
		"The engine pulls, she goes into gear, and she doesn't move (or only with the diff locked); there was a bang.",
		"A rear half shaft has snapped inside the axle.",
		{"Jack the rear off the ground, start her and put her in gear: the propeller shaft turns but the rear wheels don't (one may spin backwards).",
			"Lock the diff: one rear wheel now turns, the broken side doesn't.",
			"Order a new half shaft. Wheel off, drum off, draw the broken shaft out of the axle (and the broken end), slide the new one in, drum and wheel back."}});
	L.push_back({"leakingAxleSeal", "Leaking half shaft seal", "diagnose-axles", 89,
		"Oil dripping from inside one rear wheel; the axle's oil falls, and that wheel's brake gets weaker.",
		"The oil seal on that rear half shaft leaks: gear oil runs out of the axle onto the brake.",
		{"Look at the inside of each rear wheel: one backplate and tyre wall is wet with oil, and it drips there.",
			"Order a new half shaft (it comes with its seal) and, if the shoes are wet, new brake shoes for that wheel.",
			"Wheel off, drum off, the old half shaft out and the new one in, new shoes if they're oily, drum and wheel back, then top the axle up with gear oil."}});
	// (The Morvern Gunner's, Docs/NewVehicles.md N2b. Order 130: past every engine fault's place, 26-129.)
	L.push_back({"stuckDiffLock", "Diff lock stuck in", "diagnose-axles", 130,
		"She scrubs and hops round tight turns on firm ground, the steering fights back, and her rear tyres wear fast, though the diff lock switch is off.",
		"Her rear diff lock is stuck in: its spring no longer frees the two rear wheels.",
		{"Running, the diff lock switch off: drive her slowly round on full lock on firm ground. The rear wheels scrub and hop.",
			"Order a new rear axle from the parts book and fit it with the jack under the axle. Until then, keep her on soft ground and take bends wide."}});
	// ---- brakes ----
	L.push_back({"wornShoes", "Worn brake shoes", "diagnose-brakes", 90,
		"Weak brakes, and a grinding as she stops.",
		"The brake shoes on one axle are worn down to their rivets.",
		{"Brake hard on the flat: she takes a long way to stop, grinding.",
			"Jack a wheel, take it off and take the brake drum off: the shoes' linings are thin, the rivets showing, the drum scored.",
			"Order new brake shoes for both wheels on that axle, and fit them with the drums off."}});
	L.push_back({"seizedShoe", "Seized brake shoe", "diagnose-brakes", 91,
		"She drags as if a brake were on, pulls to one side, and one drum is hot after a short run.",
		"A brake shoe has seized on in its drum. It won't wear free.",
		{"After a short run, feel each drum (or put the thermometer on it): one is much hotter.",
			"Jack that wheel and try to turn it by hand: it's tight.",
			"Order new brake shoes for that wheel. Wheel off, drum off, the seized shoes out, the new ones in."}});
	L.push_back({"oilyShoes", "Oily brake shoes", "diagnose-brakes", 92,
		"One rear brake hardly bites: she pulls away from that side as she stops.",
		"That wheel's brake shoes are soaked in gear oil (a half shaft seal leaks or has leaked).",
		{"Jack that wheel, take it off and the drum off: the shoes are black and wet with oil.",
			"If the half shaft seal still leaks, fix it first (a new half shaft), or the new shoes go the same way.",
			"Order new brake shoes for that wheel and fit them."}});
	L.push_back({"brakeFluidLeak", "Brake fluid leak", "diagnose-brakes", 93,
		"The brake fluid in the master cylinder goes down; the pedal gets softer and goes to the floor; a clear, oily drip by one wheel.",
		"A flexible brake hose has perished and weeps fluid at its wheel.",
		{"Bonnet open: look into the master cylinder's reservoir: the level is low.",
			"Look at each wheel's flexible hose: one is wet, cracked and drips (more with someone on the pedal).",
			"Order a new brake hose for that wheel and fit it (it's under her, beside the wheel). Top the reservoir up with brake fluid and bleed her brakes."}});
	L.push_back({"airInBrakes", "Air in the brakes", "diagnose-brakes", 94,
		"A soft, spongy pedal and weak brakes, but no fluid lost.",
		"Air has got into her brake pipes.",
		{"Press the pedal in the cab: it sinks softly and comes up harder if you pump it.",
			"The reservoir is full and no hose is wet, so it's air, not a leak.",
			"Bleed her: brake fluid in hand at the master cylinder, hold Left mouse to pump fluid through until it comes without bubbles. Keep the reservoir topped up."}});
	// (V3 M7b: the Surveyor III's air-assisted brakes.)
	L.push_back({"weakAirCompressor", "Tired brake air compressor", "diagnose-brakes", 76,
		"After a start the AIR gauge creeps up far slower than it should, and till it gets there the pedal is heavy and she stops weakly.",
		"Her brake air compressor (on the side of her engine, driven by it) is worn: it pumps a fraction of the air it should.",
		{"Start her with the gauge low and hold a fast idle on the hand throttle: a sound compressor has the gauge at 120 and the governor cutting out inside two minutes. A tired one is still creeping up.",
			"Stop her with the gauge up and leave her two minutes: it holds (no leak), so it's the pump, not the line.",
			"Order a new air compressor from the parts book. Bonnet open: undo its bolts with the torque wrench, lift it off the side of her engine and fit the new one."}});
	L.push_back({"leakingBrakeAirLine", "Leaking brake air line", "diagnose-brakes", 77,
		"A hiss from under her cab; the AIR gauge is slow to build and falls fast once she stops, and her brakes are weak.",
		"Her brake air line is cracked at a union, so the air leaks out as fast as the compressor puts it in.",
		{"Stop her with the gauge up and leave her two minutes, foot off the brake: the gauge falls.",
			"Run her and put the listening rod on the air line under her cab, and on the reservoir: it hisses at the cracked union.",
			"Order a new brake air line from the parts book, undo its unions with the spanner and fit the new one."}});
	// ---- steering and suspension ----
	L.push_back({"wornTrackRodEnd", "Worn track rod end", "diagnose-steering", 95,
		"Free play in the steering: she wanders on the road and knocks over bumps.",
		"A ball joint at one end of her track rod is worn.",
		{"With a mate rocking the steering wheel to and fro, watch each end of the track rod: one ball joint moves in its socket before the arm does.",
			"Order a new track rod end from the parts book (left or right).",
			"Under her front: undo the joint's nut with the torque wrench, take the old end off the rod and screw the new one on."}});
	L.push_back({"wornSteeringBox", "Worn steering box", "diagnose-steering", 96,
		"A lot of free play: the steering wheel turns a good way before the road wheels move, and she wanders.",
		"Her steering box is worn.",
		{"With a mate rocking the steering wheel, watch the box's drop arm: the column turns well before the arm moves. Both track rod ends are tight.",
			"Order a new steering box from the parts book.",
			"Bonnet open: unbolt the box from the frame with the torque wrench and fit the new one."}});
	L.push_back({"brokenLeaf", "Broken spring leaf", "diagnose-steering", 97,
		"One corner sits low, she leans that way, and that corner thumps over rough ground.",
		"A leaf in that corner's road spring has broken.",
		{"On the flat, measure the height of each wheel arch from the ground with the tape measure: one corner is well down on the others.",
			"Look along that spring: a leaf is cracked through near the axle.",
			"Order a new spring for that corner. Jack her frame up, take the wheel off, undo the U-bolts and the eye pins, swap the spring."}});
	L.push_back({"leakingDamper", "Leaking damper", "diagnose-steering", 98,
		"That corner bounces on after a bump instead of settling.",
		"That corner's damper (shock absorber) has lost its oil.",
		{"The bounce test: push down hard on each corner and let go: a sound one comes up and stops, the bad one bounces two or three times.",
			"Look at the damper by that wheel: its body is wet with oil.",
			"Order a new damper, undo its two mounting bolts with the torque wrench and fit the new one."}});
	L.push_back({"wornShackle", "Worn spring shackle", "diagnose-steering", 99,
		"A clunk from one corner over bumps.",
		"The shackle at the back of that corner's spring is worn in its pins and bushes.",
		{"Jack that corner up by the frame and watch the spring's rear eye as the wheel comes off the ground: it drops and shifts in the shackle.",
			"Order a new shackle from the parts book.",
			"With the frame on the jack, undo the shackle's pins with the torque wrench and fit the new one."}});
}
} // namespace GearDiagnosisDetail
} // namespace DeadIronFix
