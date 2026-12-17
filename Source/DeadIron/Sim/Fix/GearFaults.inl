// RUNNING GEAR FAULTS (fault-finding board stage D4, Docs/RunningGear.md): what each is, how it is dealt and
// whether she has it, as Faults.h's FaultDef. What each DOES is the truck sim's (Sim/Vehicle/RunningGear.h);
// here, as everywhere in Fix, only her state is set. Each lives on a part of its own (a place in vehicle.json
// written by Tools/vehicles/running_parts.py), so a new part from the parts book mends it.
//
// Included at the end of Faults.cpp (not built on its own), so everything that builds the fault list from
// Faults.cpp gets these without listing another file. Their FaultDef slots are the truck sim's slots, one per
// family of places ("hubs" for hub0..hub5): a kind has the slot when she has the places (Data/Sim/Vehicles).
#include "Vehicle/RunningGear.h"

namespace DeadIronFix
{
namespace GearFaultsDetail
{
using DeadIronSim::RunningGear::DamperPlace;
using DeadIronSim::RunningGear::HalfShaftPlace;
using DeadIronSim::RunningGear::HosePlace;
using DeadIronSim::RunningGear::HubPlace;
using DeadIronSim::RunningGear::ShacklePlace;
using DeadIronSim::RunningGear::ShoesPlace;
using DeadIronSim::RunningGear::SpringPlace;
using DeadIronSim::RunningGear::TrackRodEndPlace;

int Wheels(const FixSpec& S) { return S.Truck && S.Truck->HasRear2 ? 6 : 4; }
// One of her wheels (any), one of her driven rear wheels (2..), one of two.
int AnyWheel(const FixSpec& S, const Random& R) { return std::min(Wheels(S) - 1, int(R() * Wheels(S))); }
int RearWheel(const FixSpec& S, const Random& R) { return 2 + std::min(Wheels(S) - 3, int(R() * (Wheels(S) - 2))); }
int OneOfTwo(const Random& R) { return R() < 0.5 ? 0 : 1; }
double Up(double A, double B, const Random& R) { return A + (B - A) * R(); }
// The most of a fault over a family of places.
double MostOver(const TruckState& T, const char* Stem, int N, const char* Fault)
{
	double M = 0;
	for (int i = 0; i < N; i++) M = std::max(M, T.FaultIn((std::string(Stem) + std::to_string(i)).c_str(), Fault));
	return M;
}

void AddGearFaults(std::vector<FaultDef>& L)
{
	using T_ = TruckState;
	using F_ = FixState;
	using S_ = FixSpec;
	// ---- charging and lamps ----
	L.push_back({"wornDynamo", ESystem::Electrical, "charging", 2,
		"Her dynamo's brushes are worn to nothing: running, it charges nothing, the volts stay at the batteries' own and they run down.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("charging", "brushes", Up(0.85, 1, R)); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("charging", "brushes"); }});
	L.push_back({"deadRegulator", ESystem::Electrical, "regulator", 2,
		"Her regulator (the control box) has failed open: the dynamo turns but nothing reaches the batteries.", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("regulator", "dead", 1); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("regulator", "dead"); }});
	L.push_back({"overcharging", ESystem::Electrical, "regulator", 2,
		"Her regulator's points have stuck shut: the dynamo charges flat out, the volts read high running and the batteries boil.", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("regulator", "stuck", 1); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("regulator", "stuck"); }});
	L.push_back({"blownFuse", ESystem::Electrical, "fuses", 1,
		"The fuse for her head and tail lamps has blown: both lamps dead, though the bulbs are good.", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("fuse0", "blown", 1); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("fuse0", "blown"); }});
	L.push_back({"deadBulb", ESystem::Electrical, "bulbs", 1,
		"A headlamp's bulb has gone: one lamp dark, the other lit.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault(OneOfTwo(R) ? "bulbR" : "bulbL", "dead", 1); },
		[](const T_& T, const F_&, const S_&) { return std::max(T.FaultIn("bulbL", "dead"), T.FaultIn("bulbR", "dead")); }});
	L.push_back({"badEarth", ESystem::Electrical, "earthStrap", 1,
		"Her engine's earth strap is corroded through: dim lamps, a slow crank, and the dynamo only half charges.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("earthStrap", "corroded", Up(0.85, 1, R)); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("earthStrap", "corroded"); }});
	// ---- clutch and gearbox ----
	L.push_back({"slippingClutch", ESystem::Drivetrain, "clutch", 3,
		"Her clutch plate is worn thin: under load the revs rise and she doesn't pick up; in top gear against the brakes she won't stall.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("clutch", "worn", Up(0.85, 1, R)); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("clutch", "worn"); }});
	L.push_back({"stuckClutch", ESystem::Drivetrain, "clutch", 1,
		"Her clutch plate has rusted to the flywheel from standing: put in gear she lurches off at once, and stalls whenever she stops. Freed by driving against the brakes.", true, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("clutch", "stuck", 1); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("clutch", "stuck"); }});
	L.push_back({"wornReleaseBearing", ESystem::Drivetrain, "releaseBearing", 3,
		"Her clutch release bearing is worn: a rumbling squeal while the clutch is out with her running, gone when it's in.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("releaseBearing", "worn", Up(0.75, 1, R)); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("releaseBearing", "worn"); }});
	L.push_back({"lowGearboxOil", ESystem::Drivetrain, "gearbox", 1,
		"Her gearbox is low on oil: it whines in every gear, louder with speed. Top it up at the level plug with gear oil.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("gearbox", "low", Up(0.6, 0.85, R)); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("gearbox", "low") > 0.35 ? T.FaultIn("gearbox", "low") : 0.0; }});
	L.push_back({"wornSynchro", ESystem::Drivetrain, "gearbox", 4,
		"Her gearbox's synchromesh is worn: the gears crunch going in on the move and she jumps out of gear on the overrun.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("gearbox", "synchro", Up(0.75, 1, R)); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("gearbox", "synchro") > 0.3 ? T.FaultIn("gearbox", "synchro") : 0.0; }});
	// ---- axles and propeller shafts ----
	L.push_back({"wornJoint", ESystem::Drivetrain, "joints", 2,
		"A universal joint on a propeller shaft is worn: a clunk underneath each time the drive takes up, and a vibration at speed.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault(R() < 0.7 ? "joint1" : "joint0", "worn", Up(0.8, 1, R)); },
		[](const T_& T, const F_&, const S_&) { return std::max(T.FaultIn("joint0", "worn"), T.FaultIn("joint1", "worn")); }});
	// (V3 M7, Docs/V3.md: the research pilot's, dealt only by name, so bEstate false.)
	L.push_back({"bentPropShaft", ESystem::Drivetrain, "joints", 2,
		"Her rear propeller shaft (the long one, most often hit) is bent out of true: a vibration through her that rises with road speed (not the revs), and the shaft whirls as it turns. A new propeller shaft.", false, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("shaft1", "bent", Up(0.8, 1, R)); },
		[](const T_& T, const F_&, const S_&) { return MostOver(T, "shaft", 2, "bent"); }});
	L.push_back({"bentTransferLinkage", ESystem::Drivetrain, "gearbox", 2,
		"The linkage from her range and front drive levers to the transfer box is bent: the levers stop short, so low range and the front drive never go in. A new gearbox and transfer box (the linkage comes on it).", false, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("gearbox", "linkage", 1); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("gearbox") ? 0.0 : T.FaultIn("gearbox", "linkage"); }});
	L.push_back({"rumblingBearing", ESystem::Drivetrain, "hubs", 2,
		"A wheel bearing is worn: a rumble that rises with road speed (not the revs), the hub hot after a run, and the wheel rocks on its hub.", true, true,
		[](T_& T, F_&, const S_& S, const Random& R) { T.SetFault(HubPlace(AnyWheel(S, R)).c_str(), "worn", Up(0.8, 1, R)); },
		[](const T_& T, const F_&, const S_&) { return MostOver(T, "hub", 6, "worn"); }});
	L.push_back({"lowAxleOil", ESystem::Drivetrain, "axleRear", 1,
		"Her rear axle is low on oil: a whine from the back that rises with road speed, worst off the throttle. Top it up at the filler plug with gear oil.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("axle1", "low", Up(0.6, 0.85, R)); },
		[](const T_& T, const F_&, const S_&) {
			const double M = std::max(T.FaultIn("axle1", "low"), T.FaultIn("axle2", "low"));
			return M > 0.35 ? M : 0.0;
		}});
	// (The Morvern Gunner's, Docs/NewVehicles.md N2b: dealt only by name, so bEstate false.)
	L.push_back({"stuckDiffLock", ESystem::Drivetrain, "axleRear", 2,
		"Her rear diff lock is stuck in: the switch is off but both rear wheels still turn together, so she scrubs and hops round tight turns on firm ground and wears her rear tyres. A new rear axle.", false, true,
		[](T_& T, F_&, const S_&, const Random&) { T.SetFault("axle1", "lock", 1); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("axle1") ? 0.0 : T.FaultIn("axle1", "lock"); }});
	L.push_back({"brokenHalfShaft", ESystem::Drivetrain, "halfShafts", 2,
		"A rear half shaft has snapped: the engine pulls, the propeller shaft turns, and the rear wheels don't (with the diff locked, one of them does).", true, true,
		[](T_& T, F_&, const S_& S, const Random& R) { T.SetFault(HalfShaftPlace(RearWheel(S, R)).c_str(), "broken", 1); },
		[](const T_& T, const F_&, const S_&) { return MostOver(T, "halfShaft", 6, "broken"); }});
	L.push_back({"leakingAxleSeal", ESystem::Drivetrain, "halfShafts", 2,
		"A rear half shaft's oil seal leaks: gear oil runs out of the axle down the inside of that wheel, and soaks its brake shoes in time.", true, true,
		[](T_& T, F_&, const S_& S, const Random& R) { T.SetFault(HalfShaftPlace(RearWheel(S, R)).c_str(), "seal", Up(0.7, 1, R)); },
		[](const T_& T, const F_&, const S_&) { return MostOver(T, "halfShaft", 6, "seal"); }});
	// ---- brakes ----
	L.push_back({"wornShoes", ESystem::Brakes, "brakes", 2,
		"The brake shoes on one axle are worn down to the rivets: the brakes are weak and grind as she stops.", true, true,
		[](T_& T, F_&, const S_& S, const Random& R) {
			const int Axle = std::min(Wheels(S) / 2 - 1, int(R() * (Wheels(S) / 2)));
			const double W = Up(0.85, 1, R);
			for (int i = Axle * 2; i < Axle * 2 + 2; i++) T.SetFault(ShoesPlace(i).c_str(), "worn", W);
		},
		[](const T_& T, const F_&, const S_&) { return MostOver(T, "shoes", 6, "worn"); }});
	L.push_back({"seizedShoe", ESystem::Brakes, "brakes", 2,
		"A brake shoe has seized on in its drum: that wheel drags all the time, she pulls to it, and its drum is hot after a run. It does not wear free.", true, true,
		[](T_& T, F_&, const S_& S, const Random& R) { T.SetFault(ShoesPlace(AnyWheel(S, R)).c_str(), "seized", 1); },
		[](const T_& T, const F_&, const S_&) { return MostOver(T, "shoes", 6, "seized"); }});
	L.push_back({"oilyShoes", ESystem::Brakes, "brakes", 2,
		"One wheel's brake shoes are soaked in oil (from a leaking half shaft seal, now or before): that brake hardly bites and she pulls away from it.", true, true,
		[](T_& T, F_&, const S_& S, const Random& R) { T.SetFault(ShoesPlace(RearWheel(S, R)).c_str(), "oily", Up(0.75, 1, R)); },
		[](const T_& T, const F_&, const S_&) {
			const double M = MostOver(T, "shoes", 6, "oily");
			return M > 0.3 ? M : 0.0;
		}});
	L.push_back({"brakeFluidLeak", ESystem::Brakes, "brakeHoses", 2,
		"A flexible brake hose has perished and weeps brake fluid at its wheel: the level drops, and as it runs low the pedal goes to the floor.", true, true,
		[](T_& T, F_&, const S_& S, const Random& R) {
			T.SetFault(HosePlace(AnyWheel(S, R)).c_str(), "perished", Up(0.7, 1, R));
			T.SetFault("masterCylinder", "low", std::max(T.FaultIn("masterCylinder", "low"), Up(0.3, 0.5, R)));
		},
		[](const T_& T, const F_&, const S_&) { return MostOver(T, "brakeHose", 6, "perished"); }});
	L.push_back({"airInBrakes", ESystem::Brakes, "masterCylinder", 1,
		"Air in her brake pipes: the pedal is soft and spongy and she stops weakly, though no fluid is lost. Bleed her brakes.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("masterCylinder", "air", Up(0.75, 1, R)); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("masterCylinder", "air") > 0.2 ? T.FaultIn("masterCylinder", "air") : 0.0; }});
	// (V3 M7b, Docs/V3.md: the Surveyor III's air-assisted brakes; only kinds with the air kit's places.)
	L.push_back({"weakAirCompressor", ESystem::Brakes, "airCompressor", 2,
		"Her brake air compressor is tired (worn rings and valves): the air gauge creeps up slowly after a start and the brakes stay heavy and weak till it gets there. A new air compressor.", false, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("airCompressor", "worn", Up(0.8, 1, R)); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("airCompressor") ? 0.0 : T.FaultIn("airCompressor", "worn"); }});
	L.push_back({"leakingBrakeAirLine", ESystem::Brakes, "airLine", 2,
		"Her brake air line is cracked at a union: a hiss under her cab, the air gauge slow to build running and falling fast once she stops, the brakes weak. A new air line.", false, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("airLine", "leak", Up(0.75, 1, R)); },
		[](const T_& T, const F_&, const S_&) { return T.IsGone("airLine") ? 0.0 : T.FaultIn("airLine", "leak"); }});
	// ---- steering and suspension ----
	L.push_back({"wornTrackRodEnd", ESystem::Steering, "trackRodEnds", 2,
		"A track rod end's ball joint is worn: free play in the steering, she wanders on the road and knocks over bumps.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault(TrackRodEndPlace(OneOfTwo(R)).c_str(), "worn", Up(0.85, 1, R)); },
		[](const T_& T, const F_&, const S_&) { return std::max(T.FaultIn("trackRodEnd0", "worn"), T.FaultIn("trackRodEnd1", "worn")); }});
	L.push_back({"wornSteeringBox", ESystem::Steering, "steeringBox", 3,
		"Her steering box is worn: a lot of free play at the steering wheel before the road wheels move, and she wanders.", true, true,
		[](T_& T, F_&, const S_&, const Random& R) { T.SetFault("steeringBox", "worn", Up(0.8, 1, R)); },
		[](const T_& T, const F_&, const S_&) { return T.FaultIn("steeringBox", "worn"); }});
	L.push_back({"brokenLeaf", ESystem::Steering, "springs", 2,
		"A leaf in one of her road springs has broken: that corner sits low and thumps on its bump stop over rough ground.", true, true,
		[](T_& T, F_&, const S_& S, const Random& R) { T.SetFault(SpringPlace(AnyWheel(S, R)).c_str(), "leaf", 1); },
		[](const T_& T, const F_&, const S_&) { return MostOver(T, "spring", 6, "leaf"); }});
	L.push_back({"leakingDamper", ESystem::Steering, "dampers", 2,
		"A damper (shock absorber) has lost its oil: that corner bounces on after a bump, and the damper's body is wet with oil.", true, true,
		[](T_& T, F_&, const S_& S, const Random& R) { T.SetFault(DamperPlace(AnyWheel(S, R)).c_str(), "leak", Up(0.85, 0.97, R)); },
		[](const T_& T, const F_&, const S_&) { return MostOver(T, "damper", 6, "leak"); }});
	L.push_back({"wornShackle", ESystem::Steering, "shackles", 2,
		"A spring shackle's pins and bushes are worn: a clunk from that corner over bumps, and the spring's eye moves when she's lifted.", true, true,
		[](T_& T, F_&, const S_& S, const Random& R) { T.SetFault(ShacklePlace(AnyWheel(S, R)).c_str(), "worn", Up(0.8, 1, R)); },
		[](const T_& T, const F_&, const S_&) { return MostOver(T, "shackle", 6, "worn"); }});
}

// The starting conditions that deal each (one fault each; asked for by name, and dealt by age on the
// shop's older trucks: GearWear).
std::vector<std::pair<const char*, std::vector<std::string>>> GearConditions()
{
	return {
		{"dynamo", {"wornDynamo"}},
		{"regulator", {"deadRegulator"}},
		{"overcharge", {"overcharging"}},
		{"fuse", {"blownFuse"}},
		{"bulb", {"deadBulb"}},
		{"earth", {"badEarth"}},
		{"clutchSlip", {"slippingClutch"}},
		{"clutchStuck", {"stuckClutch"}},
		{"releaseBearing", {"wornReleaseBearing"}},
		{"gearOil", {"lowGearboxOil"}},
		{"synchro", {"wornSynchro"}},
		{"joint", {"wornJoint"}},
		{"bearing", {"rumblingBearing"}},
		{"axleOil", {"lowAxleOil"}},
		{"halfShaft", {"brokenHalfShaft"}},
		{"axleSeal", {"leakingAxleSeal"}},
		{"shoes", {"wornShoes"}},
		{"seizedShoe", {"seizedShoe"}},
		{"oilyShoes", {"oilyShoes"}},
		{"brakeLeak", {"brakeFluidLeak"}},
		{"brakeAir", {"airInBrakes"}},
		{"trackRodEnd", {"wornTrackRodEnd"}},
		{"steeringBox", {"wornSteeringBox"}},
		{"leaf", {"brokenLeaf"}},
		{"damper", {"leakingDamper"}},
		{"shackle", {"wornShackle"}},
	};
}
} // namespace GearFaultsDetail

const std::vector<std::string>& RunningGearFaults()
{
	static const std::vector<std::string> L = [] {
		std::vector<FaultDef> D;
		GearFaultsDetail::AddGearFaults(D);
		std::vector<std::string> Ids;
		for (const FaultDef& F : D) Ids.push_back(F.Id);
		return Ids;
	}();
	return L;
}

std::vector<std::string> GearWear(const VehicleSpec& Kind, double Age, const Random& R)
{
	std::vector<std::string> Out;
	if (Age < 0.5) return Out;
	// Wear that comes with age: an old truck that has stood has one or two of these, a wreck two or three. The
	// cheap, common ones most (bulbs, an earth, oil low, a perished hose), the big jobs least.
	struct Odds
	{
		const char* Fault;
		double Weight;
	};
	static const Odds Table[] = {
		{"deadBulb", 3}, {"badEarth", 2}, {"blownFuse", 1}, {"wornDynamo", 1.5}, {"deadRegulator", 0.8}, {"overcharging", 0.5},
		{"lowGearboxOil", 2.5}, {"lowAxleOil", 2.5}, {"stuckClutch", 1.5}, {"slippingClutch", 1}, {"wornReleaseBearing", 0.8}, {"wornSynchro", 0.5},
		{"wornJoint", 1.5}, {"rumblingBearing", 1.2}, {"leakingAxleSeal", 1}, {"brokenHalfShaft", 0.3},
		{"wornShoes", 2}, {"seizedShoe", 1.2}, {"brakeFluidLeak", 1.5}, {"airInBrakes", 1}, {"oilyShoes", 0.5},
		{"wornTrackRodEnd", 1.5}, {"wornSteeringBox", 0.8}, {"brokenLeaf", 1}, {"leakingDamper", 1.5}, {"wornShackle", 1.2},
	};
	const int Count = Age >= 0.95 ? 2 + (R() < 0.5 ? 1 : 0) : Age >= 0.8 ? 1 + (R() < 0.5 ? 1 : 0) : (R() < (Age - 0.5) * 2.5 ? 1 : 0);
	for (int k = 0; k < Count; k++)
	{
		double Total = 0;
		for (const Odds& O : Table)
		{
			const FaultDef* F = FaultById(O.Fault);
			if (F && FaultApplies(*F, Kind) && std::find(Out.begin(), Out.end(), O.Fault) == Out.end()) Total += O.Weight;
		}
		if (Total <= 0) break;
		double Pick = R() * Total;
		for (const Odds& O : Table)
		{
			const FaultDef* F = FaultById(O.Fault);
			if (!F || !FaultApplies(*F, Kind) || std::find(Out.begin(), Out.end(), O.Fault) != Out.end()) continue;
			Pick -= O.Weight;
			if (Pick <= 0)
			{
				Out.push_back(O.Fault);
				break;
			}
		}
	}
	return Out;
}

double ConditionAge(const std::string& Condition)
{
	// (As the parts book's order sheet has them, Data/Shop/prices.json `vehicles`: a rough runner 0.6, one
	// that won't run 0.85 (the yard's starting faults), a wreck 0.97. A sound truck, and the recovery and
	// estate jobs' trucks that were working until they stuck, have none.)
	if (Condition == "neglected") return 0.6;
	if (Condition == "abandoned") return 0.97;
	if (Condition == "batteries" || Condition == "fuel" || Condition == "stop") return 0.85;
	return 0;
}

void DealGearWear(TruckState& T, FixState& F, const FixSpec& S, double Age, const Random& R)
{
	if (!S.Truck) return;
	for (const std::string& Id : GearWear(*S.Truck, Age, R))
		if (const FaultDef* D = FaultById(Id))
			if (D->bModelled) D->Deal(T, F, S, R);
}
} // namespace DeadIronFix
