// HOW DANGEROUS A FORD IS: easy, risky or impassable, for a truck that can wade so deep. Plain C++17,
// header only (Docs/Wet.md).
//
// Two things make a ford dangerous: depth against what she can wade (her air intake, the truck sim's
// data per kind), and the push of the current, which goes as depth x speed (the rule rescue crews use:
// about 0.5 m²/s moves a person, from 1 m²/s a vehicle starts to float and slide). A heavy truck stands
// more push than a light one (`Push`).
//
// Jobs and the radio read the level for a lighter estate truck (`Standard`), as a farm hand would
// judge it from the bank; the truck sim does the real work when someone drives in.
#pragma once

#include <algorithm>
#include <cstdint>

namespace DeadIronSim
{
enum class EFordLevel : uint8_t
{
	Easy = 0,
	Risky = 1,
	Impassable = 2
};

struct FWader
{
	double Depth = 0.6;   // m of water she can wade safely (her intake less a margin)
	double Push = 1.0;    // m²/s of depth x speed she stands before the current takes her
};

namespace FordDanger
{
/** A light estate truck, as the radio talks about the fords. */
inline FWader Standard() { return FWader{0.6, 1.0}; }

inline EFordLevel Level(double Depth, double Speed, const FWader& W = Standard())
{
	const double Push = std::max(0.0, Depth) * std::max(0.0, Speed);
	if (Depth > W.Depth || Push > W.Push) return EFordLevel::Impassable;
	if (Depth > 0.5 * W.Depth || Push > 0.45 * W.Push) return EFordLevel::Risky;
	return EFordLevel::Easy;
}

inline const char* Words(EFordLevel L)
{
	switch (L)
	{
	case EFordLevel::Easy: return "easy";
	case EFordLevel::Risky: return "risky";
	default: return "impassable";
	}
}
} // namespace FordDanger
} // namespace DeadIronSim
