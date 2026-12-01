// SPECIAL MACHINES' FAULTS (fault-finding stage D5), part of Faults() (included by Faults.cpp, inside
// FaultsDetail, so nothing is added to any build list). What each does is Sim/Fix/MachineRules.h; the
// board's charts are Data/Diagnosis/machines.json; the help, Data/Help/Topics/diagnose-machines.md.
//
// The tracks' own three (thrown, broken, a seized road wheel) are Dead Iron's, in Faults.cpp. These are
// the rest. A fault on a fitted upgrade (a crane's, its legs', the compressor's, a lamp kit's) has no
// slot of the kind's own: it is never dealt onto an estate wreck (she may not have the kit), only by name
// or by the arrival of an old upgrade, and the board offers it only with that upgrade on her.

void AddMachineFaults(std::vector<FaultDef>& L)
{
	using T_ = TruckState;
	using F_ = FixState;
	using S_ = FixSpec;
	using namespace DeadIronFix::Machine;
	// ---- tracks ----
	L.push_back({"slackTrack", ESystem::Drivetrain, "tensionerL", 2,
		"A track tensioner's grease ram leaks: the idler creeps back, the track hangs slack between the wheels and is thrown on a hard turn. A new tensioner, then the spanner to take it up.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) {
			const int S = R() < 0.5 ? 0 : 1;
			T.SetFault(TensionerSlot(S), "leaking", 1);
			T.Slack[S] = true;
		},
		[](const T_& T, const F_&, const S_&) { return std::max(T.FaultIn("tensionerL", "leaking"), T.FaultIn("tensionerR", "leaking")); }});
	L.push_back({"wornSprocket", ESystem::Drivetrain, "sprocketL", 2,
		"A drive sprocket's teeth are worn hooked: pulling hard, the track jumps a tooth with a loud clack, and a slack track rides off it sooner. A new sprocket ring.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault(SprocketSlot(R() < 0.5 ? 0 : 1), "worn", 1); },
		[](const T_& T, const F_&, const S_&) { return std::max(T.FaultIn("sprocketL", "worn"), T.FaultIn("sprocketR", "worn")); }});
	// ---- the winch and its power take-off ----
	L.push_back({"shearedWinchPin", ESystem::Drivetrain, "winch", 1,
		"The winch's shear pin has sheared (it is meant to, before the drum breaks): the PTO shaft spins, the drum doesn't. A new shear pin.", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("winch", "shearPin", 1); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("winch", "shearPin"); }});
	L.push_back({"wornPtoSelector", ESystem::Drivetrain, "pto", 2,
		"The power take-off's selector fork is worn: its lever goes in, but nothing engages, so the shaft to the winch never turns. A new selector fork.", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("pto", "selector", 1); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("pto", "selector"); }});
	L.push_back({"wornWinchClutch", ESystem::Drivetrain, "winch", 2,
		"The winch's safety clutch is worn: the drum squeals round and slips at well under its rated pull. A new safety clutch.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("winch", "clutch", 0.75 + 0.25 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("winch", "clutch"); }});
	L.push_back({"frayedWinchCable", ESystem::Drivetrain, "winch", 2,
		"The winch cable is frayed: broken strands stand out of it like whiskers, and it stretches and pings under a load far below its rating. A new cable, before it parts.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("winch", "frayed", 0.75 + 0.25 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("winch", "frayed"); }});
	// (An electric winch only: the kit's own motor. Never on an estate wreck: she may have none.)
	L.push_back({"burntWinchSolenoid", ESystem::Electrical, nullptr, 2,
		"An electric winch's solenoid pack is burnt: the control clicks, the motor never turns. A new solenoid pack.", false, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("winch", "solenoid", 1); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("winch", "solenoid"); }});
	// ---- cranes and their legs (on the upgrade's own place) ----
	L.push_back({"leakingCraneRam", ESystem::Drivetrain, nullptr, 2,
		"Her crane's ram seals leak: its rod is wet with hydraulic oil, and with a load on the hook the boom creeps down. A ram seal kit.", false, true,
		[](T_& T, F_&, const S_&, const Random& R) { SetOn(T, CranePlaces(), "ramSeal", 0.7 + 0.3 * R()); },
		[](const T_& T, const F_&, const S_&) { return MostOf(T, CranePlaces(), "ramSeal"); }});
	L.push_back({"wornCranePump", ESystem::Drivetrain, nullptr, 2,
		"Her crane's hydraulic pump is worn: it whines and lifts only half its rating. A new crane pump.", false, true,
		[](T_& T, F_&, const S_&, const Random&) { SetOn(T, CranePlaces(), "pump", 1); },
		[](const T_& T, const F_&, const S_&) { return MostOf(T, CranePlaces(), "pump"); }});
	L.push_back({"stuckLegValve", ESystem::Drivetrain, nullptr, 1,
		"Her stabiliser legs' control valve is stuck: the legs stay up, so her crane lifts only its no-legs share. A new leg valve.", false, true,
		[](T_& T, F_&, const S_&, const Random&) { SetOn(T, LegPlaces(), "valve", 1); },
		[](const T_& T, const F_&, const S_&) { return MostOf(T, LegPlaces(), "valve"); }});
	// ---- trailers ----
	L.push_back({"wornTowEye", ESystem::Drivetrain, "coupling", 2,
		"A trailer's towing eye is worn oval: the drawbar clunks on its pin at every pull away and every stop. A new towing eye.", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("coupling", "worn", 1); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("coupling", "worn"); }});
	L.push_back({"corrodedTrailerPlug", ESystem::Electrical, "trailerPlug", 1,
		"A trailer's lighting plug is corroded green: her lamps stay dark whatever her tug's switches do. A new seven-pin plug.", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("trailerPlug", "corroded", 1); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("trailerPlug", "corroded"); }});
	// ---- fitted upgrades ----
	L.push_back({"leakingAirLine", ESystem::Brakes, nullptr, 1,
		"The compressor's palm coupling is split: air hisses out as fast as it comes, so the air horns, the tyre pressure kit and trailer air brakes starve. A new palm coupling.", false, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault(CompressorPlace, "airLeak", 1); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn(CompressorPlace, "airLeak"); }});
	L.push_back({"blownKitFuse", ESystem::Electrical, nullptr, 1,
		"A lamp kit's in-line fuse has blown: its lamps stay dark while her own lamps work. A new fuse holder.", false, true,
		[](T_& T, F_&, const S_&, const Random&) { SetOn(T, LampPlaces(), "fuse", 1); },
		[](const T_& T, const F_&, const S_&) { return MostOf(T, LampPlaces(), "fuse"); }});
}

// The conditions that deal them by name (contracts, the shed's spawn and the tests).
void AddMachineConditions(std::vector<CondFaults>& C)
{
	C.push_back({"slackTrack", {"slackTrack"}});
	C.push_back({"sprocket", {"wornSprocket"}});
	C.push_back({"shearPin", {"shearedWinchPin"}});
	C.push_back({"ptoSelector", {"wornPtoSelector"}});
	C.push_back({"winchClutch", {"wornWinchClutch"}});
	C.push_back({"frayedCable", {"frayedWinchCable"}});
	C.push_back({"winchSolenoid", {"burntWinchSolenoid"}});
	C.push_back({"craneRam", {"leakingCraneRam"}});
	C.push_back({"cranePump", {"wornCranePump"}});
	C.push_back({"legValve", {"stuckLegValve"}});
	C.push_back({"towEye", {"wornTowEye"}});
	C.push_back({"trailerPlug", {"corrodedTrailerPlug"}});
	C.push_back({"airLeak", {"leakingAirLine"}});
	C.push_back({"kitFuse", {"blownKitFuse"}});
}
