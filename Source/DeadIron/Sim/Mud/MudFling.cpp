// Mud flung off the tyres (MudFling.h).
#include "Mud/MudFling.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
namespace
{
constexpr double G = 9.81;
double Smooth(double A, double B, double X)
{
	const double T = std::min(1.0, std::max(0.0, (X - A) / (B - A)));
	return T * T * (3 - 2 * T);
}
} // namespace

FMudFordWash MudFordWash(double WaterDepth, double Radius, double Spin, double Dt)
{
	FMudFordWash F;
	if (WaterDepth < 0.03 || Radius <= 0 || Dt <= 0) return F;
	F.Under = std::min(1.0, WaterDepth / Radius);
	// (Turning through it: about 1.5 s to wash off; standing in it, 20 s.)
	const double Tau = std::fabs(Spin) > 0.5 ? 1.5 : 20.0;
	F.Wash = 1.0 - std::exp(-Dt / Tau);
	return F;
}

FMudFling::FMudFling(const FMudFlingConfig& InConfig) : Cfg(InConfig) {}

double FMudFling::Load(int64_t Id) const
{
	const auto It = Treads.find(Id);
	return It == Treads.end() ? 0.0 : std::max(It->second.Load, It->second.Packed);
}

double FMudFling::Loose(int64_t Id) const
{
	const auto It = Treads.find(Id);
	return It == Treads.end() ? 0.0 : It->second.Load;
}

double FMudFling::Packed(int64_t Id) const
{
	const auto It = Treads.find(Id);
	return It == Treads.end() ? 0.0 : It->second.Packed;
}

double FMudFling::Caked(int64_t Id) const
{
	const auto It = Treads.find(Id);
	return It == Treads.end() ? 0.0 : It->second.Caked;
}

void FMudFling::ForgetUnseen()
{
	for (auto It = Treads.begin(); It != Treads.end();)
	{
		if (!It->second.bSeen)
			It = Treads.erase(It);
		else
		{
			It->second.bSeen = false;
			++It;
		}
	}
}

FMudThrown FMudFling::Wheel(const FMudWheelIn& W, double Dt)
{
	FMudThrown Out;
	if (Dt <= 0) return Out;
	FTread& T = Treads[W.Id];
	T.bSeen = true;
	const double Soft = Smooth(Cfg.SoftFrom, Cfg.SoftFull, W.Soft);
	const double Tread = W.Spin * W.Radius;
	const double Ground = W.HubVel.Dot(W.Forward);
	const double Slip = Tread - Ground;
	const bool bWater = W.Water > 0.02;
	const bool bWashed = W.Water >= Cfg.WashDepth;
	// How wet the mud is: a bog's is wetter than a soft track's; in water it is slurry.
	const double Wet = std::min(1.0, 0.35 + 0.5 * W.Soft + (bWater ? 0.35 : 0.0));

	// Picking up: rolling through it, and more spinning in it. The grooves pack as it rolls (Packed: never slung).
	if (bWashed)
	{
		T.Load *= std::exp(-2.0 * Dt); // deep water takes it off the tread
		T.Packed *= std::exp(-0.7 * Dt); //   and washes the grooves out (about 3 s turning through a ford)
		T.Caked *= std::exp(-1.5 * Dt);  //   and the cake off its lugs first
	}
	else if (W.bContact && Soft > 0)
	{
		const double Gain = (Cfg.PickUp * std::fabs(Tread) + Cfg.PickSlip * std::fabs(Slip)) * Soft * Dt;
		T.Load += Gain * (1 - T.Load);
		const double Pack = (Cfg.PackIn * std::fabs(Tread) + Cfg.PackSpin * std::fabs(Slip)) * Soft * Dt;
		T.Packed += Pack * (1 - T.Packed);
		// (Over the lugs, only once the grooves are about full, and only wet mud.)
		const double Full = Smooth(0.8, 0.95, T.Packed);
		const double Cake = Cfg.CakeIn * (std::fabs(Tread) + 0.5 * std::fabs(Slip)) * Soft * Smooth(Cfg.CakeWetFrom, Cfg.CakeWetFull, Wet) * Full * Dt;
		T.Caked += Cake * (1 - T.Caked);
	}
	else if (W.bContact)
	{
		T.Load *= std::exp(-Cfg.WearOff * std::fabs(Tread) * Dt); // firm ground rubs the packing out
		T.Packed *= std::exp(-Cfg.PackWear * std::fabs(Tread) * Dt);
		T.Caked *= std::exp(-Cfg.CakeWear * std::fabs(Tread) * Dt);
	}

	// Letting go: when the turn pulls harder than the mud holds.
	const double Pull = W.Spin * W.Spin * W.Radius / G;
	const double Hold = Cfg.HoldG + (Cfg.HoldWetG - Cfg.HoldG) * Wet;
	const double Most = std::max(Cfg.MostLetGo, Cfg.MostLetGoSpin * std::fabs(W.Spin));
	const double Rate = std::min(Most, std::max(0.0, Cfg.LetGo * (Pull / Hold - 1)));
	const double Gone = T.Load * (1 - std::exp(-Rate * Dt));
	T.Caked *= std::exp(-Cfg.CakeSling * std::max(0.0, Pull / (2 * Hold) - 1) * Dt); // (packed on, it holds twice as hard)
	T.Load -= Gone;
	// And torn straight up from the ground under a tyre spinning in it.
	const double Torn = W.bContact && !bWashed && Pull > 0.5 ? Cfg.Tear * std::max(0.0, std::fabs(Slip) - 0.3) * Soft * Dt : 0.0;
	const double Mud = Gone + Torn;
	if (Mud <= 0) return Out;

	// Mostly fine spray, more globs the deeper the bog; looser, wetter mud and water make spray. (Until 0.11 globs
	// were most of a bog's, and her back and sides came out in large globs rather than a fine spray.)
	const double GlobShare = std::min(0.5, std::max(0.03, 0.08 + 0.3 * W.Soft - (bWater ? 0.2 : 0.0)));
	T.OwedGlobs += Mud * Cfg.GlobsPerLoad * GlobShare * 2;
	T.OwedSpecks += Mud * Cfg.SpecksPerLoad * (1 - GlobShare) * 2;
	const double Early = Mud > 0 ? Torn / Mud : 0; // the share torn from the ground leaves at the ground
	for (int N = 0; T.OwedGlobs >= 1 && N < 40; ++N)
	{
		T.OwedGlobs -= 1;
		++Out.Globs;
	}
	for (int N = 0; T.OwedSpecks >= 1 && N < 240; ++N)
	{
		T.OwedSpecks -= 1;
		++Out.Specks;
	}
	Out.Wet = Wet;
	Out.Early = Early;
	Stats.Thrown += Out.Globs + Out.Specks;
	Stats.Globs += Out.Globs;
	T.OwedGlobs = std::min(T.OwedGlobs, 40.0);
	T.OwedSpecks = std::min(T.OwedSpecks, 240.0);
	return Out;
}

} // namespace DeadIronSim
