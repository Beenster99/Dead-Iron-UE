// The towing kits (vehicle upgrades V5, Docs/Haul.md "Towing", Sim/Vehicle/Hitch.h): the Drover's
// underlift lifting a dead Ranger by her front and towing her, the Wayfarer's winch bar towing a Scout on
// all her wheels and steering her, both refusing a truck too heavy for them; the tow pack, heavy drawbar
// and trailer air brakes' numbers; the Colossus's ballast blocks pulling a load she can't without them,
// climbing slower, and not counting against her allowance.
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "simtest.h"
#include "Vehicle/Hitch.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"
#include "VehicleUpgrades/VehicleUpgrades.h"
#include "Workshop/PartsRegister.h"

using namespace DeadIronSim;
using DeadIronVehicleUpgrades::Book;

namespace
{
// Level gravel, or a hill rising Grade in 1 toward -z (her forward) from z = 0.
struct Ground : ITerrain
{
	double Grade = 0;
	int Kind = SurfaceGravel;
	double Height(double, double z) const override { return Grade > 0 && z < 0 ? -z * Grade : 0; }
	double Softness(double, double) const override { return 0; }
	int Surface(double, double) const override { return Kind; }
};

struct Tuned
{
	Json J;
	VehicleSpec Spec;
	std::unique_ptr<TruckSim> Sim;
	HitchSpec Hitch;
};

bool Tune(const Book& B, const std::string& Kind, const std::vector<std::string>& On, const SimWorld& World, Tuned& Out)
{
	if (!Json::ParseFile("Data/Sim/Vehicles/" + Kind + ".json", Out.J)) return false;
	for (const std::string& Id : On)
	{
		const DeadIronVehicleUpgrades::Upgrade* U = B.Find(Id);
		std::string Err;
		if (!U || !DeadIronVehicleUpgrades::ApplyEdits(Out.J, *U, 1.0, &Err))
		{
			std::printf("  %s: %s\n", Id.c_str(), Err.c_str());
			return false;
		}
	}
	if (!Out.Spec.FromJson(Out.J) || !Out.Hitch.FromJson(Out.J)) return false;
	Out.Sim = std::make_unique<TruckSim>(Out.Spec, World);
	return true;
}

// A tug and a truck behind her, stepped as the host steps them (Hitch.h's order).
struct Pair
{
	Tuned *A = nullptr, *B = nullptr;
	TruckState Sa, Sb;
	HitchState Ha, Hb;
	Ground G;

	std::vector<HitchMember> Members()
	{
		return {{&Sa, A->Sim.get(), &A->Hitch, &Ha}, {&Sb, B->Sim.get(), Hb.IsTowed ? &Hb.Towed : &B->Hitch, &Hb}};
	}

	// The truck behind with her front tow points' middle Gap m behind the tug's point P (design).
	void Stand(Tuned& Tug, Tuned& Dead, const V3& P, double Gap)
	{
		A = &Tug;
		B = &Dead;
		Sa = Tug.Sim->NewTruck("tug", 0, 0, 0, G);
		const double PW = Tug.Sim->DesignToWorld(Sa, P).z;
		const HitchSpec Front = TowSpecFor(Dead.J, Tug.Hitch, true);
		Sb = Dead.Sim->NewTruck("dead", 0, PW + Gap - (Front.Pivot.z - Dead.Sim->Kit().Com.z), 0, G);
		Sb.Handbrake = true;
		Ha = HitchState();
		Hb = HitchState();
		for (int i = 0; i < 120; i++) Tick();
	}

	void Tick(double Dt = 1.0 / 60)
	{
		std::vector<HitchMember> M = Members();
		HitchTick(M, Dt);
		M = Members();
		for (const std::vector<size_t>& Grp : HitchStepOrder(M))
			for (int k = 0; k < 4; k++)
			{
				for (size_t i : Grp)
				{
					M[i].S->Pulls.clear();
					HitchForces(M, i, G, M[i].S->Pulls);
				}
				for (size_t i : Grp) M[i].Sim->Step(*M[i].S, Dt / 4, G, nullptr, nullptr);
			}
	}

	std::string Toggle()
	{
		std::vector<HitchMember> M = Members();
		return TowToggle(M, 1, B->J);
	}

	V3 FrontOf() { return B->Sim->DesignToWorld(Sb, TowSpecFor(B->J, A->Hitch, true).Pivot); }

	void Drive(double Seconds, double Throttle = 0.6, double Steer = 0)
	{
		Sa.Master = true;
		Sa.Starter = true;
		for (int i = 0; i < 600 && !Sa.Engine.Running; i++) Tick();
		Sa.Starter = false;
		for (int i = 0; i < 180; i++) Tick(); // (caught: up to her idle before she's put in gear)
		Sa.Handbrake = false;
		Sa.HandPull = 0;
		Sa.Gear = 1;
		Sa.Throttle = Throttle;
		Sa.Steer = Steer;
		for (int i = 0; i < int(Seconds * 60); i++) Tick();
		Sa.Throttle = 0;
		Sa.Steer = 0;
		Sa.Brake = 1;
		for (int i = 0; i < 240; i++) Tick();
		Sa.Brake = 0;
	}
};

// A Colossus in her lowest gear at full throttle, held back by Back N at her tow hook (a load she drags):
// how far she gets in Seconds.
double Drag(Tuned& C, double Ballast, double Back, double Seconds, Ground G, int Range = 0, int Gear = 1)
{
	TruckState S = C.Sim->NewTruck("c", 0, 0, 0, G);
	S.MassOff = -Ballast;
	for (int i = 0; i < 120; i++) C.Sim->Step(S, 1.0 / 60, G, nullptr, nullptr);
	S.Master = true;
	S.Starter = true;
	for (int i = 0; i < 600 && !S.Engine.Running; i++) C.Sim->Step(S, 1.0 / 60, G, nullptr, nullptr);
	S.Starter = false;
	for (int i = 0; i < 180; i++) C.Sim->Step(S, 1.0 / 60, G, nullptr, nullptr);
	S.HandPull = 0;
	S.Range = Range; // (0: her low range, the most pull at her wheels)
	S.Handbrake = false;
	S.Gear = Gear;
	S.Throttle = 1;
	const double Z0 = S.Pos.z;
	for (int i = 0; i < int(Seconds * 240); i++)
	{
		S.Pulls.clear();
		if (Back > 0) S.Pulls.push_back({V3(0, 0, Back).Rotated(S.Rot), C.Sim->DesignToWorld(S, C.Hitch.Hook)});
		C.Sim->Step(S, 1.0 / 240, G, nullptr, nullptr);
	}
	return Z0 - S.Pos.z;
}
} // namespace

int main()
{
	SimWorld World;
	std::string Err;
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), "the world's numbers load");
	Book B;
	SIMTEST_CHECK(B.LoadFile("Data/VehicleUpgrades/upgrades.json", &Err), ("the upgrades read " + Err).c_str());

	SIMTEST_SECTION("The Drover's underlift: a dead Ranger lifted by her front and towed");
	{
		Tuned Bare, Lift, Ranger, Colossus;
		SIMTEST_CHECK(Tune(B, "drover", {}, World, Bare) && Tune(B, "drover", {"underlift"}, World, Lift), "the Drover tunes, with and without");
		SIMTEST_CHECK(Tune(B, "ranger", {}, World, Ranger) && Tune(B, "colossus", {}, World, Colossus), "a Ranger and a Colossus");
		SIMTEST_CHECK(!Bare.Hitch.HasUnderlift && Lift.Hitch.HasUnderlift, "the kit gives her one");
		const V3 Cradle = Lift.Hitch.Underlift;

		Pair P0;
		P0.Stand(Bare, Ranger, Cradle, 0.8);
		const std::string No = P0.Toggle();
		std::printf("  without the kit: \"%s\"\n", No.c_str());
		SIMTEST_CHECK(!No.empty() && !P0.Hb.IsTowed, "no underlift, nothing happens");

		Pair P;
		P.Stand(Lift, Ranger, Cradle, 0.8);
		const double Y0 = P.FrontOf().y;
		const std::string Why = P.Toggle();
		SIMTEST_CHECK(Why.empty() && P.Hb.IsTowed && P.Hb.Tug == &P.Sa, ("on the underlift: \"" + Why + "\"").c_str());
		SIMTEST_CHECK(!P.Sb.Handbrake, "her handbrake off");
		for (int i = 0; i < 60 * 6; i++) P.Tick();
		const double Up = P.FrontOf().y - Y0;
		std::printf("  her front lifted %.2f m, front wheels %s\n", Up, !P.Sb.Wheels[0].Contact && !P.Sb.Wheels[1].Contact ? "clear" : "ON THE GROUND");
		// (Her front wheels hang clear. Since the 0.17.0 playtest her springs droop further, so her body rises a
		// little more before they come up.)
		SIMTEST_CHECK(Up > 0.15 && !P.Sb.Wheels[0].Contact && !P.Sb.Wheels[1].Contact, "her front lifted clear");
		const double Za = P.Sa.Pos.z, Zb = P.Sb.Pos.z;
		P.Drive(15);
		const double Ma = Za - P.Sa.Pos.z, Mb = Zb - P.Sb.Pos.z;
		std::printf("  the Drover went %.1f m, the Ranger %.1f m; her front %.2f m up\n", Ma, Mb, P.FrontOf().y - Y0);
		SIMTEST_CHECK(Ma > 15 && std::fabs(Ma - Mb) < 1.0, "she was towed with the Drover");
		SIMTEST_CHECK(P.FrontOf().y - Y0 > 0.15, "still lifted");
		SIMTEST_CHECK(P.Toggle().empty() && !P.Hb.IsTowed && P.Sb.Handbrake, "let down off it, her handbrake on");
		for (int i = 0; i < 60 * 3; i++) P.Tick();
		SIMTEST_CHECK(std::fabs(P.FrontOf().y - Y0) < 0.1, "set down on her wheels");

		Pair P2;
		P2.Stand(Lift, Colossus, Cradle, 0.8);
		const std::string Heavy = P2.Toggle();
		std::printf("  a Colossus: \"%s\"\n", Heavy.c_str());
		SIMTEST_CHECK(Heavy.find("Too heavy for her underlift") == 0 && !P2.Hb.IsTowed, "a Colossus is too heavy for it");
	}

	SIMTEST_SECTION("The Wayfarer's winch bar: a Scout towed on all her wheels and steered by it");
	{
		Tuned Bar, Pack, Scout, Ranger;
		SIMTEST_CHECK(Tune(B, "wayfarer", {"winchBar"}, World, Bar) && Tune(B, "wayfarer", {"winchBar", "towPack"}, World, Pack), "the Wayfarer tunes");
		SIMTEST_CHECK(Tune(B, "scout", {}, World, Scout) && Tune(B, "ranger", {}, World, Ranger), "a Scout and a Ranger");
		SIMTEST_CHECK(Bar.Hitch.HasWinchBar && Bar.Hitch.Rating == 2500, "a winch bar, her drawbar rated 2.5 t");
		SIMTEST_CHECK(Pack.Hitch.Rating == 4000 && std::fabs(Pack.Hitch.TrailerBrake - 1.3) < 1e-9, "the tow pack: 4 t, a trailer's brakes harder");
		Pair P;
		P.Stand(Bar, Scout, Bar.Hitch.Hook, Bar.Hitch.WinchBar);
		const std::string Why = P.Toggle();
		SIMTEST_CHECK(Why.empty() && P.Hb.IsTowed && !P.Hb.Towed.Ball, ("on the bar: \"" + Why + "\"").c_str());
		const double Za = P.Sa.Pos.z, Zb = P.Sb.Pos.z;
		const double Y0 = P.FrontOf().y;
		P.Drive(12);
		const double Ma = Za - P.Sa.Pos.z, Mb = Zb - P.Sb.Pos.z;
		std::printf("  the Wayfarer went %.1f m, the Scout %.1f m\n", Ma, Mb);
		SIMTEST_CHECK(Ma > 10 && std::fabs(Ma - Mb) < 1.0, "towed with her");
		SIMTEST_CHECK(std::fabs(P.FrontOf().y - Y0) < 0.1, "on all her wheels");
		// Into a bend: the bar steers her after the Wayfarer.
		P.Sa.Gear = 1;
		P.Sa.Handbrake = false;
		P.Sa.Throttle = 0.5;
		P.Sa.Steer = 0.7;
		double Steered = 0;
		for (int i = 0; i < 60 * 6; i++)
		{
			P.Tick();
			Steered = std::fmax(Steered, std::fabs(P.Sb.Steer));
		}
		const V3 Gap = P.FrontOf() - P.A->Sim->DesignToWorld(P.Sa, Bar.Hitch.Hook);
		std::printf("  in the bend her wheel turned to %.2f of lock; the bar %.2f m\n", Steered, Gap.Length());
		SIMTEST_CHECK(Steered > 0.1, "her front wheels follow the bar");
		SIMTEST_CHECK(std::fabs(Gap.Length() - Bar.Hitch.WinchBar) < 0.3, "the bar kept its length");

		Pair P2;
		P2.Stand(Pack, Ranger, Pack.Hitch.Hook, Pack.Hitch.WinchBar);
		const std::string Heavy = P2.Toggle();
		std::printf("  a Ranger: \"%s\"\n", Heavy.c_str());
		SIMTEST_CHECK(Heavy.find("Too heavy for her drawbar") == 0, "a Ranger is too heavy for her drawbar");
	}

	SIMTEST_SECTION("The Colossus: heavy drawbar and trailer air brakes");
	{
		Tuned Own, Kit;
		SIMTEST_CHECK(Tune(B, "colossus", {}, World, Own) && Tune(B, "colossus", {"heavyDrawbar", "trailerAirBrakes"}, World, Kit), "the Colossus tunes");
		SIMTEST_CHECK(Own.Hitch.Rating == 40000 && Kit.Hitch.Rating == 80000, "her drawbar rated 40 t, 80 t with the heavy drawbar");
		SIMTEST_CHECK(Own.Hitch.TrailerBrake == 1 && std::fabs(Kit.Hitch.TrailerBrake - 1.6) < 1e-9, "an air line: her trailer's brakes 1.6 times harder for her pedal");
		// A trailer behind her: its brakes for her pedal at 0.4.
		Tuned Box;
		SIMTEST_CHECK(Tune(B, "boxtrailer", {}, World, Box), "a box trailer");
		for (Tuned* C : {&Own, &Kit})
		{
			Pair P;
			P.A = C;
			P.B = &Box;
			P.Sa = C->Sim->NewTruck("tug", 0, 0, 0, P.G);
			P.Sb = Box.Sim->NewTruck("box", 0, 10, 0, P.G);
			P.Sa.Handbrake = false;
			P.Sa.HandPull = 0;
			std::vector<HitchMember> M = P.Members();
			P.Hb.Tug = &P.Sa;
			P.Sa.Brake = 0.4;
			M = P.Members();
			HitchTick(M, 1.0 / 60);
			std::printf("  %s: her trailer's brakes at %.2f for her pedal at 0.40\n", C == &Own ? "her own" : "air brakes", P.Sb.Brake);
			SIMTEST_NEAR(P.Sb.Brake, C == &Own ? 0.4 : 0.64, 1e-9, "the trailer's brakes");
		}
	}

	SIMTEST_SECTION("The Colossus's ballast blocks: more pull, slower up a hill, outside her allowance");
	{
		Tuned C;
		SIMTEST_CHECK(Tune(B, "colossus", {}, World, C), "the Colossus tunes");
		const DeadIronVehicleUpgrades::Upgrade* U = B.Find("ballastBlocks");
		SIMTEST_CHECK(U && U->Mass == 6000, "six tonnes of blocks");
		Ground Mud; // (wet grass: little grip)
		Mud.Kind = SurfaceGrass;
		double Back = 0;
		double Own = 0, Ballast = 0;
		// The heaviest drag that stops her without the blocks (and not with them).
		for (double F = 60000; F <= 200000; F += 10000)
		{
			Own = Drag(C, 0, F, 10, Mud);
			Ballast = Drag(C, 6000, F, 10, Mud);
			if (Own < 1 && Ballast > 3)
			{
				Back = F;
				break;
			}
		}
		std::printf("  dragging %.0f kN on mud for 10 s: her own %.1f m, ballasted %.1f m\n", Back / 1000, Own, Ballast);
		SIMTEST_CHECK(Back > 0, "the blocks drag a load that stops her without them");
		Ground Hill;
		Hill.Grade = 0.15;
		// (In her fourth, where her engine's power, not her governor, sets how fast she climbs.)
		const double ClimbOwn = Drag(C, 0, 0, 20, Hill, 1, 4), ClimbBallast = Drag(C, 6000, 0, 20, Hill, 1, 4);
		std::printf("  up 15 in 100 in her fourth for 20 s: her own %.1f m, ballasted %.1f m\n", ClimbOwn, ClimbBallast);
		SIMTEST_CHECK(ClimbBallast < ClimbOwn * 0.9, "she climbs slower with them");

		DeadIronWorkshop::Register R;
		SIMTEST_CHECK(R.LoadFile("Data/Vehicles/colossus/vehicle.json"), "her parts register reads");
		const DeadIronWorkshop::Place* P = R.Find("upg_ballastBlocks");
		SIMTEST_CHECK(P && P->Ballast && P->Mass == 6000, "the blocks are ballast in her register");
		DeadIronWorkshop::Teardown T;
		T.Start(R, 0.5);
		SIMTEST_CHECK(R.UpgradeAllowanceKg < 6000, "more than her allowance");
		SIMTEST_CHECK(T.CanFit("colossus", "upg_ballastBlocks") == DeadIronWorkshop::ERefusal::None, "they go on all the same");
		const double Before = R.GoneMass(T.Gone);
		SIMTEST_CHECK(T.Fit("colossus", "upg_ballastBlocks") == DeadIronWorkshop::ERefusal::None && R.UpgradeMass(T.Gone) == 0, "and leave her allowance free");
		SIMTEST_NEAR(R.GoneMass(T.Gone), Before - 6000, 1e-9, "she is six tonnes heavier");
	}
	return SimTest::Finish("tow_test");
}
