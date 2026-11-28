// The estate's water: Dead Iron's waterAt over the baked burns, lochs and sea. See EstateWater.h.
#include "Water/EstateWater.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"
#include "Vehicle/VecMath.h"

namespace DeadIronSim
{
bool FEstateWater::Load(const std::string& Dir, const ITerrain& InGround, std::string* Error)
{
	Json F;
	if (!Json::ParseFile(Dir + "/features.json", F, Error)) return false;
	Streams.clear();
	Fords.clear();
	Lochs.clear();
	Reaches.clear();
	Squares.clear();
	if (const Json* S = F.Get("seaLevel"); S && S->IsNumber())
	{
		SeaLevel = S->N;
		bHasSea = true;
	}
	if (const Json* A = F.Get("streams"); A && A->IsArray())
		for (const Json& J : A->A)
		{
			FWaterStream S;
			S.Id = J.Str("id");
			S.Name = J.Str("name");
			S.Kind = J.Str("kind");
			S.Width = J.Num("width", 2.0);
			const Json* L = J.Get("line");
			const Json* W = J.Get("water");
			const Json* B = J.Get("bed");
			if (!L || !W || !L->IsArray() || !W->IsArray() || L->Size() != W->Size()) continue;
			for (size_t K = 0; K < L->A.size(); ++K)
			{
				S.X.push_back(L->A[K].At(0));
				S.Z.push_back(L->A[K].At(1));
				S.Water.push_back(W->A[K].N);
				S.Bed.push_back(B && B->IsArray() && K < B->A.size() ? B->A[K].N : W->A[K].N - 0.22);
			}
			Streams.push_back(std::move(S));
		}
	if (const Json* A = F.Get("lochs"); A && A->IsArray())
		for (const Json& J : A->A)
		{
			FWaterLoch L;
			L.X = J.Num("x");
			L.Z = J.Num("z");
			L.Level = J.Num("level");
			// (The bake counts a loch's 2 m cells; its reach is the circle of that area and 4 m more.)
			L.R = std::sqrt(4.0 * J.Num("cells", 1.0) / 3.14159265358979) + 4.0;
			Lochs.push_back(L);
		}
	Ground = &InGround;
	Flood.assign(Streams.size(), 0.0);
	Rise.assign(Streams.size(), Config.Rise);
	MeanFlood = MaxFlood = 0;

	// The stretches, and the squares they reach into (as far as a full flood spreads them).
	const double Bk = Config.Bucket;
	auto Cover = [&](double X0, double Z0, double X1, double Z1, auto&& Add) {
		for (int I = (int)std::floor(X0 / Bk); I <= (int)std::floor(X1 / Bk); ++I)
			for (int J = (int)std::floor(Z0 / Bk); J <= (int)std::floor(Z1 / Bk); ++J) Add(Squares[Key(I, J)]);
	};
	for (int Si = 0; Si < (int)Streams.size(); ++Si)
	{
		const FWaterStream& S = Streams[Si];
		const int N = (int)S.X.size();
		if (N < 2) continue;
		const double Half = S.Width * 0.5 + 0.8;
		const double Down = S.Water.front() >= S.Water.back() ? 1.0 : -1.0;
		for (int K = 0; K + 1 < N; ++K)
		{
			FReach R;
			R.Ax = S.X[K];
			R.Az = S.Z[K];
			R.Bx = S.X[K + 1];
			R.Bz = S.Z[K + 1];
			R.Half = Half;
			R.Channel = S.Width * 0.5;
			R.Ay = S.Water[K];
			R.By = S.Water[K + 1];
			R.Stream = Si;
			// Downstream: toward the lower end of the stretch, or the burn's lower end where it is level.
			const double Drop = R.Ay - R.By;
			const double Way = std::fabs(Drop) > 1e-4 ? Sign(Drop) : Down;
			R.Current = Way * DesignCurrent(Si, K);
			const int Ri = (int)Reaches.size();
			Reaches.push_back(R);
			const double W = Half + Config.Widen;
			Cover(std::min(R.Ax, R.Bx) - W, std::min(R.Az, R.Bz) - W, std::max(R.Ax, R.Bx) + W, std::max(R.Az, R.Bz) + W,
				[&](FSquare& Q) { Q.Reaches.push_back(Ri); });
		}
	}
	for (int Li = 0; Li < (int)Lochs.size(); ++Li)
	{
		const FWaterLoch& L = Lochs[Li];
		Cover(L.X - L.R, L.Z - L.R, L.X + L.R, L.Z + L.R, [&](FSquare& Q) { Q.Lochs.push_back(Li); });
	}

	if (const Json* A = F.Get("fords"); A && A->IsArray())
		for (const Json& J : A->A)
		{
			FWaterFord D;
			D.X = J.Num("x");
			D.Z = J.Num("z");
			D.Yaw = J.Num("yaw");
			D.Water = J.Num("water");
			D.Bed = J.Num("bed");
			D.Width = J.Num("width", 7.2);
			D.Stream = J.Str("stream");
			D.StreamKind = J.Str("streamKind");
			D.Way = J.Str("way");
			D.StreamIndex = StreamAt(D.X, D.Z);
			if (D.StreamIndex < 0)
			{
				// (A ford's middle is on its burn's line; take the nearest line point within 10 m.)
				double BestD = 100.0;
				for (int Si = 0; Si < (int)Streams.size(); ++Si)
					for (size_t K = 0; K < Streams[Si].X.size(); ++K)
					{
						const double Dx = Streams[Si].X[K] - D.X, Dz = Streams[Si].Z[K] - D.Z;
						if (Dx * Dx + Dz * Dz < BestD) BestD = Dx * Dx + Dz * Dz, D.StreamIndex = Si;
					}
			}
			Fords.push_back(D);
		}
	++Version;
	return true;
}

double FEstateWater::DesignCurrent(int Si, int K) const
{
	if (Si < 0 || Si >= (int)Streams.size()) return 0.0;
	const FWaterStream& S = Streams[Si];
	const int N = (int)S.X.size();
	if (N < 2) return 0.0;
	K = std::clamp(K, 0, N - 2);
	// The slope over a few points either side (the baked line steps in 1 cm quanta).
	const int A = std::max(0, K - 3), B = std::min(N - 1, K + 4);
	double L = 0;
	for (int I = A; I < B; ++I) L += Len2(S.X[I + 1] - S.X[I], S.Z[I + 1] - S.Z[I]);
	const double Slope = std::max(Config.MinSlope, L > 0 ? std::fabs(S.Water[A] - S.Water[B]) / L : 0.0);
	const double Depth = std::max(0.05, 0.5 * ((S.Water[K] - S.Bed[K]) + (S.Water[K + 1] - S.Bed[K + 1])));
	// (Manning, the hydraulic radius of a wide shallow channel being its depth.)
	const double V = std::pow(Depth, 2.0 / 3.0) * std::sqrt(Slope) / Config.Manning;
	return Clamp(V, Config.MinCurrent, Config.MaxCurrent);
}

void FEstateWater::SetFlood(double F)
{
	F = Clamp(F, 0.0, 1.0);
	for (double& V : Flood) V = F;
	for (double& V : Rise) V = Config.Rise;
	MeanFlood = MaxFlood = Flood.empty() ? 0.0 : F;
	++Version;
}

void FEstateWater::SetStreamFlood(int Stream, double F, double MostRise)
{
	if (Stream < 0 || Stream >= (int)Flood.size()) return;
	F = Clamp(F, 0.0, 1.0);
	const double R = MostRise < 0.0 ? Config.Rise : MostRise;
	if (Flood[Stream] == F && Rise[Stream] == R) return;
	Flood[Stream] = F;
	Rise[Stream] = R;
	double Sum = 0, Mx = 0;
	for (double V : Flood) Sum += V, Mx = std::max(Mx, V);
	MeanFlood = Sum / (double)Flood.size();
	MaxFlood = Mx;
	++Version;
}

bool FEstateWater::Best(double X, double Z, WaterHere& Out, int* StreamOut) const
{
	if (!Ground) return false;
	const double Bk = Config.Bucket;
	const auto It = Squares.find(Key((int)std::floor(X / Bk), (int)std::floor(Z / Bk)));
	double GroundY = 0;
	bool bGround = false;
	auto GroundAt = [&]() {
		if (!bGround) GroundY = Ground->Height(X, Z), bGround = true;
		return GroundY;
	};
	if (It == Squares.end() && (!bHasSea || GroundAt() >= SeaLevel)) return false;

	bool bFound = false;
	double BestY = 0, BestD = 1e30, Cx = 0, Cz = 0;
	int BestStream = -1;
	if (It != Squares.end())
	{
		for (const int Ri : It->second.Reaches)
		{
			const FReach& R = Reaches[Ri];
			const double F = Flood[R.Stream];
			const double Widen = Config.Widen * std::min(1.0, F * 4.0);
			const double Dx = R.Bx - R.Ax, Dz = R.Bz - R.Az;
			const double L2 = std::max(1e-12, Dx * Dx + Dz * Dz);
			const double U = Clamp(((X - R.Ax) * Dx + (Z - R.Az) * Dz) / L2, 0.0, 1.0);
			const double D = Len2(R.Ax + Dx * U - X, R.Az + Dz * U - Z);
			if (D > R.Half + Widen || D >= BestD) continue;
			const double Y = R.Ay + (R.By - R.Ay) * U + F * Rise[R.Stream];
			// (Beyond the channel only where the water stands over the ground.)
			if (D > R.Channel && Y <= GroundAt()) continue;
			BestD = D;
			BestY = Y;
			bFound = true;
			BestStream = R.Stream;
			// Along the stretch, downstream, fastest at the middle line and slack at the edges; quicker in spate.
			const double L = std::sqrt(L2);
			const double T = std::min(1.0, D / (R.Half + Widen));
			const double Mid = Sign(R.Current) * std::min(std::fabs(R.Current) * (1.0 + (Config.Spate - 1.0) * F), Config.MaxSpateCurrent);
			const double V = Mid * (1.0 - T * T);
			Cx = Dx / L * V;
			Cz = Dz / L * V;
		}
		for (const int Li : It->second.Lochs)
		{
			const FWaterLoch& Lo = Lochs[Li];
			const double Y = Lo.Level + MeanFlood * Config.Rise;
			if (Len2(Lo.X - X, Lo.Z - Z) < Lo.R && GroundAt() < Y && (!bFound || Y > BestY))
			{
				BestY = Y;
				bFound = true;
				BestStream = -1;
				Cx = Cz = 0;
			}
		}
	}
	if (bHasSea && GroundAt() < SeaLevel && (!bFound || SeaLevel > BestY))
	{
		BestY = SeaLevel;
		bFound = true;
		BestStream = -1;
		Cx = Cz = 0;
	}
	if (!bFound) return false;
	Out.Surface = BestY;
	Out.Depth = std::max(0.0, BestY - GroundAt());
	Out.CurrentX = Cx;
	Out.CurrentZ = Cz;
	if (StreamOut) *StreamOut = BestStream;
	return true;
}

bool FEstateWater::At(double X, double Z, WaterHere& Out) const { return Best(X, Z, Out, nullptr); }

int FEstateWater::StreamAt(double X, double Z) const
{
	WaterHere W;
	int S = -1;
	return Best(X, Z, W, &S) ? S : -1;
}
} // namespace DeadIronSim
