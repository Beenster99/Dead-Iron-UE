// The Carrier's deck (Source/DeadIron/Sim/Haul/Deck.h, Docs/Haul.md) and the hauling kits that change it
// (vehicle upgrades V5, Docs/VehicleUpgrades.md "Hauling and towing"): a dead Ranger winched up her ramps
// and home at the headboard; carried away and set down again; too heavy and too long refused; the deck
// winch quicker, hydraulic ramps down at a touch and gentler, a tilt bed taking a truck up that a weak
// winch can't drag up her ramps, deck extensions taking the Surveyor, lashing points holding a truck
// her handbrake can't on a leaning lorry.
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "simtest.h"
#include "Haul/Deck.h"
#include "Recovery/Recovery.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"
#include "VehicleUpgrades/VehicleUpgrades.h"

using namespace DeadIronSim;
using DeadIronVehicleUpgrades::Book;

namespace
{
struct FlatGround : ITerrain
{
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return 0; }
	int Surface(double, double) const override { return SurfaceGravel; }
};

// A kind with some upgrades on: her spec, sim, recovery and hauling numbers, all from one tuning.
struct Tuned
{
	VehicleSpec Spec;
	std::unique_ptr<TruckSim> Sim;
	RecoverySpec Rec;
	HaulSpec Haul;
};

bool Tune(const Book* B, const std::string& Kind, const std::vector<std::string>& On, const SimWorld& World, Tuned& Out)
{
	Json J;
	if (!Json::ParseFile("Data/Sim/Vehicles/" + Kind + ".json", J)) return false;
	for (const std::string& Id : On)
	{
		const DeadIronVehicleUpgrades::Upgrade* U = B ? B->Find(Id) : nullptr;
		std::string Err;
		if (!U || !DeadIronVehicleUpgrades::ApplyEdits(J, *U, 1.0, &Err))
		{
			std::printf("  %s: %s\n", Id.c_str(), Err.c_str());
			return false;
		}
	}
	if (!Out.Spec.FromJson(J) || !Out.Rec.FromJson(J) || !Out.Haul.FromJson(J)) return false;
	Out.Sim = std::make_unique<TruckSim>(Out.Spec, World);
	return true;
}

struct Truck
{
	Tuned* T = nullptr;
	TruckState S;
	DeckState Deck;
	CarriedState C;
	int Slot = -1;
};

// A Carrier and one truck behind her, the truck's front axle `Gap` m behind the foot of her ramps.
struct Yard
{
	FlatGround G;
	KitTuning Kit;
	std::unique_ptr<RecoveryWorld> W;
	Truck Lorry, Dead;
	std::vector<DeckEvent> Seen;
	double PeakTension = 0;
	// Her way along the rails, and what her wheels turned through (as the drawing reads them: spin by radius),
	// while the rails had her (m); and whether they ever turned the wrong way for her going.
	double RailWay = 0, WheelWay = 0;
	bool WrongWay = false;

	std::vector<DeckMember> Members()
	{
		std::vector<DeckMember> M;
		for (Truck* T : {&Lorry, &Dead})
			M.push_back({&T->S, T->T->Sim.get(), &T->T->Haul, T->T->Haul.Deck.Has ? &T->Deck : nullptr, &T->C, T->Slot});
		return M;
	}

	void Tick(double Dt = 1.0 / 60)
	{
		std::vector<DeckMember> M = Members();
		W->BeginTick(Dt, nullptr);
		std::vector<Obstacle> Others;
		Truck* Ts[2] = {&Lorry, &Dead};
		for (int i = 0; i < 2; i++)
		{
			Truck& O = *Ts[i];
			Others.clear();
			// (A carried truck and her lorry are no posts to each other.)
			if (!O.C.Lorry && !Ts[1 - i]->C.Lorry) Ts[1 - i]->T->Sim->AsPosts(Ts[1 - i]->S, Others);
			O.S.Events = 0;
			for (int k = 0; k < 4; k++)
			{
				W->BeforeStep(O.Slot);
				DeckLoads(M, size_t(i), O.S.Pulls);
				O.T->Sim->Step(O.S, Dt / 4, G, nullptr, Others.empty() ? nullptr : &Others, W->Boards(), W->WinchOf(O.Slot));
			}
		}
		W->EndTick(Dt);
		const bool OnRails = Dead.C.Lorry && Dead.C.Settle >= 1;
		const double S0 = Dead.C.S;
		for (const DeckEvent& E : DeckTick(M, W.get(), Dt)) Seen.push_back(E);
		if (OnRails && Dead.C.Lorry && !Dead.S.Wheels.empty())
		{
			// (+ her own forward: her front leads up the rails.)
			const double Way = (Dead.C.S - S0) * (Dead.C.Front ? 1.0 : -1.0);
			double Spin = 0;
			for (const WheelState& Wh : Dead.S.Wheels) Spin += Wh.Omega;
			const double Tread = Spin / double(Dead.S.Wheels.size()) * Dead.T->Spec.Wheel.Radius * Dt;
			RailWay += std::fabs(Way);
			WheelWay += std::fabs(Tread);
			if (std::fabs(Way) > 1e-4 && Way * Tread < 0) WrongWay = true;
		}
		if (const WinchState* w = W->Winch(Lorry.Slot)) PeakTension = std::fmax(PeakTension, Dead.C.Lorry ? w->Tension : 0);
	}

	bool Saw(EDeckEvent K) const
	{
		for (const DeckEvent& E : Seen)
			if (E.Kind == K) return true;
		return false;
	}
	std::string Why(EDeckEvent K) const
	{
		for (const DeckEvent& E : Seen)
			if (E.Kind == K) return E.Why;
		return "";
	}

	bool Setup(Tuned& L, Tuned& D, double Gap)
	{
		std::string Err;
		if (!KitTuning::LoadFile("Data/Sim/Recovery/kit.json", Kit, &Err)) return false;
		W = std::make_unique<RecoveryWorld>(Kit, G);
		Lorry.T = &L;
		Lorry.S = L.Sim->NewTruck("truck-1", 0, 0, 0, G);
		Lorry.Slot = W->AddTruck(&Lorry.S, L.Sim.get(), &L.Rec, false);
		// Her ramps' foot in the world, and the dead truck behind it, facing the same way, nose first.
		const double FootW = L.Sim->DesignToWorld(Lorry.S, V3(0, 0, L.Haul.Deck.FootZ())).z;
		Dead.T = &D;
		const double FrontFromCom = D.Spec.Front.Z - D.Sim->Kit().Com.z;
		Dead.S = D.Sim->NewTruck("truck-2", 0, FootW + Gap - FrontFromCom, 0, G);
		Dead.S.Handbrake = false;
		Dead.S.Gear = 0;
		Dead.Slot = W->AddTruck(&Dead.S, D.Sim.get(), &D.Rec, false);
		for (int i = 0; i < 120; i++) Tick();
		return true;
	}

	// Her engine running at a fast idle (her winch's drum turns with it).
	void Start()
	{
		Lorry.S.Master = true;
		Lorry.S.Starter = true;
		for (int i = 0; i < 600 && !Lorry.S.Engine.Running; i++) Tick();
		Lorry.S.Starter = false;
		Lorry.S.HandThrottle = 0.6;
		for (int i = 0; i < 120; i++) Tick();
	}

	double RampsDown()
	{
		std::vector<DeckMember> M = Members();
		DeckToggleRamps(M, 0);
		double t = 0;
		while (Lorry.Deck.Open < 1 && t < 30)
		{
			Tick();
			t += 1.0 / 60;
		}
		return t;
	}

	bool HookOn()
	{
		const HookRef To = W->Find("truck-2/front");
		V3 P, V;
		if (!W->TowPoint(To, P, V)) return false;
		return W->TakeHook(Lorry.Slot, "p1", &P) && W->CarryHook(Lorry.Slot, "p1", P) && W->AttachHook(Lorry.Slot, "p1", To);
	}

	// Winds in until she is home (or Most s): the time it took, or -1.
	double WindHome(double Most)
	{
		W->Winch(Lorry.Slot)->Lever = 1;
		double t = 0;
		while (t < Most && !(Dead.C.Lorry && Dead.C.Home))
		{
			Tick();
			t += 1.0 / 60;
		}
		W->Winch(Lorry.Slot)->Lever = 0;
		return Dead.C.Home ? t : -1;
	}
};

// A Carrier with Kit on, winching a dead Kind up her ramps: the seconds it took (-1: never home).
double Load(const Book& B, const SimWorld& World, const std::vector<std::string>& Kit, const std::string& Kind, Yard& Y, Tuned& L, Tuned& D, double WinchPull = 0)
{
	if (!Tune(&B, "carrier", Kit, World, L) || !Tune(&B, Kind, {}, World, D)) return -2;
	if (WinchPull > 0) L.Rec.Winch.Pull = WinchPull;
	if (!Y.Setup(L, D, 3.0)) return -2;
	Y.Start();
	Y.RampsDown();
	if (!Y.HookOn()) return -3;
	return Y.WindHome(240);
}
} // namespace

int main()
{
	std::string Err;
	SimWorld World;
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), "the world's numbers load");
	Book B;
	SIMTEST_CHECK(B.LoadFile("Data/VehicleUpgrades/upgrades.json", &Err), ("the upgrades read " + Err).c_str());

	// ---- her deck as she comes ----
	HaulSpec H;
	SIMTEST_CHECK(HaulSpec::LoadFile("Data/Sim/Vehicles/carrier.json", H, &Err) && H.Deck.Has, "the Carrier has a deck");
	// (15 Dec 2026, the person: "the lashing rings should be standard on the carrier!" Ratchet straps by hand, as the
	// car transporter's, and her lashing points kit on her as she comes: Data/Vehicles/carrier, upg_lashingPoints.)
	SIMTEST_CHECK(H.Deck.LashRings > 0 && H.Deck.StrapsToLash == 4, "her deck has lashing rings as standard; four straps hold a truck");
	SIMTEST_NEAR(H.Deck.FootZ(), 9.7, 0.01, "her ramps' foot where Dead Iron's is (9.7 m behind her middle)");
	SIMTEST_NEAR(H.Deck.Rail(9.7), 0.0, 1e-6, "the rails start on the ground at the foot");
	SIMTEST_NEAR(H.Deck.Rail(7.3), 0.95, 1e-6, "up the ramps to her hinge");
	SIMTEST_NEAR(H.Deck.Rail(4.0), 1.35, 1e-6, "level along her deck");
	{
		HaulSpec R;
		SIMTEST_CHECK(HaulSpec::LoadFile("Data/Sim/Vehicles/ranger.json", R, &Err) && !R.Deck.Has, "a Ranger has none");
	}
	// Her ramps' control box (0.8.0, the person: "the buttons to put these up and down needs to be more
	// obvious and mounted on the side"): on her right side, at hand height, just ahead of her tail, where the
	// ramps standing up behind her tail never reach it. The Sixty's the same.
	for (const char* Kind : {"carrier", "sixty"})
	{
		HaulSpec K;
		SIMTEST_CHECK(HaulSpec::LoadFile(std::string("Data/Sim/Vehicles/") + Kind + ".json", K, &Err) && K.Deck.Has, "a deck");
		const V3 C = K.Deck.ControlAt();
		std::printf("  %s: ramp control box at [%.2f, %.2f, %.2f], hinge at %.2f\n", Kind, C.x, C.y, C.z, K.Deck.HingeZ);
		SIMTEST_CHECK(K.Deck.HasControl, "her deck says where her ramp control box is (deck control)");
		SIMTEST_CHECK(C.x > 1.0, "the box on her right side, not in her middle");
		SIMTEST_CHECK(C.y > 0.7 && C.y < 1.3, "the box at hand height");
		SIMTEST_CHECK(C.z < K.Deck.HingeZ - 0.15 && C.z > K.Deck.HingeZ - 1.0, "the box just ahead of her tail, clear of her ramps");
	}

	// ---- a dead Ranger winched up and home ----
	{
		Yard Y;
		Tuned L, D;
		const double T = Load(B, World, {}, "ranger", Y, L, D);
		std::printf("  a dead Ranger winched up her ramps in %.1f s (peak pull %.1f kN)\n", T, Y.PeakTension / 1000);
		SIMTEST_CHECK(Y.Saw(EDeckEvent::RampsMoved), "her ramps came down");
		SIMTEST_CHECK(Y.Saw(EDeckEvent::Taken), "the rails took her at the foot of the ramps");
		SIMTEST_CHECK(T > 0, "she came home to the headboard");
		const double DeckY = L.Sim->DesignToWorld(Y.Lorry.S, V3(0, 1.35, 3.0)).y;
		const double Up = D.Sim->DesignToWorld(Y.Dead.S, V3(0, 0, D.Spec.Front.Z)).y;
		std::printf("  her front axle's ground line %.2f m, the deck %.2f m\n", Up, DeckY);
		SIMTEST_NEAR(Up, DeckY, 0.05, "she stands on the deck, not the ground");
		SIMTEST_CHECK(Y.PeakTension > 15000 && Y.PeakTension < L.Rec.Winch.Pull, "the winch held her weight on the slope, within its pull");
		// 0.8.0, the person: "wheels should be turning of lifted vehicle". Her wheels roll up the rails with her.
		std::printf("  up the rails she went %.2f m, her wheels' treads %.2f m\n", Y.RailWay, Y.WheelWay);
		SIMTEST_CHECK(Y.RailWay > 3.0, "the rails carried her a good way");
		SIMTEST_CHECK(std::fabs(Y.WheelWay - Y.RailWay) < 0.05 * Y.RailWay, "her wheels turned as she went up the rails, at her pace");
		SIMTEST_CHECK(!Y.WrongWay, "and the way she was going");

		// Her handbrake on, the ramps folded up, and away: she rides with the lorry.
		Y.Dead.S.Handbrake = true;
		std::vector<DeckMember> M = Y.Members();
		SIMTEST_CHECK(DeckToggleRamps(M, 0).empty(), "the ramps fold up with her home on the flat");
		for (int i = 0; i < 60 * 13; i++) Y.Tick();
		SIMTEST_CHECK(Y.Lorry.Deck.Open == 0, "folded up");
		const double Z0 = Y.Lorry.S.Pos.z;
		Y.Lorry.S.Handbrake = false;
		Y.Lorry.S.HandThrottle = 0;
		Y.Lorry.S.Gear = 1;
		Y.Lorry.S.Throttle = 0.6;
		for (int i = 0; i < 60 * 15; i++) Y.Tick();
		Y.Lorry.S.Throttle = 0;
		Y.Lorry.S.Brake = 1;
		for (int i = 0; i < 60 * 5; i++) Y.Tick();
		const double Moved = Z0 - Y.Lorry.S.Pos.z;
		const V3 Rel = Y.Dead.S.Pos - Y.Lorry.S.Pos;
		std::printf("  the Carrier drove %.1f m with her; she is %.2f m behind the lorry's middle\n", Moved, -Rel.z);
		SIMTEST_CHECK(Moved > 15, "the Carrier drove off with her");
		SIMTEST_CHECK(Y.Dead.C.Lorry && Y.Dead.C.Home, "still home on the deck");
		SIMTEST_CHECK(!Y.Saw(EDeckEvent::SlidOff), "she never slid off");

		// Down again: ramps, her handbrake off, the winch paid out, and she is set down behind.
		Y.Lorry.S.Gear = 0;
		M = Y.Members();
		DeckToggleRamps(M, 0);
		for (int i = 0; i < 60 * 13; i++) Y.Tick();
		Y.Dead.S.Handbrake = false;
		Y.W->Winch(Y.Lorry.Slot)->Lever = -1;
		for (int i = 0; i < 60 * 120 && Y.Dead.C.Lorry; i++) Y.Tick();
		Y.W->Winch(Y.Lorry.Slot)->Lever = 0;
		for (int i = 0; i < 120; i++) Y.Tick();
		SIMTEST_CHECK(Y.Saw(EDeckEvent::LetGo) && !Y.Dead.C.Lorry, "paid out, she was set down at the foot");
		const double Foot = L.Sim->DesignToWorld(Y.Lorry.S, V3(0, 0, L.Haul.Deck.FootZ())).z;
		std::printf("  set down: her front axle %.2f m beyond the foot, %.2f m up\n",
			D.Sim->DesignToWorld(Y.Dead.S, V3(0, 0, D.Spec.Front.Z)).z - Foot, Y.Dead.S.Pos.y - D.Sim->Kit().Com.y);
		SIMTEST_CHECK(std::fabs(Y.Dead.S.Pos.y - D.Sim->Kit().Com.y) < 0.4 && TruckSim::Lean(Y.Dead.S) < 0.1, "on the ground on her wheels again");
	}

	// ---- 0.8.0, the person: "scout fell through the floor of truck as soon as I started to drive" ----
	// A Scout winched home, her handbrake off, the ramps folded up, and the Carrier driven away: the winch's
	// cable still on her holds her at the headboard. Taken off, she rolls back to the raised ramps at the
	// tail, and rides there: on the deck all the way, never through it.
	{
		Yard Y;
		Tuned L, D;
		const double T = Load(B, World, {}, "scout", Y, L, D);
		SIMTEST_CHECK(T > 0, "a Scout winched home");
		Y.Dead.S.Handbrake = false;
		std::vector<DeckMember> M = Y.Members();
		SIMTEST_CHECK(DeckToggleRamps(M, 0).empty(), "the ramps fold up");
		for (int i = 0; i < 60 * 13; i++) Y.Tick();
		double Fastest = 0;
		// How low her wheels' ground line got below the deck's rails under them (m) over a drive (her deck
		// is flat to 6 m back, then slopes down to her ramps' hinge).
		auto Ride = [&](double Seconds) {
			double Worst = 0;
			Y.Lorry.S.Handbrake = false;
			Y.Lorry.S.HandThrottle = 0;
			Y.Lorry.S.Gear = 1;
			Y.Lorry.S.Throttle = 1;
			for (int i = 0; i < int(Seconds * 60) + 300; i++)
			{
				// (Up through her gears, as the person drove her: second by 4 s.)
				if (i == 4 * 60) Y.Lorry.S.Gear = 2;
				Fastest = std::fmax(Fastest, std::sqrt(Y.Lorry.S.Vel.x * Y.Lorry.S.Vel.x + Y.Lorry.S.Vel.z * Y.Lorry.S.Vel.z));
				if (i == int(Seconds * 60))
				{
					Y.Lorry.S.Throttle = 0;
					Y.Lorry.S.Brake = 1;
				}
				Y.Tick();
				for (double Z : {D.Spec.Front.Z, D.Spec.Rear.Z})
				{
					const V3 Her = D.Sim->DesignToWorld(Y.Dead.S, V3(0, 0, Z));
					const V3 InLorry = (Her - Y.Lorry.S.Pos).Rotated(Y.Lorry.S.Rot.Conjugate()) + L.Sim->Kit().Com;
					Worst = std::fmax(Worst, L.Haul.Deck.Rail(InLorry.z, Y.Lorry.Deck.Open) - InLorry.y);
				}
			}
			Y.Lorry.S.Brake = 0;
			return Worst;
		};
		const double Z0 = Y.Lorry.S.Pos.z;
		const double Sunk = Ride(12);
		std::printf("  the Carrier drove %.1f m with the Scout on, the hook on her; she sank at most %.3f m into the deck\n", Z0 - Y.Lorry.S.Pos.z, Sunk);
		SIMTEST_CHECK(Z0 - Y.Lorry.S.Pos.z > 10, "the Carrier drove off with her");
		SIMTEST_CHECK(Y.Dead.C.Lorry && Y.Dead.C.Home, "the cable on her held her at the headboard");
		SIMTEST_CHECK(Sunk < 0.05, "she rode on the deck, not through it");
		SIMTEST_CHECK(!Y.Saw(EDeckEvent::SlidOff) && !Y.Saw(EDeckEvent::RolledBack), "she never slid");

		// The hook taken off her: nothing holds her now.
		SIMTEST_CHECK(Y.W->TakeHook(Y.Lorry.Slot, "p1") && Y.W->DropHook(Y.Lorry.Slot, "p1"), "the hook taken off her");
		const double Sunk2 = Ride(12);
		const double S = Y.Dead.C.S;
		std::printf("  the Carrier's top speed %.1f m/s (the deck lets a loose truck go past %.1f)\n", Fastest, L.Haul.Deck.Slide);
		std::printf("  away again, no hook: she rolled back to %.2f m up the rails (home %.2f), sank at most %.3f m\n", S, L.Haul.Deck.End(), Sunk2);
		SIMTEST_CHECK(Y.Saw(EDeckEvent::RolledBack), "she rolled back along the deck");
		SIMTEST_CHECK(Y.Dead.C.Lorry && !Y.Dead.C.Home, "still on the rails, back from the headboard");
		SIMTEST_CHECK(S > L.Haul.Deck.FootZ() - L.Haul.Deck.HingeZ, "stopped by the raised ramps at the tail, not off");
		SIMTEST_CHECK(Sunk2 < 0.05, "and on the deck all the way, never through it");
	}

	// ---- as the packaged game's haul test does it (DIHaulTest): hydraulic ramps, a Ranger 0.8 m behind their foot ----
	{
		Yard Y;
		Tuned L, D;
		SIMTEST_CHECK(Tune(&B, "carrier", {"hydraulicRamps"}, World, L) && Tune(&B, "ranger", {}, World, D), "a Carrier with hydraulic ramps, a Ranger");
		SIMTEST_CHECK(Y.Setup(L, D, 0.8), "stood");
		Y.Start();
		Y.RampsDown();
		SIMTEST_CHECK(Y.HookOn(), "her hook on the Ranger's front");
		Y.W->Winch(Y.Lorry.Slot)->Lever = 1;
		double t = 0;
		for (; t < 30 && !Y.Dead.C.Lorry; t += 1.0 / 60) Y.Tick();
		std::printf("  hydraulic ramps, the Ranger 0.8 m back: taken after %.1f s\n", t);
		SIMTEST_CHECK(Y.Dead.C.Lorry, "the rails took her within 30 s of winding");
	}

	// ---- refused ----
	{
		Yard Y;
		Tuned L, D;
		const double T = Load(B, World, {}, "surveyor", Y, L, D);
		std::printf("  a Surveyor: %s\n", Y.Why(EDeckEvent::Refused).c_str());
		SIMTEST_CHECK(T < 0 && Y.Saw(EDeckEvent::Refused) && !Y.Dead.C.Lorry, "a Surveyor is never taken");
		SIMTEST_CHECK(Y.Why(EDeckEvent::Refused).find("Too heavy") == 0, "too heavy for her deck as she comes");
	}

	// ---- the deck winch: quicker ----
	double Own = 0, Fast = 0;
	{
		Yard Y;
		Tuned L, D;
		Own = Load(B, World, {}, "ranger", Y, L, D);
	}
	{
		Yard Y;
		Tuned L, D;
		Fast = Load(B, World, {"deckWinch"}, "ranger", Y, L, D);
		std::printf("  home in %.1f s with her own winch, %.1f s with the deck winch (%.0f kN)\n", Own, Fast, L.Rec.Winch.Pull / 1000);
		SIMTEST_CHECK(Fast > 0 && Fast < Own * 0.8, "the deck winch brings her home quicker");
	}

	// ---- hydraulic ramps: down at a touch, and gentler ----
	{
		Tuned L, D;
		SIMTEST_CHECK(Tune(&B, "carrier", {"hydraulicRamps"}, World, L) && Tune(&B, "ranger", {}, World, D), "a Carrier with hydraulic ramps");
		Yard Y;
		Y.Setup(L, D, 4.0);
		const double Down = Y.RampsDown();
		Yard Y0;
		Tuned L0, D0;
		Tune(&B, "carrier", {}, World, L0);
		Tune(&B, "ranger", {}, World, D0);
		Y0.Setup(L0, D0, 3.0);
		const double Down0 = Y0.RampsDown();
		std::printf("  ramps down in %.1f s by hand, %.1f s hydraulic; foot %.2f m back, %.2f m with the longer ramps\n", Down0, Down, L0.Haul.Deck.FootZ(), L.Haul.Deck.FootZ());
		SIMTEST_CHECK(Down < 3.5 && Down0 > 10, "hydraulic ramps come down at a touch");
		SIMTEST_CHECK(L.Haul.Deck.Powered && L.Haul.Deck.FootZ() > L0.Haul.Deck.FootZ() + 0.9, "and reach further back");
		Yard Y1, Y2;
		Tuned L1, D1, L2, D2;
		Load(B, World, {}, "ranger", Y1, L1, D1);
		Load(B, World, {"hydraulicRamps"}, "ranger", Y2, L2, D2);
		std::printf("  peak pull up the ramps: %.1f kN on hers, %.1f kN on the longer ramps\n", Y1.PeakTension / 1000, Y2.PeakTension / 1000);
		SIMTEST_CHECK(Y2.PeakTension < Y1.PeakTension * 0.9, "the longer ramps take less pull");
	}

	// ---- a tilt bed: a weak winch takes her up a tilted bed it can't drag her up the ramps ----
	{
		Yard Y1, Y2;
		Tuned L1, D1, L2, D2;
		const double Ramps = Load(B, World, {}, "ranger", Y1, L1, D1, 20000);
		const double Tilt = Load(B, World, {"tiltBed"}, "ranger", Y2, L2, D2, 20000);
		std::printf("  a 20 kN winch: %s up her ramps, %s up the tilted bed (peak %.1f kN)\n", Ramps > 0 ? "home" : "stalled", Tilt > 0 ? "home" : "stalled", Y2.PeakTension / 1000);
		SIMTEST_CHECK(Ramps < 0 && Y1.Saw(EDeckEvent::Stalled), "her ramps are too steep for a weak winch");
		SIMTEST_CHECK(Tilt > 0, "the tilt bed's gentle slope isn't");
		// Folded level again with her home, she sits level on it.
		std::vector<DeckMember> M = Y2.Members();
		Y2.Dead.S.Handbrake = true;
		DeckToggleRamps(M, 0);
		for (int i = 0; i < 60 * 15; i++) Y2.Tick();
		SIMTEST_CHECK(TruckSim::Lean(Y2.Dead.S) < 0.03, "the bed down level, she sits level");
	}

	// ---- deck extensions: the Surveyor goes on ----
	{
		Yard Y;
		Tuned L, D;
		const double T = Load(B, World, {"deckExtensions"}, "surveyor", Y, L, D);
		std::printf("  a Surveyor with deck extensions: home in %.1f s\n", T);
		SIMTEST_CHECK(T > 0, "with deck extensions the Surveyor is carried");
	}

	// ---- lashing points: hold her on a leaning lorry ----
	for (int Lash = 0; Lash < 2; Lash++)
	{
		Yard Y;
		Tuned L, D;
		const double T = Load(B, World, Lash ? std::vector<std::string>{"lashingPoints"} : std::vector<std::string>{}, "ranger", Y, L, D);
		SIMTEST_CHECK(T > 0, "home");
		Y.Dead.S.Handbrake = true;
		// The lorry leaning 18 degrees across a slope (her pose set: the rule, not the ground, is tested).
		Y.Lorry.S.Rot = Quat::Mul(Quat::FromAxisAngle(V3(0, 0, 1), 18 * 3.14159265 / 180), Y.Lorry.S.Rot);
		// (Leant so for over half a second: one reading past her hold doesn't tip her off.)
		std::vector<DeckMember> M = Y.Members();
		DeckTick(M, Y.W.get(), 1.0 / 60);
		const bool SlidAtOnce = !Y.Dead.C.Lorry;
		for (int k = 0; k < 40 && Y.Dead.C.Lorry; k++) DeckTick(M, Y.W.get(), 1.0 / 60);
		const bool Slid = !Y.Dead.C.Lorry;
		SIMTEST_CHECK(!SlidAtOnce, "one tick's lean doesn't tip her off");
		std::printf("  leaning 18 degrees %s lashing points: %s\n", Lash ? "with" : "without", Slid ? "she slid off" : "she stayed on");
		SIMTEST_CHECK(Lash ? !Slid : Slid, Lash ? "lashing points hold her" : "her handbrake alone doesn't");
	}
	return SimTest::Finish("deck_test");
}
