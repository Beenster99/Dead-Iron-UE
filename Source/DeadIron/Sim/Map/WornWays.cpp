// The ways as years of traffic left them (WornWays.h, Docs/Ground.md "Worn ways").
#include "Map/WornWays.h"

#include <algorithm>
#include <cmath>

#include "Ground/MudContact.h"
#include "Map/EstateGround.h"
#include "Vehicle/SimJson.h"

namespace DeadIronSim
{
namespace
{
inline uint32_t WornMix(uint32_t H)
{
	H ^= H >> 16;
	H *= 0x7feb352du;
	H ^= H >> 15;
	H *= 0x846ca68bu;
	H ^= H >> 16;
	return H;
}
/** 0..1 from a seed and a whole number. */
inline double WornHash01(uint32_t Seed, int64_t K, uint32_t Salt)
{
	return WornMix(Seed ^ WornMix(static_cast<uint32_t>(K) * 0x9e3779b9u + Salt * 0x85ebca6bu)) / 4294967295.0;
}
/** Smooth value noise along a line, -1..1, one knot per unit of `U`. */
inline double WornNoise1(double U, uint32_t Seed, uint32_t Salt)
{
	const double F = std::floor(U);
	double T = U - F;
	T = T * T * (3 - 2 * T);
	const int64_t K = static_cast<int64_t>(F);
	const double A = WornHash01(Seed, K, Salt) * 2 - 1, B = WornHash01(Seed, K + 1, Salt) * 2 - 1;
	return A + (B - A) * T;
}
/** A rounded bump, 1 at 0, 0 from |u| = 1 (and its slope 0 there). */
inline double WornBump(double U) { return std::fabs(U) >= 1 ? 0.0 : (1 - U * U) * (1 - U * U); }
inline double WornSmooth(double E0, double E1, double V)
{
	const double T = std::clamp((V - E0) / (E1 - E0), 0.0, 1.0);
	return T * T * (3 - 2 * T);
}

// The vehicles that wore the ways: half track width, half tyre width (twins counted whole), how deep a pass
// presses, two tread patterns it may have (WornGround.h), and how often it is on a track and on a road.
struct FWornClass
{
	double Half, Tyre, Depth;
	int Pattern[2];
	double OnTrack, OnRoad;
};
constexpr FWornClass WornClasses[] = {
	{0.70, 0.10, 0.022, {0, 4}, 3.0, 4.0}, // a car, a Land Rover
	{0.78, 0.11, 0.028, {3, 4}, 1.0, 3.0}, // a van, a pickup
	{0.93, 0.20, 0.045, {2, 5}, 1.0, 2.0}, // a lorry on twin rear tyres
	{0.88, 0.23, 0.040, {1, 1}, 3.0, 1.0}, // a tractor's big rear tyres
	{0.95, 0.16, 0.045, {5, 1}, 2.0, 1.0}, // the estate's trucks
	{1.03, 0.21, 0.055, {2, 5}, 1.0, 1.0}, // a timber wagon
};
} // namespace

void FWornWays::Reset()
{
	Ways.clear();
	Segs.clear();
	Start.clear();
	Index.clear();
	Bnx = Bnz = 0;
}

bool FWornWays::Load(const std::string& FeaturesPath, const FEstateGround& Ground, std::string* Error)
{
	Reset();
	Json F;
	if (!Json::ParseFile(FeaturesPath, F, Error)) return false;
	Build(F, Ground);
	return true;
}

double FWornWays::RidgeKept(int Wet) { return 1.0 - 0.14 * std::clamp(Wet, 0, Levels - 1); }

void FWornWays::Build(const Json& Features, const FEstateGround& Ground)
{
	Reset();
	const Json* Ws = Features.Get("ways");
	if (!Ws) return;
	// Fords: no worn ground through the water or its approaches (features.json "fords").
	std::vector<std::array<double, 3>> Fords;
	if (const Json* Fs = Features.Get("fords"))
		for (const Json& Fj : Fs->A) Fords.push_back({Fj.Num("x"), Fj.Num("z"), 0.5 * Fj.Num("width", 6.0) + 5.0});
	auto Allowed = [&](double X, double Z, double Dx, double Dz) -> double {
		if (Ground.IsLoaded())
		{
			if (Ground.ClassAt(X, Z) == ClassYard) return 0.0;
			for (const double O : {-3.0, 0.0, 3.0})
				if (Ground.DeckAt(X + Dx * O, Z + Dz * O)) return 0.0;
		}
		for (const auto& Fd : Fords)
			if ((X - Fd[0]) * (X - Fd[0]) + (Z - Fd[1]) * (Z - Fd[1]) < Fd[2] * Fd[2]) return 0.0;
		return 1.0;
	};
	for (const Json& Wj : Ws->A)
	{
		const Json* Line = Wj.Get("line");
		if (!Line || Line->A.size() < 2) continue;
		FWay W;
		const std::string Kind = Wj.Str("kind", "track");
		W.bTrack = Kind == "track";
		W.Half = 0.5 * Wj.Num("width", W.bTrack ? 4.2 : 6.0);
		// (Its id's hash: the same wear on every machine, different on every way.)
		uint32_t H = 2166136261u;
		for (const char Ch : Wj.Str("id")) H = (H ^ static_cast<uint8_t>(Ch)) * 16777619u;
		W.Seed = WornMix(H);
		// Its ten passes: which vehicles, their lines and their tyres, all from its seed.
		for (int V = 0; V < PassesPerWay; ++V)
		{
			const auto R = [&](uint32_t Salt) { return WornHash01(W.Seed, V, 100u + Salt); };
			double Total = 0;
			for (const FWornClass& Cl : WornClasses) Total += W.bTrack ? Cl.OnTrack : Cl.OnRoad;
			double Pick = R(0) * Total;
			const FWornClass* Cl = &WornClasses[0];
			for (const FWornClass& K : WornClasses)
			{
				Pick -= W.bTrack ? K.OnTrack : K.OnRoad;
				Cl = &K;
				if (Pick <= 0) break;
			}
			FPass P;
			P.Half = Cl->Half * (0.97 + 0.06 * R(1));
			P.Tyre = Cl->Tyre * (0.9 + 0.2 * R(2));
			P.Depth = Cl->Depth * (0.8 + 0.4 * R(3));
			P.Pattern = Cl->Pattern[R(4) < 0.5 ? 0 : 1];
			P.Dir = R(5) < 0.5 ? 1.0 : -1.0;
			// Its line: on a track, near the middle, a hand or two either side; on a road, half keep to their own
			// side (on the left, as the way they go), half take the crown.
			const double Spread = (R(6) + R(7) - 1.0);   // -1..1, most near 0
			if (W.bTrack) P.Base = 0.3 * Spread;
			else P.Base = (R(8) < 0.5 ? 0.0 : 0.85 * P.Dir) + 0.3 * Spread;
			P.Wander = 0.08 + 0.22 * R(9);
			P.WanderLen = 20.0 + 70.0 * R(10);
			W.Passes.push_back(P);
		}
		const int Wi = static_cast<int>(Ways.size());
		Ways.push_back(W);
		const Json* Ys = Wj.Get("y");
		const size_t Np = Line->A.size();
		std::vector<double> Px(Np), Pz(Np), Py(Np), Ok(Np);
		for (size_t K = 0; K < Np; ++K)
		{
			Px[K] = Line->A[K].At(0);
			Pz[K] = Line->A[K].At(1);
			Py[K] = (Ys && K < Ys->A.size()) ? Ys->A[K].N : (Ground.IsLoaded() ? Ground.SurveyHeight(Px[K], Pz[K]) : 0.0);
		}
		for (size_t K = 0; K < Np; ++K)
		{
			const size_t A = K ? K - 1 : 0, B = std::min(Np - 1, K + 1);
			const double Dx = Px[B] - Px[A], Dz = Pz[B] - Pz[A], L = std::max(1e-6, std::hypot(Dx, Dz));
			Ok[K] = Allowed(Px[K], Pz[K], Dx / L, Dz / L);
		}
		double S = 0;
		for (size_t K = 0; K + 1 < Np; ++K)
		{
			FSeg Sg;
			const double Dx = Px[K + 1] - Px[K], Dz = Pz[K + 1] - Pz[K];
			Sg.Len = std::hypot(Dx, Dz);
			if (Sg.Len < 1e-3) continue;
			Sg.Ax = Px[K];
			Sg.Az = Pz[K];
			Sg.Dx = Dx / Sg.Len;
			Sg.Dz = Dz / Sg.Len;
			Sg.S0 = S;
			Sg.Grade = (Py[K + 1] - Py[K]) / Sg.Len;
			Sg.Wa = Ok[K];
			Sg.Wb = Ok[K + 1];
			Sg.Way = Wi;
			S += Sg.Len;
			Segs.push_back(Sg);
		}
	}
	if (Segs.empty()) return;
	// File them: every bucket a segment's reach (its way's half width and a margin) touches.
	double X0 = 1e18, Z0 = 1e18, X1 = -1e18, Z1 = -1e18;
	for (const FSeg& Sg : Segs)
	{
		X0 = std::min({X0, Sg.Ax, Sg.Ax + Sg.Dx * Sg.Len});
		X1 = std::max({X1, Sg.Ax, Sg.Ax + Sg.Dx * Sg.Len});
		Z0 = std::min({Z0, Sg.Az, Sg.Az + Sg.Dz * Sg.Len});
		Z1 = std::max({Z1, Sg.Az, Sg.Az + Sg.Dz * Sg.Len});
	}
	Bx0 = X0 - 8 - Bucket;
	Bz0 = Z0 - 8 - Bucket;
	Bnx = static_cast<int>((X1 - Bx0 + 8) / Bucket) + 2;
	Bnz = static_cast<int>((Z1 - Bz0 + 8) / Bucket) + 2;
	std::vector<uint32_t> Count(size_t(Bnx) * Bnz + 1, 0);
	auto Each = [&](const FSeg& Sg, auto&& Fn) {
		const double R = Ways[size_t(Sg.Way)].Half + 1.0;
		const double Ex = Sg.Ax + Sg.Dx * Sg.Len, Ez = Sg.Az + Sg.Dz * Sg.Len;
		const int I0 = static_cast<int>((std::min(Sg.Ax, Ex) - R - Bx0) / Bucket), I1 = static_cast<int>((std::max(Sg.Ax, Ex) + R - Bx0) / Bucket);
		const int J0 = static_cast<int>((std::min(Sg.Az, Ez) - R - Bz0) / Bucket), J1 = static_cast<int>((std::max(Sg.Az, Ez) + R - Bz0) / Bucket);
		for (int J = std::max(0, J0); J <= std::min(Bnz - 1, J1); ++J)
			for (int I = std::max(0, I0); I <= std::min(Bnx - 1, I1); ++I) Fn(size_t(J) * Bnx + I);
	};
	for (const FSeg& Sg : Segs) Each(Sg, [&](size_t K) { ++Count[K]; });
	Start.assign(Count.size(), 0);
	for (size_t K = 1; K < Count.size(); ++K) Start[K] = Start[K - 1] + Count[K - 1];
	Index.assign(Start.back(), 0);
	std::vector<uint32_t> Fill(Start.begin(), Start.end() - 1);
	for (uint32_t Si = 0; Si < Segs.size(); ++Si) Each(Segs[Si], [&](size_t K) { Index[Fill[K]++] = Si; });
}

bool FWornWays::AnyIn(double X0, double Z0, double X1, double Z1) const
{
	if (Segs.empty()) return false;
	const int I0 = std::max(0, static_cast<int>(std::floor((X0 - Bx0) / Bucket))), I1 = std::min(Bnx - 1, static_cast<int>(std::floor((X1 - Bx0) / Bucket)));
	const int J0 = std::max(0, static_cast<int>(std::floor((Z0 - Bz0) / Bucket))), J1 = std::min(Bnz - 1, static_cast<int>(std::floor((Z1 - Bz0) / Bucket)));
	for (int J = J0; J <= J1; ++J)
		for (int I = I0; I <= I1; ++I)
		{
			const size_t K = size_t(J) * Bnx + I;
			if (Start[K + 1] > Start[K]) return true;
		}
	return false;
}

int FWornWays::Nearest(double X, double Z, double& T, double& C) const
{
	if (Segs.empty()) return -1;
	const int I = static_cast<int>(std::floor((X - Bx0) / Bucket)), J = static_cast<int>(std::floor((Z - Bz0) / Bucket));
	if (I < 0 || J < 0 || I >= Bnx || J >= Bnz) return -1;
	const size_t K = size_t(J) * Bnx + I;
	int Best = -1;
	double BestR = 1e18;
	for (uint32_t N = Start[K]; N < Start[K + 1]; ++N)
	{
		const FSeg& Sg = Segs[Index[N]];
		const double Px = X - Sg.Ax, Pz = Z - Sg.Az;
		const double Along = Px * Sg.Dx + Pz * Sg.Dz;
		const double Across = Pz * Sg.Dx - Px * Sg.Dz;
		const double Tc = std::clamp(Along, 0.0, Sg.Len);
		const double Dist = Tc == Along ? std::fabs(Across) : std::hypot(Px - Sg.Dx * Tc, Pz - Sg.Dz * Tc);
		const double Half = Ways[size_t(Sg.Way)].Half;
		if (Dist > Half + 0.3) continue;
		// (Where ways meet, the one whose middle is nearest, for its width.)
		const double R = Dist / Half;
		if (R < BestR)
		{
			BestR = R;
			Best = static_cast<int>(Index[N]);
			T = Tc;
			C = (Across < 0 ? -Dist : Dist);
		}
	}
	return Best;
}

bool FWornWays::Locate(double X, double Z, double& Along, double& Across, double& Half) const
{
	double T = 0, C = 0;
	const int Si = Nearest(X, Z, T, C);
	if (Si < 0) return false;
	const FSeg& Sg = Segs[size_t(Si)];
	Along = Sg.S0 + T;
	Across = C;
	Half = Ways[size_t(Sg.Way)].Half;
	return true;
}

bool FWornWays::TreadAt(double X, double Z, double& Hx, double& Hz, int& Pattern) const
{
	double T = 0, C = 0;
	const int Si = Nearest(X, Z, T, C);
	if (Si < 0) return false;
	const FSeg& Sg = Segs[size_t(Si)];
	const double W = Sg.Wa + (Sg.Wb - Sg.Wa) * (Sg.Len > 0 ? T / Sg.Len : 0.0);
	if (W < 0.5) return false;
	FTreadOut Out;
	Profile(Ways[size_t(Sg.Way)], Sg, Sg.S0 + T, C, X, Z, 0, &Out);
	if (Out.Pass < 0) return false;
	Hx = Out.Hx;
	Hz = Out.Hz;
	Pattern = Out.Pattern;
	return true;
}

double FWornWays::Change(double X, double Z, int Wet) const
{
	double T = 0, C = 0;
	const int Si = Nearest(X, Z, T, C);
	if (Si < 0) return 0.0;
	const FSeg& Sg = Segs[size_t(Si)];
	const double W = Sg.Wa + (Sg.Wb - Sg.Wa) * (Sg.Len > 0 ? T / Sg.Len : 0.0);
	if (W <= 0) return 0.0;
	return W * Profile(Ways[size_t(Sg.Way)], Sg, Sg.S0 + T, C, X, Z, Wet);
}

double FWornWays::Profile(const FWay& W, const FSeg& Sg, double S, double C, double X, double Z, int Wet, FTreadOut* Tread) const
{
	const double Edge = WornSmooth(W.Half + 0.1, W.Half - 0.55, std::fabs(C));
	if (Edge <= 0) return 0.0;
	const uint32_t Seed = W.Seed;
	// How worn this stretch is: in lengths, a softer soil wears deeper (FEstateGround::WaySoil, 0.1..0.34, 0.2 usual).
	const double Soil = FEstateGround::WaySoil(X, Z);
	const double SoilF = std::clamp(1.0 + 2.0 * (Soil - 0.22), 0.7, 1.3);
	const double Vary = std::clamp(0.8 + 0.35 * WornNoise1(S / 32.0, Seed, 1) + 0.15 * WornNoise1(S / 9.0, Seed, 2), 0.35, 1.4);
	// On a slope the rain runs down the wheel troughs and scours them into gulleys.
	const double Grade = std::fabs(Sg.Grade);
	const double Scour = WornSmooth(0.04, 0.14, Grade);
	const double Depth = std::min(0.2, (W.bTrack ? 0.075 : 0.065) * Vary * SoilF * (1.0 + 1.4 * Scour));
	// Wetter: ridges slump, troughs silt up and fill (less bumpy, more of a slither).
	const double Kept = RidgeKept(Wet), Silted = 0.6 + 0.4 * Kept, Filled = 0.7 + 0.3 * Kept;

	// The traffic's middle wanders across the way, a little more on a wide one.
	const double Mid = std::clamp(W.Half - 1.45, 0.0, 0.4) * WornNoise1(S / 50.0, Seed, 3);
	// Ten vehicles' passes (FWay::Passes), each on its own line with its own track width, tyres and weight:
	// grooves of their own where they run apart, one deeper trough where they share a line.
	double Sum = 0, Berm = 0, Slot = 0, Best = 0;
	int BestPass = -1;
	for (int V = 0; V < int(W.Passes.size()); ++V)
	{
		const FPass& P = W.Passes[size_t(V)];
		const double Line = Mid + P.Base + P.Wander * WornNoise1(S / P.WanderLen, Seed, 40u + uint32_t(V));
		const double D = P.Depth * (0.7 + 0.3 * WornNoise1(S / 15.0, Seed, 60u + uint32_t(V)));
		for (const double Side : {-1.0, 1.0})
		{
			const double U = std::fabs(C - (Line + Side * P.Half)) / P.Tyre;
			if (U >= 2.2) continue;
			// A tyre's print: a flat floor, sloped walls; the mud it pushed out a low lip beside it.
			const double G = WornSmooth(1.15, 0.75, U);
			Sum += D * G;
			Berm += 0.25 * D * WornBump((U - 1.55) / 0.55);
			if (D * G > Best)
			{
				Best = D * G;
				BestPass = G > 0.5 ? V : -1;
			}
			// The scoured gulley in the heavy vehicles' lines, narrow and deep.
			if (Scour > 0 && P.Depth >= 0.04) Slot = std::max(Slot, WornBump((C - (Line + Side * P.Half)) / 0.12));
		}
	}
	if (Tread)
	{
		Tread->Pass = BestPass;
		if (BestPass >= 0)
		{
			const FPass& P = W.Passes[size_t(BestPass)];
			Tread->Hx = Sg.Dx * P.Dir;
			Tread->Hz = Sg.Dz * P.Dir;
			Tread->Pattern = P.Pattern;
		}
	}
	// Passes over one another make one deeper trough (a soft sum: worn to the way's depth, not a pile).
	const double Trough = Depth * (1 - std::exp(-Sum / Depth));
	const double Gulley = Depth * 0.5 * 1.4 * Scour * Slot;
	const double Lip = Berm * std::max(0.0, 1.0 - Sum / 0.01);

	// What stands up: a track's grass crown between the wheel lines and its low berms outside them; a road's camber.
	double Ridge = 0;
	if (W.bTrack)
	{
		Ridge += 0.04 * Vary * WornBump((C - Mid) / 0.45);
		Ridge += 0.025 * Vary * WornBump((std::fabs(C - Mid) - 1.6) / 0.3);
	}
	else Ridge += 0.015 * WornBump((C - Mid) / 1.0);

	// Potholes, mostly in the wheel lines, more where it's soft.
	double Hole = 0;
	{
		const double P = W.bTrack ? 11.0 : 16.0;
		const int64_t Q0 = static_cast<int64_t>(std::floor(S / P));
		for (int64_t Q = Q0 - 1; Q <= Q0 + 1; ++Q)
		{
			if (WornHash01(Seed, Q, 20) > 0.55 * SoilF) continue;
			const double Sp = (Q + WornHash01(Seed, Q, 21)) * P;
			const double H2 = WornHash01(Seed, Q, 22);
			const double Cp = WornHash01(Seed, Q, 23) < 0.7 ? Mid + (H2 < 0.5 ? -1 : 1) * (0.92 + 0.3 * (WornHash01(Seed, Q, 24) - 0.5))
			                                            : Mid + (2 * H2 - 1) * std::max(0.0, W.Half - 0.9);
			const double R = 0.35 + 0.5 * WornHash01(Seed, Q, 25);
			const double D2 = ((S - Sp) * (S - Sp) + (C - Cp) * (C - Cp)) / (R * R);
			if (D2 >= 1) continue;
			Hole = std::max(Hole, (0.04 + 0.08 * WornHash01(Seed, Q, 26)) * SoilF * (1 - D2 * D2));
		}
	}
	// On a slope, runnels the water has cut across the way, slantwise.
	if (Grade > 0.05)
	{
		const double P = 26.0;
		const double Chance = 0.6 * WornSmooth(0.05, 0.15, Grade);
		const int64_t Q0 = static_cast<int64_t>(std::floor(S / P));
		for (int64_t Q = Q0 - 1; Q <= Q0 + 1; ++Q)
		{
			if (WornHash01(Seed, Q, 30) > Chance) continue;
			const double Sg0 = (Q + WornHash01(Seed, Q, 31)) * P;
			const double Skew = (WornHash01(Seed, Q, 32) < 0.5 ? -1 : 1) * (0.5 + 0.4 * WornHash01(Seed, Q, 33));
			Hole = std::max(Hole, (0.05 + 0.05 * WornHash01(Seed, Q, 34)) * WornBump((S - Sg0 - Skew * C) / 0.22));
		}
	}
	// And a fine roughness all over: the bumps that shake a cab.
	const double Rough = 0.018 * MudContact::SoilNoise(X, Z, 0.9, 31u) + 0.01 * MudContact::SoilNoise(X, Z, 0.45, 32u);

	const double H = (Ridge + Lip) * Kept + (Rough > 0 ? Rough * Kept : Rough) - (Trough + Gulley) * Silted - Hole * Filled;
	return Edge * std::clamp(H, -0.24, 0.08);
}
} // namespace DeadIronSim
