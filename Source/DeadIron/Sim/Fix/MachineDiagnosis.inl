// SPECIAL MACHINES' DIAGNOSES (fault-finding stage D5), part of Diagnoses() (included by Diagnosis.cpp,
// so nothing is added to any build list). Every one has its "## " heading in diagnose-machines.md
// (SimTest/Fix/diagnosis_test). The hands named here are Fix/DIMachineHands (Docs/Diagnosis.md
// "Special machines (D5)"): look at a place with nothing in hand for the test, hold a tool or a spare to work it.

void AddMachineDiagnoses(std::vector<Diagnosis>& L)
{
	// (A tracked kind's five track faults had rows here, and headings in the help, until the Thane went: 14 Dec 2026.)
	// ---- the winch and its power take-off ----
	L.push_back({"shearedWinchPin", "Sheared winch shear pin", "diagnose-machines", 510,
		"Her engine runs and the winch lever is worked, but the drum doesn't turn.",
		"Her winch's shear pin has sheared, as it is meant to before the drum breaks.",
		{"Work the winch lever with her engine running, and look under her at the PTO shaft: it spins.",
			"Look at the winch drum: it stands still. Between the two is the shear pin.",
			"Buy a winch shear pin from the parts book, carry it to her winch and left click to fit it."}});
	L.push_back({"wornPtoSelector", "Worn PTO selector", "diagnose-machines", 511,
		"Her engine runs and the winch lever is worked, but nothing turns: not the drum, not the shaft under her.",
		"Her power take-off's selector fork is worn: it never engages.",
		{"Work the winch lever with her engine running, and look under her at the PTO shaft: it stands still.",
			"Buy a PTO selector fork from the parts book, carry it under her to the power take-off and left click to fit it."}});
	L.push_back({"wornWinchClutch", "Slipping winch clutch", "diagnose-machines", 512,
		"Winching a stuck truck, the drum squeals and slips round long before the cable is really pulling.",
		"Her winch's safety clutch is worn.",
		{"Look along her winch cable with empty hands: it's sound, no broken strands.",
			"Buy a winch safety clutch from the parts book, carry it to her winch and left click to fit it."}});
	L.push_back({"frayedWinchCable", "Frayed winch cable", "diagnose-machines", 513,
		"Winching, the cable stretches and pings, and gives long before the winch is pulling its rating.",
		"Her winch cable is frayed: broken strands stand out of it.",
		{"Pay the cable out and look along it with empty hands: broken strands stand out like whiskers.",
			"Buy a coil of winch cable from the parts book, carry it to her winch and left click to wind it on."}});
	L.push_back({"burntWinchSolenoid", "Burnt winch solenoid", "diagnose-machines", 514,
		"Her electric winch's control clicks, but the motor never turns.",
		"The electric winch's solenoid pack is burnt.",
		{"Check her batteries with the multimeter: if they are good, it's the solenoid.",
			"Buy a winch solenoid pack from the parts book, carry it to her winch and left click to fit it."}});
	// ---- cranes and legs ----
	L.push_back({"leakingCraneRam", "Leaking crane ram", "diagnose-machines", 520,
		"With a load on her crane's hook, the boom creeps down by itself.",
		"Her crane's ram seals leak.",
		{"Look at the crane's ram with empty hands: its rod is wet with hydraulic oil.",
			"Buy a crane ram seal kit from the parts book, carry it to the crane and left click to fit it."}});
	L.push_back({"wornCranePump", "Worn crane pump", "diagnose-machines", 521,
		"Her crane whines and stalls with a load it should lift easily.",
		"Her crane's hydraulic pump is worn: it lifts only about half its rating.",
		{"Look at the crane's ram with empty hands: it's dry, so the seals are sound.",
			"Buy a crane hydraulic pump from the parts book, carry it to the crane and left click to fit it."}});
	L.push_back({"stuckLegValve", "Stuck leg valve", "diagnose-machines", 522,
		"Her stabiliser legs stay up when her crane's remote is taken, so the crane lifts only half.",
		"Her legs' control valve is stuck.",
		{"Take the crane's remote from its cradle and watch the legs: they don't move.",
			"Buy a leg control valve from the parts book, carry it to the legs and left click to fit it."}});
	// ---- trailers ----
	L.push_back({"wornTowEye", "Worn towing eye", "diagnose-machines", 530,
		"A clunk from the coupling every time she pulls away or stops with the trailer on.",
		"The trailer's towing eye is worn oval.",
		{"Coupled up, look at the trailer's coupling with empty hands: the drawbar clunks back and forth on its pin.",
			"Buy a towing eye from the parts book, carry it to the coupling and left click to fit it."}});
	L.push_back({"corrodedTrailerPlug", "Corroded trailer plug", "diagnose-machines", 531,
		"The trailer's lamps stay dark whatever her tug's switches do; the tug's own lamps work.",
		"The trailer's lighting plug is corroded.",
		{"Look at the trailer's plug with empty hands: its pins are crusted green.",
			"Buy a seven-pin trailer plug from the parts book, carry it to the coupling and left click to fit it."}});
	// ---- fitted upgrades ----
	L.push_back({"leakingAirLine", "Leaking air line", "diagnose-machines", 540,
		"A hiss with her engine running; the air horns are weak and the tyre pressure kit won't pump up.",
		"The compressor's palm coupling is split.",
		{"With her engine running, listen at the compressor: the hiss is at the palm coupling.",
			"Buy an air line palm coupling from the parts book, carry it to the compressor and left click to fit it."}});
	L.push_back({"blownKitFuse", "Blown lamp kit fuse", "diagnose-machines", 541,
		"Her added lamps stay dark on their switch, though her own lamps work.",
		"A lamp kit's in-line fuse has blown.",
		{"Look at the dark lamp kit with empty hands: its fuse holder's glass is blackened.",
			"Buy an in-line fuse holder from the parts book, carry it to the lamp kit and left click to fit it."}});
}
