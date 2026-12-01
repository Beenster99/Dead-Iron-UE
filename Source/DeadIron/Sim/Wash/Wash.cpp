#include "Wash/Wash.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronWash
{
const WashTuning& DefaultWash()
{
	static const WashTuning T;
	return T;
}

bool ReadWash(const DeadIronSim::Json& Root, WashTuning& Out, std::string* Why)
{
	const DeadIronSim::Json* J = Root.Get("jet");
	const DeadIronSim::Json* M = Root.Get("machine");
	const DeadIronSim::Json* W = Root.Get("map");
	if (!J || !J->IsObject() || !M || !M->IsObject() || !W || !W->IsObject())
	{
		if (Why) *Why = "no \"jet\", \"machine\" or \"map\"";
		return false;
	}
	Out = WashTuning{};
	Out.HoseCm = J->Num("hoseCm", Out.HoseCm);
	Out.ReachCm = J->Num("reachCm", Out.ReachCm);
	Out.SpotM = J->Num("spotM", Out.SpotM);
	Out.FadeM = J->Num("fadeM", Out.FadeM);
	Out.Rate = J->Num("rate", Out.Rate);
	Out.AutoDone = J->Num("autoDone", Out.AutoDone);
	Out.FlecksPerCoat = J->Num("flecksPerCoat", Out.FlecksPerCoat);
	Out.GlobsPerCoat = J->Num("globsPerCoat", Out.GlobsPerCoat);
	Out.CellM = W->Num("cellM", Out.CellM);
	Out.CleanEnough = W->Num("cleanEnough", Out.CleanEnough);
	Out.MuddierBy = W->Num("muddierBy", Out.MuddierBy);
	Out.RunW = M->Num("runW", Out.RunW);
	Out.IdleW = M->Num("idleW", Out.IdleW);
	Out.SendEvery = M->Num("sendEvery", Out.SendEvery);
	Out.SprayHold = M->Num("sprayHold", Out.SprayHold);
	std::string Bad;
	if (!(Out.HoseCm >= 200 && Out.HoseCm <= 3000)) Bad = "jet.hoseCm not 200 to 3000";
	else if (!(Out.ReachCm > 50 && Out.ReachCm <= 1000)) Bad = "jet.reachCm not above 50 and at most 1000";
	else if (!(Out.SpotM > 0.05 && Out.SpotM < 2)) Bad = "jet.spotM not 0.05 to 2";
	else if (!(Out.FadeM >= 0)) Bad = "jet.fadeM below 0";
	else if (!(Out.Rate > 0 && Out.Rate <= 10)) Bad = "jet.rate not above 0 and at most 10";
	else if (!(Out.AutoDone > 0.3 && Out.AutoDone <= 1)) Bad = "jet.autoDone not above 0.3 and at most 1";
	else if (!(Out.CellM >= 0.1 && Out.CellM <= 2)) Bad = "map.cellM not 0.1 to 2";
	else if (!(Out.RunW > 0 && Out.RunW < 6000)) Bad = "machine.runW not above 0 and under 6000";
	else if (!(Out.SendEvery > 0 && Out.SprayHold > Out.SendEvery)) Bad = "machine.sprayHold not longer than sendEvery";
	if (!Bad.empty())
	{
		if (Why) *Why = Bad;
		return false;
	}
	return true;
}

void Begin(WashMap& M, const std::array<double, WetBands>& Dirt, double Z0, double Z1, double HalfX, const WashTuning& T, const DeadIronSim::FBodyWetConfig& C)
{
	M.bBegun = true;
	M.Z0 = std::min(Z0, Z1);
	M.Z1 = std::max(Z0, Z1);
	if (M.Z1 - M.Z0 < 0.5) M.Z1 = M.Z0 + 0.5;
	M.HalfX = std::max(0.3, HalfX);
	M.Clean = -C.MostClean;
	M.Cols = std::max(2, int(std::ceil((M.Z1 - M.Z0) / std::max(0.1, T.CellM))));
	M.Start = Dirt;
	M.Left.assign(size_t(2 * M.Cols * WetBands), 1.f);
}

double WashAt(WashMap& M, const V3& P, double Dt, const WashTuning& T, const DeadIronSim::FBodyWetConfig& C)
{
	if (!M.bBegun || Dt <= 0) return 0.0;
	Dt = std::min(Dt, 0.5);
	// Which sides it washes: the one it hits, or both on her ends and roof (near her middle line, or off
	// her front or back).
	const bool bEnd = P.z < M.Z0 + 0.15 || P.z > M.Z1 - 0.15;
	const bool bBoth = bEnd || std::fabs(P.x) < M.HalfX * 0.55;
	const int Side = P.x < 0 ? 0 : 1;
	// (Off her ends, the jet meets the end's face: on her length it is at the end's cells.)
	const double Z = std::min(M.Z1, std::max(M.Z0, P.z));
	const double Y = std::max(0.0, std::min(C.Band * WetBands, P.y));
	const double ColLen = (M.Z1 - M.Z0) / M.Cols;
	const double Off = T.Rate * Dt;
	double Took = 0.0;
	for (int S = 0; S < 2; ++S)
	{
		if (!bBoth && S != Side) continue;
		for (int Col = 0; Col < M.Cols; ++Col)
		{
			const double Zc = M.Z0 + (Col + 0.5) * ColLen;
			const double Dz = std::max(0.0, std::fabs(Zc - Z) - ColLen * 0.5);
			if (Dz > T.SpotM + T.FadeM) continue;
			for (int B = 0; B < WetBands; ++B)
			{
				const double Yc = (B + 0.5) * C.Band;
				const double Dy = std::max(0.0, std::fabs(Yc - Y) - C.Band * 0.5);
				const double D = std::sqrt(Dz * Dz + Dy * Dy);
				// (Dead Iron's washAt: all within the spot, fading to nothing over the fade beyond it.)
				const double Near = T.FadeM > 0 ? 1.0 - std::min(1.0, std::max(0.0, (D - T.SpotM) / T.FadeM)) : (D <= T.SpotM ? 1.0 : 0.0);
				if (Near <= 0) continue;
				float& L = M.Left[size_t(M.Index(S, Col, B))];
				const double Was = L;
				L = float(std::max(0.0, Was - Off * Near));
				// What came off, as a share of a full coat on this cell.
				Took += (Was - L) * std::max(0.0, M.Start[size_t(B)] - M.Clean) / (1.0 - M.Clean) / double(2 * M.Cols);
			}
		}
	}
	return Took;
}

double CleanShare(const WashMap& M, const WashTuning& T)
{
	if (!M.bBegun) return 0.0;
	double Had = 0.0, Left = 0.0;
	for (int B = 0; B < WetBands; ++B)
	{
		const double W = std::max(0.0, M.Start[size_t(B)] - M.Clean);
		double Sum = 0.0;
		for (int S = 0; S < 2; ++S)
			for (int Col = 0; Col < M.Cols; ++Col) Sum += M.Left[size_t(M.Index(S, Col, B))];
		Had += W;
		Left += W * Sum / double(2 * M.Cols);
	}
	// (Her own grime counts too, but a truck with next to nothing on her is clean already.)
	double Fresh = 0.0;
	for (int B = 0; B < WetBands; ++B) Fresh += std::max(0.0, M.Start[size_t(B)]);
	if (Had <= 1e-6 || (Fresh < T.CleanEnough && Had < T.CleanEnough + WetBands * 0.05)) return 1.0;
	return std::min(1.0, std::max(0.0, 1.0 - Left / Had));
}

void Bands(const WashMap& M, std::array<double, WetBands>& Out)
{
	for (int B = 0; B < WetBands; ++B)
	{
		if (!M.bBegun)
		{
			Out[size_t(B)] = 0.0;
			continue;
		}
		double Sum = 0.0;
		for (int S = 0; S < 2; ++S)
			for (int Col = 0; Col < M.Cols; ++Col) Sum += M.Left[size_t(M.Index(S, Col, B))];
		const double Share = Sum / double(2 * M.Cols);
		const double Start = M.Start[size_t(B)];
		Out[size_t(B)] = Start > M.Clean ? M.Clean + (Start - M.Clean) * Share : Start;
	}
}

bool Done(const WashMap& M, const WashTuning& T) { return M.bBegun && CleanShare(M, T) >= T.AutoDone; }

bool MuddierThan(const WashMap& M, const std::array<double, WetBands>& Dirt, const WashTuning& T)
{
	if (!M.bBegun) return false;
	std::array<double, WetBands> Now{};
	Bands(M, Now);
	for (int B = 0; B < WetBands; ++B)
		if (Dirt[size_t(B)] > Now[size_t(B)] + T.MuddierBy) return true;
	return false;
}
} // namespace DeadIronWash
