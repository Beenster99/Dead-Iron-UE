// Vehicle upgrades stage V5, part C: ground, crew and workshop kits (Docs/VehicleUpgrades.md "V5: ground,
// crew and workshop kits"). Each kit in the book, on the trucks it is for and refused, with its reason,
// on one too small for it; each does something (nothing cosmetic). Then each doing its job:
//  - the dozer blade, let down on a Drover, levels a track churned into deep ruts as she drives along it,
//    and a Ranger that bellies on the ridge between the ruts drives the bladed track;
//  - the recovery spade, let down, holds a Drover against her heavy winch's full pull, where without it
//    she is dragged across the ground;
//  - the roll cage takes a knock on the Scout's roof and nothing at her bumper;
//  - under a canvas tilt or a hard body the Ranger's load stacks higher than on her bare bed;
//  - the spotlight ring lights the ground all round the Ranger, the searchlight reaches far past her
//    headlamps;
//  - the parts store and the workshop fit-out take their room on the floor (cargo keeps clear), carry
//    their kit, and the fit-out carries a field press.
// The Thane takes the blade and spade too; her tracks are not ported yet (Truck.cpp), so the driving
// proofs here use the Drover.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "simtest.h"
#include "Cargo/Cargo.h"
#include "Ground/DigMap.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"
#include "VehicleUpgrades/GroundKit.h"
#include "VehicleUpgrades/Lamps.h"
#include "VehicleUpgrades/RecoveryGear.h"
#include "VehicleUpgrades/VehicleUpgrades.h"

using namespace DeadIronSim;
using namespace DeadIronVehicleUpgrades;

namespace
{
const char* Kinds[] = {"ranger", "surveyor", "carrier", "drover", "scout", "wayfarer", "colossus", "thane", "sixty", "boxtrailer"};
const char* PartC[] = {"dozerBlade", "recoverySpade", "canvasTilt", "hardBody", "spotlightRing", "searchlight", "rollCage", "partsStore", "workshopFitOut",
	"teaStove", "longRangeWireless"};

// Level firm ground.
class Plain : public ITerrain
{
public:
	double Soft = 0;
	int Surf = SurfaceGrass;
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return Soft; }
	int Surface(double, double) const override { return Surf; }
};

SimWorld World;
const Book* TheBook = nullptr;

struct Rig
{
	Json Tuning;
	VehicleSpec Spec;
	std::unique_ptr<TruckSim> Sim;
	GroundKit Kit;
};

std::unique_ptr<Rig> Make(const std::string& Kind, const std::vector<std::string>& On)
{
	auto R = std::make_unique<Rig>();
	std::string Err;
	Json::ParseFile("Data/Sim/Vehicles/" + Kind + ".json", R->Tuning, &Err);
	for (const std::string& Id : On)
	{
		const Upgrade* U = TheBook->Find(Id);
		if (!U || !ApplyEdits(R->Tuning, *U, 1.0, &Err)) std::printf("  !! %s: %s\n", Id.c_str(), Err.c_str());
	}
	R->Spec.FromJson(R->Tuning, &Err);
	R->Sim = std::make_unique<TruckSim>(R->Spec, World);
	R->Kit.Read(R->Tuning);
	return R;
}

// Her engine started, then Control each 60 Hz tick for Seconds; the ground kit stepped before each small
// step as the game's host does (UDIVehicleUpgradeSubsystem's pulls); Push: a pull on her too (N, world).
template <typename F>
TruckState Drive(Rig& R, const ITerrain& G, FDigMap* Dig, double Z, double Seconds, F Control, GroundKitState* KS = nullptr,
	V3 Push = V3(), V3 PushAt = V3())
{
	TruckState t = R.Sim->NewTruck("t", 0, Z, 0, G);
	GroundKitState Local;
	GroundKitState& S = KS ? *KS : Local;
	const int Ticks = int(Seconds * 60);
	for (int Tick = 0; Tick < Ticks + 90; Tick++)
	{
		t.Master = true;
		t.Starter = !t.Engine.Running && Tick < 90;
		if (Tick >= 90) Control(t, Tick - 90);
		for (int k = 0; k < 4; k++)
		{
			t.Pulls.clear();
			StepGroundKit(R.Kit, S, t, t.Blade, t.Spade, 1.0 / 240, Dig, t.Pulls);
			if (Tick >= 90 && Push.LengthSq() > 0) t.Pulls.push_back({Push, (PushAt - R.Kit.Com).Rotated(t.Rot) + t.Pos});
			R.Sim->Step(t, 1.0 / 240, G, Dig);
		}
	}
	return t;
}

// The deepest rut (m) along the line x = X from z Z0 to Z1.
double Deepest(const FDigMap& D, double X, double Z0, double Z1)
{
	double Most = 0;
	for (double Z = Z0; Z <= Z1; Z += 0.1)
		for (double Dx : {-0.15, 0.0, 0.15}) Most = std::max(Most, D.DepthAt(X + Dx, Z));
	return Most;
}

// Two ruts a heavy truck's wheels cut, 1.8 m apart and Depth deep, from z Z0 to Z1.
void Churn(FDigMap& D, double Z0, double Z1, double Depth)
{
	for (double Z = Z0; Z <= Z1; Z += 0.1)
		for (double X : {-0.9, 0.9}) D.Press(X, Z, Depth);
}

const Json* PartOf(const Json& V, const std::string& Id)
{
	if (const Json* Ps = V.Get("parts"))
		for (const Json& P : Ps->A)
			if (P.Str("id") == Id) return &P;
	return nullptr;
}

V3 Vec(const Json* J) { return J && J->IsArray() ? V3(J->At(0), J->At(1), J->At(2)) : V3(); }

std::vector<PlacedBeam> BeamsOf(const Json& V, const std::string& Upg)
{
	std::vector<PlacedBeam> Out;
	const Json* P = PartOf(V, "upg_" + Upg);
	const Json* Bs = P ? P->Get("beams") : nullptr;
	if (Bs && Bs->IsArray())
		for (const Json& X : Bs->A)
		{
			Beam B;
			B.At = Vec(X.Get("at"));
			B.Yaw = X.Num("yaw");
			B.Dip = X.Num("dip");
			B.Lumens = X.Num("lumens");
			B.Reach = X.Num("reach");
			B.Inner = X.Num("inner");
			B.Outer = X.Num("outer");
			Out.push_back(Place(B, V3()));
		}
	return Out;
}
} // namespace

int main()
{
	std::string Err;
	Book B;
	SIMTEST_CHECK(B.LoadFile("Data/VehicleUpgrades/upgrades.json", &Err), ("the upgrades read " + Err).c_str());
	TheBook = &B;
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), "the world's numbers load");

	SIMTEST_SECTION("Each kit is in the book, on the trucks it is for, refused on one too small, and does something");
	{
		for (const char* Id : PartC)
		{
			const Upgrade* U = B.Find(Id);
			SIMTEST_CHECK(U && U->Family == "role" && B.FamilyOf(*U) && B.FamilyOf(*U)->Stage == "V5", (std::string(Id) + ": in the role kits (V5)").c_str());
			if (!U) continue;
			const bool bDoes = !U->Edits.empty() || U->GuardShare > 0 || !U->Kit.empty() || !U->Controls.empty() || !U->Beams.empty() || U->Press || U->Generator || !U->Use.empty();
			SIMTEST_CHECK(bDoes, (std::string(Id) + ": changes her numbers, guards her, carries kit, a press, a generator, a switch or a use (nothing cosmetic)").c_str());
			int On = 0;
			for (const char* K : Kinds)
			{
				Points P;
				if (!P.LoadFile(std::string("Data/Vehicles/") + K + "/points.json")) continue;
				Json Sim;
				const bool bSim = Json::ParseFile(std::string("Data/Sim/Vehicles/") + K + ".json", Sim);
				const bool bEngine = std::string(K) != "boxtrailer" && std::string(K) != "sixty";
				const FitResult F = Fits(*U, K, P, bEngine, bSim ? &Sim : nullptr);
				if (!F) continue;
				++On;
				Json J = Sim;
				SIMTEST_CHECK(!bSim || ApplyEdits(J, *U, 1.0, &Err), (std::string(Id) + " on the " + K + ": its edits apply " + Err).c_str());
			}
			SIMTEST_CHECK(On >= 1, (std::string(Id) + ": fits at least one kind").c_str());
		}
		const auto Takes = [&](const char* Id, const char* K) {
			Points P;
			P.LoadFile(std::string("Data/Vehicles/") + K + "/points.json");
			return Fits(*B.Find(Id), K, P, std::string(K) != "boxtrailer");
		};
		for (const char* K : {"thane", "colossus", "drover"})
		{
			SIMTEST_CHECK(bool(Takes("dozerBlade", K)), (std::string("the ") + K + " takes the dozer blade").c_str());
			SIMTEST_CHECK(bool(Takes("recoverySpade", K)), (std::string("the ") + K + " takes the recovery spade").c_str());
		}
		const FitResult Small = Takes("dozerBlade", "ranger");
		SIMTEST_CHECK(!Small && Small.Why == "she has no blade mounts to bolt it to", ("a Ranger is refused the blade: \"" + Small.Why + "\"").c_str());
		const FitResult Scout = Takes("recoverySpade", "scout");
		SIMTEST_CHECK(!Scout && !Scout.Why.empty(), ("a Scout is refused the spade: \"" + Scout.Why + "\"").c_str());
		SIMTEST_CHECK(bool(Takes("canvasTilt", "ranger")) && !Takes("canvasTilt", "scout"), "the tilt is the Ranger's own");
		SIMTEST_CHECK(bool(Takes("rollCage", "scout")) && !Takes("rollCage", "ranger"), "the roll cage is the Scout's own");
		SIMTEST_CHECK(bool(Takes("workshopFitOut", "boxtrailer")) && !Takes("workshopFitOut", "ranger"), "the workshop fit-out is the box trailer's own");
		// (The 0.13.0 playtest: a searchlight and amber beacons for every truck, each on its own switch.)
		for (const char* K : {"ranger", "surveyor", "carrier", "drover", "scout", "wayfarer", "colossus", "thane"})
		{
			SIMTEST_CHECK(bool(Takes("searchlight", K)) && bool(Takes("amberBeacons", K)), (std::string("the ") + K + " takes the searchlight and the amber beacons").c_str());
			Json V;
			Json::ParseFile(std::string("Data/Vehicles/") + K + "/vehicle.json", V);
			const Json* Sl = PartOf(V, "upg_searchlight");
			const Json* Bc = PartOf(V, "upg_amberBeacons");
			const Json* Ctl = Sl ? Sl->Get("controls") : nullptr;
			const Json* Mv = Sl ? Sl->Get("moving") : nullptr;
			SIMTEST_CHECK(Sl && Sl->Get("search") && Mv && Mv->IsArray() && Mv->A.size() == 2 && Ctl && Ctl->IsArray() && Ctl->A.size() == 1 && Ctl->A[0].Str("id") == "searchlight",
				(std::string("the ") + K + "'s searchlight turns (a yoke and a lamp) on its own switch").c_str());
			const Json* Bm = Bc ? Bc->Get("beams") : nullptr;
			const Json* Bs = Bc ? Bc->Get("controls") : nullptr;
			SIMTEST_CHECK(Bm && Bm->IsArray() && Bm->A.size() == 2 && Bm->A[0].Str("switch") == "beacon" && Bs && Bs->IsArray() && Bs->A.size() == 1 && Bs->A[0].Str("id") == "beacons",
				(std::string("the ") + K + "'s two beacons on their own switch").c_str());
			if (Ctl && Bs && Ctl->IsArray() && Bs->IsArray() && !Ctl->A.empty() && !Bs->A.empty())
			{
				const V3 A = Vec(Ctl->A[0].Get("at")), Bv = Vec(Bs->A[0].Get("at"));
				SIMTEST_CHECK((A - Bv).Length() > 0.05, (std::string("the ") + K + "'s two switches apart on its dash").c_str());
			}
		}
		SIMTEST_CHECK(!Takes("searchlight", "boxtrailer") && !Takes("amberBeacons", "boxtrailer"), "a trailer has no dash for their switches");
		SIMTEST_CHECK(!Overlap(*B.Find("amberBeacons"), *B.Find("roofRack")) && !Overlap(*B.Find("amberBeacons"), *B.Find("stackExhaust")) && Overlap(*B.Find("amberBeacons"), *B.Find("amberBeacons")),
			"the beacons take only their two corners of a roof (a rack and a stack exhaust beside them)");
		{
			// Each beacon on its own switch adds its load to her batteries, as the searchlight does on its own.
			auto Bare = Make("ranger", {}), Lit = Make("ranger", {"searchlight", "amberBeacons"});
			SIMTEST_CHECK(Lit->Spec.Lamps.Search > 0 && Lit->Spec.Lamps.Beacons > 0 && Bare->Spec.Lamps.Search == 0 && Lit->Spec.Lamps.Extra == Bare->Spec.Lamps.Extra,
				"the searchlight and beacons load her batteries on their own switches, not her lamps switch");
		}
		SIMTEST_CHECK(B.Find("canvasTilt")->Slot == "bedBody" && B.Find("hardBody")->Slot == "bedBody", "a tilt or a hard body, not both");
		Points Bt;
		Bt.LoadFile("Data/Vehicles/boxtrailer/points.json");
		SIMTEST_CHECK(B.Find("workshopFitOut")->Mass <= Bt.AllowanceKg, "the fit-out is within the box trailer's allowance");
		// Her vehicle.json puts the switches in her cab, the fit-out's press on her floor.
		for (const char* K : {"thane", "colossus", "drover"})
		{
			Json V;
			Json::ParseFile(std::string("Data/Vehicles/") + K + "/vehicle.json", V);
			const Json* Bl = PartOf(V, "upg_dozerBlade");
			const Json* Sp = PartOf(V, "upg_recoverySpade");
			const Json* Cb = Bl ? Bl->Get("controls") : nullptr;
			const Json* Cs = Sp ? Sp->Get("controls") : nullptr;
			SIMTEST_CHECK(Cb && Cb->A.size() == 1 && Cb->A[0].Str("id") == "blade" && Cs && Cs->A.size() == 1 && Cs->A[0].Str("id") == "spade",
				(std::string("the ") + K + "'s blade and spade switches are in her cab").c_str());
		}
		Json V;
		Json::ParseFile("Data/Vehicles/boxtrailer/vehicle.json", V);
		const Json* Fo = PartOf(V, "upg_workshopFitOut");
		SIMTEST_CHECK(Fo && Fo->Get("press") && Fo->Get("press")->IsArray(), "the fit-out's field press has its place on the trailer");
		SIMTEST_CHECK(B.Find("workshopFitOut")->Generator && Fo && Fo->Get("generator") && Fo->Get("generator")->IsArray(),
			"the fit-out's generator has its place on the trailer");
		// The tea stove: the Wayfarer's, waits for morning; the long-range wireless: the Scout's, through her wireless set.
		SIMTEST_CHECK(bool(Takes("teaStove", "wayfarer")) && !Takes("teaStove", "ranger") && B.Find("teaStove")->Use == "morning",
			"the tea stove is the Wayfarer's own, and waits for morning");
		const Upgrade* Lr = B.Find("longRangeWireless");
		SIMTEST_CHECK(Lr && bool(Takes("longRangeWireless", "scout")) && !Takes("longRangeWireless", "ranger"), "the long-range wireless is the Scout's own");
		if (Lr)
		{
			const Fitted Alone = {{"longRangeWireless", 1.0}};
			const Fitted With = {{"wirelessSet", 1.0}, {"longRangeWireless", 1.0}};
			const std::string Why = Lacks(B, *Lr, Alone);
			std::printf("       the long-range wireless alone: \"%s\"\n", Why.c_str());
			SIMTEST_CHECK(!Why.empty() && Lacks(B, *Lr, With).empty(), "the long-range wireless works only through her wireless set");
			Json Sc;
			Json::ParseFile("Data/Sim/Vehicles/scout.json", Sc);
			VehicleSpec Bare, Ranged;
			Bare.FromJson(Sc, &Err);
			for (const auto& E : Working(B, With))
				if (const Upgrade* U = B.Find(E.first)) ApplyEdits(Sc, *U, E.second, &Err);
			Ranged.FromJson(Sc, &Err);
			SIMTEST_CHECK(Bare.RadioRange == 0 && Ranged.RadioRange > 0.1 && Ranged.RadioRange < 0.5 && Ranged.RadioBearing < 1,
				"with both on, her bearings are sharper and say how far (director_test checks the call)");
		}
	}

	SIMTEST_SECTION("The dozer blade levels a churned track; a Ranger then drives it");
	{
		Plain G;
		G.Soft = 0.1;
		// A track churned 40 cm deep from z -6 to -60 (forward is -z).
		FDigMap D;
		Churn(D, -60, -6, 0.40);
		const double Before = std::max(Deepest(D, -0.9, -55, -10), Deepest(D, 0.9, -55, -10));
		auto Ranger = Make("ranger", {});
		FDigMap Rutted;
		Churn(Rutted, -60, -6, 0.40);
		// (How hard she is thrown about: the most her body turns, once moving.)
		double Rough = 0;
		const auto Away = [&](TruckState& s, int Tick) {
			if (Tick > 120) Rough = std::max(Rough, s.AngVel.Length());
			s.Handbrake = false;
			s.FourWD = true;
			s.Range = 0;
			s.Gear = 1;
			s.Throttle = 0.7;
		};
		const TruckState R0 = Drive(*Ranger, G, &Rutted, 0, 40, Away);
		const double Rough0 = Rough;
		std::printf("       a Ranger on the churned track: %.1f m in 40 s, thrown about at up to %.2f rad/s\n", -R0.Pos.z, Rough0);
		// A Drover with the blade down drives along it at a walk.
		auto Dozer = Make("drover", {"dozerBlade"});
		GroundKitState KS;
		const TruckState T = Drive(*Dozer, G, &D, 0, 120, [&](TruckState& s, int) {
			Away(s, 0);
			s.Throttle = 0.6;
			s.Blade = true;
		}, &KS);
		const double After = std::max(Deepest(D, -0.9, -50, -10), Deepest(D, 0.9, -50, -10));
		std::printf("       the Drover pushed %.1f m with her blade down (%d strokes); ruts %.0f cm deep before, %.1f cm after\n", -T.Pos.z, KS.Passes,
			Before * 100, After * 100);
		SIMTEST_CHECK(-T.Pos.z > 55, "the Drover pushes the length of the track with her blade down");
		SIMTEST_CHECK(Before > 0.35 && After < 0.06, "the blade has levelled the ruts behind it");
		Rough = 0;
		const TruckState R1 = Drive(*Ranger, G, &D, 0, 40, Away);
		std::printf("       the same Ranger on the bladed track: %.1f m in 40 s, thrown about at up to %.2f rad/s\n", -R1.Pos.z, Rough);
		SIMTEST_CHECK(Rough < 0.5 * Rough0 && -R1.Pos.z >= -R0.Pos.z - 1, "the Ranger drives the bladed track smoother than the churned one");
		// Up, it does nothing; down, it drags.
		FDigMap D2;
		Churn(D2, -60, -6, 0.40);
		auto Plain2 = Make("drover", {"dozerBlade"});
		const TruckState Up = Drive(*Plain2, G, &D2, 0, 20, [&](TruckState& s, int) { Away(s, 0); s.Throttle = 0.45; });
		SIMTEST_CHECK(std::max(Deepest(D2, -0.9, -30, -10), Deepest(D2, 0.9, -30, -10)) > 0.3, "with the blade up the ruts stay");
		FDigMap D3;
		const TruckState Down = Drive(*Plain2, G, &D3, 0, 20, [&](TruckState& s, int) { Away(s, 0); s.Throttle = 0.45; s.Blade = true; });
		std::printf("       twenty seconds on clean ground: blade up %.1f m, blade down %.1f m\n", -Up.Pos.z, -Down.Pos.z);
		SIMTEST_CHECK(-Down.Pos.z < -Up.Pos.z, "the blade down drags her");
	}

	SIMTEST_SECTION("The recovery spade holds her against a pull that drags a bare one");
	{
		// A Drover parked with her handbrake on, on wet grass, her own winch's full pull at her fairlead (a
		// truck bogged ahead of her she is winching out) pulling her forward, for twenty seconds.
		Plain G;
		G.Soft = 0.5;
		const double Pull = Make("drover", {})->Tuning.Get("winch")->Num("pull");
		const V3 Fair = Vec(Make("drover", {})->Tuning.Get("winch")->Get("fairlead"));
		double Moved[2] = {0, 0};
		double Held = 0;
		for (int I = 0; I < 2; ++I)
		{
			auto R = Make("drover", {"recoverySpade"});
			GroundKitState KS;
			const TruckState T0 = R->Sim->NewTruck("t", 0, 0, 0, G);
			const TruckState T = Drive(*R, G, nullptr, 0, 20, [&](TruckState& s, int) {
				s.Handbrake = true;
				s.Gear = 0;
				s.Spade = I == 1;
			}, &KS, V3(0, 0, -Pull), Fair);
			Moved[I] = std::fabs(T.Pos.z - T0.Pos.z);
			if (I == 1) Held = KS.Held;
		}
		std::printf("       %.0f kN on her winch for twenty seconds: spade up she moved %.2f m, spade down %.2f m (holding %.0f kN)\n", Pull / 1000,
			Moved[0], Moved[1], Held / 1000);
		SIMTEST_CHECK(Moved[0] > 2.0, "without the spade the pull drags her across the ground");
		SIMTEST_CHECK(Moved[1] < 0.3, "with the spade down she holds");
		// Lifted, she is free again.
		GroundKitState KS;
		GroundKit K;
		auto R = Make("drover", {"recoverySpade"});
		TruckState t = R->Sim->NewTruck("t", 0, 0, 0, G);
		std::vector<OutsideForce> F;
		StepGroundKit(R->Kit, KS, t, false, true, 1.0 / 240, nullptr, F);
		SIMTEST_CHECK(KS.Dug, "let down, its teeth are in");
		F.clear();
		StepGroundKit(R->Kit, KS, t, false, false, 1.0 / 240, nullptr, F);
		SIMTEST_CHECK(!KS.Dug && F.empty(), "lifted, it holds nothing");
		auto Bare = Make("drover", {});
		SIMTEST_CHECK(!Bare->Kit.Any(), "a truck without them has neither");
	}

	SIMTEST_SECTION("The roll cage takes a knock on the Scout's roof");
	{
		Json J;
		Json::ParseFile("Data/Sim/Vehicles/scout.json", J);
		Outline O;
		SIMTEST_CHECK(O.Read(J), "her outline reads");
		const Fitted With = {{"rollCage", 1.0}};
		const double High = O.RubY + 1.1;
		SIMTEST_CHECK(GuardKnock(B, With, O, V3(0, High, 0), V3(0, -1, 0)).Taken > 0.7, "from above, on her roof");
		SIMTEST_CHECK(GuardKnock(B, With, O, V3(-O.Sides, High, 0), V3(1, 0, 0)).Taken > 0.7, "on her side up high (rolled over)");
		SIMTEST_CHECK(GuardKnock(B, With, O, V3(0, O.RubY - 0.2, O.FrontZ), V3(0, 0, 1)).Taken == 0, "nothing at her bumper");
		SIMTEST_CHECK(GuardKnock(B, {{"rollCage", 0.0}}, O, V3(0, High, 0), V3(0, -1, 0)).Taken == 0, "a worn-out cage takes nothing");
	}

	SIMTEST_SECTION("Under a tilt or a hard body the Ranger's load stacks higher");
	{
		DeadIronCargo::Tuning Tu;
		Tu.LoadFile("Data/Cargo/cargo.json");
		DeadIronCargo::Shape Tall;
		Tall.HX = 0.3;
		Tall.HZ = 0.3;
		Tall.H = 1.4;
		for (const char* Body : {"", "canvasTilt", "hardBody"})
		{
			auto R = Make("ranger", *Body ? std::vector<std::string>{Body} : std::vector<std::string>{});
			const Json* L = R->Tuning.Get("loadFloor");
			DeadIronCargo::Floor F;
			F.X = L->Num("x");
			F.Z0 = L->Get("z")->At(0);
			F.Z1 = L->Get("z")->At(1);
			F.Y = L->Num("y");
			F.High = L->Num("high");
			const bool bFits = DeadIronCargo::RoomFor(F, {}, {}, Tall, 0, 1.5, 0, Tu).has_value();
			const std::string What = *Body ? Body : "her bare bed";
			SIMTEST_CHECK(bFits == (*Body != 0), (What + (bFits ? ": a 1.4 m tall part stands in it" : ": a 1.4 m tall part is too tall to carry")).c_str());
		}
	}

	SIMTEST_SECTION("The spotlight ring lights all round the Ranger; the searchlight reaches far");
	{
		Json V;
		Json::ParseFile("Data/Vehicles/ranger/vehicle.json", V);
		const std::vector<PlacedBeam> Ring = BeamsOf(V, "spotlightRing");
		SIMTEST_CHECK(Ring.size() == 4, "four lamps on the ring");
		const double Nose = -3.42, Tail = 3.52;
		const double Ahead = ReachAhead(Ring, 0, Nose), Behind = ReachBehind(Ring, 0, Tail);
		double Side = 0;
		for (double X = 1.2; X < 40; X += 0.25)
			if (GroundLux(Ring, X, 0.6) >= LitLux && GroundLux(Ring, -X, 0.6) >= LitLux) Side = X;
		std::printf("       spotlight ring: lit %.1f m ahead, %.1f m behind, %.1f m out each side\n", Ahead, Behind, Side);
		SIMTEST_CHECK(Ahead > 10 && Behind > 10 && Side > 10, "the ground lit ahead, behind and both sides");
		Json S;
		Json::ParseFile("Data/Vehicles/scout/vehicle.json", S);
		const std::vector<PlacedBeam> Search = BeamsOf(S, "searchlight");
		std::vector<PlacedBeam> Head;
		for (const char* Id : {"lampL", "lampR"})
			if (const Json* P = PartOf(S, Id))
			{
				const V3 Lo = Vec(P->Get("bounds")->Get("min")), Hi = Vec(P->Get("bounds")->Get("max"));
				Head.push_back(Headlamp(DesignOf(V3((Lo.x + Hi.x) / 2, (Lo.y + Hi.y) / 2, Hi.z + 0.02))));
			}
		const double ScoutNose = -1.9;
		const double HeadReach = ReachAhead(Head, 0, ScoutNose), SearchReach = ReachAhead(Search, 0, ScoutNose);
		std::printf("       the Scout's headlamps reach %.0f m, her searchlight %.0f m\n", HeadReach, SearchReach);
		SIMTEST_CHECK(Search.size() == 1 && SearchReach > 4 * HeadReach && SearchReach > 60, "the searchlight reaches far past her headlamps");
	}

	SIMTEST_SECTION("The parts store and the workshop fit-out take their room on the floor and carry their kit");
	{
		const Upgrade* St = B.Find("partsStore");
		const Upgrade* Wk = B.Find("workshopFitOut");
		SIMTEST_CHECK(St && St->Takes.size() == 2 && St->Kit.size() >= 1, "the parts store's racks take the floor's sides and carry straps and a rope");
		SIMTEST_CHECK(Wk && Wk->Press && Wk->Takes.size() == 4, "the fit-out carries a field press and takes four rooms (bench, shelving, press, generator)");
		const Upgrade* Tea = B.Find("teaStove");
		SIMTEST_CHECK(Tea && Tea->Takes.size() == 1, "the tea stove takes its room on the Wayfarer's floor");
		// A part laid on the trailer's floor goes clear of them.
		DeadIronCargo::Tuning Tu;
		Tu.LoadFile("Data/Cargo/cargo.json");
		Json J;
		Json::ParseFile("Data/Sim/Vehicles/boxtrailer.json", J);
		const Json* L = J.Get("loadFloor");
		DeadIronCargo::Floor F;
		F.X = L->Num("x");
		F.Z0 = L->Get("z")->At(0);
		F.Z1 = L->Get("z")->At(1);
		F.Y = L->Num("y");
		F.Top = L->Num("top");
		std::vector<DeadIronCargo::Room> Rooms;
		for (const auto& R : Wk->Takes) Rooms.push_back({R[0], R[1], R[2], R[3]});
		DeadIronCargo::Shape Box;
		Box.HX = 0.25;
		Box.HZ = 0.25;
		Box.H = 0.3;
		const auto At = DeadIronCargo::RoomFor(F, Rooms, {}, Box, 0, -1.2, 0, Tu);
		bool bClear = At.has_value();
		if (At)
			for (const auto& R : Rooms)
				if (At->X + Box.HX > R.X0 && At->X - Box.HX < R.X1 && At->Z + Box.HZ > R.Z0 && At->Z - Box.HZ < R.Z1) bClear = false;
		SIMTEST_CHECK(bClear, "asked for at the bench, a part goes on the floor clear of the fit-out");
	}
	return SimTest::Finish("role_kits_test");
}
