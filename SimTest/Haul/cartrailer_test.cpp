// The Carradale car transporter (Data/Sim/Vehicles/cartrailer.json, Docs/CarTrailer.md): a two-axle tilt-bed
// trailer on a ball hitch, for moving a car or a small truck without the Carrier (the person, 9 Dec 2026: "to be
// able to deliver vehicles when we don't have a carrier"; "the scout and kin tail using this trailer, please add
// towbars to both vehicles"). Its numbers; coupled to a Scout and a Wayfarer and towed, laden, up a slope; its bed
// pumped down on its pivot with the skids out; a Scout driven up and stopped on it, taken by the deck; strapped
// down by its wheels to the bed's rings; the bed pumped level with the Scout on it; its hand winch turning only
// while someone cranks it; a Ranger refused (too heavy).
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "simtest.h"
#include "Haul/Deck.h"
#include "Recovery/Recovery.h"
#include "Vehicle/Hitch.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"

using namespace DeadIronSim;

namespace
{
struct Ground : ITerrain
{
	double Slope = 0; // rise per metre toward -z (uphill ahead of a truck facing -z)
	double Height(double, double Z) const override { return -Z * Slope; }
	double Softness(double, double) const override { return 0; }
	int Surface(double, double) const override { return SurfaceGravel; }
};

struct Tuned
{
	Json J;
	VehicleSpec Spec;
	std::unique_ptr<TruckSim> Sim;
	RecoverySpec Rec;
	HaulSpec Haul;
	HitchSpec Hitch;
};

bool Tune(const std::string& Kind, const SimWorld& World, Tuned& Out)
{
	if (!Json::ParseFile("Data/Sim/Vehicles/" + Kind + ".json", Out.J)) return false;
	if (!Out.Spec.FromJson(Out.J) || !Out.Rec.FromJson(Out.J) || !Out.Haul.FromJson(Out.J) || !Out.Hitch.FromJson(Out.J)) return false;
	Out.Sim = std::make_unique<TruckSim>(Out.Spec, World);
	return true;
}

// ---- a tug towing the trailer on its ball (Hitch.h's order, as tow_test's pair) ----
struct Train
{
	Ground G;
	Tuned *A = nullptr, *B = nullptr;
	TruckState Sa, Sb;
	HitchState Ha, Hb;

	std::vector<HitchMember> Members() { return {{&Sa, A->Sim.get(), &A->Hitch, &Ha}, {&Sb, B->Sim.get(), &B->Hitch, &Hb}}; }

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

	bool Couple(Tuned& Tug, Tuned& Trailer, double LadenKg)
	{
		A = &Tug;
		B = &Trailer;
		Sa = Tug.Sim->NewTruck("tug", 0, 0, 0, G);
		const double HookW = Tug.Sim->DesignToWorld(Sa, Tug.Hitch.Hook).z;
		Sb = Trailer.Sim->NewTruck("cartrailer", 0, HookW + 0.05 - (Trailer.Hitch.Pivot.z - Trailer.Sim->Kit().Com.z), 0, G);
		Sb.MassOff = -LadenKg;
		for (int i = 0; i < 120; i++) Tick();
		std::vector<HitchMember> M = Members();
		if (!Hb.Tug) HitchToggle(M, 1);
		for (int i = 0; i < 120; i++) Tick();
		return Hb.Tug == &Sa;
	}

	void Start()
	{
		Sa.Master = true;
		Sa.Starter = true;
		for (int i = 0; i < 600 && !Sa.Engine.Running; i++) Tick();
		Sa.Starter = false;
		for (int i = 0; i < 180; i++) Tick();
		Sa.Handbrake = false;
		Sa.HandPull = 0;
	}
};

// ---- the trailer standing, with a truck behind or on it ----
struct Yard
{
	Ground G;
	KitTuning Kit;
	std::unique_ptr<RecoveryWorld> W;
	Tuned *L = nullptr, *D = nullptr;
	TruckState Ls, Ds;
	DeckState Deck;
	CarriedState Lc, Dc;
	int LSlot = -1, DSlot = -1;
	std::vector<DeckEvent> Seen;

	std::vector<DeckMember> Members()
	{
		return {{&Ls, L->Sim.get(), &L->Haul, &Deck, &Lc, LSlot}, {&Ds, D->Sim.get(), &D->Haul, nullptr, &Dc, DSlot}};
	}

	void Tick(double Dt = 1.0 / 60)
	{
		std::vector<DeckMember> M = Members();
		W->BeginTick(Dt, nullptr);
		TruckState* Ss[2] = {&Ls, &Ds};
		Tuned* Ts[2] = {L, D};
		int Slots[2] = {LSlot, DSlot};
		for (int i = 0; i < 2; i++)
		{
			Ss[i]->Events = 0;
			for (int k = 0; k < 4; k++)
			{
				W->BeforeStep(Slots[i]);
				DeckLoads(M, size_t(i), Ss[i]->Pulls);
				Ts[i]->Sim->Step(*Ss[i], Dt / 4, G, nullptr, nullptr, W->Boards(), W->WinchOf(Slots[i]));
			}
		}
		W->EndTick(Dt);
		for (const DeckEvent& E : DeckTick(M, W.get(), Dt)) Seen.push_back(E);
	}

	bool Saw(EDeckEvent K, const std::string& Why = std::string()) const
	{
		for (const DeckEvent& E : Seen)
			if (E.Kind == K && (Why.empty() || E.Why.find(Why) != std::string::npos)) return true;
		return false;
	}

	bool Setup(Tuned& InL, Tuned& InD, double Gap)
	{
		std::string Err;
		if (!KitTuning::LoadFile("Data/Sim/Recovery/kit.json", Kit, &Err)) return false;
		W = std::make_unique<RecoveryWorld>(Kit, G);
		L = &InL;
		D = &InD;
		Ls = L->Sim->NewTruck("trailer", 0, 0, 0, G);
		LSlot = W->AddTruck(&Ls, L->Sim.get(), &L->Rec, false);
		const double FootW = L->Sim->DesignToWorld(Ls, V3(0, 0, L->Haul.Deck.FootZ())).z;
		Ds = D->Sim->NewTruck("truck-2", 0, FootW + Gap - (D->Spec.Front.Z - D->Sim->Kit().Com.z), 0, G);
		DSlot = W->AddTruck(&Ds, D->Sim.get(), &D->Rec, false);
		for (int i = 0; i < 120; i++) Tick();
		return true;
	}

	void Bed(bool Down)
	{
		std::vector<DeckMember> M = Members();
		if (Deck.Want != Down) DeckToggleRamps(M, 0);
		for (int i = 0; i < 60 * 30 && Deck.Open != (Down ? 1.0 : 0.0); i++) Tick();
	}

	// The truck stood still on the tipped bed (as the player leaves it, driven up the skids under Chaos): its
	// front axle at FrontZ on the deck, square, its ground on the plate, handbrake on.
	void StandOnBed(double FrontZ)
	{
		const DeckSpec& K = L->Haul.Deck;
		double Lead, Trail;
		Lead = D->Spec.Front.Z;
		Trail = D->Spec.Rear.Z;
		const double Wb = std::fabs(Trail - Lead);
		const double H1 = K.Rail(FrontZ, Deck.Open), H2 = K.Rail(FrontZ + Wb, Deck.Open);
		const double Pitch = std::atan2(H1 - H2, Wb); // nose up
		Ds.Rot = Quat::Mul(Ls.Rot, Quat::FromAxisAngle(V3(1, 0, 0), Pitch)).Normalized();
		const V3 Want = L->Sim->DesignToWorld(Ls, V3(0, H1, FrontZ));
		Ds.Pos = Ds.Pos + (Want - D->Sim->DesignToWorld(Ds, V3(0, 0, Lead)));
		Ds.Vel = V3();
		Ds.AngVel = V3();
		Ds.Handbrake = true;
		Ds.Engine.Running = false;
	}

	// Its ground under an axle against the bed's plate there (m: + above it).
	double AboveBed(double AxleZ) const
	{
		const V3 P = D->Sim->DesignToWorld(Ds, V3(0, 0, AxleZ));
		const V3 In = (P - Ls.Pos).Rotated(Ls.Rot.Conjugate()) + L->Sim->Kit().Com;
		return In.y - L->Haul.Deck.Rail(In.z, Deck.Open);
	}
};
} // namespace

int main()
{
	std::string Err;
	SimWorld World;
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), "the world's numbers load");

	// ---- its numbers ----
	Tuned T;
	SIMTEST_CHECK(Tune("cartrailer", World, T), "the car transporter's tuning loads");
	const DeckSpec& K = T.Haul.Deck;
	SIMTEST_NEAR(T.Spec.Mass, 780, 1, "780 kg empty");
	SIMTEST_CHECK(T.Hitch.IsTrailer && T.Hitch.Ball, "a trailer on a ball hitch");
	SIMTEST_CHECK(K.Has && K.Tilt && K.HasTiltPivot && K.DriveOn && K.Skids, "a tilt bed on a pivot, with skids, driven onto");
	SIMTEST_NEAR(K.Rail(K.BedFront(), 0), 0.66, 1e-6, "its bed 66 cm up, level");
	SIMTEST_NEAR(K.Rail(K.TiltPivotZ, 1), 0.66, 1e-6, "the bed turns about its pivot");
	std::printf("  tipped: %.1f deg, its tail %.2f m up and its front %.2f m; the skids' foot %.2f m behind its middle\n", K.TiltDeg(1),
	            K.Rail(K.HingeZ, 1), K.Rail(K.BedFront(), 1), K.FootZ());
	SIMTEST_CHECK(K.TiltDeg(1) > 8 && K.TiltDeg(1) < 16, "tipped a car's approach angle (8-16 deg)");
	SIMTEST_CHECK(K.Rail(K.BedFront(), 1) > K.Rail(K.BedFront(), 0), "its front rises as its tail goes down");
	SIMTEST_NEAR(K.Rail(K.FootZ(), 1), 0, 1e-6, "the skids reach the ground");
	SIMTEST_NEAR(K.Capacity, 2200, 1, "it carries 2.2 t");
	SIMTEST_CHECK(K.LashRings == 8 && K.StrapsToLash == 4, "eight lashing rings; four straps hold a truck");
	SIMTEST_CHECK(T.Rec.Winch.Has && T.Rec.Winch.Hand(), "a hand winch on its post");

	// ---- coupled to a Scout and a Wayfarer, laden with a Scout's weight, up a 1 in 10 ----
	for (const char* Tug : {"scout", "wayfarer"})
	{
		Tuned C, Tr;
		SIMTEST_CHECK(Tune(Tug, World, C) && Tune("cartrailer", World, Tr), (std::string(Tug) + "'s tuning loads").c_str());
		SIMTEST_CHECK(C.Hitch.HasHook, (std::string(Tug) + " has a tow ball").c_str());
		Train P;
		P.G.Slope = 0.1;
		SIMTEST_CHECK(P.Couple(C, Tr, 1600), (std::string("it couples to the ") + Tug + "'s ball").c_str());
		const double Z0 = P.Sb.Pos.z;
		P.Start();
		P.Sa.Range = 0;
		P.Sa.Gear = 1;
		P.Sa.Throttle = 0.7;
		for (int i = 0; i < 60 * 25; i++) P.Tick();
		P.Sa.Throttle = 0;
		P.Sa.Brake = 1;
		for (int i = 0; i < 60 * 6; i++) P.Tick();
		const double Moved = Z0 - P.Sb.Pos.z;
		const V3 Gap = C.Sim->DesignToWorld(P.Sa, C.Hitch.Hook) - Tr.Sim->DesignToWorld(P.Sb, Tr.Hitch.Pivot);
		std::printf("  a %s towed it laden (2.4 t) %.1f m up a 1 in 10; its coupling %.2f m from the ball, still coupled: %s\n", Tug, Moved, Gap.Length(),
		            P.Hb.Tug ? "yes" : "no");
		SIMTEST_CHECK(Moved > 8 && P.Hb.Tug, (std::string("the ") + Tug + " tows it laden up the slope").c_str());
		SIMTEST_CHECK(Gap.Length() < 0.15, "on the ball all the way");
		SIMTEST_CHECK(P.Sb.Vel.Length() < 0.3, "and it stopped with its tug");
	}

	// ---- the bed pumped down, a Scout driven up it and stopped ----
	{
		Tuned L, D;
		Tune("cartrailer", World, L);
		Tune("scout", World, D);
		Yard Y;
		Y.Setup(L, D, 3.0);
		Y.Bed(true);
		SIMTEST_CHECK(Y.Saw(EDeckEvent::RampsMoved) && Y.Deck.Open >= 1, "the bed pumps down by hand");
		// Still moving: not taken.
		Y.StandOnBed(-1.7);
		Y.Ds.Vel = V3(0, 0, -1.5).Rotated(Y.Ls.Rot);
		Y.Ds.Handbrake = false;
		std::vector<DeckMember> M = Y.Members();
		std::vector<DeckEvent> E = DeckTick(M, Y.W.get(), 1.0 / 60);
		SIMTEST_CHECK(!Y.Dc.Lorry, "not while it's still rolling up");
		Y.StandOnBed(-1.7);
		std::printf("  stood on the bed: front axle %.3f m, rear %.3f m off the plate\n", Y.AboveBed(D.Spec.Front.Z), Y.AboveBed(D.Spec.Rear.Z));
		Y.Tick();
		SIMTEST_CHECK(Y.Dc.Lorry == &Y.Ls && Y.Saw(EDeckEvent::Taken, "driven on"), "stopped on the bed with its handbrake on, the deck has it");
		for (int i = 0; i < 120; i++) Y.Tick();
		SIMTEST_NEAR(Y.AboveBed(D.Spec.Front.Z), 0, 0.03, "it stands on the plate (front)");
		SIMTEST_NEAR(Y.AboveBed(D.Spec.Rear.Z), 0, 0.03, "and (rear)");

		// ---- strapped down by its wheels ----
		M = Y.Members();
		SIMTEST_CHECK(!DeckStrappedDown(M, 1), "not held down until it's strapped");
		for (int w = 0; w < 3; w++) SIMTEST_CHECK(DeckStrap(M, 1, w, true).empty(), "a strap over a wheel");
		SIMTEST_CHECK(!DeckStrap(M, 1, 0, true).empty(), "not twice over the same wheel");
		SIMTEST_CHECK(!DeckStrappedDown(M, 1), "three straps aren't enough");
		SIMTEST_CHECK(DeckStrap(M, 1, 3, true).empty() && DeckStrappedDown(M, 1), "four hold it down");
		Y.Tick();
		SIMTEST_CHECK(Y.Dc.Lashed, "lashed: it rides whatever the lean");

		// ---- the bed pumped level with the Scout on it ----
		M = Y.Members();
		SIMTEST_CHECK(DeckToggleRamps(M, 0).empty(), "the bed comes level with it on");
		for (int i = 0; i < 60 * 30 && Y.Deck.Open > 0; i++) Y.Tick();
		for (int i = 0; i < 120; i++) Y.Tick();
		const double F = Y.AboveBed(D.Spec.Front.Z), R = Y.AboveBed(D.Spec.Rear.Z);
		// (Against the trailer: this yard steps no hitch, so with no jockey wheel under it the uncoupled trailer
		// rests with its nose down.)
		const V3 Up = V3(0, 1, 0).Rotated(Y.Ds.Rot).Rotated(Y.Ls.Rot.Conjugate());
		const V3 Lup = V3(0, 1, 0).Rotated(Y.Ls.Rot);
		std::printf("  bed level: the Scout %.3f / %.3f m off the plate, leaning %.1f deg on it (the trailer %.1f deg)\n", F, R,
		            std::acos(std::min(1.0, Up.y)) * 180 / 3.14159265, std::acos(std::min(1.0, Lup.y)) * 180 / 3.14159265);
		SIMTEST_CHECK(Y.Dc.Lorry == &Y.Ls && std::fabs(F) < 0.03 && std::fabs(R) < 0.03 && Up.y > 0.999, "carried level on the bed");
		SIMTEST_CHECK(Y.Dc.Lashed, "still strapped down");
	}

	// ---- its hand winch: only while cranked ----
	{
		Tuned L, D;
		Tune("cartrailer", World, L);
		Tune("scout", World, D);
		Yard Y;
		Y.Setup(L, D, 3.0);
		SIMTEST_NEAR(Y.W->DrumSpeed(Y.LSlot), 0.0, 1e-9, "nobody at it: its drum doesn't turn");
		Y.W->SetHand(Y.LSlot, true);
		const double Cranked = Y.W->DrumSpeed(Y.LSlot);
		std::printf("  cranked by hand: %.2f m/s\n", Cranked);
		SIMTEST_NEAR(Cranked, 0.06, 1e-6, "cranked, it winds at a hand's pace");
	}

	// ---- a Ranger refused ----
	{
		Tuned L, D;
		Tune("cartrailer", World, L);
		Tune("ranger", World, D);
		Ground G;
		TruckState Ls = L.Sim->NewTruck("l", 0, 0, 0, G), Ds = D.Sim->NewTruck("d", 0, 20, 0, G);
		DeckState Dk;
		CarriedState Cl, Cd;
		const DeckMember Lm{&Ls, L.Sim.get(), &L.Haul, &Dk, &Cl, -1}, Dm{&Ds, D.Sim.get(), &D.Haul, nullptr, &Cd, -1};
		const std::string Why = DeckWhyNot(Lm, Dm);
		std::printf("  a Ranger: \"%s\"\n", Why.c_str());
		SIMTEST_CHECK(Why.find("Too heavy") == 0, "a Ranger is too heavy for it");
	}
	return SimTest::Finish("cartrailer_test");
}
