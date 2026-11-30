// A steel plate stuck over a rust hole in a part, and how far round its edges it has been welded
// (Docs/Weld.md; Sim/Weld/Plate.h has the rules). Kept with the part's finish (Sim/Workshop/Finish.h),
// in the part's own frame (its .glb's: glTF axes, metres, about its pivot), so it goes wherever the
// part goes: on her, or lifted off and carried about.
//
// Header only: Sim/Workshop/Finish.cpp asks it whether primer may go on yet, and every SimTest that
// builds Finish.cpp would otherwise have to build the plate rules too.
#pragma once

#include <cstdint>
#include <vector>

#include "Vehicle/VecMath.h"

namespace DeadIronWeld
{
// Each of a plate's four edges is welded in this many runs (four edges of eight: 32 bits).
constexpr int EdgeSegs = 8;
constexpr uint32_t AllWelded = 0xFFFFFFFFu;

struct PartPlate
{
	DeadIronSim::V3 C;      // its middle, on the outside of the panel (the plate's own middle, not its face)
	DeadIronSim::V3 N;      // the way its face looks (out of the panel, toward whoever stuck it)
	DeadIronSim::V3 U;      // along its first pair of edges (unit, square to N)
	double HalfU = 0, HalfV = 0;   // half its size along U and along N x U (m)
	uint32_t Welded = 0;    // bit Edge * EdgeSegs + i: that run of that edge is welded
	int Sig = 0;            // the panel's coat when it was stuck (Plate.h CoatSig): painted over since, it takes the paint
	DeadIronSim::V3 Seed;   // the open spot of the hole it was cut for: welded, it closes that whole hole

	DeadIronSim::V3 V() const { return N.Cross(U); }
	bool IsWelded() const { return Welded == AllWelded; }
	bool operator==(const PartPlate& O) const
	{
		return C.x == O.C.x && C.y == O.C.y && C.z == O.C.z && N.x == O.N.x && N.y == O.N.y && N.z == O.N.z && U.x == O.U.x && U.y == O.U.y &&
			   U.z == O.U.z && HalfU == O.HalfU && HalfV == O.HalfV && Welded == O.Welded && Sig == O.Sig &&
			   Seed.x == O.Seed.x && Seed.y == O.Seed.y && Seed.z == O.Seed.z;
	}
	bool operator!=(const PartPlate& O) const { return !(*this == O); }
};

// Why primer or paint can't go on yet: a plate stuck on and not welded all round (null: it can).
inline const char* PlatesBeforePrimer(const std::vector<PartPlate>& Plates)
{
	for (const PartPlate& P : Plates)
		if (!P.IsWelded()) return "Weld the steel plate all round its edges first.";
	return nullptr;
}
} // namespace DeadIronWeld
