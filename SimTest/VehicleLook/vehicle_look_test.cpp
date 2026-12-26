// The tyre squash: its rules (Sim/VehicleLook/TyreSquash), and the shader that draws it
// (Tools/vehicle_look/tyre_squash.hlsl, compiled here as C++) on the Ranger's real tyre.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "simtest.h"
#include "VehicleLook/TyreSquash.h"
#include "Workshop/Glb.h"
#include "hlsl_shim.h"

namespace HlslShim
{
float3 TyreWpo(float3 Rel, float4 TyreDown, float4 TyreAxle, float Defl, float Bulge)
{
#include "../../Tools/vehicle_look/tyre_squash.hlsl"
}
float4 Bare(float3 P, float3 N, float3 Nw, float3 Color, float Metal, float Rough, float Dust, float Lit, float Alpha, float Kind, float Mode, float FinishRole = 0.0f)
{
#include "../../Tools/vehicle_look/bare.hlsl"
}
} // namespace HlslShim

using HlslShim::float3;
using HlslShim::float4;
using namespace DeadIronLook;

namespace
{
struct FMesh
{
	std::vector<float3> P; // cm, hub at the origin
	std::vector<uint32_t> Idx;
};

float3 Cross(float3 a, float3 b) { return float3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }

// v turned by Angle about the unit axis U (Rodrigues).
float3 Turn(float3 v, float3 U, double Angle)
{
	const double c = std::cos(Angle), s = std::sin(Angle);
	return v * c + Cross(U, v) * s + U * (HlslShim::dot(U, v) * (1 - c));
}

struct FCase
{
	const char* Name;
	double Pressure, LoadShare, Spin;
};

// A truck's tyre: its mesh and its spec (Data/Sim/Vehicles/<kind>.json).
struct FTyre
{
	const char* Kind;
	double Radius, Width, Mass;
	FMesh M;
	double MeshRadius = 0; // cm: the rubber's own outer radius
};

void RunCase(const FTyre& T, const FCase& C)
{
	const FMesh& M = T.M;
	char What[256];
	FTyreIn In;
	In.Radius = T.Radius;
	In.Width = T.Width;
	In.FlatDrop = 0.15;
	In.Pressure = C.Pressure;
	In.StaticLoad = T.Mass * 9.81 / 4;
	In.Load = In.StaticLoad * C.LoadShare;
	const FTyreSquash S = Squash(In);
	const double R = In.Radius * 100, D = S.Deflection() * 100, B = S.Bulge * 100;
	// Her down and the axle in the tyre's own frame as it has rolled round by Spin (glTF: x the axle).
	const float3 Axle(1, 0, 0);
	const float3 Down = Turn(float3(0, -1, 0), Axle, C.Spin);
	const float3 Fwd = Cross(Axle, Down);
	const float4 TD(Down.x, Down.y, Down.z, R), TA(Axle.x, Axle.y, Axle.z, In.Width * 50);
	std::vector<float3> Q(M.P.size());
	const double Plane = R - D;
	double Deepest = -1e9, MostUp = 0, TopMoved = 0, MostOut = 0, LowestRim = 0;
	double PatchLo = 1e9, PatchHi = -1e9;
	for (size_t i = 0; i < M.P.size(); i++)
	{
		const float3 O = HlslShim::TyreWpo(M.P[i], TD, TA, float(D), float(B));
		Q[i] = M.P[i] + O;
		const double h0 = HlslShim::dot(M.P[i], Down), h1 = HlslShim::dot(Q[i], Down);
		Deepest = std::max(Deepest, h1);
		MostUp = std::min(MostUp, h1 - h0);
		if (h0 < 0) TopMoved = std::max(TopMoved, double(HlslShim::length(O)));
		MostOut = std::max(MostOut, std::fabs(double(Q[i].x)) - std::fabs(double(M.P[i].x)));
		// (The bead: the inner 55% of the radius, which sits on the rim.)
		if (HlslShim::length(float3(0, M.P[i].y, M.P[i].z)) < 0.55 * R - 0.01) LowestRim = std::max(LowestRim, double(HlslShim::length(O)));
		if (h1 > Plane - 0.1)
		{
			const double f = HlslShim::dot(Q[i], Fwd);
			PatchLo = std::min(PatchLo, f);
			PatchHi = std::max(PatchHi, f);
		}
	}
	int Flipped = 0, Faces = 0;
	for (size_t t = 0; t + 2 < M.Idx.size(); t += 3)
	{
		const float3 &a = M.P[M.Idx[t]], &b = M.P[M.Idx[t + 1]], &c = M.P[M.Idx[t + 2]];
		const float3 &a1 = Q[M.Idx[t]], &b1 = Q[M.Idx[t + 1]], &c1 = Q[M.Idx[t + 2]];
		const float3 n0 = Cross(b - a, c - a), n1 = Cross(b1 - a1, c1 - a1);
		if (HlslShim::length(n0) < 1e-3) continue; // (0.001 cm^2: a sliver to begin with)
		Faces++;
		if (HlslShim::dot(n0, n1) < 0) Flipped++;
	}
	std::printf("  %s %s: flat %.1f mm, sag %.1f mm, bulge %.1f mm (drawn %.1f); patch %.1f cm long\n", T.Kind, C.Name, S.Flat * 1000, S.Sag * 1000, S.Bulge * 1000, MostOut * 10, PatchHi - PatchLo);
	std::snprintf(What, sizeof What, "%s %s: the tread reaches the ground (within 1 mm)", T.Kind, C.Name);
	SIMTEST_CHECK(Deepest <= Plane + 1e-3 && Deepest > Plane - 0.1, What);
	std::snprintf(What, sizeof What, "%s %s: the flattening only moves rubber towards the hub, at most the deflection and the mesh's extra", T.Kind, C.Name);
	SIMTEST_CHECK(MostUp >= -(D + 1.0) - 1e-3, What);
	std::snprintf(What, sizeof What, "%s %s: the top half doesn't move", T.Kind, C.Name);
	SIMTEST_CHECK(TopMoved < 1e-3, What);
	std::snprintf(What, sizeof What, "%s %s: the sidewalls bulge no more than asked", T.Kind, C.Name);
	SIMTEST_CHECK(MostOut <= B + 1e-3 && (B < 0.05 || MostOut > 0.8 * B), What);
	std::snprintf(What, sizeof What, "%s %s: the bead stays on its rim", T.Kind, C.Name);
	SIMTEST_CHECK(LowestRim < 1e-3, What);
	if (C.Pressure == 0.5 && T.Radius < 0.5)
	{
		// The person, 16 Dec 2026: "the tyre wall should bulge out more on the half down state".
		std::snprintf(What, sizeof What, "%s %s: its walls balloon out a good 2.5 cm (%.1f cm)", T.Kind, C.Name, MostOut);
		SIMTEST_CHECK(MostOut > 2.5, What);
	}
	if (C.Pressure == 0)
	{
		// The person, 16 Dec 2026: let down, it "does not bow out or deform like a deflated tyre it just sinks into
		// the ground". Flat, the sim stands it 15 cm lower: all of that is drawn (none of the tread below the
		// ground), and its walls fold out by centimetres.
		std::snprintf(What, sizeof What, "%s %s: all of the sim's 15 cm drop is drawn, so the tread is on the ground, not in it", T.Kind, C.Name);
		SIMTEST_CHECK(S.Flat >= 0.15 - 1e-9, What);
		std::snprintf(What, sizeof What, "%s %s: its walls bow out by centimetres (%.1f cm)", T.Kind, C.Name, MostOut);
		SIMTEST_CHECK(MostOut > 3.5, What);
	}
	std::snprintf(What, sizeof What, "%s %s: next to no face of %d turns over (nothing folds, nothing to fight in depth): %d do", T.Kind, C.Name, Faces, Flipped);
	// (The rebuilt tyre's lugs have sharp shoulders: a handful of their faces, under 0.5%, tip over where the tread
	// meets the ground, out of sight under her. Dead Iron's smooth tyre had none.)
	SIMTEST_CHECK(Flipped * 200 <= Faces, What);
	// The contact patch's length: the chord where the round tyre (the mesh's own radius) cuts the ground.
	const double Rm = T.MeshRadius, Chord = 2 * std::sqrt(std::max(0.0, Rm * Rm - Plane * Plane));
	std::snprintf(What, sizeof What, "%s %s: the contact patch is about as long as the tyre's chord on the ground (%.1f cm)", T.Kind, C.Name, Chord);
	SIMTEST_CHECK(std::fabs((PatchHi - PatchLo) - Chord) < 0.25 * Chord + 3.0, What);
}
} // namespace

int main()
{
	SIMTEST_SECTION("Squash rules");
	{
		FTyreIn In;
		In.Radius = 0.61;
		In.Width = 0.36;
		In.StaticLoad = 17000;
		In.Load = 0;
		FTyreSquash S = Squash(In);
		SIMTEST_CHECK(S.Flat == 0 && S.Sag == 0 && S.Bulge == 0, "an unloaded tyre at road pressure is round");
		In.Load = In.StaticLoad;
		S = Squash(In);
		const double H = SectionOf(0.61, 0.36);
		std::printf("  Ranger tyre: section %.0f mm; at road pressure under her weight it gives %.1f mm\n", H * 1000, S.Deflection() * 1000);
		SIMTEST_NEAR(S.Sag, RatedDeflection * H, 1e-9, "at rest at road pressure it gives its design 13% of its section height (3.6 cm)");
		SIMTEST_CHECK(S.Flat == 0, "and stands no lower in the sim");
		SIMTEST_CHECK(S.Bulge > 0.003 && S.Bulge < 0.012, "its walls stand out a few millimetres");
		In.Pressure = 0.3;
		const double Sand = Squash(In).Deflection();
		std::printf("  at 30%% of road pressure: %.1f mm (%.1f times)\n", Sand * 1000, Sand / S.Deflection());
		SIMTEST_CHECK(Sand > 2.3 * S.Deflection() && Sand < 3.2 * S.Deflection(), "let down to the big trucks' 30% it gives two and a half to three times as much");
		In.Pressure = 1;
		In.Load = 2 * In.StaticLoad;
		SIMTEST_NEAR(Squash(In).Deflection(), 2 * RatedDeflection * H, 1e-9, "twice the load, twice the give (a tyre is a near-linear spring)");
		In.Load = In.StaticLoad;
		In.Pressure = 0;
		S = Squash(In);
		SIMTEST_NEAR(S.Flat, 0.15, 1e-9, "flat: drawn down by the sim's own FlatDrop");
		SIMTEST_CHECK(S.Deflection() <= RimDeflection * H + 1e-9, "never more than down onto its rim");
		SIMTEST_CHECK(S.Deflection() > S.Flat, "with no air its casing alone gives more than the sim's drop: down to the rim");
		SIMTEST_CHECK(S.Bulge > 0.05 && S.Bulge <= MostBulge * 0.36 + 1e-9, "a flat tyre's walls bulge out several cm");
		// (16 Dec 2026: the Scout's tyre is small enough that the look's old 30%-of-radius limit drew less than the
		// sim's own drop, so a let-down tyre was drawn sinking into the ground.)
		FTyreIn Scout;
		Scout.Radius = 0.4;
		Scout.Width = 0.26;
		Scout.StaticLoad = Scout.Load = 1600 * 9.81 / 4;
		Scout.Pressure = 0;
		SIMTEST_NEAR(Squash(Scout).Flat, 0.15, 1e-9, "the Scout flat: drawn down by all of the sim's FlatDrop too");
		In.Contact = false;
		SIMTEST_CHECK(Squash(In).Deflection() == 0, "off the ground it hangs round");
		In.Contact = true;
		double Last = -1;
		bool bMono = true;
		for (double P = 1; P >= 0; P -= 0.05)
		{
			In.Pressure = P;
			const double D = Squash(In).Deflection();
			bMono = bMono && D >= Last - 1e-12;
			Last = D;
		}
		SIMTEST_CHECK(bMono, "less air, more squash");
		In.Pressure = 1;
		Last = -1;
		bMono = true;
		for (double L = 0; L < 5; L += 0.25)
		{
			In.Load = In.StaticLoad * L;
			const double D = Squash(In).Deflection();
			bMono = bMono && D >= Last - 1e-12;
			Last = D;
		}
		SIMTEST_CHECK(bMono, "more load, more squash (to its rim)");
		SIMTEST_CHECK(ToMm(0.0134) == 13 && ToMm(1.0) == 255 && ToMm(-1) == 0, "millimetres in a byte");
		SIMTEST_NEAR(FromMm(ToMm(0.087)), 0.087, 1e-9, "and back");
	}

	SIMTEST_SECTION("The shader on the trucks' tyres");
	FTyre Tyres[] = {
		{"Ranger", 0.61, 0.36, 7000, {}},
		{"Scout", 0.4, 0.26, 1600, {}},
	};
	const char* Files[] = {"Data/Vehicles/ranger/parts/wheel0.glb", "Data/Vehicles/scout/parts/wheel0.glb"};
	for (int t = 0; t < 2; t++)
	{
		FTyre& T = Tyres[t];
		std::vector<DeadIronWorkshop::GlbPrimitive> Prims;
		std::string Err;
		const bool bRead = DeadIronWorkshop::ReadGlb(Files[t], Prims, &Err);
		char What[200];
		std::snprintf(What, sizeof What, "read %s", Files[t]);
		SIMTEST_CHECK(bRead, What);
		FMesh& M = T.M;
		for (const DeadIronWorkshop::GlbPrimitive& G : Prims)
		{
			if (G.Material != "rubber") continue;
			const uint32_t Base = uint32_t(M.P.size());
			for (const DeadIronSim::V3& V : G.Pos) M.P.push_back(float3(V.x * 100, V.y * 100, V.z * 100));
			for (uint32_t I : G.Idx) M.Idx.push_back(Base + I);
		}
		for (const float3& P : M.P) T.MeshRadius = std::max(T.MeshRadius, double(HlslShim::length(float3(0, P.y, P.z))));
		std::snprintf(What, sizeof What, "the %s has a rubber tyre with enough vertices round it", T.Kind);
		SIMTEST_CHECK(M.P.size() > 500 && M.Idx.size() > 900, What);
		if (M.P.empty()) continue;
		// Nothing asked, nothing moves.
		double Moved = 0;
		for (const float3& P : M.P)
			Moved = std::max(Moved, double(HlslShim::length(HlslShim::TyreWpo(P, float4(0, -1, 0, T.Radius * 100), float4(1, 0, 0, T.Width * 50), 0, 0))));
		SIMTEST_CHECK(Moved == 0, "no deflection: every vertex stays put");
		for (const float3& P : M.P)
			Moved = std::max(Moved, double(HlslShim::length(HlslShim::TyreWpo(P, float4(0, 0, 0, 0), float4(0, 0, 0, 0), 5, 2))));
		SIMTEST_CHECK(Moved == 0, "rubber that isn't a tyre on a truck (no data set) stays put");
		const FCase Cases[] = {
			{"road pressure, at rest", 1.0, 1.0, 0.0},
			{"road pressure, heavy and rolled round", 1.0, 2.2, 0.61},
			{"soft for mud (40%)", 0.4, 1.0, 1.9},
			{"let half down", 0.5, 1.0, 0.3},
			{"flat on the rim", 0.0, 1.3, 2.7},
		};
		for (const FCase& C : Cases) RunCase(T, C);
	}
	SIMTEST_SECTION("The bare surfaces' shader");
	{
		// Each kind over a spread of points, normals and distances: every output finite and in range,
		// the bent normal still a unit facing the same way out.
		const char* Kinds[] = {"raw steel", "black metal", "brass", "rubber", "canvas", "wood", "glass", "lamp lens"};
		const float3 Colours[] = {{0.09, 0.1, 0.06}, {0.016, 0.018, 0.02}, {0.39, 0.24, 0.05}, {0.014, 0.014, 0.015},
								  {0.25, 0.22, 0.13}, {0.23, 0.22, 0.17}, {0.4, 0.55, 0.62}, {0.58, 0.24, 0.02}};
		for (int K = 0; K < 8; K++)
		{
			bool bFinite = true, bRange = true, bUnit = true, bOut = true, bVaries = false, bLit = true, bDark = true;
			float FirstR = -1;
			for (int i = 0; i < 400; i++)
			{
				HlslShim::PixelCm() = i % 4 == 0 ? 2.0f : 0.02f;
				const float3 P(std::sin(i * 1.7) * 80, std::cos(i * 0.9) * 120, std::sin(i * 0.37) * 60 + i * 0.13);
				const float3 N = HlslShim::normalize(float3(std::sin(i * 2.3), std::cos(i * 1.1), std::sin(i * 0.7 + 1)));
				const float Lit = K == 7 && i % 2 ? 30000.0f : 0.0f;   // (Lit is nits since Q2: a lit headlamp lens, Vehicle/DITruckLamps.h HeadLitGlow)
				const float4 A = HlslShim::Bare(P, N, N, Colours[K], 0.6f, 0.6f, 0.4f, Lit, 0.35f, float(K), 0.0f);
				const float4 B = HlslShim::Bare(P, N, N, Colours[K], 0.6f, 0.6f, 0.4f, Lit, 0.35f, float(K), 1.0f);
				const float4 C = HlslShim::Bare(P, N, N, Colours[K], 0.6f, 0.6f, 0.4f, Lit, 0.35f, float(K), 2.0f);
				const float V[] = {A.x, A.y, A.z, A.w, B.x, B.y, B.z, B.w, C.x, C.y, C.z, C.w};
				for (float v : V) bFinite = bFinite && std::isfinite(v);
				bRange = bRange && A.x >= 0 && A.y >= 0 && A.z >= 0 && A.x <= 1 && A.y <= 1 && A.z <= 1 && A.w >= 0.02f && A.w <= 1;
				bRange = bRange && B.w >= 0 && B.w <= 1 && C.w >= 0 && C.w <= 1;
				const float3 Nb(B.x, B.y, B.z);
				bUnit = bUnit && std::fabs(HlslShim::length(Nb) - 1) < 1e-3f;
				bOut = bOut && HlslShim::dot(Nb, N) > 0.5f;
				if (FirstR < 0) FirstR = A.w;
				else if (std::fabs(A.w - FirstR) > 0.01f) bVaries = true;
				if (K == 7) bLit = bLit && (Lit > 0 ? C.x > 0.5f : C.x == 0);
				// (Glass: no brighter than its road film, never its full pale tint, or it reads as milk in the sun.)
				if (K == 6) bDark = bDark && A.x <= 0.16f && A.y <= 0.16f && A.z <= 0.16f;
			}
			char What[160];
			std::snprintf(What, sizeof What, "%s: every output finite", Kinds[K]);
			SIMTEST_CHECK(bFinite, What);
			std::snprintf(What, sizeof What, "%s: colour, roughness, metal and opacity in range", Kinds[K]);
			SIMTEST_CHECK(bRange, What);
			std::snprintf(What, sizeof What, "%s: its detail bends the normal, which stays a unit facing out", Kinds[K]);
			SIMTEST_CHECK(bUnit && bOut, What);
			std::snprintf(What, sizeof What, "%s: it isn't flat (its roughness varies over the part)", Kinds[K]);
			SIMTEST_CHECK(bVaries, What);
			if (K == 7) SIMTEST_CHECK(bLit, "lamp lens: glows only when lit");
			if (K == 6) SIMTEST_CHECK(bDark, "glass: dark of itself (the sky and what's behind make its look), not milky");
		}
	}
	SIMTEST_SECTION("The small fittings' finishes");
	{
		// Tools/ue_build_vehicle_materials.py role_of: chrome, aluminium plate, bakelite, ceramic, label, yellow paint.
		const char* Roles[] = {"", "chrome", "aluminium plate", "bakelite", "ceramic", "label", "yellow paint"};
		const float3 Look(0.4, 0.38, 0.3);
		for (int Role = 1; Role <= 6; Role++)
		{
			bool bOk = true, bMetal = true;
			for (int i = 0; i < 400; i++)
			{
				HlslShim::PixelCm() = i % 4 == 0 ? 2.0f : 0.02f;
				const float3 P(std::sin(i * 1.7) * 80, std::cos(i * 0.9) * 120, std::sin(i * 0.37) * 60 + i * 0.13);
				const float3 N = HlslShim::normalize(float3(std::sin(i * 2.3), std::cos(i * 1.1), std::sin(i * 0.7 + 1)));
				const float4 A = HlslShim::Bare(P, N, N, Look, 0.6f, 0.4f, 0.0f, 0.0f, 1.0f, Role == 3 ? 3.0f : 0.0f, 0.0f, float(Role));
				const float4 B = HlslShim::Bare(P, N, N, Look, 0.6f, 0.4f, 0.0f, 0.0f, 1.0f, Role == 3 ? 3.0f : 0.0f, 1.0f, float(Role));
				for (float v : {A.x, A.y, A.z, A.w, B.w}) bOk = bOk && std::isfinite(v) && v >= 0 && v <= 1;
				bOk = bOk && A.w >= 0.02f && std::fabs(HlslShim::length(float3(B.x, B.y, B.z)) - 1) < 1e-3f;
				bMetal = bMetal && (Role <= 2 ? B.w > 0.8f : B.w < 0.05f);
			}
			char What[160];
			std::snprintf(What, sizeof What, "%s: finite, in range, its normal a unit", Roles[Role]);
			SIMTEST_CHECK(bOk, What);
			std::snprintf(What, sizeof What, "%s: %s", Roles[Role], Role <= 2 ? "metal" : "not metal");
			SIMTEST_CHECK(bMetal, What);
		}
	}
	SIMTEST_SECTION("Glass you can see through");
	{
		// The windows read clear (beenster, 29 Nov: "make the glass more transparent"): at the opacity the
		// build script gives the trucks' glass (the .glb's 0.35 x GLASS_ALPHA 0.3), most of a pane is about
		// a tenth opaque and its dirtiest patch under half.
		int Clear = 0, N = 0;
		float Most = 0;
		for (int i = 0; i < 600; i++)
		{
			HlslShim::PixelCm() = 0.02f;
			const float3 P(std::sin(i * 1.3) * 90, std::cos(i * 0.7) * 60, std::sin(i * 0.29) * 50 + i * 0.11);
			const float3 N3 = HlslShim::normalize(float3(std::sin(i * 1.9), std::cos(i * 0.8), 0.1f));
			const float4 Glow = HlslShim::Bare(P, N3, N3, float3(0.4, 0.55, 0.62), 0.0f, 0.1f, 0.1f, 0.0f, 0.105f, 6.0f, 2.0f);
			N++;
			if (Glow.w <= 0.15f) Clear++;
			Most = std::max(Most, Glow.w);
		}
		SIMTEST_CHECK(Clear * 10 >= N * 8, "glass: most of a pane is clear (opacity 0.15 or less)");
		SIMTEST_CHECK(Most <= 0.5f, "glass: even its dirtiest patch is less than half opaque");
	}
	return SimTest::Finish("vehicle_look_test");
}
