// THE ENGINE FAULTS OF FAULT-FINDING STAGE D3 (Docs/EngineFaults.md): air, oil pressure, fuel, a petrol
// engine's ignition, the engine's health and her cooling. Included by Faults.cpp only; AddEngineFaults is
// called at the end of MakeFaults. What each one DOES is Sim/Vehicle/EngineParts (the rule of the whole
// stage: a fault is a quantity on a part; the symptoms follow from the sim).
//
// Faults on one cylinder's part (an injector, a plug lead, a valve) are dealt on one cylinder chosen by
// the dealer's random number, so the board's tests have to find WHICH one.

namespace DeadIronFix
{
namespace EngineFaultsDetail
{
using T_ = TruckState;
using F_ = FixState;
using S_ = FixSpec;
int CylsOf(const S_& S) { return S.Truck ? std::max(1, S.Truck->Engine.Cylinders) : 4; }
int PickCyl(const S_& S, const Random& R) { return std::min(CylsOf(S) - 1, int(R() * CylsOf(S))); }
// The most of a fault on any of a per-cylinder part's places ("injector" -> injector0..).
double MaxOver(const T_& T, const S_& S, const char* Stem, const char* Fault)
{
	double M = 0;
	for (int c = 0; c < CylsOf(S); c++) M = std::max(M, T.FaultIn((std::string(Stem) + std::to_string(c)).c_str(), Fault));
	return M;
}
double MaxNamed(const T_& T, const S_& S, const char* Slot, const char* Stem)
{
	double M = 0;
	for (int c = 0; c < CylsOf(S); c++) M = std::max(M, T.FaultIn(Slot, (std::string(Stem) + std::to_string(c)).c_str()));
	return M;
}
} // namespace EngineFaultsDetail

void AddEngineFaults(std::vector<FaultDef>& L)
{
	using namespace EngineFaultsDetail;
	// ---- air ----
	L.push_back({"cloggedAirFilter", ESystem::Engine, "airFilter", 1,
		"Her air filter is choked with dust and chaff: black smoke and no power under load, fine at tick-over. A new filter element.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("airFilter", "clogged", 0.85 + 0.15 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("airFilter") ? 0.0 : T.FaultIn("airFilter", "clogged"); }});
	L.push_back({"splitIntakeHose", ESystem::Engine, "intakeHose", 2,
		"The hose from her air filter to her engine is split: dirty air hisses in past the filter and wears her rings. A new hose.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("intakeHose", "split", 0.8 + 0.2 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("intakeHose") ? 0.0 : T.FaultIn("intakeHose", "split"); }});
	// ---- oil pressure ----
	L.push_back({"blockedOilFilter", ESystem::Lubrication, "oilFilter", 1,
		"Her oil filter is blocked solid: the bypass opens, the pressure sags as she revs and dirty oil goes round her bearings. A new filter.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("oilFilter", "blocked", 0.9 + 0.1 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("oilFilter") ? 0.0 : T.FaultIn("oilFilter", "blocked"); }});
	L.push_back({"wornOilPump", ESystem::Lubrication, "oilPump", 3,
		"Her oil pump's gears are worn: low oil pressure everywhere, worst hot at tick-over. Sump off, a new pump.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("oilPump", "worn", 0.85 + 0.15 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("oilPump") ? 0.0 : T.FaultIn("oilPump", "worn"); }});
	L.push_back({"stuckReliefValve", ESystem::Lubrication, "reliefValve", 2,
		"Her oil pressure relief valve is stuck open: the pressure is fine at tick-over but never rises with her revs. A new valve.", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("reliefValve", "stuck", 1); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("reliefValve") ? 0.0 : T.FaultIn("reliefValve", "stuck"); }});
	L.push_back({"wornBearings", ESystem::Engine, "engine", 4,
		"Her big-end bearings are worn: a deep knock from the bottom of the engine under load, and low oil pressure hot. A new or rebuilt engine.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("engine", "bearings", 0.8 + 0.2 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("engine") ? 0.0 : (T.FaultIn("engine", "bearings") >= 0.5 ? T.FaultIn("engine", "bearings") : 0.0); }});
	// ---- fuel ----
	L.push_back({"weakLiftPump", ESystem::Fuel, "fuelLine", 2,
		"Her fuel lift pump's diaphragm is tired: she idles, but splutters and dies away at full load. A new lift pump.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("fuelPump", "weak", 0.85 + 0.15 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("fuelPump") ? 0.0 : T.FaultIn("fuelPump", "weak"); }});
	L.push_back({"blockedGauze", ESystem::Fuel, "tankGauze", 2,
		"The gauze strainer in her tank's outlet is blocked with rust and muck: she starves at load, and the primer is slow to bring fuel. Out and cleaned, or a new one.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("tankGauze", "blocked", 0.85 + 0.15 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("tankGauze") ? 0.0 : T.FaultIn("tankGauze", "blocked"); }});
	L.push_back({"perishedFuelLine", ESystem::Fuel, "fuelLine", 2,
		"Her fuel line is perished and lets air in: bled, she runs a while and dies, and won't go again until she is bled. A new fuel line.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) {
			T.SetFault("fuelLine", "perished", 0.8 + 0.2 * R());
			// She has stood: the fuel has drained back out of her line and air is in it.
			T.Systems.Primed = std::min(T.Systems.Primed, 0.3);
		},
		[](const T_& T, const F_&, const S_&) { return T.IsGone("fuelLine") ? 0.0 : T.FaultIn("fuelLine", "perished"); }});
	L.push_back({"dribblingInjector", ESystem::Fuel, "injectors", 2,
		"One of her injectors dribbles instead of spraying: that cylinder knocks, misses and smokes black. Cut each out in turn to find it; a new injector.", true, true,
		[](T_& T, F_&, const S_& S, const Random& R) { T.SetFault(DeadIronSim::InjectorPlace(PickCyl(S, R)).c_str(), "dribble", 0.85 + 0.15 * R()); },
		[](const T_& T, const F_&, const S_& S) { return MaxOver(T, S, "injector", "dribble"); }});
	L.push_back({"blockedJet", ESystem::Fuel, "carburettor", 2,
		"Her carburettor's main jet is part blocked: she ticks over, but coughs and has no power when opened up. A new carburettor.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("carburettor", "jet", 0.85 + 0.15 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("carburettor") ? 0.0 : T.FaultIn("carburettor", "jet"); }});
	L.push_back({"stuckFloat", ESystem::Fuel, "carburettor", 2,
		"Her carburettor's float is stuck: she floods, petrol drips from the carburettor, black smoke, and she won't start hot. A new carburettor.", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("carburettor", "float", 1); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("carburettor") ? 0.0 : T.FaultIn("carburettor", "float"); }});
	// ---- a petrol engine's ignition ----
	L.push_back({"weakCoil", ESystem::Ignition, "coil", 2,
		"Her ignition coil is breaking down: a good spark cold, a weak one hot, so she starts and then cuts out once warm. A new coil.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("coil", "weak", 0.9 + 0.1 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("coil") ? 0.0 : T.FaultIn("coil", "weak"); }});
	L.push_back({"failedCondenser", ESystem::Ignition, "condenser", 1,
		"Her distributor's condenser has failed: a thin spark, and her points arc and burn. A new condenser (and points if they are burnt).", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("condenser", "failed", 1); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("condenser") ? 0.0 : T.FaultIn("condenser", "failed"); }});
	L.push_back({"crackedRotor", ESystem::Ignition, "rotor", 1,
		"Her distributor's rotor arm is cracked through: the coil sparks, but nothing reaches any plug lead. A new rotor arm.", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("rotor", "cracked", 1); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("rotor") ? 0.0 : T.FaultIn("rotor", "cracked"); }});
	L.push_back({"badLead", ESystem::Ignition, "leads", 1,
		"One of her plug leads has broken down inside: that cylinder never fires and she runs lumpy. Spark tester on each lead; a new lead.", true, true,
		[](T_& T, F_&, const S_& S, const Random& R) { T.SetFault(DeadIronSim::LeadPlace(PickCyl(S, R)).c_str(), "bad", 1); },
		[](const T_& T, const F_&, const S_& S) { return MaxOver(T, S, "lead", "bad"); }});
	L.push_back({"timingOut", ESystem::Ignition, "distributor", 1,
		"Her ignition timing has slipped late: hard to start, gutless and she runs hot. The timing light on her pulley's marks, and the distributor turned back.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("distributor", "timing", 0.7 + 0.3 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("distributor") ? 0.0 : (T.FaultIn("distributor", "timing") > 0.15 ? T.FaultIn("distributor", "timing") : 0.0); }});
	// ---- the engine's health ----
	L.push_back({"burntValve", ESystem::Engine, "cylinderHead", 3,
		"One of her exhaust valves is burnt: that cylinder has almost no compression and misses. The compression tester finds it; head off, a reconditioned head.", true, true,
		[](T_& T, F_&, const S_& S, const Random& R) { T.SetFault("cylinderHead", ("valve" + std::to_string(PickCyl(S, R))).c_str(), 0.9 + 0.1 * R()); },
		[](const T_& T, const F_&, const S_& S) { return T.IsGone("cylinderHead") ? 0.0 : MaxNamed(T, S, "cylinderHead", "valve"); }});
	L.push_back({"stickingValve", ESystem::Engine, "cylinderHead", 2,
		"A valve sticks in its guide: a sharp tapping from the top of the engine, worst cold, and a miss until she warms. Rocker cover off, penetrating oil on the stems; or a reconditioned head.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("cylinderHead", "sticking", 0.8 + 0.2 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("cylinderHead") ? 0.0 : T.FaultIn("cylinderHead", "sticking"); }});
	L.push_back({"blownHeadGasket", ESystem::Engine, "cylinderHead", 3,
		"Her head gasket has blown between two cylinders: both low on compression, bubbles in her radiator, and she runs hot. Head off, a new gasket.", true, true,
		[](T_& T, F_&, const S_& S, const Random& R) {
			const int k = std::min(CylsOf(S) - 2, int(R() * std::max(1, CylsOf(S) - 1)));
			T.SetFault("cylinderHead", ("gasket" + std::to_string(std::max(0, k))).c_str(), 1);
		},
		[](const T_& T, const F_&, const S_& S) { return T.IsGone("cylinderHead") ? 0.0 : MaxNamed(T, S, "cylinderHead", "gasket"); }});
	// ---- cooling ----
	L.push_back({"thermostatShut", ESystem::Cooling, "thermostat", 2,
		"Her thermostat is stuck shut: she boils within minutes, the top hose scalding and the bottom hose cold. A new thermostat.", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("thermostat", "shut", 1); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("thermostat") ? 0.0 : T.FaultIn("thermostat", "shut"); }});
	L.push_back({"thermostatOpen", ESystem::Cooling, "thermostat", 2,
		"Her thermostat is stuck open: she never warms up properly, the needle sits low and her heater blows cool. A new thermostat.", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("thermostat", "open", 1); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("thermostat") ? 0.0 : T.FaultIn("thermostat", "open"); }});
	L.push_back({"failedWaterPump", ESystem::Cooling, "waterPump", 2,
		"Her water pump's impeller has rotted and its bearing whines: her water hardly moves, she runs hot and it weeps. A new water pump.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("waterPump", "failed", 0.85 + 0.15 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("waterPump") ? 0.0 : T.FaultIn("waterPump", "failed"); }});
	L.push_back({"slackFanBelt", ESystem::Cooling, "fanBelt", 1,
		"Her fan belt is slack and glazed: it squeals when she is revved, slips, charges poorly and lets her run hot under load. A new belt.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("fanBelt", "slack", 0.8 + 0.2 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("fanBelt") ? 0.0 : T.FaultIn("fanBelt", "slack"); }});
	L.push_back({"snappedFanBelt", ESystem::Cooling, "fanBelt", 1,
		"Her fan belt has snapped: no charge (the lamp stays on), the fan and water pump stand still and she boils. A new belt.", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("fanBelt", "snapped", 1); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("fanBelt") ? 0.0 : T.FaultIn("fanBelt", "snapped"); }});
	L.push_back({"perishedHose", ESystem::Cooling, "hoseTop", 2,
		"One of her radiator hoses is perished: it weeps water once she is hot and under pressure, and she slowly boils dry. A new hose.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault(R() < 0.5 ? "hoseTop" : "hoseBottom", "perished", 0.85 + 0.15 * R()); },
		[](const T_& T, const F_&, const S_&) { return std::max(T.FaultIn("hoseTop", "perished"), T.FaultIn("hoseBottom", "perished")); }});
	// ---- the V3 pilot's (Docs/V3.md M3b): the research workbook's faults the game didn't have. Dealt only by
	// name (bEstate false), so no other truck is found with them; Data/V3/fault_map.json maps them. ----
	L.push_back({"crushedFuelLine", ESystem::Fuel, "fuelLine", 2,
		"Her fuel line is crushed flat where it runs under her: she starts and idles, but starves and dies away under load. A new fuel line.", false, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("fuelLine", "crushed", 0.85 + 0.15 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("fuelLine") ? 0.0 : T.FaultIn("fuelLine", "crushed"); }});
	L.push_back({"blockedFinalFilter", ESystem::Fuel, "fuelFilter", 1,
		"Her final fuel filter's element is choked: a good flow reaches it, but too little gets past to her injection pump (or carburettor), so she has no power and dies when worked. A new element.", false, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("fuelFilter", "blocked", 0.85 + 0.15 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("fuelFilter") ? 0.0 : T.FaultIn("fuelFilter", "blocked"); }});
	L.push_back({"failedInjectionPump", ESystem::Fuel, "injection", 2,
		"Her injection pump has failed inside: fuel reaches it, bleeds through to its inlet, but none goes on to the injectors. She cranks well, with no smoke, and never fires. A new injection pump.", false, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("injection", "failed", 1); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("injection") ? 0.0 : T.FaultIn("injection", "failed"); }});
	L.push_back({"leakingWaterPump", ESystem::Cooling, "waterPump", 2,
		"Her water pump's seal weeps: coolant drips from its tell-tale hole while she runs, and the level falls until she runs hot. A new water pump.", false, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("waterPump", "leaking", 0.8 + 0.2 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("waterPump") ? 0.0 : T.FaultIn("waterPump", "leaking"); }});
	L.push_back({"blockedRadiatorFins", ESystem::Cooling, "radiator", 1,
		"Her radiator's fins are packed with mud and chaff: fine at tick-over, she runs hot working hard. A new radiator.", false, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("radiator", "fins", 0.85 + 0.15 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("radiator") ? 0.0 : T.FaultIn("radiator", "fins"); }});
	L.push_back({"blockedPickupScreen", ESystem::Lubrication, "sump", 3,
		"The screen on her oil pump's pickup is sludged up: the oil pressure is low hot and falls further revved, though her oil looks clean. Sump off, the screen cleaned.", false, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("sump", "pickup", 0.85 + 0.15 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("sump") ? 0.0 : T.FaultIn("sump", "pickup"); }});
	// ---- the Morvern Gunner's (Docs/NewVehicles.md N2b): its research workbook's faults the game didn't have.
	// Dealt only by name (bEstate false), as the V3 pilot's are: its wreck deals them (N5). ----
	L.push_back({"deadTankPump", ESystem::Fuel, "fuelPump", 2,
		"Her electric fuel pump has stopped: no tick from it with the ignition on, nothing comes at a cracked pipe, and she cranks and never fires. A new fuel pump.", false, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("fuelPump", "dead", 1); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("fuelPump") ? 0.0 : T.FaultIn("fuelPump", "dead"); }});
	L.push_back({"splitDiaphragm", ESystem::Fuel, "carburettor", 2,
		"The rubber diaphragm on her carburettor's piston is split: the piston no longer lifts with her revs, so she ticks over and pulls away but has no power opened up. A new carburettor.", false, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("carburettor", "diaphragm", 0.85 + 0.15 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("carburettor") ? 0.0 : T.FaultIn("carburettor", "diaphragm"); }});
	L.push_back({"wornCamFollowers", ESystem::Engine, "engine", 4,
		"Her cam followers are worn: every valve lifts short, so there is a light clatter from the top, warm or cold, and she has little power revved. A new engine.", false, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("engine", "followers", 0.8 + 0.2 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("engine") ? 0.0 : T.FaultIn("engine", "followers"); }});
	L.push_back({"blowingManifold", ESystem::Engine, "cylinderHead", 2,
		"Her exhaust manifold blows at the head: a chuffing tick from the engine bay with each beat, loudest cold, and black soot round the joint. A new cylinder head (the manifold and its gasket come on it).", false, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("cylinderHead", "manifold", 0.8 + 0.2 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("cylinderHead") ? 0.0 : T.FaultIn("cylinderHead", "manifold"); }});
}

// The conditions that deal them, one each (asked for by name: the parts book's "Won't run" deals a fault to
// find from WontRunConditions, and a rough runner one of RoughConditions now and then).
const std::vector<std::pair<const char*, const char*>>& EngineConditionTable()
{
	static const std::vector<std::pair<const char*, const char*>> C = {
		{"airFilter", "cloggedAirFilter"}, {"intakeHose", "splitIntakeHose"}, {"oilFilter", "blockedOilFilter"},
		{"oilPump", "wornOilPump"}, {"reliefValve", "stuckReliefValve"}, {"bearings", "wornBearings"},
		{"liftPump", "weakLiftPump"}, {"gauze", "blockedGauze"}, {"fuelLine", "perishedFuelLine"},
		{"injector", "dribblingInjector"}, {"jet", "blockedJet"}, {"float", "stuckFloat"},
		{"weakCoil", "weakCoil"}, {"condenser", "failedCondenser"}, {"rotor", "crackedRotor"},
		{"lead", "badLead"}, {"timing", "timingOut"}, {"valve", "burntValve"},
		{"sticking", "stickingValve"}, {"gasket", "blownHeadGasket"}, {"thermostatShut", "thermostatShut"},
		{"thermostatOpen", "thermostatOpen"}, {"waterPump", "failedWaterPump"}, {"slackBelt", "slackFanBelt"},
		{"snappedBelt", "snappedFanBelt"}, {"hose", "perishedHose"},
	};
	return C;
}
size_t EngineFaultCount()
{
	static const size_t N = [] {
		std::vector<FaultDef> L;
		AddEngineFaults(L);
		return L.size();
	}();
	return N;
}
} // namespace DeadIronFix
