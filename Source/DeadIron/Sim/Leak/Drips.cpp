#include "Leak/Drips.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/EngineModel.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"

namespace DeadIronLeak
{
LeakRates RatesOf(const DeadIronSim::VehicleSpec& K, const DeadIronSim::TruckState& T, double SumpLitres, double RadiatorLitres, double BowlLitres)
{
	LeakRates R;
	R.Of[int(EFluid::Oil)] = std::max(0.0, DeadIronSim::OilLeakShare(K, T)) * SumpLitres;
	R.Of[int(EFluid::Coolant)] = std::max(0.0, DeadIronSim::CoolantLeakShare(K, T)) * RadiatorLitres;
	// (Sim/Vehicle StepSystems: the drain tap takes the bowl's water off at Water.Drain of it a second,
	// then her tank's fuel at Water.DrainFuel litres a second.)
	if (T.Systems.DrainOpen && !T.IsGone("fuelFilter") && (T.FitIn("fuelFilter") || K.HasSlot("fuelFilter")))
	{
		const double Water = T.FaultIn("fuelFilter", "water");
		if (Water > 0) R.Of[int(EFluid::Water)] = K.FuelSystem.Water.Drain * BowlLitres;
		else if (T.Systems.Tank > 0) R.Of[int(EFluid::Fuel)] = K.FuelSystem.Water.DrainFuel;
	}
	return R;
}

double DropsPerSecond(const LeakSpec& S, EFluid F, double Rate)
{
	if (!(Rate > 0)) return 0;
	return std::min(S.MaxDrops, Rate * 1000.0 / S.Of(F).DropMl);
}

double DropScale(const LeakSpec& S, EFluid F, double Rate)
{
	const double Want = Rate * 1000.0 / S.Of(F).DropMl;
	if (!(Want > S.MaxDrops)) return 1;
	// (Each drop carries Want / MaxDrops of a drop: across, the cube root.)
	return std::min(S.MaxDropScale, std::cbrt(Want / S.MaxDrops));
}

double DropDiameter(const LeakSpec& S, EFluid F)
{
	const double V = S.Of(F).DropMl * 1e-6; // m^3
	return 2 * std::cbrt(3 * V / (4 * 3.14159265358979323846));
}

void DripSource::Step(const LeakSpec& S, EFluid F, double Rate, double FromX, double FromY, double FromZ, double Vx, double Vy, double GroundZ, double Dt)
{
	if (!(Dt > 0)) return;
	const double PerSecond = DropsPerSecond(S, F, Rate);
	Scale = DropScale(S, F, Rate);
	if (PerSecond > 0)
	{
		BeadNow += PerSecond * Dt;
		while (BeadNow >= 1)
		{
			BeadNow -= 1;
			++ReleasedCount;
			if (int(Drops.size()) >= MostFalling) Drops.erase(Drops.begin());
			Drop D;
			D.X = FromX;
			D.Y = FromY;
			D.Z = FromZ;
			D.Vx = Vx;
			D.Vy = Vy;
			D.Scale = Scale;
			Drops.push_back(D);
		}
	}
	else
	{
		// (Nothing coming: what hangs there dries back.)
		BeadNow = std::max(0.0, BeadNow - Dt * 0.5);
	}
	for (Drop& D : Drops)
	{
		D.Vz -= S.Gravity * Dt;
		D.X += D.Vx * Dt;
		D.Y += D.Vy * Dt;
		D.Z += D.Vz * Dt;
	}
	const size_t Before = Drops.size();
	Drops.erase(std::remove_if(Drops.begin(), Drops.end(), [GroundZ](const Drop& D) { return D.Z <= GroundZ; }), Drops.end());
	LandedCount += uint32_t(Before - Drops.size());
}
} // namespace DeadIronLeak
