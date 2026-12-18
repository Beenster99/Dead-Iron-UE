#include "Fix/Faults.h"

#include <algorithm>
#include <cmath>

#include "Fix/MachineRules.h"
#include "Vehicle/EngineModel.h"
#include "Vehicle/EngineParts.h"
#include "Vehicle/OilLeaks.h"

namespace DeadIronFix
{
void AddEngineFaults(std::vector<FaultDef>& L);
const std::vector<std::pair<const char*, const char*>>& EngineConditionTable();
// (D4: the running gear's faults and conditions, GearFaults.inl at the end of this file.)
namespace GearFaultsDetail
{
void AddGearFaults(std::vector<FaultDef>& L);
std::vector<std::pair<const char*, std::vector<std::string>>> GearConditions();
} // namespace GearFaultsDetail

namespace FaultsDetail
{
double Between(const std::array<double, 2>& R, double X) { return R[0] + (R[1] - R[0]) * X; }
double Max0(double X) { return X > 0 ? X : 0; }
// Which of a tracked vehicle's tracks a fault is dealt onto.
const char* TrackSide(const Random& R) { return R() < 0.5 ? "trackL" : "trackR"; }
double PressureOf(const TruckState& T, size_t I) { return I < T.Wheels.size() ? T.Wheels[I].Pressure : 1; }
// Old oil: Dead Iron CONFIG.oilChange.age.start.
constexpr double OilAgeStuck = 0.35, OilAgeOther = 0.8;

struct CondFaults;
void AddMachineFaults(std::vector<FaultDef>& L);
void AddMachineConditions(std::vector<CondFaults>& C);

std::vector<FaultDef> MakeFaults()
{
	using T_ = TruckState;
	using F_ = FixState;
	using S_ = FixSpec;
	std::vector<FaultDef> L;
	// ---- electrical ----
	L.push_back({"flatBatteries", ESystem::Electrical, "battery", 1,
		"A worn-out pair of batteries, nearly flat: the starter clicks or groans, the volts collapse.", true, true,
		[](T_& T, F_&, const S_& S, const Random& R) {
			T.Systems.Health = S.FlatHealth;
			T.Systems.Charge = Between(S.FlatCharge, R());
		},
		[](const T_& T, const F_&, const S_&) { return T.Systems.Health < 0.5 || T.Systems.Charge < 0.45 ? 1.0 : 0.0; }});
	L.push_back({"seizedStarter", ESystem::Electrical, "starter", 2, "The starter motor has seized: one clunk, the volts sag and hold, nothing turns.", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("starter", "seized", 1); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("starter", "seized"); }});
	L.push_back({"weakStarter", ESystem::Electrical, "starter", 2,
		"The starter motor's brushes are worn out: she turns too slowly to fire, the volts hardly dip.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("starter", "weak", 0.82 + 0.18 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("starter", "weak"); }});
	// (Dead Iron UE: Sim/Vehicle/Wading.h's damp electrics, after a ford. Only by name.)
	L.push_back({"dampStarter", ESystem::Electrical, "starter", 1,
		"Her starter and dynamo are wet from a ford: she turns over weakly, and the damp has been leaking her batteries down. Water dispersant, or time to dry.", false, true,
		[](T_& T, F_&, const S_&, const Random& R) {
			T.SetFault("starter", "damp", 0.8 + 0.2 * R());
			T.Systems.Charge = std::min(T.Systems.Charge, 0.7);
		},
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("starter", "damp"); }});
	// ---- fuel ----
	L.push_back({"emptyTank", ESystem::Fuel, nullptr, 1, "The tank is dry.", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.Systems.Tank = 0; },
		[](const T_& T, const F_&, const S_&) { return T.Systems.Tank <= 0.5 ? 1.0 : 0.0; }});
	L.push_back({"airInLine", ESystem::Fuel, "fuelFilter", 1, "The fuel line, filter and pump are full of air: she cranks with no smoke (bleed and prime).", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.Systems.Primed = 0; },
		// (Not while her fuel pump is dead, the Gunner's deadTankPump: that is the cause, and a new pump primes her.)
		[](const T_& T, const F_&, const S_& S) { return DeadIronSim::FuelPumpDead(T) ? 0.0 : Max0(S.Truck->FuelSystem.SolidAt - T.Systems.Primed); }});
	L.push_back({"waterInFilter", ESystem::Fuel, "fuelFilter", 1,
		"Water in the fuel filter's bowl: she cranks with white smoke and will not fire, or runs rough and dies.", true, true,
		[](T_& T, F_&, const S_& S, const Random& R) { T.SetFault("fuelFilter", "water", Between(S.WaterDealt, R())); },
		[](const T_& T, const F_&, const S_& S) { return Max0(T.FaultIn("fuelFilter", "water") - S.Truck->FuelSystem.Water.Reach); }});
	L.push_back({"seizedStop", ESystem::Fuel, "injection", 1,
		"The injection pump's stop lever has rusted solid at stop: she cranks with no smoke though fuel reaches the pump.", true, true,
		[](T_& T, F_& F, const S_&, const Random&) {
			T.Systems.StopSeized = true;
			F.StopFree = 0;
			F.bStopOiled = false;
		},
		[](const T_& T, const F_&, const S_&) { return T.Systems.StopSeized ? 1.0 : 0.0; }});
	// ---- the engine itself ----
	L.push_back({"lowCompression", ESystem::Engine, "engine", 3,
		"A worn engine, low on compression: she spins over freely but will not fire cold (starting spray gets her going); weak and smoky when she runs.", true, true,
		[](T_& T, F_&, const S_& S, const Random& R) { T.SetFault("engine", "compression", Between(S.WornDealt, R())); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("engine", "compression"); }});
	L.push_back({"seizedEngine", ESystem::Engine, "engine", 3,
		"The engine has seized: the starter clunks in and strains, nothing turns, and in gear her wheels will not roll.", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("engine", "seized", 1); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("engine", "seized"); }});
	L.push_back({"drownedEngine", ESystem::Engine, "engine", 1,
		"Water in the cylinders, drawn in through the air intake in deep water: hydraulically locked, she will not turn at all.", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("engine", "water", 0.6); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("engine", "water"); }});
	// ---- a petrol engine's ignition (not ported to the truck sim yet: never dealt) ----
	L.push_back({"deadCoil", ESystem::Ignition, "coil", 2, "A petrol engine's ignition coil has failed: no spark at any plug.", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("coil", "dead", 1); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("coil", "dead"); }});
	// (Dead Iron UE, D3: the points and the cap are parts of their own on her distributor, Docs/EngineFaults.md.)
	L.push_back({"dirtyPoints", ESystem::Ignition, "points", 1, "The distributor's contact points are dirty and burnt: little or no spark. New points, gapped with the feeler gauges.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("points", "burnt", 0.85 + 0.15 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("points") ? 0.0 : std::max(T.FaultIn("points", "burnt"), T.FaultIn("distributor", "points")); }});
	L.push_back({"crackedCap", ESystem::Ignition, "distCap", 2, "The distributor's cap is cracked: the spark tracks to earth, she misfires and won't start in the damp. A new cap.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("distCap", "cracked", 0.55 + 0.3 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("distCap") ? 0.0 : std::max(T.FaultIn("distCap", "cracked"), T.FaultIn("distributor", "cap")); }});
	// (Dead Iron UE: each cylinder's plug is a part of its own, `plug<n>`, and carries its fault: a new
	// plug from the parts book in its place mends it. Docs/SparkPlugs.md.)
	L.push_back({"fouledPlugs", ESystem::Ignition, "plugs", 2,
		"Her spark plugs are fouled with oil and soot: the spark reaches the leads but the plugs will not fire. Out with the torque wrench, and new ones in.", true, true,
		[](T_& T, F_&, const S_& S, const Random& R) {
			// Most of the set, often all of it: never fewer than all but one.
			const int N = S.Truck ? S.Truck->Engine.Cylinders : 4;
			const int Clean = R() < 0.5 ? int(R() * N) : -1;
			for (int c = 0; c < N; c++)
				if (c != Clean) T.SetFault(DeadIronSim::PlugPlace(c).c_str(), "fouled", 1);
		},
		[](const T_& T, const F_&, const S_& S) {
			double M = 0;
			for (int c = 0; S.Truck && c < S.Truck->Engine.Cylinders; c++) M = std::max(M, T.FaultIn(DeadIronSim::PlugPlace(c).c_str(), "fouled"));
			return M;
		}});
	L.push_back({"gummedCarb", ESystem::Fuel, "carburettor", 2, "The carburettor has gummed up: old fuel gone to varnish in its jets.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("carburettor", "gummed", 0.7 + 0.3 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("carburettor", "gummed"); }});
	// ---- a diesel's glow plugs (Dead Iron UE, Docs/SparkPlugs.md) ----
	L.push_back({"burntGlowPlugs", ESystem::Electrical, "glowPlugs", 2,
		"Her glow plugs are burnt out: cold, she cranks and cranks with white smoke and will not fire (starting spray gets her going). Out with the torque wrench, and new ones in.", true, true,
		[](T_& T, F_&, const S_& S, const Random&) {
			for (int c = 0; S.Truck && c < S.Truck->Engine.Cylinders; c++) T.SetFault(DeadIronSim::GlowPlace(c).c_str(), "burnt", 1);
		},
		[](const T_& T, const F_&, const S_& S) {
			double M = 0;
			for (int c = 0; S.Truck && c < S.Truck->Engine.Cylinders; c++) M = std::max(M, T.FaultIn(DeadIronSim::GlowPlace(c).c_str(), "burnt"));
			return M;
		}});
	// ---- drivetrain ----
	L.push_back({"jammedSelector", ESystem::Drivetrain, "gearbox", 1,
		"The gear selector has rusted solid: the lever will not go into any gear. Penetrating oil on the selector, under her, and work the lever.", true, false,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("gearbox", "jammed", 1); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("gearbox", "jammed"); }});
	// (A tracked vehicle's tracks, Docs/Tracks.md: no kind in the game runs on them since the Thane went, 14 Dec 2026. Mended by hand: Sim/Fix/MachineRules.h.)
	L.push_back({"thrownTrack", ESystem::Drivetrain, "trackL", 1, "A track has ridden off its sprocket: that side drives nothing. Slacken its tensioner, walk it back on slowly in first, take it up.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault(TrackSide(R), "thrown", 1); },
		[](const T_& T, const F_&, const S_&) { return std::max(T.FaultIn("trackL", "thrown"), T.FaultIn("trackR", "thrown")); }});
	L.push_back({"brokenTrack", ESystem::Drivetrain, "trackL", 2, "A track has parted at a link and lies off her. A new track link, then walk it on.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) {
			const char* Side = TrackSide(R);
			T.SetFault(Side, "broken", 1);
			T.SetFault(Side, "thrown", 1);
		},
		[](const T_& T, const F_&, const S_&) { return std::max(T.FaultIn("trackL", "broken"), T.FaultIn("trackR", "broken")); }});
	L.push_back({"seizedRoadWheel", ESystem::Drivetrain, "trackL", 1, "A road wheel's bearing has rusted solid: she pulls to that side and its hub gets hot. Penetrating oil, and drive her to and fro.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault(TrackSide(R), "seized", 1); },
		[](const T_& T, const F_&, const S_&) { return std::max(T.FaultIn("trackL", "seized"), T.FaultIn("trackR", "seized")); }});
	L.push_back({"strippedGearbox", ESystem::Drivetrain, "gearbox", 4,
		"The gearbox's teeth are stripped: the lever goes into gear, the engine revs, and nothing drives. A workshop job.", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("gearbox", "stripped", 1); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("gearbox", "stripped"); }});
	// ---- brakes ----
	L.push_back({"stuckBrakes", ESystem::Brakes, "axleRear", 1, "Her rear brakes have rusted on: the wheels drag, the engine labours. Driven gently to and fro, they wear free.", true, true,
		[](T_& T, F_&, const S_&, const Random&) {
			for (size_t i = 2; i < T.Wheels.size(); i++) T.Wheels[i].Seized = 1;
		},
		[](const T_& T, const F_&, const S_&) {
			double M = 0;
			for (const auto& W : T.Wheels) M = std::max(M, W.Seized);
			return M;
		}});
	L.push_back({"slackHandbrake", ESystem::Brakes, "axleRear", 1, "Her handbrake does not hold: the lever comes right up and she rolls away on a slope.", false, true,
		[](T_& T, F_&, const S_& S, const Random& R) { T.SetFault("axleRear", "slack", Between(S.SlackDealt, R())); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("axleRear", "slack"); }});
	// ---- tyres and wheels ----
	L.push_back({"flatTyre", ESystem::Tyres, "wheel2", 1, "A tyre down flat: she sits low on that corner, drags and steers heavily. The foot pump.", true, true,
		[](T_& T, F_&, const S_&, const Random&) {
			if (T.Wheels.size() > 2) T.Wheels[2].Pressure = 0;
		},
		[](const T_& T, const F_&, const S_&) { return T.Wheels.size() > 2 && PressureOf(T, 2) < 0.5 ? 1.0 : 0.0; }});
	L.push_back({"perishedTyre", ESystem::Tyres, "wheel3", 2, "A perished tyre: it leaks down again after it is pumped up.", true, true,
		[](T_& T, F_&, const S_& S, const Random& R) {
			T.SetFault("wheel3", "perished", Between(S.PerishedDealt, R()));
			if (T.Wheels.size() > 3) T.Wheels[3].Pressure = 0.3;
		},
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("wheel3", "perished"); }});
	L.push_back({"missingTyre", ESystem::Tyres, "wheel1", 2, "A wheel with no tyre on it: she is on the bare rim. The jack and the spare wheel.", true, true,
		[](T_& T, F_&, const S_&, const Random&) {
			T.SetFault("wheel1", "noTyre", 1);
			if (T.Wheels.size() > 1) T.Wheels[1].Pressure = 0;
		},
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("wheel1", "noTyre"); }});
	L.push_back({"brokenWheel", ESystem::Tyres, "wheel0", 2, "A broken wheel: its rim is cracked and buckled and holds no air.", true, true,
		[](T_& T, F_&, const S_&, const Random&) {
			T.SetFault("wheel0", "broken", 1);
			if (!T.Wheels.empty()) T.Wheels[0].Pressure = 0;
		},
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("wheel0", "broken"); }});
	// ---- lubrication and cooling ----
	// (Dead Iron's single oil leak, on a kind whose engine is whole: the Sixty. Where her engine is in
	// pieces it is her sump gasket's instead: InsteadOf, FaultApplies.)
	L.push_back({"oilLeak", ESystem::Lubrication, "engine", 1, "Her engine weeps oil: it drips from under her and the level falls, faster running.", false, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("engine", "leak", 0.5 + 0.5 * R()); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("engine") ? 0.0 : T.FaultIn("engine", "leak"); }});
	// ---- the six oil leaks of an engine in pieces (Sim/Vehicle/OilLeaks.h, Docs/OilLeaks.md) ----
	// Each is dealt as a weep (0.35..1 of the worst); the sump plug and the filter are as often only loose
	// (done up again, they are dry) as worn (a new washer, a new filter).
	L.push_back({"sumpPlugLeak", ESystem::Lubrication, "sumpPlug", 1,
		"Her sump plug weeps: loose, or its copper washer flattened. One neat spot of oil on the plug and under it.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("sumpPlug", R() < 0.5 ? "loose" : "leak", 0.35 + 0.65 * R()); },
		[](const T_& T, const F_&, const S_&) { return DeadIronSim::OilLeaks::Amount(T, DeadIronSim::OilLeaks::SumpPlug); }});
	L.push_back({"oilFilterLeak", ESystem::Lubrication, "oilFilter", 1,
		"Her oil filter weeps at its seal, loose or perished: only running, with oil pressure. Dry after a night, wet after a run.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("oilFilter", R() < 0.5 ? "loose" : "leak", 0.35 + 0.65 * R()); },
		[](const T_& T, const F_&, const S_&) { return DeadIronSim::OilLeaks::Amount(T, DeadIronSim::OilLeaks::Filter); }});
	L.push_back({"rockerCoverLeak", ESystem::Lubrication, "rockerCover", 2,
		"Her rocker cover gasket leaks: the top of her engine is wet, a streak runs down the block to the back of the sump.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("rockerCover", "leak", 0.35 + 0.65 * R()); },
		[](const T_& T, const F_&, const S_&) { return DeadIronSim::OilLeaks::Amount(T, DeadIronSim::OilLeaks::Cover); }});
	L.push_back({"sumpGasketLeak", ESystem::Lubrication, "sump", 2,
		"Her sump gasket leaks: a wet band right round the sump's top edge, drips along its lower edges, the plug dry.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("sump", "leak", 0.35 + 0.65 * R()); },
		[](const T_& T, const F_&, const S_&) { return DeadIronSim::OilLeaks::Amount(T, DeadIronSim::OilLeaks::SumpGasket); }});
	L.push_back({"rearSealLeak", ESystem::Lubrication, "rearSeal", 3,
		"Her rear crankshaft seal leaks: oil from the bottom of the bellhousing, and her clutch starts slipping as it soaks.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("rearSeal", "leak", 0.35 + 0.65 * R()); },
		[](const T_& T, const F_&, const S_&) { return DeadIronSim::OilLeaks::Amount(T, DeadIronSim::OilLeaks::RearSeal); }});
	L.push_back({"headGasketLeak", ESystem::Lubrication, "cylinderHead", 3,
		"Her head gasket leaks on its oil side: a wet line along the head's joint, brown sludge under the radiator cap.", true, true,
		[](T_& T, F_&, const S_&, const Random& R)
		{
			const double A = 0.35 + 0.65 * R();
			T.SetFault("cylinderHead", "leak", A);
			// (Found with it: it has been mixing into her water a while, sludge under the cap.)
			if (T.Systems.Coolant > 0.02) T.Systems.OilInCoolant = std::max(T.Systems.OilInCoolant, 0.25 + 0.5 * A);
		},
		[](const T_& T, const F_&, const S_&) { return DeadIronSim::OilLeaks::Amount(T, DeadIronSim::OilLeaks::HeadGasket); }});
	L.push_back({"radiatorLeak", ESystem::Cooling, "radiator", 2, "The radiator leaks: water drips from under her nose and the level falls, fast once she is hot.", true, true,
		[](T_& T, F_&, const S_& S, const Random& R) { T.SetFault("radiator", "leak", Between(S.LeakDealt, R())); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("radiator") ? 0.0 : T.FaultIn("radiator", "leak"); }});
	// ---- fault-finding stage D3: air, oil pressure, fuel, ignition, engine health, cooling (EngineFaults.inl) ----
	AddEngineFaults(L);
	// (D4) Charging and lamps, clutch and gearbox, axles, brakes, steering and suspension.
	GearFaultsDetail::AddGearFaults(L);
	// (D5) Special machines: tracks, winch and PTO, cranes and legs, trailers, fitted kit (MachineFaults.inl).
	AddMachineFaults(L);
	return L;
}

struct CondFaults
{
	const char* Condition;
	std::vector<std::string> Faults;
};
#include "Fix/MachineFaults.inl"

const std::vector<CondFaults>& CondTable()
{
	static const std::vector<CondFaults> Table = [] {
	std::vector<CondFaults> C = {
		{"healthy", {}},
		{"neglected", {}},
		// (The Economy setting's start Scout, Contracts/Economy.h: a rough runner with always one of the
		// small faults, or never one.)
		{"neglectedFault", {}},
		{"neglectedSound", {}},
		{"batteries", {"flatBatteries"}},
		{"fuel", {"emptyTank", "airInLine"}},
		{"stop", {"seizedStop"}},
		{"jumped", {}},
		{"rushed", {}},
		{"abandoned", {"seizedStop", "airInLine"}},
		{"stuck", {}},
		{"rolled", {"airInLine"}},
		{"starter", {"seizedStarter"}},
		{"weakStarter", {"weakStarter"}},
		{"leak", {"radiatorLeak"}},
		{"oilLeak", {"oilLeak"}},
		// (Docs/OilLeaks.md: each of the six by name.)
		{"sumpPlugLeak", {"sumpPlugLeak"}},
		{"oilFilterLeak", {"oilFilterLeak"}},
		{"rockerCoverLeak", {"rockerCoverLeak"}},
		{"sumpGasketLeak", {"sumpGasketLeak"}},
		{"rearSealLeak", {"rearSealLeak"}},
		{"headGasketLeak", {"headGasketLeak"}},
		{"water", {"waterInFilter"}},
		{"worn", {"lowCompression"}},
		{"seized", {"seizedEngine"}},
		{"coil", {"deadCoil"}},
		{"points", {"dirtyPoints"}},
		{"cap", {"crackedCap"}},
		{"plugs", {"fouledPlugs"}},
		{"glow", {"burntGlowPlugs"}},
		{"selector", {"jammedSelector"}},
		{"brakes", {"stuckBrakes"}},
		{"tyre", {"flatTyre"}},
		{"perished", {"perishedTyre"}},
		{"noTyre", {"missingTyre"}},
		{"broken", {"brokenWheel"}},
		{"stripped", {"strippedGearbox"}},
		{"thrown", {"thrownTrack"}},
		{"link", {"brokenTrack"}},
		{"roadWheel", {"seizedRoadWheel"}},
		{"gummed", {"gummedCarb"}},
		{"drowned", {"drownedEngine"}},
		{"damp", {"dampStarter"}},
		// (After a deep ford taken too fast: everything the water does at once.)
		{"forded", {"drownedEngine", "waterInFilter", "dampStarter"}},
		{"handbrake", {"slackHandbrake"}},
	};
	// (D3: one condition per engine fault, EngineFaults.inl.)
	for (const auto& E : EngineConditionTable()) C.push_back({E.first, {E.second}});
	// (D4) One condition per running gear fault: GearFaults.inl.
	for (const auto& G : GearFaultsDetail::GearConditions()) C.push_back({G.first, G.second});
	// (D5) One per special machine fault: MachineFaults.inl.
	AddMachineConditions(C);
	return C;
	}();
	return Table;
}

// A fault a kind cannot have, and what she has instead (Dead Iron INSTEAD): a petrol engine has no stop lever, so
// her plugs are fouled (Dead Iron: dirty points; Dead Iron UE: the plugs, which come out and are sold).
// An engine in pieces has no single oil leak: her sump gasket's (Docs/OilLeaks.md).
const char* InsteadOf(const std::string& Id) { return Id == "seizedStop" ? "fouledPlugs" : Id == "oilLeak" ? "sumpGasketLeak" : nullptr; }

const FaultDef* ForKind(const std::string& Id, const VehicleSpec& Kind)
{
	const FaultDef* F = FaultById(Id);
	if (F && FaultApplies(*F, Kind)) return F;
	const char* G = InsteadOf(Id);
	const FaultDef* GF = G ? FaultById(G) : nullptr;
	return GF && FaultApplies(*GF, Kind) ? GF : nullptr;
}
} // namespace FaultsDetail

const std::vector<FaultDef>& Faults()
{
	static const std::vector<FaultDef> L = FaultsDetail::MakeFaults();
	return L;
}

const FaultDef* FaultById(const std::string& Id)
{
	for (const FaultDef& F : Faults())
		if (Id == F.Id) return &F;
	return nullptr;
}

const std::vector<std::string>& Conditions()
{
	static const std::vector<std::string> L = [] {
		std::vector<std::string> R;
		for (const auto& C : FaultsDetail::CondTable()) R.push_back(C.Condition);
		return R;
	}();
	return L;
}

std::vector<std::string> ConditionFaults(const std::string& Condition)
{
	for (const auto& C : FaultsDetail::CondTable())
		if (Condition == C.Condition) return C.Faults;
	return {};
}

bool FaultApplies(const FaultDef& F, const VehicleSpec& Kind)
{
	if (!F.Slot) return true;
	// (Dead Iron's single oil leak only where her engine is not in pieces: Docs/OilLeaks.md.)
	if (std::string(F.Id) == "oilLeak" && Kind.HasSlot("sump")) return false;
	// (Her road wheels are one slot in the kind's list, "wheel", made one slot a wheel: wheel0, wheel1...)
	const std::string Slot = F.Slot;
	if (Slot.rfind("wheel", 0) == 0 && Slot.size() > 5)
		return Kind.HasSlot("wheel") && std::stoi(Slot.substr(5)) < (Kind.HasRear2 ? 6 : 4);
	return Kind.HasSlot(Slot);
}

bool ConditionFits(const std::string& Condition, const VehicleSpec& Kind)
{
	bool bKnown = false;
	for (const auto& C : FaultsDetail::CondTable())
		if (Condition == C.Condition) bKnown = true;
	if (!bKnown) return false;
	for (const std::string& Id : ConditionFaults(Condition))
	{
		const FaultDef* F = FaultsDetail::ForKind(Id, Kind);
		if (!F || !F->bModelled) return false;
	}
	return true;
}

bool DealCondition(TruckState& T, FixState& F, const FixSpec& S, const std::string& Condition, const Random& R)
{
	bool bKnown = false;
	for (const auto& C : FaultsDetail::CondTable())
		if (Condition == C.Condition) bKnown = true;
	if (!bKnown || !S.Truck) return false;
	const VehicleSpec& K = *S.Truck;
	F = FixState();
	DeadIronSim::SystemsState& s = T.Systems;
	if (Condition == "healthy") return true;
	// Not healthy: she has stood. Cold, and (unless jump-started and left running) stopped by the knob.
	const bool bJumped = Condition == "jumped";
	T.Engine.Warm = bJumped ? 1 : 0;
	T.Stop = !bJumped;
	if (Condition == "stuck" || Condition == "rolled" || Condition == "forded" || Condition == "damp" || Condition == "drowned")
	{
		// (The recovery jobs' trucks were working until they got where they are: in good order, cold, stopped by the knob.)
		s.StopLever = 1;
		if (Condition == "rolled") s.OilLevel = 0.7;
		s.OilAge = s.FilterAge = FaultsDetail::OilAgeStuck;
		s.CoolantAge = FaultsDetail::OilAgeStuck;
	}
	else
	{
		// She has stood for years: low on coolant and oil, stopped by the stop, her fuel gauge's sender stuck.
		s.Coolant = S.CoolantStart;
		s.OilLevel = S.OilStart;
		s.OilAge = s.FilterAge = FaultsDetail::OilAgeOther;
		s.CoolantAge = FaultsDetail::OilAgeOther;
		s.StopLever = 1;
		F.FuelSender = S.StuckSender;
		if (bJumped)
		{
			// Jump-started and left running on batteries that are still dead.
			s.Health = S.FlatHealth;
			s.Charge = S.FlatHealth * 0.5;
			s.StopLever = 0;
			T.Master = true;
			T.Engine.Running = true;
			T.Engine.Rpm = K.Engine.IdleRpm;
		}
		if (Condition == "abandoned")
		{
			s.Tank = S.AbandonedTank;
			s.Charge = 0.8;
		}
		if (Condition == "rushed") s.Primed = 0.74;
	}
	for (const std::string& Id : ConditionFaults(Condition))
		if (const FaultDef* D = FaultsDetail::ForKind(Id, K))
			if (D->bModelled) D->Deal(T, F, S, R);
	// (D3) An old truck's small troubles, by how she was found: a rough runner now and then has one that
	// still lets her start and drive (Docs/EngineFaults.md "Dealt by age").
	if ((Condition == "neglected" && R() < RoughChance) || Condition == "neglectedFault")
	{
		std::vector<const FaultDef*> Pool;
		for (const std::string& C : RoughConditions())
			for (const std::string& Id : ConditionFaults(C))
				if (const FaultDef* D = FaultsDetail::ForKind(Id, K))
					if (D->bModelled) Pool.push_back(D);
		if (!Pool.empty()) Pool[std::min(Pool.size() - 1, size_t(R() * Pool.size()))]->Deal(T, F, S, R);
	}
	if (!T.Engine.Running) s.Volts = DeadIronSim::RestVolts(K, s);
	return true;
}

std::vector<std::string> FaultsOf(const TruckState& T, const FixState& F, const FixSpec& S)
{
	std::vector<std::string> Out;
	for (const FaultDef& D : Faults())
		if (D.Present(T, F, S) > 0) Out.push_back(D.Id);
	return Out;
}
const std::vector<std::string>& WontRunConditions()
{
	// Dead Iron's yard three, then everything else that stops her starting or keeping running.
	static const std::vector<std::string> L = {"batteries", "fuel", "stop", "starter", "weakStarter", "water", "plugs", "glow", "coil", "points",
		"cap", "rotor", "gummed", "fuelLine", "timing"};
	return L;
}

const std::vector<std::string>& RoughConditions()
{
	static const std::vector<std::string> L = {"airFilter", "intakeHose", "oilFilter", "reliefValve", "liftPump", "gauze", "injector", "jet",
		"weakCoil", "condenser", "lead", "sticking", "thermostatOpen", "slackBelt", "hose", "waterPump"};
	return L;
}

std::string PickCondition(const std::string& Condition, const VehicleSpec& Kind, const Random& R)
{
	if (!Condition.empty() && Condition != "random") return Condition;
	std::vector<std::string> Fit;
	for (const std::string& C : WontRunConditions())
		if (ConditionFits(C, Kind)) Fit.push_back(C);
	if (Fit.empty()) return "batteries";
	return Fit[std::min(Fit.size() - 1, size_t(R() * Fit.size()))];
}
} // namespace DeadIronFix

// The engine faults of fault-finding stage D3.
#include "Fix/EngineFaults.inl"
// (D4) The running gear's faults (Docs/RunningGear.md).
#include "Fix/GearFaults.inl"
