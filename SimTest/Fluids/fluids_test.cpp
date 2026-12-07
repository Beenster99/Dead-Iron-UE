// The see-through cans and the fluid sloshing in them (Source/DeadIron/Sim/Kit/Fluids), and the filler
// caps drawn on a truck. The person, 2026-11-30: "make the fluid (oil and water) slosh about in the
// semi-transparent container (same as Torque Shed UE)", and keep a close eye on z-fighting. Run from
// the repository root (ctest does). Docs/Fix.md "Caps, cans and pouring".
#include <algorithm>
#include <cmath>
#include <string>

#include "Kit/Fluids.h"
#include "Kit/Items.h"
#include "simtest.h"

using namespace DeadIronFluid;

namespace
{
double Dot(const Vec& A, const Vec& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }

// Every triangle faces the way its normals point (Unreal's front face is -(P1 - P0) x (P2 - P0)).
bool FacesOut(const Geo& G)
{
	for (size_t I = 0; I + 2 < G.T.size(); I += 3)
	{
		const Vec& A = G.P[size_t(G.T[I])];
		const Vec& B = G.P[size_t(G.T[I + 1])];
		const Vec& C = G.P[size_t(G.T[I + 2])];
		const Vec E1{B.X - A.X, B.Y - A.Y, B.Z - A.Z}, E2{C.X - A.X, C.Y - A.Y, C.Z - A.Z};
		const Vec Face{-(E1.Y * E2.Z - E1.Z * E2.Y), -(E1.Z * E2.X - E1.X * E2.Z), -(E1.X * E2.Y - E1.Y * E2.X)};
		const Vec& Na = G.N[size_t(G.T[I])];
		const Vec& Nb = G.N[size_t(G.T[I + 1])];
		const Vec& Nc = G.N[size_t(G.T[I + 2])];
		if (Dot(Face, {Na.X + Nb.X + Nc.X, Na.Y + Nb.Y + Nc.Y, Na.Z + Nb.Z + Nc.Z}) < 0.0) return false;
	}
	return true;
}

bool Finite(const Geo& G)
{
	for (const Vec& P : G.P)
		if (!std::isfinite(P.X) || !std::isfinite(P.Y) || !std::isfinite(P.Z)) return false;
	return true;
}

// The fluid's body lies at least Gap inside the plastic everywhere (sampled round each of its rings):
// the two never fight for the same pixels.
double LeastGap(const Vessel& V)
{
	double Least = 1e9;
	for (const Ring& In : V.Inner)
	{
		const Ring Out = RingAt(V.Body, In.Z);
		for (int K = 0; K < 64; ++K)
		{
			double X, Y;
			SuperPoint(In, 2.0 * 3.14159265358979 * K / 64.0, X, Y);
			// How far in from the outside along the same direction from the outside's middle.
			const double Dx = X - Out.OffX, Dy = Y - Out.OffY;
			double Ox, Oy;
			// (The superellipse's point in that direction, found by stepping round it.)
			double Best = 1e9, BestR = 0.0;
			for (int J = 0; J < 720; ++J)
			{
				const double T = 2.0 * 3.14159265358979 * J / 720.0;
				SuperPoint(Out, T, Ox, Oy);
				const double A = std::atan2(Oy - Out.OffY, Ox - Out.OffX);
				const double D = std::fabs(std::remainder(A - std::atan2(Dy, Dx), 2.0 * 3.14159265358979));
				if (D < Best)
				{
					Best = D;
					BestR = std::hypot(Ox - Out.OffX, Oy - Out.OffY);
				}
			}
			Least = std::min(Least, BestR - std::hypot(Dx, Dy));
		}
	}
	return Least;
}
} // namespace

int main()
{
	DeadIronKit::ItemTable Items;
	std::string E;
	SIMTEST_CHECK(Items.LoadFile("Data/Kit/items.json", &E), "Data/Kit/items.json loads");

	SIMTEST_SECTION("1. Each fluid comes in a see-through can with its fluid inside it");
	for (const char* Kind : {"water", "engineOil", "jerry"})
	{
		const DeadIronKit::ItemKind* K = Items.Find(Kind);
		if (!SIMTEST_CHECK(K != nullptr, (std::string(Kind) + " is in items.json").c_str())) continue;
		SIMTEST_CHECK(K->Actor == "/Script/DeadIron.DIFluidCan", (std::string(Kind) + " is drawn as a fluid can").c_str());
		Vessel V;
		const std::string N = Kind;
		if (!SIMTEST_CHECK(Build(Kind, K->Capacity, V), (N + ": built").c_str())) continue;
		std::printf("    %s: %.0f l, shell %d tris, cap %d, fluid %d; holds %.1f l; sloshes at %.2f Hz\n", Kind, K->Capacity, V.Shell.Triangles(),
			V.Cap.Triangles(), V.Liquid.Triangles(), V.InnerLitres, V.Freq);
		SIMTEST_CHECK(!V.Cap.Empty(), (N + ": has a cap").c_str());
		SIMTEST_CHECK(Finite(V.Shell) && Finite(V.Liquid) && Finite(V.Cap), (N + ": every point is a number").c_str());
		SIMTEST_CHECK(FacesOut(V.Shell) && FacesOut(V.Liquid) && FacesOut(V.Cap), (N + ": every triangle faces out").c_str());
		SIMTEST_CHECK(V.InnerLitres >= K->Capacity * 0.98, (N + ": what it holds fits inside it").c_str());
		SIMTEST_CHECK(V.InnerLitres <= K->Capacity * 1.6, (N + ": no huge empty can for a little fluid").c_str());
		const double Gap = LeastGap(V);
		std::printf("    %s: the fluid is at least %.2f cm inside the plastic\n", Kind, Gap);
		SIMTEST_CHECK(Gap >= 0.2, (N + ": the fluid never touches the plastic (no z-fighting)").c_str());
		bool bUp = true;
		for (size_t I = 1; I < V.HeightAt.size(); ++I) bUp = bUp && V.HeightAt[I] > V.HeightAt[I - 1];
		SIMTEST_CHECK(bUp, (N + ": the level rises as it fills").c_str());
		SIMTEST_CHECK(SurfaceHeight(V, 0.0) > 0.0 && SurfaceHeight(V, 1.0) < V.Spout.Z, (N + ": full, the level is below its neck").c_str());
		SIMTEST_CHECK(V.Spout.X > 0.0 && V.Spout.Z > V.Body.back().Z - 0.5, (N + ": its neck is at the top, at the front").c_str());
		SIMTEST_CHECK(V.SpoutRadius > 0.5, (N + ": its neck has a bore to pour through").c_str());
		// Half full by volume is not half way up a bottle with a shoulder: lower.
		SIMTEST_CHECK(SurfaceHeight(V, 0.5) < 0.5 * (V.HeightAt.front() + V.HeightAt.back()) + 0.5, (N + ": half full sits at or below half its height").c_str());
	}
	{
		Vessel V;
		SIMTEST_CHECK(!Build("booster", 10, V), "a booster pack isn't a fluid can");
		SIMTEST_CHECK(ShapeOf("Water") == EShape::WaterBottle && ShapeOf("EngineOil") == EShape::OilBottle, "a kind's name in any case (Unreal names keep their first case)");
	}

	SIMTEST_SECTION("2. The fluid sloshes as the can is swung, and settles");
	{
		Vessel V;
		Build("water", 10, V);
		Slosh S;
		const double Dt = 1.0 / 60.0;
		Vec Pos;
		for (int I = 0; I < 30; ++I) StepSlosh(S, Pos, Dt, V.Freq);
		const Vec Still = StepSlosh(S, Pos, Dt, V.Freq);
		SIMTEST_CHECK(Still.Z > 0.9999, "held still, the surface lies flat");
		// Carried forward (+x), sped up hard for a third of a second: the fluid piles up at the back, so the
		// surface's normal leans forward (it rises toward -x).
		double Speed = 0.0, MaxLean = 0.0;
		for (int I = 0; I < 20; ++I)
		{
			Speed += 600.0 * Dt;
			Pos.X += Speed * Dt;
			const Vec N = StepSlosh(S, Pos, Dt, V.Freq);
			MaxLean = std::max(MaxLean, N.X);
		}
		std::printf("    leant %.3f forward speeding up\n", MaxLean);
		SIMTEST_CHECK(MaxLean > 0.15, "speeding up, the surface leans against it");
		// Stopped dead: it swings back past flat, then settles within a few seconds.
		double MinLean = 0.0;
		for (int I = 0; I < 60; ++I)
		{
			const Vec N = StepSlosh(S, Pos, Dt, V.Freq);
			MinLean = std::min(MinLean, N.X);
		}
		std::printf("    swung back to %.3f stopping\n", MinLean);
		SIMTEST_CHECK(MinLean < -0.1, "stopped dead, it swings back the other way");
		for (int I = 0; I < 60 * 8; ++I) StepSlosh(S, Pos, Dt, V.Freq);
		const Vec Settled = StepSlosh(S, Pos, Dt, V.Freq);
		SIMTEST_CHECK(std::fabs(Settled.X) < 0.01 && Swinging(S) < 0.05, "eight seconds later it has settled");
		// Teleported across the shed (put down, picked up elsewhere): no great slosh from that.
		Pos.X += 900.0;
		const Vec Jump = StepSlosh(S, Pos, Dt, V.Freq);
		SIMTEST_CHECK(std::fabs(Jump.X) < 0.05, "a jump across the shed doesn't fling it");
		// Never past what a real surface can lean.
		Slosh Hard;
		Vec P2;
		bool bBounded = true;
		for (int I = 0; I < 200; ++I)
		{
			P2.Y += (I % 2 ? 40.0 : -40.0);
			const Vec N = StepSlosh(Hard, P2, Dt, V.Freq);
			bBounded = bBounded && std::isfinite(N.X) && std::fabs(Hard.TiltY) <= 0.7 + 1e-9;
		}
		SIMTEST_CHECK(bBounded, "shaken hard it stays bounded");
	}

	SIMTEST_SECTION("3. The filler caps drawn on her");
	{
		for (const double R : {5.8, 5.0, 4.5})
		{
			Geo G;
			CapShape(R, G);
			char What[96];
			std::snprintf(What, sizeof What, "a %.1f cm cap is drawn, faces out and stands %.1f cm", R, CapHeight(R));
			SIMTEST_CHECK(!G.Empty() && FacesOut(G) && Finite(G), What);
			double Top = 0.0, Wide = 0.0;
			for (const Vec& P : G.P)
			{
				Top = std::max(Top, P.Z);
				Wide = std::max(Wide, std::hypot(P.X, P.Y));
			}
			SIMTEST_CHECK(std::fabs(Top - CapHeight(R)) < 0.01, "its height is what CapHeight says");
			SIMTEST_CHECK(Wide <= R * 1.2, "its bar doesn't stick out past a hand's grip");
		}
	}

	SIMTEST_SECTION("4. The drain tub and the waste drum (Docs/Fix.md \"Oil changes and coolant flushes\")");
	for (const char* Kind : {"drainTub", "wasteDrum"})
	{
		const std::string N = Kind;
		const DeadIronKit::ItemKind* K = Items.Find(Kind);
		if (!SIMTEST_CHECK(K != nullptr, (N + " is in items.json").c_str())) continue;
		SIMTEST_CHECK(K->Actor == "/Script/DeadIron.DIDrainTub" && K->bEmpty && K->Capacity > 0, (N + ": drawn as a drain tub, comes empty, holds something").c_str());
		Vessel V;
		if (!SIMTEST_CHECK(Build(Kind, K->Capacity, V), (N + ": built").c_str())) continue;
		std::printf("    %s: %.0f l, shell %d tris, fluid %d; holds %.1f l; %.1f cm tall\n", Kind, K->Capacity, V.Shell.Triangles(), V.Liquid.Triangles(), V.InnerLitres,
			V.Body.back().Z);
		SIMTEST_CHECK(V.Cap.Empty(), (N + ": has no cap (open, or a funnel)").c_str());
		SIMTEST_CHECK(Finite(V.Shell) && Finite(V.Liquid), (N + ": every point is a number").c_str());
		SIMTEST_CHECK(FacesOut(V.Liquid), (N + ": its fluid's triangles face out").c_str());
		SIMTEST_CHECK(V.InnerLitres >= K->Capacity * 0.98 && V.InnerLitres <= K->Capacity * 1.6, (N + ": what it holds fits inside it, with no great space spare").c_str());
		SIMTEST_CHECK(LeastGap(V) >= 0.2, (N + ": the fluid never touches the plastic (no z-fighting)").c_str());
		SIMTEST_CHECK(SurfaceHeight(V, 1.0) < V.Spout.Z && V.SpoutRadius > 2.0, (N + ": full, the level is below its lip or funnel, which is wide").c_str());
	}
	{
		Vessel Tub, Drum;
		Build("drainTub", 20, Tub);
		Build("wasteDrum", 60, Drum);
		double TubWide = 0.0;
		for (const Ring& R : Tub.Body) TubWide = std::max(TubWide, 2.0 * R.A);
		std::printf("    the tub is %.0f cm across and %.0f cm tall\n", TubWide, Tub.Body.back().Z);
		SIMTEST_CHECK(Tub.Body.back().Z <= 18.0, "the tub is low enough to slide under a sump");
		// Looked into from above, its own floor (facing up, a few millimetres off the ground, under its middle),
		// not its underside in the floor's plane (0.11.0: the ground z-fought through an open tub).
		bool bFloor = false;
		for (size_t t = 0; t + 2 < Tub.Shell.T.size(); t += 3)
		{
			const Vec& A = Tub.Shell.P[size_t(Tub.Shell.T[t])];
			const Vec& B = Tub.Shell.P[size_t(Tub.Shell.T[t + 1])];
			const Vec& C = Tub.Shell.P[size_t(Tub.Shell.T[t + 2])];
			const double Z = (A.Z + B.Z + C.Z) / 3.0;
			// (Unreal's front face: -(B-A)x(C-A).)
			const double Up = -((B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X));
			if (Z > 0.1 && Z < 0.6 && Up > 0.0 && std::hypot(A.X, A.Y) < 1.0) bFloor = true;
		}
		SIMTEST_CHECK(bFloor, "the tub has its own floor inside, facing up, just off the ground");
		SIMTEST_CHECK(TubWide >= 40.0, "the tub is wide enough to catch what falls from a plug hole");
		SIMTEST_CHECK(Drum.Spout.Z > Tub.Body.back().Z * 2.0, "the drum stands tall: a tub is tipped into its funnel from above");
	}
	SIMTEST_SECTION("The game's own plain shapes (the dipstick, a filler's open neck), not the engine's grey boxes");
	{
		// Every triangle faces out (Unreal's front: -(B-A)x(C-A)) from the shape's middle, or its tube's.
		auto Out = [](const Geo& G, auto Middle) {
			for (size_t t = 0; t + 2 < G.T.size(); t += 3)
			{
				const Vec &A = G.P[size_t(G.T[t])], &B = G.P[size_t(G.T[t + 1])], &C = G.P[size_t(G.T[t + 2])];
				const Vec U{B.X - A.X, B.Y - A.Y, B.Z - A.Z}, V{C.X - A.X, C.Y - A.Y, C.Z - A.Z};
				const Vec F{-(U.Y * V.Z - U.Z * V.Y), -(U.Z * V.X - U.X * V.Z), -(U.X * V.Y - U.Y * V.X)};
				const Vec Mid{(A.X + B.X + C.X) / 3, (A.Y + B.Y + C.Y) / 3, (A.Z + B.Z + C.Z) / 3};
				const Vec In = Middle(Mid);
				if (F.X * (Mid.X - In.X) + F.Y * (Mid.Y - In.Y) + F.Z * (Mid.Z - In.Z) <= 0) return false;
			}
			return true;
		};
		Geo Bx, Cy, Ring;
		BoxShape(Bx);
		CylinderShape(24, Cy);
		TorusShape(2.4, 0.35, 24, 8, Ring);
		auto Zero = [](const Vec&) { return Vec{0, 0, 0}; };
		SIMTEST_CHECK(Bx.Triangles() == 12 && Out(Bx, Zero), "the cube: 12 triangles, all facing out");
		double Most = 0;
		for (const Vec& P : Bx.P) Most = std::max({Most, std::fabs(P.X), std::fabs(P.Y), std::fabs(P.Z)});
		SIMTEST_NEAR(Most, 50.0, 1e-9, "the cube is 100 cm, as the engine's");
		SIMTEST_CHECK(Cy.Triangles() == 24 * 4 && Out(Cy, Zero), "the cylinder: sides and both ends, all facing out");
		SIMTEST_CHECK(Ring.Triangles() == 24 * 8 * 2 && Out(Ring, [](const Vec& P) {
			const double R = std::sqrt(P.X * P.X + P.Z * P.Z);
			return Vec{P.X / R * 2.4, 0, P.Z / R * 2.4};
		}), "the dipstick's ring: a round tube, all facing out");

		// The open neck: its rim faces out and up, its bore faces in toward the axis, its floor up, deep down.
		Geo NeckRim, Throat, Floor;
		NeckShape(3.5, 4.2, 2.4, 5.0, 24, NeckRim, Throat, Floor);
		bool BoreIn = true, FloorUp = true, RimOut = true;
		double Lowest = 1e9, Highest = -1e9, RimLowest = 1e9, FloorWidest = 0;
		for (size_t i = 0; i < Throat.P.size(); ++i)
		{
			const Vec &P = Throat.P[i], &Nn = Throat.N[i];
			Lowest = std::min(Lowest, P.Z);
			if (std::fabs(std::hypot(P.X, P.Y) - 3.5) < 1e-9 && P.Z > 0.01 && P.Z < 2.1) BoreIn = BoreIn && (P.X * Nn.X + P.Y * Nn.Y) < 0.0;
		}
		for (size_t i = 0; i < Floor.P.size(); ++i)
		{
			FloorUp = FloorUp && Floor.N[i].Z > 0.99 && std::fabs(Floor.P[i].Z) < 1e-9;
			FloorWidest = std::max(FloorWidest, std::hypot(Floor.P[i].X, Floor.P[i].Y));
		}
		for (size_t i = 0; i < NeckRim.P.size(); ++i)
		{
			const Vec &P = NeckRim.P[i], &Nn = NeckRim.N[i];
			Highest = std::max(Highest, P.Z);
			RimLowest = std::min(RimLowest, P.Z);
			if (std::fabs(std::hypot(P.X, P.Y) - 4.2) < 1e-9 && P.Z < 2.0) RimOut = RimOut && (P.X * Nn.X + P.Y * Nn.Y) > 0.0;
		}
		SIMTEST_CHECK(!Throat.Empty() && !NeckRim.Empty() && !Floor.Empty(), "the neck has a rim, a throat and a floor");
		SIMTEST_NEAR(FloorWidest, 3.5, 1e-9, "its floor fills the bore, so nothing under it shows through");
		SIMTEST_NEAR(RimLowest, -5.0, 1e-9, "its outside goes down its skirt into what it stands on (0.9.0: it stood over the Ranger's grille)");
		SIMTEST_CHECK(BoreIn, "its bore faces in: you look down into a hole, not at a flat top");
		SIMTEST_CHECK(FloorUp && std::fabs(Lowest) < 1e-9, "its floor is at the bottom, facing up");
		SIMTEST_NEAR(Highest, 2.4, 1e-9, "its rim stands its height over the floor");
		SIMTEST_CHECK(RimOut, "its rim's outside faces out");
	}
	return SimTest::Finish("fluids_test");
}
