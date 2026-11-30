#include "Fix/Drain.h"

#include <algorithm>
#include <cmath>

namespace DeadIronFix
{
namespace DrainDetail
{
double Clamp01(double V) { return std::min(1.0, std::max(0.0, V)); }

// How hard she is working her oil: her revs over her idle (half at the least, three times at the most).
double Revs(const FixSpec& S, const TruckState& T)
{
	const double Idle = S.Truck && S.Truck->Engine.IdleRpm > 0 ? S.Truck->Engine.IdleRpm : 600.0;
	return std::min(3.0, std::max(0.5, std::fabs(T.Engine.Rpm) / Idle));
}

// What runs out of a hole in Dt seconds from a level (share of Full litres), at Flow litres a second when
// full: slowing as the head of fluid over the hole falls (as the square root of the level).
double RunOut(double& Level, double Full, double Flow, double Dt)
{
	if (Level <= 0 || Full <= 0 || Dt <= 0) return 0;
	const double Rate = Flow * std::sqrt(Clamp01(Level));
	// (The last of it dribbles: at least a hundredth of the flow, so she does run dry.)
	const double Litres = std::min(Level * Full, std::max(Rate, Flow * 0.01) * Dt);
	Level = std::max(0.0, Level - Litres / Full);
	return Litres;
}

// Her own part in a slot, made a record of if she has none yet (as SetFault makes one).
DeadIronSim::FittedPart* Own(TruckState& T, const char* Slot)
{
	if (T.IsGone(Slot)) return nullptr;
	DeadIronSim::FittedPart* P = const_cast<DeadIronSim::FittedPart*>(T.FitIn(Slot));
	if (P) return P;
	T.Fit.push_back({Slot, T.OwnWear, {}});
	return &T.Fit.back();
}
} // namespace DrainDetail

bool SumpOpen(const TruckState& T)
{
	if (T.IsGone("engine")) return false;
	return T.IsGone(SumpPlug) || T.IsLoosened(SumpPlug);
}

bool SetRadTap(TruckState& T, FixState& F, bool bOpen)
{
	if (bOpen && T.IsGone("radiator")) return false;
	if (F.bRadTap == bOpen) return false;
	F.bRadTap = bOpen;
	return true;
}

Drained StepDrain(const FixSpec& S, TruckState& T, const FixState& F, double Dt)
{
	Drained Out;
	DeadIronSim::SystemsState& s = T.Systems;
	if (SumpOpen(T)) Out.Oil = DrainDetail::RunOut(s.OilLevel, S.Tools.Sump, S.Tools.SumpFlow, Dt);
	if (F.bRadTap && !T.IsGone("radiator")) Out.Coolant = DrainDetail::RunOut(s.Coolant, S.Tools.Radiator, S.Tools.TapFlow, Dt);
	return Out;
}

void StepFluidAge(const FixSpec& S, TruckState& T, double Dt)
{
	if (!T.Engine.Running || T.IsGone("engine") || Dt <= 0) return;
	const auto& K = S.Tools;
	DeadIronSim::SystemsState& s = T.Systems;
	const double Revs = DrainDetail::Revs(S, T);
	// Her oil wears with her revs; her coolant with the time she runs hot.
	if (K.OilLife > 0 && s.OilLevel > 0) s.OilAge = DrainDetail::Clamp01(s.OilAge + Revs * Dt / K.OilLife);
	if (K.CoolantLife > 0 && s.Coolant > 0 && !T.IsGone("radiator")) s.CoolantAge = DrainDetail::Clamp01(s.CoolantAge + Revs * Dt / K.CoolantLife);
	// Worn oil wears her engine as she runs on it, and long past due her rings go.
	if (s.OilAge > 0)
		if (DeadIronSim::FittedPart* E = DrainDetail::Own(T, "engine"))
			E->Wear = DrainDetail::Clamp01(E->Wear + K.DirtyWear * s.OilAge * s.OilAge * Revs * Dt);
	if (s.OilAge > K.OilRingsFrom && K.OilRingsFrom < 1)
	{
		const double Past = (s.OilAge - K.OilRingsFrom) / (1 - K.OilRingsFrom);
		T.SetFault("engine", "compression", DrainDetail::Clamp01(T.FaultIn("engine", "compression") + K.DirtyRings * Past * Past * Revs * Dt));
	}
	// Worn coolant furs her radiator's core (its wear: less of her heat gets out).
	if (s.CoolantAge > 0)
		if (DeadIronSim::FittedPart* R = DrainDetail::Own(T, "radiator"))
			R->Wear = DrainDetail::Clamp01(R->Wear + K.CoolantFur * s.CoolantAge * s.CoolantAge * Revs * Dt);
}

double OilDirt(const TruckState& T) { return DrainDetail::Clamp01(T.Systems.OilAge); }
double CoolantDirt(const TruckState& T) { return DrainDetail::Clamp01(T.Systems.CoolantAge); }

const char* OilWords(double Dirt)
{
	if (Dirt < 0.25) return "Clean and golden";
	if (Dirt < ChangeDue) return "Brown: still good";
	if (Dirt < 0.85) return "Dark: due a change";
	return "Black and thin: change it now";
}

const char* CoolantWords(double Dirt)
{
	if (Dirt < 0.3) return "Clean";
	if (Dirt < ChangeDue) return "Dull and cloudy";
	if (Dirt < 0.85) return "Going brown: due a flush";
	return "Rusty brown: flush her now";
}
} // namespace DeadIronFix
