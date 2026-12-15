// Mud that sticks where it strikes, and its streak (MudStuck.h).
#include "Mud/MudStuck.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
FMudStreak MudStreak(const V3& VelRel, const V3& Normal, double SizeCm, EMudBit Kind)
{
	using namespace MudStreakConfig;
	FMudStreak S;
	const V3 N = Normal.Normalized();
	const double Vn = VelRel.Dot(N); // (into the face: negative)
	const V3 Vt = VelRel - N * Vn;
	const double VtMs = Vt.Length() / 100.0;
	// The blob: wet mud flattens as it strikes, wider the harder it hits the face (niagara_mud.hlsl's splat).
	const double Spread = 1.0 + std::min(0.6, std::fabs(Vn) / 2500.0);
	const double Size = std::max(0.05, SizeCm);
	double Blot = Kind == EMudBit::Spray ? std::max(0.8, Size * 1.3) : Size * (Kind == EMudBit::Clod ? 1.6 : 1.8) * Spread;
	if (VtMs < FromMs)
	{
		S.BlotCm = Blot;
		return S;
	}
	// The slide: what it has along the face carries it on until the face's drag stops it.
	const double Share = Kind == EMudBit::Clod ? ClodShare : (Kind == EMudBit::Glob ? GlobShare : SprayShare);
	const double Length = std::min(MostCm, Slide * (VtMs * VtMs - FromMs * FromMs) * Share);
	S.Along = Vt.Normalized();
	S.LengthCm = Length;
	// Its mud is spread along the streak: the blob where it stops is smaller the longer the streak.
	const double T = std::min(1.0, Length / (4.0 * Blot));
	S.BlotCm = Blot * (1.0 - 0.3 * T);
	S.TailCm = std::max(0.3, S.BlotCm * 0.3);
	return S;
}

FMudStuck::FMudStuck(const FMudStuckConfig& InConfig) : Cfg(InConfig) {}

int FMudStuck::Add(const FMudStrike& S)
{
	const FMudStreak St = MudStreak(S.VelRel, S.Normal, S.SizeCm, S.Kind);
	const V3 N = S.Normal.Normalized();
	const V3 Head = S.At + St.Along * St.LengthCm;
	const double Mass = S.Kind == EMudBit::Clod ? 0.55 : (S.Kind == EMudBit::Glob ? 0.38 : 0.18);
	// A fan from a wheel: its drop not laid over another of that wheel's (its lines stay apart, as the reference's;
	// their starts all crowd at the tyre's edge, as lines radiating from it do).
	if (S.bFan)
		for (const FMudSplat& K : Kept)
			if (K.bFan && K.Truck == S.Truck && K.Wheel == S.Wheel &&
				(K.Head() - Head).LengthSq() < Cfg.FanGapCm * Cfg.FanGapCm)
			{
				++CrowdedCount;
				return 0;
			}
	// Close to one already there, on the same thing and the same face: that one thickens, and spreads a little.
	for (int I = S.bFan ? -1 : int(Kept.size()) - 1; I >= 0; --I)
	{
		FMudSplat& K = Kept[size_t(I)];
		if (K.bFan) continue;
		if (K.Surface != S.Surface || K.Normal.Dot(N) < 0.8) continue;
		const double Reach = (S.Truck ? Cfg.TruckMergeCm : Cfg.MergeCm) + 0.5 * K.BlotCm;
		if ((K.Head() - Head).LengthSq() > Reach * Reach) continue;
		K.Thick = std::min(1.0, K.Thick + Mass * 0.5 * (1.0 - K.Thick));
		K.Wet = std::max(K.Wet, S.Wet);
		K.BlotCm = std::min(K.BlotCm * 1.04 + 0.1, 3.0 * St.BlotCm + 6.0);
		if (St.LengthCm > K.LengthCm)
		{
			// (A longer streak through the same blob: it reads as that streak, with the blob kept where it is.)
			K.At = Head - St.Along * St.LengthCm;
			K.Along = St.Along;
			K.LengthCm = St.LengthCm;
			K.TailCm = std::max(K.TailCm, St.TailCm);
		}
		K.Age = 0;
		K.bDirty = true;
		++MergedCount;
		return K.Id;
	}
	FMudSplat P;
	P.Id = NextId++;
	P.At = S.At;
	P.Normal = N;
	if (St.LengthCm > 0)
		P.Along = St.Along;
	else
	{
		// (A blot: any way in the face.)
		const V3 Ref = std::fabs(N.z) < 0.9 ? V3(0, 0, 1) : V3(1, 0, 0);
		P.Along = Ref.Cross(N).Normalized();
	}
	P.LengthCm = St.LengthCm;
	P.BlotCm = S.BlotCm > 0 ? S.BlotCm : St.BlotCm;
	P.TailCm = S.BlotCm > 0 ? std::max(0.3, S.BlotCm * 0.3) : St.TailCm;
	P.Thick = S.bFan ? 0.9 : std::min(1.0, Mass * 1.4); // (a fan: a wheel's line of mud, solid, not a thin film)
	P.Wet = std::clamp(S.Wet, 0.0, 1.0);
	SeedState = SeedState * 1664525u + 1013904223u;
	P.Seed = double(SeedState >> 8) / double(1u << 24);
	P.Surface = S.Surface;
	P.Truck = S.Truck;
	P.HeightM = S.HeightM;
	P.DepthCm = S.DepthCm;
	P.bFan = S.bFan;
	P.Wheel = S.Wheel;
	P.bBlobFirst = S.bBlobFirst;
	P.bOpen = S.bOpen;
	Kept.push_back(P);
	++AddedCount;
	// Past the most on her: her smallest, thinnest splat goes (not the oldest: her mud builds up, it doesn't
	// slide off at the back). Past the most off the trucks, or in all: the oldest of those go first.
	auto Drop = [this](size_t I) {
		Removed.push_back(Kept[I].Id);
		Kept.erase(Kept.begin() + std::ptrdiff_t(I));
	};
	if (P.Truck && P.bFan)
	{
		// (Her fans: that wheel's oldest go first past its own share.)
		int Fans = 0;
		for (const FMudSplat& K : Kept) Fans += (K.Truck == P.Truck && K.bFan && K.Wheel == P.Wheel) ? 1 : 0;
		for (size_t I = 0; Fans > Cfg.MostFansAWheel && I + 1 < Kept.size();)
			if (Kept[I].Truck == P.Truck && Kept[I].bFan && Kept[I].Wheel == P.Wheel)
			{
				Drop(I);
				--Fans;
			}
			else
				++I;
	}
	else if (P.Truck)
	{
		int On = 0;
		size_t Least = Kept.size();
		double LeastMud = 1e30;
		for (size_t I = 0; I + 1 < Kept.size(); ++I)
			if (Kept[I].Truck == P.Truck && !Kept[I].bFan)
			{
				++On;
				const double Mud = Kept[I].Thick * (Kept[I].BlotCm * Kept[I].BlotCm + Kept[I].BlotCm * Kept[I].LengthCm);
				if (Mud < LeastMud) LeastMud = Mud, Least = I;
			}
		if (On + 1 > Cfg.MostOnATruck && Least < Kept.size()) Drop(Least);
	}
	else
	{
		int Off = 0;
		for (const FMudSplat& K : Kept) Off += K.Truck ? 0 : 1;
		for (size_t I = 0; Off > Cfg.MostOffTrucks && I < Kept.size();)
			if (!Kept[I].Truck)
			{
				Drop(I);
				--Off;
			}
			else
				++I;
	}
	while (int(Kept.size()) > Cfg.Most) Drop(0);
	return P.Id;
}

void FMudStuck::Step(double Dt, double Rain, double Drying)
{
	if (Dt <= 0) return;
	Rain = std::clamp(Rain, 0.0, 1.0);
	Drying = std::clamp(Drying, 0.0, 2.0);
	for (size_t I = 0; I < Kept.size();)
	{
		FMudSplat& K = Kept[I];
		K.Age += Dt;
		if (K.bOpen && Rain > 0.02)
		{
			// Rain on it: wet again at once, and washed off over minutes (run off down the face).
			K.Wet = std::min(1.0, K.Wet + Rain * Dt / 20.0);
			K.Thick -= Rain * Dt / Cfg.RainWashSeconds;
		}
		else
			K.Wet = std::max(0.0, K.Wet - Drying * Dt / Cfg.DrySeconds);
		if (std::fabs(K.Thick - K.SentThick) > Cfg.Resend || std::fabs(K.Wet - K.SentWet) > Cfg.Resend) K.bDirty = true;
		if (K.Thick < Cfg.GoneThick)
		{
			Removed.push_back(K.Id);
			Kept.erase(Kept.begin() + std::ptrdiff_t(I));
			continue;
		}
		++I;
	}
}

void FMudStuck::WashTruck(uint64_t Truck, double LoM, double HiM, double Keep)
{
	Keep = std::clamp(Keep, 0.0, 1.0);
	for (size_t I = 0; I < Kept.size();)
	{
		FMudSplat& K = Kept[I];
		if (Truck != 0 && K.Truck == Truck && K.HeightM >= LoM && K.HeightM < HiM)
		{
			K.Thick *= Keep;
			K.Wet = 1.0;
			K.bDirty = true;
			if (K.Thick < Cfg.GoneThick)
			{
				Removed.push_back(K.Id);
				Kept.erase(Kept.begin() + std::ptrdiff_t(I));
				continue;
			}
		}
		++I;
	}
}

void FMudStuck::WashSplat(int Id, double Keep)
{
	for (size_t I = 0; I < Kept.size(); ++I)
		if (Kept[I].Id == Id)
		{
			FMudSplat& K = Kept[I];
			K.Thick *= std::clamp(Keep, 0.0, 1.0);
			K.Wet = 1.0;
			K.bDirty = true;
			if (K.Thick < Cfg.GoneThick)
			{
				Removed.push_back(K.Id);
				Kept.erase(Kept.begin() + std::ptrdiff_t(I));
			}
			return;
		}
}

void FMudStuck::ClearSurface(uint64_t Surface)
{
	for (size_t I = 0; I < Kept.size();)
	{
		if (Kept[I].Surface == Surface)
		{
			Removed.push_back(Kept[I].Id);
			Kept.erase(Kept.begin() + std::ptrdiff_t(I));
		}
		else
			++I;
	}
}

void FMudStuck::Clear()
{
	for (const FMudSplat& K : Kept) Removed.push_back(K.Id);
	Kept.clear();
}

std::vector<int> FMudStuck::TakeDirty()
{
	std::vector<int> Out;
	for (FMudSplat& K : Kept)
		if (K.bDirty)
		{
			K.bDirty = false;
			K.SentThick = K.Thick;
			K.SentWet = K.Wet;
			Out.push_back(K.Id);
		}
	return Out;
}

std::vector<int> FMudStuck::TakeRemoved()
{
	std::vector<int> Out;
	Out.swap(Removed);
	return Out;
}

const FMudSplat* FMudStuck::Find(int Id) const
{
	for (const FMudSplat& K : Kept)
		if (K.Id == Id) return &K;
	return nullptr;
}
} // namespace DeadIronSim
