// A person wading (Docs/VehicleSim.md, "Water"): how water slows someone on foot and how a current
// pushes them, from the water at their feet (IWater). Plain C++, no Unreal types, header only.
//
//   - Walking through water is slower the deeper it is: a little at the ankles, about half pace at
//     the knees, a slog at the waist; past the chest they swim, slowly.
//   - The current drags on their legs and body (0.5 rho Cd A v^2 on the part of them under water).
//     What holds them is their feet's grip on the bed: friction on their weight less the water's lift.
//     While the drag is less than that, they lean into it and are pushed only a little; past it they
//     are swept off their feet and carried with the current until it eases. With a 1.8 m, 80 kg
//     person this puts the edge where flood guidance does: depth times speed of roughly 0.6 to 1.1
//     m^2/s (knee deep at about 2 m/s, waist deep at about 1 m/s).
//
// The character's movement applies it on every machine from the same water, so co-op stays in step
// (Source/DeadIron/Wade/DIWadeComponent).
#pragma once

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
struct WadeTuning
{
	double Height = 1.8, Mass = 80, Width = 0.35; // a person: m, kg, their breadth to the current, m
	double Volume = 0.075;                        // m^3, the whole of them
	double Cd = 1.1, Rho = 1000, Mu = 0.5;        // drag coefficient, water, feet's grip on a burn's bed
	double Swim = 1.35;                           // deeper than this they swim
	double Lean = 0.15;                           // standing, the share of the drag that still moves them
};

struct WadeResult
{
	double SpeedScale = 1;  // times their walking (or running) pace
	double PushX = 0, PushZ = 0; // m/s^2 the water pushes them (sim frame, x east, z south)
	bool Swept = false;     // off their feet
	bool Swimming = false;
	double Margin = 1;      // their grip left over the drag, 0..1 (0 = swept): for the HUD and sounds
};

// Their pace in water `Depth` m deep, as a share of their pace on land.
inline double WadePace(double Depth, const WadeTuning& T = WadeTuning())
{
	if (Depth <= 0) return 1;
	if (Depth >= T.Swim) return 0.3;
	// (ankle 0.1 m 0.85, knee 0.5 m about 0.6, waist 1.0 m about 0.38, chest 1.3 m 0.3)
	const double Share = Depth / T.Height;
	return std::max(0.3, 1 - 0.9 * std::pow(Share, 0.63));
}

// What the water at their feet (depth, current) does to someone moving at (Vx, Vz) m/s.
inline WadeResult Wade(double Depth, double CurrentX, double CurrentZ, double Vx, double Vz, const WadeTuning& T = WadeTuning())
{
	WadeResult R;
	if (Depth <= 0.02) return R;
	R.SpeedScale = WadePace(Depth, T);
	const double Rx = CurrentX - Vx, Rz = CurrentZ - Vz;
	const double Rel = std::sqrt(Rx * Rx + Rz * Rz);
	const double Under = std::min(Depth, T.Height);
	const double Drag = 0.5 * T.Rho * T.Cd * T.Width * Under * Rel * Rel;
	if (Depth >= T.Swim)
	{
		// Swimming: carried with the water, as it carries anything that floats.
		R.Swimming = true;
		R.Swept = true;
		R.Margin = 0;
		const double k = Drag / (T.Mass * std::max(Rel, 1e-6));
		R.PushX = k * Rx;
		R.PushZ = k * Rz;
		return R;
	}
	// The water's lift on the part of them under (more of their volume is in the body than the legs).
	const double Lift = T.Rho * 9.81 * T.Volume * std::pow(Under / T.Height, 1.3);
	const double Hold = T.Mu * std::max(0.0, T.Mass * 9.81 - Lift);
	R.Margin = Hold > 0 ? std::max(0.0, 1 - Drag / Hold) : 0;
	double F = Drag * T.Lean;
	if (Drag > Hold)
	{
		R.Swept = true;
		R.SpeedScale = std::min(R.SpeedScale, 0.15);
		F = Drag - Hold + Hold * T.Lean;
	}
	if (Rel > 1e-6)
	{
		R.PushX = (F / T.Mass) * (Rx / Rel);
		R.PushZ = (F / T.Mass) * (Rz / Rel);
	}
	return R;
}
} // namespace DeadIronSim
