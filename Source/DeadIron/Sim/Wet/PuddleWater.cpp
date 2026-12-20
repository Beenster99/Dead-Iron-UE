#include "Wet/PuddleWater.h"

#include <algorithm>
#include <cmath>

#include "Wet/Puddle.h"

namespace DeadIronSim
{
namespace
{
constexpr int N = DigTileSide;
inline int64_t KeyOf(int Ti, int Tj) { return FDigMap::KeyOf(Ti, Tj); }
inline int FloorDiv(int A, int B) { return A >= 0 ? A / B : -((-A + B - 1) / B); }
} // namespace

FPuddleWater::FTile* FPuddleWater::Find(int Ti, int Tj) const
{
	const auto It = Tiles.find(KeyOf(Ti, Tj));
	return It == Tiles.end() ? nullptr : It->second.get();
}

void FPuddleWater::Read(FTile& T, const FDigMap& Map, const IGroundSurvey& Survey, bool bSeed, double Fill)
{
	const double Cell = Map.Config().Cell;
	CellM = Cell;
	// The change over the tile and a ring of Puddle::Reach points round it (for a new tile's hollows).
	constexpr int R = Puddle::Reach;
	constexpr int Wp = N + 2 * R;
	std::vector<float> Change(static_cast<size_t>(Wp) * Wp);
	Map.SampleChange(T.Ti * N - R, T.Tj * N - R, Wp, Wp, Change.data());
	auto C = [&](int I, int J) { return Change[static_cast<size_t>(J + R) * Wp + (I + R)]; };
	// Softness is the same over a few points: asked every 4th point each way, held for its block.
	float Drain4[(N / 4) * (N / 4)], Hold4[(N / 4) * (N / 4)];
	for (int Bj = 0; Bj < N / 4; ++Bj)
		for (int Bi = 0; Bi < N / 4; ++Bi)
		{
			const double X = (T.Ti * N + Bi * 4 + 2) * Cell, Z = (T.Tj * N + Bj * 4 + 2) * Cell;
			const double Hold = Puddle::Holding(Survey.Softness(X, Z));
			Hold4[Bj * (N / 4) + Bi] = static_cast<float>(Hold);
			// Holding 0.2 (firm) soaks at DrainMmH; 1 (bog) not at all.
			Drain4[Bj * (N / 4) + Bi] = static_cast<float>(Cfg.DrainMmH * (1.0 - Hold) / 0.8 / 3.6e6);
		}
	T.Wet = 0;
	for (int J = 0; J < N; ++J)
		for (int I = 0; I < N; ++I)
		{
			const int K = J * N + I;
			const double X = (T.Ti * N + I + 0.5) * Cell, Z = (T.Tj * N + J + 0.5) * Cell;
			const float Ch = C(I, J);
			T.H[K] = static_cast<float>(Survey.Height(X, Z) + Ch);
			const bool bTouched = std::fabs(Ch) >= Cfg.Touched;
			T.Drain[K] = bTouched ? Drain4[(J / 4) * (N / 4) + (I / 4)] : -1.f;
			if (!bTouched)
				T.W[K] = 0.f;
			else if (bSeed)
			{
				// Puddle.h's water for this weather: the deepest press within Reach, a share of it full.
				float Hollow = 0.f;
				for (int b = -R; b <= R; ++b)
					for (int a = -R; a <= R; ++a) Hollow = std::max(Hollow, -C(I + a, J + b));
				T.W[K] = static_cast<float>(Puddle::Depth(Ch, Hollow, Hold4[(J / 4) * (N / 4) + (I / 4)], Fill));
			}
			if (bSeed) T.Shown[K] = 0.f;
			if (T.W[K] > 0.f) ++T.Wet;
		}
	T.bChanged = true;
}

void FPuddleWater::Soak(const IGroundSurvey& Survey)
{
	for (auto& KV : Tiles)
	{
		FTile& T = *KV.second;
		for (int Bj = 0; Bj < N / 4; ++Bj)
			for (int Bi = 0; Bi < N / 4; ++Bi)
			{
				const double X = (T.Ti * N + Bi * 4 + 2) * CellM, Z = (T.Tj * N + Bj * 4 + 2) * CellM;
				const float Drain = static_cast<float>(Cfg.DrainMmH * (1.0 - Puddle::Holding(Survey.Softness(X, Z))) / 0.8 / 3.6e6);
				for (int J = Bj * 4; J < Bj * 4 + 4; ++J)
					for (int I = Bi * 4; I < Bi * 4 + 4; ++I)
						if (T.Drain[J * N + I] >= 0.f) T.Drain[J * N + I] = Drain;
			}
	}
}

void FPuddleWater::Link()
{
	for (auto& KV : Tiles)
	{
		FTile& T = *KV.second;
		T.Next[0] = Find(T.Ti - 1, T.Tj);
		T.Next[1] = Find(T.Ti + 1, T.Tj);
		T.Next[2] = Find(T.Ti, T.Tj - 1);
		T.Next[3] = Find(T.Ti, T.Tj + 1);
	}
}

void FPuddleWater::Follow(double X, double Z, const FDigMap& Map, const IGroundSurvey& Survey, double Fill)
{
	const double Span = N * Map.Config().Cell;
	const bool bWiped = Map.WipeRevision() != LastWipe;
	if (bWiped)
	{
		Tiles.clear();
		LastWipe = Map.WipeRevision();
	}
	const bool bMoved = std::fabs(X - LastX) > Span * 0.5 || std::fabs(Z - LastZ) > Span * 0.5;
	const bool bWorn = Map.WornWet() != LastWorn;
	bool bLinks = false;
	if (bMoved || bWiped || bWorn)
	{
		LastX = X;
		LastZ = Z;
		// Which tiles: within Radius, with ruts or a worn way in them.
		const int Ti0 = static_cast<int>(std::floor((X - Cfg.Radius) / Span)), Ti1 = static_cast<int>(std::floor((X + Cfg.Radius) / Span));
		const int Tj0 = static_cast<int>(std::floor((Z - Cfg.Radius) / Span)), Tj1 = static_cast<int>(std::floor((Z + Cfg.Radius) / Span));
		std::unordered_map<int64_t, std::unique_ptr<FTile>> Kept;
		for (int Tj = Tj0; Tj <= Tj1; ++Tj)
			for (int Ti = Ti0; Ti <= Ti1; ++Ti)
			{
				const double Cx = (Ti + 0.5) * Span - X, Cz = (Tj + 0.5) * Span - Z;
				if (Cx * Cx + Cz * Cz > (Cfg.Radius + Span) * (Cfg.Radius + Span)) continue;
				const double Inset = Map.Config().Cell * 0.5;
				if (!Map.AnyIn(Ti * Span + Inset, Tj * Span + Inset, (Ti + 1) * Span - Inset, (Tj + 1) * Span - Inset)) continue;
				const int64_t Key = KeyOf(Ti, Tj);
				auto It = Tiles.find(Key);
				if (It != Tiles.end())
				{
					if (bWorn) Read(*It->second, Map, Survey, false, Fill);
					Kept.emplace(Key, std::move(It->second));
				}
				else
				{
					auto T = std::make_unique<FTile>();
					T->Ti = Ti;
					T->Tj = Tj;
					std::fill(std::begin(T->W), std::end(T->W), 0.f);
					Read(*T, Map, Survey, true, Fill);
					Kept.emplace(Key, std::move(T));
				}
			}
		Tiles.swap(Kept);
		LastWorn = Map.WornWet();
		bLinks = true;
	}
	// Ground dug since: read again, water kept (gone where the ground is turf again).
	if (Map.Revision() != LastRev)
	{
		Map.ForEachChangedTile(LastRev, [&](int Ti, int Tj, double, double, double, double) {
			if (FTile* T = Find(Ti, Tj))
				Read(*T, Map, Survey, false, Fill);
			else
			{
				// A tile newly dug within range.
				const double Cx = (Ti + 0.5) * Span - LastX, Cz = (Tj + 0.5) * Span - LastZ;
				if (Cx * Cx + Cz * Cz > (Cfg.Radius + Span) * (Cfg.Radius + Span)) return;
				auto Tn = std::make_unique<FTile>();
				Tn->Ti = Ti;
				Tn->Tj = Tj;
				std::fill(std::begin(Tn->W), std::end(Tn->W), 0.f);
				Read(*Tn, Map, Survey, true, Fill);
				Tiles.emplace(KeyOf(Ti, Tj), std::move(Tn));
				bLinks = true;
			}
		});
		LastRev = Map.Revision();
	}
	if (bLinks) Link();
}

void FPuddleWater::Step(double Dt, double Rain, int Passes, double Soaked)
{
	// Rain in (with what runs in beside), soaking away and drying out: a share before each pass, so the water
	// moves on as it comes (all of it at once before the passes heaped up where it has to flow away).
	Passes = std::max(1, Passes);
	const double Sub = Dt / Passes;
	const double Catch = 1.0 + (Cfg.Runoff - 1.0) * std::clamp(Soaked, 0.0, 1.0);
	const float In = static_cast<float>(std::max(0.0, Rain) * Cfg.RainMmH * Catch / 3.6e6 * Sub);
	const float InvHead = static_cast<float>(1.0 / std::max(1e-3, Cfg.Head));
	const float Dry = static_cast<float>(Cfg.DryMmH / 3.6e6 * Sub);
	const float Share = static_cast<float>(Cfg.Share);
	for (int P = 0; P < Passes; ++P)
	{
		for (auto& KV : Tiles)
		{
			FTile& T = *KV.second;
			if (In <= 0.f && T.Wet == 0) continue;
			int Wet = 0;
			for (int K = 0; K < DigTilePoints; ++K)
			{
				if (T.Drain[K] < 0.f) continue;
				float W = T.W[K] + In;
				// (Deeper water soaks away faster: humps along a rut part the water again once the rain eases.)
				if (W > 0.f) W -= T.Drain[K] * static_cast<float>(Sub) * (1.f + W * InvHead) + Dry;
				T.W[K] = W > 0.f ? W : 0.f;
				Wet += T.W[K] > 0.f;
			}
			T.Wet = Wet;
		}
			// Flow: each wet point gives `Share` of each drop in the surface to its lower neighbours (no more than it
		// has); turf takes what reaches it. All points move at once (from the same start), so the order of tiles and
		// points makes no difference.
		for (auto& KV : Tiles) std::fill(std::begin(KV.second->Delta), std::end(KV.second->Delta), 0.f);
		for (auto& KV : Tiles)
		{
			FTile& T = *KV.second;
			if (T.Wet == 0) continue;
			for (int J = 0; J < N; ++J)
				for (int I = 0; I < N; ++I)
				{
					const int K = J * N + I;
					const float W = T.W[K];
					if (W <= 0.f) continue;
					const float S = T.H[K] + W;
					FTile* Tn[4];
					int Kn[4];
					float Give[4];
					float Sum = 0.f;
					for (int D = 0; D < 4; ++D)
					{
						int Ni = I + (D == 0 ? -1 : D == 1 ? 1 : 0), Nj = J + (D == 2 ? -1 : D == 3 ? 1 : 0);
						FTile* Q = &T;
						if (Ni < 0 || Ni >= N || Nj < 0 || Nj >= N)
						{
							Q = T.Next[D];
							Ni = (Ni + N) % N;
							Nj = (Nj + N) % N;
						}
						Tn[D] = Q;
						Give[D] = 0.f;
						Kn[D] = Nj * N + Ni;
						// (Past the tiles worked: untouched ground at this one's height, or beyond Radius. It runs off.)
						const float Sn = !Q ? T.H[K] : Q->H[Kn[D]] + (Q->Drain[Kn[D]] < 0.f ? 0.f : Q->W[Kn[D]]);
						if (Sn < S)
						{
							Give[D] = Share * (S - Sn);
							Sum += Give[D];
						}
					}
					if (Sum <= 0.f) continue;
					const float Scale = Sum > W ? W / Sum : 1.f;
					T.Delta[K] -= Sum * Scale;
					for (int D = 0; D < 4; ++D)
						if (Give[D] > 0.f && Tn[D] && Tn[D]->Drain[Kn[D]] >= 0.f) Tn[D]->Delta[Kn[D]] += Give[D] * Scale;
				}
		}
		for (auto& KV : Tiles)
		{
			FTile& T = *KV.second;
			int Wet = 0;
			for (int K = 0; K < DigTilePoints; ++K)
			{
				const float W = T.W[K] + T.Delta[K];
				T.W[K] = W > 1e-6f ? W : 0.f;
				Wet += T.W[K] > 0.f;
			}
			T.Wet = Wet;
		}
	}
	const float Shown = static_cast<float>(Cfg.Shown);
	for (auto& KV : Tiles)
	{
		FTile& T = *KV.second;
		if (T.bChanged) continue;
		for (int K = 0; K < DigTilePoints; ++K)
			if (std::fabs(T.W[K] - T.Shown[K]) >= Shown)
			{
				T.bChanged = true;
				break;
			}
	}
}

bool FPuddleWater::Has(int I, int J) const
{
	return Find(FloorDiv(I, N), FloorDiv(J, N)) != nullptr;
}

double FPuddleWater::DepthAt(int I, int J) const
{
	const int Ti = FloorDiv(I, N), Tj = FloorDiv(J, N);
	const FTile* T = Find(Ti, Tj);
	return T ? T->W[(J - Tj * N) * N + (I - Ti * N)] : 0.0;
}

double FPuddleWater::DepthAtXZ(double X, double Z) const
{
	const double Fx = X / CellM - 0.5, Fz = Z / CellM - 0.5;
	const int I = static_cast<int>(std::floor(Fx)), J = static_cast<int>(std::floor(Fz));
	const double U = Fx - I, V = Fz - J;
	return (DepthAt(I, J) * (1 - U) + DepthAt(I + 1, J) * U) * (1 - V) + (DepthAt(I, J + 1) * (1 - U) + DepthAt(I + 1, J + 1) * U) * V;
}

double FPuddleWater::ShownAt(int I, int J) const
{
	const int Ti = FloorDiv(I, N), Tj = FloorDiv(J, N);
	const FTile* T = Find(Ti, Tj);
	return T ? T->Shown[(J - Tj * N) * N + (I - Ti * N)] : 0.0;
}

double FPuddleWater::ShownAtXZ(double X, double Z) const
{
	const double Fx = X / CellM - 0.5, Fz = Z / CellM - 0.5;
	const int I = static_cast<int>(std::floor(Fx)), J = static_cast<int>(std::floor(Fz));
	const double U = Fx - I, V = Fz - J;
	return (ShownAt(I, J) * (1 - U) + ShownAt(I + 1, J) * U) * (1 - V) + (ShownAt(I, J + 1) * (1 - U) + ShownAt(I + 1, J + 1) * U) * V;
}

void FPuddleWater::TakeChanged(std::vector<std::pair<int, int>>& Out)
{
	for (auto& KV : Tiles)
	{
		FTile& T = *KV.second;
		if (!T.bChanged) continue;
		T.bChanged = false;
		std::copy(std::begin(T.W), std::end(T.W), std::begin(T.Shown));
		Out.emplace_back(T.Ti, T.Tj);
	}
}

double FPuddleWater::Volume() const
{
	double V = 0;
	for (const auto& KV : Tiles)
		for (int K = 0; K < DigTilePoints; ++K) V += KV.second->W[K];
	return V * CellM * CellM;
}

void FPuddleWater::Clear()
{
	Tiles.clear();
	LastX = LastZ = 1e30;
	LastRev = LastWipe = 0;
	LastWorn = -1;
}
} // namespace DeadIronSim
