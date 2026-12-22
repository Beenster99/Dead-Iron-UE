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
	int Deep;
	double OnTrack, OnRoad;
};
constexpr FWornClass WornClasses[] = {
	{0.70, 0.10, 0.022, {0, 4}, 0, 3.0, 4.0}, // a car, a Land Rover
	{0.78, 0.11, 0.028, {3, 4}, 1, 1.0, 3.0}, // a van, a pickup
	{0.93, 0.20, 0.045, {2, 5}, 2, 1.0, 2.0}, // a lorry on twin rear tyres
	{0.90, 0.27, 0.040, {1, 1}, 3, 3.0, 1.0}, // a tractor's big rear tyres (the person's photos: 50-60 cm chevrons)
	{0.95, 0.16, 0.045, {5, 1}, 2, 2.0, 1.0}, // the estate's trucks
	{1.03, 0.21, 0.055, {2, 5}, 2, 1.0, 1.0}, // a timber wagon
};
constexpr double WornPi = 3.14159265358979323846;
inline double WornWrap(double A)
{
	A = std::fmod(A, 2 * WornPi);
	return A < 0 ? A + 2 * WornPi : A;
}
} // namespace

void FWornWays::Reset()
{
	Ways.clear();
	Segs.clear();
	Arcs.clear();
	Start.clear();
	ArcStart.clear();
	ArcIndex.clear();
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
	struct FLine
	{
		std::vector<double> X, Z, Ok;
	};
	std::vector<FLine> Lines;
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
			P.Deep = P.Pattern == 1 ? 3 : Cl->Deep;
			P.Rank = R(11);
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
		Lines.emplace_back();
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
		Lines.back() = {Px, Pz, Ok};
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

	// Where a way joins another, its traffic turned onto that one (either way along it, unless that one ends
	// there too): each of its passes round its own curve, so the prints fan out and cross at the corner.
	for (size_t Wi = 0; Wi < Ways.size(); ++Wi)
	{
		const FLine& Ln = Lines[Wi];
		const size_t Np = Ln.X.size();
		if (Np < 2) continue;
		const FWay& W = Ways[Wi];
		for (const int End : {0, 1})
		{
			const size_t K = End ? Np - 1 : 0, K2 = End ? Np - 2 : 1;
			if (Ln.Ok[K] < 0.5) continue;
			const double Ex = Ln.X[K], Ez = Ln.Z[K];
			double Ux = Ex - Ln.X[K2], Uz = Ez - Ln.Z[K2];
			const double Ul = std::hypot(Ux, Uz);
			if (Ul < 1e-3) continue;
			Ux /= Ul, Uz /= Ul;
			// (The way's own left, for its passes' lines: along its line, first point to last.)
			const double Nx = End ? -Uz : Uz, Nz = End ? Ux : -Ux;
			// The other way it meets: the nearest middle of another way, within its width and a little.
			int Best = -1;
			double BestD = 1e18, Bt = 0;
			for (size_t Si = 0; Si < Segs.size(); ++Si)
			{
				const FSeg& Sg = Segs[Si];
				if (Sg.Way == int(Wi)) continue;
				const double Px = Ex - Sg.Ax, Pz = Ez - Sg.Az;
				const double Tc = std::clamp(Px * Sg.Dx + Pz * Sg.Dz, 0.0, Sg.Len);
				const double D = std::hypot(Px - Sg.Dx * Tc, Pz - Sg.Dz * Tc);
				if (D > Ways[size_t(Sg.Way)].Half + 2.0 || D >= BestD) continue;
				BestD = D, Best = int(Si), Bt = Tc;
			}
			if (Best < 0) continue;
			const FSeg& Om = Segs[size_t(Best)];
			const FWay& O = Ways[size_t(Om.Way)];
			const bool bFirst = Om.S0 == 0.0 && Bt < 0.5;
			const bool bLast = (size_t(Best) + 1 == Segs.size() || Segs[size_t(Best) + 1].Way != Om.Way) && Bt > Om.Len - 0.5;
			const double Mx = Om.Ax + Om.Dx * Bt, Mz = Om.Az + Om.Dz * Bt;
			for (int V = 0; V < int(W.Passes.size()); ++V)
			{
				const auto R = [&](uint32_t Salt) { return WornHash01(W.Seed, V + 16 * End, 300u + Salt); };
				if (R(0) < 0.2) continue;   // (some went on another way)
				// Which way it turned: onto the other way along its line or back, unless it ends there.
				double Sgn = R(1) < 0.5 ? 1.0 : -1.0;
				if (bFirst) Sgn = 1.0;
				if (bLast) Sgn = -1.0;
				if (bFirst && bLast) continue;
				const double Tx = Om.Dx * Sgn, Tz = Om.Dz * Sgn;
				const double Cr = Ux * Tz - Uz * Tx, Dt = Ux * Tx + Uz * Tz;
				const double Th = std::acos(std::clamp(Dt, -1.0, 1.0));
				if (Th < 25.0 * WornPi / 180 || Th > 155.0 * WornPi / 180) continue;   // (on straight, or back the way it came)
				const FPass& P = W.Passes[size_t(V)];
				// In on its own line; out on the other way's, keeping left on a road.
				const double Q1x = Ex + Nx * P.Base, Q1z = Ez + Nz * P.Base;
				const double Out = (O.bTrack ? 0.0 : 0.6) + 0.3 * (2 * R(2) - 1);
				const double Q2x = Mx - Tz * Out, Q2z = Mz + Tx * Out;
				const double A = ((Q2x - Q1x) * Tz - (Q2z - Q1z) * Tx) / Cr;
				const double Ix = Q1x + Ux * A, Iz = Q1z + Uz * A;
				double Rad = 4.5 + 7.5 * R(3);
				double L = Rad * std::tan(0.5 * Th);
				if (L > 12.0) L = 12.0, Rad = L / std::tan(0.5 * Th);
				const double A1x = Ix - Ux * L, A1z = Iz - Uz * L, A2x = Ix + Tx * L, A2z = Iz + Tz * L;
				if (Allowed(Ix, Iz, Tx, Tz) < 0.5 || Allowed(A2x, A2z, Tx, Tz) < 0.5) continue;
				const double S = Cr > 0 ? 1.0 : -1.0;
				FArc Ac;
				Ac.Cx = A1x - Uz * Rad * S;
				Ac.Cz = A1z + Ux * Rad * S;
				Ac.R = Rad;
				Ac.A0 = std::atan2(A1z - Ac.Cz, A1x - Ac.Cx);
				Ac.Sweep = S * Th;
				Ac.Tx = Tx, Ac.Tz = Tz;
				Ac.Lead = 6.0 + 8.0 * R(4);
				Ac.P = P;
				Ac.P.Depth = P.Depth * (0.7 + 0.3 * R(5));
				Ac.P.Dir = R(6) < 0.5 ? 1.0 : -1.0;   // (turning in or out)
				Ac.P.Rank = R(7);
				(void)A2x, (void)A2z;
				Arcs.push_back(Ac);
			}
		}
	}

	// File them: every bucket a segment's reach (its way's half width and a margin) touches.
	double X0 = 1e18, Z0 = 1e18, X1 = -1e18, Z1 = -1e18;
	for (const FSeg& Sg : Segs)
	{
		X0 = std::min({X0, Sg.Ax, Sg.Ax + Sg.Dx * Sg.Len});
		X1 = std::max({X1, Sg.Ax, Sg.Ax + Sg.Dx * Sg.Len});
		Z0 = std::min({Z0, Sg.Az, Sg.Az + Sg.Dz * Sg.Len});
		Z1 = std::max({Z1, Sg.Az, Sg.Az + Sg.Dz * Sg.Len});
	}
	// (A turn's box: its whole circle and its lead out.)
	auto ArcBox = [](const FArc& Ac, double& Ax0, double& Az0, double& Ax1, double& Az1) {
		const double Rr = Ac.R + Ac.P.Half + Ac.P.Tyre * 2.2 + 0.5;
		const double Ex = Ac.Cx + Ac.R * std::cos(Ac.A0 + Ac.Sweep) + Ac.Tx * Ac.Lead, Ez = Ac.Cz + Ac.R * std::sin(Ac.A0 + Ac.Sweep) + Ac.Tz * Ac.Lead;
		Ax0 = std::min(Ac.Cx - Rr, Ex - 2), Ax1 = std::max(Ac.Cx + Rr, Ex + 2);
		Az0 = std::min(Ac.Cz - Rr, Ez - 2), Az1 = std::max(Ac.Cz + Rr, Ez + 2);
	};
	for (const FArc& Ac : Arcs)
	{
		double Ax0, Az0, Ax1, Az1;
		ArcBox(Ac, Ax0, Az0, Ax1, Az1);
		X0 = std::min(X0, Ax0), Z0 = std::min(Z0, Az0), X1 = std::max(X1, Ax1), Z1 = std::max(Z1, Az1);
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

	auto EachArc = [&](const FArc& Ac, auto&& Fn) {
		double Ax0, Az0, Ax1, Az1;
		ArcBox(Ac, Ax0, Az0, Ax1, Az1);
		const int I0 = static_cast<int>((Ax0 - Bx0) / Bucket), I1 = static_cast<int>((Ax1 - Bx0) / Bucket);
		const int J0 = static_cast<int>((Az0 - Bz0) / Bucket), J1 = static_cast<int>((Az1 - Bz0) / Bucket);
		for (int J = std::max(0, J0); J <= std::min(Bnz - 1, J1); ++J)
			for (int I = std::max(0, I0); I <= std::min(Bnx - 1, I1); ++I) Fn(size_t(J) * Bnx + I);
	};
	std::vector<uint32_t> ArcCount(size_t(Bnx) * Bnz + 1, 0);
	for (const FArc& Ac : Arcs) EachArc(Ac, [&](size_t K) { ++ArcCount[K]; });
	ArcStart.assign(ArcCount.size(), 0);
	for (size_t K = 1; K < ArcCount.size(); ++K) ArcStart[K] = ArcStart[K - 1] + ArcCount[K - 1];
	ArcIndex.assign(ArcStart.back(), 0);
	std::vector<uint32_t> ArcFill(ArcStart.begin(), ArcStart.end() - 1);
	for (uint32_t Ai = 0; Ai < Arcs.size(); ++Ai) EachArc(Arcs[Ai], [&](size_t K) { ArcIndex[ArcFill[K]++] = Ai; });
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
			if (!ArcStart.empty() && ArcStart[K + 1] > ArcStart[K]) return true;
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
		const double Half = Ways[size_t(Sg.Way)].Half;
		double Dist = std::fabs(Across);
		if (Tc != Along)
		{
			// Most endpoint candidates in a road bucket are far outside its width.
			// Reject by either axis before evaluating the same exact distance for survivors.
			const double Ex = Px - Sg.Dx * Tc, Ez = Pz - Sg.Dz * Tc;
			if (std::fabs(Ex) > Half + 0.3 || std::fabs(Ez) > Half + 0.3) continue;
			Dist = std::hypot(Ex, Ez);
		}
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

double FWornWays::PassLine(const FWay& W, int V, double S, double* Slope) const
{
	const FPass& P = W.Passes[size_t(V)];
	const double Wide = std::clamp(W.Half - 1.45, 0.0, 0.4);
	auto At = [&](double U) {
		// The traffic's middle wanders across the way (a little more on a wide one), each pass about it on its own.
		return Wide * WornNoise1(U / 50.0, W.Seed, 3) + P.Base + P.Wander * WornNoise1(U / P.WanderLen, W.Seed, 40u + uint32_t(V));
	};
	if (Slope) *Slope = At(S + 0.5) - At(S - 0.5);
	return At(S);
}

double FWornWays::SoftPatch(const FWay& W, double S)
{
	// Soft stretches (the person, 0.19.0: "they don't seem to have much depth variation, do some at 10cm or
	// more depth"): about a fifth of a way's length, 15-60 m at a time, where the traffic sank in up to 2.4 x.
	return 1.0 + 1.4 * WornSmooth(0.3, 0.75, WornNoise1(S / 40.0, W.Seed, 7));
}

double FWornWays::PassDepth(const FWay& W, int V, double S) const
{
	return W.Passes[size_t(V)].Depth * (0.75 + 0.45 * WornNoise1(S / 15.0, W.Seed, 60u + uint32_t(V))) * SoftPatch(W, S);
}

namespace
{
// Where a turn's tyre (radius Rw round the turn's circle, then straight on) runs nearest (x, z): the distance from
// its middle line (m), the way it rolls there (unit, as the turn goes), how far into its lead out (0..1, 0 on
// the curve). False if (x, z) is beside neither.
bool WornArcWheel(double Cx, double Cz, double Rw, double A0, double Sweep, double Tx, double Tz, double Lead, double X, double Z,
	double Limit, double& Dist, double& Off, double& Hx, double& Hz, double& Into)
{
	const double Dx = X - Cx, Dz = Z - Cz, D = std::hypot(Dx, Dz);
	// (Only near its circle is the angle worth working out.)
	const bool bNear = D > 1e-6 && std::fabs(D - Rw) < Limit;
	const double T = !bNear ? 1e9 : Sweep > 0 ? WornWrap(std::atan2(Dz, Dx) - A0) : WornWrap(A0 - std::atan2(Dz, Dx));
	if (bNear && T <= std::fabs(Sweep))
	{
		const double Ex = Dx / D, Ez = Dz / D;
		Hx = Sweep > 0 ? -Ez : Ez;
		Hz = Sweep > 0 ? Ex : -Ex;
		Dist = std::fabs(D - Rw);
		// (To the tyre's middle, along the heading's left: (Rw - D) along the outward e.)
		Off = (Rw - D) * (Ex * -Hz + Ez * Hx);
		Into = 0;
		return true;
	}
	const double Ae = A0 + Sweep;
	const double Px = Cx + Rw * std::cos(Ae), Pz = Cz + Rw * std::sin(Ae);
	const double Al = (X - Px) * Tx + (Z - Pz) * Tz;
	if (Al < 0 || Al > Lead) return false;
	const double Lat = (X - Px) * -Tz + (Z - Pz) * Tx;
	Hx = Tx, Hz = Tz;
	Dist = std::fabs(Lat);
	Off = -Lat;
	Into = Al / Lead;
	return true;
}
} // namespace

void FWornWays::ArcPress(double X, double Z, double& Sum, double& Lip) const
{
	Sum = Lip = 0;
	if (ArcStart.empty()) return;
	const int I = static_cast<int>(std::floor((X - Bx0) / Bucket)), J = static_cast<int>(std::floor((Z - Bz0) / Bucket));
	if (I < 0 || J < 0 || I >= Bnx || J >= Bnz) return;
	const size_t K = size_t(J) * Bnx + I;
	for (uint32_t N = ArcStart[K]; N < ArcStart[K + 1]; ++N)
	{
		const FArc& Ac = Arcs[ArcIndex[N]];
		for (const double Side : {-1.0, 1.0})
		{
			double Dist, Off, Hx, Hz, Into;
			if (!WornArcWheel(Ac.Cx, Ac.Cz, Ac.R + Side * Ac.P.Half, Ac.A0, Ac.Sweep, Ac.Tx, Ac.Tz, Ac.Lead, X, Z, Ac.P.Tyre * 2.2 + 0.5, Dist, Off, Hx, Hz, Into)) continue;
			const double U = Dist / Ac.P.Tyre;
			if (U >= 2.2) continue;
			const double D = Ac.P.Depth * Ac.Weight * (1 - Into);
			Sum += D * WornSmooth(1.15, 0.75, U);
			Lip += 0.25 * D * WornBump((U - 1.55) / 0.55);
		}
	}
}

int FWornWays::PrintsAt(double X, double Z, double Reach, FTreadPrint* Out, int Max) const
{
	if (Max <= 0) return 0;
	FTreadPrint Cand[48];
	double Prio[48];
	int Nc = 0;
	auto Add = [&](const FPass& P, double Hx, double Hz, double Off) {
		if (Nc >= 48 || std::fabs(Off) > P.Tyre + Reach) return;
		FTreadPrint& T = Cand[Nc];
		T.Hx = Hx * P.Dir, T.Hz = Hz * P.Dir;
		T.Off = Off * P.Dir;   // (the heading's left turns with it)
		T.Half = P.Tyre;
		T.Pattern = P.Pattern;
		T.Deep = P.Deep;
		T.Rank = P.Rank;
		Prio[Nc] = (std::fabs(Off) < P.Tyre ? 2.0 : 0.0) + P.Rank;
		++Nc;
	};
	double T = 0, C = 0;
	const int Si = Nearest(X, Z, T, C);
	if (Si >= 0)
	{
		const FSeg& Sg = Segs[size_t(Si)];
		const double Wt = Sg.Wa + (Sg.Wb - Sg.Wa) * (Sg.Len > 0 ? T / Sg.Len : 0.0);
		const FWay& W = Ways[size_t(Sg.Way)];
		if (Wt >= 0.5 && std::fabs(C) < W.Half)
			for (int V = 0; V < int(W.Passes.size()); ++V)
			{
				double Slope = 0;
				const double Line = PassLine(W, V, Sg.S0 + T, &Slope);
				const double Nm = std::sqrt(1 + Slope * Slope);
				const double Hx = (Sg.Dx - Slope * Sg.Dz) / Nm, Hz = (Sg.Dz + Slope * Sg.Dx) / Nm;
				for (const double Side : {-1.0, 1.0}) Add(W.Passes[size_t(V)], Hx, Hz, (Line + Side * W.Passes[size_t(V)].Half - C) / Nm);
			}
	}
	if (!ArcStart.empty())
	{
		const int I = static_cast<int>(std::floor((X - Bx0) / Bucket)), J = static_cast<int>(std::floor((Z - Bz0) / Bucket));
		if (I >= 0 && J >= 0 && I < Bnx && J < Bnz)
		{
			const size_t K = size_t(J) * Bnx + I;
			for (uint32_t N = ArcStart[K]; N < ArcStart[K + 1]; ++N)
			{
				const FArc& Ac = Arcs[ArcIndex[N]];
				for (const double Side : {-1.0, 1.0})
				{
					double Dist, Off, Hx, Hz, Into;
					if (!WornArcWheel(Ac.Cx, Ac.Cz, Ac.R + Side * Ac.P.Half, Ac.A0, Ac.Sweep, Ac.Tx, Ac.Tz, Ac.Lead, X, Z, Ac.P.Tyre * 2.2 + 0.5, Dist, Off, Hx, Hz, Into)) continue;
					if (Into > 0.8) continue;
					Add(Ac.P, Hx, Hz, Off);
				}
			}
		}
	}
	// Those over the point first, then the latest laid; handed back latest (drawn on top) first.
	const int Take = std::min(Nc, Max);
	for (int A = 0; A < Take; ++A)
	{
		int Bi = A;
		for (int B = A + 1; B < Nc; ++B)
			if (Prio[B] > Prio[Bi]) Bi = B;
		std::swap(Cand[A], Cand[Bi]);
		std::swap(Prio[A], Prio[Bi]);
	}
	std::sort(Cand, Cand + Take, [](const FTreadPrint& A, const FTreadPrint& B) { return A.Rank > B.Rank; });
	for (int A = 0; A < Take; ++A) Out[A] = Cand[A];
	return Take;
}

double FWornWays::Change(double X, double Z, int Wet) const
{
	double ArcSum = 0, ArcLip = 0;
	ArcPress(X, Z, ArcSum, ArcLip);
	double T = 0, C = 0, H = 0, In = 0;
	const int Si = Nearest(X, Z, T, C);
	if (Si >= 0)
	{
		const FSeg& Sg = Segs[size_t(Si)];
		const double W = Sg.Wa + (Sg.Wb - Sg.Wa) * (Sg.Len > 0 ? T / Sg.Len : 0.0);
		if (W > 0)
		{
			const FWay& Wy = Ways[size_t(Sg.Way)];
			In = W * WornSmooth(Wy.Half + 0.1, Wy.Half - 0.55, std::fabs(C));
			H = W * Profile(Wy, Sg, Sg.S0 + T, C, X, Z, Wet, ArcSum * In);
		}
	}
	// A turn's prints off the ways (across a corner's verge), as one more trough of their own.
	if ((ArcSum > 0 || ArcLip > 0) && In < 1)
	{
		const double D0 = 0.07, Kept = RidgeKept(Wet), Silted = 0.6 + 0.4 * Kept;
		const double Off = ArcLip * std::max(0.0, 1.0 - ArcSum / 0.01) * Kept - D0 * (1 - std::exp(-ArcSum / D0)) * Silted;
		H += (1 - In) * std::clamp(Off, -0.24, 0.08);
	}
	return H;
}

double FWornWays::Profile(const FWay& W, const FSeg& Sg, double S, double C, double X, double Z, int Wet, double ArcSum) const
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
	const double Depth = std::min(0.22, (W.bTrack ? 0.075 : 0.065) * Vary * SoilF * (1.0 + 1.4 * Scour) * SoftPatch(W, S));
	// Wetter: ridges slump, troughs silt up and fill (less bumpy, more of a slither).
	const double Kept = RidgeKept(Wet), Silted = 0.6 + 0.4 * Kept, Filled = 0.7 + 0.3 * Kept;

	// The traffic's middle wanders across the way, a little more on a wide one (PassLine).
	const double Mid = std::clamp(W.Half - 1.45, 0.0, 0.4) * WornNoise1(S / 50.0, Seed, 3);
	// Ten vehicles' passes (FWay::Passes), each on its own line with its own track width, tyres and weight:
	// grooves of their own where they run apart, one deeper trough where they share a line.
	// (Turns' prints where this way joins another add to the pile: ArcSum.)
	double Sum = ArcSum, Berm = 0, Slot = 0;
	for (int V = 0; V < int(W.Passes.size()); ++V)
	{
		const FPass& P = W.Passes[size_t(V)];
		const double Line = PassLine(W, V, S);
		const double D = PassDepth(W, V, S);
		for (const double Side : {-1.0, 1.0})
		{
			const double U = std::fabs(C - (Line + Side * P.Half)) / P.Tyre;
			if (U >= 2.2) continue;
			// A tyre's print: a flat floor, sloped walls; the mud it pushed out a low lip beside it.
			const double G = WornSmooth(1.15, 0.75, U);
			Sum += D * G;
			Berm += 0.25 * D * WornBump((U - 1.55) / 0.55);
			// The scoured gulley in the heavy vehicles' lines, narrow and deep.
			if (Scour > 0 && P.Depth >= 0.04) Slot = std::max(Slot, WornBump((C - (Line + Side * P.Half)) / 0.12));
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
