// The proving ground's water for the wading traces, as Dead Iron's sim/water.ts waterAt has it:
// burns as ribbons (the nearest stretch decides; current along it, fastest at its middle line),
// round still ponds, no sea. Test-only: the estate's own is FEstateWater (Sim/Water), which ports the
// same function. Flood is held at 0, as the traces were recorded (Dead Iron's weather at rest).
#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "Vehicle/Ground.h"
#include "Vehicle/SimJson.h"
#include "Water/Water.h"

namespace DeadIronSim
{
class RibbonWater : public IWater
{
public:
	struct Reach
	{
		double Ax, Az, Bx, Bz, Half, Ay, By, Current, Down;
	};
	struct Pool
	{
		double X, Z, R, Y;
	};
	std::vector<Reach> Reaches;
	std::vector<Pool> Pools;
	const ITerrain* Ground = nullptr;

	bool Load(const Json& J, const ITerrain& G)
	{
		Ground = &G;
		const Json* S = J.Get("streams");
		const Json* T = J.Get("tarns");
		if (!S || !T) return false;
		for (const Json& St : S->A)
		{
			const Json& P = *St.Get("pts");
			const Json* Su = St.Get("surface");
			auto Level = [&](size_t k) { return Su && k < Su->A.size() ? Su->A[k].N : G.Height(P.A[k].At(0), P.A[k].At(1)) + 0.22; };
			const double Down = Level(0) >= Level(P.A.size() - 1) ? 1 : -1;
			for (size_t k = 0; k + 1 < P.A.size(); k++)
				Reaches.push_back({P.A[k].At(0), P.A[k].At(1), P.A[k + 1].At(0), P.A[k + 1].At(1), St.Num("width"), Level(k), Level(k + 1), St.Num("current"), Down});
		}
		for (const Json& Tn : T->A) Pools.push_back({Tn.Num("x"), Tn.Num("z"), Tn.Num("r"), Tn.Num("y")});
		return true;
	}

	bool At(double X, double Z, WaterHere& Out) const override
	{
		bool Have = false;
		double Best = 0, BestD = 1e300, Cx = 0, Cz = 0;
		for (const Reach& r : Reaches)
		{
			const double dx = r.Bx - r.Ax, dz = r.Bz - r.Az;
			const double l2 = dx * dx + dz * dz != 0 ? dx * dx + dz * dz : 1;
			const double u = std::min(1.0, std::max(0.0, ((X - r.Ax) * dx + (Z - r.Az) * dz) / l2));
			const double d = std::sqrt(std::pow(r.Ax + dx * u - X, 2) + std::pow(r.Az + dz * u - Z, 2));
			if (d > r.Half) continue;
			const double y = r.Ay + (r.By - r.Ay) * u;
			if (d < BestD)
			{
				BestD = d;
				Best = y;
				Have = true;
				const double l = std::sqrt(l2);
				const double v = r.Current * r.Down * (1 - std::pow(std::min(1.0, d / r.Half), 2));
				Cx = (dx / l) * v;
				Cz = (dz / l) * v;
			}
		}
		for (const Pool& p : Pools)
			if (std::sqrt((p.X - X) * (p.X - X) + (p.Z - Z) * (p.Z - Z)) < p.R && (!Have || p.Y > Best))
			{
				Best = p.Y;
				Have = true;
				Cx = Cz = 0;
			}
		if (!Have) return false;
		Out.Surface = Best;
		Out.Depth = std::max(0.0, Best - Ground->Height(X, Z));
		Out.CurrentX = Cx;
		Out.CurrentZ = Cz;
		return true;
	}
};

// Still water standing at one level everywhere (Surface over the ground), with one current: for the
// tests of Dead Iron UE's own model on flat ground.
class FlatWater : public IWater
{
public:
	double Surface = 0, CurrentX = 0, CurrentZ = 0;
	// Only where z is between these (a ford across her way); everywhere if Z0 >= Z1.
	double Z0 = 0, Z1 = 0;
	const ITerrain* Ground = nullptr;
	bool At(double X, double Z, WaterHere& Out) const override
	{
		if (Z0 < Z1 && (Z < Z0 || Z > Z1)) return false;
		const double G = Ground ? Ground->Height(X, Z) : 0;
		if (Surface <= G) return false;
		Out.Surface = Surface;
		Out.Depth = Surface - G;
		Out.CurrentX = CurrentX;
		Out.CurrentZ = CurrentZ;
		return true;
	}
};
} // namespace DeadIronSim
