// A dent in one part, in the part's own frame (its .glb's: glTF axes, metres, about its pivot), so it
// goes wherever the part goes (Condition.h). Kept with the part's finish (Sim/Workshop/Finish.h).
#pragma once

#include "Vehicle/VecMath.h"

namespace DeadIronCondition
{
struct PartDent
{
	DeadIronSim::V3 At, Into;   // on its surface, and the way in there (unit)
	double R = 0, Depth = 0;    // m
	int Seed = 0;               // its crumple's
	double Chip = 0;            // how much paint the knock cracked off round it (0..1): bare metal
	double Since = 0;           // seconds that bare metal has stood (it flash-rusts, as blasted steel does)
	bool operator==(const PartDent& O) const
	{
		return At.x == O.At.x && At.y == O.At.y && At.z == O.At.z && Into.x == O.Into.x && Into.y == O.Into.y && Into.z == O.Into.z && R == O.R &&
			   Depth == O.Depth && Seed == O.Seed && Chip == O.Chip && Since == O.Since;
	}
};
} // namespace DeadIronCondition
