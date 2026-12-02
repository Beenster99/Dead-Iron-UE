#include "Jet/Pile.h"

#include <algorithm>
#include <cmath>

namespace DeadIronJet
{
namespace
{
// A low mound over its square: about 0.4 of its footprint's box.
constexpr double Fill = 0.4;
constexpr double Foot = Pile::Cell * Pile::Cell * Fill;
} // namespace

double Heap::Height() const { return std::fmin(Pile::MaxHeight, Amount / Foot); }

// Its disc reaches well past its square, thinning to its rim, so neighbours blend and no grid shows.
double Heap::Radius() const { return Pile::Cell * (0.9 + 0.3 * std::fmin(1.0, Height() / Pile::MaxHeight)); }

double Heap::Cover() const { return Pile::MostCover * (1.0 - std::exp(-Amount / Pile::DenseAt)); }

double Pile::Rand()
{
	Rng ^= Rng << 13;
	Rng ^= Rng >> 17;
	Rng ^= Rng << 5;
	return (Rng & 0xFFFFFF) / double(0x1000000);
}

void Pile::Drop(EPile Kind, const V3& At, double FloorZ, int Hits, double R, double G, double B, double Rust)
{
	if (Hits <= 0) return;
	const bool bGrit = Kind == EPile::Grit;
	const double Each = bGrit ? GritPerHit : SprayPerHit;
	// (Grit carries what it took off: rust darkens and reddens it.)
	if (bGrit)
	{
		const double K = DeadIronSim::Clamp(Rust, 0.0, 1.0) * 0.6;
		R = R + (0.30 - R) * K;
		G = G + (0.13 - G) * K;
		B = B + (0.06 - B) * K;
	}
	// A few landings a frame, each with its share, scattered round under the hit (grit in a tight heap
	// under it, overspray wider); more the further it fell.
	const double Fall = std::fmax(0.0, At.z - FloorZ);
	const double Spread = (bGrit ? 6.0 : 18.0) + Fall * (bGrit ? 0.12 : 0.25);
	const int Lands = std::min(Hits, 6);
	const double Share = Each * Hits / Lands;
	for (int I = 0; I < Lands; ++I)
	{
		// (Heaped toward the middle: the mean of two.)
		const double Ox = (Rand() + Rand() - 1.0) * Spread;
		const double Oy = (Rand() + Rand() - 1.0) * Spread;
		const int X = int(std::floor((At.x + Ox) / Cell));
		const int Y = int(std::floor((At.y + Oy) / Cell));
		// (On the ground at the middle of its square, where it is drawn, if that is known.)
		double Z = FloorZ;
		double Here = 0;
		if (GroundAt && GroundAt((X + 0.5) * Cell, (Y + 0.5) * Cell, Here)) Z = Here;
		AddTo(X, Y, Z, Share, R, G, B, 0);
	}
	// Too many: the oldest, smallest go first.
	if (int(All.size()) > MaxHeaps)
	{
		std::sort(All.begin(), All.end(), [](const Heap& L, const Heap& M) { return L.Amount / (1.0 + L.Idle) > M.Amount / (1.0 + M.Idle); });
		All.resize(MaxHeaps);
		Reindex();
	}
}

void Pile::AddTo(int X, int Y, double Z, double Amount, double R, double G, double B, int Depth)
{
	const int64_t K = Key(X, Y);
	auto It = Index.find(K);
	if (It == Index.end())
	{
		Heap H;
		H.At = V3((X + 0.5) * Cell, (Y + 0.5) * Cell, Z);
		H.R = R;
		H.G = G;
		H.B = B;
		All.push_back(H);
		It = Index.emplace(K, int(All.size()) - 1).first;
	}
	Heap& H = All[It->second];
	// (Colours mix by how much of each.)
	const double Sum = H.Amount + Amount;
	if (Sum > 0)
	{
		H.R = (H.R * H.Amount + R * Amount) / Sum;
		H.G = (H.G * H.Amount + G * Amount) / Sum;
		H.B = (H.B * H.Amount + B * Amount) / Sum;
	}
	H.Idle = 0;
	H.At.z = std::fmax(H.At.z, Z);
	bChanged = true;
	const double Most = MaxHeight * Foot;
	if (Sum <= Most || Depth >= 4)
	{
		H.Amount = Sum;
		return;
	}
	// Full: what's over spills down its side into a neighbour.
	H.Amount = Most;
	const double Over = Sum - Most;
	static const int Dx[4] = {1, -1, 0, 0}, Dy[4] = {0, 0, 1, -1};
	const int D = int(Rand() * 4.0) & 3;
	const int Nx = X + Dx[D], Ny = Y + Dy[D];
	double Nz = Z;
	if (GroundAt && !GroundAt((Nx + 0.5) * Cell, (Ny + 0.5) * Cell, Nz)) Nz = Z;
	AddTo(Nx, Ny, Nz, Over, R, G, B, Depth + 1);
}

void Pile::Step(double Dt)
{
	if (All.empty() || Dt <= 0) return;
	bool bGone = false;
	for (Heap& H : All)
	{
		H.Idle += Dt;
		if (H.Idle <= SettleAfter) continue;
		// Going: a share of it each second, so it is all gone GoneIn after it starts.
		const double Left = std::fmax(0.0, SettleAfter + GoneIn - H.Idle);
		const double Was = H.Amount;
		H.Amount = Left <= 0 ? 0.0 : H.Amount * std::fmax(0.0, 1.0 - Dt / (Left + Dt));
		if (H.Amount < 1e-3) H.Amount = 0;
		if (H.Amount != Was) bChanged = true;
		bGone = bGone || H.Amount <= 0;
	}
	if (bGone)
	{
		All.erase(std::remove_if(All.begin(), All.end(), [](const Heap& H) { return H.Amount <= 0; }), All.end());
		Reindex();
	}
}

double Pile::Total() const
{
	double T = 0;
	for (const Heap& H : All) T += H.Amount;
	return T;
}

void Pile::Clear()
{
	bChanged = bChanged || !All.empty();
	All.clear();
	Index.clear();
}

void Pile::Reindex()
{
	Index.clear();
	for (int I = 0; I < int(All.size()); ++I)
	{
		const Heap& H = All[I];
		Index[Key(int(std::floor(H.At.x / Cell)), int(std::floor(H.At.y / Cell)))] = I;
	}
}
} // namespace DeadIronJet
