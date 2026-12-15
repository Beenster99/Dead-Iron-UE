// The Cromarty Sixty, the drawbar low trailer (Data/Sim/Vehicles/sixty.json, Docs/Haul.md "The low
// trailer") and her kits (vehicle upgrades V5, Docs/VehicleUpgrades.md "Hauling and towing"): her deck and
// drawbar as Dead Iron has them; coupled to a Colossus and towed; her deck winch wound off the tug's engine
// (nothing standing alone), or off the loading winch's own small engine with no tug; a dead Ranger winched
// up her ramps and home; the extra axle taking a heavier load and sinking less; the steering dolly bringing
// her tail round a bend nearer the tug's track.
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
#include "VehicleUpgrades/VehicleUpgrades.h"

using namespace DeadIronSim;
using DeadIronVehicleUpgrades::Book;

namespace
{
struct Ground : ITerrain
{
	double Soft = 0;
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return Soft; }
	int Surface(double, double) const override { return Soft > 0 ? SurfaceEarth : SurfaceGravel; }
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
	if (!Out.Spec.FromJson(Out.J) || !Out.Rec.FromJson(Out.J) || !Out.Haul.FromJson(Out.J) || !Out.Hitch.FromJson(Out.J)) return false;
	Out.Sim = std::make_unique<TruckSim>(Out.Spec, World);
	return true;
}

// ---- the Sixty with a dead Ranger behind her ramps (her deck and winch: as deck_test's Carrier) ----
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

	bool Saw(EDeckEvent K) const
	{
		for (const DeckEvent& E : Seen)
			if (E.Kind == K) return true;
		return false;
	}

	bool Setup(Tuned& InL, Tuned& InD, double Gap)
	{
		std::string Err;
		if (!KitTuning::LoadFile("Data/Sim/Recovery/kit.json", Kit, &Err)) return false;
		W = std::make_unique<RecoveryWorld>(Kit, G);
		L = &InL;
		D = &InD;
		Ls = L->Sim->NewTruck("truck-1", 0, 0, 0, G);
		LSlot = W->AddTruck(&Ls, L->Sim.get(), &L->Rec, false);
		const double FootW = L->Sim->DesignToWorld(Ls, V3(0, 0, L->Haul.Deck.FootZ())).z;
		Ds = D->Sim->NewTruck("truck-2", 0, FootW + Gap - (D->Spec.Front.Z - D->Sim->Kit().Com.z), 0, G);
		Ds.Handbrake = false;
		Ds.Gear = 0;
		DSlot = W->AddTruck(&Ds, D->Sim.get(), &D->Rec, false);
		for (int i = 0; i < 120; i++) Tick();
		return true;
	}

	void RampsDown()
	{
		std::vector<DeckMember> M = Members();
		DeckToggleRamps(M, 0);
		for (int i = 0; i < 60 * 30 && Deck.Open < 1; i++) Tick();
	}

	bool HookOn()
	{
		const HookRef To = W->Find("truck-2/front");
		V3 P, V;
		return W->TowPoint(To, P, V) && W->TakeHook(LSlot, "p1", &P) && W->CarryHook(LSlot, "p1", P) && W->AttachHook(LSlot, "p1", To);
	}

	double WindHome(double Most)
	{
		W->Winch(LSlot)->Lever = 1;
		double t = 0;
		while (t < Most && !(Dc.Lorry && Dc.Home))
		{
			Tick();
			t += 1.0 / 60;
		}
		W->Winch(LSlot)->Lever = 0;
		return Dc.Home ? t : -1;
	}
};

// ---- a Colossus towing the Sixty on her drawbar (Hitch.h's order, as tow_test's pair) ----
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

	// The Sixty behind her, her drawbar's eye just behind the tug's hook: coupled.
	bool Couple(Tuned& Tug, Tuned& Trailer)
	{
		A = &Tug;
		B = &Trailer;
		Sa = Tug.Sim->NewTruck("tug", 0, 0, 0, G);
		const double HookW = Tug.Sim->DesignToWorld(Sa, Tug.Hitch.Hook).z;
		Sb = Trailer.Sim->NewTruck("sixty", 0, HookW + Trailer.Hitch.Bar + 0.1 - (Trailer.Hitch.Pivot.z - Trailer.Sim->Kit().Com.z), 0, G);
		for (int i = 0; i < 120; i++) Tick();
		// (Her eye at the hook, she couples herself, as Dead Iron's do; by hand if not.)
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

// A circle through points (least squares, Kasa's): its centre and radius.
void FitCircle(const std::vector<V3>& P, double& Cx, double& Cz, double& R)
{
	double Sx = 0, Sz = 0, Sxx = 0, Szz = 0, Sxz = 0, Sxr = 0, Szr = 0, Sr = 0;
	const double N = double(P.size());
	for (const V3& p : P)
	{
		const double r = p.x * p.x + p.z * p.z;
		Sx += p.x; Sz += p.z; Sxx += p.x * p.x; Szz += p.z * p.z; Sxz += p.x * p.z;
		Sxr += p.x * r; Szr += p.z * r; Sr += r;
	}
	// [Sxx Sxz Sx][a]   [Sxr]
	// [Sxz Szz Sz][b] = [Szr]   x^2 + z^2 = a x + b z + c
	// [Sx  Sz  N ][c]   [Sr ]
	const double M[3][4] = {{Sxx, Sxz, Sx, Sxr}, {Sxz, Szz, Sz, Szr}, {Sx, Sz, N, Sr}};
	double A[3][4];
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 4; j++) A[i][j] = M[i][j];
	for (int c = 0; c < 3; c++)
		for (int r = c + 1; r < 3; r++)
		{
			const double f = A[r][c] / A[c][c];
			for (int j = c; j < 4; j++) A[r][j] -= f * A[c][j];
		}
	double X[3];
	for (int i = 2; i >= 0; i--)
	{
		double s = A[i][3];
		for (int j = i + 1; j < 3; j++) s -= A[i][j] * X[j];
		X[i] = s / A[i][i];
	}
	Cx = X[0] / 2;
	Cz = X[1] / 2;
	R = std::sqrt(X[2] + Cx * Cx + Cz * Cz);
}

// The Colossus towing the Sixty round at full lock: how far inside the tug's hook's track her last axle runs (m).
double CutIn(const Book& B, const SimWorld& World, bool Dolly)
{
	Tuned C, S;
	if (!Tune(B, "colossus", {}, World, C) || !Tune(B, "sixty", Dolly ? std::vector<std::string>{"steeringDolly"} : std::vector<std::string>{}, World, S)) return -99;
	Train T;
	if (!T.Couple(C, S)) return -98;
	T.Start();
	T.Sa.Range = 0;
	T.Sa.Gear = 2;
	T.Sa.Throttle = 0.35;
	T.Sa.Steer = 1;
	for (int i = 0; i < 60 * 40; i++) T.Tick(); // (into the steady turn)
	std::vector<V3> Hook, Tail;
	const double LastZ = S.Spec.HasRear2 ? S.Spec.Rear2.Z : S.Spec.Rear.Z;
	for (int i = 0; i < 60 * 60; i++)
	{
		T.Tick();
		if (i % 10 == 0)
		{
			Hook.push_back(C.Sim->DesignToWorld(T.Sa, C.Hitch.Hook));
			Tail.push_back(S.Sim->DesignToWorld(T.Sb, V3(0, 0, LastZ)));
		}
	}
	double Hx, Hz, Hr, Tx, Tz, Tr;
	FitCircle(Hook, Hx, Hz, Hr);
	FitCircle(Tail, Tx, Tz, Tr);
	std::printf("  %s: her hook runs round %.1f m, the Sixty's last axle %.1f m (still coupled: %s)\n", Dolly ? "with the steering dolly" : "as she comes", Hr, Tr,
		T.Hb.Tug ? "yes" : "no");
	return T.Hb.Tug ? Hr - Tr : -97;
}
} // namespace

int main()
{
	std::string Err;
	SimWorld World;
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), "the world's numbers load");
	Book B;
	SIMTEST_CHECK(B.LoadFile("Data/VehicleUpgrades/upgrades.json", &Err), ("the upgrades read " + Err).c_str());

	// ---- the Sixty as Dead Iron has her ----
	Tuned S;
	SIMTEST_CHECK(Tune(B, "sixty", {}, World, S), "the Sixty's tuning loads");
	SIMTEST_NEAR(S.Spec.Mass, 14000, 1, "14 t empty");
	SIMTEST_CHECK(S.Hitch.IsTrailer && !S.Hitch.Ball && std::fabs(S.Hitch.Bar - 2.4) < 1e-9, "a drawbar trailer, her 2.4 m bar pinned to her steering front axle");
	SIMTEST_CHECK(S.Haul.Deck.Has, "she has a deck");
	SIMTEST_NEAR(S.Haul.Deck.FootZ(), 8.2, 0.02, "her ramps' foot where Dead Iron's is (8.2 m behind her middle)");
	SIMTEST_NEAR(S.Haul.Deck.Rail(0), 1.15, 1e-6, "her deck 1.15 m up");
	SIMTEST_NEAR(S.Haul.Deck.Capacity, 60000, 1, "she takes 60 t");
	SIMTEST_CHECK(S.Rec.Winch.Has && S.Rec.Winch.Tug && S.Rec.Winch.PonySpeed == 0, "her deck winch is wound off her tug");

	// ---- coupled to a Colossus and towed ----
	{
		Tuned C, Sx;
		Tune(B, "colossus", {}, World, C);
		Tune(B, "sixty", {}, World, Sx);
		Train T;
		SIMTEST_CHECK(T.Couple(C, Sx), "she couples to a Colossus's hook on her drawbar");
		const double Z0 = T.Sb.Pos.z;
		T.Start();
		T.Sa.Range = 0;
		T.Sa.Gear = 2;
		T.Sa.Throttle = 0.5;
		for (int i = 0; i < 60 * 20; i++) T.Tick();
		T.Sa.Throttle = 0;
		T.Sa.Brake = 1;
		for (int i = 0; i < 60 * 6; i++) T.Tick();
		const double Moved = Z0 - T.Sb.Pos.z;
		const V3 Gap = C.Sim->DesignToWorld(T.Sa, C.Hitch.Hook) - Sx.Sim->DesignToWorld(T.Sb, Sx.Hitch.Pivot);
		std::printf("  towed %.1f m; her drawbar's pin %.2f m from the hook (bar %.1f m)\n", Moved, Gap.Length(), Sx.Hitch.Bar);
		SIMTEST_CHECK(Moved > 10, "the Colossus towed her");
		SIMTEST_NEAR(Gap.Length(), Sx.Hitch.Bar, 0.15, "on her drawbar all the way");
		SIMTEST_CHECK(T.Sb.Vel.Length() < 0.3, "and she stopped with her tug");
	}

	// ---- a Drover turning tight with her: her bar swings no further than her turntable's lock ----
	// (0.17.0, the person: the bar stood out sideways from the Drover's pintle, its eye beside the truck's
	// back wheel; "it should move properly behind the truck and catch on the side if too tight an angle is
	// taken".) The bar's angle to her, as her front axle sees it, is held at the lock; the eye stays on the hook.
	{
		Tuned D, Sx;
		Tune(B, "drover", {}, World, D);
		Tune(B, "sixty", {}, World, Sx);
		Train T;
		SIMTEST_CHECK(T.Couple(D, Sx), "she couples to a Drover's hook");
		T.Start();
		T.Sa.Range = 0;
		T.Sa.Gear = 1;
		T.Sa.Throttle = 0.45;
		for (int i = 0; i < 60 * 6; i++) T.Tick();
		const double Lock = Sx.Spec.Steering.MaxDeg;
		double MostBar = 0, MostOff = 0;
		for (int Way = 0; Way < 2; Way++)
		{
			T.Sa.Steer = Way == 0 ? 1 : -1;
			for (int i = 0; i < 60 * 40; i++)
			{
				T.Tick();
				const V3 Hook = D.Sim->DesignToWorld(T.Sa, D.Hitch.Hook), Pin = Sx.Sim->DesignToWorld(T.Sb, Sx.Hitch.Pivot);
				const V3 Bar = Hook - Pin;
				const V3 Fwd = V3(0, 0, -1).Rotated(T.Sb.Rot), Right = V3(1, 0, 0).Rotated(T.Sb.Rot);
				MostBar = std::max(MostBar, std::fabs(std::atan2(Bar.Dot(Right), Bar.Dot(Fwd))) * 57.2958);
				MostOff = std::max(MostOff, std::fabs(Bar.Length() - Sx.Hitch.Bar));
			}
		}
		std::printf("  full lock both ways behind a Drover: her bar most %.1f deg off her line (lock %.0f), the eye most %.1f cm off the hook\n", MostBar, Lock, MostOff * 100);
		SIMTEST_CHECK(T.Hb.Tug == &T.Sa && std::isfinite(T.Sb.Pos.x) && std::isfinite(T.Sa.Pos.x), "still coupled and sane");
		SIMTEST_CHECK(MostBar < Lock + 4, "her bar never swings past her turntable's lock");
		SIMTEST_CHECK(MostOff < 0.15, "her eye stays on the hook");
	}

	// ---- her winch: off the tug, or her own with the loading winch ----
	{
		Tuned L0, L1, D;
		Tune(B, "sixty", {}, World, L0);
		SIMTEST_CHECK(Tune(B, "sixty", {"loadingWinch"}, World, L1), "a Sixty with the loading winch");
		Tune(B, "ranger", {}, World, D);
		Yard Y;
		Y.Setup(L0, D, 3.0);
		SIMTEST_NEAR(Y.W->DrumSpeed(Y.LSlot), 0.0, 1e-9, "standing alone her winch can't wind");
		// A tug with her engine running drives it.
		Tuned C;
		Tune(B, "colossus", {}, World, C);
		TruckState Tug = C.Sim->NewTruck("tug", 50, 0, 0, Y.G);
		Tug.Engine.Running = true;
		Tug.Engine.Rpm = 1000;
		Y.W->SetDrive(Y.LSlot, &Tug);
		const double Driven = Y.W->DrumSpeed(Y.LSlot);
		Tug.Engine.Running = false;
		const double Stopped = Y.W->DrumSpeed(Y.LSlot);
		std::printf("  her drum: %.2f m/s off a tug at 1000 rpm, %.2f with its engine stopped\n", Driven, Stopped);
		SIMTEST_NEAR(Driven, 0.14, 0.005, "her tug's engine winds her drum");
		SIMTEST_CHECK(Stopped == 0, "not with the tug's engine stopped");
		Y.W->SetDrive(Y.LSlot, nullptr);
		Yard Y1;
		Y1.Setup(L1, D, 3.0);
		std::printf("  with the loading winch, standing alone: %.2f m/s\n", Y1.W->DrumSpeed(Y1.LSlot));
		SIMTEST_CHECK(Y1.W->DrumSpeed(Y1.LSlot) > 0.1, "the loading winch winds with no tug");
	}

	// ---- a dead Ranger up her ramps ----
	{
		Tuned L0, D0;
		Tune(B, "sixty", {}, World, L0);
		Tune(B, "ranger", {}, World, D0);
		Yard Y0;
		Y0.Setup(L0, D0, 3.0);
		Y0.RampsDown();
		Y0.HookOn();
		const double Alone = Y0.WindHome(30);
		SIMTEST_CHECK(Alone < 0 && !Y0.Saw(EDeckEvent::Taken), "standing alone, her own winch takes nobody up");

		Tuned L, D;
		Tune(B, "sixty", {"loadingWinch"}, World, L);
		Tune(B, "ranger", {}, World, D);
		Yard Y;
		Y.Setup(L, D, 3.0);
		Y.RampsDown();
		SIMTEST_CHECK(Y.Saw(EDeckEvent::RampsMoved) && Y.Deck.Open >= 1, "her ramps let down by hand");
		SIMTEST_CHECK(Y.HookOn(), "her hook on the Ranger's front");
		const double T = Y.WindHome(240);
		std::printf("  a dead Ranger up the Sixty's ramps on the loading winch in %.1f s\n", T);
		SIMTEST_CHECK(Y.Saw(EDeckEvent::Taken) && T > 0, "taken by her rails and home at her headboard");
		const double DeckY = L.Sim->DesignToWorld(Y.Ls, V3(0, 1.15, 0)).y;
		const double Up = D.Sim->DesignToWorld(Y.Ds, V3(0, 0, D.Spec.Front.Z)).y;
		SIMTEST_NEAR(Up, DeckY, 0.06, "she stands on the Sixty's deck");
	}

	// ---- the extra axle: a heavier load, and less sinking ----
	{
		Tuned L0, L1, D;
		Tune(B, "sixty", {}, World, L0);
		SIMTEST_CHECK(Tune(B, "sixty", {"extraAxle"}, World, L1), "a Sixty with the extra axle");
		Tune(B, "colossus", {}, World, D);
		Ground G;
		TruckState Ls0 = L0.Sim->NewTruck("l0", 0, 0, 0, G), Ls1 = L1.Sim->NewTruck("l1", 0, 0, 0, G), Ds = D.Sim->NewTruck("d", 0, 20, 0, G);
		DeckState Dk;
		CarriedState C0, C1, Cd;
		Ds.MassOff = -(68000 - D.Spec.Mass); // (a Colossus laden to 68 t)
		const DeckMember Lm0{&Ls0, L0.Sim.get(), &L0.Haul, &Dk, &C0, -1}, Lm1{&Ls1, L1.Sim.get(), &L1.Haul, &Dk, &C1, -1}, Dm{&Ds, D.Sim.get(), &D.Haul, nullptr, &Cd, -1};
		const std::string No = DeckWhyNot(Lm0, Dm), Yes = DeckWhyNot(Lm1, Dm);
		std::printf("  68 t on her as she comes: \"%s\"; with the extra axle: \"%s\"\n", No.c_str(), Yes.c_str());
		SIMTEST_CHECK(No.find("Too heavy") == 0 && Yes.empty(), "the extra axle takes 15 t more");

		// Laden with a 20 t truck on soft ground, standing: how far her bogie's tyres settle into it.
		auto Sink = [&](Tuned& L) {
			Ground Soft;
			Soft.Soft = 0.55;
			TruckState Ss = L.Sim->NewTruck("s", 0, 0, 0, Soft);
			Ss.MassOff = -20000;
			for (int i = 0; i < 60 * 8; i++) L.Sim->Step(Ss, 1.0 / 60, Soft, nullptr, nullptr);
			double Sum = 0;
			for (size_t w = 2; w < Ss.Wheels.size(); w++) Sum += Ss.Wheels[w].Sink;
			return Sum / double(Ss.Wheels.size() - 2);
		};
		const double S0 = Sink(L0), S1 = Sink(L1);
		std::printf("  laden with 20 t on soft ground her bogie's tyres settle %.3f m in, %.3f m with the extra axle\n", S0, S1);
		SIMTEST_CHECK(S1 < S0 * 0.9, "the extra axle's tyres spread her load: she sinks less");
	}

	// ---- the steering dolly: her tail follows the tug round a bend ----
	{
		const double Plain = CutIn(B, World, false), Dolly = CutIn(B, World, true);
		std::printf("  her last axle cuts %.2f m inside the hook's track as she comes, %.2f m with the steering dolly\n", Plain, Dolly);
		SIMTEST_CHECK(Plain > 0.5, "as she comes her tail cuts the corner");
		SIMTEST_CHECK(Dolly > -50 && Dolly < Plain * 0.7, "the steering dolly brings her tail nearer the tug's track");
	}

	// ---- the kits are hers alone ----
	{
		const DeadIronVehicleUpgrades::Upgrade* U = B.Find("extraAxle");
		SIMTEST_CHECK(U && U->Home.size() == 1 && U->Home[0] == "sixty", "the extra axle fits only the Sixty");
		U = B.Find("steeringDolly");
		SIMTEST_CHECK(U && U->Home.size() == 1 && U->Home[0] == "sixty", "the steering dolly fits only the Sixty");
		U = B.Find("loadingWinch");
		SIMTEST_CHECK(U && U->Home.size() == 1 && U->Home[0] == "sixty", "the loading winch fits only the Sixty");
	}
	return SimTest::Finish("sixty_test");
}
