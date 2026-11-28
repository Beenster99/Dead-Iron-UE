// The estate's ground as the job director reads it (Sites.h IGround): FEstateGround's heights, classes and
// softness, and FEstateTrees' solid trunks. Plain C++, header only; the Unreal side and the tests share it.
// Both must outlive it. Trees may be null (a map without them: no tree is ever in the way).
#pragma once

#include <cmath>
#include <vector>

#include "Director/Sites.h"
#include "Foliage/EstateTrees.h"
#include "Map/EstateGround.h"

namespace DeadIronDirector
{
class FEstateDirectorGround final : public IGround
{
public:
	FEstateDirectorGround(const DeadIronSim::FEstateGround& InGround, const DeadIronSim::FEstateTrees* InTrees)
		: Ground(InGround), Trees(InTrees)
	{
	}
	double Height(double X, double Z) const override { return Ground.Height(X, Z); }
	int Class(double X, double Z) const override { return int(Ground.ClassAt(X, Z)); }
	double Softness(double X, double Z) const override { return Ground.DrySoftness(X, Z); }
	int TreesWithin(double X, double Z, double R) const override
	{
		if (!Trees) return 0;
		Found.clear();
		Trees->AnchorsNear(X, Z, R, Found);
		return int(Found.size());
	}

private:
	const DeadIronSim::FEstateGround& Ground;
	const DeadIronSim::FEstateTrees* Trees;
	mutable std::vector<size_t> Found;
};
} // namespace DeadIronDirector
