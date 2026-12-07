// Dent and bend repair (see Repair.h).
#include "Repair/Repair.h"

#include <algorithm>
#include <cmath>

#include "Workshop/Finish.h"

namespace DeadIronRepair
{
using DeadIronCondition::PartDent;
using DeadIronWorkshop::PartFinish;

const RepairTuning& Tune()
{
	static const RepairTuning T;
	return T;
}

namespace RepairDetail
{
bool Starts(const std::string& S, const char* P) { return S.rfind(P, 0) == 0; }
uint32_t HashOf(const std::string& S)
{
	uint32_t h = 2166136261u;
	for (char c : S) h = (h ^ uint8_t(c)) * 16777619u;
	return h;
}
double Clamp01(double V) { return std::min(1.0, std::max(0.0, V)); }
} // namespace RepairDetail
using namespace RepairDetail;

// ---- the hammer ----

double Swing(Hammer& H, double Now, bool bClicked, bool bHeld, bool* bInTime)
{
	const RepairTuning& T = Tune();
	if (bInTime) *bInTime = false;
	if (!bHeld && !bClicked)
	{
		H.bHeld = false;
		return 0;
	}
	if (bClicked)
	{
		const double Gap = Now - H.Last;
		if (Gap < T.Fastest) return 0;
		H.bHeld = true;
		H.HeldSince = Now;
		H.Last = Now;
		if (std::fabs(Gap - T.Beat) <= T.BeatSlack)
		{
			if (bInTime) *bInTime = true;
			const double S = T.InTime + T.StreakAdd * std::min(H.Streak, T.StreakMost);
			H.Streak++;
			return S;
		}
		H.Streak = 0;
		return 1;
	}
	// Held down: a steady tap every HoldEvery (a plain one: tapping in time is the quicker way).
	if (!H.bHeld)
	{
		H.bHeld = true;
		H.HeldSince = Now;
	}
	if (Now - H.Last < T.HoldEvery) return 0;
	H.Last = Now;
	H.Streak = 0;
	return 1;
}

double ToneOf(double Depth) { return Clamp01(1 - Depth / Tune().Thud); }

double DentShare(double Depth) { return Clamp01(Depth / DeadIronCondition::Damage().Deepest); }

int DentAt(const PartFinish& F, const V3& At)
{
	int Best = -1;
	double BestD = 1e30;
	for (size_t i = 0; i < F.Dents.size(); i++)
	{
		const PartDent& D = F.Dents[i];
		if (D.Depth <= 0) continue;   // (out: kept only for the paint chipped off round it)
		const double Dist = (D.At - At).Length();
		if (Dist > D.R + Tune().Reach) continue;
		// (Nearest its middle as a share of its size: the dent you're on, where two overlap.)
		const double Score = Dist / std::max(0.05, D.R);
		if (Score < BestD) BestD = Score, Best = int(i);
	}
	return Best;
}

void Tidy(PartFinish& F)
{
	// (A dent out is kept while the paint knocked off round it is still off: the person, 28 Nov 2026,
	// chipped paint doesn't come back when a dent is tapped out. Once primer or paint covers it, it goes.)
	F.Dents.erase(std::remove_if(F.Dents.begin(), F.Dents.end(), [](const PartDent& D) { return D.Depth <= 0 && D.Chip <= 0; }), F.Dents.end());
}

int Dented(const PartFinish& F)
{
	int N = 0;
	for (const PartDent& D : F.Dents) N += D.Depth > 0 ? 1 : 0;
	return N;
}

double DentLeft(const PartFinish& F)
{
	double Sum = 0;
	for (const PartDent& D : F.Dents) Sum += std::max(0.0, D.Depth);
	return Sum;
}

TapResult Tap(PartFinish& F, const V3& At, double Strength, double Kit)
{
	const RepairTuning& T = Tune();
	TapResult R;
	const int i = DentAt(F, At);
	if (i < 0 || Strength <= 0)
	{
		R.Tone = 1;
		return R;
	}
	PartDent& D = F.Dents[size_t(i)];
	R.bHit = true;
	R.Dent = i;
	R.Tone = ToneOf(D.Depth);
	// (Never more than what is left: it comes out to flat and no further.)
	const double Take = std::min(std::max(0.0, D.Depth), (T.TakeShare * D.Depth + T.TakeLeast) * std::min(3.0, Strength) * std::max(0.0, Kit));
	D.Depth -= Take;
	R.Took = Take;
	if (D.Depth < T.Done)
	{
		R.bDentOut = true;
		D.Depth = 0;
	}
	// Nearly there: the rest comes out by itself.
	if (DentLeft(F) < T.FinishLeft)
	{
		for (PartDent& O : F.Dents)
			if (O.Depth > 0) O.Depth = 0, R.bDentOut = true;
	}
	R.bPanelDone = DentLeft(F) <= 0;
	Tidy(F);
	return R;
}

// ---- bends ----

bool Bendable(const std::string& P)
{
	return Starts(P, "bumper") || Starts(P, "door") || Starts(P, "grille") || Starts(P, "bonnet") || Starts(P, "wing") || Starts(P, "rearWing") ||
		   Starts(P, "bedSide") || Starts(P, "tailgate");
}

double BendWeight(const std::string& P)
{
	if (!Bendable(P)) return 0;
	if (Starts(P, "bumper")) return 1;
	if (Starts(P, "door")) return 0.7;
	if (Starts(P, "wing") || Starts(P, "rearWing")) return 0.4;
	return 0.3;
}

PullResult Straighten(PartFinish& F, double Amount)
{
	PullResult R;
	if (F.Bend <= 0 || Amount <= 0) return R;
	const double Was = F.Bend;
	F.Bend = std::max(0.0, F.Bend - Amount);
	if (F.Bend < Tune().BendLeast) F.Bend = 0;
	R.Took = Was - F.Bend;
	R.bStraight = F.Bend == 0;
	return R;
}

double PullAmount(EPull How, double Dt, double Tension)
{
	const RepairTuning& T = Tune();
	switch (How)
	{
	case EPull::Winch:
		if (Tension <= T.WinchLeast) return 0;
		return T.WinchRate * std::max(0.0, Dt) * std::min(1.0, (Tension - T.WinchLeast) / (T.WinchFull - T.WinchLeast));
	case EPull::Jack: return T.JackRate * std::max(0.0, Dt);
	case EPull::Press: return T.PressTake;
	case EPull::Ram: return T.RamTake;
	}
	return 0;
}

bool SmallEnough(double Kg) { return Kg <= Tune().SmallKg; }

std::vector<double> DealBends(const std::vector<std::string>& Parts, double Age, int Seed)
{
	std::vector<double> Out(Parts.size(), 0.0);
	const double A = Clamp01(Age);
	if (A < Tune().WreckFrom) return Out;
	for (size_t i = 0; i < Parts.size(); i++)
	{
		if (!Bendable(Parts[i])) continue;
		DeadIronCondition::Stream r(double((HashOf(Parts[i]) ^ uint32_t(Seed * 40503u + 7u)) % 2147483646u));
		r();
		if (r() < Tune().WreckChance * A * BendWeight(Parts[i])) Out[i] = 0.35 + 0.65 * r();
	}
	return Out;
}

double BendFromKnock(const std::string& Part, double Depth)
{
	const RepairTuning& T = Tune();
	if (!Bendable(Part) || Depth <= T.KnockBendFrom) return 0;
	return Clamp01((Depth - T.KnockBendFrom) / T.KnockBendFull);
}

std::vector<DeadIronCondition::Dent> BendDents(const DeadIronCondition::PartGeom& G, double Bend, int Seed)
{
	std::vector<DeadIronCondition::Dent> Out;
	if (Bend <= 0 || G.Pos.empty()) return Out;
	// Its box (own frame): the thinnest way through it is the way it bends; it bends at one end of its
	// longest way across.
	const V3 Size = G.Hi - G.Lo, Mid = (G.Lo + G.Hi) * 0.5;
	const double S[3] = {Size.x, Size.y, Size.z};
	int Thin = 0;
	for (int k = 1; k < 3; k++)
		if (S[k] < S[Thin]) Thin = k;
	int Long = Thin == 0 ? 1 : 0;
	for (int k = 0; k < 3; k++)
		if (k != Thin && S[k] > S[Long]) Long = k;
	// Into her: a side panel toward her middle line, one across her front or back toward her middle,
	// one lying flat (a bonnet top) down. (Worked out in her design frame, from where the part sits.)
	const V3 OnHer = DeadIronCondition::PartToDesign(G, Mid);
	V3 IntoDesign;
	if (Thin == 1) IntoDesign = V3(0, -1, 0);
	else
	{
		const V3 Axis = DeadIronCondition::DirToPart(Thin == 0 ? V3(1, 0, 0) : V3(0, 0, 1));
		// (The thin way in the design frame: x across her or z along her.)
		if (std::fabs(Axis.x) > 0.5) IntoDesign = V3(OnHer.x > 0 ? -1 : 1, 0, 0);
		else
		{
			const bool bBack = Starts(G.Id, "tailgate") || G.Id.find("Rear") != std::string::npos || G.Id.find("back") != std::string::npos ||
							   G.Id.find("Back") != std::string::npos;
			IntoDesign = V3(0, 0, bBack ? -1 : 1);
		}
	}
	const V3 Into = DeadIronCondition::DirToPart(IntoDesign).Normalized();
	const double Half[3] = {Size.x * 0.5, Size.y * 0.5, Size.z * 0.5};
	DeadIronCondition::Stream r(double((HashOf(G.Id) ^ uint32_t(Seed * 2246822519u)) % 2147483646u));
	r();
	const double End = r() < 0.5 ? -1 : 1;
	V3 At = Mid;
	double* A = Long == 0 ? &At.x : Long == 1 ? &At.y : &At.z;
	*A += End * Half[Long] * 0.75;
	At = At - Into * Half[Thin];   // (on its outer face)
	DeadIronCondition::Dent D;
	D.At = At;
	D.Into = Into;
	D.R = std::min(0.7, std::max(0.15, S[Long] * 0.45));
	D.Depth = Clamp01(Bend) * Tune().BendBow * std::min(1.0, std::max(0.35, S[Long] / 1.2));
	D.Flat = 0.3;
	Out.push_back(D);
	return Out;
}

// ---- the track rod ----

double SteerPull(double Bent) { return -Clamp01(Bent) * Tune().PullAt1; }

double RodFromKnock(const DeadIronCondition::Knock& K, double Front)
{
	// (Low at her front: below 0.8 m, within a metre of her front axle, hit from ahead or below.)
	if (K.At.y > 0.8 || std::fabs(K.At.z - Front) > 1.0) return 0;
	if (K.Into.z < 0.4 && K.Into.y < 0.4) return 0;
	return Clamp01(K.Depth / Tune().RodKnock);
}

double DealRod(double Age, int Seed)
{
	DeadIronCondition::Stream r(double((uint32_t(Seed) * 2654435761u + 99u) % 2147483646u));
	r();
	if (Clamp01(Age) < Tune().WreckFrom) return 0.0;
	return r() < Tune().RodWreck * Clamp01(Age) ? 0.4 + 0.6 * r() : 0.0;
}

// ---- worth ----

double Worth(const PartFinish& F)
{
	const RepairTuning& T = Tune();
	return Clamp01(1 - T.DentWorth * std::min(1.0, DentLeft(F) / T.DentsFull) - T.BendWorth * Clamp01(F.Bend));
}
} // namespace DeadIronRepair
