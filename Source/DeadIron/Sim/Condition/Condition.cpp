// A part's condition (see Condition.h).
#include "Condition/Condition.h"

#include <algorithm>
#include <cmath>

#include "Condition/RustField.h"
#include "Workshop/Finish.h"

namespace DeadIronCondition
{
using DeadIronSim::V3;

const ConditionTuning& ConditionTune()
{
	static const ConditionTuning T;
	return T;
}

namespace ConditionDetail
{
bool Starts(const std::string& S, const char* P) { return S.rfind(P, 0) == 0; }
// Dead Iron restore.ts restorable: what is no sheet metal (glass, lamps, mirrors, mechanical parts).
bool Mechanical(const std::string& P)
{
	static const char* const Names[] = {"starter", "radiator", "plugs", "distributor", "coil", "engine", "carburettor", "gearbox", "fan", "load", "hoops", "snorkel"};
	for (const char* N : Names)
		if (P == N) return true;
	return Starts(P, "screen") || Starts(P, "lamp") || Starts(P, "mirror") || Starts(P, "axle") || Starts(P, "spring") || Starts(P, "shaft") ||
		   Starts(P, "track");
}
uint32_t HashOf(const std::string& S)
{
	uint32_t h = 2166136261u;
	for (char c : S) h = (h ^ uint8_t(c)) * 16777619u;
	return h;
}
} // namespace ConditionDetail

bool Holey(const std::string& Part, const std::string& Tag)
{
	return Tag == "paint" && !ConditionDetail::Mechanical(Part) && !ConditionDetail::Starts(Part, "wheel");
}

bool Dentable(const std::string& Part) { return !ConditionDetail::Mechanical(Part) && !ConditionDetail::Starts(Part, "wheel"); }

double DentWeight(const std::string& P)
{
	using ConditionDetail::Starts;
	if (!Dentable(P)) return 0;
	if (Starts(P, "bumper")) return 3;
	if (Starts(P, "door")) return 3;
	if (Starts(P, "wing") || Starts(P, "rearWing")) return 2.5;
	if (Starts(P, "bedSide") || Starts(P, "tailgate")) return 2;
	if (Starts(P, "grille") || Starts(P, "bonnet") || Starts(P, "lid")) return 1.5;
	if (Starts(P, "cabSide") || Starts(P, "roof") || P == "shell") return 1;
	return 0.4;
}

void Starting(DeadIronWorkshop::PartFinish& F, const std::string& Part, double Age, int Seed)
{
	const ConditionTuning& T = ConditionTune();
	// Each part its own: her age give or take (a door that was changed, a wing that sat in the wet).
	Stream r(double((ConditionDetail::HashOf(Part) ^ uint32_t(Seed * 2654435761u)) % 2147483646u));
	r();
	const double Spread = 1 + T.PartSpread * (2 * r() - 1);
	const double A = std::min(1.0, std::max(0.0, Age * Spread));
	F.Rust = std::min(1.0, A * T.RustOfAge);
	F.Holes = HolesOfAge(A);
}

Cuts CutsOf(double Rust, double Holes)
{
	Cuts C;
	C.Bloom = BloomCut(Rust);
	C.Thick = ThickCut(Rust, Holes);
	C.Hole = HoleCut(Holes);
	return C;
}

void PartGeom::Bound()
{
	Lo = V3(1e30, 1e30, 1e30), Hi = V3(-1e30, -1e30, -1e30);
	for (const V3& p : Pos)
	{
		Lo = V3(std::min(Lo.x, p.x), std::min(Lo.y, p.y), std::min(Lo.z, p.z));
		Hi = V3(std::max(Hi.x, p.x), std::max(Hi.y, p.y), std::max(Hi.z, p.z));
	}
}

// glTF = (-x, y, -z) of her design frame (Docs/VEHICLES.md); a part's own frame is about its pivot.
V3 DirToPart(const V3& D) { return V3(-D.x, D.y, -D.z); }
V3 DesignToPart(const PartGeom& G, const V3& D) { return DirToPart(D) - G.Pivot; }
V3 PartToDesign(const PartGeom& G, const V3& P) { return DirToPart(P + G.Pivot); }

namespace ConditionDetail
{
// Moller-Trumbore: the distance along Dir (unit) to the triangle, or -1.
double Ray(const V3& O, const V3& Dir, const V3& A, const V3& B, const V3& C, V3* N)
{
	const V3 E1 = B - A, E2 = C - A;
	const V3 p = Dir.Cross(E2);
	const double det = E1.Dot(p);
	if (std::fabs(det) < 1e-12) return -1;
	const double inv = 1 / det;
	const V3 t = O - A;
	const double u = t.Dot(p) * inv;
	if (u < 0 || u > 1) return -1;
	const V3 q = t.Cross(E1);
	const double v = Dir.Dot(q) * inv;
	if (v < 0 || u + v > 1) return -1;
	const double d = E2.Dot(q) * inv;
	if (N) *N = E1.Cross(E2).Normalized();
	return d;
}
} // namespace ConditionDetail

bool DentOn(const Knock& K, const PartGeom& G, PartDent& Out)
{
	if (G.Pos.empty() || !Dentable(G.Id)) return false;
	const V3 At = DesignToPart(G, K.At);
	const V3 Into = DirToPart(K.Into).Normalized();
	// (Her damage skin is her outline, not her drawing: the dent goes where her drawn surface is, along
	// the way in from up to 0.6 m outside the outline to 0.6 m in. Only her outer faces: the first met.)
	const double Reach = 0.6 + K.R;
	if (At.x < G.Lo.x - Reach || At.y < G.Lo.y - Reach || At.z < G.Lo.z - Reach || At.x > G.Hi.x + Reach || At.y > G.Hi.y + Reach || At.z > G.Hi.z + Reach)
		return false;
	const V3 From = At - Into * 0.6;
	double Best = 1.2;
	bool bHit = false;
	for (size_t i = 0; i + 2 < G.Idx.size(); i += 3)
	{
		if (!G.Painted.empty() && !G.Painted[i / 3]) continue;
		V3 N;
		const double d = ConditionDetail::Ray(From, Into, G.Pos[G.Idx[i]], G.Pos[G.Idx[i + 1]], G.Pos[G.Idx[i + 2]], &N);
		if (d >= 0 && d < Best)
		{
			Best = d;
			bHit = true;
		}
	}
	if (!bHit) return false;
	Out = PartDent();
	Out.At = From + Into * Best;
	Out.Into = Into;
	Out.R = K.R;
	Out.Depth = K.Depth;
	Out.Seed = K.Seed;
	return true;
}

void AddDent(DeadIronWorkshop::PartFinish& F, const PartDent& D0)
{
	const ConditionTuning& T = ConditionTune();
	PartDent D = D0;
	// (The knock cracks the paint off round it: none to crack on bare metal.)
	const bool bPainted = !F.bBlasted || F.Primer > 0 || !F.Finish.empty();
	D.Chip = bPainted ? std::min(1.0, D.Depth / T.ChipDepth) : 0.0;
	for (PartDent& O : F.Dents)
		if ((O.At - D.At).Length() < Damage().Merge)
		{
			// (The same knock, deeper now (her knocks merge and deepen: Damage.h AddKnock), or another
			// on top of it: as deep and wide as the worst, the paint cracked further.)
			O.Depth = std::max(O.Depth, D.Depth);
			O.R = std::max(O.R, D.R);
			if (D.Chip > O.Chip) O.Chip = D.Chip, O.Since = 0;
			return;
		}
	F.Dents.push_back(D);
	if (int(F.Dents.size()) > T.MostDents)
	{
		std::stable_sort(F.Dents.begin(), F.Dents.end(), [](const PartDent& A, const PartDent& B) { return A.Depth > B.Depth; });
		F.Dents.resize(size_t(T.MostDents));
	}
}

std::vector<std::vector<PartDent>> DealWreck(const std::vector<PartGeom>& Parts, double Age, int Seed)
{
	const DamageTuning& W = Damage();
	std::vector<std::vector<PartDent>> Out(Parts.size());
	Stream r(Seed * 7 + 13);
	double Total = 0;
	for (const PartGeom& G : Parts) Total += DentWeight(G.Id) * (G.Painted.empty() ? 0.0 : 1.0);
	if (Total <= 0) return Out;
	const int Count = int(std::round(W.WreckLo + (W.WreckHi - W.WreckLo) * Age));
	for (int k = 0; k < Count; k++)
	{
		// Which part: by weight.
		double Pick = r() * Total;
		size_t Pi = 0;
		for (; Pi + 1 < Parts.size(); Pi++)
		{
			Pick -= DentWeight(Parts[Pi].Id) * (Parts[Pi].Painted.empty() ? 0.0 : 1.0);
			if (Pick < 0) break;
		}
		const PartGeom& G = Parts[Pi];
		const double Rad = W.WreckRadiusLo + (W.WreckRadiusHi - W.WreckRadiusLo) * r();
		const double Deep = (W.WreckDepthLo + (W.WreckDepthHi - W.WreckDepthLo) * r()) * (0.45 + 0.55 * Age);
		// A painted face of it that looks out from her (sideways, fore or aft, or up), tried a few times.
		for (int Tries = 0; Tries < 60; Tries++)
		{
			const size_t Tris = G.Idx.size() / 3;
			if (!Tris) break;
			const size_t t = std::min(Tris - 1, size_t(r() * double(Tris)));
			if (!G.Painted[t]) continue;
			const V3 A = G.Pos[G.Idx[t * 3]], B = G.Pos[G.Idx[t * 3 + 1]], C = G.Pos[G.Idx[t * 3 + 2]];
			const V3 N = (B - A).Cross(C - A).Normalized();
			const V3 Mid = (A + B + C) * (1.0 / 3.0);
			// (Out from her: away from her middle line, or up; the part's face pointing that way.)
			const V3 OnHer = PartToDesign(G, Mid);
			const V3 NDesign = DirToPart(N);
			const V3 Away = V3(OnHer.x, 0, 0).Normalized();
			const bool bOut = NDesign.Dot(Away) > 0.75 || NDesign.y > 0.75 || std::fabs(NDesign.z) > 0.75;
			if (!bOut || OnHer.y < 0.5) continue;
			PartDent D;
			D.At = Mid;
			D.Into = N * -1.0;
			D.R = Rad;
			D.Depth = Deep;
			D.Seed = int(r() * 100000);
			D.Chip = std::min(1.0, Deep / ConditionTune().ChipDepth);
			// (Long ago: its chips rusted.)
			D.Since = ConditionTune().ChipRustAfter + ConditionTune().ChipRustFull * (0.3 + Age);
			Out[Pi].push_back(D);
			break;
		}
	}
	return Out;
}

void WeatherChips(DeadIronWorkshop::PartFinish& F, double Dt)
{
	if (Dt <= 0) return;
	for (PartDent& D : F.Dents)
		if (D.Chip > 0) D.Since += Dt;
}

void CoverChips(DeadIronWorkshop::PartFinish& F)
{
	for (PartDent& D : F.Dents) D.Chip = 0, D.Since = 0;
}

double ChipRust(const PartDent& D)
{
	const ConditionTuning& T = ConditionTune();
	return std::min(1.0, std::max(0.0, (D.Since - T.ChipRustAfter) / T.ChipRustFull));
}

std::vector<Dent> DrawnDents(const std::vector<PartDent>& Dents)
{
	std::vector<Dent> Out;
	for (const PartDent& D : Dents) Crumple(D.At, D.Into, D.R, D.Depth, D.Seed, Out);
	return Out;
}
} // namespace DeadIronCondition
