// Mud that gathers as lumps, in the arches and packed in the treads (MudClumps.h).
#include "Mud/MudClumps.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
FMudClumps::FMudClumps(const FMudClumpsConfig& InConfig) : Cfg(InConfig) {}

int FMudClumps::Add(uint64_t Truck, int Wheel, const V3& At, const V3& Normal, double SizeCm, double HeightM)
{
	const double Hit = std::max(0.2, SizeCm);
	// Close to one already there in the same arch: its mud added to that lump (by volume: a lump grows slowly as it
	// gets big), which shifts a little toward it.
	int Best = -1;
	double BestD = 1e30;
	for (size_t I = 0; I < Kept.size(); ++I)
	{
		const FMudClump& K = Kept[I];
		if (K.Truck != Truck || K.Wheel != Wheel) continue;
		const double Reach = 0.5 * K.SizeCm + Cfg.JoinCm;
		const double D = (K.At - At).LengthSq();
		if (D < Reach * Reach && D < BestD) BestD = D, Best = int(I);
	}
	if (Best >= 0)
	{
		FMudClump& K = Kept[size_t(Best)];
		const double Was = K.SizeCm;
		const double Vol = Was * Was * Was + Cfg.Stick * Cfg.Carried * Hit * Hit * Hit;
		K.SizeCm = std::min(Cfg.MostCm, std::cbrt(Vol));
		const double Pull = std::clamp(Hit / std::max(1.0, K.SizeCm) * 0.3, 0.0, 0.3);
		K.At = K.At + (At - K.At) * Pull;
		K.bDirty = true;
		++GrownCount;
		return K.Id;
	}
	FMudClump C;
	C.Id = NextId++;
	C.Truck = Truck;
	C.Wheel = Wheel;
	C.At = At;
	C.Normal = Normal.Normalized();
	C.SizeCm = std::clamp(Hit * std::cbrt(Cfg.Stick * Cfg.Carried), Cfg.LeastCm, Cfg.MostCm);
	C.HeightM = HeightM;
	SeedState = SeedState * 1664525u + 1013904223u;
	C.Seed = double(SeedState >> 8) / double(1u << 24);
	Kept.push_back(C);
	++AddedCount;
	// Past the most in this arch: its smallest goes (what's built up stays).
	int In = 0;
	size_t Least = Kept.size();
	double LeastCm = 1e30;
	for (size_t I = 0; I + 1 < Kept.size(); ++I)
		if (Kept[I].Truck == Truck && Kept[I].Wheel == Wheel)
		{
			++In;
			if (Kept[I].SizeCm < LeastCm) LeastCm = Kept[I].SizeCm, Least = I;
		}
	if (In + 1 > Cfg.MostAWheel && Least < Kept.size()) DropAt(Least);
	return C.Id;
}

void FMudClumps::Shrink(FMudClump& K, double Keep)
{
	K.SizeCm *= std::cbrt(std::clamp(Keep, 0.0, 1.0));
	K.bDirty = true;
}

void FMudClumps::DropAt(size_t I)
{
	Removed.push_back(Kept[I].Id);
	Kept.erase(Kept.begin() + std::ptrdiff_t(I));
}

void FMudClumps::WashTruck(uint64_t Truck, double LoM, double HiM, double Keep)
{
	for (size_t I = 0; I < Kept.size();)
	{
		FMudClump& K = Kept[I];
		if (K.Truck == Truck && K.HeightM >= LoM && K.HeightM < HiM)
		{
			Shrink(K, Keep);
			if (K.SizeCm < Cfg.GoneCm)
			{
				DropAt(I);
				continue;
			}
		}
		++I;
	}
}

void FMudClumps::WashNear(uint64_t Truck, const V3& At, double RadiusCm, double Keep)
{
	for (size_t I = 0; I < Kept.size();)
	{
		FMudClump& K = Kept[I];
		const double R = RadiusCm + 0.5 * K.SizeCm;
		if (K.Truck == Truck && (K.At - At).LengthSq() < R * R)
		{
			Shrink(K, Keep);
			if (K.SizeCm < Cfg.GoneCm)
			{
				DropAt(I);
				continue;
			}
		}
		++I;
	}
}

void FMudClumps::Forget(uint64_t Truck)
{
	for (size_t I = 0; I < Kept.size();)
		if (Kept[I].Truck == Truck)
			DropAt(I);
		else
			++I;
}

std::vector<int> FMudClumps::TakeDirty()
{
	std::vector<int> Out;
	for (FMudClump& K : Kept)
		if (K.bDirty)
		{
			K.bDirty = false;
			Out.push_back(K.Id);
		}
	return Out;
}

std::vector<int> FMudClumps::TakeRemoved()
{
	std::vector<int> Out;
	Out.swap(Removed);
	return Out;
}

const FMudClump* FMudClumps::Find(int Id) const
{
	for (const FMudClump& K : Kept)
		if (K.Id == Id) return &K;
	return nullptr;
}

double MudTreadPack(int I, double Packed)
{
	// (Its own threshold, from a hash of its slot: 0.18 to 0.85, so a tread fills patchily from about a fifth full
	// and is nearly all lumps when full; a few slots never fill, the lugs' tops scraped clean.)
	uint32_t H = uint32_t(I) * 2654435761u;
	H ^= H >> 15;
	H *= 2246822519u;
	H ^= H >> 13;
	const double U = double(H & 0xFFFFFF) / double(0x1000000);
	if (U > 0.93) return 0.0;
	const double Thr = 0.18 + 0.67 * U;
	if (Packed <= Thr) return 0.0;
	// (Grows in as the grooves fill past it: from half its size to full, over the next fifth.)
	return 0.5 + 0.5 * std::clamp((Packed - Thr) / 0.2, 0.0, 1.0);
}
} // namespace DeadIronSim
